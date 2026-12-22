# Odbiornik czasu atomowego PCSK-225 (225 kHz) na ATS-Mini V4

**🇵🇱 Polski** | [🇬🇧 English](README.en.md) | [🇨🇳 简体中文](README.zh-CN.md)

[![CI](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml/badge.svg)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml)
[![Web Flasher](https://img.shields.io/badge/Web%20Flasher-Wgraj%201%20klikiem-2563eb?logo=espressif&logoColor=white)](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=pl)
[![Latest Release](https://img.shields.io/github/v/release/cino893/odbiornik-czasu-polskiego-225khz-ats-mini?label=Wydanie&color=16a34a)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest)

Otwarty (MIT), niskokosztowy odbiornik polskiego czasu urzędowego **PCSK-225 (225 kHz, Solec Kujawski, e-Czas Radio)** i **Polskiego Radia Jedynka** na kieszonkowym radiu **ATS-Mini V4 (`ESP32-S3` + `SI4732-A10`)**. Potrzebujesz tylko **jednego rezystora `1 kΩ`** i prostej anteny ferrytowej — działa nawet z cewką z zegarka DCF77.

**Spis treści:** [Status](#status) · [Start](#start) · [5 kroków](#5-kroków-uruchomienia-po-złożeniu) · [Antena 225 kHz](#antena-225-khz) · [Tryby USB](#3-tryby-usb-bez-sterowników) · [Dokumentacja](#więcej-informacji-i-dokumentacja)

## Status

> [!IMPORTANT]
> **✅ Przetestowane na fizycznym ATS-Mini V4 (16.12.2026):** zielone `SYNCHR.`, dokładny czas urzędowy na LCD oraz serwer **NTP Stratum 1 `192.168.7.1`** po samym kablu USB — Windows 10/11 bez instalowania sterowników (sprawdzone na Windows 11 ARM64, `w32tm` ~2 ms).

![Zsynchronizowany zegar atomowy PCSK-225 na fizycznym ATS-Mini V4: SYNCHR. 21:26:51, Środa 16.12.2026 CET, CNR +14,7 dB, antena ferrytowa z zegarka DCF77](doc/images/20261216_212651.jpg)

| Rewers płytki (przed lutowaniem) | ⭐ Wariant B: sam rezystor `1 kΩ` (`SI4732` Pin 1 `LOUT` → `IO11`) |
| :---: | :---: |
| ![Rewers płytki ATS-Mini V4 przed lutowaniem](doc/images/ats_mini_v4_pcb_back.jpg) | ![Płytka ATS-Mini V4 z przylutowanym rezystorem 1 kΩ](doc/images/ats_mini_v4_1k_mod_pcb.jpg) |

## Start

- ⚡ **[Web Flasher — wgraj firmware 1 kliknięciem w przeglądarce](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=pl)** (Chrome / Edge, ATS-Mini V4 wybrana domyślnie; strona po polsku, angielsku i chińsku)
- 🖥️ **[Symulator ekranu LCD online](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html?lang=pl)** — wypróbuj menu bez sprzętu
- 🌐 **Ekran LCD i wbudowany panel WWW `http://192.168.7.1/` po polsku, angielsku i chińsku (`Polski / English / 中文`)** — wybór w `MENU PROJEKTU → Język` (klik → obrót → klik, zapis w NVS) albo komendą USB `LANG PL|EN|ZH`; domyślnie polski.

### 5 kroków uruchomienia po złożeniu

1. **Wgraj firmware + patch SSB** w [Web Flasherze](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=pl) (plik `patch_full.h` pobierasz sam — bez niego działa tylko Jedynka AM). Patche, w tym eksperymentalne wgrywy społecznościowe AM/SSB, pochodzą wyłącznie od użytkownika i nie są dostarczane w repozytorium.
2. **Przylutuj rezystor `1 kΩ` — Wariant B ⭐ zalecany:** `SI4732-A10` Pin 1 (`LOUT`) → `ESP32-S3` Pin 19 (`IO11`). [Schemat HD i instrukcja](doc/ATS_MINI.md).
3. **Antena:** wkręć antenę ferrytową 225 kHz w SMA i połóż pręt **prostopadle (bokiem) do kierunku na Solec Kujawski**, z dala od laptopa i zasilaczy.
4. **Zostaw `Głośnik wewnętrzny: WYŁ`** (domyślnie — wzmacniacz głośnika zakłóca 225 kHz) i uruchom **`Menu Projektu → Auto-strojenie ant.`**. Po chwili ekran pokaże zielone **`SYNCHR.`**
5. **Podłącz USB do Windows:** radio staje się kartą sieciową **`192.168.7.1`** (NTP Stratum 1). Zegar Windows ustawisz dwuklikiem [`tools/windows-ntp-usb.cmd`](tools/windows-ntp-usb.cmd) albo w `timedate.cpl` → „Czas z Internetu” → `192.168.7.1`.

### Antena 225 kHz

<details>
<summary><b>📡 Jak jeszcze bardziej poprawić zasięg i odbiór anteny 225 kHz?</b></summary>

1. **Dłuższy i grubszy pręt ferrytowy** — np. `Ø 10 × 140–200 mm` zamiast krótkiego pręcika z zegarka DCF77. Większa powierzchnia zbiorcza dla fali długiej 225 kHz daje wyraźnie silniejszy sygnał.
2. **Porządny drut miedziany** — drut nawojowy w emalii `0,2–0,3 mm` lub lica w.cz. oraz krótki miedziany przewód do wtyku SMA. Mniejsza rezystancja uzwojenia podnosi dobroć $Q$ obwodu rezonansowego i wzmacnia odbiór.
3. **Odsunięcie od źródeł zakłóceń** — laptop, kabel USB, monitor, zasilacze impulsowe. Najlepiej praca na baterii albo krótki przewód ekranowany.
4. **Ustawienie prostopadle (bokiem) do Solca Kujawskiego** — wtedy pręt zbiera najwięcej pola nadajnika.
5. **Kondensator zwykle zbędny** — z pomiarów: gdy `Auto-strojenie ant.` trafia w środek skali `ANTCAP` (ok. `2900/6143` dla cewki DCF77), obwód jest już w rezonansie i nie trzeba dokładać zewnętrznego kondensatora.

</details>

### 3 tryby USB (bez sterowników)

`Monitor` (port COM dla Web Monitora i patcha SSB) · **`Zegar NTP`** (karta sieciowa `192.168.7.1`, włącza się sam po wgraniu patcha) · `Własny` (opcjonalny zestaw NTP / mikrofon USB / NMEA — domyślnie wyłączony).

## Więcej informacji i dokumentacja

- 📘 **[Pełny przewodnik ATS-Mini V4](doc/ATS_MINI.md)** — schemat HD, Wariant B i alternatywny A, menu, wszystkie komendy CLI, okno `xx:57`, tryb `Własny`.
- 🛠️ **[Firmware: architektura, kompilacja, testy](ESP32/firmware/README.md)**
- 📚 **[Indeks dokumentacji i specyfikacja PCSK-225 (IEEE Access 2026)](doc/README.md)**
- 🧪 **Wariant teoretyczny — jeszcze nietestowany fizycznie:** autorska dwupłytkowa konstrukcja DIY **Seeed Studio XIAO ESP32-S3 Rev 2.2** (`HEAD` + `MAIN`, KiCad 10 / JLCPCB PCBA, 1PPS + NMEA). Istnieje w repozytorium (schematy, PCB, Gerbery, kod; CI przechodzi), ale **nie była jeszcze testowana na fizycznej płytce**: [`doc/START.md`](doc/START.md) · [`ESP32/hardware/README.md`](ESP32/hardware/README.md).
- ⚖️ Licencja **MIT** — [`LICENSE`](LICENSE).
