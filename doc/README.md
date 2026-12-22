# Dokumentacja projektu PCSK-225

Centralny spis poradników, dokumentacji technicznej oraz oficjalnych specyfikacji sygnału czasu urzędowego **PCSK-225 (225 kHz, Solec Kujawski)**, nadawanego przez Główny Urząd Miar w ramach projektu **e-CzasPL** (usługa **e-Czas Radio**).

> [!NOTE]
> **PCSK-225** to oznaczenie sygnału czasu urzędowego (fazowa modulacja nośnej 225 kHz Programu I Polskiego Radia z Solca Kujawskiego), którego używa Główny Urząd Miar w dokumentacji technicznej. **e-CzasPL** to nazwa całego projektu GUM, a **e-Czas Radio** — usługi radiowej w jego ramach.

## Szybkie linki

- **Web Flasher (1 klik) + Monitor na żywo:** <https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/>
- **Gotowe pliki do pobrania (firmware `.bin` + pakiety JLCPCB PCBA):** <https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest>

## Poradniki i dokumentacja projektu

| Dokument | Opis |
| --- | --- |
| [**`doc/ATS_MINI.md`**](ATS_MINI.md) | **⭐ Przewodnik główny (polecany): ATS-Mini V4 + 1 kabelek** — schemat lutowania HD (`Pin 19 = IO11`), KiCad 10 `0/0 ERC`, Wariant A (gniazdo 3,5 mm) vs Wariant B (`SI4732 Pin 1 LOUT`), antena ferrytowa SMA 225 kHz, obsługa LCD/enkodera, komendy CLI i wymagany do zegara lokalny patch SSB w NVS. |
| [**`doc/START.md`**](START.md) | **Poradnik „Start w 10 minut” (ATS-Mini V4 na czele + alternatywa DIY XIAO)** — najszybsze uruchomienie na ATS-Mini V4 (Część I) oraz kompletna instrukcja budowy stacjonarnych płytek Rev 2.2 w JLCPCB z 1PPS/NMEA (Część II). |
| [**`ESP32/hardware/README.md`**](../ESP32/hardware/README.md) | **Dokumentacja sprzętu (ATS-Mini V4 Mod + płytki DIY Rev 2.2 JLCPCB)** — modyfikacja 1-przewodowa ATS-Mini V4 (`ats_mini/`), schematy KiCad 10 (`0/0 ERC`), podglądy 2-warstwowych PCB `HEAD`/`MAIN`, zweryfikowany BOM (LCSC + sklepy PL), pinout i automatyczna weryfikacja `verify_hardware.py`. |
| [**`ESP32/firmware/README.md`**](../ESP32/firmware/README.md) | **Firmware ESP-IDF 5.5.3 (`ats_mini_esp32s3` & `seeed_xiao_esp32s3`)** — oba środowiska PlatformIO, wgrywanie (Web Flasher, `flash.ps1`/`flash.sh`), scalanie obrazu `merge_bin.py`, rozkład pinów GPIO dla obu płytek, komendy CLI (`RADIO`, `BFO`, `VOL`, `SPK`, `PATCH`, `WIFI`) i diagnostyka `ATS`/`STS`/`FRM`/`EVT`/`NET`. |
| [**`ESP32/README.md`**](../ESP32/README.md) | **Dokumentacja techniczna DSP i narzędzi hosta** — architektura `core/` i `app/`, narzędzie CLI `eczas-host` (`synth`, `decode`, `selftest`, `board`), kalibracja opóźnień `1PPS` i testy CI. |
| [**`ESP32/NOTES.md`**](../ESP32/NOTES.md) | **Notatki inżynierskie** — dziennik decyzji projektowych, pomiarów demodulatora oraz uwag implementacyjnych. |

## Struktura repozytorium

| Katalog | Zawartość |
| --- | --- |
| `doc/` | Poradniki użytkownika po polsku (`ATS_MINI.md`, `START.md`, `README.md`) oraz oficjalne specyfikacje PDF (`doc/spec/`). |
| `ESP32/hardware/ats_mini/` | **⭐ Główny projekt sprzętowy:** generator i schemat KiCad 10 modyfikacji **ATS-Mini V4** (`ats_mini_eczas_mod.kicad_sch`, `0/0 ERC`, PDF/SVG) oraz render lutowania HD `2400×1500` (`ats_mini_v4_wiring_render.png`). |
| `ESP32/hardware/head/`, `main/` | Alternatywny projekt DIY (Rev 2.2, KiCad 10 `0/0 ERC`, `0/0 DRC`) i gotowe pakiety JLCPCB PCBA dla **Seeed Studio XIAO ESP32-S3**. |
| `ESP32/firmware/` | Firmware ESP-IDF 5.5.3 dla **`[env:ats_mini_esp32s3]`** (cel główny) oraz **`[env:seeed_xiao_esp32s3]`** (cel DIY). |
| `ESP32/core/`, `ESP32/app/` | Przenośny silnik DSP i dekoder ramki czasu PCSK-225 w czystym C (CRC-8, RS(15,9), scrambling, demodulator strumieniowy; maszyna stanów FIX, 2 h holdover, sekundy przestępne, 1PPS, NMEA `$GPRMC`, logi `STS`/`FRM`/`EVT`) — wspólny dla obu płytek i testów hosta, bez zależności od ESP-IDF/FreeRTOS. |
| `ESP32/host/` | Syntezator sygnału 225 kHz, obsługa WAV, symulowany HAL i narzędzie CLI `eczas-host` (`synth`, `decode`, `selftest`, `board`). |
| `ESP32/tests/` | Testy CTest (kodek, RS, CRC, demodulator, aplikacja, `am_radio_dsp`, `net_proto`, `ats_mini` / `si4732_proto`, `usb_mode_proto`, matematyka HAL i testy integracyjne PTY). |
| `ESP32/tools/` | Pełne testy hosta (`ci_host.sh`) oraz pobieranie referencyjnych nagrań radiowych 225 kHz (`fetch_samples.sh`). |
| `site/` | **Web Flasher (1 klik, ATS-Mini V4 domyślnie, PL / EN / 中文)** + Monitor na żywo + klient-side uploader lokalnego patcha SSB do NVS + symulator LCD (GitHub Pages). |
| `tools/` | Skrypty wgrywania CLI (`flash.ps1`, `flash.sh` — domyślnie `ats-mini`, opcjonalnie `-Board xiao` / `--board xiao`), skrypt zegara Windows `windows-ntp-usb.cmd` oraz testy parsera WWW (`test_web_parser.mjs`). |

## Dla programistów (budowanie i testy lokalne)

```sh
# Testy hosta C11 (Clang -Werror, GCC Release + ASan/UBSan, CTest, selftest --quick)
./ESP32/tools/fetch_samples.sh   # opcjonalnie: testy na realnych nagraniach 225 kHz
./ESP32/tools/ci_host.sh

# Firmware (PlatformIO / ESP-IDF 5.5.3) — ATS-Mini V4 i XIAO ESP32-S3
cd ESP32/firmware
pio run -e ats_mini_esp32s3
python3 scripts/merge_bin.py --build-dir .pio/build/ats_mini_esp32s3 \
  --output .pio/build/ats_mini_esp32s3/eczas-ats-mini-v4-merged.bin
pio run -e seeed_xiao_esp32s3
python3 scripts/merge_bin.py --build-dir .pio/build/seeed_xiao_esp32s3 \
  --output .pio/build/seeed_xiao_esp32s3/eczas-xiao-esp32s3-merged.bin
cd ../..

# Sprzęt (KiCad 10 ERC/DRC, JLCPCB, piny) oraz strona WWW (parser, i18n PL/EN/ZH, symulator)
python3 ESP32/hardware/verify_hardware.py
node --test tools/test_web_parser.mjs site/test_ats_sim.mjs
```

| Workflow GitHub Actions | Zadanie |
| --- | --- |
| [`ci.yml`](../.github/workflows/ci.yml) | Przy każdym push/PR: `host-ci` (`shellcheck`, `cppcheck`, testy JS, Clang `-Werror`, GCC Release + ASan/UBSan, CTest, `selftest --quick`), build **obu** środowisk ESP32-S3 + `merge_bin.py`, parytet pikseli C-vs-JS symulatora oraz `hardware-check` (`verify_hardware.py`). |
| [`pages.yml`](../.github/workflows/pages.yml) | Buduje oba obrazy firmware, generuje `manifest-ats-mini.json` i `manifest.json` i publikuje Web Flasher + Monitor + symulator na **GitHub Pages**. |
| [`release.yml`](../.github/workflows/release.yml) | Na tag `v*`: weryfikacja sprzętu, oba firmware (`eczas-ats-mini-v4-merged.bin`, `eczas-xiao-esp32s3-merged.bin`), schematy ATS-Mini V4, pakiety JLCPCB PCBA (`HEAD`/`MAIN`) i `SHA256SUMS.txt` w **GitHub Releases**. |

## Oficjalne specyfikacje referencyjne (`doc/spec/`)

Wszystkie 4 oryginalne dokumenty PDF opisujące protokół PCSK-225 oraz referencyjny moduł odbiorczy zostały uporządkowane w katalogu [`doc/spec/`](spec/):

### Wersja polska
- [**`e-CzasPL-Opis-ramki-czasu-e-Czas-Radio.pdf`**](spec/e-CzasPL-Opis-ramki-czasu-e-Czas-Radio.pdf) — oficjalny opis struktury 12-bajtowej ramki czasu PCSK-225 (225 kHz), kodowania korekcyjnego, scramblingu, pól czasu UTC/CET/CEST i sekund przestępnych.
- [**`e-CzasPL-Opis-projektu-przykladowego-modulu-odbiorczego-e-Czas-Radio.pdf`**](spec/e-CzasPL-Opis-projektu-przykladowego-modulu-odbiorczego-e-Czas-Radio.pdf) — opis referencyjnego modułu odbiorczego e-Czas Radio (parametry modulacji fazowej na fali 225 kHz, wyjścia 1PPS/NMEA i wymagania odbiornika).

### English version
- [**`PCSK-225 - Distribution of official time on long waves.pdf`**](spec/PCSK-225%20-%20Distribution%20of%20official%20time%20on%20long%20waves.pdf) — angielskojęzyczna specyfikacja struktury ramki czasu, transmisji fazowej na nośnej 225 kHz Programu Pierwszego Polskiego Radia i znaczenia poszczególnych pól danych.
- [**`Simple Time Receiver for PCSK-225.pdf`**](spec/Simple%20Time%20Receiver%20for%20PCSK-225.pdf) — angielskojęzyczna dokumentacja przykładowego prostego odbiornika sygnału czasu PCSK-225.

### Pomiary jakości sygnału (artykuł naukowy)
- [**`Evaluation_of_the_e-Czas_Radio_Time_Dissemination_Service_Quality_Based_on_Real_Measurements.pdf`**](spec/Evaluation_of_the_e-Czas_Radio_Time_Dissemination_Service_Quality_Based_on_Real_Measurements.pdf) — J. Sadowski, P. Rajchowski, P. Skokowski, J. Stefański, *„Evaluation of the ‘e-Czas Radio’ Time Dissemination Service Quality Based on Real Measurements”*, IEEE Access, vol. 14, pp. 101429–101444, 2026, doi: [10.1109/ACCESS.2026.3710428](https://doi.org/10.1109/ACCESS.2026.3710428). Licencja [CC BY-NC-ND 4.0](https://creativecommons.org/licenses/by-nc-nd/4.0/) — plik dołączony bez zmian. Pomiary trzema odbiornikami (28, 152 i 262 km od Solca Kujawskiego, VI 2025 – III 2026), w skrócie:
  - po korekcie dryfu nadajnika 90% pomiarów momentu odbioru ramki mieści się w ±100 µs (deklaracja GUM: ±10 ms);
  - **dryf nadajnika:** ramki wychodziły ok. 3,8 ms za wcześnie (VII 2025), a ok. 8,1 ms za późno (III 2026) — ok. 1 ms na 21,5 dnia; odbiornik bez zewnętrznego wzorca (GPS 1PPS) nie może tego skorygować;
  - ramki czasu nadawane są nieregularnie, **co najmniej jedna na minutę** (pozostałe sloty 3 s służą też innym transmisjom);
  - straty ramek: ≤ 0,1% średnio, do 5% podczas burzy; w nocy powyżej ~250 km rozrzut rośnie przez falę przestrzenną.

## Licencja

Kod, firmware, strona WWW i projekty sprzętowe są udostępnione na licencji **MIT** — © 2024 e-CzasPL (oryginalny projekt referencyjny GUM), © 2026 cino893 (ten projekt). Pełny tekst: [`LICENSE`](../LICENSE). Dokumenty w [`doc/spec/`](spec/) zachowują prawa i licencje swoich autorów (specyfikacje GUM; artykuł IEEE Access — CC BY-NC-ND 4.0, dołączony bez zmian). Patch SSB `patch_full.h` (pu2clr/SI4735) oraz ewentualne eksperymentalne patche społecznościowe nie są częścią repozytorium — firmware przyjmuje wyłącznie plik, który użytkownik wgrywa sam.

## English summary

Open-source **PCSK-225** (225 kHz, Solec Kujawski, Poland) long-wave official time & **Polskie Radio Program I (Jedynka) AM** receiver for **ESP32-S3** (PCSK-225 is the GUM designation of the official time signal; e-CzasPL is the GUM project and e-Czas Radio its radio service).

- **Primary, hardware-verified path: [ATS-Mini V4](ATS_MINI.md)** (`ESP32-S3` + `SI4732-A10` + 320×170 LCD + encoder + battery). Jedynka 225 kHz AM works right after flashing; a single `1 kΩ` resistor from `SI4732` Pin 1 (`LOUT`) to `ESP32-S3` Pin 19 (`IO11`, Variant B) plus the user-supplied SSB patch (`patch_full.h`, uploaded to NVS in the browser — no proprietary blobs in the repo) turn it into a PCSK-225 atomic clock.
- **First start:** ferrite antenna on SMA, broadside to Solec Kujawski → keep `Internal speaker: OFF` (the speaker amplifier disturbs 225 kHz) → `Menu Projektu → Auto-strojenie ant.` → wait for green `SYNCHR.` → plug in USB: in `NTP Clock` mode the radio is a driverless network adapter `192.168.7.1` serving NTP Stratum 1 (Windows: [`tools/windows-ntp-usb.cmd`](../tools/windows-ntp-usb.cmd) or `timedate.cpl`; Linux: `server 192.168.7.1 iburst` in `chrony`).
- **3 TinyUSB modes:** `Monitor` (CDC-ACM `303A:4001`), `NTP Clock` (USB-NCM `303A:4002`, `192.168.7.1`, no gateway / DNS), opt-in `Custom` (`303A:4003`: NTP + UAC1 16 kHz microphone + NMEA COM port; the ESP32-S3 has 4 IN endpoints, so not all three at once).
- **Theoretical, not yet hardware-tested:** custom two-board DIY receiver **Seeed Studio XIAO ESP32-S3 Rev 2.2** (`HEAD` + `MAIN`, KiCad 10 / JLCPCB PCBA, 1PPS + NMEA) — [`START.md`](START.md), [`ESP32/hardware/README.md`](../ESP32/hardware/README.md).
- **Web Flasher & Live Monitor (PL / EN / 中文):** <https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/> · **Technical DSP docs (English):** [`ESP32/README.md`](../ESP32/README.md)
