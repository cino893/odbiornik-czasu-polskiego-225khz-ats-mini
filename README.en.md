# PCSK-225 (225 kHz) atomic time receiver on the ATS-Mini V4

[🇵🇱 Polski](README.md) | **🇬🇧 English** | [🇨🇳 简体中文](README.zh-CN.md)

[![CI](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml/badge.svg)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml)
[![Web Flasher](https://img.shields.io/badge/Web%20Flasher-Flash%20in%201%20click-2563eb?logo=espressif&logoColor=white)](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=en)
[![Latest Release](https://img.shields.io/github/v/release/cino893/odbiornik-czasu-polskiego-225khz-ats-mini?label=Release&color=16a34a)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest)

An open (MIT), low-cost receiver for the Polish official time signal **PCSK-225 (225 kHz, Solec Kujawski, e-Czas Radio)** and **Polskie Radio Jedynka** on the **ATS-Mini V4 pocket radio (`ESP32-S3` + `SI4732-A10`)**. All you need is **a single `1 kΩ` resistor** and a simple ferrite antenna — even the coil from a DCF77 radio clock works.

**Contents:** [Status](#status) · [Getting started](#getting-started) · [5 steps](#5-steps-after-assembly) · [225 kHz antenna](#225-khz-antenna) · [USB modes](#3-usb-modes-driverless) · [Documentation](#more-information--documentation)

## Status

> [!IMPORTANT]
> **✅ Tested on a physical ATS-Mini V4 (16 Dec 2026):** green `SYNCHR.`, the exact official time on the LCD and an **NTP Stratum 1 server at `192.168.7.1`** over the USB cable alone — Windows 10/11 without installing drivers (verified on Windows 11 ARM64, `w32tm` ~2 ms).

![Synchronized PCSK-225 atomic clock on a physical ATS-Mini V4: SYNCHR. 21:26:51, Wednesday 16.12.2026 CET, CNR +14.7 dB, ferrite antenna from a DCF77 clock](doc/images/20261216_212651.jpg)

| Board rear (before soldering) | ⭐ Variant B: a single `1 kΩ` resistor (`SI4732` Pin 1 `LOUT` → `IO11`) |
| :---: | :---: |
| ![ATS-Mini V4 board rear before soldering](doc/images/ats_mini_v4_pcb_back.jpg) | ![ATS-Mini V4 board with the 1 kΩ resistor soldered](doc/images/ats_mini_v4_1k_mod_pcb.jpg) |

## Getting started

- ⚡ **[Web Flasher — flash the firmware in 1 click from the browser](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=en)** (Chrome / Edge, ATS-Mini V4 selected by default; page in Polish, English and Chinese)
- 🖥️ **[Online LCD screen simulator](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html?lang=en)** — try the menu without hardware
- 🌐 **LCD and built-in web panel `http://192.168.7.1/` in Polish, English and Chinese (`Polski / English / 中文`)** — switch the radio to English in `MENU PROJEKTU → Język` → `English` (click → turn → click, saved in NVS) or with the USB command `LANG EN`; Polish by default.

### 5 steps after assembly

1. **Flash the firmware + SSB patch** in the [Web Flasher](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=en) (you download `patch_full.h` yourself — without it only Jedynka AM works). Patches, including experimental community AM/SSB uploads, are user-supplied only and are not shipped in this repository.
2. **Solder the `1 kΩ` resistor — ⭐ recommended Variant B:** `SI4732-A10` Pin 1 (`LOUT`) → `ESP32-S3` Pin 19 (`IO11`). [HD diagram and guide (Polish)](doc/ATS_MINI.md).
3. **Antenna:** screw the 225 kHz ferrite antenna into the SMA jack and lay the rod **broadside (sideways) to the direction of Solec Kujawski**, away from laptops and power supplies.
4. **Keep `Głośnik wewnętrzny: WYŁ`** (internal speaker OFF — the default; the speaker amplifier disturbs 225 kHz) and run **`Menu Projektu → Auto-strojenie ant.`** (antenna auto-tune). Shortly the screen shows a green **`SYNCHR.`**
5. **Plug USB into Windows:** the radio becomes a network adapter at **`192.168.7.1`** (NTP Stratum 1). Set the Windows clock by double-clicking [`tools/windows-ntp-usb.cmd`](tools/windows-ntp-usb.cmd) or in `timedate.cpl` → “Internet Time” → `192.168.7.1`.

### 225 kHz antenna

<details>
<summary><b>📡 How to boost 225 kHz antenna reception?</b></summary>

1. **A longer, thicker ferrite rod** — e.g. `Ø 10 × 140–200 mm` instead of the short rod from a DCF77 clock. A larger collecting area for the 225 kHz long wave gives a clearly stronger signal.
2. **Good copper wire** — `0.2–0.3 mm` enamelled winding wire or RF litz wire, plus a short copper lead to the SMA plug. Lower winding resistance raises the $Q$ factor of the resonant circuit and strengthens reception.
3. **Keep away from noise sources** — laptop, USB cable, monitor, switching power supplies. Running on battery or using a short shielded cable works best.
4. **Broadside (sideways) to Solec Kujawski** — that is where the rod picks up the most of the transmitter field.
5. **Usually no capacitor needed** — measured: when `Auto-strojenie ant.` lands mid-scale on `ANTCAP` (about `2900/6143` with a DCF77 coil), the circuit is already resonant and no external capacitor is needed.

</details>

### 3 USB modes (driverless)

`Monitor` (COM port for the Web Monitor and the SSB patch) · **`Zegar NTP`** (NTP Clock: network adapter `192.168.7.1`, enabled automatically after the patch upload) · `Własny` (Custom: optional NTP / USB microphone / NMEA set — off by default).

## More information & documentation

- 📘 **[Full ATS-Mini V4 guide](doc/ATS_MINI.md)** (Polish) — HD diagram, Variant B and alternative A, menu, all CLI commands, the `xx:57` window, `Własny` mode.
- 🛠️ **[Firmware: architecture, build, tests](ESP32/firmware/README.md)** (Polish) · **[DSP & host tools](ESP32/README.md)** (English)
- 📚 **[Documentation index & PCSK-225 specification (IEEE Access 2026)](doc/README.md)** — includes an English summary.
- 🧪 **Theoretical variant — not yet tested on hardware:** the custom two-board DIY design **Seeed Studio XIAO ESP32-S3 Rev 2.2** (`HEAD` + `MAIN`, KiCad 10 / JLCPCB PCBA, 1PPS + NMEA). It exists in the repository (schematics, PCB, Gerbers, code; CI passes) but **has not yet been tested on a physical board**: [`doc/START.md`](doc/START.md) · [`ESP32/hardware/README.md`](ESP32/hardware/README.md).
- ⚖️ **MIT** license — [`LICENSE`](LICENSE).
