/*
 * ATS-Mini V4 (ESP32-S3 + SI4732) — pixel-exact JavaScript port of the
 * PCSK-225 firmware LCD UI (320×170 RGB565) and rotary encoder logic.
 *
 * Ground truth (1:1 ports, verified pixel-by-pixel against the real C code in CI):
 *   ESP32/firmware/src/ats_mini_font.{h,c}   — 5×10 UTF-8 bitmap font (Polish diacritics) + 11×10 CJK glyphs
 *   ESP32/firmware/src/ats_mini_ui.{h,c}     — encoder + UI state machine, labels, helpers
 *   ESP32/firmware/src/ats_mini_render.c     — RGB565 strip renderer (all 5 screens, PL / EN / 中文 texts)
 *   ESP32/firmware/src/usb_mode_proto.{h,c}  — 3 TinyUSB Plug-and-Play USB modes (Monitor / Zegar NTP / Własny + mask)
 *
 * Pure ES module: no DOM access, importable from Node (tests) and the browser.
 * UI state / telemetry objects use the exact C struct field names.
 */

/* ===================== Constants (ats_mini_ui.h / si4732_proto.h) ===================== */

export const ATS_LCD_W = 320;
export const ATS_LCD_H = 170;
export const ATS_LCD_STRIP_H = 17;
export const ATS_ENC_LONG_PRESS_MS = 650;
export const ATS_ENC_DEBOUNCE_MS = 25;
export const ATS_BFO_UI_MIN_HZ = -200;
export const ATS_BFO_UI_MAX_HZ = 200;
export const ATS_BFO_ANT_MIN_HZ = -100;
export const ATS_BFO_ANT_MAX_HZ = 100;
export const ATS_BFO_UI_STEP_HZ = 5;
export const ATS_MENU_VISIBLE_ROWS = 5;
export const ATS_ECZAS_VISIBLE_ROWS = 4;
export const ATS_CAL_VISIBLE_ROWS = 5;

export const SI4732_ECZAS_AM_KHZ = 225;
export const SI4732_ECZAS_SSB_KHZ = 224;
export const SI4732_ECZAS_BFO_DEFAULT = -11;
export const SI4732_ECZAS_FIXED_VOL = 58;
export const SI4732_VOL_MAX = 63;

export const MODE = Object.freeze({ ECZAS_SSB: 0, JEDYNKA_AM: 1, LW_TUNE: 2, COUNT: 3 });
/** LCD language (ats_lang_t): Polski (default) / English / 中文. */
export const LANG = Object.freeze({ PL: 0, EN: 1, ZH: 2, COUNT: 3 });
export const VIEW = Object.freeze({ CLOCK: 0, RADIO: 1, ANTENNA: 2, MENU: 3, ECZAS_TAB: 4, CAL: 5, LIVE_COUNT: 3, COUNT: 6 });
export const MENU = Object.freeze({
  ECZAS_TAB: 0, MODE: 1, WIFI: 2, DNR: 3, USB_MODE: 4, SPEAKER: 5, VOLUME: 6,
  BFO: 7, ANT_TUNE: 8, LW_FREQ: 9, BACKLIGHT: 10, ROTATION: 11, ENCODER: 12, LANG: 13, CAL: 14, BOOTLOADER: 15, BACK: 16,
  USB_NTP: 17, USB_AUDIO: 18, USB_NMEA: 19, COUNT: 20,
});
export const CAL = Object.freeze({
  LOCATOR: 0, LAT: 1, LON: 2, ANALOG: 3, PROP: 4, AUTO: 5, BACK: 6, COUNT: 7,
});
export const ECZAS = Object.freeze({
  HTTP_WIFI: 0, DNR: 1, USB_MODE: 2, SPEAKER: 3, OPEN_CLOCK: 4, OPEN_ANTENNA: 5, BACK: 6, COUNT: 7,
});
export const WIFI = Object.freeze({ OFF: 0, AP: 1, CONNECTING: 2, CONNECTED: 3 });
export const BTN = Object.freeze({ NONE: 0, SHORT: 1, LONG: 2 });
export const ACT = Object.freeze({
  NONE: 0,
  RADIO_APPLY: 1 << 0,
  BACKLIGHT_APPLY: 1 << 1,
  WIFI_TOGGLE: 1 << 2,
  DNR_TOGGLE: 1 << 3,
  USB_MODE_APPLY: 1 << 4,
  MODE_CHANGED: 1 << 5,
  SPEAKER_TOGGLE: 1 << 6,
  ROTATION_APPLY: 1 << 7,
  ENCODER_APPLY: 1 << 8,
  BOOTLOADER: 1 << 9,
  ANT_TUNE: 1 << 10,
  LANG_APPLY: 1 << 11,
  CAL_APPLY: 1 << 12,
});
/** Every ACT bit fits the 16-bit ats_ui_state_t.pending_actions (ATS_ACT_ALL_MASK). */
export const ATS_ACT_ALL_MASK = 0x1fff;
/** SI4732 ANTCAP: 0 = AUTO, 1..6143 manual (AN332 AM_TUNE_FREQ ARG4/ARG5). */
export const SI4732_ANTCAP_MAX = 6143;
/** Result of the last ANTCAP scan (ats_ant_result_t). */
export const ANT_RES = Object.freeze({ NONE: 0, MANUAL: 1, AUTO: 2, CANCEL: 3, FAIL: 4 });
export const USB_REBOOT = Object.freeze({ NONE: 0, MODE: 1, BOOTLOADER: 2 });

/* ===================== TinyUSB Plug-and-Play USB modes (usb_mode_proto.c) ===================== */

export const USB_MODE = Object.freeze({ MONITOR: 0, NTP: 1, CUSTOM: 2, COUNT: 3 });
export const ECZAS_USB_VID = 0x303a;
/** USB-NCM network of the Zegar NTP mode (no router / DNS in the DHCP offer). */
export const ECZAS_USB_NET_IP = '192.168.7.1';
const usbRow = (mode, token, cmd, label_pl, product, profile, serial_suffix, pid, has_cdc, has_ncm, has_uac, cdc_is_nmea) =>
  Object.freeze({ mode, token, cmd, label_pl, product, profile, serial_suffix, pid, has_cdc, has_ncm, has_uac, cdc_is_nmea });
export const USB_MODES = Object.freeze([
  usbRow(0, 'monitor', 'MONITOR', 'Monitor', 'PCSK-225 Monitor', 'CDC-ACM', '', 0x4001, true, false, false, false),
  usbRow(1, 'ntp', 'NTP', 'Zegar NTP', 'PCSK-225 Zegar NTP', 'CDC-NCM', 'NCM', 0x4002, false, true, false, false),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny', 'CUSTOM', 'K', 0x4003, false, false, false, false),
]);
/** Własny (USB_MODE_CUSTOM) function mask bits (usb_mode_proto.h USB_CUST_*). */
export const USB_CUST = Object.freeze({ NTP: 1, AUDIO: 2, NMEA: 4, ALL: 7, DEFAULT: 3, FALLBACK: 1, CONTROL: 5 });
/** ESP32-S3 OTG FS: 4 IN endpoints besides EP0 (ECZAS_USB_EP_IN_MAX). */
export const ECZAS_USB_EP_IN_MAX = 4;
/** Własny interface layouts indexed by the sanitized mask (USB_CUSTOM_MODES). */
export const USB_CUSTOM_MODES = Object.freeze([
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny', 'CUSTOM', 'K', 0x4003, false, false, false, false),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny NTP', 'CDC-NCM', 'K1', 0x4003, false, true, false, false),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny Radio', 'UAC1', 'K2', 0x4003, false, false, true, false),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny NTP+Radio', 'NCM+UAC1', 'K3', 0x4003, false, true, true, false),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny NMEA', 'CDC-ACM-NMEA', 'K4', 0x4003, true, false, false, true),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny NTP+NMEA', 'NCM+CDC-NMEA', 'K5', 0x4003, true, true, false, true),
  usbRow(2, 'custom', 'CUSTOM', 'Własny', 'PCSK-225 Wlasny Radio+NMEA', 'UAC1+CDC-NMEA', 'K6', 0x4003, true, false, true, true),
]);

export const usbModeSanitize = (m) => (Number.isInteger(m) && m >= 0 && m < USB_MODE.COUNT ? m : USB_MODE.MONITOR);
export const usbModeInfo = (m) => USB_MODES[usbModeSanitize(m)];
/** Port of usb_custom_in_eps(): NCM 2 IN, UAC1 1 IN, CDC-ACM NMEA 2 IN. */
export const usbCustomInEps = (mask) =>
  (mask & USB_CUST.NTP ? 2 : 0) + (mask & USB_CUST.AUDIO ? 1 : 0) + (mask & USB_CUST.NMEA ? 2 : 0);
/** Port of usb_custom_mask_valid(): 1, 3, 4, 5, 6 (a command channel, max 4 IN endpoints). */
export const usbCustomMaskValid = (mask) =>
  Number.isInteger(mask) && mask > 0 && (mask & ~USB_CUST.ALL) === 0 && (mask & USB_CUST.CONTROL) !== 0 &&
  usbCustomInEps(mask) <= ECZAS_USB_EP_IN_MAX;
/** Port of usb_custom_sanitize(): never empty, never Radio alone, never 5 IN endpoints. */
export function usbCustomSanitize(mask) {
  if (usbCustomMaskValid(mask)) return mask;
  if (!Number.isInteger(mask) || mask <= 0 || (mask & ~USB_CUST.ALL) !== 0) return USB_CUST.FALLBACK;
  let m = mask;
  if (usbCustomInEps(m) > ECZAS_USB_EP_IN_MAX) m &= ~USB_CUST.NMEA;
  if ((m & USB_CUST.CONTROL) === 0) m |= USB_CUST.NTP;
  return m;
}
/** Port of usb_custom_set(): last function / command channel stays on, NMEA <-> NTP partner drop on a 5-IN mask. */
export function usbCustomSet(mask, bit, on) {
  const cur = usbCustomSanitize(mask);
  const b = bit & USB_CUST.ALL;
  if (b === 0 || (b & (b - 1)) !== 0) return cur;
  if (!on) {
    const next = cur & ~b;
    return usbCustomMaskValid(next) ? next : cur;
  }
  let next = cur | b;
  if (!usbCustomMaskValid(next)) next &= b === USB_CUST.NMEA ? ~USB_CUST.NTP : ~USB_CUST.NMEA;
  return usbCustomSanitize(next);
}
/** Port of usb_custom_format(): "NTP+Radio+NMEA" ("-" when empty). */
export function usbCustomFormat(mask) {
  const parts = [];
  if (mask & USB_CUST.NTP) parts.push('NTP');
  if (mask & USB_CUST.AUDIO) parts.push('Radio');
  if (mask & USB_CUST.NMEA) parts.push('NMEA');
  return parts.length ? parts.join('+') : '-';
}
/** Port of usb_mode_resolve(): the interface layout really enumerated. */
export const usbModeResolve = (m, mask) =>
  usbModeSanitize(m) === USB_MODE.CUSTOM ? USB_CUSTOM_MODES[usbCustomSanitize(mask)] : usbModeInfo(m);
export const usbModeLabelPl = (m) => usbModeInfo(m).label_pl;
export const usbModeToken = (m) => usbModeInfo(m).token;
export function usbModeNext(m, delta) {
  const n = USB_MODE.COUNT;
  return (((usbModeSanitize(m) + delta) % n) + n) % n;
}

/* ===================== Font (ats_mini_font.c, byte-for-byte) ===================== */

export const ATS_FONT_W = 5;
export const ATS_FONT_H = 10;
export const ATS_FONT_ADV = 6;

const FONT_ASCII = [
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00], // 0x20 ' '
  [0x00, 0x00, 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04, 0x00], // 0x21 '!'
  [0x00, 0x00, 0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00], // 0x22 '"'
  [0x00, 0x00, 0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A, 0x00], // 0x23 '#'
  [0x00, 0x00, 0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04, 0x00], // 0x24 '$'
  [0x00, 0x00, 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03, 0x00], // 0x25 '%'
  [0x00, 0x00, 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D, 0x00], // 0x26 '&'
  [0x00, 0x00, 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00], // 0x27 '''
  [0x00, 0x00, 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02, 0x00], // 0x28 '('
  [0x00, 0x00, 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08, 0x00], // 0x29 ')'
  [0x00, 0x00, 0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00, 0x00], // 0x2A '*'
  [0x00, 0x00, 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00, 0x00], // 0x2B '+'
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x04, 0x08], // 0x2C ','
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00, 0x00], // 0x2D '-'
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00], // 0x2E '.'
  [0x00, 0x00, 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10, 0x00], // 0x2F '/'
  [0x00, 0x00, 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E, 0x00], // 0x30 '0'
  [0x00, 0x00, 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E, 0x00], // 0x31 '1'
  [0x00, 0x00, 0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F, 0x00], // 0x32 '2'
  [0x00, 0x00, 0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E, 0x00], // 0x33 '3'
  [0x00, 0x00, 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02, 0x00], // 0x34 '4'
  [0x00, 0x00, 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E, 0x00], // 0x35 '5'
  [0x00, 0x00, 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E, 0x00], // 0x36 '6'
  [0x00, 0x00, 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08, 0x00], // 0x37 '7'
  [0x00, 0x00, 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E, 0x00], // 0x38 '8'
  [0x00, 0x00, 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C, 0x00], // 0x39 '9'
  [0x00, 0x00, 0x00, 0x06, 0x06, 0x00, 0x06, 0x06, 0x00, 0x00], // 0x3A ':'
  [0x00, 0x00, 0x00, 0x06, 0x06, 0x00, 0x06, 0x04, 0x08, 0x00], // 0x3B ';'
  [0x00, 0x00, 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02, 0x00], // 0x3C '<'
  [0x00, 0x00, 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00, 0x00], // 0x3D '='
  [0x00, 0x00, 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08, 0x00], // 0x3E '>'
  [0x00, 0x00, 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04, 0x00], // 0x3F '?'
  [0x00, 0x00, 0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E, 0x00], // 0x40 '@'
  [0x00, 0x00, 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11, 0x00], // 0x41 'A'
  [0x00, 0x00, 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E, 0x00], // 0x42 'B'
  [0x00, 0x00, 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E, 0x00], // 0x43 'C'
  [0x00, 0x00, 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C, 0x00], // 0x44 'D'
  [0x00, 0x00, 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F, 0x00], // 0x45 'E'
  [0x00, 0x00, 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10, 0x00], // 0x46 'F'
  [0x00, 0x00, 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F, 0x00], // 0x47 'G'
  [0x00, 0x00, 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11, 0x00], // 0x48 'H'
  [0x00, 0x00, 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E, 0x00], // 0x49 'I'
  [0x00, 0x00, 0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C, 0x00], // 0x4A 'J'
  [0x00, 0x00, 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11, 0x00], // 0x4B 'K'
  [0x00, 0x00, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F, 0x00], // 0x4C 'L'
  [0x00, 0x00, 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11, 0x00], // 0x4D 'M'
  [0x00, 0x00, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11, 0x00], // 0x4E 'N'
  [0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E, 0x00], // 0x4F 'O'
  [0x00, 0x00, 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10, 0x00], // 0x50 'P'
  [0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D, 0x00], // 0x51 'Q'
  [0x00, 0x00, 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11, 0x00], // 0x52 'R'
  [0x00, 0x00, 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E, 0x00], // 0x53 'S'
  [0x00, 0x00, 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x00], // 0x54 'T'
  [0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E, 0x00], // 0x55 'U'
  [0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04, 0x00], // 0x56 'V'
  [0x00, 0x00, 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11, 0x00], // 0x57 'W'
  [0x00, 0x00, 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11, 0x00], // 0x58 'X'
  [0x00, 0x00, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04, 0x00], // 0x59 'Y'
  [0x00, 0x00, 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F, 0x00], // 0x5A 'Z'
  [0x00, 0x00, 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E, 0x00], // 0x5B '['
  [0x00, 0x00, 0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01, 0x00], // 0x5C '\'
  [0x00, 0x00, 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E, 0x00], // 0x5D ']'
  [0x00, 0x00, 0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00], // 0x5E '^'
  [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x00], // 0x5F '_'
  [0x00, 0x00, 0x08, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00], // 0x60 '`'
  [0x00, 0x00, 0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F, 0x00], // 0x61 'a'
  [0x00, 0x00, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x1E, 0x00], // 0x62 'b'
  [0x00, 0x00, 0x00, 0x00, 0x0E, 0x11, 0x10, 0x11, 0x0E, 0x00], // 0x63 'c'
  [0x00, 0x00, 0x01, 0x01, 0x0F, 0x11, 0x11, 0x11, 0x0F, 0x00], // 0x64 'd'
  [0x00, 0x00, 0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E, 0x00], // 0x65 'e'
  [0x00, 0x00, 0x06, 0x08, 0x1C, 0x08, 0x08, 0x08, 0x08, 0x00], // 0x66 'f'
  [0x00, 0x00, 0x00, 0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x0E], // 0x67 'g'
  [0x00, 0x00, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x11, 0x00], // 0x68 'h'
  [0x00, 0x00, 0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E, 0x00], // 0x69 'i'
  [0x00, 0x00, 0x02, 0x00, 0x06, 0x02, 0x02, 0x02, 0x12, 0x0C], // 0x6A 'j'
  [0x00, 0x00, 0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12, 0x00], // 0x6B 'k'
  [0x00, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E, 0x00], // 0x6C 'l'
  [0x00, 0x00, 0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x11, 0x00], // 0x6D 'm'
  [0x00, 0x00, 0x00, 0x00, 0x1E, 0x11, 0x11, 0x11, 0x11, 0x00], // 0x6E 'n'
  [0x00, 0x00, 0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E, 0x00], // 0x6F 'o'
  [0x00, 0x00, 0x00, 0x00, 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10], // 0x70 'p'
  [0x00, 0x00, 0x00, 0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x01], // 0x71 'q'
  [0x00, 0x00, 0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10, 0x00], // 0x72 'r'
  [0x00, 0x00, 0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E, 0x00], // 0x73 's'
  [0x00, 0x00, 0x04, 0x04, 0x0E, 0x04, 0x04, 0x05, 0x02, 0x00], // 0x74 't'
  [0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D, 0x00], // 0x75 'u'
  [0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04, 0x00], // 0x76 'v'
  [0x00, 0x00, 0x00, 0x00, 0x11, 0x15, 0x15, 0x15, 0x0A, 0x00], // 0x77 'w'
  [0x00, 0x00, 0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x00], // 0x78 'x'
  [0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x0E], // 0x79 'y'
  [0x00, 0x00, 0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F, 0x00], // 0x7A 'z'
  [0x00, 0x00, 0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02, 0x00], // 0x7B '{'
  [0x00, 0x00, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x00], // 0x7C '|'
  [0x00, 0x00, 0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08, 0x00], // 0x7D '}'
  [0x00, 0x00, 0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00, 0x00], // 0x7E '~'
];
const FONT_EXT = [
  [0x0104, [0x00, 0x00, 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x12, 0x03]], // Ą U+0104
  [0x0105, [0x00, 0x00, 0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F, 0x03]], // ą U+0105
  [0x0106, [0x02, 0x04, 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E, 0x00]], // Ć U+0106
  [0x0107, [0x00, 0x02, 0x04, 0x00, 0x0E, 0x11, 0x10, 0x11, 0x0E, 0x00]], // ć U+0107
  [0x0118, [0x00, 0x00, 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F, 0x03]], // Ę U+0118
  [0x0119, [0x00, 0x00, 0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E, 0x03]], // ę U+0119
  [0x0141, [0x00, 0x00, 0x08, 0x08, 0x0A, 0x1C, 0x08, 0x08, 0x0F, 0x00]], // Ł U+0141
  [0x0142, [0x00, 0x00, 0x04, 0x04, 0x06, 0x0C, 0x04, 0x04, 0x06, 0x00]], // ł U+0142
  [0x0143, [0x02, 0x04, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11, 0x00]], // Ń U+0143
  [0x0144, [0x00, 0x02, 0x04, 0x00, 0x1E, 0x11, 0x11, 0x11, 0x11, 0x00]], // ń U+0144
  [0x00D3, [0x02, 0x04, 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E, 0x00]], // Ó U+00D3
  [0x00F3, [0x00, 0x02, 0x04, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E, 0x00]], // ó U+00F3
  [0x015A, [0x02, 0x04, 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E, 0x00]], // Ś U+015A
  [0x015B, [0x00, 0x02, 0x04, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E, 0x00]], // ś U+015B
  [0x0179, [0x02, 0x04, 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F, 0x00]], // Ź U+0179
  [0x017A, [0x00, 0x02, 0x04, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F, 0x00]], // ź U+017A
  [0x017B, [0x04, 0x00, 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F, 0x00]], // Ż U+017B
  [0x017C, [0x00, 0x00, 0x04, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F, 0x00]], // ż U+017C
  [0x00B0, [0x00, 0x00, 0x0E, 0x0A, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00]], // ° U+00B0
  [0x00B1, [0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00, 0x1F, 0x00, 0x00]], // ± U+00B1
  [0x00B5, [0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x1E, 0x10]], // µ U+00B5
  [0x2192, [0x00, 0x00, 0x00, 0x04, 0x02, 0x1F, 0x02, 0x04, 0x00, 0x00]], // → U+2192
  [0x2190, [0x00, 0x00, 0x00, 0x04, 0x08, 0x1F, 0x08, 0x04, 0x00, 0x00]], // ← U+2190
  [0x2022, [0x00, 0x00, 0x00, 0x00, 0x0E, 0x0E, 0x0E, 0x00, 0x00, 0x00]], // • U+2022
];

/** 11×10 Simplified Chinese glyphs (bit 10 = x=0), port of FONT_CJK in ats_mini_font.c. */
// BEGIN GENERATED CJK FONT (ESP32/firmware/scripts/gen_cjk_font.py)
const FONT_CJK = [
  [0x4E00, [0x000, 0x000, 0x000, 0x000, 0x000, 0x7FF, 0x000, 0x000, 0x000, 0x000]], // 一
  [0x4E01, [0x7FF, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x0E0]], // 丁
  [0x4E09, [0x3FE, 0x000, 0x000, 0x000, 0x1FC, 0x000, 0x000, 0x000, 0x000, 0x7FF]], // 三
  [0x4E0A, [0x040, 0x040, 0x07E, 0x040, 0x040, 0x040, 0x040, 0x040, 0x040, 0x7FF]], // 上
  [0x4E2D, [0x020, 0x3FE, 0x222, 0x222, 0x222, 0x3FE, 0x222, 0x020, 0x020, 0x020]], // 中
  [0x4E49, [0x222, 0x204, 0x104, 0x088, 0x050, 0x020, 0x050, 0x088, 0x104, 0x603]], // 义
  [0x4E8C, [0x000, 0x3FE, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x7FF]], // 二
  [0x4E94, [0x7FE, 0x040, 0x040, 0x3FC, 0x084, 0x084, 0x084, 0x104, 0x104, 0x7FF]], // 五
  [0x4EAE, [0x7FF, 0x000, 0x1FC, 0x104, 0x1FC, 0x000, 0x7FF, 0x401, 0x1F8, 0x607]], // 亮
  [0x4EF6, [0x108, 0x148, 0x248, 0x27F, 0x688, 0x208, 0x2FF, 0x208, 0x208, 0x208]], // 件
  [0x4F20, [0x088, 0x17E, 0x310, 0x5FF, 0x120, 0x13E, 0x102, 0x134, 0x10C, 0x102]], // 传
  [0x4F59, [0x050, 0x088, 0x104, 0x6FB, 0x020, 0x3FE, 0x020, 0x124, 0x222, 0x461]], // 余
  [0x4F5C, [0x0A0, 0x0A0, 0x13F, 0x150, 0x310, 0x51E, 0x110, 0x11F, 0x110, 0x110]], // 作
  [0x4F73, [0x088, 0x088, 0x13E, 0x308, 0x57F, 0x100, 0x108, 0x13E, 0x108, 0x17F]], // 佳
  [0x4FE1, [0x2FF, 0x200, 0x67E, 0x200, 0x27E, 0x200, 0x27E, 0x242, 0x27E, 0x242]], // 信
  [0x505C, [0x0FF, 0x100, 0x13E, 0x322, 0x53E, 0x100, 0x17F, 0x141, 0x13E, 0x118]], // 停
  [0x5165, [0x180, 0x020, 0x020, 0x050, 0x050, 0x088, 0x088, 0x104, 0x202, 0x401]], // 入
  [0x5168, [0x020, 0x050, 0x088, 0x104, 0x603, 0x1FC, 0x020, 0x3FE, 0x020, 0x7FF]], // 全
  [0x516D, [0x040, 0x020, 0x7FF, 0x000, 0x088, 0x084, 0x102, 0x102, 0x201, 0x401]], // 六
  [0x5170, [0x104, 0x084, 0x088, 0x3FE, 0x000, 0x1FC, 0x000, 0x000, 0x000, 0x7FF]], // 兰
  [0x5173, [0x104, 0x088, 0x3FE, 0x020, 0x7FF, 0x020, 0x050, 0x088, 0x104, 0x603]], // 关
  [0x5185, [0x020, 0x3FE, 0x222, 0x252, 0x24A, 0x28A, 0x202, 0x202, 0x202, 0x20E]], // 内
  [0x51FA, [0x020, 0x222, 0x3FE, 0x020, 0x020, 0x421, 0x421, 0x421, 0x7FF, 0x001]], // 出
  [0x51FB, [0x020, 0x3FE, 0x020, 0x7FF, 0x020, 0x222, 0x222, 0x222, 0x3FE, 0x002]], // 击
  [0x5207, [0x100, 0x13F, 0x1C9, 0x709, 0x109, 0x109, 0x151, 0x191, 0x121, 0x046]], // 切
  [0x522B, [0x3F1, 0x215, 0x3F5, 0x085, 0x7F5, 0x095, 0x115, 0x111, 0x211, 0x4E3]], // 别
  [0x5230, [0x001, 0x7F1, 0x105, 0x225, 0x7F5, 0x095, 0x7F5, 0x085, 0x0F1, 0x703]], // 到
  [0x52A0, [0x100, 0x10F, 0x7E9, 0x129, 0x129, 0x129, 0x129, 0x229, 0x22F, 0x4C9]], // 加
  [0x52A1, [0x080, 0x1FC, 0x288, 0x070, 0x18C, 0x643, 0x3FC, 0x084, 0x104, 0x218]], // 务
  [0x52A8, [0x388, 0x01F, 0x7C9, 0x109, 0x209, 0x289, 0x449, 0x7D1, 0x011, 0x026]], // 动
  [0x534A, [0x020, 0x124, 0x0A8, 0x020, 0x3FE, 0x020, 0x7FF, 0x020, 0x020, 0x020]], // 半
  [0x5355, [0x104, 0x088, 0x3FE, 0x222, 0x3FE, 0x222, 0x3FE, 0x020, 0x7FF, 0x020]], // 单
  [0x539F, [0x3FF, 0x220, 0x2FE, 0x282, 0x2FE, 0x282, 0x2FE, 0x254, 0x292, 0x531]], // 原
  [0x53D6, [0x7E0, 0x25E, 0x3CA, 0x24A, 0x3CA, 0x24A, 0x264, 0x7C4, 0x04A, 0x051]], // 取
  [0x53E3, [0x3FE, 0x202, 0x202, 0x202, 0x202, 0x202, 0x202, 0x202, 0x3FE, 0x202]], // 口
  [0x53F0, [0x040, 0x080, 0x104, 0x202, 0x7FF, 0x001, 0x3FE, 0x202, 0x3FE, 0x202]], // 台
  [0x53F7, [0x1FC, 0x104, 0x1FC, 0x000, 0x7FF, 0x080, 0x100, 0x1FE, 0x002, 0x00C]], // 号
  [0x540C, [0x3FF, 0x201, 0x2FD, 0x201, 0x2FD, 0x285, 0x2FD, 0x201, 0x201, 0x207]], // 同
  [0x540E, [0x00E, 0x1F0, 0x100, 0x1FF, 0x100, 0x17F, 0x141, 0x241, 0x27F, 0x441]], // 后
  [0x542F, [0x010, 0x1FF, 0x101, 0x1FF, 0x100, 0x1FF, 0x181, 0x281, 0x2FF, 0x481]], // 启
  [0x5668, [0x3DE, 0x3DE, 0x024, 0x7FF, 0x050, 0x18C, 0x603, 0x3DE, 0x252, 0x3DE]], // 器
  [0x566A, [0x03E, 0x722, 0x53E, 0x500, 0x577, 0x577, 0x508, 0x77F, 0x51C, 0x049]], // 噪
  [0x56DB, [0x3FF, 0x249, 0x249, 0x249, 0x249, 0x287, 0x301, 0x201, 0x3FF, 0x201]], // 四
  [0x56DE, [0x3FF, 0x201, 0x279, 0x249, 0x249, 0x279, 0x201, 0x201, 0x3FF, 0x201]], // 回
  [0x56FA, [0x7FF, 0x421, 0x5FD, 0x421, 0x4F9, 0x489, 0x4F9, 0x401, 0x7FF, 0x401]], // 固
  [0x56FE, [0x7FF, 0x441, 0x4F9, 0x589, 0x471, 0x78F, 0x461, 0x4C1, 0x431, 0x7FF]], // 图
  [0x5728, [0x040, 0x7FF, 0x080, 0x088, 0x108, 0x308, 0x53E, 0x108, 0x108, 0x17F]], // 在
  [0x58F0, [0x7FF, 0x020, 0x3FE, 0x000, 0x3FE, 0x222, 0x3FE, 0x202, 0x200, 0x400]], // 声
  [0x5907, [0x1FC, 0x288, 0x070, 0x18C, 0x603, 0x1FC, 0x124, 0x1FC, 0x124, 0x1FC]], // 备
  [0x590D, [0x1FF, 0x200, 0x5FE, 0x1FE, 0x1FE, 0x080, 0x1FE, 0x284, 0x078, 0x387]], // 复
  [0x5929, [0x3FE, 0x020, 0x020, 0x7FF, 0x020, 0x050, 0x050, 0x088, 0x104, 0x603]], // 天
  [0x5B50, [0x1FC, 0x008, 0x010, 0x020, 0x7FF, 0x020, 0x020, 0x020, 0x020, 0x0E0]], // 子
  [0x5B9A, [0x020, 0x7FF, 0x401, 0x000, 0x7FF, 0x120, 0x13E, 0x120, 0x2A0, 0x47F]], // 定
  [0x5C06, [0x110, 0x11E, 0x522, 0x354, 0x108, 0x132, 0x1FF, 0x302, 0x522, 0x10E]], // 将
  [0x5C4F, [0x3FF, 0x201, 0x3FF, 0x242, 0x224, 0x2FF, 0x224, 0x3FF, 0x244, 0x484]], // 屏
  [0x5DE5, [0x3FE, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x020, 0x7FF]], // 工
  [0x5DF2, [0x3FE, 0x002, 0x202, 0x202, 0x3FE, 0x200, 0x200, 0x201, 0x201, 0x1FF]], // 已
  [0x5E27, [0x104, 0x7C7, 0x544, 0x55F, 0x551, 0x555, 0x5D5, 0x115, 0x10A, 0x111]], // 帧
  [0x5E38, [0x124, 0x0A8, 0x7FF, 0x401, 0x1FC, 0x104, 0x1FC, 0x020, 0x3FE, 0x226]], // 常
  [0x5E55, [0x7FF, 0x088, 0x3FE, 0x222, 0x3FE, 0x080, 0x7FF, 0x124, 0x3FE, 0x12C]], // 幕
  [0x5E73, [0x3FE, 0x020, 0x222, 0x122, 0x124, 0x020, 0x7FF, 0x020, 0x020, 0x020]], // 平
  [0x5EA6, [0x3FF, 0x244, 0x3FF, 0x27C, 0x200, 0x2FE, 0x242, 0x224, 0x218, 0x4E7]], // 度
  [0x5F00, [0x3FE, 0x088, 0x088, 0x088, 0x7FF, 0x088, 0x088, 0x108, 0x108, 0x208]], // 开
  [0x5F0F, [0x00A, 0x009, 0x7FF, 0x008, 0x3E8, 0x088, 0x084, 0x085, 0x0F3, 0x701]], // 式
  [0x5F31, [0x3CF, 0x041, 0x3CF, 0x208, 0x3CF, 0x451, 0x145, 0x249, 0x451, 0x186]], // 弱
  [0x5F55, [0x3FC, 0x004, 0x1FC, 0x004, 0x7FF, 0x222, 0x174, 0x0A8, 0x623, 0x060]], // 录
  [0x5F85, [0x088, 0x108, 0x23E, 0x488, 0x17F, 0x304, 0x57F, 0x124, 0x114, 0x11C]], // 待
  [0x5FAE, [0x122, 0x2AA, 0x4AB, 0x1FD, 0x209, 0x675, 0x275, 0x25A, 0x255, 0x289]], // 微
  [0x6062, [0x120, 0x17F, 0x5A0, 0x525, 0x556, 0x154, 0x144, 0x14A, 0x192, 0x121]], // 恢
  [0x624B, [0x01E, 0x3E0, 0x020, 0x3FE, 0x020, 0x7FF, 0x020, 0x020, 0x020, 0x0E0]], // 手
  [0x6253, [0x100, 0x13F, 0x7C4, 0x104, 0x1C4, 0x704, 0x104, 0x104, 0x104, 0x31C]], // 打
  [0x626B, [0x100, 0x13F, 0x7C1, 0x11F, 0x1C1, 0x701, 0x101, 0x101, 0x13F, 0x301]], // 扫
  [0x626C, [0x13E, 0x104, 0x7C8, 0x110, 0x13F, 0x715, 0x129, 0x149, 0x111, 0x326]], // 扬
  [0x6309, [0x108, 0x13F, 0x7A1, 0x108, 0x1BF, 0x712, 0x112, 0x10C, 0x112, 0x361]], // 按
  [0x6362, [0x110, 0x11C, 0x124, 0x7C8, 0x13E, 0x72A, 0x17F, 0x114, 0x122, 0x341]], // 换
  [0x6388, [0x203, 0x2FC, 0x251, 0x72A, 0x2FF, 0x281, 0x37E, 0x642, 0x224, 0x6C3]], // 授
  [0x63A5, [0x110, 0x17F, 0x7A2, 0x114, 0x17F, 0x188, 0x77F, 0x132, 0x10C, 0x373]], // 接
  [0x63A7, [0x210, 0x208, 0x27F, 0x741, 0x214, 0x222, 0x341, 0x63E, 0x208, 0x67F]], // 控
  [0x63CF, [0x122, 0x17F, 0x122, 0x780, 0x17F, 0x1C9, 0x77F, 0x149, 0x17F, 0x341]], // 描
  [0x641C, [0x12B, 0x149, 0x7EB, 0x17F, 0x188, 0x77F, 0x121, 0x112, 0x10C, 0x373]], // 搜
  [0x6536, [0x090, 0x49F, 0x4A2, 0x4D2, 0x492, 0x594, 0x688, 0x494, 0x0A2, 0x0C1]], // 收
  [0x6539, [0x790, 0x09F, 0x0A2, 0x7D2, 0x412, 0x414, 0x488, 0x514, 0x622, 0x441]], // 改
  [0x6587, [0x020, 0x7FF, 0x104, 0x088, 0x088, 0x050, 0x020, 0x050, 0x18C, 0x603]], // 文
  [0x65AD, [0x081, 0x2AE, 0x5C8, 0x7EF, 0x48A, 0x5CA, 0x6AA, 0x48A, 0x7EA, 0x012]], // 断
  [0x65B0, [0x081, 0x3EE, 0x228, 0x14F, 0x7EA, 0x08A, 0x3EA, 0x2AA, 0x492, 0x1A2]], // 新
  [0x65CB, [0x110, 0x090, 0x01F, 0x7A0, 0x25F, 0x205, 0x3D4, 0x257, 0x254, 0x5AF]], // 旋
  [0x65E0, [0x3FE, 0x020, 0x020, 0x7FF, 0x050, 0x050, 0x090, 0x111, 0x211, 0x40F]], // 无
  [0x65E5, [0x3FE, 0x202, 0x202, 0x3FE, 0x202, 0x202, 0x202, 0x202, 0x3FE, 0x202]], // 日
  [0x65F6, [0x002, 0x782, 0x4BF, 0x782, 0x492, 0x48A, 0x48A, 0x782, 0x482, 0x00E]], // 时
  [0x661F, [0x3FE, 0x202, 0x3FE, 0x202, 0x3FE, 0x220, 0x3FE, 0x420, 0x1FC, 0x7FF]], // 星
  [0x6682, [0x106, 0x7D8, 0x3DF, 0x7D2, 0x0A2, 0x1FC, 0x104, 0x1FC, 0x104, 0x1FC]], // 暂
  [0x66F4, [0x7FF, 0x020, 0x3FE, 0x222, 0x3FE, 0x222, 0x3FE, 0x120, 0x0C0, 0x73F]], // 更
  [0x6700, [0x1FC, 0x104, 0x1FC, 0x104, 0x7FF, 0x240, 0x3DE, 0x3CA, 0x264, 0x7CA]], // 最
  [0x670D, [0x3DF, 0x251, 0x3D6, 0x250, 0x25F, 0x3D5, 0x255, 0x252, 0x255, 0x4D9]], // 服
  [0x671F, [0x240, 0x24F, 0x7E9, 0x3CF, 0x3C9, 0x24F, 0x7E9, 0x009, 0x249, 0x433]], // 期
  [0x673A, [0x100, 0x13C, 0x7A4, 0x124, 0x3A4, 0x364, 0x524, 0x125, 0x145, 0x183]], // 机
  [0x679C, [0x3FE, 0x222, 0x3FE, 0x222, 0x3FE, 0x020, 0x7FF, 0x0A8, 0x124, 0x623]], // 果
  [0x6A21, [0x114, 0x17F, 0x7BE, 0x33E, 0x3A2, 0x53E, 0x108, 0x17F, 0x114, 0x163]], // 模
  [0x6B62, [0x010, 0x110, 0x11E, 0x110, 0x110, 0x110, 0x110, 0x110, 0x110, 0x7FF]], // 止
  [0x6B63, [0x3FE, 0x020, 0x020, 0x120, 0x13E, 0x120, 0x120, 0x120, 0x120, 0x7FF]], // 正
  [0x6B65, [0x120, 0x13E, 0x120, 0x7FF, 0x000, 0x0A2, 0x124, 0x238, 0x060, 0x380]], // 步
  [0x6CE2, [0x408, 0x2FF, 0x089, 0x4FE, 0x2A2, 0x0A2, 0x094, 0x288, 0x494, 0x163]], // 波
  [0x6D88, [0x249, 0x12A, 0x008, 0x47F, 0x241, 0x07F, 0x041, 0x17F, 0x441, 0x043]], // 消
  [0x6EE4, [0x01E, 0x410, 0x2FF, 0x09C, 0x4F1, 0x28F, 0x090, 0x2A2, 0x4D5, 0x11C]], // 滤
  [0x70E7, [0x11E, 0x170, 0x595, 0x509, 0x537, 0x500, 0x17F, 0x294, 0x2A5, 0x443]], // 烧
  [0x7387, [0x7FF, 0x040, 0x28A, 0x1F4, 0x020, 0x154, 0x2FA, 0x020, 0x7FF, 0x020]], // 率
  [0x7535, [0x040, 0x7FC, 0x444, 0x7FC, 0x444, 0x444, 0x7FC, 0x441, 0x041, 0x03F]], // 电
  [0x76D1, [0x048, 0x248, 0x24F, 0x250, 0x264, 0x042, 0x000, 0x3FE, 0x252, 0x7FF]], // 监
  [0x76EE, [0x3FE, 0x202, 0x3FE, 0x202, 0x202, 0x3FE, 0x202, 0x202, 0x3FE, 0x202]], // 目
  [0x7801, [0x07E, 0x782, 0x122, 0x222, 0x3BF, 0x681, 0x2FD, 0x381, 0x281, 0x006]], // 码
  [0x786E, [0x79E, 0x122, 0x104, 0x23F, 0x3A9, 0x6BF, 0x2A9, 0x2BF, 0x2A9, 0x043]], // 确
  [0x7AEF, [0x408, 0x249, 0x77F, 0x000, 0x57F, 0x508, 0x57F, 0x155, 0x655, 0x043]], // 端
  [0x7B49, [0x210, 0x3DF, 0x4A4, 0x3FE, 0x020, 0x7FF, 0x008, 0x7FF, 0x108, 0x038]], // 等
  [0x7D22, [0x3FE, 0x020, 0x7FF, 0x441, 0x088, 0x1F0, 0x044, 0x3FE, 0x124, 0x262]], // 索
  [0x7EBF, [0x10A, 0x20F, 0x4B8, 0x708, 0x10F, 0x238, 0x78A, 0x189, 0x615, 0x063]], // 线
  [0x7ED3, [0x108, 0x27F, 0x488, 0x708, 0x13E, 0x200, 0x7BE, 0x1A2, 0x63E, 0x022]], // 结
  [0x7F16, [0x208, 0x27F, 0x441, 0x57F, 0x640, 0x27F, 0x6D5, 0x07F, 0x655, 0x043]], // 编
  [0x7F6E, [0x3FE, 0x252, 0x3FE, 0x020, 0x7FF, 0x020, 0x1FC, 0x104, 0x124, 0x7FF]], // 置
  [0x8111, [0x384, 0x2BF, 0x280, 0x38A, 0x2A5, 0x3A5, 0x2AB, 0x2A1, 0x2BF, 0x581]], // 脑
  [0x81EA, [0x020, 0x040, 0x3FE, 0x202, 0x3FE, 0x202, 0x3FE, 0x202, 0x202, 0x3FE]], // 自
  [0x83DC, [0x7FF, 0x088, 0x00E, 0x7F0, 0x244, 0x128, 0x7FF, 0x0A8, 0x124, 0x623]], // 菜
  [0x8865, [0x208, 0x108, 0x788, 0x088, 0x10C, 0x14A, 0x389, 0x549, 0x108, 0x108]], // 补
  [0x8981, [0x7FF, 0x050, 0x3FE, 0x252, 0x3FE, 0x040, 0x7FF, 0x188, 0x070, 0x78E]], // 要
  [0x89C6, [0x13E, 0x7A2, 0x0AA, 0x12A, 0x36A, 0x52A, 0x114, 0x114, 0x125, 0x143]], // 视
  [0x8A00, [0x7FF, 0x000, 0x3FE, 0x000, 0x3FE, 0x000, 0x3FE, 0x202, 0x3FE, 0x202]], // 言
  [0x8BA4, [0x208, 0x108, 0x008, 0x708, 0x108, 0x114, 0x154, 0x1A2, 0x122, 0x041]], // 认
  [0x8BBE, [0x23C, 0x024, 0x743, 0x100, 0x17E, 0x122, 0x114, 0x188, 0x114, 0x063]], // 设
  [0x8BC6, [0x200, 0x17E, 0x642, 0x242, 0x27E, 0x200, 0x200, 0x324, 0x242, 0x081]], // 识
  [0x8BED, [0x4FF, 0x210, 0x07E, 0x622, 0x2FF, 0x200, 0x27E, 0x342, 0x27E, 0x042]], // 语
  [0x8BEF, [0x47C, 0x07C, 0x600, 0x2FE, 0x210, 0x3FF, 0x210, 0x328, 0x244, 0x083]], // 误
  [0x8BF7, [0x2FF, 0x010, 0x07E, 0x610, 0x2FF, 0x242, 0x27E, 0x242, 0x27E, 0x246]], // 请
  [0x8C03, [0x47F, 0x241, 0x05D, 0x649, 0x27F, 0x241, 0x25D, 0x35D, 0x241, 0x087]], // 调
  [0x8C10, [0x445, 0x276, 0x055, 0x663, 0x208, 0x27F, 0x241, 0x27F, 0x241, 0x37F]], // 谐
  [0x8D28, [0x00E, 0x3F0, 0x210, 0x3FF, 0x210, 0x2FE, 0x292, 0x2AA, 0x444, 0x082]], // 质
  [0x8F6C, [0x77E, 0x210, 0x510, 0x57F, 0x7A0, 0x13E, 0x182, 0x734, 0x10C, 0x102]], // 转
  [0x8F7D, [0x08A, 0x3E9, 0x088, 0x7FF, 0x108, 0x7EA, 0x3EA, 0x0E5, 0x78B, 0x091]], // 载
  [0x8F91, [0x13E, 0x7BE, 0x200, 0x37F, 0x522, 0x7BE, 0x122, 0x1BE, 0x723, 0x17E]], // 辑
  [0x8F93, [0x114, 0x7A2, 0x25D, 0x500, 0x7F1, 0x155, 0x1F5, 0x755, 0x175, 0x153]], // 输
  [0x8FD4, [0x207, 0x178, 0x07F, 0x741, 0x14A, 0x144, 0x14A, 0x191, 0x280, 0x47F]], // 返
  [0x8FDB, [0x224, 0x124, 0x07E, 0x724, 0x1FF, 0x124, 0x124, 0x144, 0x280, 0x47F]], // 进
  [0x8FDE, [0x410, 0x210, 0x0FF, 0x020, 0x048, 0x67E, 0x208, 0x2FF, 0x208, 0x5FF]], // 连
  [0x9000, [0x27E, 0x142, 0x07E, 0x77E, 0x151, 0x14A, 0x154, 0x142, 0x280, 0x47F]], // 退
  [0x91CD, [0x3E0, 0x7FF, 0x222, 0x3FE, 0x222, 0x3FE, 0x020, 0x3FE, 0x020, 0x7FF]], // 重
  [0x91CF, [0x1FC, 0x104, 0x1FC, 0x7FF, 0x3FE, 0x222, 0x3FE, 0x222, 0x3FE, 0x7FF]], // 量
  [0x949F, [0x204, 0x3C4, 0x41F, 0x3D5, 0x115, 0x7DF, 0x115, 0x144, 0x184, 0x104]], // 钟
  [0x9519, [0x3BF, 0x412, 0x77F, 0x200, 0x23F, 0x7A1, 0x23F, 0x2A1, 0x33F, 0x221]], // 错
  [0x957F, [0x086, 0x098, 0x0E0, 0x080, 0x7FF, 0x090, 0x088, 0x0A4, 0x0C3, 0x080]], // 长
  [0x95ED, [0x200, 0x13F, 0x211, 0x2FD, 0x211, 0x231, 0x251, 0x291, 0x231, 0x207]], // 闭
  [0x95F4, [0x27F, 0x101, 0x2FD, 0x285, 0x2FD, 0x285, 0x285, 0x2FD, 0x201, 0x207]], // 间
  [0x964D, [0x010, 0x79E, 0x4B2, 0x48C, 0x533, 0x508, 0x4BE, 0x4A8, 0x73F, 0x408]], // 降
  [0x9700, [0x3FE, 0x020, 0x7FF, 0x5AD, 0x3AE, 0x000, 0x7FF, 0x020, 0x3FE, 0x256]], // 需
  [0x9762, [0x7FF, 0x020, 0x040, 0x3FF, 0x279, 0x249, 0x279, 0x249, 0x3FF, 0x201]], // 面
  [0x97F3, [0x3FE, 0x104, 0x088, 0x7FF, 0x000, 0x3FE, 0x202, 0x3FE, 0x202, 0x3FE]], // 音
  [0x9875, [0x7FF, 0x020, 0x040, 0x3FE, 0x202, 0x222, 0x222, 0x058, 0x186, 0x601]], // 页
  [0x9879, [0x07F, 0x708, 0x210, 0x27F, 0x241, 0x249, 0x349, 0x414, 0x022, 0x0C1]], // 项
  [0x9891, [0x09F, 0x2E4, 0x29F, 0x7F1, 0x095, 0x2B5, 0x455, 0x084, 0x10A, 0x611]], // 频
];
// END GENERATED CJK FONT

export { FONT_ASCII, FONT_EXT, FONT_CJK };

const FONT_EXT_MAP = new Map(FONT_EXT.map(([cp, rows]) => [cp, rows]));
const FONT_CJK_MAP = new Map(FONT_CJK.map(([cp, rows]) => [cp, rows]));

export const ATS_FONT_CJK_W = 11;
export const ATS_FONT_CJK_ADV = 12;

const utf8Encoder = new TextEncoder();

/** UTF-8 encode a JS string (or pass through a byte array). */
export function toUtf8(s) {
  if (s instanceof Uint8Array) return s;
  return utf8Encoder.encode(String(s));
}

/**
 * Port of ats_utf8_next(): decode one codepoint from bytes at pos.
 * Returns [codepoint, nextPos]; codepoint 0 at NUL / end of data.
 */
export function utf8Next(bytes, pos) {
  const at = (i) => (i < bytes.length ? bytes[i] : 0);
  const c0 = at(pos);
  if (c0 === 0) return [0, pos];
  if (c0 < 0x80) return [c0, pos + 1];
  const s1 = at(pos + 1);
  if ((c0 & 0xe0) === 0xc0 && (s1 & 0xc0) === 0x80) {
    const cp = ((c0 & 0x1f) << 6) | (s1 & 0x3f);
    return [cp >= 0x80 ? cp : 0x3f, pos + 2];
  }
  if ((c0 & 0xf0) === 0xe0 && (s1 & 0xc0) === 0x80 && (at(pos + 2) & 0xc0) === 0x80) {
    const cp = ((c0 & 0x0f) << 12) | ((s1 & 0x3f) << 6) | (at(pos + 2) & 0x3f);
    return [cp >= 0x800 ? cp : 0x3f, pos + 3];
  }
  if ((c0 & 0xf8) === 0xf0 && (s1 & 0xc0) === 0x80 &&
      (at(pos + 2) & 0xc0) === 0x80 && (at(pos + 3) & 0xc0) === 0x80) {
    const cp = ((c0 & 0x07) << 18) | ((s1 & 0x3f) << 12) | ((at(pos + 2) & 0x3f) << 6) | (at(pos + 3) & 0x3f);
    return [cp >= 0x10000 && cp <= 0x10ffff ? cp : 0x3f, pos + 4];
  }
  return [0x3f, pos + 1];
}

/** Decode all codepoints exactly like repeated ats_utf8_next() calls. */
export function utf8Codepoints(s) {
  const bytes = toUtf8(s);
  const out = [];
  let pos = 0;
  for (;;) {
    const [cp, next] = utf8Next(bytes, pos);
    if (cp === 0) break;
    out.push(cp);
    pos = next;
  }
  return out;
}

/** Port of ats_font_lookup(): returns the 10-row glyph bitmap. */
export function fontLookup(codepoint) {
  if (codepoint >= 0x20 && codepoint <= 0x7e) return FONT_ASCII[codepoint - 0x20];
  if (codepoint === 0x03bc) {
    codepoint = 0x00b5;
  } else if (codepoint === 0x2013 || codepoint === 0x2014 || codepoint === 0x2212) {
    return FONT_ASCII[0x2d - 0x20];
  }
  return FONT_EXT_MAP.get(codepoint) || FONT_ASCII[0x3f - 0x20];
}

/** Port of ats_font_lookup_cjk(): 11×10 rows or null. */
export function fontLookupCjk(codepoint) {
  if (codepoint < 0x3000 || codepoint > 0xffef) return null;
  return FONT_CJK_MAP.get(codepoint) || null;
}

/** Port of ats_font_has_glyph(): true when no '?' fallback is needed. */
export function fontHasGlyph(codepoint) {
  if (codepoint === 0x3f || fontLookupCjk(codepoint)) return true;
  return fontLookup(codepoint) !== FONT_ASCII[0x3f - 0x20];
}

/** Port of ats_font_advance(). */
export const fontAdvance = (codepoint) => (fontLookupCjk(codepoint) ? ATS_FONT_CJK_ADV : ATS_FONT_ADV);

/** Port of ats_font_measure_px(): mixed 6 px (Latin) / 12 px (CJK) advances. */
export function fontMeasurePx(utf8, scale) {
  if (utf8 == null || scale <= 0) return 0;
  let adv = 0;
  for (const cp of utf8Codepoints(utf8)) adv += fontAdvance(cp);
  if (adv === 0) return 0;
  return adv * scale - scale;
}

/* ===================== C printf subset (glibc-exact %d %u %s %f) ===================== */

const f64 = new DataView(new ArrayBuffer(8));

/** Exact decimal rounding of a finite non-negative double (round-half-even on exact ties, like glibc). */
function fixedAbs(x, prec) {
  f64.setFloat64(0, x);
  const hi = f64.getUint32(0);
  const lo = f64.getUint32(4);
  const expBits = (hi >>> 20) & 0x7ff;
  let mant = (BigInt(hi & 0xfffff) << 32n) | BigInt(lo);
  let e;
  if (expBits === 0) {
    e = -1074;
  } else {
    mant |= 1n << 52n;
    e = expBits - 1075;
  }
  let num = mant * 10n ** BigInt(prec);
  let den = 1n;
  if (e >= 0) num <<= BigInt(e);
  else den <<= BigInt(-e);
  let q = num / den;
  const twice = (num % den) * 2n;
  if (twice > den || (twice === den && (q & 1n) === 1n)) q += 1n;
  let s = q.toString();
  if (prec > 0) {
    s = s.padStart(prec + 1, '0');
    s = `${s.slice(0, -prec)}.${s.slice(-prec)}`;
  }
  return s;
}

function concatBytes(parts) {
  let len = 0;
  for (const p of parts) len += p.length;
  const out = new Uint8Array(len);
  let o = 0;
  for (const p of parts) {
    out.set(p, o);
    o += p.length;
  }
  return out;
}

/**
 * Minimal C snprintf(): supports flags [-+ 0], width, .precision and %d %u %s %f %%.
 * Returns the UTF-8 bytes truncated to cap-1 bytes (exactly like a char[cap] buffer).
 */
export function snprintf(cap, fmt, ...args) {
  const parts = [];
  let ai = 0;
  const re = /%([-+ 0]*)(\d*)(?:\.(\d+))?([dusfxX%])/g;
  let last = 0;
  let m;
  while ((m = re.exec(fmt)) !== null) {
    if (m.index > last) parts.push(toUtf8(fmt.slice(last, m.index)));
    last = re.lastIndex;
    const [, flags, widthStr, precStr, conv] = m;
    if (conv === '%') {
      parts.push(toUtf8('%'));
      continue;
    }
    const arg = args[ai++];
    const width = widthStr ? parseInt(widthStr, 10) : 0;
    const left = flags.includes('-');
    const plus = flags.includes('+');
    const space = flags.includes(' ');
    const zero = flags.includes('0') && !left;
    let body;
    if (conv === 's') {
      body = toUtf8(arg);
      if (body.length < width) {
        const pad = new Uint8Array(width - body.length).fill(0x20);
        body = left ? concatBytes([body, pad]) : concatBytes([pad, body]);
      }
      parts.push(body);
      continue;
    }
    let sign = '';
    let digits;
    if (conv === 'd') {
      const v = arg | 0;
      if (v < 0) sign = '-';
      else if (plus) sign = '+';
      else if (space) sign = ' ';
      digits = Math.abs(v).toString();
    } else if (conv === 'u') {
      digits = (arg >>> 0).toString();
    } else if (conv === 'x' || conv === 'X') {
      digits = (arg >>> 0).toString(16);
      if (conv === 'X') digits = digits.toUpperCase();
    } else {
      const x = Number(arg);
      const prec = precStr !== undefined ? parseInt(precStr, 10) : 6;
      const neg = x < 0 || Object.is(x, -0);
      if (neg) sign = '-';
      else if (plus) sign = '+';
      else if (space) sign = ' ';
      if (Number.isNaN(x)) digits = 'nan';
      else if (!Number.isFinite(x)) digits = 'inf';
      else digits = fixedAbs(Math.abs(x), prec);
    }
    let s;
    const padLen = width - sign.length - digits.length;
    if (padLen > 0) {
      if (left) s = sign + digits + ' '.repeat(padLen);
      else if (zero && /^[0-9]/.test(digits)) s = sign + '0'.repeat(padLen) + digits;
      else s = ' '.repeat(padLen) + sign + digits;
    } else {
      s = sign + digits;
    }
    parts.push(toUtf8(s));
  }
  if (last < fmt.length) parts.push(toUtf8(fmt.slice(last)));
  const all = concatBytes(parts);
  return cap > 0 && all.length > cap - 1 ? all.subarray(0, cap - 1) : all;
}

/** Copy a telemetry string into a C char[cap] field (truncate to cap-1 bytes, stop at NUL). */
function cStr(s, cap) {
  const b = toUtf8(s == null ? '' : s);
  let n = Math.min(b.length, cap - 1);
  const z = b.indexOf(0);
  if (z >= 0 && z < n) n = z;
  return b.subarray(0, n);
}

const u8 = (v) => (Number(v) >>> 0) & 0xff;
const u16 = (v) => (Number(v) >>> 0) & 0xffff;
const i16 = (v) => ((Number(v) | 0) << 16) >> 16;
const i8 = (v) => ((Number(v) | 0) << 24) >> 24;
const f32 = Math.fround;

/* ===================== Rotary encoder (ats_mini_ui.c) ===================== */

const QUAD_LUT = [0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0];

/** Port of ats_encoder_init(). */
export function createEncoder(aHigh = true, bHigh = true, btnPressed = false) {
  return {
    prev_ab: (aHigh ? 2 : 0) | (bHigh ? 1 : 0),
    accum: 0,
    half_step: false,
    btn_raw_prev: !!btnPressed,
    btn_stable: !!btnPressed,
    btn_debounce_ms: 0,
    btn_press_start_ms: 0,
    long_fired: false,
  };
}

/** Port of ats_encoder_update_quad(): returns -1, 0 or +1 detent step. */
export function encoderUpdateQuad(enc, aHigh, bHigh) {
  const cur = (aHigh ? 2 : 0) | (bHigh ? 1 : 0);
  const idx = ((enc.prev_ab << 2) | cur) & 0x0f;
  enc.prev_ab = cur;
  const step = QUAD_LUT[idx];
  const thresh = enc.half_step ? 2 : 4;
  if (step === 0) {
    if (cur === 3) enc.accum = 0;
    return 0;
  }
  enc.accum = i8(enc.accum + step);
  if (enc.accum >= thresh) {
    enc.accum = 0;
    return 1;
  }
  if (enc.accum <= -thresh) {
    enc.accum = 0;
    return -1;
  }
  if (cur === 3) enc.accum = 0;
  return 0;
}

/** Port of ats_encoder_update_btn(): debounced short (<650 ms) / long (>=650 ms) press. */
export function encoderUpdateBtn(enc, btnPressed, nowMs) {
  const now = nowMs >>> 0;
  if (!!btnPressed !== enc.btn_raw_prev) {
    enc.btn_raw_prev = !!btnPressed;
    enc.btn_debounce_ms = now;
  }
  if (((now - enc.btn_debounce_ms) >>> 0) >= ATS_ENC_DEBOUNCE_MS) {
    if (!!btnPressed !== enc.btn_stable) {
      enc.btn_stable = !!btnPressed;
      if (btnPressed) {
        enc.btn_press_start_ms = now;
        enc.long_fired = false;
      } else if (!enc.long_fired) {
        return BTN.SHORT;
      }
    }
  }
  if (enc.btn_stable && !enc.long_fired && ((now - enc.btn_press_start_ms) >>> 0) >= ATS_ENC_LONG_PRESS_MS) {
    enc.long_fired = true;
    return BTN.LONG;
  }
  return BTN.NONE;
}

/** Classify a press duration exactly like the firmware threshold (650 ms). */
export function classifyPress(durationMs) {
  return durationMs >= ATS_ENC_LONG_PRESS_MS ? BTN.LONG : BTN.SHORT;
}

/* ===================== UI state machine (ats_mini_ui.c) ===================== */

export const UI_FIELDS = Object.freeze([
  'mode', 'view', 'prev_view', 'menu_cursor', 'menu_scroll', 'eczas_cursor', 'eczas_scroll',
  'menu_editing', 'eczas_editing', 'usb_mode', 'usb_custom_mask', 'edit_val', 'lw_freq_khz', 'bfo_hz', 'volume',
  'speaker_on', 'backlight_pct', 'rotate_180',
  'enc_half_step', 'wifi_on', 'dnr_on', 'usb_audio_on', 'antcap', 'ant_tune_busy', 'dirty_radio', 'dirty_backlight',
  'dirty_rotation', 'lang', 'pending_actions',
  'cal_lat_deg', 'cal_lon_deg', 'cal_analog_us', 'cal_prop_us', 'cal_prop_auto',
  'cal_cursor', 'cal_scroll', 'cal_editing', 'cal_edit_kind', 'cal_edit_text',
  'cal_edit_len', 'cal_edit_cursor', 'dirty_cal',
]);

/** Port of ats_ui_init(): firmware boot defaults. */
export function createSimState() {
  const ui = {
    mode: MODE.JEDYNKA_AM,
    view: VIEW.CLOCK,
    prev_view: VIEW.CLOCK,
    menu_cursor: 0,
    menu_scroll: 0,
    eczas_cursor: 0,
    eczas_scroll: 0,
    menu_editing: false,
    eczas_editing: false,
    usb_mode: USB_MODE.MONITOR,
    usb_custom_mask: USB_CUST.DEFAULT,
    edit_val: 0,
    lw_freq_khz: SI4732_ECZAS_AM_KHZ,
    bfo_hz: SI4732_ECZAS_BFO_DEFAULT,
    volume: 45,
    speaker_on: false, // the speaker amplifier disturbs 225 kHz: opt-in in the menu
    backlight_pct: 80,
    rotate_180: false,
    enc_half_step: false,
    wifi_on: false,
    dnr_on: false,
    usb_audio_on: false,
    antcap: 0,
    ant_tune_busy: false,
    dirty_radio: true,
    dirty_backlight: true,
    dirty_rotation: true,
    lang: LANG.PL,
    pending_actions: ACT.RADIO_APPLY | ACT.BACKLIGHT_APPLY | ACT.ROTATION_APPLY,
    cal_lat_deg: 52.24183,
    cal_lon_deg: 21.00084,
    cal_analog_us: 0,
    cal_prop_us: 0,
    cal_prop_auto: true,
    cal_cursor: 0,
    cal_scroll: 0,
    cal_editing: false,
    cal_edit_kind: 0,
    cal_edit_text: '',
    cal_edit_len: 0,
    cal_edit_cursor: 0,
    dirty_cal: false,
  };
  calRefreshAuto(ui);
  return ui;
}

function clampScroll(cursor, scroll, visible, total) {
  if (cursor < scroll) {
    scroll = cursor;
  } else if (cursor >= scroll + visible) {
    scroll = u8(cursor - visible + 1);
  }
  const maxSc = total > visible ? total - visible : 0;
  if (scroll > maxSc) scroll = maxSc;
  return scroll;
}

function clampInt(v, lo, hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

const stepVolume = (v, delta) => clampInt(v + delta * 2, 0, SI4732_VOL_MAX);
const stepBfo = (b, delta, minHz, maxHz) => clampInt(b + delta * ATS_BFO_UI_STEP_HZ, minHz, maxHz);
const stepLwFreq = (f, delta) => clampInt(f + delta, 153, 279);
const stepBacklight = (bl, delta) => clampInt(bl + delta * 10, 10, 100);

// Live screens (Clock / Radio / Antenna) still apply rotation immediately.
function adjustVolume(ui, delta) {
  ui.volume = stepVolume(ui.volume, delta);
  ui.dirty_radio = true;
  return ACT.RADIO_APPLY;
}

function adjustBfo(ui, delta, minHz, maxHz) {
  ui.bfo_hz = i16(stepBfo(ui.bfo_hz, delta, minHz, maxHz));
  ui.dirty_radio = true;
  return ACT.RADIO_APPLY;
}

function adjustLwFreq(ui, delta) {
  ui.lw_freq_khz = stepLwFreq(ui.lw_freq_khz, delta);
  ui.dirty_radio = true;
  return ACT.RADIO_APPLY;
}

/* ---- MENU PROJEKTU rows (Własny checkboxes only while Tryb USB = Własny) ---- */

export const ATS_MENU_ROWS_BASE = 17;
export const ATS_MENU_ROWS_CUSTOM = 20;
const menuCustomRows = (ui) => usbModeSanitize(ui.usb_mode) === USB_MODE.CUSTOM;

/** Port of ats_menu_row_count(). */
export const menuRowCount = (ui) => (ui && menuCustomRows(ui) ? ATS_MENU_ROWS_CUSTOM : ATS_MENU_ROWS_BASE);

/** Port of ats_menu_row_item(): on-screen row -> item id. */
export function menuRowItem(ui, row) {
  const n = menuRowCount(ui);
  if (row >= n) row = n - 1;
  if (n === ATS_MENU_ROWS_BASE || row <= MENU.USB_MODE) return row;
  if (row <= MENU.USB_MODE + 3) return MENU.USB_NTP + (row - MENU.USB_MODE - 1);
  return row - 3;
}

/** Port of ats_menu_item_row(): item id -> row (hidden Własny checkbox -> Tryb USB row). */
export function menuItemRow(ui, item) {
  const custom = !!ui && menuCustomRows(ui);
  if (item < 0 || item >= MENU.COUNT) return 0;
  if (item >= MENU.USB_NTP) return custom ? MENU.USB_MODE + 1 + (item - MENU.USB_NTP) : MENU.USB_MODE;
  if (custom && item > MENU.USB_MODE) return item + 3;
  return item;
}

/** Port of ats_menu_usb_cust_bit(). */
export function menuUsbCustBit(item) {
  switch (item) {
    case MENU.USB_NTP: return USB_CUST.NTP;
    case MENU.USB_AUDIO: return USB_CUST.AUDIO;
    case MENU.USB_NMEA: return USB_CUST.NMEA;
    default: return 0;
  }
}

function menuClampScroll(ui) {
  ui.menu_scroll = clampScroll(menuItemRow(ui, ui.menu_cursor), ui.menu_scroll, ATS_MENU_VISIBLE_ROWS, menuRowCount(ui));
}

/* ---- Uniform two-click editing (draft in ui.edit_val), port of ats_mini_ui.c ---- */

const EDITABLE_MENU_ITEMS = new Set([
  MENU.MODE, MENU.WIFI, MENU.DNR, MENU.USB_MODE, MENU.SPEAKER, MENU.VOLUME,
  MENU.BFO, MENU.LW_FREQ, MENU.BACKLIGHT, MENU.ROTATION, MENU.ENCODER, MENU.LANG,
  MENU.USB_NTP, MENU.USB_AUDIO, MENU.USB_NMEA,
]);

/** True for settings edited with click -> rotate -> click (actions run on one click). */
export const menuItemEditable = (item) => EDITABLE_MENU_ITEMS.has(item);

/** Zakładka PCSK-225 settings share the MENU PROJEKTU editors (MENU.COUNT = none). */
export function eczasEditItem(item) {
  switch (item) {
    case ECZAS.HTTP_WIFI: return MENU.WIFI;
    case ECZAS.DNR: return MENU.DNR;
    case ECZAS.USB_MODE: return MENU.USB_MODE;
    case ECZAS.SPEAKER: return MENU.SPEAKER;
    default: return MENU.COUNT;
  }
}

function editCommittedValue(ui, item) {
  switch (item) {
    case MENU.MODE: return ui.mode;
    case MENU.WIFI: return ui.wifi_on ? 1 : 0;
    case MENU.DNR: return ui.dnr_on ? 1 : 0;
    case MENU.USB_MODE: return usbModeSanitize(ui.usb_mode);
    case MENU.SPEAKER: return ui.speaker_on ? 1 : 0;
    case MENU.VOLUME: return ui.volume;
    case MENU.BFO: return ui.bfo_hz;
    case MENU.LW_FREQ: return ui.lw_freq_khz;
    case MENU.BACKLIGHT: return ui.backlight_pct;
    case MENU.ROTATION: return ui.rotate_180 ? 1 : 0;
    case MENU.ENCODER: return ui.enc_half_step ? 1 : 0;
    case MENU.LANG: return langSanitize(ui.lang);
    case MENU.USB_NTP:
    case MENU.USB_AUDIO:
    case MENU.USB_NMEA:
      return (usbCustomSanitize(ui.usb_custom_mask) & menuUsbCustBit(item)) !== 0 ? 1 : 0;
    default: return 0;
  }
}

// Next draft value: lists wrap around, numbers clamp at min/max.
function editStepValue(item, val, delta) {
  const dir = delta > 0 ? 1 : -1;
  switch (item) {
    case MENU.MODE: return (val + dir + MODE.COUNT) % MODE.COUNT;
    case MENU.LANG: return (langSanitize(val) + dir + LANG.COUNT) % LANG.COUNT;
    case MENU.WIFI:
    case MENU.DNR:
    case MENU.SPEAKER:
    case MENU.ROTATION:
    case MENU.ENCODER:
    case MENU.USB_NTP:
    case MENU.USB_AUDIO:
    case MENU.USB_NMEA:
      return val !== 0 ? 0 : 1;
    case MENU.USB_MODE: return usbModeNext(val, dir);
    case MENU.VOLUME: return stepVolume(val, delta);
    case MENU.BFO: return stepBfo(val, delta, ATS_BFO_UI_MIN_HZ, ATS_BFO_UI_MAX_HZ);
    case MENU.LW_FREQ: return stepLwFreq(val, delta);
    case MENU.BACKLIGHT: return stepBacklight(val, delta);
    default: return val;
  }
}

// 2nd click: apply the draft only if it differs from the committed value.
function editCommit(ui, item) {
  const v = ui.edit_val;
  if (v === editCommittedValue(ui, item)) return ACT.NONE;
  switch (item) {
    case MENU.MODE:
      ui.mode = clampInt(v, 0, MODE.COUNT - 1);
      if (ui.mode === MODE.ECZAS_SSB) ui.speaker_on = false; // H2
      ui.dirty_radio = true;
      return ACT.RADIO_APPLY | ACT.MODE_CHANGED;
    case MENU.WIFI:
      ui.wifi_on = v !== 0;
      return ACT.WIFI_TOGGLE;
    case MENU.DNR:
      ui.dnr_on = v !== 0;
      return ACT.DNR_TOGGLE;
    case MENU.USB_MODE:
      ui.usb_mode = usbModeSanitize(v);
      return ACT.USB_MODE_APPLY;
    case MENU.SPEAKER:
      ui.speaker_on = v !== 0;
      ui.dirty_radio = true;
      return ACT.RADIO_APPLY | ACT.SPEAKER_TOGGLE;
    case MENU.VOLUME:
      ui.volume = stepVolume(v, 0);
      ui.dirty_radio = true;
      return ACT.RADIO_APPLY;
    case MENU.BFO:
      ui.bfo_hz = i16(stepBfo(v, 0, ATS_BFO_UI_MIN_HZ, ATS_BFO_UI_MAX_HZ));
      ui.dirty_radio = true;
      return ACT.RADIO_APPLY;
    case MENU.LW_FREQ:
      ui.lw_freq_khz = stepLwFreq(v, 0);
      ui.dirty_radio = true;
      return ACT.RADIO_APPLY;
    case MENU.BACKLIGHT:
      ui.backlight_pct = stepBacklight(v, 0);
      ui.dirty_backlight = true;
      return ACT.BACKLIGHT_APPLY;
    case MENU.ROTATION:
      ui.rotate_180 = v !== 0;
      ui.dirty_rotation = true;
      return ACT.ROTATION_APPLY;
    case MENU.ENCODER:
      ui.enc_half_step = v !== 0;
      return ACT.ENCODER_APPLY;
    case MENU.LANG:
      ui.lang = langSanitize(v);
      return ACT.LANG_APPLY;
    case MENU.USB_NTP:
    case MENU.USB_AUDIO:
    case MENU.USB_NMEA: {
      // Never empty, never 5 IN endpoints (usbCustomSet drops the NTP/NMEA partner)
      const cur = usbCustomSanitize(ui.usb_custom_mask);
      const next = usbCustomSet(cur, menuUsbCustBit(item), v !== 0);
      if (next === cur) return ACT.NONE;
      ui.usb_custom_mask = next;
      return ACT.USB_MODE_APPLY;
    }
    default:
      return ACT.NONE;
  }
}

// 1st click starts editing (no action), 2nd click commits and leaves edit mode.
function editClick(ui, item, editKey) {
  if (!ui[editKey]) {
    ui[editKey] = true;
    ui.edit_val = editCommittedValue(ui, item);
    return ACT.NONE;
  }
  ui[editKey] = false;
  return editCommit(ui, item);
}

/** Simulator helper: text of the draft value being edited in the LCD language ('' when not editing). */
export function editDraftLabel(ui) {
  let item = MENU.COUNT;
  if (ui.view === VIEW.MENU && ui.menu_editing) item = ui.menu_cursor;
  else if (ui.view === VIEW.ECZAS_TAB && ui.eczas_editing) item = eczasEditItem(ui.eczas_cursor);
  const v = ui.edit_val;
  const lang = langSanitize(ui.lang);
  switch (item) {
    case MENU.MODE: return modeLabel(v, lang);
    case MENU.WIFI:
    case MENU.DNR:
    case MENU.SPEAKER:
    case MENU.USB_NTP:
    case MENU.USB_AUDIO:
    case MENU.USB_NMEA: return TXT[v ? 'ON' : 'OFF'][lang];
    case MENU.USB_MODE: return usbModeLabel(v, lang);
    case MENU.VOLUME: return `${v}/63`;
    case MENU.BFO: return `${v > 0 ? '+' : ''}${v} Hz`;
    case MENU.LW_FREQ: return `${v} kHz`;
    case MENU.BACKLIGHT: return `${v}%`;
    case MENU.ROTATION: return v ? '180°' : '0°';
    case MENU.ENCODER: return TXT[v ? 'ENC_HALF' : 'ENC_FULL'][lang];
    case MENU.LANG: return langName(v);
    default: return '';
  }
}

/** Polish draft label (kept for older callers). */
export const editDraftLabelPl = (ui) => editDraftLabel({ ...ui, lang: LANG.PL });

/* ---- Time-calibration digit editor (port of cal.c + ats_mini_ui.c) ---- */

const CAL_TX_LAT = 53.018611;
const CAL_TX_LON = 18.261389;
const CAL_C = 299792458.0;
const CAL_WGS84_A_M = 6378137.0;
const CAL_WGS84_F = 1.0 / 298.257223563;
const CAL_REFRACT = 1.000315;
const CAL_DELAY_MAX = 200000;
const CAL_EDIT = Object.freeze({ LOCATOR: 0, LAT: 1, LON: 2, DELAY: 3 });

function calDeg2Rad(d) {
  return d * (Math.PI / 180.0);
}

function calDistanceM(lat1, lon1, lat2, lon2) {
  const a = CAL_WGS84_A_M;
  const f = CAL_WGS84_F;
  const b = a * (1.0 - f);
  if (lat1 < -90.0 || lat1 > 90.0 || lat2 < -90.0 || lat2 > 90.0) return 0.0;
  if (lon1 < -180.0 || lon1 > 180.0 || lon2 < -180.0 || lon2 > 180.0) return 0.0;
  if (lat1 === lat2 && lon1 === lon2) return 0.0;

  const u1 = Math.atan((1.0 - f) * Math.tan(calDeg2Rad(lat1)));
  const u2 = Math.atan((1.0 - f) * Math.tan(calDeg2Rad(lat2)));
  const L = calDeg2Rad(lon2 - lon1);
  let lambda = L;
  let sinSigma = 0.0;
  let cosSigma = 0.0;
  let sigma = 0.0;
  let cos2Alpha = 0.0;
  let cos2SigmaM = 0.0;

  for (let iter = 0; iter < 50; iter++) {
    const sinLambda = Math.sin(lambda);
    const cosLambda = Math.cos(lambda);
    const sinU1 = Math.sin(u1);
    const cosU1 = Math.cos(u1);
    const sinU2 = Math.sin(u2);
    const cosU2 = Math.cos(u2);
    const t1 = cosU2 * sinLambda;
    const t2 = cosU1 * sinU2 - sinU1 * cosU2 * cosLambda;
    sinSigma = Math.sqrt(t1 * t1 + t2 * t2);
    if (sinSigma === 0.0) return 0.0;
    cosSigma = sinU1 * sinU2 + cosU1 * cosU2 * cosLambda;
    sigma = Math.atan2(sinSigma, cosSigma);
    const sinAlpha = cosU1 * cosU2 * sinLambda / sinSigma;
    cos2Alpha = 1.0 - sinAlpha * sinAlpha;
    cos2SigmaM = cos2Alpha === 0.0 ? 0.0 : cosSigma - 2.0 * sinU1 * sinU2 / cos2Alpha;
    const C = f / 16.0 * cos2Alpha * (4.0 + f * (4.0 - 3.0 * cos2Alpha));
    const lambdaPrev = lambda;
    lambda = L + (1.0 - C) * f * sinAlpha
      * (sigma + C * sinSigma
        * (cos2SigmaM + C * cosSigma * (-1.0 + 2.0 * cos2SigmaM * cos2SigmaM)));
    if (Math.abs(lambda - lambdaPrev) < 1.0e-12) break;
  }

  const u2s = cos2Alpha * (a * a - b * b) / (b * b);
  const A = 1.0 + u2s / 16384.0
    * (4096.0 + u2s * (-768.0 + u2s * (320.0 - 175.0 * u2s)));
  const B = u2s / 1024.0
    * (256.0 + u2s * (-128.0 + u2s * (74.0 - 47.0 * u2s)));
  const dSigma = B * sinSigma
    * (cos2SigmaM + B / 4.0
      * (cosSigma * (-1.0 + 2.0 * cos2SigmaM * cos2SigmaM)
        - B / 6.0 * cos2SigmaM
        * (-3.0 + 4.0 * sinSigma * sinSigma)
        * (-3.0 + 4.0 * cos2SigmaM * cos2SigmaM)));
  return b * A * (sigma - dSigma);
}

function calLlround(x) {
  return x >= 0 ? Math.floor(x + 0.5) : Math.ceil(x - 0.5);
}

function calPropDelayUs(lat, lon) {
  if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) return 0;
  const dist = calDistanceM(lat, lon, CAL_TX_LAT, CAL_TX_LON);
  let ns = dist / CAL_C * CAL_REFRACT * 1.0e9;
  if (ns < 0.0) ns = 0.0;
  const rounded = calLlround(ns);
  if (rounded <= 0) return 0;
  return Math.floor((rounded + 500) / 1000);
}

function calFormatLocator(lat, lon) {
  if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) return null;
  let lonN = lon + 180.0;
  let latN = lat + 90.0;
  if (lonN >= 360.0) lonN = 359.999999;
  if (latN >= 180.0) latN = 179.999999;
  if (lonN < 0.0) lonN = 0.0;
  if (latN < 0.0) latN = 0.0;
  let fLon = Math.trunc(lonN / 20.0);
  let fLat = Math.trunc(latN / 10.0);
  lonN -= fLon * 20.0;
  latN -= fLat * 10.0;
  let sLon = Math.trunc(lonN / 2.0);
  let sLat = Math.trunc(latN);
  lonN -= sLon * 2.0;
  latN -= sLat;
  let ssLon = Math.trunc(lonN / (2.0 / 24.0));
  let ssLat = Math.trunc(latN / (1.0 / 24.0));
  if (fLon > 17) fLon = 17;
  if (fLat > 17) fLat = 17;
  if (sLon > 9) sLon = 9;
  if (sLat > 9) sLat = 9;
  if (ssLon > 23) ssLon = 23;
  if (ssLat > 23) ssLat = 23;
  return String.fromCharCode(65 + fLon, 65 + fLat, 48 + sLon, 48 + sLat, 65 + ssLon, 65 + ssLat);
}

function calFormatLatEdit(lat) {
  if (lat < -90.0 || lat > 90.0) return null;
  return `${new TextDecoder().decode(snprintf(10, '+%07.4f', Math.abs(lat)))}${lat < 0.0 ? 'S' : 'N'}`;
}

function calFormatLonEdit(lon) {
  if (lon < -180.0 || lon > 180.0) return null;
  return `${new TextDecoder().decode(snprintf(11, '+%08.4f', Math.abs(lon)))}${lon < 0.0 ? 'W' : 'E'}`;
}

function calFormatDelayEdit(delay) {
  let v = delay;
  if (v < 0) v = 0;
  if (v > CAL_DELAY_MAX) v = CAL_DELAY_MAX;
  return new TextDecoder().decode(snprintf(7, '%06d', v));
}

function calParseLocator(text) {
  if (!text || (text.length !== 4 && text.length !== 6)) return null;
  const up = (c) => (c >= 'a' && c <= 'z' ? String.fromCharCode(c.charCodeAt(0) - 32) : c);
  const c0 = up(text[0]);
  const c1 = up(text[1]);
  if (c0 < 'A' || c0 > 'R' || c1 < 'A' || c1 > 'R') return null;
  if (text[2] < '0' || text[2] > '9' || text[3] < '0' || text[3] > '9') return null;
  let lon = (c0.charCodeAt(0) - 65) * 20.0 - 180.0;
  let lat = (c1.charCodeAt(0) - 65) * 10.0 - 90.0;
  lon += (text.charCodeAt(2) - 48) * 2.0;
  lat += (text.charCodeAt(3) - 48) * 1.0;
  if (text.length === 6) {
    const c4 = up(text[4]);
    const c5 = up(text[5]);
    if (c4 < 'A' || c4 > 'X' || c5 < 'A' || c5 > 'X') return null;
    lon += ((c4.charCodeAt(0) - 65) + 0.5) * (2.0 / 24.0);
    lat += ((c5.charCodeAt(0) - 65) + 0.5) * (1.0 / 24.0);
  } else {
    lon += 1.0;
    lat += 0.5;
  }
  return { lat, lon };
}

function calParseDeg(text, isLat) {
  if (!text) return null;
  let buf = '';
  let dots = 0;
  for (let i = 0; i < text.length; i++) {
    let c = text[i];
    if (c === ',') c = '.';
    if (c === '.') {
      dots++;
      if (dots > 1) return null;
    } else if (c === '-' || c === '+') {
      if (i !== 0) return null;
    } else if (c < '0' || c > '9') {
      return null;
    }
    buf += c;
  }
  if (!buf) return null;
  const v = Number(buf);
  if (!Number.isFinite(v)) return null;
  if (isLat) {
    if (v < -90.0 || v > 90.0) return null;
  } else if (v < -180.0 || v > 180.0) {
    return null;
  }
  return v;
}

function calCharset(kind, cursor) {
  if (kind === CAL_EDIT.LOCATOR) {
    if (cursor < 2) return 'ABCDEFGHIJKLMNOPQR';
    if (cursor < 4) return '0123456789';
    return 'ABCDEFGHIJKLMNOPQRSTUVWX';
  }
  if (kind === CAL_EDIT.LAT) {
    if (cursor === 0) return '+-';
    if (cursor === 3) return '.,';
    if (cursor === 8) return 'NS';
    return '0123456789';
  }
  if (kind === CAL_EDIT.LON) {
    if (cursor === 0) return '+-';
    if (cursor === 4) return '.,';
    if (cursor === 9) return 'EW';
    return '0123456789';
  }
  return '0123456789';
}

function calEditLen(kind) {
  if (kind === CAL_EDIT.LOCATOR) return 6;
  if (kind === CAL_EDIT.LAT) return 9;
  if (kind === CAL_EDIT.LON) return 10;
  return 6;
}

function calEditBegin(kind, initial) {
  const len = calEditLen(kind);
  let text = kind === CAL_EDIT.LOCATOR ? 'JO92AA'
    : kind === CAL_EDIT.LAT ? '+52.2418N'
      : kind === CAL_EDIT.LON ? '+021.0456E' : '000000';
  if (initial) text = (initial + text.slice(initial.length)).slice(0, len);
  return { kind, text, len, cursor: 0 };
}

function calEditRotate(ed, dir) {
  if (!ed || dir === 0 || ed.cursor >= ed.len) return;
  const set = calCharset(ed.kind, ed.cursor);
  const n = set.length;
  let idx = set.indexOf(ed.text[ed.cursor]);
  if (idx < 0) idx = 0;
  const i = (idx + (dir > 0 ? 1 : -1) + n * 4) % n;
  ed.text = ed.text.slice(0, ed.cursor) + set[i] + ed.text.slice(ed.cursor + 1);
}

function calEditConfirm(ed) {
  if (!ed || ed.len === 0) return -1;
  if (ed.cursor + 1 < ed.len) {
    ed.cursor++;
    return 0;
  }
  return 1;
}

function calCommitDeg(ed, isLat) {
  if (!ed) return null;
  if (isLat && ed.kind !== CAL_EDIT.LAT) return null;
  if (!isLat && ed.kind !== CAL_EDIT.LON) return null;
  let sign = ed.text[0] === '-' ? -1 : 1;
  const hem = ed.text[ed.len - 1];
  const body = ed.text.slice(1, ed.len - 1);
  const v = calParseDeg(body, isLat);
  if (v == null) return null;
  if (isLat) {
    if (hem === 'S' || hem === 's') sign = -sign;
    else if (hem !== 'N' && hem !== 'n') return null;
  } else if (hem === 'W' || hem === 'w') sign = -sign;
  else if (hem !== 'E' && hem !== 'e') return null;
  return sign * Math.abs(v);
}

function calCommitDelay(ed) {
  if (!ed || ed.kind !== CAL_EDIT.DELAY) return null;
  if (!/^[0-9]+$/.test(ed.text)) return null;
  const v = parseInt(ed.text, 10);
  if (v < 0 || v > CAL_DELAY_MAX) return null;
  return v;
}

function calClampScroll(ui) {
  ui.cal_scroll = clampScroll(ui.cal_cursor, ui.cal_scroll, ATS_CAL_VISIBLE_ROWS, CAL.COUNT);
}

function calRefreshAuto(ui) {
  if (ui.cal_lat_deg < -90.0 || ui.cal_lat_deg > 90.0) ui.cal_lat_deg = 52.24183;
  if (ui.cal_lon_deg < -180.0 || ui.cal_lon_deg > 180.0) ui.cal_lon_deg = 21.00084;
  if (ui.cal_analog_us < 0) ui.cal_analog_us = 0;
  if (ui.cal_analog_us > CAL_DELAY_MAX) ui.cal_analog_us = CAL_DELAY_MAX;
  if (ui.cal_prop_us < 0) ui.cal_prop_us = 0;
  if (ui.cal_prop_us > CAL_DELAY_MAX) ui.cal_prop_us = CAL_DELAY_MAX;
  if (!ui.cal_prop_auto) return;
  let us = calPropDelayUs(ui.cal_lat_deg, ui.cal_lon_deg);
  if (us < 0) us = 0;
  if (us > CAL_DELAY_MAX) us = CAL_DELAY_MAX;
  ui.cal_prop_us = us;
}

function calEditSync(ui, ed) {
  ui.cal_edit_text = ed.text;
  ui.cal_edit_len = ed.len;
  ui.cal_edit_cursor = ed.cursor;
  ui.cal_edit_kind = ed.kind;
}

function calEditLoad(ui) {
  return {
    kind: ui.cal_edit_kind,
    text: ui.cal_edit_text || '',
    len: ui.cal_edit_len,
    cursor: ui.cal_edit_cursor,
  };
}

function calBeginEdit(ui) {
  let kind;
  let initial = '';
  switch (ui.cal_cursor) {
    case CAL.LOCATOR:
      kind = CAL_EDIT.LOCATOR;
      initial = calFormatLocator(ui.cal_lat_deg, ui.cal_lon_deg) || '';
      break;
    case CAL.LAT:
      kind = CAL_EDIT.LAT;
      initial = calFormatLatEdit(ui.cal_lat_deg) || '';
      break;
    case CAL.LON:
      kind = CAL_EDIT.LON;
      initial = calFormatLonEdit(ui.cal_lon_deg) || '';
      break;
    case CAL.ANALOG:
      kind = CAL_EDIT.DELAY;
      initial = calFormatDelayEdit(ui.cal_analog_us);
      break;
    case CAL.PROP:
      kind = CAL_EDIT.DELAY;
      initial = calFormatDelayEdit(ui.cal_prop_us);
      break;
    default:
      return ACT.NONE;
  }
  const ed = calEditBegin(kind, initial);
  calEditSync(ui, ed);
  ui.cal_editing = true;
  return ACT.NONE;
}

function calCommitEdit(ui) {
  const ed = calEditLoad(ui);
  ui.cal_editing = false;
  switch (ui.cal_cursor) {
    case CAL.LOCATOR: {
      const pos = calParseLocator(ed.text);
      if (!pos) return ACT.NONE;
      ui.cal_lat_deg = pos.lat;
      ui.cal_lon_deg = pos.lon;
      break;
    }
    case CAL.LAT: {
      const lat = calCommitDeg(ed, true);
      if (lat == null) return ACT.NONE;
      ui.cal_lat_deg = lat;
      break;
    }
    case CAL.LON: {
      const lon = calCommitDeg(ed, false);
      if (lon == null) return ACT.NONE;
      ui.cal_lon_deg = lon;
      break;
    }
    case CAL.ANALOG: {
      const delay = calCommitDelay(ed);
      if (delay == null) return ACT.NONE;
      ui.cal_analog_us = delay;
      break;
    }
    case CAL.PROP: {
      const delay = calCommitDelay(ed);
      if (delay == null) return ACT.NONE;
      ui.cal_prop_us = delay;
      ui.cal_prop_auto = false;
      break;
    }
    default:
      return ACT.NONE;
  }
  calRefreshAuto(ui);
  ui.dirty_cal = true;
  return ACT.CAL_APPLY;
}

function handleCalClick(ui) {
  if (ui.cal_editing) {
    const ed = calEditLoad(ui);
    const done = calEditConfirm(ed);
    calEditSync(ui, ed);
    if (done === 1) return calCommitEdit(ui);
    return ACT.NONE;
  }
  if (ui.cal_cursor === CAL.AUTO) {
    ui.cal_prop_auto = !ui.cal_prop_auto;
    calRefreshAuto(ui);
    ui.dirty_cal = true;
    return ACT.CAL_APPLY;
  }
  if (ui.cal_cursor === CAL.BACK) {
    ui.view = VIEW.MENU;
    return ACT.NONE;
  }
  return calBeginEdit(ui);
}

/** Port of ats_ui_on_rotate(): returns the newly emitted ACT bitmask. */
export function uiRotate(ui, delta) {
  delta = i8(delta);
  let act = ACT.NONE;
  if (!ui || delta === 0) return act;

  if (ui.view === VIEW.CAL && ui.cal_editing) {
    const ed = calEditLoad(ui);
    calEditRotate(ed, delta > 0 ? 1 : -1);
    calEditSync(ui, ed);
  } else if (ui.view === VIEW.CAL) {
    let next = ui.cal_cursor + (delta > 0 ? 1 : -1);
    if (next < 0) next = 0;
    if (next >= CAL.COUNT) next = CAL.COUNT - 1;
    ui.cal_cursor = next;
    calClampScroll(ui);
  } else if (ui.view === VIEW.ECZAS_TAB && ui.eczas_editing) {
    ui.edit_val = i16(editStepValue(eczasEditItem(ui.eczas_cursor), ui.edit_val, delta));
  } else if (ui.view === VIEW.ECZAS_TAB) {
    let next = ui.eczas_cursor + (delta > 0 ? 1 : -1);
    if (next < 0) next = 0;
    if (next >= ECZAS.COUNT) next = ECZAS.COUNT - 1;
    ui.eczas_cursor = next;
    ui.eczas_scroll = clampScroll(ui.eczas_cursor, ui.eczas_scroll, ATS_ECZAS_VISIBLE_ROWS, ECZAS.COUNT);
  } else if (ui.view === VIEW.MENU && ui.menu_editing) {
    ui.edit_val = i16(editStepValue(ui.menu_cursor, ui.edit_val, delta));
  } else if (ui.view === VIEW.MENU) {
    const rows = menuRowCount(ui);
    let next = menuItemRow(ui, ui.menu_cursor) + (delta > 0 ? 1 : -1);
    if (next < 0) next = 0;
    if (next >= rows) next = rows - 1;
    ui.menu_cursor = menuRowItem(ui, next);
    menuClampScroll(ui);
  } else if (ui.view === VIEW.ANTENNA) {
    act = ui.mode === MODE.LW_TUNE
      ? adjustLwFreq(ui, delta)
      : adjustBfo(ui, delta, ATS_BFO_ANT_MIN_HZ, ATS_BFO_ANT_MAX_HZ);
  } else {
    act = adjustVolume(ui, delta);
  }
  ui.pending_actions = (ui.pending_actions | (act & ATS_ACT_ALL_MASK)) & 0xffff;
  return act;
}

function handleEczasTabClick(ui) {
  const editItem = eczasEditItem(ui.eczas_cursor);
  if (editItem !== MENU.COUNT) return editClick(ui, editItem, 'eczas_editing');
  ui.eczas_editing = false;
  switch (ui.eczas_cursor) {
    case ECZAS.OPEN_CLOCK:
      ui.view = VIEW.CLOCK;
      ui.prev_view = VIEW.CLOCK;
      return ACT.NONE;
    case ECZAS.OPEN_ANTENNA:
      ui.view = VIEW.ANTENNA;
      ui.prev_view = VIEW.ANTENNA;
      return ACT.NONE;
    default:
      ui.view = VIEW.MENU;
      return ACT.NONE;
  }
}

function handleMenuClick(ui) {
  const item = ui.menu_cursor;
  if (menuItemEditable(item)) return editClick(ui, item, 'menu_editing');
  ui.menu_editing = false;
  switch (item) {
    case MENU.ECZAS_TAB:
      ui.view = VIEW.ECZAS_TAB;
      ui.eczas_editing = false;
      ui.eczas_scroll = clampScroll(ui.eczas_cursor, ui.eczas_scroll, ATS_ECZAS_VISIBLE_ROWS, ECZAS.COUNT);
      return ACT.NONE;
    case MENU.CAL:
      ui.view = VIEW.CAL;
      ui.cal_editing = false;
      calClampScroll(ui);
      return ACT.NONE;
    case MENU.ANT_TUNE:
      // AUTO -> start scan; running scan -> cancel; manual ANTCAP -> back to AUTO
      if (!ui.ant_tune_busy && ui.antcap !== 0) {
        ui.antcap = 0;
        ui.dirty_radio = true;
        return ACT.RADIO_APPLY;
      }
      return ACT.ANT_TUNE;
    case MENU.BOOTLOADER:
      return ACT.BOOTLOADER;
    default:
      ui.view = ui.prev_view < VIEW.LIVE_COUNT ? ui.prev_view : VIEW.CLOCK;
      return ACT.NONE;
  }
}

/** Port of ats_ui_on_button(): returns the newly emitted ACT bitmask. */
export function uiButton(ui, ev) {
  let act = ACT.NONE;
  if (!ui || ev === BTN.NONE || ev == null) return act;

  if (ui.view === VIEW.CAL) {
    if (ev === BTN.LONG) {
      if (ui.cal_editing) ui.cal_editing = false;
      else ui.view = VIEW.MENU;
      return act;
    }
    act = handleCalClick(ui);
    ui.pending_actions = (ui.pending_actions | (act & ATS_ACT_ALL_MASK)) & 0xffff;
    return act;
  }

  if (ui.view === VIEW.ECZAS_TAB) {
    if (ev === BTN.LONG) {
      // Long press: cancel a running edit (stay), otherwise back to the menu
      if (ui.eczas_editing) ui.eczas_editing = false;
      else ui.view = VIEW.MENU;
      return act;
    }
    act = handleEczasTabClick(ui);
    ui.pending_actions = (ui.pending_actions | (act & ATS_ACT_ALL_MASK)) & 0xffff;
    return act;
  }

  if (ui.view === VIEW.MENU) {
    if (ev === BTN.LONG) {
      if (ui.menu_editing) ui.menu_editing = false;
      else ui.view = ui.prev_view < VIEW.LIVE_COUNT ? ui.prev_view : VIEW.CLOCK;
      return act;
    }
    act = handleMenuClick(ui);
    ui.pending_actions = (ui.pending_actions | (act & ATS_ACT_ALL_MASK)) & 0xffff;
    return act;
  }

  // Live screens 1..3: short click cycles live screens; long press opens MENU PROJEKTU
  if (ev === BTN.SHORT) {
    ui.view = (ui.view + 1) % VIEW.LIVE_COUNT;
    ui.prev_view = ui.view;
  } else if (ev === BTN.LONG) {
    ui.prev_view = ui.view;
    ui.view = VIEW.MENU;
    ui.menu_editing = false;
    ui.eczas_editing = false;
    ui.cal_editing = false;
    menuClampScroll(ui);
  }
  return act;
}

/** Rotate (delta != 0) then press (btn != NONE); returns combined newly emitted ACT bitmask. */
export function uiStep(ui, delta = 0, btn = BTN.NONE) {
  let act = 0;
  if (delta) act |= uiRotate(ui, delta);
  if (btn) act |= uiButton(ui, btn);
  return act >>> 0;
}

/** Port of ats_ui_take_actions(). */
export function uiTakeActions(ui) {
  const acts = ui.pending_actions & 0xffff;
  ui.pending_actions = ACT.NONE;
  return acts;
}

/** Human-readable Polish names of ACT bits (for logs). */
export function describeActions(acts) {
  const names = {
    RADIO_APPLY: 'SI4732: zastosuj radio',
    BACKLIGHT_APPLY: 'PWM podświetlenia',
    WIFI_TOGGLE: 'Wi-Fi przełącz',
    DNR_TOGGLE: 'DNR przełącz',
    USB_MODE_APPLY: 'Tryb USB: zapis NVS + restart (nowy PID)',
    MODE_CHANGED: 'Zmiana trybu',
    SPEAKER_TOGGLE: 'Głośnik AMP_EN',
    ROTATION_APPLY: 'MADCTL obrót',
    ENCODER_APPLY: 'Tryb enkodera',
    BOOTLOADER: 'ROM USB bootloader (BOOT)',
    ANT_TUNE: 'Auto-strojenie anteny (skan ANTCAP)',
    LANG_APPLY: 'Język LCD (zapis NVS)',
    CAL_APPLY: 'Kalibracja czasu (NVS + opóźnienia)',
  };
  return Object.entries(names).filter(([k]) => (acts & ACT[k]) !== 0).map(([, v]) => v);
}

/* ===================== Helpers & labels (ats_mini_ui.c) ===================== */

export const PL_WEEKDAYS = Object.freeze(['Niedziela', 'Poniedziałek', 'Wtorek', 'Środa', 'Czwartek', 'Piątek', 'Sobota']);
export const EN_WEEKDAYS = Object.freeze(['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday']);
export const ZH_WEEKDAYS = Object.freeze(['星期日', '星期一', '星期二', '星期三', '星期四', '星期五', '星期六']);

export const PL_MENU_LABELS = Object.freeze([
  'Zakładka PCSK-225', 'Tryb pracy', 'Serwer HTTP + Wi-Fi', 'Filtr szumów USB', 'Tryb USB',
  'Głośnik wewnętrzny', 'Głośność', 'Strojenie BFO', 'Auto-strojenie ant.', 'Częstotliwość LW', 'Jasność ekranu',
  'Obrót ekranu', 'Enkoder', 'Język', 'Kalibracja czasu', 'Tryb wgrywania (BOOT)', 'Powrót',
  'USB: NTP + WWW', 'USB: Radio (Audio)', 'USB: Czas (NMEA)',
]);
export const EN_MENU_LABELS = Object.freeze([
  'PCSK-225 tab', 'Operating mode', 'HTTP server + Wi-Fi', 'USB noise filter', 'USB mode',
  'Internal speaker', 'Volume', 'BFO tuning', 'Antenna auto-tune', 'LW frequency', 'Screen brightness',
  'Screen rotation', 'Encoder', 'Language', 'Time calibration', 'Flash mode (BOOT)', 'Back',
  'USB: NTP + WWW', 'USB: Radio (Audio)', 'USB: Time (NMEA)',
]);
export const ZH_MENU_LABELS = Object.freeze([
  'PCSK-225 页面', '工作模式', 'HTTP 服务器 + Wi-Fi', 'USB 降噪', 'USB 模式',
  '内置扬声器', '音量', 'BFO 微调', '天线自动调谐', '长波频率', '屏幕亮度',
  '屏幕旋转', '编码器', '语言', '时间 CAL', '烧录模式 (BOOT)', '返回',
  'USB: NTP + WWW', 'USB: 收音机 (音频)', 'USB: 时间 (NMEA)',
]);

export const PL_ECZAS_TAB_LABELS = Object.freeze([
  'Serwer HTTP + Wi-Fi', 'Odszumianie (USB/PCM)', 'Tryb USB', 'Głośnik wewnętrzny',
  'Widok Zegara Atomowego', 'Strojenie Anteny 225 kHz', 'Powrót do Menu',
]);
export const EN_ECZAS_TAB_LABELS = Object.freeze([
  'HTTP server + Wi-Fi', 'Denoise (USB/PCM)', 'USB mode', 'Internal speaker',
  'Atomic clock view', 'Antenna tuning 225 kHz', 'Back to menu',
]);
export const ZH_ECZAS_TAB_LABELS = Object.freeze([
  'HTTP 服务器 + Wi-Fi', '降噪 (USB/PCM)', 'USB 模式', '内置扬声器',
  '原子钟视图', '天线调谐 225 kHz', '返回菜单',
]);

export const PL_CAL_LABELS = Object.freeze([
  'Lokator', 'Szerokość', 'Długość', 'Opóźnienie analog.', 'Opóźnienie propag.', 'Propagacja AUTO', 'Powrót do Menu',
]);
export const EN_CAL_LABELS = Object.freeze([
  'Locator', 'Latitude', 'Longitude', 'Analog delay', 'Prop. delay', 'Prop. AUTO', 'Back to menu',
]);
export const ZH_CAL_LABELS = Object.freeze([
  'LOC', 'LAT', 'LON', 'ANALOG', 'PROP', 'AUTO', '返回菜单',
]);

export const PL_MODE_LABELS = Object.freeze(['PCSK-225', 'Jedynka AM', 'Fale Długie']);
export const EN_MODE_LABELS = Object.freeze(['PCSK-225', 'Jedynka AM', 'Longwave']);
export const ZH_MODE_LABELS = Object.freeze(['PCSK-225', '波兰一台', '长波']);
export const EN_USB_MODE_LABELS = Object.freeze(['Monitor', 'NTP Clock', 'Custom']);
export const ZH_USB_MODE_LABELS = Object.freeze(['监控', 'NTP 时钟', '自定义']);
export const LANG_TOKENS = Object.freeze(['pl', 'en', 'zh']);
export const LANG_NAMES = Object.freeze(['Polski', 'English', '中文']);

const byLang = (lang, pl, en, zh) => (lang === LANG.EN ? en : lang === LANG.ZH ? zh : pl);

/** Port of ats_lang_sanitize(): out of range -> Polski. */
export const langSanitize = (lang) => (Number.isInteger(lang) && lang >= 0 && lang < LANG.COUNT ? lang : LANG.PL);
export const langToken = (lang) => LANG_TOKENS[langSanitize(lang)];
export const langName = (lang) => LANG_NAMES[langSanitize(lang)];

/** Port of ats_lang_parse() (CLI "LANG PL|EN|ZH", case-insensitive). Returns a LANG value or null. */
export function langParse(text) {
  const words = {
    PL: LANG.PL, POL: LANG.PL, POLSKI: LANG.PL, POLISH: LANG.PL, 0: LANG.PL,
    EN: LANG.EN, ENG: LANG.EN, ENGLISH: LANG.EN, 1: LANG.EN,
    ZH: LANG.ZH, CN: LANG.ZH, 'ZH-CN': LANG.ZH, ZH_CN: LANG.ZH, CHINESE: LANG.ZH, 中文: LANG.ZH, 2: LANG.ZH,
  };
  const t = String(text ?? '').replace(/^[ \t]+/, '').replace(/[ \t\r\n]+$/, '');
  if (!t || /[ \t\r\n]/.test(t)) return null;
  const w = t.replace(/[a-z]/g, (c) => c.toUpperCase());
  return Object.prototype.hasOwnProperty.call(words, w) ? words[w] : null;
}

/** Port of ats_usb_mode_label(). */
export function usbModeLabel(m, lang) {
  const i = usbModeSanitize(m);
  return byLang(langSanitize(lang), USB_MODES[i].label_pl, EN_USB_MODE_LABELS[i], ZH_USB_MODE_LABELS[i]);
}

export function effectiveFreqKhz(ui) {
  if (!ui) return SI4732_ECZAS_AM_KHZ;
  if (ui.mode === MODE.ECZAS_SSB) return SI4732_ECZAS_SSB_KHZ;
  if (ui.mode === MODE.JEDYNKA_AM) return SI4732_ECZAS_AM_KHZ;
  return ui.lw_freq_khz;
}

/** PCSK-225 mode without an active SSB patch falls back to 225 kHz AM (never 224 kHz AM). */
export function tunedFreqKhz(ui, ssbActive) {
  if (ui && ui.mode === MODE.ECZAS_SSB && !ssbActive) return SI4732_ECZAS_AM_KHZ;
  return effectiveFreqKhz(ui);
}

export function modeName(mode) {
  return ['eczas', 'am', 'lw'][mode] || 'am';
}

/** Port of ats_mode_label(). */
export function modeLabel(mode, lang) {
  const tbl = byLang(lang, PL_MODE_LABELS, EN_MODE_LABELS, ZH_MODE_LABELS);
  return mode >= 0 && mode < MODE.COUNT ? tbl[mode] : tbl[MODE.JEDYNKA_AM];
}

export const modeLabelPl = (mode) => modeLabel(mode, LANG.PL);

export function viewName(view) {
  return ['clock', 'radio', 'antenna', 'menu', 'eczas', 'cal'][view] || 'clock';
}

/** Port of ats_menu_item_label(). */
export function menuItemLabel(item, lang) {
  if (!(item >= 0 && item < MENU.COUNT)) return '';
  return byLang(lang, PL_MENU_LABELS, EN_MENU_LABELS, ZH_MENU_LABELS)[item];
}

/** Port of ats_eczas_tab_label(). */
export function eczasTabLabel(item, lang) {
  if (!(item >= 0 && item < ECZAS.COUNT)) return '';
  return byLang(lang, PL_ECZAS_TAB_LABELS, EN_ECZAS_TAB_LABELS, ZH_ECZAS_TAB_LABELS)[item];
}

export const menuItemLabelPl = (item) => menuItemLabel(item, LANG.PL);
export const eczasTabLabelPl = (item) => eczasTabLabel(item, LANG.PL);

/** Port of ats_cal_item_label(). */
export function calItemLabel(item, lang) {
  if (!(item >= 0 && item < CAL.COUNT)) return '';
  return byLang(lang, PL_CAL_LABELS, EN_CAL_LABELS, ZH_CAL_LABELS)[item];
}

/** Port of ats_weekday_from_ymd() (Sakamoto, 0 = Niedziela). */
export function weekdayFromYmd(year, month, day) {
  const t = [0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4];
  if (month < 1 || month > 12 || day < 1 || day > 31) return 0;
  let y = year;
  if (month < 3) y -= 1;
  let w = (y + Math.trunc(y / 4) - Math.trunc(y / 100) + Math.trunc(y / 400) + t[month - 1] + day) % 7;
  if (w < 0) w += 7;
  return w;
}

/** Port of ats_weekday_name(). */
export function weekdayName(year, month, day, lang) {
  return byLang(lang, PL_WEEKDAYS, EN_WEEKDAYS, ZH_WEEKDAYS)[weekdayFromYmd(year, month, day)];
}

export const polishWeekday = (year, month, day) => weekdayName(year, month, day, LANG.PL);

const BAT_MV = [3200, 3550, 3720, 3860, 4020, 4180];
const BAT_PCT = [0, 15, 40, 65, 85, 100];

/** Port of ats_battery_mv_to_pct() (3.20 V -> 0%, 4.18 V -> 100%). */
export function batteryMvToPct(vbatMv) {
  vbatMv = u16(vbatMv);
  if (vbatMv <= BAT_MV[0]) return 0;
  if (vbatMv >= BAT_MV[5]) return 100;
  for (let i = 0; i < 5; ++i) {
    if (vbatMv <= BAT_MV[i + 1]) {
      const spanMv = BAT_MV[i + 1] - BAT_MV[i];
      const spanPct = BAT_PCT[i + 1] - BAT_PCT[i];
      return BAT_PCT[i] + Math.floor(((vbatMv - BAT_MV[i]) * spanPct) / spanMv);
    }
  }
  return 100;
}

/** Inverse of the battery curve: smallest mV that the firmware reports as >= pct. */
export function batteryPctToMv(pct) {
  pct = Math.max(0, Math.min(100, Math.round(pct)));
  if (pct <= 0) return BAT_MV[0];
  for (let mv = BAT_MV[0]; mv <= BAT_MV[5]; ++mv) {
    if (batteryMvToPct(mv) >= pct) return mv;
  }
  return BAT_MV[5];
}

function isCestEu(year, month, day, utcHour) {
  if (month < 3 || month > 10) return false;
  if (month > 3 && month < 10) return true;
  const t = [0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4];
  let y = year;
  if (month < 3) y -= 1;
  const w31 = (y + Math.trunc(y / 4) - Math.trunc(y / 100) + Math.trunc(y / 400) + t[month - 1] + 31) % 7;
  const lastSun = 31 - w31;
  if (month === 3) return day > lastSun || (day === lastSun && utcHour >= 1);
  return day < lastSun || (day === lastSun && utcHour < 1);
}

function unixToYmdhms(sec) {
  const days = Math.floor(sec / 86400);
  const rem = sec - days * 86400;
  const hour = Math.floor(rem / 3600);
  const minute = Math.floor((rem % 3600) / 60);
  const second = rem % 60;
  const z = days + 719468;
  const era = Math.floor((z >= 0 ? z : z - 146096) / 146097);
  const doe = z - era * 146097;
  const yoe = Math.floor((doe - Math.floor(doe / 1460) + Math.floor(doe / 36524) - Math.floor(doe / 146096)) / 365);
  let y = yoe + era * 400;
  const doy = doe - (365 * yoe + Math.floor(yoe / 4) - Math.floor(yoe / 100));
  const mp = Math.floor((5 * doy + 2) / 153);
  const d = doy - Math.floor((153 * mp + 2) / 5) + 1;
  const mo = mp < 10 ? mp + 3 : mp - 9;
  if (mo <= 2) y += 1;
  return { year: y, month: mo, day: d, hour, minute, second };
}

/**
 * Port of ats_mini_update_time() clock conversion: POSIX seconds (UTC) ->
 * Polish local time (CET/CEST, EU last-Sunday rules at 01:00 UTC).
 */
export function polishLocalTime(posixSec) {
  const sec = Math.floor(posixSec);
  const u = unixToYmdhms(sec);
  const cest = isCestEu(u.year, u.month, u.day, u.hour);
  const l = unixToYmdhms(sec + (cest ? 7200 : 3600));
  return { ...l, is_cest: cest };
}

/* ===================== Telemetry ===================== */

export const TEL_FIELDS = Object.freeze([
  'has_time', 'year', 'month', 'day', 'hour', 'minute', 'second', 'is_cest', 'fix_ok', 'frame_sync',
  'cnr_db', 'f_if_hz', 'rssi_dbuv', 'snr_db', 'adc_rms_pct', 'vbat_mv', 'usb_power', 'si4732_ok',
  'patch_loaded', 'am_patch_loaded', 'am_patch_active', 'patch_crc', 'am_patch_crc', 'patch_bytes', 'am_patch_bytes', 'ssb_active', 'wifi_paused_adc', 'wifi_state', 'wifi_ip', 'wifi_ssid', 'ntp_active',
  'ntp_requests', 'panel_name', 'wifi_sync_window', 'wifi_sync_rem_s', 'wifi_sync_auto', 'usb_reboot',
  'antcap_read', 'ant_tune_pct', 'ant_res', 'ant_res_cap', 'ant_res_rssi', 'ant_res_snr', 'ant_auto_rssi',
  'ant_auto_snr', 'ppm', 'si_ppm',
]);

/** Default DHCP hostname + SoftAP SSID of the ATS-Mini V4 (ATS_DEFAULT_HOSTNAME). */
export const ATS_DEFAULT_HOSTNAME = 'eczas-ats-mini-serwer';

/** Realistic ATS-Mini V4 power-on telemetry (Jedynka AM, no decoded time yet). */
export function createDefaultTelemetry() {
  return {
    has_time: false,
    year: 2026,
    month: 12,
    day: 1,
    hour: 12,
    minute: 0,
    second: 0,
    is_cest: false,
    fix_ok: false,
    frame_sync: false,
    cnr_db: f32(0),
    f_if_hz: f32(0),
    rssi_dbuv: 42,
    snr_db: 18,
    adc_rms_pct: 0,
    vbat_mv: 3950,
    usb_power: false,
    si4732_ok: true,
    patch_loaded: false,
    am_patch_loaded: false,
    am_patch_active: false,
    patch_crc: 0,
    am_patch_crc: 0,
    patch_bytes: 0,
    am_patch_bytes: 0,
    ssb_active: false,
    wifi_paused_adc: false,
    wifi_state: WIFI.OFF,
    wifi_ip: '',
    wifi_ssid: ATS_DEFAULT_HOSTNAME,
    ntp_active: false,
    ntp_requests: 0,
    panel_name: 'ST7789',
    wifi_sync_window: false,
    wifi_sync_rem_s: 0,
    wifi_sync_auto: false,
    usb_reboot: USB_REBOOT.NONE,
    antcap_read: 0,
    ant_tune_pct: 0,
    ant_res: ANT_RES.NONE,
    ant_res_cap: 0,
    ant_res_rssi: 0,
    ant_res_snr: 0,
    ant_auto_rssi: 0,
    ant_auto_snr: 0,
    ppm: f32(0),
    si_ppm: f32(0),
  };
}

/** Port of ats_format_telemetry_line() (USB-Serial Web Monitor line). */
export function formatTelemetryLine(ui, tel) {
  const bytes = snprintf(
    398,
    'ATS mode=%s freq=%u bfo=%d rssi=%u snr=%u antcap=%u antcap_rd=%u vol=%u spk=%d bl=%u rot=%u ' +
      'vbat=%u pct=%u usb=%d adc=%u si4732=%d patch=%d ssb_on=%d am_patch=%d am_on=%d ' +
      'patch_crc=%08X am_patch_crc=%08X patch_bytes=%u am_patch_bytes=%u wifi_pause=%d ' +
      'wifi=%d dnr=%d aud=%d view=%s panel=%s sync_win=%d sync_rem=%u usb_mode=%s usb_cust=%u lang=%s',
    modeName(ui.mode), tunedFreqKhz(ui, !!tel.ssb_active), ui.bfo_hz, u8(tel.rssi_dbuv), u8(tel.snr_db),
    u16(ui.antcap), u16(tel.antcap_read), ui.volume, ui.speaker_on ? 1 : 0, ui.backlight_pct, ui.rotate_180 ? 180 : 0, u16(tel.vbat_mv),
    batteryMvToPct(tel.vbat_mv), tel.usb_power ? 1 : 0, u8(tel.adc_rms_pct), tel.si4732_ok ? 1 : 0,
    tel.patch_loaded ? 1 : 0, tel.ssb_active ? 1 : 0, tel.am_patch_loaded ? 1 : 0, tel.am_patch_active ? 1 : 0, tel.patch_crc >>> 0, tel.am_patch_crc >>> 0,
    tel.patch_bytes >>> 0, tel.am_patch_bytes >>> 0,
    tel.wifi_paused_adc ? 1 : 0, ui.wifi_on ? 1 : 0, ui.dnr_on ? 1 : 0,
    ui.usb_audio_on ? 1 : 0, viewName(ui.view), cStr(tel.panel_name, 16).length ? cStr(tel.panel_name, 16) : 'NONE',
    tel.wifi_sync_window ? 1 : 0, u16(tel.wifi_sync_rem_s), usbModeToken(ui.usb_mode),
    usbCustomSanitize(u8(ui.usb_custom_mask)), langToken(u8(ui.lang)),
  );
  return new TextDecoder().decode(bytes);
}

/* ===================== Hourly xx:57 time-listen window (ats_sync_sched_*) ===================== */

export const ATS_SYNC_WIN_START_MIN = 57;
export const ATS_SYNC_WIN_DUR_S = 180;
export const ATS_SYNC_UNSYNCED_RUN_S = 3420;
export const ATS_SYNC_FRESH_FIX_S = 180;
export const ATS_SYNC_MIN_ENTRY_S = 15;
export const ATS_SYNC_FIX_AGE_NONE = 0xffffffff;
export const SYNC_EV = Object.freeze({ NONE: 0, ENTER: 1, EXIT_FIX: 2, EXIT_TIMEOUT: 3, CANCEL: 4 });

const u32 = (v) => Number(v) >>> 0;

/** Port of ats_sync_sched_init(). */
export function createSyncSched() {
  return {
    active: false, by_clock: false, prev_user_on: false, budget_s: 0, rem_s: 0,
    start_mono_s: 0, run_since_mono_s: 0, seq_at_start: 0, slot_end_mono_s: 0, slot_done_until_s: 0,
  };
}

const syncMonoBefore = (a, b) => ((u32(a) - u32(b)) | 0) < 0;

function syncSecsToHour(inp) {
  const m = Math.min(u8(inp.minute), 59);
  const s = Math.min(u8(inp.second), 59);
  return (60 - m) * 60 - s;
}

function syncLeave(s, monoS, ev) {
  s.slot_done_until_s = s.by_clock ? s.slot_end_mono_s : u32(monoS);
  s.active = false;
  s.rem_s = 0;
  s.run_since_mono_s = u32(monoS);
  return ev;
}

/** Port of ats_sync_sched_abort(): explicit WIFI ON/SET ends a running window. */
export function syncSchedAbort(s, monoS) {
  if (s.active) syncLeave(s, monoS, SYNC_EV.NONE);
  s.run_since_mono_s = u32(monoS);
}

/**
 * Port of ats_sync_sched_step(). inp = { wifi_user_on, has_time, minute, second,
 * mono_s, fix_seq, fix_age_s }. Returns a SYNC_EV value.
 */
export function syncSchedStep(s, inp) {
  const mono = u32(inp.mono_s);
  const fixSeq = u32(inp.fix_seq);
  if (!inp.wifi_user_on) {
    const wasActive = s.active;
    s.active = false;
    s.rem_s = 0;
    s.prev_user_on = false;
    return wasActive ? SYNC_EV.CANCEL : SYNC_EV.NONE;
  }
  const minute = u8(inp.minute);
  const inSlot = !!inp.has_time && minute >= ATS_SYNC_WIN_START_MIN && minute <= 59;
  if (!s.prev_user_on) {
    s.prev_user_on = true;
    s.run_since_mono_s = mono;
    s.slot_done_until_s = inSlot && u32(inp.fix_age_s) < ATS_SYNC_FRESH_FIX_S
      ? u32(mono + syncSecsToHour(inp)) : mono;
  }
  if (s.active) {
    if (fixSeq !== 0 && fixSeq !== s.seq_at_start) return syncLeave(s, mono, SYNC_EV.EXIT_FIX);
    const elapsed = u32(mono - s.start_mono_s);
    let rem = elapsed >= s.budget_s ? 0 : s.budget_s - elapsed;
    if (s.by_clock && inp.has_time) {
      const toHour = inSlot ? syncSecsToHour(inp) : 0;
      if (toHour < rem) rem = toHour;
    }
    s.rem_s = rem & 0xffff;
    if (rem === 0) return syncLeave(s, mono, SYNC_EV.EXIT_TIMEOUT);
    return SYNC_EV.NONE;
  }
  let budget;
  if (inSlot && !syncMonoBefore(mono, s.slot_done_until_s)) {
    const toHour = syncSecsToHour(inp);
    if (toHour < ATS_SYNC_MIN_ENTRY_S) {
      s.slot_done_until_s = u32(mono + toHour);
      return SYNC_EV.NONE;
    }
    budget = Math.min(toHour, ATS_SYNC_WIN_DUR_S);
    s.by_clock = true;
    s.slot_end_mono_s = u32(mono + toHour);
  } else if (!inp.has_time && u32(mono - s.run_since_mono_s) >= ATS_SYNC_UNSYNCED_RUN_S) {
    budget = ATS_SYNC_WIN_DUR_S;
    s.by_clock = false;
    s.slot_end_mono_s = u32(mono + budget);
  } else {
    return SYNC_EV.NONE;
  }
  s.active = true;
  s.budget_s = budget;
  s.rem_s = budget;
  s.start_mono_s = mono;
  s.seq_at_start = fixSeq;
  return SYNC_EV.ENTER;
}

/* ===================== RGB565 renderer (ats_mini_render.c) ===================== */

/** Every LCD string in Polski / English / 中文 ([pl, en, zh]), port of TXT[] in ats_mini_render.c. */
export const TXT = Object.freeze({
  PILL_LISTEN: ['NASŁUCH', 'LISTEN', '授时'],
  PILL_WIFI_ON: ['Wi-Fi WŁ', 'Wi-Fi ON', 'Wi-Fi 开'],
  PILL_SYNC: ['SYNCHR.', 'SYNC', '已同步'],
  PILL_RX: ['ODBIÓR', 'RX', '接收'],
  PILL_SEARCH: ['SZUKAM', 'SEARCH', '搜索'],
  NET_LISTEN_FMT: ['NASŁUCH CZASU 225 kHz (Wi-Fi za %u:%02u)', 'TIME LISTEN 225 kHz (Wi-Fi in %u:%02u)', '接收授时 225 kHz (Wi-Fi 余 %u:%02u)'],
  NET_CONNECTING: ['Wi-Fi: Łączenie / start serwera...', 'Wi-Fi: connecting / starting server...', 'Wi-Fi: 正在连接 / 启动服务器...'],
  NET_OFF: ['Serwer HTTP/Wi-Fi: WYŁ (Menu → włącz)', 'HTTP/Wi-Fi server: OFF (Menu → enable)', 'HTTP/Wi-Fi 服务器: 关 (菜单 → 开启)'],
  SYNC_HINT: ['Synchr. :57', 'Sync :57', '同步 :57'],
  MENU_TITLE: ['MENU PROJEKTU', 'PROJECT MENU', '项目菜单'],
  WIFI_IN_FMT: ['za %u:%02u', 'in %u:%02u', '余 %u:%02u'],
  OFF: ['WYŁ', 'OFF', '关'],
  ON: ['WŁ', 'ON', '开'],
  WAIT_FRAME: ['Oczekiwanie na ramkę PCSK-225...', 'Waiting for a PCSK-225 frame...', '等待 PCSK-225 时间帧...'],
  WIFI_PAUSES_ADC: ['Wi-Fi WŁ — odbiór ADC2 (IO11) wstrzymany', 'Wi-Fi ON — ADC2 (IO11) reception paused', 'Wi-Fi 开 — ADC2 (IO11) 接收已暂停'],
  AM_NEEDS_PATCH: ['Tryb AM — czas PCSK-225 wymaga patcha SSB', 'AM mode — PCSK-225 time needs the SSB patch', 'AM 模式 — PCSK-225 授时需要 SSB 补丁'],
  NO_PATCH: ['Brak patcha SSB — wgraj w Web Monitorze', 'No SSB patch — upload it in Web Monitor', '无 SSB 补丁 — 请在 Web Monitor 上传'],
  SSB_IDLE: ['Patch SSB wgrany, ale nieaktywny', 'SSB patch loaded, but not active', 'SSB 补丁已加载 — 关'],
  FOOT_FIXED_ADC: ['Poziom ADC stały (58) | Głośnik: WYŁ', 'Fixed ADC level (58) | Speaker: OFF', 'ADC 固定电平 (58) | 扬声器: 关'],
  FOOT_HOLD_MENU: ['Długi:Menu', 'Hold:Menu', '长按:菜单'],
  FOOT_VOL_BFO_FMT: ['Głośn: %2u | BFO: %+d Hz', 'Vol: %2u | BFO: %+d Hz', '音量: %2u | BFO: %+d Hz'],
  FOOT_CLICK_HOLD: ['Klik:Ekran | Długi:Menu', 'Click:Screen | Hold:Menu', '单击:切屏 | 长按:菜单'],
  FOOT_VOL_AM_FMT: ['Głośn: %2u | %u kHz AM', 'Vol: %2u | %u kHz AM', '音量: %2u | %u kHz AM'],
  FOOT_VOL_LW_FMT: ['Głośn: %2u | %u kHz', 'Vol: %2u | %u kHz', '音量: %2u | %u kHz'],
  RADIO_LW_FMT: ['FALE DŁUGIE %u kHz AM', 'LONGWAVE %u kHz AM', '长波 %u kHz AM'],
  RADIO_JEDYNKA: ['PR JEDYNKA 225 kHz AM', 'PR JEDYNKA 225 kHz AM', '波兰一台 225 kHz AM'],
  SIGNAL_QUALITY: ['Jakość sygnału', 'Signal quality', '信号质量'],
  SPEAKER_FMT: ['Głośnik: %s', 'Speaker: %s', '扬声器: %s'],
  VOLUME_FMT: ['Głośność: %u/63', 'Volume: %u/63', '音量: %u/63'],
  DNR_TITLE: ['Filtr szumów USB', 'USB noise filter', 'USB 降噪滤波'],
  DNR_ON: ['DNR (USB): WŁ', 'DNR (USB): ON', 'DNR (USB): 开'],
  DNR_OFF: ['DNR (USB): WYŁ', 'DNR (USB): OFF', 'DNR (USB): 关'],
  USB_MODE_TITLE: ['Tryb USB', 'USB mode', 'USB 模式'],
  TIME_LISTEN: ['NASŁUCH CZASU', 'TIME LISTEN', '接收授时'],
  WIFI_IN_LONG_FMT: ['Wi-Fi za %u:%02u', 'Wi-Fi in %u:%02u', 'Wi-Fi 余 %u:%02u'],
  SRV_ON: ['Serwer HTTP/NTP: WŁ', 'HTTP/NTP server: ON', 'HTTP/NTP 服务器: 开'],
  SRV_USB: ['Serwer HTTP/NTP: USB', 'HTTP/NTP server: USB', 'HTTP/NTP 服务器: USB'],
  SRV: ['Serwer HTTP/NTP', 'HTTP/NTP server', 'HTTP/NTP 服务器'],
  WIFI_STARTING: ['Uruchamianie Wi-Fi...', 'Starting Wi-Fi...', '正在启动 Wi-Fi...'],
  SRV_DISABLED: ['Wyłączony (WYŁ)', 'Disabled (OFF)', '已关闭 (关)'],
  FOOT_TURN_VOL_FMT: ['Obrót: Głośność %u/63', 'Turn: Volume %u/63', '旋转: 音量 %u/63'],
  ANT_TITLE: ['STROJENIE ANTENY 225 kHz', 'ANTENNA TUNING 225 kHz', '天线调谐 225 kHz'],
  ANT_CNR: ['Jakość PCSK-225 (CNR)', 'PCSK-225 quality (CNR)', 'PCSK-225 信号质量 (CNR)'],
  ANT_ADC: ['Wejście ADC (IO11)', 'ADC input (IO11)', 'ADC 输入 (IO11)'],
  ADC_LISTEN_FMT: ['NASŁUCH CZASU %u%%', 'TIME LISTEN %u%%', '接收授时 %u%%'],
  ADC_PAUSED: ['WSTRZ. (Wi-Fi)', 'PAUSED (Wi-Fi)', '暂停 (Wi-Fi)'],
  ADC_OK_FMT: ['SYGNAŁ OK %u%%', 'SIGNAL OK %u%%', '信号正常 %u%%'],
  ADC_WEAK_FMT: ['SŁABY %u%%', 'WEAK %u%%', '信号弱 %u%%'],
  ADC_NONE: ['BRAK IO11', 'NO IO11', 'IO11 无信号'],
  ERROR: ['BŁĄD', 'ERROR', '错误'],
  PATCH_LOADED: ['Patch SSB: WGRANY (NVS)', 'SSB patch: LOADED (NVS)', 'SSB 补丁: 已加载 (NVS)'],
  PATCH_NONE: ['Patch SSB: BRAK (wgraj w Web Monitorze)', 'SSB patch: NONE (upload in Web Monitor)', 'SSB 补丁: 无 (请在 Web Monitor 上传)'],
  PATCH_BOTH_FMT: ['SSB: %s | AM: %s', 'SSB: %s | AM: %s', 'SSB: %s | AM: %s'],
  PATCH_YES: ['WGRANY', 'LOADED', '已加载'],
  PATCH_NO: ['BRAK', 'NONE', '无'],
  FOOT_TURN_LW_FMT: ['Obrót: %u kHz (±1)', 'Turn: %u kHz (±1)', '旋转: %u kHz (±1)'],
  FOOT_TURN_BFO_FMT: ['Obrót: BFO %+d Hz (±%d)', 'Turn: BFO %+d Hz (±%d)', '旋转: BFO %+d Hz (±%d)'],
  EDIT_HINT: ['Obrót: Zmień | Klik: Zatwierdź | Długi: Anuluj', 'Turn: change | Click: confirm | Hold: cancel', '旋转: 更改 | 单击: 确认 | 长按: 取消'],
  EDIT_HINT_USB: ['Obrót: Zmień | Klik: Restart USB | Długi: Anuluj', 'Turn: change | Click: restart USB | Hold: cancel', '旋转: 更改 | 单击: 重启 USB | 长按: 取消'],
  IO11_PAUSED: ['IO11: WSTRZ.', 'IO11: PAUSED', 'IO11: 暂停'],
  TAB_LISTEN_FMT: ['NASŁUCH CZASU (Wi-Fi za %u:%02u)', 'TIME LISTEN (Wi-Fi in %u:%02u)', '接收授时 (Wi-Fi 余 %u:%02u)'],
  TAB_FOOT: ['Klik: edytuj / otwórz', 'Click: edit / open', '单击: 编辑 / 打开'],
  TAB_FOOT_HOLD: ['Długi: Menu', 'Hold: Menu', '长按: 菜单'],
  ANT_SCAN_FMT: ['Skan ANTCAP %u%% | RSSI %u | Klik: przerwij', 'ANTCAP scan %u%% | RSSI %u | Click: stop', 'ANTCAP 扫描 %u%% | RSSI %u | 单击: 停止'],
  ANT_RES_MANUAL_FMT: ['Wynik: %u RSSI %u SNR %u (AUTO %u/%u)', 'Result: %u RSSI %u SNR %u (AUTO %u/%u)', '结果: %u RSSI %u SNR %u (AUTO %u/%u)'],
  ANT_RES_AUTO_FMT: ['Wynik: AUTO najlepsze (RSSI %u SNR %u)', 'Result: AUTO is best (RSSI %u SNR %u)', '结果: AUTO 最佳 (RSSI %u SNR %u)'],
  ANT_CANCEL: ['Skan przerwany - przywrócono ustawienie', 'Scan stopped - previous setting restored', '扫描已中止 - 已恢复原设置'],
  ANT_FAIL: ['Błąd SI4732 - skan przerwany', 'SI4732 error - scan stopped', 'SI4732 错误 - 扫描已中止'],
  ANT_MANUAL_FMT: ['Ręcznie %u | Klik: powrót do AUTO', 'Manual %u | Click: back to AUTO', '手动 %u | 单击: 恢复 AUTO'],
  ANT_HINT: ['Klik: skan ANTCAP (AUTO vs 1..6143)', 'Click: ANTCAP scan (AUTO vs 1..6143)', '单击: 扫描 ANTCAP (AUTO vs 1..6143)'],
  OPEN: ['OTWÓRZ →', 'OPEN →', '打开 →'],
  NO_PATCH_MODE: ['PCSK-225 (brak patcha)', 'PCSK-225 (no patch)', 'PCSK-225 (无补丁)'],
  ENC_HALF: ['Półkrok', 'Half-step', '半步'],
  ENC_FULL: ['Pełny', 'Full-step', '全步'],
  ENTER: ['WEJDŹ →', 'ENTER →', '进入 →'],
  SCAN_PCT_FMT: ['Skan... %u%%', 'Scan... %u%%', '扫描... %u%%'],
  MENU_FOOT: ['Klik: edytuj/otwórz | Długi: powrót', 'Click: edit/open | Hold: back', '单击: 编辑/打开 | 长按: 返回'],
  BOOT_TITLE: ['TRYB BOOTLOADER...', 'BOOTLOADER MODE...', 'BOOTLOADER 模式...'],
  BOOT_FLASH: ['Wgraj firmware w Web Flasherze', 'Flash firmware in Web Flasher', '请在 Web Flasher 中烧录固件'],
  BOOT_PORT: ['port: USB JTAG/serial (303A:1001)', 'port: USB JTAG/serial (303A:1001)', '端口: USB JTAG/serial (303A:1001)'],
  BOOT_EXIT: ['Wyjście: wyłącz i włącz zasilanie', 'Exit: power off and on again', '退出: 断电后重新上电'],
  USB_TITLE: ['ZMIANA TRYBU USB', 'USB MODE CHANGE', '切换 USB 模式'],
  USB_RESTART_FMT: ['Restart → %s', 'Restart → %s', '重启 → %s'],
  USB_DETECT: ['Komputer wykryje nowe urządzenie', 'The PC will detect a new device', '电脑将识别到新设备'],
  CAL_TITLE: ['KALIBRACJA', 'CALIBRATION', '时间 CAL'],
  CAL_PPM_FMT: ['PPM %+.2f', 'PPM %+.2f', 'PPM %+.2f'],
  CAL_AUTO_ON: ['AUTO', 'AUTO', 'AUTO'],
  CAL_AUTO_OFF: ['RĘCZNIE', 'MANUAL', 'MANUAL'],
  CAL_FOOT: ['LOC: przybliżenie, podaj LAT/LON', 'LOC is approx. Enter LAT/LON', 'LOC LAT/LON'],
  CAL_EDIT_HINT: ['Obrót: znak | Klik: dalej | Długi: Anuluj', 'Turn: digit | Click: next | Hold: cancel', '旋转: 更改 | 单击: 确认 | 长按: 取消'],
});

export const rgb565 = (r, g, b) => (((r & 0xf8) << 8) | ((g & 0xfc) << 3) | ((b & 0xf8) >> 3)) & 0xffff;

export const COL = Object.freeze({
  BG: rgb565(9, 15, 29),
  HDR: rgb565(16, 30, 56),
  CARD: rgb565(19, 34, 62),
  CARD_HI: rgb565(26, 48, 86),
  BORDER: rgb565(48, 78, 122),
  TEXT: rgb565(244, 248, 255),
  MUTED: rgb565(152, 168, 192),
  CYAN: rgb565(56, 189, 248),
  GREEN: rgb565(34, 197, 94),
  AMBER: rgb565(251, 191, 36),
  RED: rgb565(239, 68, 68),
  PURPLE: rgb565(168, 85, 247),
  OFF_PILL: rgb565(51, 65, 85),
  DARK_BAR: rgb565(30, 43, 66),
});

function fillRect(ctx, x, y, w, h, col) {
  const x1 = x < 0 ? 0 : x;
  const x2 = x + w > ATS_LCD_W ? ATS_LCD_W : x + w;
  const y1 = y < ctx.y0 ? ctx.y0 : y;
  const y2 = y + h > ctx.y0 + ctx.h ? ctx.y0 + ctx.h : y + h;
  if (x1 >= x2 || y1 >= y2) return;
  const px = ctx.swap ? ((col >> 8) | (col << 8)) & 0xffff : col;
  const buf = ctx.buf;
  for (let ry = y1; ry < y2; ++ry) {
    const base = (ry - ctx.y0) * ATS_LCD_W;
    buf.fill(px, base + x1, base + x2);
  }
}

function drawRectFrame(ctx, x, y, w, h, col) {
  fillRect(ctx, x, y, w, 1, col);
  fillRect(ctx, x, y + h - 1, w, 1, col);
  fillRect(ctx, x, y, 1, h, col);
  fillRect(ctx, x + w - 1, y, 1, h, col);
}

function drawBar(ctx, x, y, w, h, pct, fillCol) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  fillRect(ctx, x, y, w, h, COL.DARK_BAR);
  const fw = Math.trunc((w * pct) / 100);
  if (fw > 0) fillRect(ctx, x, y, fw, h, fillCol);
}

function drawCheckbox(ctx, x, y, checked, focused) {
  if (checked) {
    fillRect(ctx, x, y, 12, 12, COL.GREEN);
    drawRectFrame(ctx, x, y, 12, 12, focused ? COL.TEXT : COL.GREEN);
    fillRect(ctx, x + 2, y + 6, 2, 2, COL.BG);
    fillRect(ctx, x + 3, y + 7, 2, 2, COL.BG);
    fillRect(ctx, x + 4, y + 8, 2, 2, COL.BG);
    fillRect(ctx, x + 5, y + 7, 2, 2, COL.BG);
    fillRect(ctx, x + 6, y + 6, 2, 2, COL.BG);
    fillRect(ctx, x + 7, y + 5, 2, 2, COL.BG);
    fillRect(ctx, x + 8, y + 4, 2, 2, COL.BG);
    fillRect(ctx, x + 9, y + 3, 2, 2, COL.BG);
  } else {
    fillRect(ctx, x, y, 12, 12, COL.BG);
    drawRectFrame(ctx, x, y, 12, 12, focused ? COL.CYAN : COL.MUTED);
  }
}

function drawGlyph(ctx, x, y, cp, scale, col) {
  const gh = ATS_FONT_H * scale;
  if (y + gh <= ctx.y0 || y >= ctx.y0 + ctx.h) return;
  const g = fontLookup(cp);
  for (let gy = 0; gy < ATS_FONT_H; ++gy) {
    const row = g[gy];
    if (row === 0) continue;
    const py = y + gy * scale;
    if (py + scale <= ctx.y0 || py >= ctx.y0 + ctx.h) continue;
    for (let gx = 0; gx < ATS_FONT_W; ++gx) {
      if ((row & (1 << (ATS_FONT_W - 1 - gx))) !== 0) {
        fillRect(ctx, x + gx * scale, py, scale, scale, col);
      }
    }
  }
}

function drawCjkGlyph(ctx, x, y, rows, scale, col) {
  const gh = ATS_FONT_H * scale;
  if (y + gh <= ctx.y0 || y >= ctx.y0 + ctx.h) return;
  for (let gy = 0; gy < ATS_FONT_H; ++gy) {
    const row = rows[gy];
    if (row === 0) continue;
    const py = y + gy * scale;
    if (py + scale <= ctx.y0 || py >= ctx.y0 + ctx.h) continue;
    for (let gx = 0; gx < ATS_FONT_CJK_W; ++gx) {
      if ((row & (1 << (ATS_FONT_CJK_W - 1 - gx))) !== 0) {
        fillRect(ctx, x + gx * scale, py, scale, scale, col);
      }
    }
  }
}

function drawText(ctx, x, y, utf8, scale, col) {
  if (utf8 == null || scale <= 0) return;
  const bytes = toUtf8(utf8);
  let pos = 0;
  for (;;) {
    const [cp, next] = utf8Next(bytes, pos);
    if (cp === 0) break;
    pos = next;
    const cjk = fontLookupCjk(cp);
    if (cjk) {
      drawCjkGlyph(ctx, x, y, cjk, scale, col);
      x += ATS_FONT_CJK_ADV * scale;
    } else {
      drawGlyph(ctx, x, y, cp, scale, col);
      x += ATS_FONT_ADV * scale;
    }
    if (x >= ATS_LCD_W) break;
  }
}

function drawTextCentered(ctx, cx, y, utf8, scale, col) {
  const w = fontMeasurePx(utf8, scale);
  drawText(ctx, cx - Math.trunc(w / 2), y, utf8, scale, col);
}

function drawTextRight(ctx, rightX, y, utf8, scale, col) {
  const w = fontMeasurePx(utf8, scale);
  drawText(ctx, rightX - w, y, utf8, scale, col);
}

const CNR_K = f32(100 / 35);

function cnrToPct(cnrDb) {
  let pct = Math.trunc(f32(f32(f32(cnrDb) + 5) * CNR_K));
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

function rssiToPct(rssi) {
  let pct = Math.trunc((u8(rssi) * 100) / 80);
  if (pct > 100) pct = 100;
  return pct;
}

function drawBatteryWidget(ctx, tel) {
  const pct = batteryMvToPct(tel.vbat_mv);
  const col = tel.usb_power ? COL.CYAN : pct >= 35 ? COL.GREEN : pct >= 15 ? COL.AMBER : COL.RED;
  drawRectFrame(ctx, 244, 6, 24, 12, col);
  fillRect(ctx, 268, 9, 2, 6, col);
  const fw = tel.usb_power ? 20 : Math.trunc((pct * 20) / 100);
  if (fw > 0) fillRect(ctx, 246, 8, fw, 8, col);
  const batBuf = tel.usb_power ? snprintf(12, 'USB') : snprintf(12, '%u%%', pct);
  drawText(ctx, 274, 7, batBuf, 1, col);
}

function drawSyncPill(ctx, x, ui, tel) {
  let stTxt;
  let stBg;
  let stFg = COL.BG;
  if (tel.wifi_sync_window) {
    fillRect(ctx, x, 3, 68, 18, COL.CYAN);
    drawRectFrame(ctx, x, 3, 68, 18, COL.AMBER);
    drawRectFrame(ctx, x + 1, 4, 66, 16, COL.AMBER);
    drawTextCentered(ctx, x + 34, 7, TXT.PILL_LISTEN[ctx.lang], 1, COL.BG);
    return;
  }
  if (tel.wifi_paused_adc || ui.wifi_on) {
    stTxt = TXT.PILL_WIFI_ON[ctx.lang];
    stBg = COL.PURPLE;
    stFg = COL.TEXT;
  } else if (tel.fix_ok) {
    stTxt = TXT.PILL_SYNC[ctx.lang];
    stBg = COL.GREEN;
  } else if (tel.frame_sync) {
    stTxt = TXT.PILL_RX[ctx.lang];
    stBg = COL.CYAN;
  } else {
    stTxt = TXT.PILL_SEARCH[ctx.lang];
    stBg = COL.AMBER;
  }
  fillRect(ctx, x, 3, 68, 18, stBg);
  drawTextCentered(ctx, x + 34, 7, stTxt, 1, stFg);
}

const syncMin = (tel) => Math.trunc(u16(tel.wifi_sync_rem_s) / 60);
const syncSec = (tel) => u16(tel.wifi_sync_rem_s) % 60;

function formatWifiSummary(ctx, cap, ui, tel) {
  const ip = cStr(tel.wifi_ip, 20);
  const ssid = cStr(tel.wifi_ssid, 33);
  if (tel.wifi_sync_window) {
    return snprintf(cap, TXT.NET_LISTEN_FMT[ctx.lang], syncMin(tel), syncSec(tel));
  }
  if (tel.wifi_state === WIFI.CONNECTED && ip.length) {
    return snprintf(cap, 'HTTP/NTP: %s', ip);
  }
  if (tel.wifi_state === WIFI.AP) {
    return snprintf(cap, 'AP: %s  %s', ssid.length ? ssid : ATS_DEFAULT_HOSTNAME, ip.length ? ip : '192.168.4.1');
  }
  if (tel.wifi_state === WIFI.CONNECTING || ui.wifi_on) {
    return snprintf(cap, '%s', TXT.NET_CONNECTING[ctx.lang]);
  }
  if (usbModeResolve(u8(ui.usb_mode), u8(ui.usb_custom_mask)).has_ncm) {
    return snprintf(cap, 'USB NTP: %s', ECZAS_USB_NET_IP);
  }
  return snprintf(cap, '%s', TXT.NET_OFF[ctx.lang]);
}

function netColor(ui, tel) {
  if (tel.wifi_sync_window) return COL.CYAN;
  if (tel.wifi_state === WIFI.OFF && !ui.wifi_on && usbModeResolve(u8(ui.usb_mode), u8(ui.usb_custom_mask)).has_ncm) return COL.GREEN;
  return tel.wifi_state === WIFI.CONNECTED ? COL.GREEN
    : tel.wifi_state === WIFI.AP ? COL.PURPLE
      : ui.wifi_on ? COL.AMBER : COL.MUTED;
}

/** Port of draw_net_line(): status line + right-aligned "Synchr. :57" hint when it fits. */
function drawNetLine(ctx, x, y, rightX, ui, tel) {
  const line = formatWifiSummary(ctx, 64, ui, tel);
  drawText(ctx, x, y, line, 1, netColor(ui, tel));
  if (tel.wifi_sync_auto && !tel.wifi_sync_window && tel.has_time) {
    const hint = TXT.SYNC_HINT[ctx.lang];
    const lw = fontMeasurePx(line, 1);
    const hw = fontMeasurePx(hint, 1);
    if (x + lw + 12 <= rightX - hw) drawTextRight(ctx, rightX, y, hint, 1, COL.CYAN);
  }
}

function renderHeader(ctx, ui, tel) {
  fillRect(ctx, 0, 0, ATS_LCD_W, 24, COL.HDR);
  fillRect(ctx, 0, 24, ATS_LCD_W, 1, COL.BORDER);

  if (ui.view === VIEW.MENU) {
    drawText(ctx, 8, 2, TXT.MENU_TITLE[ctx.lang], 2, COL.CYAN);
    const idx = snprintf(16, '%u/%u', menuItemRow(ui, ui.menu_cursor) + 1, menuRowCount(ui));
    drawTextRight(ctx, 236, 7, idx, 1, COL.MUTED);
    drawBatteryWidget(ctx, tel);
    return;
  }
  if (ui.view === VIEW.ECZAS_TAB) {
    drawText(ctx, 8, 2, 'PCSK-225', 2, COL.CYAN);
    drawSyncPill(ctx, 118, ui, tel);
    drawBatteryWidget(ctx, tel);
    return;
  }
  if (ui.view === VIEW.CAL) {
    drawText(ctx, 8, 2, TXT.CAL_TITLE[ctx.lang], 2, COL.CYAN);
    drawTextRight(ctx, 236, 7, snprintf(20, TXT.CAL_PPM_FMT[ctx.lang], f32(tel.ppm)), 1, COL.MUTED);
    drawBatteryWidget(ctx, tel);
    return;
  }

  const modeCol = ui.mode === MODE.ECZAS_SSB ? COL.CYAN : COL.AMBER;
  fillRect(ctx, 4, 3, 84, 18, COL.CARD);
  drawRectFrame(ctx, 4, 3, 84, 18, modeCol);
  drawTextCentered(ctx, 46, 7, modeLabel(ui.mode, ctx.lang), 1, modeCol);

  drawSyncPill(ctx, 93, ui, tel);

  const syncWin = !!tel.wifi_sync_window;
  const wifiAct = syncWin || ui.wifi_on || tel.wifi_state !== WIFI.OFF;
  const wfCol = syncWin ? COL.CYAN : tel.wifi_state === WIFI.CONNECTED ? COL.GREEN
    : tel.wifi_state === WIFI.AP ? COL.PURPLE : wifiAct ? COL.AMBER : COL.MUTED;
  fillRect(ctx, 166, 3, 72, 18, COL.CARD);
  drawRectFrame(ctx, 166, 3, 72, 18, wifiAct ? wfCol : COL.BORDER);
  fillRect(ctx, 171, 14, 2, 4, wfCol);
  fillRect(ctx, 175, 11, 2, 7, wifiAct ? wfCol : COL.OFF_PILL);
  fillRect(ctx, 179, 8, 2, 10,
    tel.wifi_state === WIFI.CONNECTED || tel.wifi_state === WIFI.AP ? wfCol : COL.OFF_PILL);
  if (syncWin) {
    drawText(ctx, 185, 7, snprintf(16, TXT.WIFI_IN_FMT[ctx.lang], syncMin(tel), syncSec(tel)), 1, wfCol);
  } else {
    drawText(ctx, 185, 7, wifiAct ? 'Wi-Fi' : TXT.OFF[ctx.lang], 1, wfCol);
  }

  drawBatteryWidget(ctx, tel);
}

function renderFooterBar(ctx) {
  fillRect(ctx, 0, 144, ATS_LCD_W, 26, COL.HDR);
  fillRect(ctx, 0, 144, ATS_LCD_W, 1, COL.BORDER);
}

function renderClockScreen(ctx, ui, tel) {
  let line;
  const cnr = f32(tel.cnr_db);

  if (tel.has_time) {
    line = snprintf(64, '%02u:%02u:%02u', u8(tel.hour), u8(tel.minute), u8(tel.second));
    drawTextCentered(ctx, ATS_LCD_W / 2, 26, line, 4, tel.fix_ok ? COL.TEXT : COL.CYAN);

    line = snprintf(64, '%s %02u.%02u.%04u %s',
      weekdayName(u16(tel.year), u8(tel.month), u8(tel.day), ctx.lang),
      u8(tel.day), u8(tel.month), u16(tel.year), tel.is_cest ? 'CEST' : 'CET');
    drawTextCentered(ctx, ATS_LCD_W / 2, 69, line, 1, COL.TEXT);

    const secPct = Math.trunc((u8(tel.second) * 100) / 59);
    drawBar(ctx, 14, 83, 292, 7, secPct, tel.fix_ok ? COL.GREEN : COL.CYAN);
    fillRect(ctx, 14 + 73, 83, 1, 7, COL.BG);
    fillRect(ctx, 14 + 146, 83, 1, 7, COL.BG);
    fillRect(ctx, 14 + 219, 83, 1, 7, COL.BG);
  } else {
    drawTextCentered(ctx, ATS_LCD_W / 2, 26, '--:--:--', 4, COL.MUTED);
    let msg = TXT.WAIT_FRAME[ctx.lang];
    let msgCol = COL.CYAN;
    if (tel.wifi_paused_adc) {
      msg = TXT.WIFI_PAUSES_ADC[ctx.lang];
      msgCol = COL.PURPLE;
    } else if (ui.mode !== MODE.ECZAS_SSB) {
      msg = TXT.AM_NEEDS_PATCH[ctx.lang];
      msgCol = COL.AMBER;
    } else if (!tel.patch_loaded) {
      msg = TXT.NO_PATCH[ctx.lang];
      msgCol = COL.AMBER;
    } else if (!tel.ssb_active) {
      msg = TXT.SSB_IDLE[ctx.lang];
      msgCol = COL.AMBER;
    }
    drawTextCentered(ctx, ATS_LCD_W / 2, 69, msg, 1, msgCol);
    drawBar(ctx, 14, 83, 292, 7, rssiToPct(tel.rssi_dbuv), COL.AMBER);
  }

  fillRect(ctx, 6, 95, 308, 45, COL.CARD);
  drawRectFrame(ctx, 6, 95, 308, 45, COL.BORDER);

  drawText(ctx, 12, 100, 'CNR', 1, COL.CYAN);
  drawBar(ctx, 36, 102, 66, 7, cnrToPct(cnr), cnr >= 14 ? COL.GREEN : cnr >= 6 ? COL.AMBER : COL.RED);
  line = snprintf(64, '%+4.1f dB', cnr);
  drawText(ctx, 108, 100, line, 1, COL.TEXT);

  line = snprintf(64, 'RSSI %2u  SNR %2u', u8(tel.rssi_dbuv), u8(tel.snr_db));
  drawTextRight(ctx, 306, 100, line, 1, COL.AMBER);
  fillRect(ctx, 10, 115, 300, 1, COL.BORDER);

  drawNetLine(ctx, 12, 122, 306, ui, tel);

  renderFooterBar(ctx);
  if (ui.mode === MODE.ECZAS_SSB && tel.ssb_active && !ui.speaker_on) {
    drawText(ctx, 8, 152, TXT.FOOT_FIXED_ADC[ctx.lang], 1, COL.TEXT);
    drawTextRight(ctx, 314, 152, TXT.FOOT_HOLD_MENU[ctx.lang], 1, COL.CYAN);
  } else if (ui.mode === MODE.ECZAS_SSB && tel.ssb_active) {
    line = snprintf(64, TXT.FOOT_VOL_BFO_FMT[ctx.lang], ui.volume, ui.bfo_hz);
    drawText(ctx, 8, 152, line, 1, COL.TEXT);
    drawTextRight(ctx, 314, 152, TXT.FOOT_CLICK_HOLD[ctx.lang], 1, COL.CYAN);
  } else if (ui.mode === MODE.ECZAS_SSB) {
    line = snprintf(64, TXT.FOOT_VOL_AM_FMT[ctx.lang], ui.volume, tunedFreqKhz(ui, false));
    drawText(ctx, 8, 152, line, 1, COL.TEXT);
    drawTextRight(ctx, 314, 152, TXT.FOOT_CLICK_HOLD[ctx.lang], 1, COL.CYAN);
  } else if (ui.mode === MODE.LW_TUNE) {
    line = snprintf(64, TXT.FOOT_VOL_LW_FMT[ctx.lang], ui.volume, ui.lw_freq_khz);
    drawText(ctx, 8, 152, line, 1, COL.TEXT);
    drawTextRight(ctx, 314, 152, TXT.FOOT_CLICK_HOLD[ctx.lang], 1, COL.CYAN);
  } else {
    line = snprintf(64, TXT.FOOT_VOL_BFO_FMT[ctx.lang], ui.volume, ui.bfo_hz);
    drawText(ctx, 8, 152, line, 1, COL.TEXT);
    drawTextRight(ctx, 314, 152, TXT.FOOT_CLICK_HOLD[ctx.lang], 1, COL.CYAN);
  }
}

function renderRadioScreen(ctx, ui, tel) {
  let line;
  const rssi = u8(tel.rssi_dbuv);

  fillRect(ctx, 6, 28, 308, 28, COL.CARD);
  drawRectFrame(ctx, 6, 28, 308, 28, COL.AMBER);
  if (ui.mode === MODE.LW_TUNE) {
    line = snprintf(64, TXT.RADIO_LW_FMT[ctx.lang], ui.lw_freq_khz);
  } else {
    line = snprintf(64, '%s', TXT.RADIO_JEDYNKA[ctx.lang]);
  }
  drawTextCentered(ctx, ATS_LCD_W / 2, 32, line, 2, COL.AMBER);

  drawText(ctx, 8, 60, TXT.SIGNAL_QUALITY[ctx.lang], 1, COL.CYAN);
  line = snprintf(64, 'RSSI %2u dBµV | SNR %2u dB', rssi, u8(tel.snr_db));
  drawTextRight(ctx, 312, 60, line, 1, COL.TEXT);
  const smCol = rssi >= 35 ? COL.GREEN : rssi >= 20 ? COL.AMBER : COL.RED;
  drawBar(ctx, 8, 72, 304, 8, rssiToPct(rssi), smCol);

  fillRect(ctx, 6, 85, 151, 26, COL.CARD);
  drawRectFrame(ctx, 6, 85, 151, 26, ui.speaker_on ? COL.GREEN : COL.BORDER);
  line = snprintf(64, TXT.SPEAKER_FMT[ctx.lang], ui.speaker_on ? TXT.ON[ctx.lang] : TXT.OFF[ctx.lang]);
  drawText(ctx, 12, 87, line, 1, ui.speaker_on ? COL.GREEN : COL.MUTED);
  line = snprintf(64, TXT.VOLUME_FMT[ctx.lang], ui.volume);
  drawText(ctx, 12, 99, line, 1, COL.TEXT);

  fillRect(ctx, 163, 85, 151, 26, COL.CARD);
  drawRectFrame(ctx, 163, 85, 151, 26, ui.dnr_on ? COL.GREEN : COL.BORDER);
  drawText(ctx, 169, 87, TXT.DNR_TITLE[ctx.lang], 1, COL.MUTED);
  drawText(ctx, 169, 99, ui.dnr_on ? TXT.DNR_ON[ctx.lang] : TXT.DNR_OFF[ctx.lang], 1, ui.dnr_on ? COL.GREEN : COL.TEXT);

  const usbNcm = usbModeResolve(u8(ui.usb_mode), u8(ui.usb_custom_mask)).has_ncm;
  fillRect(ctx, 6, 114, 151, 26, COL.CARD);
  drawRectFrame(ctx, 6, 114, 151, 26, usbNcm ? COL.CYAN : COL.BORDER);
  drawText(ctx, 12, 116, TXT.USB_MODE_TITLE[ctx.lang], 1, COL.MUTED);
  if (usbModeSanitize(u8(ui.usb_mode)) === USB_MODE.CUSTOM) {
    const funcs = usbCustomFormat(usbCustomSanitize(u8(ui.usb_custom_mask)));
    line = snprintf(64, '%s: %s', usbModeLabel(USB_MODE.CUSTOM, ctx.lang), funcs);
  } else {
    line = snprintf(64, '%s', usbModeLabel(u8(ui.usb_mode), ctx.lang));
  }
  drawText(ctx, 12, 128, line, 1, usbNcm ? COL.CYAN : COL.TEXT);

  const syncWin = !!tel.wifi_sync_window;
  const srvOn = !syncWin && (tel.wifi_state === WIFI.CONNECTED || tel.wifi_state === WIFI.AP);
  const usbSrv = usbNcm && !ui.wifi_on;
  fillRect(ctx, 163, 114, 151, 26, COL.CARD);
  drawRectFrame(ctx, 163, 114, 151, 26, syncWin ? COL.CYAN : srvOn ? COL.PURPLE : usbSrv ? COL.GREEN : COL.BORDER);
  if (syncWin) {
    drawText(ctx, 169, 116, TXT.TIME_LISTEN[ctx.lang], 1, COL.CYAN);
    line = snprintf(64, TXT.WIFI_IN_LONG_FMT[ctx.lang], syncMin(tel), syncSec(tel));
    drawText(ctx, 169, 128, line, 1, COL.AMBER);
  } else if (srvOn) {
    const ipB = cStr(tel.wifi_ip, 20);
    drawText(ctx, 169, 116, TXT.SRV_ON[ctx.lang], 1, COL.PURPLE);
    line = snprintf(64, 'http://%s', ipB.length ? ipB : '192.168.4.1');
    drawText(ctx, 169, 128, line, 1, COL.GREEN);
  } else if (usbSrv) {
    drawText(ctx, 169, 116, TXT.SRV_USB[ctx.lang], 1, COL.GREEN);
    drawText(ctx, 169, 128, `http://${ECZAS_USB_NET_IP}`, 1, COL.GREEN);
  } else {
    drawText(ctx, 169, 116, TXT.SRV[ctx.lang], 1, COL.MUTED);
    if (ui.wifi_on) {
      drawText(ctx, 169, 128, TXT.WIFI_STARTING[ctx.lang], 1, COL.AMBER);
    } else {
      drawText(ctx, 169, 128, TXT.SRV_DISABLED[ctx.lang], 1, COL.TEXT);
    }
  }

  renderFooterBar(ctx);
  line = snprintf(64, TXT.FOOT_TURN_VOL_FMT[ctx.lang], ui.volume);
  drawText(ctx, 8, 152, line, 1, COL.TEXT);
  drawTextRight(ctx, 314, 152, TXT.FOOT_CLICK_HOLD[ctx.lang], 1, COL.CYAN);
}

function renderAntennaScreen(ctx, ui, tel) {
  let line;
  const cnr = f32(tel.cnr_db);
  const fIf = f32(tel.f_if_hz);
  const adc = u8(tel.adc_rms_pct);
  const rssi = u8(tel.rssi_dbuv);

  drawText(ctx, 8, 27, TXT.ANT_TITLE[ctx.lang], 1, COL.CYAN);
  const panel = cStr(tel.panel_name, 16);
  line = snprintf(64, 'LCD: %s', panel.length ? panel : 'AUTO');
  drawTextRight(ctx, 312, 27, line, 1, COL.MUTED);

  drawText(ctx, 8, 40, TXT.ANT_CNR[ctx.lang], 1, COL.TEXT);
  line = snprintf(64, '%+5.1f dB', cnr);
  const cnrCol = cnr >= 14 ? COL.GREEN : cnr >= 6 ? COL.AMBER : COL.RED;
  drawTextRight(ctx, 312, 40, line, 1, cnrCol);
  drawBar(ctx, 8, 51, 304, 8, cnrToPct(cnr), cnrCol);

  drawText(ctx, 8, 63, TXT.ANT_ADC[ctx.lang], 1, COL.TEXT);
  let adcBadge;
  let adcCol;
  if (tel.wifi_sync_window) {
    adcBadge = snprintf(64, TXT.ADC_LISTEN_FMT[ctx.lang], adc);
    adcCol = COL.CYAN;
  } else if (tel.wifi_paused_adc) {
    adcBadge = TXT.ADC_PAUSED[ctx.lang];
    adcCol = COL.PURPLE;
  } else if (adc >= 15) {
    adcBadge = snprintf(64, TXT.ADC_OK_FMT[ctx.lang], adc);
    adcCol = COL.GREEN;
  } else if (adc >= 5) {
    adcBadge = snprintf(64, TXT.ADC_WEAK_FMT[ctx.lang], adc);
    adcCol = COL.AMBER;
  } else {
    adcBadge = TXT.ADC_NONE[ctx.lang];
    adcCol = COL.RED;
  }
  drawTextRight(ctx, 312, 63, adcBadge, 1, adcCol);
  drawBar(ctx, 8, 74, 304, 8, adc, adcCol);

  drawText(ctx, 8, 86, 'SI4732 RSSI / SNR', 1, COL.TEXT);
  line = snprintf(64, '%2u dBµV | %2u dB', rssi, u8(tel.snr_db));
  const rssiCol = rssi >= 35 ? COL.GREEN : rssi >= 20 ? COL.AMBER : COL.RED;
  drawTextRight(ctx, 312, 86, line, 1, COL.AMBER);
  drawBar(ctx, 8, 97, 304, 8, rssiToPct(rssi), rssiCol);

  fillRect(ctx, 6, 110, 308, 30, COL.CARD);
  drawRectFrame(ctx, 6, 110, 308, 30, COL.BORDER);
  if (fIf > 100) {
    line = snprintf(64, 'BFO: %+d Hz | IF: %.1f Hz', ui.bfo_hz, fIf);
  } else {
    line = snprintf(64, 'BFO: %+d Hz  |  SI4732: %s', ui.bfo_hz, tel.si4732_ok ? 'OK' : TXT.ERROR[ctx.lang]);
  }
  drawText(ctx, 12, 113, line, 1, COL.TEXT);
  const patchSlot = (loaded, crc, bytes, active = false) => {
    if (!loaded) return TXT.PATCH_NO[ctx.lang];
    const hex = (crc >>> 0).toString(16).toUpperCase().padStart(8, '0');
    const body = bytes > 0 ? `${hex} ${bytes >>> 0}` : hex;
    return active ? `${body} ON` : body;
  };
  line = snprintf(64, TXT.PATCH_BOTH_FMT[ctx.lang],
    patchSlot(tel.patch_loaded, tel.patch_crc, tel.patch_bytes, tel.ssb_active),
    patchSlot(tel.am_patch_loaded, tel.am_patch_crc, tel.am_patch_bytes, tel.am_patch_active));
  drawText(ctx, 12, 126, line, 1, (tel.patch_loaded || tel.am_patch_loaded) ? COL.GREEN : COL.AMBER);

  renderFooterBar(ctx);
  if (ui.mode === MODE.LW_TUNE) {
    line = snprintf(64, TXT.FOOT_TURN_LW_FMT[ctx.lang], ui.lw_freq_khz);
  } else {
    line = snprintf(64, TXT.FOOT_TURN_BFO_FMT[ctx.lang], ui.bfo_hz, ATS_BFO_UI_STEP_HZ);
  }
  drawText(ctx, 8, 152, line, 1, COL.AMBER);
  drawTextRight(ctx, 314, 152, TXT.FOOT_CLICK_HOLD[ctx.lang], 1, COL.CYAN);
}

function drawScrollbar(ctx, y, h, scroll, visible, total) {
  fillRect(ctx, 314, y, 4, h, COL.DARK_BAR);
  if (total <= visible) {
    fillRect(ctx, 314, y, 4, h, COL.CYAN);
    return;
  }
  let thumbH = Math.trunc((h * visible) / total);
  if (thumbH < 12) thumbH = 12;
  const maxSc = total - visible;
  const thumbY = y + Math.trunc(((h - thumbH) * scroll) / maxSc);
  fillRect(ctx, 314, thumbY, 4, thumbH, COL.CYAN);
}

// Polish footer while a setting is being edited (draft shown, applied on the 2nd click)
export const EDIT_HINT = TXT.EDIT_HINT[LANG.PL];
export const EDIT_HINT_USB = TXT.EDIT_HINT_USB[LANG.PL];

/** Amber draft-value pill on the right of a Zakładka PCSK-225 row. */
function drawEczasEditPill(ctx, ry, val) {
  const vw = fontMeasurePx(val, 1) + 10;
  fillRect(ctx, 307 - vw, ry + 2, vw, 14, COL.AMBER);
  drawTextRight(ctx, 302, ry + 4, val, 1, COL.BG);
}

/** MENU PROJEKTU row value: amber draft pill while editing, plain text otherwise. */
function drawMenuValue(ctx, ry, val, editing, idleCol) {
  if (editing) {
    const vw = fontMeasurePx(val, 1) + 10;
    fillRect(ctx, 306 - vw, ry + 3, vw, 15, COL.AMBER);
    drawTextRight(ctx, 301, ry + 6, val, 1, COL.BG);
  } else {
    drawTextRight(ctx, 304, ry + 6, val, 1, idleCol);
  }
}

function renderEczasTabScreen(ctx, ui, tel) {
  let line;
  const cnr = f32(tel.cnr_db);
  const adc = u8(tel.adc_rms_pct);

  fillRect(ctx, 4, 26, 312, 32, COL.CARD);
  drawRectFrame(ctx, 4, 26, 312, 32, COL.BORDER);

  if (tel.has_time) {
    line = snprintf(64, '%02u:%02u:%02u', u8(tel.hour), u8(tel.minute), u8(tel.second));
  } else {
    line = snprintf(64, '--:--:--');
  }
  drawText(ctx, 10, 29, line, 1, tel.has_time ? COL.TEXT : COL.MUTED);

  line = snprintf(64, 'CNR %+4.1fdB', cnr);
  drawText(ctx, 78, 29, line, 1, cnr >= 14 ? COL.GREEN : COL.AMBER);

  if (tel.wifi_paused_adc) {
    drawTextRight(ctx, 310, 29, TXT.IO11_PAUSED[ctx.lang], 1, COL.PURPLE);
  } else {
    line = snprintf(64, 'IO11: %u%%', adc);
    drawTextRight(ctx, 310, 29, line, 1, adc >= 15 ? COL.GREEN : COL.AMBER);
  }

  if (tel.wifi_sync_window) {
    line = snprintf(64, TXT.TAB_LISTEN_FMT[ctx.lang], syncMin(tel), syncSec(tel));
    drawText(ctx, 10, 44, line, 1, COL.CYAN);
  } else {
    drawNetLine(ctx, 10, 44, 310, ui, tel);
  }

  for (let slot = 0; slot < ATS_ECZAS_VISIBLE_ROWS; ++slot) {
    const idx = ui.eczas_scroll + slot;
    if (idx >= ECZAS.COUNT) break;
    const ry = 61 + slot * 20;
    const sel = idx === ui.eczas_cursor;
    fillRect(ctx, 4, ry, 306, 18, sel ? COL.CARD_HI : COL.CARD);
    if (sel) {
      fillRect(ctx, 4, ry, 3, 18, COL.CYAN);
      drawRectFrame(ctx, 4, ry, 306, 18, COL.CYAN);
    }
    const item = idx;
    const editing = sel && !!ui.eczas_editing && item <= ECZAS.SPEAKER;
    if (editing) {
      fillRect(ctx, 4, ry, 3, 18, COL.AMBER);
      drawRectFrame(ctx, 4, ry, 306, 18, COL.AMBER);
    }
    if (item === ECZAS.USB_MODE) {
      const val = usbModeLabel(u8(editing ? ui.edit_val : ui.usb_mode), ctx.lang);
      drawText(ctx, 12, ry + 4, '•', 1, COL.CYAN);
      drawText(ctx, 28, ry + 4, eczasTabLabel(item, ctx.lang), 1, sel ? COL.TEXT : COL.MUTED);
      if (editing) {
        drawEczasEditPill(ctx, ry, val);
      } else {
        drawTextRight(ctx, 304, ry + 4, val, 1, sel ? COL.AMBER : COL.TEXT);
      }
    } else if (item <= ECZAS.SPEAKER) {
      const checked = editing ? ui.edit_val !== 0
        : item === ECZAS.HTTP_WIFI ? ui.wifi_on
          : item === ECZAS.DNR ? ui.dnr_on : ui.speaker_on;
      drawCheckbox(ctx, 10, ry + 3, checked, sel);
      drawText(ctx, 28, ry + 4, eczasTabLabel(item, ctx.lang), 1, sel ? COL.TEXT : COL.MUTED);
      if (editing) {
        drawEczasEditPill(ctx, ry, checked ? TXT.ON[ctx.lang] : TXT.OFF[ctx.lang]);
      } else if (item === ECZAS.HTTP_WIFI && checked && tel.wifi_sync_window) {
        drawTextRight(ctx, 304, ry + 4, TXT.PILL_LISTEN[ctx.lang], 1, COL.CYAN);
      } else {
        drawTextRight(ctx, 304, ry + 4, checked ? TXT.ON[ctx.lang] : TXT.OFF[ctx.lang], 1, checked ? COL.GREEN : COL.MUTED);
      }
    } else {
      const ico = item === ECZAS.BACK ? '←' : '→';
      drawText(ctx, 12, ry + 4, ico, 1, COL.CYAN);
      drawText(ctx, 28, ry + 4, eczasTabLabel(item, ctx.lang), 1, sel ? COL.CYAN : COL.TEXT);
    }
  }

  drawScrollbar(ctx, 61, 78, ui.eczas_scroll, ATS_ECZAS_VISIBLE_ROWS, ECZAS.COUNT);

  renderFooterBar(ctx);
  if (ui.eczas_editing) {
    drawText(ctx, 8, 152, TXT[ui.eczas_cursor === ECZAS.USB_MODE ? 'EDIT_HINT_USB' : 'EDIT_HINT'][ctx.lang], 1, COL.AMBER);
  } else {
    drawText(ctx, 8, 152, TXT.TAB_FOOT[ctx.lang], 1, COL.TEXT);
    drawTextRight(ctx, 314, 152, TXT.TAB_FOOT_HOLD[ctx.lang], 1, COL.CYAN);
  }
}

/** Port of render_ant_tune_footer(): scan progress / last result / click hint. */
function renderAntTuneFooter(ctx, ui, tel) {
  let line;
  let col;
  const res = u8(tel.ant_res);
  if (ui.ant_tune_busy) {
    line = snprintf(64, TXT.ANT_SCAN_FMT[ctx.lang], u8(tel.ant_tune_pct), u8(tel.rssi_dbuv));
    col = COL.AMBER;
  } else if (res === ANT_RES.MANUAL && ui.antcap === u16(tel.ant_res_cap)) {
    line = snprintf(64, TXT.ANT_RES_MANUAL_FMT[ctx.lang], u16(tel.ant_res_cap), u8(tel.ant_res_rssi),
      u8(tel.ant_res_snr), u8(tel.ant_auto_rssi), u8(tel.ant_auto_snr));
    col = COL.GREEN;
  } else if (res === ANT_RES.AUTO && ui.antcap === 0) {
    line = snprintf(64, TXT.ANT_RES_AUTO_FMT[ctx.lang], u8(tel.ant_auto_rssi), u8(tel.ant_auto_snr));
    col = COL.GREEN;
  } else if (res === ANT_RES.CANCEL) {
    line = snprintf(64, '%s', TXT.ANT_CANCEL[ctx.lang]);
    col = COL.AMBER;
  } else if (res === ANT_RES.FAIL) {
    line = snprintf(64, '%s', TXT.ANT_FAIL[ctx.lang]);
    col = COL.RED;
  } else if (ui.antcap !== 0) {
    line = snprintf(64, TXT.ANT_MANUAL_FMT[ctx.lang], u16(ui.antcap));
    col = COL.CYAN;
  } else {
    line = snprintf(64, '%s', TXT.ANT_HINT[ctx.lang]);
    col = COL.MUTED;
  }
  drawText(ctx, 8, 152, line, 1, col);
}

function renderMenuScreen(ctx, ui, tel) {
  const rows = menuRowCount(ui);
  for (let slot = 0; slot < ATS_MENU_VISIBLE_ROWS; ++slot) {
    const idx = ui.menu_scroll + slot;
    if (idx >= rows) break;
    const ry = 26 + slot * 23;
    const item = menuRowItem(ui, idx);
    const sel = item === ui.menu_cursor;
    const editing = sel && ui.menu_editing;
    const custBit = menuUsbCustBit(item);

    fillRect(ctx, 4, ry, 306, 21, sel ? COL.CARD_HI : COL.CARD);
    if (sel) {
      fillRect(ctx, 4, ry, 4, 21, editing ? COL.AMBER : COL.CYAN);
      drawRectFrame(ctx, 4, ry, 306, 21, editing ? COL.AMBER : COL.CYAN);
    }

    const isChk = item === MENU.WIFI || item === MENU.DNR || item === MENU.SPEAKER || custBit !== 0;
    if (isChk) {
      const checked = editing ? ui.edit_val !== 0
        : custBit !== 0 ? (usbCustomSanitize(u8(ui.usb_custom_mask)) & custBit) !== 0
        : item === MENU.WIFI ? ui.wifi_on
          : item === MENU.DNR ? ui.dnr_on : ui.speaker_on;
      drawCheckbox(ctx, 10, ry + 4, checked, sel);
      drawText(ctx, 28, ry + 6, menuItemLabel(item, ctx.lang), 1, sel ? COL.TEXT : COL.MUTED);
      fillRect(ctx, 260, ry + 3, 44, 15, editing ? COL.AMBER : checked ? COL.GREEN : COL.OFF_PILL);
      drawTextCentered(ctx, 282, ry + 6, checked ? TXT.ON[ctx.lang] : TXT.OFF[ctx.lang], 1, editing || checked ? COL.BG : COL.TEXT);
    } else {
      const lblCol = item === MENU.ECZAS_TAB || item === MENU.CAL ? COL.CYAN : sel ? COL.TEXT : COL.MUTED;
      const idleCol = sel ? COL.AMBER : COL.TEXT;
      drawText(ctx, 12, ry + 6, menuItemLabel(item, ctx.lang), 1, lblCol);
      if (item === MENU.ECZAS_TAB || item === MENU.CAL) {
        drawTextRight(ctx, 304, ry + 6, TXT.OPEN[ctx.lang], 1, COL.CYAN);
      } else if (item === MENU.MODE) {
        const m = editing ? ui.edit_val : ui.mode;
        const mlbl = m === MODE.ECZAS_SSB && !tel.patch_loaded ? TXT.NO_PATCH_MODE[ctx.lang] : modeLabel(m, ctx.lang);
        const mcol = m === MODE.ECZAS_SSB && tel.patch_loaded && tel.ssb_active ? COL.CYAN : COL.AMBER;
        drawMenuValue(ctx, ry, mlbl, editing, mcol);
      } else if (item === MENU.ROTATION) {
        const r180 = editing ? ui.edit_val !== 0 : ui.rotate_180;
        drawMenuValue(ctx, ry, r180 ? '180°' : '0°', editing, idleCol);
      } else if (item === MENU.ENCODER) {
        const half = editing ? ui.edit_val !== 0 : ui.enc_half_step;
        drawMenuValue(ctx, ry, half ? TXT.ENC_HALF[ctx.lang] : TXT.ENC_FULL[ctx.lang], editing, idleCol);
      } else if (item === MENU.LANG) {
        drawMenuValue(ctx, ry, langName(editing ? ui.edit_val : u8(ui.lang)), editing, idleCol);
      } else if (item === MENU.BOOTLOADER) {
        drawTextRight(ctx, 304, ry + 6, TXT.ENTER[ctx.lang], 1, sel ? COL.AMBER : COL.MUTED);
      } else if (item === MENU.BACK) {
        drawTextRight(ctx, 304, ry + 6, '←', 1, sel ? COL.CYAN : COL.MUTED);
      } else if (item === MENU.ANT_TUNE) {
        let acol = sel ? COL.AMBER : COL.TEXT;
        let val;
        if (ui.ant_tune_busy) {
          val = snprintf(32, TXT.SCAN_PCT_FMT[ctx.lang], u8(tel.ant_tune_pct));
          acol = COL.AMBER;
        } else if (ui.antcap !== 0) {
          val = snprintf(32, '%u', u16(ui.antcap));
          acol = COL.CYAN;
        } else if (u16(tel.antcap_read) !== 0) {
          val = snprintf(32, 'AUTO (%u)', u16(tel.antcap_read));
        } else {
          val = 'AUTO';
        }
        drawTextRight(ctx, 304, ry + 6, val, 1, acol);
      } else {
        let valBuf;
        if (item === MENU.USB_MODE) valBuf = snprintf(32, '%s', usbModeLabel(u8(editing ? ui.edit_val : ui.usb_mode), ctx.lang));
        else if (item === MENU.VOLUME) valBuf = snprintf(32, '%u/63', editing ? ui.edit_val : ui.volume);
        else if (item === MENU.BFO) valBuf = snprintf(32, '%+d Hz', editing ? ui.edit_val : ui.bfo_hz);
        else if (item === MENU.LW_FREQ) valBuf = snprintf(32, '%u kHz', editing ? ui.edit_val : ui.lw_freq_khz);
        else valBuf = snprintf(32, '%u%%', editing ? ui.edit_val : ui.backlight_pct);
        drawMenuValue(ctx, ry, valBuf, editing, idleCol);
      }
    }
  }

  drawScrollbar(ctx, 26, 113, ui.menu_scroll, ATS_MENU_VISIBLE_ROWS, rows);

  renderFooterBar(ctx);
  if (ui.menu_editing) {
    const usbRow = ui.menu_cursor === MENU.USB_MODE || menuUsbCustBit(ui.menu_cursor) !== 0;
    drawText(ctx, 8, 152, TXT[usbRow ? 'EDIT_HINT_USB' : 'EDIT_HINT'][ctx.lang], 1, COL.AMBER);
  } else if (ui.menu_cursor === MENU.ANT_TUNE) {
    renderAntTuneFooter(ctx, ui, tel);
  } else if (ui.wifi_on || tel.wifi_state !== WIFI.OFF) {
    const netLine = formatWifiSummary(ctx, 64, ui, tel);
    const nc = tel.wifi_sync_window ? COL.CYAN
      : tel.wifi_state === WIFI.CONNECTED ? COL.GREEN : tel.wifi_state === WIFI.AP ? COL.PURPLE : COL.AMBER;
    drawText(ctx, 8, 152, netLine, 1, nc);
  } else {
    drawText(ctx, 8, 152, TXT.MENU_FOOT[ctx.lang], 1, COL.MUTED);
  }
}

function calRowValue(ui, item) {
  if (item === CAL.LOCATOR) return calFormatLocator(ui.cal_lat_deg, ui.cal_lon_deg) || '------';
  if (item === CAL.LAT) return calFormatLatEdit(ui.cal_lat_deg) || '+00.0000N';
  if (item === CAL.LON) return calFormatLonEdit(ui.cal_lon_deg) || '+000.0000E';
  if (item === CAL.ANALOG) return calFormatDelayEdit(ui.cal_analog_us);
  if (item === CAL.PROP) return calFormatDelayEdit(ui.cal_prop_us);
  return '';
}

function renderCalScreen(ctx, ui, tel) {
  fillRect(ctx, 4, 26, 312, 18, COL.CARD);
  drawRectFrame(ctx, 4, 26, 312, 18, COL.BORDER);
  const loc = calFormatLocator(ui.cal_lat_deg, ui.cal_lon_deg) || '------';
  const summary = tel.f_if_hz > 100
    ? snprintf(384, 'LOC %s  A %d  P %d%s  SI %+.1f', loc, ui.cal_analog_us, ui.cal_prop_us, ui.cal_prop_auto ? ' AUTO' : '', f32(tel.si_ppm))
    : snprintf(384, 'LOC %s  A %d  P %d%s', loc, ui.cal_analog_us, ui.cal_prop_us, ui.cal_prop_auto ? ' AUTO' : '');
  drawText(ctx, 10, 30, summary, 1, COL.TEXT);

  if (ui.cal_editing) {
    let x = 16;
    fillRect(ctx, 4, 48, 312, 92, COL.CARD);
    drawRectFrame(ctx, 4, 48, 312, 92, COL.AMBER);
    drawText(ctx, 12, 54, calItemLabel(ui.cal_cursor, ctx.lang), 1, COL.AMBER);
    const text = ui.cal_edit_text || '';
    for (let i = 0; i < ui.cal_edit_len; ++i) {
      const cell = text[i] || '';
      const cur = i === ui.cal_edit_cursor;
      const cw = 18;
      if (cur) {
        fillRect(ctx, x - 2, 78, cw, 22, COL.AMBER);
        drawText(ctx, x, 82, cell, 2, COL.BG);
      } else {
        drawText(ctx, x, 82, cell, 2, COL.TEXT);
      }
      x += cw;
    }
  } else {
    for (let slot = 0; slot < ATS_CAL_VISIBLE_ROWS; ++slot) {
      const idx = ui.cal_scroll + slot;
      if (idx >= CAL.COUNT) break;
      const ry = 48 + slot * 18;
      const sel = idx === ui.cal_cursor;
      fillRect(ctx, 4, ry, 306, 16, sel ? COL.CARD_HI : COL.CARD);
      if (sel) {
        fillRect(ctx, 4, ry, 3, 16, COL.CYAN);
        drawRectFrame(ctx, 4, ry, 306, 16, COL.CYAN);
      }
      drawText(ctx, 12, ry + 3, calItemLabel(idx, ctx.lang), 1, sel ? COL.TEXT : COL.MUTED);
      if (idx === CAL.AUTO) {
        drawTextRight(ctx, 304, ry + 3, ui.cal_prop_auto ? TXT.CAL_AUTO_ON[ctx.lang] : TXT.CAL_AUTO_OFF[ctx.lang],
          1, ui.cal_prop_auto ? COL.GREEN : COL.MUTED);
      } else if (idx === CAL.BACK) {
        drawTextRight(ctx, 304, ry + 3, '←', 1, sel ? COL.CYAN : COL.MUTED);
      } else {
        drawTextRight(ctx, 304, ry + 3, calRowValue(ui, idx), 1, sel ? COL.AMBER : COL.TEXT);
      }
    }
    drawScrollbar(ctx, 48, 88, ui.cal_scroll, ATS_CAL_VISIBLE_ROWS, CAL.COUNT);
  }

  fillRect(ctx, 0, 144, ATS_LCD_W, 26, COL.HDR);
  fillRect(ctx, 0, 144, ATS_LCD_W, 1, COL.BORDER);
  drawText(ctx, 8, 152, TXT[ui.cal_editing ? 'CAL_EDIT_HINT' : 'CAL_FOOT'][ctx.lang], 1,
    ui.cal_editing ? COL.AMBER : COL.TEXT);
}

function renderUsbRebootOverlay(ctx, ui, tel) {
  const boot = u8(tel.usb_reboot) === USB_REBOOT.BOOTLOADER;
  const col = boot ? COL.AMBER : COL.CYAN;
  fillRect(ctx, 14, 44, 292, 84, COL.CARD);
  drawRectFrame(ctx, 14, 44, 292, 84, col);
  drawRectFrame(ctx, 15, 45, 290, 82, col);
  if (boot) {
    drawTextCentered(ctx, ATS_LCD_W / 2, 52, TXT.BOOT_TITLE[ctx.lang], 2, col);
    drawTextCentered(ctx, ATS_LCD_W / 2, 80, TXT.BOOT_FLASH[ctx.lang], 1, COL.TEXT);
    drawTextCentered(ctx, ATS_LCD_W / 2, 94, TXT.BOOT_PORT[ctx.lang], 1, COL.MUTED);
    drawTextCentered(ctx, ATS_LCD_W / 2, 110, TXT.BOOT_EXIT[ctx.lang], 1, COL.MUTED);
  } else {
    const mi = usbModeResolve(u8(ui.usb_mode), u8(ui.usb_custom_mask));
    drawTextCentered(ctx, ATS_LCD_W / 2, 52, TXT.USB_TITLE[ctx.lang], 2, col);
    drawTextCentered(ctx, ATS_LCD_W / 2, 80, snprintf(64, TXT.USB_RESTART_FMT[ctx.lang], usbModeLabel(mi.mode, ctx.lang)), 1, COL.TEXT);
    drawTextCentered(ctx, ATS_LCD_W / 2, 94, snprintf(64, '%s | PID 0x%04X', mi.profile, mi.pid), 1, COL.MUTED);
    drawTextCentered(ctx, ATS_LCD_W / 2, 110, TXT.USB_DETECT[ctx.lang], 1, COL.MUTED);
  }
}

/**
 * Port of ats_ui_render_strip(): render rows [y0, y0+stripH) into buf
 * (Uint16Array of ATS_LCD_W * stripH), optionally byte-swapped for SPI DMA.
 */
export function renderStripRgb565(ui, tel, y0, stripH, buf, swapBytes = false) {
  if (!ui || !tel || !buf || stripH <= 0) return;
  if (y0 < 0 || y0 >= ATS_LCD_H) return;
  if (y0 + stripH > ATS_LCD_H) stripH = ATS_LCD_H - y0;
  const ctx = { y0, h: stripH, buf, swap: !!swapBytes, lang: langSanitize(u8(ui.lang)) };
  fillRect(ctx, 0, y0, ATS_LCD_W, stripH, COL.BG);
  renderHeader(ctx, ui, tel);
  switch (ui.view) {
    case VIEW.RADIO: renderRadioScreen(ctx, ui, tel); break;
    case VIEW.ANTENNA: renderAntennaScreen(ctx, ui, tel); break;
    case VIEW.MENU: renderMenuScreen(ctx, ui, tel); break;
    case VIEW.ECZAS_TAB: renderEczasTabScreen(ctx, ui, tel); break;
    case VIEW.CAL: renderCalScreen(ctx, ui, tel); break;
    default: renderClockScreen(ctx, ui, tel); break;
  }
  if (u8(tel.usb_reboot) !== USB_REBOOT.NONE) renderUsbRebootOverlay(ctx, ui, tel);
}

/** Render a complete 320×170 frame (native RGB565, no byte swap). */
export function renderFrameRgb565(ui, tel, out) {
  const buf = out || new Uint16Array(ATS_LCD_W * ATS_LCD_H);
  renderStripRgb565(ui, tel, 0, ATS_LCD_H, buf, false);
  return buf;
}

/**
 * Expand RGB565 to RGBA8888 (e.g. ImageData.data), applying the MADCTL 180°
 * rotation and the PWM backlight level (10..100%) as a brightness scale.
 */
export function rgb565ToImageData(src, rgba, rotate180 = false, backlightPct = 100) {
  const n = ATS_LCD_W * ATS_LCD_H;
  const out = rgba || new Uint8ClampedArray(n * 4);
  const bl = Math.max(0, Math.min(100, Number(backlightPct))) / 100;
  for (let i = 0; i < n; ++i) {
    const c = src[i];
    const r5 = (c >> 11) & 0x1f;
    const g6 = (c >> 5) & 0x3f;
    const b5 = c & 0x1f;
    const o = (rotate180 ? n - 1 - i : i) * 4;
    out[o] = Math.round(((r5 << 3) | (r5 >> 2)) * bl);
    out[o + 1] = Math.round(((g6 << 2) | (g6 >> 4)) * bl);
    out[o + 2] = Math.round(((b5 << 3) | (b5 >> 2)) * bl);
    out[o + 3] = 255;
  }
  return out;
}
