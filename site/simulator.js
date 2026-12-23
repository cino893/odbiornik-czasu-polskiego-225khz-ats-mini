// ATS-Mini V4 interactive web simulator (browser UI). All LCD pixels and UI state
// transitions come from ./ats_sim.js — a 1:1 port of the firmware C code that CI
// verifies pixel-by-pixel against the real ats_mini_render.c.
import {
  ATS_LCD_W,
  ATS_LCD_H,
  ATS_ENC_LONG_PRESS_MS,
  SI4732_ECZAS_BFO_DEFAULT,
  SI4732_ECZAS_FIXED_VOL,
  MODE,
  VIEW,
  MENU,
  WIFI,
  BTN,
  ACT,
  ANT_RES,
  createSimState,
  createDefaultTelemetry,
  createEncoder,
  encoderUpdateQuad,
  encoderUpdateBtn,
  uiRotate,
  uiButton,
  uiTakeActions,
  renderFrameRgb565,
  rgb565ToImageData,
  tunedFreqKhz,
  modeLabel,
  menuItemLabel,
  eczasTabLabel,
  langName,
  langToken,
  batteryMvToPct,
  batteryPctToMv,
  polishLocalTime,
  formatTelemetryLine,
  createSyncSched,
  syncSchedStep,
  syncSchedAbort,
  SYNC_EV,
  ATS_DEFAULT_HOSTNAME,
  ATS_SYNC_FIX_AGE_NONE,
  USB_MODE,
  USB_REBOOT,
  ECZAS_USB_VID,
  ECZAS_USB_NET_IP,
  usbModeResolve,
  usbCustomFormat,
  editDraftLabel,
} from './ats_sim.js';
import { initPageLang, bindLangSwitch, HTML_LANG, LCD_LANG } from './lang.js';
import { SIM_I18N } from './simulator_i18n.js';

const $ = (id) => document.getElementById(id);

/* ===================== Language (PL / EN / 中文) ===================== */

/* Page language: ?lang=pl|en|zh (links from index.html / README) → localStorage → browser.
 * The simulated LCD starts in the same language (sim.lang = ui.lang) and follows the
 * PL | EN | 中文 switch; MENU PROJEKTU → Język / Language / 语言 changes only the LCD. */
let lang = initPageLang();
/** Inline translation of a dynamic page string (firmware tokens stay as they are). */
const L = (pl, en, zh) => (lang === 'zh' ? zh : lang === 'en' ? en : pl);
/** Same, in the language currently shown on the simulated LCD (ui.lang). */
const LL = (pl, en, zh) => (ui.lang === LCD_LANG.zh ? zh : ui.lang === LCD_LANG.en ? en : pl);
const t = (key, vars = {}) => String((SIM_I18N[lang] && SIM_I18N[lang][key]) || SIM_I18N.pl[key] || key)
  .replace(/\{(\w+)\}/g, (m, k) => (vars[k] !== undefined ? String(vars[k]) : m));

function applySimTranslations() {
  document.documentElement.lang = HTML_LANG[lang] || 'pl';
  document.title = t('page_title');
  document.querySelectorAll('[data-i18n]').forEach((el) => {
    const val = t(el.getAttribute('data-i18n'));
    if (val.includes('<') || val.includes('&')) el.innerHTML = val;
    else el.textContent = val;
  });
  document.querySelectorAll('[data-i18n-attr]').forEach((el) => {
    el.getAttribute('data-i18n-attr').split(';').forEach((pair) => {
      const [attr, key] = pair.split(':').map((x) => x.trim());
      if (attr && key) el.setAttribute(attr, t(key));
    });
  });
  lastHtml.si = '';
  lastHtml.esp = '';
  lastHtml.usb = '';
}

/* Screen names in the LCD language (index = VIEW.*). */
const viewNames = () => [
  LL('ZEGAR ATOMOWY', 'ATOMIC CLOCK', '原子钟'),
  LL('PR JEDYNKA 225 kHz', 'PR JEDYNKA 225 kHz', '波兰一台 225 kHz'),
  LL('STROJENIE ANTENY', 'ANTENNA TUNING', '天线调谐'),
  LL('MENU PROJEKTU', 'PROJECT MENU', '项目菜单'),
  LL('ZAKŁADKA PCSK-225', 'PCSK-225 TAB', 'PCSK-225 页面'),
];
const WIFI_IP = '192.168.1.42';
/* Plug-and-Play driver each TinyUSB mode binds on the host (no INF / driver install). */
const USB_HOST_DRIVERS = () => [
  'Linux cdc_acm → /dev/ttyACM0 • Windows usbser.sys → COMx (Web Monitor)',
  'Windows UsbNcm.sys (MS OS 2.0 WINNCM) • Linux cdc_ncm • macOS → 192.168.7.1 (w32time / chrony)',
  `Windows usbccgp composite: UsbNcm (192.168.7.1) / usbaudio (${L('mikrofon 16 kHz', '16 kHz microphone', '16 kHz 麦克风')}) / usbser (COMx NMEA)`,
];
/* Simulated esp_restart() after the LCD notice (firmware: 300–400 ms + re-enumeration). */
const USB_REBOOT_SIM_MS = 1800;
/* Simulated ANT TUNE: 26 SSB points (~16 s on the real radio), AUTO already on resonance */
const ANT_SIM_STEP_MS = 120;
const ANT_SIM_AUTO_RD = 2928;
let antSimTimer = null;
const DETENT_DEG = 18;
const CW = [[0, 1], [0, 0], [1, 0], [1, 1]];
const CCW = [[1, 0], [0, 0], [0, 1], [1, 1]];

/* ===================== State ===================== */

const ui = createSimState();
ui.lang = LCD_LANG[lang] ?? LCD_LANG.pl;
const tel = createDefaultTelemetry();
const enc = createEncoder(true, true, false);
enc.half_step = ui.enc_half_step;

const params = {
  cnr: 14, adc: 55, rssi: 48, snr: 22, bat: 76,
  patch: true, amPatch: false, live: true, noise: true, usb: false, click: true, si: true,
};

const sim = {
  acq: 0,
  timeSet: false,
  wifiPhase: WIFI.OFF,
  wifiSince: 0,
  ntpNext: 0,
  clockOffsetS: 0,
  sched: createSyncSched(),
  fixSeq: 0,
  lastFixPosix: null,
  nextFrameMs: 0,
  nz: { cnr: 0, rssi: 0, snr: 0, adc: 0, fif: 0 },
  dirty: true,
  lastRender: 0,
  lastInspector: 0,
  angle: 0,
  zoom: '2',
};

/* ===================== DOM ===================== */

const canvas = $('lcd');
const g2d = canvas.getContext('2d');
const image = g2d.createImageData(ATS_LCD_W, ATS_LCD_H);
const frame = new Uint16Array(ATS_LCD_W * ATS_LCD_H);
const knob = $('knob');
const knobCap = $('knob-cap');
const ring = $('knob-ring');
const stage = $('device-stage');

/* ===================== Log ===================== */

const logEntries = [];

function hhmmss() {
  const d = new Date();
  const p = (n, w = 2) => String(n).padStart(w, '0');
  return `${p(d.getHours())}:${p(d.getMinutes())}:${p(d.getSeconds())}.${p(d.getMilliseconds(), 3)}`;
}

function log(kind, msg, key = null) {
  const top = logEntries[0];
  if (key && top && top.key === key && Date.now() - top.ts < 1500) {
    top.count += 1;
    top.ts = Date.now();
    top.t = hhmmss();
    top.msg = msg;
  } else {
    logEntries.unshift({ kind, msg, key, count: 1, ts: Date.now(), t: hhmmss() });
    if (logEntries.length > 80) logEntries.pop();
  }
  renderLog();
}

function renderLog() {
  const ol = $('insp-log');
  const frag = document.createDocumentFragment();
  for (const e of logEntries) {
    const li = document.createElement('li');
    li.className = e.kind;
    const time = document.createElement('time');
    time.textContent = e.t;
    li.append(time, e.count > 1 ? `${e.msg} ×${e.count}` : e.msg);
    frag.append(li);
  }
  ol.replaceChildren(frag);
}

/* ===================== Detent click feedback ===================== */

let audioCtx = null;

function ensureAudio() {
  if (audioCtx || !params.click) return;
  const Ctx = window.AudioContext || window.webkitAudioContext;
  if (Ctx) audioCtx = new Ctx();
}

function clickSound(strong = false) {
  if (!params.click) return;
  ensureAudio();
  if (!audioCtx) return;
  const len = Math.floor(audioCtx.sampleRate * 0.006);
  const buf = audioCtx.createBuffer(1, len, audioCtx.sampleRate);
  const d = buf.getChannelData(0);
  for (let i = 0; i < len; i++) d[i] = (Math.random() * 2 - 1) * Math.exp(-i / (len / 5));
  const src = audioCtx.createBufferSource();
  const gain = audioCtx.createGain();
  gain.gain.value = strong ? 0.18 : 0.08;
  src.buffer = buf;
  src.connect(gain).connect(audioCtx.destination);
  src.start();
}

/* ===================== UI + hardware actions ===================== */

function siModeText() {
  if (ui.mode === MODE.ECZAS_SSB) return tel.ssb_active ? 'SSB USB (patch)' : L('AM (fallback bez patcha)', 'AM (fallback, no patch)', 'AM（无补丁回退）');
  const am = tel.am_patch_active ? L('AM (patch)', 'AM (patch)', 'AM（补丁）') : 'AM';
  return ui.mode === MODE.LW_TUNE ? `${am} ${L('(Fale Długie)', '(Long Wave)', '（长波）')}` : am;
}

const onOff = (on) => (on ? L('WŁ', 'ON', '开') : L('WYŁ', 'OFF', '关'));

function rxVolume() {
  return ui.mode === MODE.ECZAS_SSB && tel.ssb_active && !ui.speaker_on ? SI4732_ECZAS_FIXED_VOL : ui.volume;
}

function refreshDerivedRadio() {
  tel.patch_loaded = params.patch;
  tel.patch_crc = params.patch ? 0xA1B2C3D4 : 0;
  tel.patch_bytes = params.patch ? 15832 : 0;
  tel.am_patch_loaded = params.amPatch === true;
  tel.am_patch_crc = params.amPatch ? 0x01020304 : 0;
  tel.am_patch_bytes = params.amPatch ? 8840 : 0;
  tel.ssb_active = params.patch && tel.si4732_ok && ui.mode === MODE.ECZAS_SSB;
  // Firmware uses the AM slot only outside PCSK-225. SSB fallback stays stock AM.
  tel.am_patch_active = tel.am_patch_loaded && tel.si4732_ok && ui.mode !== MODE.ECZAS_SSB;
}

function startWifi() {
  sim.wifiPhase = WIFI.CONNECTING;
  sim.wifiSince = performance.now();
  log('net', L('Wi-Fi WŁ → STA łączy się, start serwera HTTP + NTP; ADC2 (IO11) wstrzymany', 'Wi-Fi ON → STA connecting, HTTP + NTP server starting; ADC2 (IO11) paused', 'Wi-Fi 开 → STA 连接中，启动 HTTP + NTP 服务器；ADC2（IO11）暂停'));
}

function stopWifi() {
  sim.wifiPhase = WIFI.OFF;
  log('net', L('Wi-Fi WYŁ → serwer HTTP/NTP zatrzymany; ADC2 (IO11) wznowiony (8 kS/s)', 'Wi-Fi OFF → HTTP/NTP server stopped; ADC2 (IO11) resumed (8 kS/s)', 'Wi-Fi 关 → HTTP/NTP 服务器已停止；ADC2（IO11）恢复（8 kS/s）'));
}

function processActions(fromRotate = false) {
  const acts = uiTakeActions(ui);
  if (!acts) return;
  refreshDerivedRadio();
  if (acts & ACT.MODE_CHANGED) {
    const fb = ui.mode === MODE.ECZAS_SSB && !tel.ssb_active ? L(' — brak patcha SSB → uczciwy fallback 225 kHz AM', ' — no SSB patch → honest 225 kHz AM fallback', ' — 无 SSB 补丁 → 如实回退到 225 kHz AM') : '';
    log('hw', `${L('Tryb pracy', 'Operating mode', '工作模式')} → ${modeLabel(ui.mode, ui.lang)}${fb}`);
  }
  if ((acts & ACT.RADIO_APPLY) && !fromRotate) {
    const bfo = tel.ssb_active ? `, BFO ${ui.bfo_hz > 0 ? '+' : ''}${ui.bfo_hz} Hz` : '';
    log('hw', `SI4732 ← ${siModeText()} ${tunedFreqKhz(ui, tel.ssb_active)} kHz${bfo}, RX_VOLUME=${rxVolume()}, AMP_EN=${ui.speaker_on ? 1 : 0}`, 'radio');
    ui.dirty_radio = false;
  }
  if (acts & ACT.SPEAKER_TOGGLE) log('hw', `${L('Głośnik wewnętrzny', 'Internal speaker', '内置扬声器')} (IO10 AMP_EN) → ${onOff(ui.speaker_on)}`);
  if ((acts & ACT.BACKLIGHT_APPLY) && !fromRotate) {
    log('hw', `LEDC PWM 31,25 kHz → ${ui.backlight_pct}% (duty ${Math.floor((ui.backlight_pct * 255) / 100)}/255)`, 'bl');
    ui.dirty_backlight = false;
  }
  if (acts & ACT.ROTATION_APPLY) {
    log('hw', `ST7789 MADCTL (0x36) ← ${ui.rotate_180 ? `0x60 → ${L('obrót', 'rotation', '旋转')} 180°` : '0xA0 → 0°'}`);
    ui.dirty_rotation = false;
  }
  if (acts & ACT.ENCODER_APPLY) {
    enc.half_step = ui.enc_half_step;
    log('hw', `${L('Enkoder', 'Encoder', '旋钮')} → ${ui.enc_half_step ? L('Półkrok (2 zbocza = krok)', 'Half step (2 edges = step)', '半步（2 个边沿 = 1 步）') : L('Pełny (4 zbocza = krok)', 'Full (4 edges = step)', '全步（4 个边沿 = 1 步）')}`);
  }
  if (acts & ACT.WIFI_TOGGLE) {
    if (ui.wifi_on) {
      syncSchedAbort(sim.sched, monoS());
      startWifi();
    } else {
      stopWifi();
    }
  }
  if (acts & ACT.DNR_TOGGLE) log('hw', `${L('Odszumianie DNR', 'DNR denoising', 'DNR 降噪')} (USB/PCM) → ${onOff(ui.dnr_on)}`);
  if (acts & ACT.USB_MODE_APPLY) {
    const mi = usbModeResolve(ui.usb_mode, ui.usb_custom_mask);
    log('hw', `${L('Tryb USB', 'USB mode', 'USB 模式')} → ${mi.label_pl}: NVS usb_mode=${mi.token} custom_mask=${ui.usb_custom_mask}, restart → PID 0x${mi.pid.toString(16).toUpperCase()} ${mi.profile}`);
    simulateUsbReboot(USB_REBOOT.MODE);
  }
  if (acts & ACT.ANT_TUNE) {
    if (ui.ant_tune_busy) finishAntSim(ANT_RES.CANCEL);
    else startAntSim();
  }
  if (acts & ACT.LANG_APPLY) {
    log('hw', `${L('Język LCD', 'LCD language', '屏幕语言')} → ${langName(ui.lang)} (NVS ats_cfg v4 lang=${langToken(ui.lang)}, LANG ${langToken(ui.lang).toUpperCase()})`);
  }
  if (acts & ACT.BOOTLOADER) {
    log('hw', `${L('Tryb wgrywania (BOOT)', 'Flash mode (BOOT)', '烧录模式（BOOT）')} → RTC_CNTL_FORCE_DOWNLOAD_BOOT + esp_restart() → ROM USB-Serial/JTAG 303A:1001`);
    simulateUsbReboot(USB_REBOOT.BOOTLOADER);
  }
}

function startAntSim() {
  ui.ant_tune_busy = true;
  tel.ant_tune_pct = 0;
  tel.ant_res = ANT_RES.NONE;
  log('hw', `ANT TUNE start: ${L('skan', 'scan', '扫描')} ANTCAP 1..6143 (${tel.ssb_active ? 'SSB 224 kHz' : 'AM'}) + ${L('porównanie z AUTO', 'compare with AUTO', '与 AUTO 比较')}`);
  antSimTimer = setInterval(() => {
    tel.ant_tune_pct = Math.min(99, tel.ant_tune_pct + 4);
    tel.antcap_read = Math.max(1, Math.round((tel.ant_tune_pct / 100) * 6143));
    if (tel.ant_tune_pct >= 99) finishAntSim(ANT_RES.AUTO);
    sim.dirty = true;
  }, ANT_SIM_STEP_MS);
}

function finishAntSim(res) {
  clearInterval(antSimTimer);
  antSimTimer = null;
  ui.ant_tune_busy = false;
  tel.ant_tune_pct = 0;
  tel.ant_res = res;
  tel.antcap_read = ui.antcap || ANT_SIM_AUTO_RD;
  if (res === ANT_RES.AUTO) {
    ui.antcap = 0;
    tel.ant_auto_rssi = tel.rssi_dbuv;
    tel.ant_auto_snr = tel.snr_db;
    log('hw', `ANT TUNE done → AUTO kept (READANTCAP ${ANT_SIM_AUTO_RD}, RSSI ${tel.rssi_dbuv} dBµV)`);
  } else {
    log('hw', L('ANT TUNE przerwany → przywrócono poprzednie ANTCAP', 'ANT TUNE stopped → previous ANTCAP restored', 'ANT TUNE 已中止 → 已恢复之前的 ANTCAP'));
  }
  sim.dirty = true;
}

function simulateUsbReboot(kind) {
  tel.usb_reboot = kind;
  setTimeout(() => {
    tel.usb_reboot = USB_REBOOT.NONE;
    if (kind === USB_REBOOT.BOOTLOADER) {
      log('hw', L('ROM download mode: wgraj firmware w Web Flasherze (symulacja wraca do aplikacji)', 'ROM download mode: flash the firmware in the Web Flasher (the simulation returns to the app)', 'ROM 下载模式：请在 Web Flasher 中烧录固件（模拟器将返回应用）'));
    } else {
      const mi = usbModeResolve(ui.usb_mode, ui.usb_custom_mask);
      log('hw', `${L('Ponowne wyliczenie USB', 'USB re-enumeration', 'USB 重新枚举')}: ${mi.product} (${ECZAS_USB_VID.toString(16).toUpperCase()}:${mi.pid.toString(16).toUpperCase()})`);
    }
  }, USB_REBOOT_SIM_MS);
}

function focusLabel() {
  if (ui.view === VIEW.MENU) return `„${menuItemLabel(ui.menu_cursor, ui.lang)}”`;
  if (ui.view === VIEW.ECZAS_TAB) return `„${eczasTabLabel(ui.eczas_cursor, ui.lang)}”`;
  return '';
}

function applyRotate(delta) {
  const act = uiRotate(ui, delta);
  const dir = delta > 0 ? L('prawo (+1)', 'right (+1)', '右转 (+1)') : L('lewo (-1)', 'left (-1)', '左转 (-1)');
  let what = '';
  const draft = editDraftLabel(ui);
  if (draft) what = ` → ${focusLabel()}: ${L('wybór', 'choice', '选择')} ${draft} (${L('klik zatwierdza, długi anuluje', 'click confirms, long press cancels', '单击确认，长按取消')})`;
  else if (ui.view === VIEW.MENU || ui.view === VIEW.ECZAS_TAB) what = ` → ${focusLabel()}`;
  else if (act & ACT.BACKLIGHT_APPLY) {
    what = ` → LEDC PWM 31,25 kHz ${ui.backlight_pct}% (duty ${Math.floor((ui.backlight_pct * 255) / 100)}/255)`;
  } else if (act & ACT.RADIO_APPLY) {
    const lw = ui.mode === MODE.LW_TUNE && ui.view === VIEW.ANTENNA;
    if (lw || (ui.view === VIEW.MENU && ui.menu_cursor === MENU.LW_FREQ)) what = ` → SI4732 ${ui.lw_freq_khz} kHz`;
    else if (ui.view === VIEW.ANTENNA || (ui.view === VIEW.MENU && ui.menu_cursor === MENU.BFO)) what = ` → SI4732 BFO ${ui.bfo_hz} Hz`;
    else what = ` → ${L('głośność', 'volume', '音量')} ${ui.volume}/63 (SI4732 RX_VOLUME=${rxVolume()})`;
  } else {
    what = L(' (na granicy zakresu)', ' (at range limit)', '（已到范围极限）');
  }
  log('ui', `${L('Enkoder', 'Encoder', '旋钮')}: ${dir}${what}`, `rot${delta > 0 ? '+' : '-'}`);
  processActions(true);
  sim.dirty = true;
}

function applyButton(ev, source = '') {
  const before = ui.view;
  const label = focusLabel();
  const wasEditing = (ui.view === VIEW.MENU && ui.menu_editing) || (ui.view === VIEW.ECZAS_TAB && ui.eczas_editing);
  const act = uiButton(ui, ev);
  const draft = editDraftLabel(ui);
  const name = ev === BTN.LONG ? `${L('Długi klik', 'Long click', '长按')} (≥ ${ATS_ENC_LONG_PRESS_MS} ms)` : L('Krótki klik', 'Short click', '短按');
  let msg = `${name}${source ? ` [${source}]` : ''}`;
  if (before !== ui.view) msg += ` → ${L('ekran', 'screen', '界面')} ${viewNames()[ui.view]}`;
  else if (label && draft) msg += ` → ${label} (${L('EDYCJA', 'EDIT', '编辑')}: ${draft})`;
  else if (label && wasEditing && ev === BTN.LONG) msg += ` → ${label}: ${L('edycja anulowana', 'edit cancelled', '已取消编辑')}`;
  else if (label && wasEditing) msg += ` → ${label}: ${act ? L('zatwierdzono', 'confirmed', '已确认') : L('bez zmian', 'unchanged', '无变化')}`;
  else if (label && ev === BTN.SHORT) msg += ` → ${label}`;
  log('ui', msg);
  processActions();
  pressAnim();
  clickSound(true);
  sim.dirty = true;
}

/** One physical detent = one full quadrature cycle fed through the firmware encoder state machine. */
function detent(dir) {
  const seq = dir > 0 ? CW : CCW;
  for (const [a, b] of seq) {
    const step = encoderUpdateQuad(enc, a, b);
    if (step) applyRotate(step);
  }
  sim.angle += dir * DETENT_DEG;
  knobCap.style.transform = `rotate(${sim.angle}deg)`;
  knob.classList.add('tick');
  clearTimeout(detent.timer);
  detent.timer = setTimeout(() => knob.classList.remove('tick'), 90);
  clickSound(false);
  if (navigator.vibrate && detent.touch) navigator.vibrate(4);
}

function pressAnim() {
  knob.classList.add('pressed');
  clearTimeout(pressAnim.timer);
  pressAnim.timer = setTimeout(() => {
    if (!btn.down) knob.classList.remove('pressed');
  }, 120);
}

/* ===================== Encoder push button (real debounce + 650 ms long press) ===================== */

const btn = { down: false, suppressShort: false, doneUntil: 0 };

function nowMs() {
  return Math.floor(performance.now());
}

function pollButton() {
  const ev = encoderUpdateBtn(enc, btn.down, nowMs());
  if (ev === BTN.SHORT) {
    if (!btn.suppressShort) applyButton(BTN.SHORT, L('pokrętło', 'knob', '旋钮'));
    btn.suppressShort = false;
  } else if (ev === BTN.LONG) {
    applyButton(BTN.LONG, L('pokrętło', 'knob', '旋钮'));
    btn.doneUntil = performance.now() + 350;
  }
  let p = 0;
  if (btn.down && enc.btn_stable && !enc.long_fired) {
    p = Math.min(1, (nowMs() - enc.btn_press_start_ms) / ATS_ENC_LONG_PRESS_MS);
  }
  const done = performance.now() < btn.doneUntil || (btn.down && enc.long_fired);
  ring.style.strokeDasharray = done ? '100 100' : `${(p * 100).toFixed(1)} 100`;
  ring.classList.toggle('done', done);
}

/* ===================== Telemetry engine ===================== */

const FROZEN_TIME = polishLocalTime(Date.UTC(2026, 11, 1, 11, 34, 56) / 1000);

function walk(v, amp) {
  return params.noise ? v * 0.88 + (Math.random() - 0.5) * amp : 0;
}

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

const monoS = () => Math.floor(performance.now() / 1000);
const nowPosix = () => Date.now() / 1000 + sim.clockOffsetS;
const mmss = (s) => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;

/** One verified PCSK-225 frame (CRC OK) — exactly what ends the xx:57 listen window. */
function verifiedFrame(manual = false) {
  sim.fixSeq = (sim.fixSeq + 1) >>> 0;
  sim.lastFixPosix = nowPosix();
  if (!sim.timeSet) {
    sim.timeSet = true;
    log('hw', L('Dekoder PCSK-225: ramka OK → zegar ustawiony (SYNCHR.)', 'PCSK-225 decoder: frame OK → clock set (SYNCHR.)', 'PCSK-225 解码器：帧正确 → 时钟已设置（SYNCHR.）'));
  } else if (manual) {
    log('hw', L('Dekoder PCSK-225: zweryfikowana ramka (CRC OK) → zegar dosynchronizowany', 'PCSK-225 decoder: verified frame (CRC OK) → clock resynchronized', 'PCSK-225 解码器：已校验帧（CRC OK）→ 时钟已重新同步'));
  }
}

/** Port of ats_sync_poll() (main.c): hourly xx:57 time-listen window on ATS-Mini V4. */
function runSyncScheduler(t) {
  const posix = nowPosix();
  const s = sim.sched;
  const ev = syncSchedStep(s, {
    wifi_user_on: ui.wifi_on,
    has_time: tel.has_time,
    minute: t.minute,
    second: t.second,
    mono_s: monoS(),
    fix_seq: sim.fixSeq,
    fix_age_s: sim.lastFixPosix === null ? ATS_SYNC_FIX_AGE_NONE : Math.max(0, Math.floor(posix - sim.lastFixPosix)),
  });
  if (ev === SYNC_EV.ENTER) {
    sim.wifiPhase = WIFI.OFF;
    sim.acq = 0;
    log('net', L(`NASŁUCH CZASU (xx:57): Wi-Fi + HTTP/NTP wstrzymane, ADC2 (IO11) nasłuchuje 225 kHz — Wi-Fi za ${mmss(s.rem_s)}`, `TIME LISTEN (xx:57): Wi-Fi + HTTP/NTP paused, ADC2 (IO11) listens to 225 kHz — Wi-Fi in ${mmss(s.rem_s)}`, `授时接收（xx:57）：Wi-Fi + HTTP/NTP 已暂停，ADC2（IO11）接收 225 kHz——Wi-Fi ${mmss(s.rem_s)} 后恢复`));
  } else if (ev === SYNC_EV.EXIT_FIX || ev === SYNC_EV.EXIT_TIMEOUT) {
    log('net', ev === SYNC_EV.EXIT_FIX
      ? L('Okno nasłuchu: nowa ramka PCSK-225 (CRC OK) → Wi-Fi + HTTP/NTP wznowione (Stratum 1)', 'Listen window: new PCSK-225 frame (CRC OK) → Wi-Fi + HTTP/NTP resumed (Stratum 1)', '接收窗口：收到新的 PCSK-225 帧（CRC OK）→ Wi-Fi + HTTP/NTP 已恢复（Stratum 1）')
      : L('Okno nasłuchu: pełna godzina (xx:00:00) → Wi-Fi + HTTP/NTP wznowione', 'Listen window: full hour (xx:00:00) → Wi-Fi + HTTP/NTP resumed', '接收窗口：整点（xx:00:00）→ Wi-Fi + HTTP/NTP 已恢复'));
    startWifi();
  } else if (ev === SYNC_EV.CANCEL) {
    log('net', L('Okno nasłuchu anulowane: Wi-Fi WYŁ przez użytkownika (ADC2 pracuje dalej)', 'Listen window cancelled: Wi-Fi turned OFF by the user (ADC2 keeps running)', '接收窗口已取消：用户关闭了 Wi-Fi（ADC2 继续工作）'));
  }
  tel.wifi_sync_window = s.active;
  tel.wifi_sync_rem_s = s.active ? s.rem_s : 0;
  tel.wifi_sync_auto = ui.wifi_on;
}

function updateTelemetry(dtS) {
  const nz = sim.nz;
  nz.cnr = walk(nz.cnr, 0.5);
  nz.rssi = walk(nz.rssi, 1.6);
  nz.snr = walk(nz.snr, 1.4);
  nz.adc = walk(nz.adc, 2.5);
  nz.fif = walk(nz.fif, 0.25);

  tel.si4732_ok = params.si === true;
  refreshDerivedRadio();
  tel.panel_name = 'ST7789';
  tel.wifi_ssid = ATS_DEFAULT_HOSTNAME;

  tel.has_time = sim.timeSet;
  const t = params.live ? polishLocalTime(nowPosix()) : FROZEN_TIME;
  Object.assign(tel, {
    year: t.year, month: t.month, day: t.day, hour: t.hour, minute: t.minute, second: t.second, is_cest: t.is_cest,
  });

  // Hourly xx:57 listen window: Wi-Fi paused, ADC2 (IO11) listens; resumes on a fix or at xx:00:00
  runSyncScheduler(t);
  const listening = tel.wifi_sync_window;

  // Wi-Fi: connecting -> connected; ADC2 is paused while Wi-Fi is on (ESP32-S3 ADC2/Wi-Fi arbitration)
  const now = performance.now();
  if (ui.wifi_on && !listening && sim.wifiPhase === WIFI.OFF) startWifi();
  if ((!ui.wifi_on || listening) && sim.wifiPhase !== WIFI.OFF) sim.wifiPhase = WIFI.OFF;
  if (sim.wifiPhase === WIFI.CONNECTING && now - sim.wifiSince > 2200) {
    sim.wifiPhase = WIFI.CONNECTED;
    sim.ntpNext = now + 1200;
    log('net', `${L('Wi-Fi połączone', 'Wi-Fi connected', 'Wi-Fi 已连接')}: ${WIFI_IP} (${ATS_DEFAULT_HOSTNAME}) • HTTP :80 • NTP Stratum-1 :123`);
  }
  tel.wifi_state = sim.wifiPhase;
  tel.wifi_ip = sim.wifiPhase === WIFI.CONNECTED ? WIFI_IP : '';
  tel.ntp_active = sim.wifiPhase === WIFI.CONNECTED;
  tel.wifi_paused_adc = ui.wifi_on && !listening;
  if (tel.ntp_active && now >= sim.ntpNext) {
    tel.ntp_requests = (tel.ntp_requests + 1) >>> 0;
    sim.ntpNext = now + 1500 + Math.random() * 3500;
    log('net', `NTP: ${L('odpowiedź dla', 'reply to', '已应答')} 192.168.1.${20 + Math.floor(Math.random() * 30)} (${L('łącznie', 'total', '累计')} ${tel.ntp_requests})`, 'ntp');
  }

  tel.rssi_dbuv = clamp(Math.round(params.rssi + nz.rssi), 0, 75);
  tel.snr_db = clamp(Math.round(Math.min(params.snr, tel.rssi_dbuv) + nz.snr), 0, 40);
  tel.adc_rms_pct = params.adc > 0 ? clamp(Math.round(params.adc + nz.adc), 0, 100) : 0;

  // PCSK-225 decoder: needs SSB patch, IO11 audio and ADC2 running; BFO detuning costs CNR
  const decoding = tel.ssb_active && !tel.wifi_paused_adc && tel.adc_rms_pct >= 5;
  const bfoOff = ui.bfo_hz - SI4732_ECZAS_BFO_DEFAULT;
  let cnr;
  if (decoding) {
    cnr = params.cnr + nz.cnr;
    if (tel.adc_rms_pct < 15) cnr *= tel.adc_rms_pct / 15;
    if (Math.abs(bfoOff) > 30) cnr -= (Math.abs(bfoOff) - 30) * 0.15;
  } else {
    cnr = -1.5 + nz.cnr * 0.5;
  }
  cnr = Math.round(cnr * 100) / 100;
  tel.cnr_db = Math.fround(cnr);
  const good = decoding && cnr >= 8;
  const fair = decoding && cnr >= 3;
  sim.acq = clamp(sim.acq + (good ? dtS : fair ? 0 : -2 * dtS), 0, 8);
  tel.frame_sync = fair && sim.acq >= 2;
  tel.fix_ok = good && sim.acq >= 5;
  // PCSK-225 sends a verified frame every few seconds while the decoder holds FIX
  if (tel.fix_ok && now >= sim.nextFrameMs) {
    sim.nextFrameMs = now + 3000;
    verifiedFrame();
  }
  tel.f_if_hz = decoding && tel.frame_sync ? Math.fround(Math.round((988.7 + bfoOff + nz.fif) * 100) / 100) : 0;
  tel.has_time = sim.timeSet;

  tel.usb_power = params.usb;
  tel.vbat_mv = params.usb ? 4420 : batteryPctToMv(params.bat);
}
/* ===================== Rendering ===================== */

function renderLcd() {
  renderFrameRgb565(ui, tel, frame);
  // Perceived brightness of the PWM-dimmed backlight (10..100% duty)
  const perceived = 18 + 0.82 * ui.backlight_pct;
  rgb565ToImageData(frame, image.data, ui.rotate_180, perceived);
  g2d.putImageData(image, 0, 0);
}

function screenHint() {
  const names = viewNames();
  const rot = L('Obrót', 'Rotate', '旋转');
  const clk = L('Klik', 'Click', '单击');
  const lng = L('Długi', 'Long', '长按');
  const next = `${clk}: ${L('następny ekran', 'next screen', '下一界面')} • ${lng}: ${L('Menu', 'Menu', '菜单')}`;
  const edit = `${rot}: ${L('zmień', 'change', '修改')} • ${clk}: ${L('zatwierdź', 'confirm', '确认')} • ${lng}: ${L('anuluj', 'cancel', '取消')}`;
  const editing = L('EDYCJA', 'EDIT', '编辑');
  switch (ui.view) {
    case VIEW.CLOCK:
      return `${names[VIEW.CLOCK]} • ${rot}: ${L('głośność', 'volume', '音量')} • ${next}`;
    case VIEW.RADIO:
      return `${names[VIEW.RADIO]} • ${rot}: ${L('głośność', 'volume', '音量')} • ${next}`;
    case VIEW.ANTENNA:
      return ui.mode === MODE.LW_TUNE
        ? `${names[VIEW.ANTENNA]} • ${rot}: ${L('częstotliwość LW', 'LW frequency', '长波频率')} ±1 kHz • ${next}`
        : `${names[VIEW.ANTENNA]} • ${rot}: BFO ±5 Hz (±100 Hz) • ${next}`;
    case VIEW.MENU:
      return ui.menu_editing
        ? `${names[VIEW.MENU]} • ${editing} ${focusLabel()}: ${editDraftLabel(ui)} • ${edit}`
        : `${names[VIEW.MENU]} • ${focusLabel()} • ${rot}: ${L('wybór', 'select', '选择')} • ${clk}: ${L('edytuj/otwórz', 'edit/open', '编辑/打开')} • ${lng}: ${L('powrót', 'back', '返回')}`;
    default:
      return ui.eczas_editing
        ? `${names[VIEW.ECZAS_TAB]} • ${editing} ${focusLabel()}: ${editDraftLabel(ui)} • ${edit}`
        : `${names[VIEW.ECZAS_TAB]} • ${focusLabel()} • ${clk}: ${L('edytuj lub otwórz', 'edit or open', '编辑或打开')} • ${lng}: ${L('Menu', 'Menu', '菜单')}`;
  }
}

function row(dt, dd, cls = '') {
  return `<dt>${dt}</dt><dd class="${cls}">${dd}</dd>`;
}

const lastHtml = { si: '', esp: '' };

function setHtml(id, key, html) {
  if (lastHtml[key] !== html) {
    lastHtml[key] = html;
    $(id).innerHTML = html;
  }
}

function updateInspector() {
  const ssb = tel.ssb_active;
  const freq = tunedFreqKhz(ui, ssb);
  const sign = (v) => (v > 0 ? `+${v}` : `${v}`);
  const modeCls = ui.mode === MODE.ECZAS_SSB ? (ssb ? 'ok' : 'warn') : '';
  setHtml('insp-si', 'si', [
    row(L('Tryb', 'Mode', '模式'), `${siModeText()} • ${modeLabel(ui.mode, ui.lang)}`, modeCls),
    row(L('Częstotliwość', 'Frequency', '频率'), `${freq} kHz${ui.mode === MODE.ECZAS_SSB && ssb ? L(' (USB, nośna 225 kHz)', ' (USB, 225 kHz carrier)', '（USB，225 kHz 载波）') : ''}`),
    row('BFO', ssb ? `${sign(ui.bfo_hz)} Hz → ${L('ton', 'tone', '音调')} ${1000 + ui.bfo_hz} Hz` : `${sign(ui.bfo_hz)} Hz ${L('(nieaktywny w AM)', '(inactive in AM)', '（AM 下无效）')}`),
    row('RX_VOLUME', ui.mode === MODE.ECZAS_SSB && ssb && !ui.speaker_on ? `${SI4732_ECZAS_FIXED_VOL}/63 ${L('(stały poziom LOUT → IO11)', '(fixed LOUT level → IO11)', '（固定 LOUT 电平 → IO11）')}` : `${ui.volume}/63`),
    row(L('Głośnik AMP_EN', 'Speaker AMP_EN', '扬声器 AMP_EN'), `${onOff(ui.speaker_on)} (IO10 = ${ui.speaker_on ? 1 : 0})`, ui.speaker_on ? 'ok' : ''),
    row('RSQ', `RSSI ${tel.rssi_dbuv} dBµV • SNR ${tel.snr_db} dB`, tel.rssi_dbuv >= 35 ? 'ok' : tel.rssi_dbuv >= 20 ? 'warn' : 'bad'),
    row(L('Patch SSB', 'SSB patch', 'SSB 补丁'), tel.patch_loaded ? `${L('WGRANY (NVS)', 'LOADED (NVS)', '已加载（NVS）')} ${tel.patch_crc.toString(16).toUpperCase().padStart(8, '0')} ${tel.patch_bytes} B` : L('BRAK → fallback 225 kHz AM', 'NONE → 225 kHz AM fallback', '无 → 回退到 225 kHz AM'), tel.patch_loaded ? 'ok' : 'warn'),
    row(L('Patch AM', 'AM patch', 'AM 补丁'), tel.am_patch_loaded
      ? `${L('WGRANY (NVS)', 'LOADED (NVS)', '已加载（NVS）')} ${tel.am_patch_crc.toString(16).toUpperCase().padStart(8, '0')} ${tel.am_patch_bytes} B${tel.am_patch_active ? L(' • aktywny', ' • active', ' • 使用中') : ui.mode === MODE.ECZAS_SSB ? L(' • nieaktywny w PCSK-225', ' • inactive in PCSK-225', ' • PCSK-225 下未使用') : L(' • nieaktywny', ' • inactive', ' • 未使用')}`
      : L('BRAK', 'NONE', '无'), tel.am_patch_active ? 'ok' : (tel.am_patch_loaded ? 'warn' : '')),
    row('SI4732', tel.si4732_ok ? 'OK' : L('BŁĄD', 'ERROR', '故障'), tel.si4732_ok ? 'ok' : 'bad'),
  ].join(''));

  const pct = batteryMvToPct(tel.vbat_mv);
  const dec = tel.fix_ok ? ['SYNCHR.', 'ok'] : tel.frame_sync ? [L('ODBIÓR', 'RECEIVING', '接收中'), ''] : [L('SZUKAM', 'SEARCHING', '搜索中'), 'warn'];
  const wifiTxt = tel.wifi_sync_window
    ? L(`NASŁUCH CZASU 225 kHz • Wi-Fi + HTTP/NTP za ${mmss(tel.wifi_sync_rem_s)}`, `TIME LISTEN 225 kHz • Wi-Fi + HTTP/NTP in ${mmss(tel.wifi_sync_rem_s)}`, `授时接收 225 kHz • Wi-Fi + HTTP/NTP ${mmss(tel.wifi_sync_rem_s)} 后恢复`)
    : tel.wifi_state === WIFI.CONNECTED
      ? `STA ${WIFI_IP} • HTTP :80 • NTP :123 (${tel.ntp_requests} ${L('zapytań', 'requests', '次请求')})`
      : tel.wifi_state === WIFI.CONNECTING ? L('Łączenie… (start serwera)', 'Connecting… (server starting)', '连接中…（服务器启动）') : onOff(false);
  let syncTxt = L('nieaktywny (Wi-Fi WYŁ)', 'inactive (Wi-Fi OFF)', '未启用（Wi-Fi 关）');
  if (tel.wifi_sync_window) syncTxt = L(`TRWA • ${mmss(tel.wifi_sync_rem_s)} do wznowienia Wi-Fi`, `ACTIVE • ${mmss(tel.wifi_sync_rem_s)} until Wi-Fi resumes`, `进行中 • ${mmss(tel.wifi_sync_rem_s)} 后恢复 Wi-Fi`);
  else if (ui.wifi_on && tel.has_time) {
    const p2 = (n) => String(n % 24).padStart(2, '0');
    const h0 = tel.hour + (tel.minute >= 57 ? 1 : 0);
    syncTxt = L(`co godzinę • następne ${p2(h0)}:57–${p2(h0 + 1)}:00 (maks. 3 min)`, `hourly • next ${p2(h0)}:57–${p2(h0 + 1)}:00 (max 3 min)`, `每小时 • 下一次 ${p2(h0)}:57–${p2(h0 + 1)}:00（最长 3 分钟）`);
  } else if (ui.wifi_on) syncTxt = L('brak czasu → okno 3 min po 57 min pracy Wi-Fi', 'no time yet → 3 min window after 57 min of Wi-Fi', '尚无时间 → Wi-Fi 运行 57 分钟后开启 3 分钟窗口');
  setHtml('insp-esp', 'esp', [
    row('ADC2 IO11', tel.wifi_sync_window ? `${L('NASŁUCH CZASU', 'TIME LISTEN', '授时接收')} • 8 kS/s • ${tel.adc_rms_pct}%`
      : tel.wifi_paused_adc ? L('WSTRZYMANY (Wi-Fi)', 'PAUSED (Wi-Fi)', '已暂停（Wi-Fi）') : `${L('AKTYWNY', 'ACTIVE', '运行中')} • 8 kS/s • ${tel.adc_rms_pct}%`,
    tel.wifi_sync_window ? 'ok' : tel.wifi_paused_adc ? 'purple' : tel.adc_rms_pct >= 15 ? 'ok' : tel.adc_rms_pct >= 5 ? 'warn' : 'bad'),
    row(L('Dekoder PCSK-225', 'PCSK-225 decoder', 'PCSK-225 解码器'), `${dec[0]} • CNR ${tel.cnr_db.toFixed(1)} dB${tel.f_if_hz > 100 ? ` • IF ${tel.f_if_hz.toFixed(1)} Hz` : ''}`, dec[1]),
    row('Wi-Fi / HTTP / NTP', wifiTxt, tel.wifi_sync_window ? 'warn' : tel.wifi_state === WIFI.CONNECTED ? 'purple' : ui.wifi_on ? 'warn' : ''),
    row(L('Nasłuch czasu xx:57', 'xx:57 time listen', 'xx:57 授时接收'), syncTxt, tel.wifi_sync_window ? 'ok' : ''),
    row(L('Nazwa w sieci', 'Network name', '网络名称'), `${ATS_DEFAULT_HOSTNAME} (DHCP / SoftAP)`),
    row('DNR USB', onOff(ui.dnr_on), ui.dnr_on ? 'ok' : ''),
    row('Audio Web Serial (AUD)', ui.usb_audio_on ? `${onOff(true)} (µ-law 8 kS/s, ${L('tryb Monitor', 'Monitor mode', 'Monitor 模式')})` : onOff(false), ui.usb_audio_on ? 'ok' : ''),
    row(L('PWM podświetlenia 31,25 kHz', 'Backlight PWM 31.25 kHz', '背光 PWM 31.25 kHz'), `${ui.backlight_pct}% (duty ${Math.floor((ui.backlight_pct * 255) / 100)}/255)`),
    row('MADCTL', ui.rotate_180 ? '0x60 • 180°' : '0xA0 • 0°'),
    row(L('Enkoder', 'Encoder', '旋钮'), ui.enc_half_step ? L('Półkrok (±2)', 'Half step (±2)', '半步（±2）') : L('Pełny (±4)', 'Full (±4)', '全步（±4）')),
    row(L('Zasilanie', 'Power', '供电'), tel.usb_power ? 'USB-C (VBAT > 4,3 V)' : `${L('Bateria', 'Battery', '电池')} ${(tel.vbat_mv / 1000).toFixed(2)} V • ${pct}%`,
      tel.usb_power ? 'ok' : pct >= 35 ? '' : pct >= 15 ? 'warn' : 'bad'),
  ].join(''));

  const umi = usbModeResolve(ui.usb_mode, ui.usb_custom_mask);
  const custom = ui.usb_mode === USB_MODE.CUSTOM;
  const hex4 = (v) => v.toString(16).toUpperCase().padStart(4, '0');
  const usbState = tel.usb_reboot === USB_REBOOT.BOOTLOADER ? ['ROM bootloader • USB JTAG/serial 303A:1001', 'warn']
    : tel.usb_reboot === USB_REBOOT.MODE ? [L('Restart → ponowne wyliczenie USB…', 'Restart → USB re-enumeration…', '重启 → USB 重新枚举…'), 'warn'] : [L('Zamontowane (USB-OTG, Full-Speed)', 'Mounted (USB-OTG, Full-Speed)', '已挂载（USB-OTG，全速）'), 'ok'];
  setHtml('insp-usb', 'usb', [
    row(L('Tryb USB', 'USB mode', 'USB 模式'), `${umi.label_pl}${ui.usb_mode === USB_MODE.MONITOR ? L(' (domyślny)', ' (default)', '（默认）') : ''}${custom ? `: ${usbCustomFormat(ui.usb_custom_mask)} (${L('maska', 'mask', '掩码')} ${ui.usb_custom_mask})` : ''}`, umi.has_ncm ? 'ok' : ''),
    row('VID:PID', `${hex4(ECZAS_USB_VID)}:${hex4(umi.pid)} • bcdDevice 0x0300`),
    row(L('Produkt (iProduct)', 'Product (iProduct)', '产品（iProduct）'), umi.product),
    row(L('Profil', 'Profile', '配置'), custom ? `${umi.profile} (composite IAD, serial <MAC>${umi.serial_suffix})`
      : umi.has_ncm ? L('CDC-NCM (karta sieciowa USB, DHCP bez bramy i DNS)', 'CDC-NCM (USB network adapter, DHCP without gateway or DNS)', 'CDC-NCM（USB 网卡，DHCP 不提供网关和 DNS）') : L('CDC-ACM (CLI + telemetria)', 'CDC-ACM (CLI + telemetry)', 'CDC-ACM（CLI + 遥测）'), umi.has_ncm ? 'ok' : ''),
    row(L('Sterownik w PC', 'PC driver', '电脑驱动'), USB_HOST_DRIVERS()[ui.usb_mode] || USB_HOST_DRIVERS()[0]),
    row(L('Sieć USB', 'USB network', 'USB 网络'), umi.has_ncm
      ? `${ECZAS_USB_NET_IP}/24 • NTP Stratum 1 UDP:123 • http://${ECZAS_USB_NET_IP}/`
      : L('brak (Web Serial)', 'none (Web Serial)', '无（Web Serial）'), umi.has_ncm ? 'ok' : ''),
    row(L('Stan', 'State', '状态'), usbState[0], usbState[1]),
  ].join(''));

  $('tel-line').textContent = formatTelemetryLine(ui, tel);
  $('view-pill').textContent = t('screen_pill', { name: viewNames()[ui.view] });
  const hint = screenHint();
  if ($('screen-hint').textContent !== hint) $('screen-hint').textContent = hint;

  const badge = $('ant-badge');
  badge.textContent = t('ant_badge', { rssi: tel.rssi_dbuv });
  badge.classList.toggle('weak', tel.rssi_dbuv >= 20 && tel.rssi_dbuv < 35);
  badge.classList.toggle('none', tel.rssi_dbuv < 20);
  const led = $('pwr-led');
  led.classList.toggle('usb', tel.usb_power);
  led.classList.toggle('low', !tel.usb_power && pct < 15);
  document.querySelectorAll('[data-view]').forEach((b) => b.classList.toggle('active', Number(b.dataset.view) === ui.view));
}

let lastTick = performance.now();
let telAccum = 0;

function loop(now) {
  const dt = Math.min(0.5, (now - lastTick) / 1000);
  lastTick = now;
  telAccum += dt;
  pollButton();
  if (telAccum >= 0.1) {
    updateTelemetry(telAccum);
    telAccum = 0;
    sim.dirty = true;
  }
  if (sim.dirty && now - sim.lastRender >= 16) {
    renderLcd();
    sim.dirty = false;
    sim.lastRender = now;
  }
  if (now - sim.lastInspector >= 200) {
    updateInspector();
    sim.lastInspector = now;
  }
  requestAnimationFrame(loop);
}

/* ===================== Presets ===================== */

const PRESETS = {
  sync: {
    ui: { mode: MODE.ECZAS_SSB, view: VIEW.CLOCK, wifi_on: false, speaker_on: false, bfo_hz: SI4732_ECZAS_BFO_DEFAULT },
    params: { cnr: 14.5, adc: 55, rssi: 48, snr: 22, patch: true, live: true },
    acq: 8, timeSet: true,
  },
  jedynka: {
    ui: { mode: MODE.JEDYNKA_AM, view: VIEW.RADIO, wifi_on: false, speaker_on: true },
    params: { cnr: 14, adc: 55, rssi: 52, snr: 26, patch: true, noise: true },
    acq: 0, timeSet: true,
  },
  antenna: {
    ui: { mode: MODE.ECZAS_SSB, view: VIEW.ANTENNA, wifi_on: false, speaker_on: false, bfo_hz: SI4732_ECZAS_BFO_DEFAULT },
    params: { cnr: 5, adc: 12, rssi: 22, snr: 8, patch: true, noise: true },
    acq: 2, timeSet: true,
  },
  noio11: {
    ui: { mode: MODE.ECZAS_SSB, view: VIEW.ANTENNA, wifi_on: false, speaker_on: false },
    params: { cnr: 14, adc: 0, rssi: 46, snr: 20, patch: true },
    acq: 0, timeSet: false,
    note: () => L('Jedynka AM gra bez lutowania; dekoder PCSK-225 nie widzi sygnału na IO11 (BRAK IO11)', 'Jedynka AM plays without soldering; the PCSK-225 decoder sees no signal on IO11 (BRAK IO11)', 'Jedynka AM 无需焊接即可收听；PCSK-225 解码器在 IO11 上没有信号（BRAK IO11）'),
  },
  nopatch: {
    ui: { mode: MODE.ECZAS_SSB, view: VIEW.CLOCK, wifi_on: false, speaker_on: false },
    params: { cnr: 14, adc: 40, rssi: 46, snr: 20, patch: false },
    acq: 0, timeSet: false,
    note: () => L('Tryb PCSK-225 bez patcha: SI4732 strojony na 225 kHz AM (nie 224 kHz) — wgraj patch w Web Monitorze', 'PCSK-225 mode without the patch: SI4732 tuned to 225 kHz AM (not 224 kHz) — upload the patch in the Web Flasher', '无补丁的 PCSK-225 模式：SI4732 调谐在 225 kHz AM（而非 224 kHz）——请在 Web Flasher 中上传补丁'),
  },
  wifi: {
    ui: { mode: MODE.ECZAS_SSB, view: VIEW.CLOCK, wifi_on: true, speaker_on: false, bfo_hz: SI4732_ECZAS_BFO_DEFAULT },
    params: { cnr: 14.5, adc: 55, rssi: 48, snr: 22, patch: true },
    acq: 8, timeSet: true,
  },
  okno57: {
    ui: { mode: MODE.ECZAS_SSB, view: VIEW.CLOCK, wifi_on: true, speaker_on: false, bfo_hz: SI4732_ECZAS_BFO_DEFAULT },
    // CNR 4.5 dB: za słaby sygnał na pewny FIX — odliczanie biegnie do 15:00:00
    params: { cnr: 4.5, adc: 48, rssi: 44, snr: 18, patch: true, live: true },
    acq: 0, timeSet: true, clockLocal: [14, 57, 30], lastFixAgoS: 3500,
    note: () => L('Zegar 14:57:30 → okno nasłuchu do 15:00:00. Kliknij „Symuluj ramkę PCSK-225 (CRC OK)” lub podnieś CNR, aby Wi-Fi wróciło od razu.', 'Clock 14:57:30 → listen window until 15:00:00. Click “Simulate a PCSK-225 frame (CRC OK)” or raise the CNR to bring Wi-Fi back at once.', '时钟 14:57:30 → 接收窗口持续到 15:00:00。点击“模拟一帧 PCSK-225（CRC OK）”或提高 CNR，可让 Wi-Fi 立即恢复。'),
  },
};

function applyPreset(key) {
  const p = PRESETS[key];
  if (!p) return;
  const wasWifi = ui.wifi_on;
  Object.assign(ui, p.ui);
  ui.menu_editing = false;
  ui.eczas_editing = false;
  ui.prev_view = ui.view;
  Object.assign(params, p.params);
  if (p.params.si === undefined) params.si = true;
  if (p.params.amPatch === undefined) params.amPatch = false;
  sim.acq = p.acq;
  sim.timeSet = p.timeSet;
  sim.clockOffsetS = 0;
  sim.sched = createSyncSched();
  if (p.clockLocal) {
    const [h, m, s] = p.clockLocal;
    const t = polishLocalTime(Date.now() / 1000);
    sim.clockOffsetS = h * 3600 + m * 60 + s - (t.hour * 3600 + t.minute * 60 + t.second);
  }
  sim.lastFixPosix = p.timeSet ? nowPosix() - (p.lastFixAgoS ?? 0) : null;
  if (!ui.wifi_on) sim.wifiPhase = WIFI.OFF;
  log('ui', `${L('Scenariusz', 'Scenario', '场景')}: ${t(`preset_${key}_t`)}`);
  ui.pending_actions |= ACT.RADIO_APPLY;
  if (wasWifi !== ui.wifi_on) ui.pending_actions |= ACT.WIFI_TOGGLE;
  processActions();
  if (p.note) log('hw', p.note());
  document.querySelectorAll('[data-preset]').forEach((b) => b.classList.toggle('active', b.dataset.preset === key));
  syncControls();
  updateTelemetry(0);
  sim.dirty = true;
}

/* ===================== Controls ===================== */

const SLIDERS = [
  ['cnr', 'sl-cnr', 'out-cnr', (v) => `${v.toFixed(1)} dB`],
  ['adc', 'sl-adc', 'out-adc', (v) => `${v}%`],
  ['rssi', 'sl-rssi', 'out-rssi', (v) => `${v} dBµV`],
  ['snr', 'sl-snr', 'out-snr', (v) => `${v} dB`],
  ['bat', 'sl-bat', 'out-bat', (v) => `${v}% (${(batteryPctToMv(v) / 1000).toFixed(2)} V)`],
];
const TOGGLES = [
  ['patch', 'tg-patch'], ['amPatch', 'tg-am-patch'], ['live', 'tg-live'], ['noise', 'tg-noise'], ['usb', 'tg-usb'], ['si', 'tg-si'], ['click', 'tg-click'],
];

function syncControls() {
  for (const [k, id, out, fmt] of SLIDERS) {
    $(id).value = String(params[k]);
    $(out).textContent = fmt(Number(params[k]));
  }
  for (const [k, id] of TOGGLES) $(id).checked = !!params[k];
}

function bindControls() {
  for (const [k, id, out, fmt] of SLIDERS) {
    $(id).addEventListener('input', (e) => {
      params[k] = Number(e.target.value);
      $(out).textContent = fmt(params[k]);
      document.querySelectorAll('[data-preset]').forEach((b) => b.classList.remove('active'));
      sim.dirty = true;
    });
  }
  for (const [k, id] of TOGGLES) {
    $(id).addEventListener('change', (e) => {
      params[k] = e.target.checked;
      if (k === 'patch') {
        refreshDerivedRadio();
        log('hw', params.patch
          ? L('Patch SSB zapisany w NVS → SI4732 POWER_UP z patchem (224 kHz USB)', 'SSB patch saved to NVS → SI4732 POWER_UP with the patch (224 kHz USB)', 'SSB 补丁已保存到 NVS → SI4732 带补丁 POWER_UP（224 kHz USB）')
          : L('Patch SSB usunięty z NVS → PCSK-225 działa jako 225 kHz AM (fallback)', 'SSB patch removed from NVS → PCSK-225 runs as 225 kHz AM (fallback)', 'SSB 补丁已从 NVS 删除 → PCSK-225 以 225 kHz AM 运行（回退）'));
        ui.pending_actions |= ACT.RADIO_APPLY;
        processActions();
      } else if (k === 'amPatch') {
        refreshDerivedRadio();
        log('hw', params.amPatch
          ? L('Patch AM zapisany w NVS (slot AM, 8840 B). Aktywny w Jedynka AM i na falach długich. PCSK-225 nadal używa patcha SSB, a fallback bez patcha SSB zostaje przy stock AM.', 'AM patch saved to NVS (AM slot, 8840 B). Active in Jedynka AM and longwave. PCSK-225 still uses the SSB patch, and the no-SSB fallback stays on stock AM.', 'AM 补丁已保存到 NVS（AM 槽，8840 B）。在 Jedynka AM 和长波下使用。PCSK-225 仍使用 SSB 补丁，无 SSB 补丁时的回退仍用原厂 AM。')
          : L('Patch AM usunięty z NVS. Zegar PCSK-225 nadal używa patcha SSB.', 'AM patch removed from NVS. The PCSK-225 clock still uses the SSB patch.', 'AM 补丁已从 NVS 删除。PCSK-225 时钟仍使用 SSB 补丁。'));
        ui.pending_actions |= ACT.RADIO_APPLY;
        processActions();
      } else if (k === 'click' && params.click) {
        ensureAudio();
      } else if (k === 'si') {
        tel.si4732_ok = params.si === true;
        refreshDerivedRadio();
        log('hw', params.si
          ? L('SI4732 odpowiada → odbiór wraca', 'SI4732 responds → reception returns', 'SI4732 有响应 → 接收恢复')
          : L('SI4732 nie odpowiada → brak SSB i dekodowania PCSK-225', 'SI4732 does not respond → no SSB and no PCSK-225 decode', 'SI4732 无响应 → 无 SSB，也无法解码 PCSK-225'));
      }
      sim.dirty = true;
    });
  }

  document.querySelectorAll('[data-preset]').forEach((b) => b.addEventListener('click', () => applyPreset(b.dataset.preset)));

  document.querySelectorAll('[data-view]').forEach((b) => b.addEventListener('click', () => {
    const v = Number(b.dataset.view);
    if (v < VIEW.LIVE_COUNT) ui.prev_view = v;
    ui.view = v;
    ui.menu_editing = false;
    ui.eczas_editing = false;
    log('ui', `${L('Skok do ekranu', 'Jump to screen', '跳转到界面')} ${viewNames()[v]}`);
    sim.dirty = true;
  }));

  $('btn-left').addEventListener('click', () => detent(-1));
  $('btn-right').addEventListener('click', () => detent(1));
  $('btn-fix').addEventListener('click', () => {
    verifiedFrame(true);
    updateTelemetry(0);
    sim.dirty = true;
  });
  $('btn-short').addEventListener('click', () => applyButton(BTN.SHORT, L('przycisk', 'button', '按钮')));
  $('btn-long').addEventListener('click', () => applyButton(BTN.LONG, L('przycisk', 'button', '按钮')));

  document.querySelectorAll('[data-zoom]').forEach((b) => b.addEventListener('click', () => setZoom(b.dataset.zoom)));
  window.addEventListener('resize', () => {
    if (sim.zoom === 'fit') setZoom('fit');
  });
}

/* ===================== Zoom ===================== */

const RADIO_UNITS = 10 + 8 + 320 + 8 + 10 + 70 + 10 + 2;
const RADIO_UNITS_NARROW = 10 + 8 + 320 + 8 + 10 + 2;

function setZoom(z) {
  sim.zoom = z;
  let factor;
  if (z === 'fit') {
    const narrow = window.matchMedia('(max-width: 620px)').matches;
    const avail = stage.clientWidth - (narrow ? 10 : 26);
    factor = clamp(avail / (narrow ? RADIO_UNITS_NARROW : RADIO_UNITS), 0.5, 4);
    if (factor >= 2) factor = Math.floor(factor);
  } else {
    factor = Number(z);
  }
  stage.style.setProperty('--z', String(factor));
  document.querySelectorAll('[data-zoom]').forEach((b) => {
    const on = b.dataset.zoom === z;
    b.classList.toggle('active', on);
    b.setAttribute('aria-pressed', on ? 'true' : 'false');
  });
}

/* ===================== Knob: wheel, drag, press ===================== */

let wheelAcc = 0;

function onWheel(e) {
  e.preventDefault();
  detent.touch = false;
  let dy = e.deltaY;
  if (e.deltaMode === 1) dy *= 40;
  else if (e.deltaMode === 2) dy *= 800;
  if (Math.abs(dy) >= 50) {
    wheelAcc = 0;
    detent(Math.sign(dy));
    return;
  }
  wheelAcc += dy;
  if (Math.abs(wheelAcc) >= 50) {
    detent(Math.sign(wheelAcc));
    wheelAcc = 0;
  }
}

let drag = null;

function angleOf(e) {
  const r = knob.getBoundingClientRect();
  const cx = r.left + r.width / 2;
  const cy = r.top + r.height / 2;
  return { a: (Math.atan2(e.clientY - cy, e.clientX - cx) * 180) / Math.PI, d: Math.hypot(e.clientX - cx, e.clientY - cy) };
}

function bindKnob() {
  knob.addEventListener('wheel', onWheel, { passive: false });
  canvas.addEventListener('wheel', onWheel, { passive: false });

  knob.addEventListener('pointerdown', (e) => {
    if (e.button !== 0) return;
    e.preventDefault();
    knob.setPointerCapture(e.pointerId);
    knob.focus({ preventScroll: true });
    detent.touch = e.pointerType === 'touch';
    const { a } = angleOf(e);
    drag = { id: e.pointerId, last: a, acc: 0, rotated: false };
    btn.suppressShort = false;
    btn.down = true;
    knob.classList.add('pressed');
    ensureAudio();
    pollButton();
  });

  knob.addEventListener('pointermove', (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    const { a, d } = angleOf(e);
    let delta = a - drag.last;
    if (delta > 180) delta -= 360;
    if (delta < -180) delta += 360;
    drag.last = a;
    if (d < 6) return;
    drag.acc += delta;
    if (!drag.rotated && Math.abs(drag.acc) > 10 && !enc.long_fired) {
      drag.rotated = true;
      btn.suppressShort = true;
      btn.down = false;
    }
    if (!drag.rotated) return;
    while (drag.acc >= DETENT_DEG) {
      drag.acc -= DETENT_DEG;
      detent(1);
    }
    while (drag.acc <= -DETENT_DEG) {
      drag.acc += DETENT_DEG;
      detent(-1);
    }
  });

  const end = (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    drag = null;
    btn.down = false;
    knob.classList.remove('pressed');
    pollButton();
  };
  knob.addEventListener('pointerup', end);
  knob.addEventListener('pointercancel', end);
  knob.addEventListener('lostpointercapture', end);
  knob.addEventListener('contextmenu', (e) => e.preventDefault());
}

/* ===================== Keyboard ===================== */

const CLICKABLE = new Set(['BUTTON', 'A', 'SUMMARY']);

function isTextEntry(t) {
  if (t.isContentEditable || t.tagName === 'TEXTAREA' || t.tagName === 'SELECT') return true;
  return t.tagName === 'INPUT' && !['checkbox', 'radio', 'button'].includes(t.type);
}

function bindKeyboard() {
  document.addEventListener('keydown', (e) => {
    if (e.altKey || e.ctrlKey || e.metaKey) return;
    const t = e.target;
    const onKnob = t === knob;
    const onPage = t === document.body || t === document.documentElement || onKnob;
    const nativeActivate = !onKnob && (CLICKABLE.has(t.tagName) || (t.tagName === 'INPUT' && t.type === 'checkbox'));
    if (isTextEntry(t) && e.key !== 'Escape') return;
    if (nativeActivate && (e.key === 'Enter' || e.key === ' ')) return;
    detent.touch = false;
    switch (e.key) {
      case 'ArrowLeft':
      case 'ArrowUp':
        e.preventDefault();
        detent(-1);
        break;
      case 'ArrowRight':
      case 'ArrowDown':
        e.preventDefault();
        detent(1);
        break;
      case 'Enter':
        e.preventDefault();
        if (!e.repeat) applyButton(e.shiftKey ? BTN.LONG : BTN.SHORT, L('klawiatura', 'keyboard', '键盘'));
        break;
      case ' ':
        e.preventDefault();
        if (!e.repeat) applyButton(BTN.SHORT, L('klawiatura', 'keyboard', '键盘'));
        break;
      case 'Escape':
        if (!e.repeat) applyButton(BTN.LONG, L('klawiatura', 'keyboard', '键盘'));
        break;
      case 'Tab':
        if (onPage && !e.shiftKey) {
          e.preventDefault();
          if (!e.repeat) applyButton(BTN.LONG, L('klawiatura', 'keyboard', '键盘'));
        }
        break;
      default:
        break;
    }
  });
}

/* ===================== Boot ===================== */

function boot() {
  applySimTranslations();
  bindLangSwitch($('lang-switch'), () => lang, (next) => {
    lang = next;
    applySimTranslations();
    // The page switch also switches the simulated LCD (firmware: LANG PL|EN|ZH)
    ui.lang = LCD_LANG[next] ?? LCD_LANG.pl;
    log('hw', `${L('Język LCD', 'LCD language', '屏幕语言')} → ${langName(ui.lang)} (LANG ${langToken(ui.lang).toUpperCase()})`);
    sim.dirty = true;
    renderLcd();
    updateInspector();
  });
  log('hw', L('ESP32-S3 boot: ats_ui_init() → Jedynka AM, głośność 45, BFO -11 Hz, jasność 80%', 'ESP32-S3 boot: ats_ui_init() → Jedynka AM, volume 45, BFO -11 Hz, brightness 80%', 'ESP32-S3 启动：ats_ui_init() → Jedynka AM，音量 45，BFO -11 Hz，亮度 80%'));
  processActions();
  bindControls();
  bindKnob();
  bindKeyboard();
  setZoom(window.innerWidth < 980 ? 'fit' : '2');
  applyPreset('sync');
  renderLcd();
  updateInspector();
  requestAnimationFrame(loop);
}

boot();
