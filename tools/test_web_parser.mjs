import fs from 'node:fs';
import test from 'node:test';
import assert from 'node:assert/strict';

import {
  parseSerialLine,
  decodeOnAirFrameHex,
  buildDemoFrameHex,
  verifyNmeaChecksum,
  ulawDecodeSample,
  decodeBase64Bytes,
  decodeUlawBase64ToFloat32,
  parseAtsLine,
  parsePatchStatusLine,
  crc32Bytes,
  parseSsbPatchFile,
  buildSsbPatchCommands,
  buildAmPatchCommands,
  buildUsbAudioToggleCommands,
  diagnoseSsbPatchFile,
  buildUsbModeCommand,
  buildUsbCustomCommand,
  normalizeUsbModeToken,
  USB_MODE_TOKENS,
  USB_NTP_IP,
  parseLcdLang,
  buildLangCommand,
  LCD_LANGS,
} from '../site/parser.js';

test('parses real STS line with UTC lock and fix=1', () => {
  const line = 'STS,2026-12-01T11:22:33Z,1,2,1810,2290,142.6,988.72,24.5,6.3';
  const res = parseSerialLine(line);
  assert.equal(res.type, 'STS');
  assert.equal(res.utcIso, '2026-12-01T11:22:33Z');
  assert.equal(res.utcMs, Date.parse('2026-12-01T11:22:33Z'));
  assert.equal(res.fix, true);
  assert.equal(res.ageSec, 2);
  assert.equal(res.adcMin, 1810);
  assert.equal(res.adcMax, 2290);
  assert.equal(res.adcRms, 142.6);
  assert.equal(res.fIfHz, 988.72);
  assert.equal(res.cnrDb, 24.5);
  assert.equal(res.phaseRmsDeg, 6.3);
});

test('parses real STS line before FIX (utc=-, age=-)', () => {
  const line = 'STS,-,0,-,1998,2102,18.4,989.10,4.2,39.8\r';
  const res = parseSerialLine(line);
  assert.equal(res.type, 'STS');
  assert.equal(res.utcIso, null);
  assert.equal(res.utcMs, null);
  assert.equal(res.fix, false);
  assert.equal(res.ageSec, null);
  assert.equal(res.cnrDb, 4.2);
});

test('encodes and decodes on-air FRM hex with TZ/TZC/LS/SK fields', () => {
  const unixSec = Math.floor(Date.parse('2026-07-15T14:30:00Z') / 1000);
  const hex = buildDemoFrameHex(unixSec, { tz: 2, ls: 1, lss: 0, tzc: 1, sk: 3 });
  assert.equal(hex.length, 24);
  assert.equal(hex.slice(0, 6), '555560');

  const fields = decodeOnAirFrameHex(hex);
  assert.ok(fields);
  assert.equal(fields.unixSec, unixSec);
  assert.equal(fields.tz, 2); // CEST UTC+2
  assert.equal(fields.ls, 1);
  assert.equal(fields.lss, 0);
  assert.equal(fields.tzc, 1);
  assert.equal(fields.sk, 3);
});

test('parses FRM accepted (OK_RS) and rejected (BAD_CRC / OTHER1F) lines', () => {
  const unixSec = Math.floor(Date.parse('2026-12-01T11:22:30Z') / 1000);
  const hex = buildDemoFrameHex(unixSec, { tz: 1, ls: 0, lss: 0, tzc: 0, sk: 0 });
  const okLine = `FRM,48291000,${hex},OK_RS,1,-22.4,C,2026-12-01T11:22:30Z`;
  const ok = parseSerialLine(okLine);
  assert.equal(ok.type, 'FRM');
  assert.equal(ok.accepted, true);
  assert.equal(ok.status, 'OK_RS');
  assert.equal(ok.rsNerr, 1);
  assert.equal(ok.dDeg, -22.4);
  assert.equal(ok.detector, 'C');
  assert.equal(ok.fields.tz, 1);

  const badLine = 'FRM,51291000,555560000000000000000000,BAD_CRC,0,21.0,D,-';
  const bad = parseSerialLine(badLine);
  assert.equal(bad.type, 'FRM');
  assert.equal(bad.accepted, false);
  assert.equal(bad.status, 'BAD_CRC');
  assert.equal(bad.fields, null);
});

test('parses EVT lines (FIX on, FIX off, STEP, adc fs, warnings)', () => {
  assert.equal(parseSerialLine('EVT,FIX on').kind, 'fix_on');
  assert.equal(parseSerialLine('EVT,FIX off').kind, 'fix_off');
  assert.equal(parseSerialLine('EVT,STEP').kind, 'step');
  assert.equal(parseSerialLine('EVT,LEAP insert').kind, 'leap_insert');
  assert.equal(parseSerialLine('EVT,adc fs 40000.0 Hz').kind, 'info');
  assert.equal(parseSerialLine('EVT,adc drops 3').kind, 'warn');
});

test('parses $GPRMC and $GPZDA with checksum verification', () => {
  // Compute real checksum for firmware-format $GPRMC
  const body = 'GPRMC,112233,A,5214.5098,N,02100.0504,E,0.00,000.0,011226,,E,A';
  let xor = 0;
  for (let i = 0; i < body.length; i += 1) xor ^= body.charCodeAt(i);
  const sentence = `$${body}*${xor.toString(16).toUpperCase().padStart(2, '0')}`;

  assert.equal(verifyNmeaChecksum(sentence), true);
  const rmc = parseSerialLine(sentence);
  assert.equal(rmc.type, 'NMEA_RMC');
  assert.equal(rmc.valid, true);
  assert.equal(rmc.utcIso, '2026-12-01T11:22:33Z');

  // Bad checksum falls back to RAW
  const bad = parseSerialLine(`$${body}*00`);
  assert.equal(bad.type, 'RAW');

  // $GPZDA
  const zdaBody = 'GPZDA,112234.00,01,12,2026,01,00';
  let zxor = 0;
  for (let i = 0; i < zdaBody.length; i += 1) zxor ^= zdaBody.charCodeAt(i);
  const zda = parseSerialLine(`$${zdaBody}*${zxor.toString(16).toUpperCase().padStart(2, '0')}`);
  assert.equal(zda.type, 'NMEA_ZDA');
  assert.equal(zda.utcIso, '2026-12-01T11:22:34Z');
});

test('parses ESP-IDF log lines', () => {
  const res = parseSerialLine('I (312) eczas: ADC1 ch0 GPIO1 40 kHz frame 400');
  assert.equal(res.type, 'ESP_LOG');
  assert.equal(res.level, 'I');
  assert.equal(res.tag, 'eczas');
});

test('parses CFG lines for narrowband time and wideband radio modes', () => {
  const cfgTime = parseSerialLine('CFG mode=time audio_pin=1 audio_usb=0 dnr=0 lo_hz=225989');
  assert.equal(cfgTime.type, 'CFG');
  assert.equal(cfgTime.mode, 'time');
  assert.equal(cfgTime.audioPin, true);
  assert.equal(cfgTime.audioUsb, false);
  assert.equal(cfgTime.dnr, false);
  assert.equal(cfgTime.loHz, 225989);

  const cfgRadio = parseSerialLine('CFG mode=radio audio_pin=0 audio_usb=1 dnr=1 lo_hz=215054\r');
  assert.equal(cfgRadio.type, 'CFG');
  assert.equal(cfgRadio.mode, 'radio');
  assert.equal(cfgRadio.audioPin, false);
  assert.equal(cfgRadio.audioUsb, true);
  assert.equal(cfgRadio.dnr, true);
  assert.equal(cfgRadio.loHz, 215054);

  const badCfg = parseSerialLine('CFG mode=invalid');
  assert.equal(badCfg.type, 'RAW');
});

test('decodes ITU-T G.711 u-law samples accurately', () => {
  // 0xFF = +0, 0x7F = -0
  assert.equal(ulawDecodeSample(0xff), 0);
  assert.equal(ulawDecodeSample(0x7f), 0);
  // Full-scale positive (0x80) and negative (0x00)
  const posMax = ulawDecodeSample(0x80);
  const negMax = ulawDecodeSample(0x00);
  assert.equal(posMax, 32124);
  assert.equal(negMax, -32124);
  // Mid-scale symmetry (0x00..0x7E mirror 0x80..0xFE; 0x7F/0xFF are both 0)
  for (let code = 0; code < 127; code += 1) {
    assert.equal(ulawDecodeSample(code), -ulawDecodeSample(code | 0x80));
  }
});

test('decodes AUD <base64> 8 kHz u-law audio frames cleanly', () => {
  const ulawBytes = new Uint8Array(160);
  for (let i = 0; i < 160; i += 1) {
    // Alternate full-scale positive (0x80), silence (0xFF), full-scale negative (0x00)
    ulawBytes[i] = i % 3 === 0 ? 0x80 : i % 3 === 1 ? 0xff : 0x00;
  }
  const b64 = Buffer.from(ulawBytes).toString('base64');

  const decodedBytes = decodeBase64Bytes(b64);
  assert.equal(decodedBytes.length, 160);
  assert.deepEqual(Array.from(decodedBytes), Array.from(ulawBytes));

  const pcm = decodeUlawBase64ToFloat32(b64);
  assert.equal(pcm.length, 160);
  assert.ok(pcm[0] > 0.97 && pcm[0] <= 1.0);
  assert.equal(pcm[1], 0);
  assert.ok(pcm[2] < -0.97 && pcm[2] >= -1.0);

  const parsed = parseSerialLine(`AUD ${b64}`);
  assert.equal(parsed.type, 'AUD');
  assert.equal(parsed.sampleRate, 8000);
  assert.equal(parsed.sampleCount, 160);
  assert.equal(parsed.pcm.length, 160);

  // Empty/invalid AUD line falls back to RAW
  assert.equal(parseSerialLine('AUD ').type, 'RAW');
  assert.equal(parseSerialLine('AUD !!!').type, 'RAW');
});

test('parses NET lines for Wi-Fi / Web Radio / NTP server status', () => {
  const off = parseSerialLine('NET state=off ip=0.0.0.0 rssi=0 tx_dbm=11 ntp=0 ssid=-');
  assert.equal(off.type, 'NET');
  assert.equal(off.state, 'off');
  assert.equal(off.ip, '0.0.0.0');
  assert.equal(off.rssi, 0);
  assert.equal(off.txDbm, 11);
  assert.equal(off.ntp, false);
  assert.equal(off.ssid, '');

  const ap = parseSerialLine('NET state=ap ip=192.168.4.1 rssi=0 tx_dbm=11 ntp=1 ssid=eCzas-225kHz');
  assert.equal(ap.type, 'NET');
  assert.equal(ap.state, 'ap');
  assert.equal(ap.ip, '192.168.4.1');
  assert.equal(ap.ntp, true);
  assert.equal(ap.ssid, 'eCzas-225kHz');

  const sta = parseSerialLine('NET state=connected ip=192.168.1.42 rssi=-54 tx_dbm=11 ntp=1 ssid=Domowa Siec 2.4G\r');
  assert.equal(sta.type, 'NET');
  assert.equal(sta.state, 'connected');
  assert.equal(sta.ip, '192.168.1.42');
  assert.equal(sta.rssi, -54);
  assert.equal(sta.txDbm, 11);
  assert.equal(sta.ntp, true);
  assert.equal(sta.ssid, 'Domowa Siec 2.4G');

  // Invalid NET state or missing fields fall back to RAW
  assert.equal(parseSerialLine('NET state=bogus ip=1.2.3.4 rssi=-50 tx_dbm=11 ntp=1 ssid=x').type, 'RAW');
  assert.equal(parseSerialLine('NET state=connected ip=1.2.3.4').type, 'RAW');
});

test('parses ATS lines for ATS-Mini V4 radio, battery, panel, and ADC2 status', () => {
  const line = 'ATS mode=eczas freq=224 bfo=11 rssi=42 snr=18 vol=42 spk=1 vbat=4080 pct=89 patch=1 panel=ST7789 adc=34 wifi_pause=0';
  const ats = parseSerialLine(line);
  assert.equal(ats.type, 'ATS');
  assert.equal(ats.mode, 'eczas');
  assert.equal(ats.freqKhz, 224);
  assert.equal(ats.bfoHz, 11);
  assert.equal(ats.rssi, 42);
  assert.equal(ats.snr, 18);
  assert.equal(ats.vol, 42);
  assert.equal(ats.spk, true);
  assert.equal(ats.vbatMv, 4080);
  assert.equal(ats.battPct, 89);
  assert.equal(ats.patchLoaded, true);
  assert.equal(ats.amPatchLoaded, null, 'older firmware without am_patch= stays compatible');
  assert.equal(ats.patchCrc, null, 'older firmware without patch_crc= stays compatible');
  assert.equal(ats.amPatchCrc, null, 'older firmware without am_patch_crc= stays compatible');
  assert.equal(ats.patchBytes, null, 'older firmware without patch_bytes= stays compatible');
  assert.equal(ats.amPatchBytes, null, 'older firmware without am_patch_bytes= stays compatible');
  assert.equal(ats.panel, 'ST7789');
  assert.equal(ats.adcRmsPct, 34);
  assert.equal(ats.wifiPaused, false);
  assert.equal(ats.usbPower, null, 'older firmware without usb= stays compatible');
  assert.equal(ats.si4732Ok, null, 'older firmware without si4732= stays compatible');

  const amLine = 'ATS mode=am freq=225 bfo=0 rssi=55 snr=24 vol=30 spk=0 bl=80 rot=180 vbat=4950 pct=100 usb=1 adc=0 si4732=1 patch=0 wifi_pause=1 wifi=1 dnr=1 aud=1 view=eczas panel=GC9307';
  const am = parseAtsLine(amLine);
  assert.equal(am.mode, 'am');
  assert.equal(am.spk, false);
  assert.equal(am.patchLoaded, false);
  assert.equal(am.panel, 'GC9307');
  assert.equal(am.wifiPaused, true);
  assert.equal(am.usbPower, true);
  assert.equal(am.si4732Ok, true);
  assert.equal(parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=55 snr=24 vol=30 spk=0 bl=80 rot=180 vbat=4950 pct=100 usb=1 adc=0 si4732=0 patch=0 wifi_pause=1 wifi=1 dnr=1 aud=1 view=eczas panel=GC9307').si4732Ok, false);
  assert.equal(am.wifiOn, true);
  assert.equal(am.dnrOn, true);
  assert.equal(am.usbAudioOn, true);
  assert.equal(am.view, 'eczas');
  assert.equal(am.backlightPct, 80);
  assert.equal(am.rotDeg, 180);
  assert.equal(ats.rotDeg, null);
  assert.equal(ats.syncWindow, false);
  assert.equal(ats.syncRemS, 0);

  // ATS-Mini V4 hourly xx:57 time-listen window (Wi-Fi paused, ADC2/IO11 listening)
  const win = parseAtsLine('ATS mode=eczas freq=224 bfo=-11 rssi=48 snr=22 vol=45 spk=0 bl=80 rot=0 vbat=3950 pct=76 usb=0 adc=55 si4732=1 patch=1 wifi_pause=0 wifi=1 dnr=0 aud=0 view=clock panel=ST7789 sync_win=1 sync_rem=165');
  assert.equal(win.syncWindow, true);
  assert.equal(win.syncRemS, 165);
  assert.equal(win.wifiOn, true);
  assert.equal(win.wifiPaused, false);
  assert.equal(win.antCap, null, 'older firmware without antcap= stays compatible');

  // Auto-strojenie anteny: antcap= (0 = AUTO) + antcap_rd= (READANTCAP)
  const ant = parseAtsLine('ATS mode=eczas freq=224 bfo=-21 rssi=50 snr=0 antcap=0 antcap_rd=2928 vol=10 spk=0 bl=80 rot=0 vbat=4632 pct=100 usb=1 adc=6 si4732=1 patch=1 wifi_pause=0 wifi=0 dnr=0 aud=0 view=clock panel=ST7789 sync_win=0 sync_rem=0 usb_mode=monitor');
  assert.equal(ant.type, 'ATS');
  const amLoaded = parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=1 wifi_pause=0 panel=ST7789');
  assert.equal(amLoaded.amPatchLoaded, true);
  assert.equal(amLoaded.amPatchActive, null);
  const amOn = parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=1 am_on=1 wifi_pause=0 panel=ST7789');
  assert.equal(amOn.amPatchActive, true);
  const amOff = parseAtsLine('ATS mode=eczas freq=224 bfo=-11 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=1 am_on=0 wifi_pause=0 panel=ST7789');
  assert.equal(amOff.amPatchActive, false);
  assert.equal(amOff.ssbPatchActive, null);
  const ssbOn = parseAtsLine('ATS mode=eczas freq=224 bfo=-11 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 ssb_on=1 am_patch=0 am_on=0 wifi_pause=0 panel=ST7789');
  assert.equal(ssbOn.ssbPatchActive, true);
  const ssbOff = parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 ssb_on=0 am_patch=1 am_on=1 wifi_pause=0 panel=ST7789');
  assert.equal(ssbOff.ssbPatchActive, false);
  const amEmpty = parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=0 wifi_pause=0 panel=ST7789');
  assert.equal(amEmpty.amPatchLoaded, false);
  const crcLine = parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=1 patch_crc=a1b2c3d4 am_patch_crc=01020304 wifi_pause=0 panel=ST7789');
  assert.equal(crcLine.patchCrc, 'A1B2C3D4');
  assert.equal(crcLine.amPatchCrc, '01020304');
  assert.equal(parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=1 patch_crc=xyz am_patch_crc=0102030 wifi_pause=0 panel=ST7789').patchCrc, null);
  const bytesLine = parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=1 patch_crc=a1b2c3d4 am_patch_crc=01020304 patch_bytes=15832 am_patch_bytes=8840 wifi_pause=0 panel=ST7789');
  assert.equal(bytesLine.patchBytes, 15832);
  assert.equal(bytesLine.amPatchBytes, 8840);
  assert.equal(parseAtsLine('ATS mode=am freq=225 bfo=0 rssi=40 snr=12 vol=20 spk=0 bl=80 rot=0 vbat=4000 pct=80 usb=0 adc=10 si4732=1 patch=1 am_patch=0 patch_crc=a1b2c3d4 am_patch_crc=00000000 patch_bytes=16385 am_patch_bytes=x wifi_pause=0 panel=ST7789').patchBytes, null);
  const appJs = fs.readFileSync(new URL('../site/app.js', import.meta.url), 'utf8');
  assert.match(appJs, /am_patch=0 am_on=0 patch_crc=A1B2C3D4 am_patch_crc=00000000 patch_bytes=15832 am_patch_bytes=0/);
  assert.match(appJs, /ssb_on=1 am_patch=0/);
  assert.match(appJs, /view\.amActive/);
  assert.match(appJs, /view\.ssbActive/);
  assert.match(appJs, /state\.patchView\.ssbActive = parsed\.active/);
  assert.match(appJs, /lcd\.tel\.am_patch_active/);
  assert.match(appJs, /lcd\.tel\.ssb_active/);
  assert.match(appJs, /ssb_on=1/);
  assert.match(appJs, /parsed\.patchCrc/);
  assert.match(appJs, /parsed\.amPatchCrc/);
  assert.match(appJs, /parsed\.patchBytes/);
  assert.match(appJs, /parsed\.amPatchBytes/);
  assert.match(appJs, /view\.ssbCrc/);
  assert.match(appJs, /view\.amCrc/);
  assert.match(appJs, /view\.ssbBytes/);
  assert.match(appJs, /view\.amBytes/);
  const saved = parsePatchStatusLine('PATCH ok saved_and_active crc=a1b2c3d4');
  assert.deepEqual([saved.slot, saved.event, saved.crc, saved.bytes], ['ssb', 'ok saved_and_active', 'A1B2C3D4', null]);
  assert.equal(parseSerialLine('PATCH ok saved_and_active').crc, null);
  const savedLen = parsePatchStatusLine('PATCH ok saved_and_active bytes=15832 crc=a1b2c3d4');
  assert.deepEqual([savedLen.bytes, savedLen.crc], [15832, 'A1B2C3D4']);
  const amSaved = parsePatchStatusLine('PATCH AM ok saved crc=01020304');
  assert.deepEqual([amSaved.slot, amSaved.crc], ['am', '01020304']);
  const amSavedLen = parsePatchStatusLine('PATCH AM ok saved bytes=8840 crc=01020304');
  assert.deepEqual([amSavedLen.slot, amSavedLen.bytes, amSavedLen.crc], ['am', 8840, '01020304']);
  const st = parsePatchStatusLine('PATCH status loaded=1 bytes=15832 crc=A1B2C3D4');
  assert.deepEqual([st.loaded, st.bytes, st.crc, st.active], [true, 15832, 'A1B2C3D4', null]);
  const stOn = parsePatchStatusLine('PATCH status loaded=1 bytes=15832 crc=A1B2C3D4 active=1');
  assert.equal(stOn.active, true);
  const stOff = parsePatchStatusLine('PATCH status loaded=1 bytes=15832 crc=A1B2C3D4 active=0');
  assert.equal(stOff.active, false);
  const amSt = parsePatchStatusLine('PATCH AM status loaded=1 bytes=8840 crc=01020304 active=1');
  assert.deepEqual([amSt.slot, amSt.loaded, amSt.bytes, amSt.crc, amSt.active], ['am', true, 8840, '01020304', true]);
  const amStOff = parsePatchStatusLine('PATCH AM status loaded=1 bytes=8840 crc=01020304 active=0');
  assert.equal(amStOff.active, false);
  assert.equal(parsePatchStatusLine('PATCH AM status loaded=1 bytes=8840 crc=01020304').active, null);
  const cleared = parsePatchStatusLine('PATCH ok cleared');
  assert.deepEqual([cleared.slot, cleared.event, cleared.crc], ['ssb', 'ok cleared', null]);
  const amCleared = parseSerialLine('PATCH AM ok cleared');
  assert.deepEqual([amCleared.type, amCleared.slot, amCleared.event], ['PATCH', 'am', 'ok cleared']);
  assert.equal(parsePatchStatusLine('PATCH err crc'), null);
  assert.match(appJs, /sendSerialCommand\('PATCH STATUS'\)/);
  assert.match(appJs, /sendSerialCommand\('PATCH AM STATUS'\)/);
  assert.match(appJs, /ats_patch_cleared/);
  assert.match(appJs, /ats_patch_len_mismatch/);
  assert.match(appJs, /ats_am_patch_len_mismatch/);
  assert.match(appJs, /pendingSsbBytes/);
  assert.match(appJs, /pendingAmBytes/);
  assert.match(appJs, /ats_patch_saved_crc_len/);
  assert.match(appJs, /applyPatchStatusReply/);
  assert.match(appJs, /confirmSsb/);
  assert.match(appJs, /ats_patch_clear_mismatch/);
  assert.match(appJs, /ats_am_patch_clear_mismatch/);
  assert.match(appJs, /applyPatchSlot\('ssb', raw\.includes\('loaded=1'\), parsed\.crc \|\| null, parsed\.bytes\)/);
  assert.match(appJs, /applyPatchSlot\('am', false, null, 0\)/);
  assert.deepEqual([ant.antCap, ant.antCapRead, ant.rssi, ant.snr, ant.vol, ant.usbMode], [0, 2928, 50, 0, 10, 'monitor']);
  assert.equal(parseAtsLine(ant.raw.replace('antcap=0', 'antcap=2881')).antCap, 2881);

  assert.equal(parseSerialLine('ATS mode=bad freq=225').type, 'RAW');
});

test('parses NET host= (DHCP hostname eczas-ats-mini-serwer) before the free-form ssid', () => {
  const ap = parseSerialLine('NET state=ap ip=192.168.4.1 rssi=0 tx_dbm=11 ntp=1 host=eczas-ats-mini-serwer ssid=eczas-ats-mini-serwer');
  assert.equal(ap.type, 'NET');
  assert.equal(ap.host, 'eczas-ats-mini-serwer');
  assert.equal(ap.ssid, 'eczas-ats-mini-serwer');
  const sta = parseSerialLine('NET state=connected ip=192.168.1.42 rssi=-54 tx_dbm=11 ntp=1 host=eczas-225khz-serwer ssid=Domowa Siec host=x');
  assert.equal(sta.host, 'eczas-225khz-serwer');
  assert.equal(sta.ssid, 'Domowa Siec host=x');
  assert.equal(parseSerialLine('NET state=off ip=0.0.0.0 rssi=0 tx_dbm=11 ntp=0 ssid=-').host, '');
});

test('validates client-side SSB patch files (C header & raw binary) and builds serial commands', () => {
  // IEEE CRC-32 standard test vector "123456789" -> 0xCBF43926
  const vec = new TextEncoder().encode('123456789');
  assert.equal(crc32Bytes(vec), 0xcbf43926);

  // Synthetic 24-byte patch: LEN=7, one payload row, final LEN=0. No proprietary content.
  const headerText = `
    /* synthetic unit-test patch */
    const uint8_t ssb_patch_content[] = {
      0x15, 0x00, 0x00, 0x07, 0x03, 0x04, 0x05, 0x06,
      0x16, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x11,
      0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
  `;
  const parsed = parseSsbPatchFile(headerText);
  assert.ok(parsed);
  assert.equal(parsed.length, 24);
  assert.equal(parsed.bytes[0], 0x15);
  assert.equal(parsed.bytes[8], 0x16);
  assert.equal(parsed.crc32Hex.length, 8);

  const cmds = buildSsbPatchCommands(parsed, 8);
  assert.equal(cmds.length, 5);
  assert.equal(cmds[0], `PATCH BEGIN 24 ${parsed.crc32Hex}`);
  assert.equal(cmds[1], 'PATCH DATA 1500000703040506');
  assert.equal(cmds[2], 'PATCH DATA 16AABBCCDDEEFF11');
  assert.equal(cmds[3], 'PATCH DATA 1500000000000000');
  assert.equal(cmds[4], 'PATCH END');
  const amCmds = buildAmPatchCommands(parsed, 8);
  assert.equal(amCmds.length, 5);
  assert.equal(amCmds[0], `PATCH AM BEGIN 24 ${parsed.crc32Hex}`);
  assert.equal(amCmds[1], 'PATCH AM DATA 1500000703040506');
  assert.equal(amCmds[4], 'PATCH AM END');
  assert.ok(amCmds.every((cmd) => cmd.startsWith('PATCH AM ')));
  assert.equal(parseSsbPatchFile(new Uint8Array([
    0x15, 0x00, 0x00, 0x07, 0x03, 0x04, 0x05, 0x06,
    0x16, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x11,
  ])), null, 'missing final LEN=0');

  // Reject unaligned or wrong-opcode blobs
  assert.equal(parseSsbPatchFile(new Uint8Array([0x15, 0x00, 0x01])), null);
  assert.equal(parseSsbPatchFile(new Uint8Array([0x99, 0, 0, 0, 0, 0, 0, 0])), null);
});

test('site defaults to ATS-Mini V4 manifest and keeps XIAO manifest intact', () => {
  const html = fs.readFileSync(new URL('../site/index.html', import.meta.url), 'utf8');
  assert.ok(html.includes('manifest="./manifest-ats-mini.json"'));

  // Simulator must be reachable above the fold: topbar nav + flash controls
  const header = html.slice(html.indexOf('<header class="topbar">'), html.indexOf('</header>'));
  assert.match(header, /href="\.\/simulator\.html"[^>]*data-i18n="nav_simulator"/);
  assert.match(header, /data-nav-view="flash"/);
  assert.match(header, /data-nav-view="monitor"/);
  const flashCtlStart = html.indexOf('class="flash-controls"');
  const flashCtl = html.slice(flashCtlStart, html.indexOf('class="steps-strip"', flashCtlStart));
  assert.match(flashCtl, /<esp-web-install-button id="esp-install-btn"/);
  assert.match(flashCtl, /href="\.\/simulator\.html"[^>]*data-i18n="flash_simulator"/);
  assert.match(flashCtl, /id="btn-dl-bin"/);

  // Every element the app binds to must still exist exactly once
  const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map((m) => m[1]);
  assert.equal(new Set(ids).size, ids.length, 'duplicate element IDs in index.html');
  const appJs = fs.readFileSync(new URL('../site/app.js', import.meta.url), 'utf8');
  const bound = new Set([...appJs.matchAll(/\$\('([a-z0-9-]+)'\)/g)].map((m) => m[1]));
  const missing = [...bound].filter((id) => !ids.includes(id));
  assert.deepEqual(missing, [], `app.js references missing IDs: ${missing.join(', ')}`);

  // Details hidden by default: progressive disclosure keeps the flasher clean
  for (const id of ['ats-wiring-preview', 'cli-details', 'xiao-hw-details']) {
    assert.match(html, new RegExp(`<details id="${id}" class="disclosure[^"]*">`));
  }
  for (const tab of ['ats', 'audio', 'wifi', 'diag']) {
    assert.ok(html.includes(`id="mon-panel-${tab}"`));
    assert.ok(html.includes(`data-mon-tab="${tab}"`));
  }

  const atsManifest = JSON.parse(fs.readFileSync(new URL('../site/manifest-ats-mini.json', import.meta.url), 'utf8'));
  assert.equal(atsManifest.builds[0].chipFamily, 'ESP32-S3');
  assert.equal(atsManifest.builds[0].parts[0].path, './firmware/eczas-ats-mini-v4-merged.bin');

  const xiaoManifest = JSON.parse(fs.readFileSync(new URL('../site/manifest.json', import.meta.url), 'utf8'));
  assert.equal(xiaoManifest.builds[0].chipFamily, 'ESP32-S3');
  assert.equal(xiaoManifest.builds[0].parts[0].path, './firmware/eczas-xiao-esp32s3-merged.bin');
});

test('H1: USB Audio toggle never sends MODE RADIO on ATS-Mini V4, keeps XIAO behavior intact', () => {
  // ATS-Mini V4: only AUDIO USB ON / OFF (never MODE RADIO)
  assert.deepEqual(buildUsbAudioToggleCommands(true, true, 'time'), ['AUDIO USB ON']);
  assert.deepEqual(buildUsbAudioToggleCommands(true, false, 'time'), ['AUDIO USB OFF']);

  // XIAO ESP32-S3: switches to MODE RADIO if needed before AUDIO USB ON
  assert.deepEqual(buildUsbAudioToggleCommands(false, true, 'time'), ['MODE RADIO', 'AUDIO USB ON']);
  assert.deepEqual(buildUsbAudioToggleCommands(false, true, 'radio'), ['AUDIO USB ON']);
  assert.deepEqual(buildUsbAudioToggleCommands(false, false, 'radio'), ['AUDIO USB OFF']);
});

test('USB Plug & Play: status / switch / bootloader lines, CFG + ATS usb_mode', () => {
  const st = parseSerialLine('USB mode=ntp pid=0x4002 vid=0x303A profile=CDC-NCM cdc=0 ncm=1 ip=192.168.7.1 product="PCSK-225 Zegar NTP"');
  assert.equal(st.type, 'USB');
  assert.deepEqual([st.mode, st.pid, st.vid, st.profile, st.cdc, st.ncm, st.ip, st.product],
    ['ntp', 0x4002, 0x303a, 'CDC-NCM', false, true, USB_NTP_IP, 'PCSK-225 Zegar NTP']);
  const mon = parseSerialLine('USB mode=monitor pid=0x4001 vid=0x303A profile=CDC-ACM cdc=1 ncm=0 ip=- product="PCSK-225 Monitor"');
  assert.deepEqual([mon.mode, mon.cdc, mon.ncm, mon.ip], ['monitor', true, false, '']);
  // v2.2.x firmware (4 modes, uac=) is still understood and mapped onto the 2 modes
  const old = parseSerialLine('USB mode=radio_time pid=0x4004 vid=0x303A profile=UAC1+CDC-IAD cdc=1 uac=1 product="PCSK-225 Radio+Czas"');
  assert.deepEqual([old.type, old.mode, old.ncm], ['USB', 'ntp', false]);

  const auto = parseSerialLine('USB MODE NTP (auto after patch; rebooting into USB-NCM 192.168.7.1)\r');
  assert.deepEqual([auto.type, auto.mode, auto.rebooting, auto.autoAfterPatch, auto.already], ['USB_SWITCH', 'ntp', true, true, false]);
  const sw = parseSerialLine('USB MODE NTP (rebooting; new USB PID 0x4002 CDC-NCM)');
  assert.deepEqual([sw.mode, sw.rebooting, sw.autoAfterPatch], ['ntp', true, false]);
  assert.equal(parseSerialLine('USB MODE TIME (auto after patch; rebooting)').mode, 'ntp', 'v2.2 TIME -> Zegar NTP');
  assert.equal(parseSerialLine('USB MODE RADIO (LCD menu; rebooting)').mode, 'custom', 'v2.2 RADIO -> Własny (UAC1)');
  const cus = parseSerialLine('USB mode=custom pid=0x4003 vid=0x303A profile=NCM+UAC1 cdc=0 ncm=1 uac=1 nmea=0 mask=3 ip=192.168.7.1 product="PCSK-225 Wlasny NTP+Radio" uac_stream=1 uac_drop=0 uac_underrun=0');
  assert.deepEqual([cus.type, cus.mode, cus.pid, cus.profile, cus.cdc, cus.ncm, cus.uac, cus.nmea, cus.customMask, cus.ip, cus.product],
    ['USB', 'custom', 0x4003, 'NCM+UAC1', false, true, true, false, 3, USB_NTP_IP, 'PCSK-225 Wlasny NTP+Radio']);
  const nm = parseSerialLine('USB mode=custom pid=0x4003 vid=0x303A profile=UAC1+CDC-NMEA cdc=1 ncm=0 uac=1 nmea=1 mask=6 ip=- product="PCSK-225 Wlasny Radio+NMEA"');
  assert.deepEqual([nm.cdc, nm.ncm, nm.uac, nm.nmea, nm.customMask, nm.ip], [true, false, true, true, 6, '']);
  const csw = parseSerialLine('USB CUSTOM NTP+NMEA mask=5 (rebooting; USB PID 0x4003 NCM+CDC-NMEA)');
  assert.deepEqual([csw.type, csw.mode, csw.customMask, csw.rebooting], ['USB_SWITCH', 'custom', 5, true]);
  const lcd = parseSerialLine('USB MODE CUSTOM mask=3 (LCD menu; rebooting)');
  assert.deepEqual([lcd.type, lcd.mode, lcd.customMask, lcd.rebooting], ['USB_SWITCH', 'custom', 3, true]);
  assert.equal(parseSerialLine('USB CUSTOM NTP+Radio mask=3 (already active)').already, true);
  assert.equal(parseSerialLine('USB MODE MONITOR (already active)').already, true);
  assert.equal(parseSerialLine('USB BOOTLOADER (rebooting into ROM USB download mode, USB JTAG/serial 303A:1001)').type, 'USB_BOOT');
  assert.equal(parseSerialLine('USB mode=bogus pid=0x4001 vid=0x303A profile=X cdc=1 ncm=0').type, 'RAW');
  assert.equal(parseSerialLine('ERR USB MODE expects MONITOR|NTP|CUSTOM').type, 'RAW');

  const cfg = parseSerialLine('CFG mode=time audio_pin=0 audio_usb=0 dnr=0 lo_hz=225989 usb_mode=ntp usb_cust=5');
  assert.deepEqual([cfg.usbMode, cfg.usbCustomMask], ['ntp', 5]);
  assert.equal(parseSerialLine('CFG mode=time audio_pin=0 audio_usb=0 dnr=0 lo_hz=225989 usb_mode=custom usb_cust=7').usbCustomMask, null,
    'NTP+Radio+NMEA never valid');
  assert.equal(parseSerialLine('CFG mode=time audio_pin=0 audio_usb=0 dnr=0 lo_hz=225989 usb_mode=time').usbMode, 'ntp');
  assert.equal(parseSerialLine('CFG mode=time audio_pin=0 audio_usb=0 dnr=0 lo_hz=225989').usbMode, null, 'older firmware');
  const ats = parseAtsLine('ATS mode=eczas freq=224 bfo=-21 rssi=40 snr=20 vol=10 spk=0 bl=80 rot=0 vbat=3950 pct=76 usb=0 adc=55 si4732=1 patch=1 wifi_pause=0 wifi=0 dnr=0 aud=0 view=clock panel=ST7789 sync_win=0 sync_rem=0 usb_mode=ntp');
  assert.equal(ats.usbMode, 'ntp');
  assert.equal(ats.usbCustomMask, null, 'older firmware without usb_cust=');
  const atsC = parseAtsLine('ATS mode=eczas freq=224 bfo=-21 rssi=40 snr=20 vol=10 spk=0 bl=80 rot=0 vbat=3950 pct=76 usb=0 adc=55 si4732=1 patch=1 wifi_pause=0 wifi=0 dnr=0 aud=0 view=clock panel=ST7789 sync_win=0 sync_rem=0 usb_mode=custom usb_cust=6');
  assert.deepEqual([atsC.usbMode, atsC.usbCustomMask], ['custom', 6]);
  assert.equal(normalizeUsbModeToken('radio'), 'custom');
  assert.equal(normalizeUsbModeToken('custom'), 'custom');
  assert.equal(normalizeUsbModeToken('bogus'), null);

  assert.deepEqual(USB_MODE_TOKENS, ['monitor', 'ntp', 'custom']);
  assert.deepEqual(USB_MODE_TOKENS.map(buildUsbModeCommand), ['USB MODE MONITOR', 'USB MODE NTP', 'USB MODE CUSTOM']);
  assert.deepEqual([1, 2, 3, 4, 5, 6, 7].map(buildUsbCustomCommand),
    ['USB CUSTOM MASK 1', null, 'USB CUSTOM MASK 3', 'USB CUSTOM MASK 4', 'USB CUSTOM MASK 5', 'USB CUSTOM MASK 6', null]);
  assert.equal(buildUsbModeCommand('nope'), null);
  assert.equal(buildUsbModeCommand('time'), null, 'only current tokens build commands');
});

test('SSB patch diagnostics: friendly errors for HTML pages, compressed patches and wrong files', () => {
  const rows = [
    '  0x15, 0x00, 0x00, 0x0E, 0x01, 0x02, 0x03, 0x04,',
    '  0x16, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,',
    '  0x16, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,',
    '  0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,',
  ];
  const header = `/* patch_init.h (local copy) */\nconst uint8_t ssb_patch_content[] = {\n${rows.join('\n')}\n};\n`;
  const ok = diagnoseSsbPatchFile(header, 'patch_init.h');
  assert.equal(ok.ok, true);
  assert.equal(ok.info.length, 32);

  const bin = new Uint8Array([
    0x15, 0, 0, 7, 0, 0, 0, 0,
    0x16, 1, 2, 3, 4, 5, 6, 7,
    0x15, 0, 0, 0, 0, 0, 0, 0,
  ]);
  assert.equal(diagnoseSsbPatchFile(bin, 'patch.bin').ok, true);
  assert.equal(diagnoseSsbPatchFile(new Uint8Array([0x15, 0, 0, 0, 0, 0, 0, 0, 0x16, 1, 2, 3, 4, 5, 6, 7]), 'short.bin').ok, false);

  assert.equal(diagnoseSsbPatchFile('<!DOCTYPE html><html lang="en"><head><title>SI4735/src/patch_init.h at master</title>', 'patch_init.h').code, 'html');
  const htmlBin = new TextEncoder().encode('\n  <!DOCTYPE html>\n<html data-color-mode="auto">...');
  assert.equal(diagnoseSsbPatchFile(htmlBin, 'patch_full.bin').code, 'html');

  const compressed = '/* Compression strategy */\nconst uint16_t cmd_0x15[] = {0, 34, 99};\nconst uint8_t ssb_patch_content[] = {0x00, 0x03, 0x74, 0x0B, 0xD4, 0x84, 0x60};';
  assert.equal(diagnoseSsbPatchFile(compressed, 'patch_ssb_compressed.h').code, 'compressed');
  assert.equal(diagnoseSsbPatchFile(header, 'patch_ssb_compressed.h').code, 'compressed', 'file name gives it away');
  assert.equal(diagnoseSsbPatchFile('const uint8_t x[] = {0x01, 0x02, 0x03};', 'notes.h').code, 'compressed', 'not 0x15/0x16 blocks');
  assert.equal(diagnoseSsbPatchFile('   \n', 'patch_init.h').code, 'empty');
  assert.equal(diagnoseSsbPatchFile(new Uint8Array(0), 'x.bin').code, 'empty');
  const huge = new Uint8Array(16392);
  for (let i = 0; i < huge.length; i += 8) huge[i] = 0x16;
  assert.equal(diagnoseSsbPatchFile(huge, 'big.bin').code, 'too_large');
  const ok16 = new Uint8Array(16384);
  ok16[0] = 0x15;
  ok16[2] = 14322 >> 8;
  ok16[3] = 14322 & 0xff;
  for (let i = 8; i < 16376; i += 8) ok16[i] = 0x16;
  ok16[16376] = 0x15;
  assert.equal(diagnoseSsbPatchFile(ok16, 'ok16.bin').ok, true);
});

test('Web Flasher & Monitor expose the USB mode selector, BOOT button and simplified SSB patch step in Flash tab (PL + EN)', () => {
  const html = fs.readFileSync(new URL('../site/index.html', import.meta.url), 'utf8');
  const app = fs.readFileSync(new URL('../site/app.js', import.meta.url), 'utf8');
  for (const tok of USB_MODE_TOKENS) assert.ok(html.includes(`data-usb-mode="${tok}"`), tok);
  for (const id of ['mon-tab-usb', 'mon-panel-usb', 'btn-usb-boot', 'ats-patch-flow', 'btn-patch-download', 'btn-patch-connect', 'patch-dropzone', 'inp-ssb-patch', 'ats-am-patch-flow', 'am-patch-dropzone', 'inp-am-patch', 'btn-am-patch-pick', 'btn-am-patch-clear']) {
    assert.ok(html.includes(`id="${id}"`), id);
  }
  assert.ok(html.includes('data-goto-am-patch'), 'monitor links to the AM patch upload');
  assert.ok(html.includes('id="ats-am-patch-pill"'), 'monitor shows the AM patch slot');
  assert.ok(app.includes('PATCH AM BEGIN') || app.includes('buildAmPatchCommands'), 'AM upload uses the AM CLI');
  assert.ok(app.includes('PATCH AM CLEAR'), 'AM clear uses the AM slot');
  assert.ok(app.includes('lcd.ui.view = m.VIEW.ANTENNA'), 'flash LCD preview shows the antenna screen');
  assert.ok(app.includes('patch_bytes: 15832'), 'flash LCD preview carries the sample patch length');
  assert.ok(app.includes('applyLcdPreviewPatch'), 'flash LCD preview follows the live patch slot');
  assert.ok(app.includes('applyLcdPreviewRadio'), 'flash LCD preview follows live ATS and STS readings');
  assert.ok(app.includes('lcd.tel.panel_name'), 'flash LCD preview follows the live panel name');
  assert.ok(app.includes('lcd.tel.fix_ok'), 'flash LCD preview follows the live STS lock state');
  assert.ok(app.includes('ats-si-pill'), 'Web Monitor shows the SI4732 status pill');
  assert.ok(app.includes('a.usbPower'), 'Web Monitor battery pill uses the ATS usb flag');
  const flashIdx = html.indexOf('id="view-flash"');
  const patchIdx = html.indexOf('id="ats-patch-flow"');
  const monitorIdx = html.indexOf('id="view-monitor"');
  assert.ok(flashIdx >= 0 && patchIdx > flashIdx && patchIdx < monitorIdx, 'SSB patch section lives inside #view-flash');
  const rawPatchUrl = 'https://raw.githubusercontent.com/pu2clr/SI4735/700ca41a033bb93f5f9c4cca68d2746d627c8e8a/src/patch_full.h';
  assert.ok(html.includes(rawPatchUrl), 'direct raw patch_full.h download link');
  for (const key of [
    'tab_usb',
    'usb_title',
    'ats_patch_required_badge',
    'ats_patch_required_desc',
    'ats_patch_dl_btn',
    'ats_patch_err_html',
    'ats_patch_err_compressed',
    'ats_patch_auto_time',
  ]) {
    assert.ok((app.match(new RegExp(`\\b${key}:`, 'g')) || []).length >= 2, `${key} in PL and EN`);
  }
  assert.ok(!/fetch\([^)]*patch/i.test(app), 'never downloads a patch blob');
});

test('every data-i18n / data-i18n-attr key in index.html exists in PL, EN and ZH (full key parity)', () => {
  const html = fs.readFileSync(new URL('../site/index.html', import.meta.url), 'utf8');
  const app = fs.readFileSync(new URL('../site/app.js', import.meta.url), 'utf8');
  const start = app.indexOf('const I18N = {');
  const end = app.indexOf('\n};', start) + 3;
  const I18N = new Function(app.slice(start, end).replace('const I18N =', 'return '))();
  const keys = [
    ...[...html.matchAll(/data-i18n="([^"]+)"/g)].map((m) => m[1]),
    ...[...html.matchAll(/data-i18n-attr="([^"]+)"/g)].flatMap((m) => m[1].split(';').map((p) => p.split(':')[1].trim())),
  ];
  assert.ok(keys.length > 100);
  assert.deepEqual(Object.keys(I18N).sort(), ['en', 'pl', 'zh']);
  for (const key of keys) {
    for (const lang of ['pl', 'en', 'zh']) {
      assert.ok(key in I18N[lang], `${key} missing in I18N.${lang}`);
    }
  }
  // Dynamic UI texts (t('...') in app.js) must exist too
  for (const m of app.matchAll(/\bt\('([a-z0-9_]+)'\)/g)) {
    for (const lang of ['pl', 'en', 'zh']) assert.ok(m[1] in I18N[lang], `t('${m[1]}') missing in I18N.${lang}`);
  }
  assert.deepEqual(Object.keys(I18N.en).sort(), Object.keys(I18N.pl).sort(), 'PL/EN key parity');
  assert.deepEqual(Object.keys(I18N.zh).sort(), Object.keys(I18N.pl).sort(), 'PL/ZH key parity');
  for (const [key, val] of Object.entries(I18N.zh)) {
    assert.ok(typeof val === 'string' && val.trim().length > 0, `I18N.zh.${key} is empty`);
    // Placeholders like {len} / {mode} must survive the translation
    const ph = (s) => [...s.matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort();
    assert.deepEqual(ph(val), ph(I18N.pl[key]), `placeholders of ${key} (zh vs pl)`);
  }
  // Language switch PL | EN | 中文 + antenna tips disclosure on the flasher page
  for (const lang of ['pl', 'en', 'zh']) assert.match(html, new RegExp(`id="lang-switch"[\\s\\S]*?data-lang="${lang}"`));
  assert.match(html, /<details id="ats-antenna-tips" class="disclosure">/);
});

test('simulator.html i18n keys exist in PL, EN and ZH and both pages carry the PL | EN | 中文 switch', async () => {
  const simHtml = fs.readFileSync(new URL('../site/simulator.html', import.meta.url), 'utf8');
  assert.ok(simHtml.includes('id="tg-si"'), 'simulator exposes the SI4732 response toggle');
  assert.ok(simHtml.includes('id="tg-am-patch"'), 'simulator exposes the AM patch slot toggle');
  const simJs = fs.readFileSync(new URL('../site/simulator.js', import.meta.url), 'utf8');
  assert.ok(simJs.includes('tel.am_patch_active'), 'simulator marks the AM patch active only outside PCSK-225');
  assert.ok(simJs.includes('ui.mode !== MODE.ECZAS_SSB'), 'PCSK-225 mode does not activate the AM patch');
  const html = fs.readFileSync(new URL('../site/simulator.html', import.meta.url), 'utf8');
  const { SIM_I18N } = await import('../site/simulator_i18n.js');
  const keys = [
    ...[...html.matchAll(/data-i18n="([^"]+)"/g)].map((m) => m[1]),
    ...[...html.matchAll(/data-i18n-attr="([^"]+)"/g)].flatMap((m) => m[1].split(';').map((p) => p.split(':')[1].trim())),
  ];
  assert.ok(keys.length > 50);
  for (const key of keys) {
    for (const lang of ['pl', 'en', 'zh']) assert.ok(key in SIM_I18N[lang], `${key} missing in SIM_I18N.${lang}`);
  }
  assert.deepEqual(Object.keys(SIM_I18N.en).sort(), Object.keys(SIM_I18N.pl).sort(), 'simulator PL/EN parity');
  assert.deepEqual(Object.keys(SIM_I18N.zh).sort(), Object.keys(SIM_I18N.pl).sort(), 'simulator PL/ZH parity');
  for (const lang of ['pl', 'en', 'zh']) assert.match(html, new RegExp(`id="lang-switch"[\\s\\S]*?data-lang="${lang}"`));
});

test('default language: saved choice, otherwise zh* → zh, pl* → pl, anything else → en', async () => {
  const { detectLang, HTML_LANG } = await import('../site/lang.js');
  const store = (v) => ({ getItem: () => v });
  const nav = (...languages) => ({ languages, language: languages[0] });
  assert.equal(detectLang(store('zh'), nav('pl-PL')), 'zh');
  assert.equal(detectLang(store('en'), nav('zh-CN')), 'en');
  assert.equal(detectLang(store(null), nav('zh-TW', 'en')), 'zh');
  assert.equal(detectLang(store(null), nav('pl-PL', 'en')), 'pl');
  assert.equal(detectLang(store(null), nav('de-DE', 'pl')), 'en');
  assert.equal(detectLang(store('xx'), nav('fr')), 'en');
  assert.equal(detectLang({ getItem: () => { throw new Error('private mode'); } }, nav('zh')), 'zh');
  assert.deepEqual(HTML_LANG, { pl: 'pl', en: 'en', zh: 'zh-CN' });
});

test('resolveInitialLang: ?lang=pl|en|zh wins over localStorage and navigator.language', async () => {
  const { resolveInitialLang, langFromUrl, normalizeLang, withLangParam, LCD_LANG } = await import('../site/lang.js');
  const store = (v) => ({ getItem: () => v });
  const nav = (...languages) => ({ languages, language: languages[0] });
  assert.equal(resolveInitialLang('?lang=en', store('zh'), nav('pl-PL')), 'en');
  assert.equal(resolveInitialLang('?lang=zh', store('pl'), nav('en-US')), 'zh');
  assert.equal(resolveInitialLang('?lang=pl', store('en'), nav('zh-CN')), 'pl');
  assert.equal(resolveInitialLang('?x=1&lang=ZH-cn#monitor', store('en'), nav('pl')), 'zh');
  assert.equal(resolveInitialLang('?lang=de', store('zh'), nav('pl')), 'zh', 'unknown ?lang= → stored choice');
  assert.equal(resolveInitialLang('', store(null), nav('pl-PL')), 'pl', 'no ?lang= → browser language');
  assert.equal(resolveInitialLang(undefined, store(null), nav('fr')), 'en');
  assert.equal(langFromUrl('?lang='), null);
  assert.deepEqual(['pl', 'PL', 'pl-PL', 'en-GB', 'EN', 'zh', 'zh_TW', 'cn', '中文', 'de', '', null].map(normalizeLang),
    ['pl', 'pl', 'pl', 'en', 'en', 'zh', 'zh', 'zh', 'zh', null, null, null]);
  assert.equal(withLangParam('./simulator.html', 'en'), './simulator.html?lang=en');
  assert.equal(withLangParam('./simulator.html?lang=pl', 'zh'), './simulator.html?lang=zh');
  assert.equal(withLangParam('./index.html#monitor', 'zh'), './index.html?lang=zh#monitor');
  assert.equal(withLangParam('./index.html?board=xiao#flash', 'en'), './index.html?board=xiao&lang=en#flash');
  assert.deepEqual(LCD_LANG, { pl: 0, en: 1, zh: 2 }, 'same order as ats_lang_t');
  // index.html <-> simulator.html links exist (lang.js tags them with ?lang= at runtime)
  const index = fs.readFileSync(new URL('../site/index.html', import.meta.url), 'utf8');
  const simHtml = fs.readFileSync(new URL('../site/simulator.html', import.meta.url), 'utf8');
  assert.ok((index.match(/href="\.\/simulator\.html"/g) || []).length >= 3);
  assert.ok((simHtml.match(/href="\.\/index\.html/g) || []).length >= 2);
  for (const f of ['app.js', 'simulator.js']) {
    assert.match(fs.readFileSync(new URL(`../site/${f}`, import.meta.url), 'utf8'), /initPageLang\(\)/, `${f} uses ?lang=`);
  }
});

test('ATS telemetry lang=pl|en|zh (LCD language) and LANG command; older lines without lang= stay valid', () => {
  const base = 'ATS mode=eczas freq=224 bfo=-21 rssi=40 snr=20 vol=10 spk=0 bl=80 rot=0 vbat=3950 pct=76 usb=0 adc=55 si4732=1 patch=1 wifi_pause=0 wifi=0 dnr=0 aud=0 view=clock panel=ST7789 sync_win=0 sync_rem=0 usb_mode=ntp usb_cust=3';
  assert.equal(parseAtsLine(base).lcdLang, null, 'older firmware without lang=');
  assert.equal(parseAtsLine(`${base} lang=pl`).lcdLang, 'pl');
  assert.equal(parseAtsLine(`${base} lang=en`).lcdLang, 'en');
  const zh = parseAtsLine(`${base} lang=zh`);
  assert.deepEqual([zh.lcdLang, zh.usbMode, zh.usbCustomMask, zh.freqKhz], ['zh', 'ntp', 3, 224]);
  assert.equal(parseAtsLine(`${base} lang=xx`).lcdLang, null);
  assert.equal(parseSerialLine(`${base} lang=zh`).lcdLang, 'zh');
  assert.deepEqual(LCD_LANGS, ['pl', 'en', 'zh']);
  assert.deepEqual(['pl', 'EN', 'zh', 'de'].map(parseLcdLang), ['pl', 'en', 'zh', null]);
  assert.deepEqual(['pl', 'en', 'zh', 'xx'].map(buildLangCommand), ['LANG PL', 'LANG EN', 'LANG ZH', null]);
});

/** C string of wifi_dashboard_html.h for one board (#ifdef BOARD_ATS_MINI_V4 / #else / #endif). */
function dashboardHtml(ats) {
  const src = fs.readFileSync(new URL('../ESP32/firmware/src/wifi_dashboard_html.h', import.meta.url), 'utf8');
  const body = src.split('ECZAS_DASHBOARD_HTML[] =')[1];
  const stack = [];
  let out = '';
  for (const line of body.split('\n')) {
    const t = line.trim();
    if (t.startsWith('#ifdef')) stack.push(t.includes('BOARD_ATS_MINI_V4') ? ats : true);
    else if (t.startsWith('#else')) stack.push(!stack.pop());
    else if (t.startsWith('#endif')) stack.pop();
    else if (stack.every(Boolean)) {
      for (const m of line.matchAll(/"((?:[^"\\]|\\.)*)"/g)) out += m[1].replace(/\\(["\\])/g, '$1');
    }
  }
  return out;
}

test('built-in WWW dashboard (192.168.7.1): PL | EN | 中文 switch, every text translated, valid script', () => {
  for (const ats of [true, false]) {
    const html = dashboardHtml(ats);
    assert.ok(html.startsWith('<!DOCTYPE html>') && html.endsWith('</html>'), `complete page (ats=${ats})`);
    for (const l of ['pl', 'en', 'zh']) assert.match(html, new RegExp(`data-l="${l}"`));
    const script = html.split('<script>')[1].split('</script>')[0];
    assert.doesNotThrow(() => new Function(script), 'dashboard script parses');
    const dict = script.slice(script.indexOf('const L=') + 8, script.indexOf(';const T='));
    const L = new Function(`return ${dict}`)();
    const staticKeys = [...html.matchAll(/data-t="(\w+)"/g)].map((m) => m[1]);
    assert.ok(staticKeys.length >= 25, `static texts (${staticKeys.length})`);
    for (const k of staticKeys) {
      for (const l of ['en', 'zh']) assert.ok(typeof L[l][k] === 'string' && L[l][k].length > 0, `${l}.${k} (ats=${ats})`);
    }
    const dynKeys = [...script.matchAll(/\bT\('(\w+)'\)/g)].map((m) => m[1]);
    for (const k of [...dynKeys, 'yes', 'no', 'm_rc', 'm_c']) {
      for (const l of ['pl', 'en', 'zh']) assert.ok(k in L[l] || (l === 'pl' && staticKeys.includes(k)), `${l}.${k} (ats=${ats})`);
    }
    assert.deepEqual(Object.keys(L.en).sort(), Object.keys(L.zh).sort(), 'EN/ZH key parity');
    for (const l of ['en', 'zh']) {
      for (const k of Object.keys(L[l])) assert.ok(!/[ąćęłńśźż]/i.test(L[l][k]), `no Polish letters in ${l}.${k}`);
    }
    if (ats) {
      assert.match(html, /id="m-patch"/);
      assert.match(script, /d\.patch_crc/);
      assert.match(script, /d\.am_patch_crc/);
      assert.match(script, /d\.patch_bytes/);
      assert.match(script, /d\.am_patch_bytes/);
      assert.match(script, /d\.am_on/);
      assert.match(script, /d\.ssb_on/);
      assert.match(html, /id="m-pwr"/);
      assert.match(script, /d\.usb_power/);
      assert.match(script, /d\.si4732_ok/);
      assert.match(script, /d\.vbat_mv/);
    } else {
      assert.doesNotMatch(html, /id="m-patch"/);
      assert.doesNotMatch(html, /id="m-pwr"/);
    }
    assert.match(script, /localStorage\.getItem\('eczas_lang'\)/);
    assert.match(script, /navigator\.language/);
  }
});
