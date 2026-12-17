# Odbiornik czasu atomowego PCSK-225 (225 kHz) — ATS-Mini V4 & XIAO ESP32-S3

[![CI](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml/badge.svg)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml)
[![Web Flasher](https://img.shields.io/badge/Web%20Flasher-Wgraj%201%20klikiem-2563eb?logo=espressif&logoColor=white)](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/)
[![Latest Release](https://img.shields.io/github/v/release/cino893/odbiornik-czasu-polskiego-225khz-ats-mini?label=Wydanie&color=16a34a)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest)

> [!IMPORTANT]
> **✅ Przetestowane na prawdziwym ATS-Mini V4 (16 grudnia 2026).** Odbiornik na zdjęciach poniżej odebrał czas atomowy **PCSK-225** z Solca Kujawskiego (`FRM … OK_RS … 2026-12-16T20:20:09Z` → `EVT,FIX on`), wyświetla go na LCD i wystawia aktywne zdania NMEA (`$GPZDA` + `$GPRMC,…,A,…`) po USB.
> - **Zweryfikowane na sprzęcie:** moduł `ESP32-S3-N16R8`, panel LCD `ST7789` (autodetekcja, domyślny obrót `MADCTL 0xA0`), `SI4732-A10` z patchem SSB w NVS (`patch=1`), modyfikacja **Wariant B (⭐ zalecany: sam rezystor `1 kΩ` z `SI4732` Pin 1 `LOUT` do `IO11`)**, próbkowanie `ADC2` 8 kS/s bez zgubionych ramek, odbiór 225 kHz na ferrytowej cewce DCF77 (`CNR 11–20 dB`), tryby TinyUSB `Monitor` (`303A:4001`) i `Zegar NTP` (USB-NCM `303A:4002`, `192.168.7.1` — `UsbNcm` + `w32tm` Stratum 1 z `FIX` na Windows 11 ARM64), wejście w bootloader komendą `BOOTLOADER`, `WIFI ON` → `WIFI OFF`.
> - **Jeszcze nie testowane na sprzęcie:** tryb USB `Zegar NTP` na Linux (`cdc_ncm` + `chrony`) i macOS, panele `ST7789-HG` / `GC9307`, **Wariant A** (gniazdo 3,5 mm) oraz płytka XIAO ESP32-S3 Rev 2.2 — dla nich są na razie testy hosta, CI i symulator. **Zweryfikowane 16.12.2026:** `Zegar NTP` (USB-NCM `303A:4002`, `192.168.7.1`) na Windows 11 ARM64 — `UsbNcm` bez sterowników, `ping` 0% strat, `w32tm` Stratum 1 z opóźnieniem ~2 ms, internet laptopa bez zmian. **Zweryfikowane 17.12.2026:** 3. tryb USB `Własny` (`303A:4003`) w zestawach `NTP + Radio` (`UsbNcm` + mikrofon UAC1), `Radio + NMEA` i `NTP + NMEA` na Windows 11 ARM64 — bez wykrzykników, `adc_ovf=0`, `adc_miss=0`.

> [!WARNING]
> **Do odbioru czasu PCSK-225 zostaw `Głośnik wewnętrzny: WYŁ`** (od v3.1 to ustawienie domyślne; w menu `[ ] Głośnik wewnętrzny`, komenda USB `SPK OFF`). Wbudowany wzmacniacz głośnika podnosi szum przy 225 kHz i potrafi zerwać synchronizację dekodera. Przy wyłączonym głośniku firmware ustawia stały poziom `RX_VOLUME = 58/63`, czyli optymalny poziom sygnału na `IO11`. Kto chce posłuchać Jedynki przez głośnik, włącza `Głośnik wewnętrzny: WŁ` w menu — wtedy głośność reguluje się normalnie, ale dekodowanie czasu jest znacznie słabsze.

![Zsynchronizowany zegar atomowy PCSK-225 na fizycznym ATS-Mini V4: ekran SYNCHR. 21:26:51, Środa 16.12.2026 CET, CNR +14.7 dB, antena ferrytowa z zegarka DCF77 na SMA](doc/images/20261216_212651.jpg)

*Przetestowane: fizyczny ATS-Mini V4 zsynchronizował czas atomowy PCSK-225 na antenie ferrytowej z zegarka DCF77 — `SYNCHR.`, `21:26:51`, `Środa 16.12.2026 CET`, `CNR +14,7 dB`, `Poziom ADC stały (58) | Głośnik: WYŁ`. Nazwa pliku zdjęcia to znacznik czasu aparatu (`20261216_212651`) — zgadza się z zegarem na LCD co do sekundy.*

| Rewers płytki ATS-Mini V4 (przed lutowaniem) | Po przylutowaniu Wariantu B (⭐ zalecany): rezystor `1 kΩ` z `SI4732-A10` Pin 1 (`LOUT`) do `ESP32-S3` Pin 19 (`IO11`) |
| :---: | :---: |
| ![Rewers płytki ATS-Mini V4 przed lutowaniem: moduł ESP32-S3-N16R8 i układ SI4732-A10](doc/images/ats_mini_v4_pcb_back.jpg) | ![Płytka ATS-Mini V4 z przylutowanym rezystorem 1 kΩ między SI4732 a IO11 modułu ESP32-S3-N16R8](doc/images/ats_mini_v4_1k_mod_pcb.jpg) |

Otwarty odbiornik i dekoder DSP **czasu atomowego PCSK-225 (PM)** oraz **Polskiego Radia Program I (Jedynka, AM 225 kHz, Solec Kujawski)** dla mikrokontrolerów **ESP32-S3** — obsługujący **dwie ścieżki sprzętowe**:

1. **⭐ Ścieżka główna (polecana, najprostsza): kieszonkowe radio [ATS-Mini V4](doc/ATS_MINI.md)** (`ESP32-S3-WROOM-1` + `SI4732-A10` + ekran LCD `320×170` + enkoder + akumulator) — **Polskie Radio Jedynka 225 kHz AM działa od razu po 1 kliknięciu**, a po dolutowaniu **1 przewodu do Pin 19 (`IO11`)** radio staje się kieszonkowym zegarem atomowym PCSK-225!
2. **Ścieżka DIY / stacjonarna (1PPS + NMEA): własna dwupłytkowa konstrukcja Rev 2.2 ([`HEAD` + `MAIN`](doc/START.md))** na **Seeed Studio XIAO ESP32-S3** (gotowe PCBA JLCPCB, sprzętowy 1PPS 100 ms, NMEA `$GPRMC`, wyjście audio `J6`, jednoczesny odbiór Zegar + Jedynka AM, opcjonalny serwer Wi-Fi / `/radio.wav` / NTP Stratum 1).

> [!NOTE]
> **PCSK-225** to oznaczenie sygnału czasu urzędowego (fazowa modulacja nośnej 225 kHz Programu I Polskiego Radia z Solca Kujawskiego), którego używa Główny Urząd Miar w dokumentacji technicznej. **e-CzasPL** to nazwa całego projektu GUM, a **e-Czas Radio** — usługi radiowej w jego ramach.

---

## ⭐ Główna metoda (polecana): ATS-Mini V4 + 1 kabelek

- **Wgraj firmware 1 kliknięciem (ATS-Mini V4 wybrana domyślnie!):**
  **<https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/>** *(Chrome / Edge / Opera / Brave — zero instalacji!)*
- **🖥️ Interaktywny symulator ekranu i enkodera ATS-Mini V4 (piksel w piksel z firmware, bez sprzętu):** <https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html>
- **Pełny przewodnik modyfikacji krok po kroku (⭐ zalecany Wariant B — sam rezystor `1 kΩ` z SI4732 Pin 1 do IO11, alternatywny Wariant A z gniazda 3,5 mm, antena SMA 225 kHz, obsługa enkodera, lokalny patch SSB):**
  👉 **[`doc/ATS_MINI.md`](doc/ATS_MINI.md)** · **[Schemat KiCad 10 PDF (0/0 ERC)](ESP32/hardware/ats_mini/ats_mini_eczas_mod.pdf)**
- **Wgrywanie z terminala (domyślnie ATS-Mini V4):** `.\tools\flash.ps1` (Windows) lub `./tools/flash.sh` (Linux/macOS)

![Schemat podłączenia modyfikacji PCSK-225 na ATS-Mini V4 (Pin 19 = IO11)](ESP32/hardware/ats_mini/ats_mini_v4_wiring_render.png)

### 🚀 Pierwsze uruchomienie krok po kroku (po złożeniu)

1. **Antena:** wkręć antenę ferrytową 225 kHz (np. cewkę z zegarka DCF77) w złącze SMA i połóż pręt **prostopadle (bokiem) do kierunku na Solec Kujawski**, z dala od monitora i zasilaczy impulsowych.
2. **Włącz radio** suwakiem z boku i upewnij się, że **`Głośnik wewnętrzny` jest wyłączony (`WYŁ`)** — to ustawienie domyślne; wbudowany wzmacniacz głośnika zakłóca odbiór fal długich 225 kHz.
3. **Auto-strojenie anteny:** przytrzymaj pokrętło, żeby otworzyć **`Menu Projektu`** → wybierz **`Auto-strojenie ant.`** → kliknij raz. Układ `SI4732` przeskanuje rezonans anteny i dobierze najlepsze strojenie (`ANTCAP`; dla cewki DCF77 zwykle wygrywa `AUTO`).
4. **Zegar:** wróć na ekran **`Zegar Atomowy`** (krótkie kliknięcie przełącza ekrany robocze, w tym **`Strojenie Anteny`**). Patrz na **`CNR`** z dekodera — dobry odbiór to `+12…+20 dB`. Wskaźnik `SNR` samego układu `SI4732` w trybie SSB naturalnie pokazuje `0–2 dB` nawet przy bardzo czystym sygnale i **nie** oznacza źle dostrojonej anteny. Po kilkudziesięciu sekundach status zmieni się na zielone **`SYNCHR.`** z dokładnym czasem urzędowym.
5. **Komputer:** podłącz kabel USB (z transmisją danych) — w trybie **`Zegar NTP`** (ustawia się sam po wgraniu patcha SSB) radio pojawi się w Windows 10/11 bez sterowników jako karta sieciowa `192.168.7.1`: panel `http://192.168.7.1/` i serwer NTP Stratum 1 dla zegara Windows (niżej: [skrypt `windows-ntp-usb.cmd` albo kilka kliknięć w `timedate.cpl`](#-zegar-windows-z-radia-19216871)).

### Co dostajesz w firmware `ats_mini_esp32s3`?
- **Pełne sterowanie `SI4732-A10` (I2C):** **Polskie Radio Jedynka 225 kHz AM** i fale długie `LW 153–279 kHz` działają **od razu bez patcha**, natomiast **funkcja zegara atomowego PCSK-225 (`224 kHz USB SSB`) wymaga wgrania patcha SSB SI4732** z lokalnego pliku `patch_full.h` do pamięci NVS w zakładce **⚡ Wgrywanie** (**zero zastrzeżonych plików binarnych w repozytorium!**).
- **100% polski interfejs LCD `320×170` z pełnymi znakami diakrytycznymi (`ĄĆĘŁŃÓŚŹŻąćęłńóśźż`):** automatyczna detekcja sterowników **`ST7789`**, **`ST7789-HG`** i **`GC9307`** (`RDDID 0x04`), 4 ekrany projektowe (**`Zegar Atomowy`** z polskim dniem tygodnia i datą, **`PR Jedynka 225 kHz`** z S-meterem, **`Strojenie Anteny`** z paskiem `IO11 ADC %` i `CNR`, **`Menu Projektu`**) oraz dedykowana **`Zakładka PCSK-225`** z podglądem na żywo i graficznymi checkboxami `[✓]`/`[ ]`.
- **Sterowanie enkoderem (`IO1/IO2/IO21`) i przełączniki ON/OFF prosto na ekranie:** na ekranach roboczych krótkie kliknięcie przełącza ekran (`Zegar → PR Jedynka → Strojenie Anteny`), a długie przytrzymanie (`≥ 650 ms`) otwiera **`Menu Projektu`** i **`Zakładkę PCSK-225`**, gdzie włączysz/wyłączysz **`Serwer HTTP + Wi-Fi`** (panel WWW + `/radio.wav` + NTP Stratum 1, domyślnie WYŁ), **`Wycinanie szumów (DNR)`** (domyślnie WYŁ) oraz **`Głośnik wewnętrzny`** (domyślnie WYŁ), a selektorem **`Tryb USB`** wybierzesz jeden z 3 trybów Plug & Play (niżej; checkboxy trybu `Własny` pojawiają się w menu dopiero po jego wybraniu); **`Tryb wgrywania (BOOT)`** w `Menu Projektu` przełącza radio prosto w bootloader ROM; **`Auto-strojenie ant.`** jednym kliknięciem skanuje kondensator dostrojczy `ANTCAP` `SI4732` (`1..6143`), porównuje z `AUTO` i zapisuje lepsze ustawienie w NVS (kolejny klik przy ręcznym `ANTCAP` = powrót do `AUTO`; z USB: `ANT TUNE`, `ANTCAP AUTO|<0..6143>`); każde ustawienie w menu (także `WYŁ`/`WŁ`, `Tryb pracy`, liczby, `Obrót ekranu`, `Enkoder`) edytujesz tak samo: **klik → obrót (podgląd, nic się jeszcze nie zmienia) → klik zatwierdza**, a długie przytrzymanie anuluje edycję (poza edycją wraca krok wstecz); pozycje-akcje działają jednym kliknięciem.
- **Próbkowanie `8 kS/s` na `Pin 19 = IO11 (ADC2_CH0)`** (timer GPTimer + potokowy odczyt kontrolera RTC `SENS`: ISR trwa ok. `3,4 µs` zamiast `44 µs` w `adc_oneshot_read_isr`, bufor 64 ramek po 10 ms pokrywa szczyty dekodowania ramki, a procesor pracuje z `240 MHz`) zasilające ten sam silnik fazowy `eczas_core` (z automatycznym bezpiecznym wstrzymywaniem `ADC2` po włączeniu opcjonalnego `WIFI ON` i wznawianiem po `WIFI OFF`).
- **Automatyczne 3-minutowe okno nasłuchu czasu przed pełną godziną (`xx:57:00 – xx:00:00`):** gdy włączysz **`Serwer HTTP + Wi-Fi`**, ATS-Mini V4 co godzinę o `xx:57:00` sam wstrzymuje Wi-Fi i serwer HTTP/NTP, nasłuchuje na `IO11` świeżej ramki atomowej **PCSK-225** (na LCD **`NASŁUCH CZASU`** + odliczanie `Wi-Fi za 2:45`) i automatycznie wznawia Wi-Fi zaraz po zdekodowaniu zweryfikowanej ramki (CRC OK) lub najpóźniej o `xx:00:00` — dzięki temu **NTP Stratum 1 pozostaje stale zsynchronizowany**, a Wi-Fi nigdy nie znika na dłużej niż 3 minuty. Szczegóły: [doc/ATS_MINI.md, punkt 4c](doc/ATS_MINI.md).
- **3 tryby USB Plug & Play (TinyUSB, bez sterowników na Windows 10/11, Linux i macOS):** `Monitor` (domyślny po świeżym wgraniu, CDC-ACM `303A:4001` — Web Monitor, CLI, patch SSB, audio `AUD`), **`Zegar NTP`** (USB-NCM `303A:4002`, sam włącza się po wgraniu patcha SSB) — radio staje się kartą sieciową po kablu USB z adresem **`192.168.7.1`**: serwer **NTP Stratum 1** dla wbudowanego Windows Time (`w32time`) / `chrony` oraz panel `http://192.168.7.1/`, przy **wyłączonym Wi-Fi** (zero zakłóceń 225 kHz) — oraz opcjonalny **`Własny`** (`303A:4003`, domyślnie nieużywany): zestaw z checkboxów `NTP + WWW`, `Radio (Audio)` (mikrofon USB UAC1 16 kHz) i `Czas (NMEA)` (port COM `$GPZDA` + `$GPRMC`). Szczegóły niżej.
- **Patch SSB SI4732 (wymagany do zegara — bezpośrednio w zakładce ⚡ Wgrywanie):** bez tego patcha funkcja zegara PCSK-225 nie działa. Pobierz plik [`patch_full.h`](https://raw.githubusercontent.com/pu2clr/SI4735/700ca41a033bb93f5f9c4cca68d2746d627c8e8a/src/patch_full.h) (`Ctrl+S`), kliknij **„Połącz przez USB”** w sekcji **Patch SSB SI4732** i upuść plik. Po zapisie w NVS radio **samo przełącza się z `Monitor` w Plug & Play `Zegar NTP`** (USB-NCM `192.168.7.1`) — Web Serial nie jest już potrzebny.
- **Nazwa urządzenia w sieci `eczas-ats-mini-serwer`:** nazwa hosta DHCP (opcja 12, ustawiana przez `esp_netif_set_hostname()` przed startem DHCP, więc router od razu pokazuje ją na liście klientów) i jednocześnie domyślna nazwa sieci własnego punktu dostępowego (`AP: eczas-ats-mini-serwer  192.168.4.1`); widoczna też w panelu WWW i w `/api/status` (`"hostname"`).

---

## 🔌 Tryby USB Plug & Play (Windows + Linux + macOS)

Oba firmware (ATS-Mini V4 **i** XIAO ESP32-S3) korzystają z **USB-OTG (TinyUSB 0.21)** i mają **trzy** tryby USB (zapis w NVS, restart USB z nowym PID):

| Tryb (`USB MODE …`) | VID:PID | Klasa USB | Do czego |
| --- | --- | --- | --- |
| **Monitor** (`MONITOR`, **domyślny po świeżym wgraniu**) | `303A:4001` | CDC-ACM (`usbser.sys` / `cdc_acm`) | [Web Monitor](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/), CLI, telemetria, wgrywanie patcha SSB, strumień `AUD` |
| **Zegar NTP** (`NTP`, alias `TIME`; **sam włącza się po wgraniu patcha SSB**) | `303A:4002` | **CDC-NCM** — karta sieciowa po kablu USB (`UsbNcm.sys` w Windows 10/11 także ARM64, `cdc_ncm` w Linux, macOS) | **`192.168.7.1`**: NTP Stratum 1 (`UDP:123`) + panel WWW (`http://192.168.7.1/`, `/api/status`) |
| **Własny** (`CUSTOM`, opcjonalny — domyślnie nieużywany) | `303A:4003` | Composite (IAD) z wybranych funkcji, serial `<MAC>K<maska>` | `NTP + WWW` (USB-NCM `192.168.7.1`), `Radio (Audio)` (mikrofon UAC1 16 kHz / 16 bit mono: PCSK-225 z wyciętym gwizdem nośnej 988,7 Hz albo czyste AM Jedynki), `Czas (NMEA)` (port COM: `$GPZDA` + `$GPRMC` co 1 s) |

> Do wgrania patcha SSB przez Web Serial albo do pracy z CLI zawsze możesz wrócić do **`Monitor`**: `Menu Projektu → Tryb USB → Monitor`, przycisk **„Tryb Monitor”** na `http://192.168.7.1/`, albo przytrzymaj pokrętło przy włączaniu zasilania.

#### Tryb `Własny` (3. tryb, checkboxy w menu)

- Dopóki `Tryb USB` to `Monitor` albo `Zegar NTP`, **menu jest krótkie jak dotąd** (15 pozycji). Dopiero po wybraniu **`Tryb USB: Własny`** tuż pod nim pojawiają się 3 wiersze: **`USB: NTP + WWW`**, **`USB: Radio (Audio)`**, **`USB: Czas (NMEA)`** — edytowane tym samym modelem dwuklikowym (klik → obrót `WYŁ ↔ WŁ` → klik zapisuje maskę w NVS `eczas_usb/custom_mask` i restartuje USB; długie przytrzymanie anuluje). Domyślna maska: `NTP + Radio`.
- **Limit sprzętowy ESP32-S3:** kontroler USB-OTG FS ma oprócz EP0 tylko **4 endpointy IN** (4 FIFO nadawcze, razem 1 KB FIFO). `NTP` (NCM) zajmuje 2, `Radio` (UAC1) 1, `NMEA` (CDC) 2 — dlatego **`NTP + Radio + NMEA` naraz się nie mieści**: włączenie `NMEA` przy `NTP + Radio` wyłącza `NTP` (i odwrotnie). Radio nie może też zostać samo (bez `NTP` ani `NMEA` nie byłoby jak przełączyć trybu z komputera), więc nie da się wyłączyć ostatniej z tych dwóch funkcji. Działające zestawy: `NTP`, `NTP + Radio`, `NMEA`, `NTP + NMEA`, `Radio + NMEA` — wszystkie sprawdzone na Windows 11 ARM64 (`UsbNcm Host Device`, `Mikrofon (PCSK-225 Radio 16 kHz)`, `Urządzenie szeregowe USB (COMx)`, bez wykrzykników).
- Każda maska ma własny numer seryjny USB (`<MAC>K3`, `<MAC>K6`…), więc Windows nie myli sterowników po zmianie checkboxów; NCM ma zawsze `bFirstInterface = 0` i deskryptor MS OS 2.0 `WINNCM`.
- CLI: `USB MODE CUSTOM`, `USB CUSTOM NTP AUDIO` / `USB CUSTOM NMEA+RADIO` / `USB CUSTOM MASK 1|3|4|5|6`, `USB STATUS` (pokazuje `mask=`). HTTP: `POST /api/usb?mode=custom&mask=ntp,audio`. W trybie z `NMEA` komendy działają też na porcie NMEA (odpowiedzi to linie bez `$`).

#### 🕒 Zegar Windows z radia (`192.168.7.1`)

- **Najprościej — skrypt na dwuklik:** pobierz [`tools/windows-ntp-usb.cmd`](tools/windows-ntp-usb.cmd) (także ze strony: [Web Flasher → Zegar Windows](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/tools/windows-ntp-usb.cmd)) i kliknij dwa razy. Skrypt sam poprosi o uprawnienia Administratora (okno UAC) i pokaże menu: `[1]` ustaw zegar Windows na ATS-Mini V4 i zsynchronizuj teraz, `[2]` sprawdź połączenie i różnicę czasu (`ping` + `w32tm /stripchart`), `[3]` otwórz panel WWW, `[4]` przywróć `time.windows.com`, `[0]` zakończ. Z wiersza poleceń: `windows-ntp-usb.cmd set|check|panel|reset`.
- **Bez skryptu (same kliknięcia):** *Panel sterowania → Zegar i region → Data i godzina* (`timedate.cpl`) → zakładka **„Czas z Internetu”** → **„Zmień ustawienia…”** → wpisz `192.168.7.1` → **„Aktualizuj teraz”** → **OK**.
- **Ręcznie (CMD jako administrator):**

```bat
w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update
w32tm /resync /force
w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3
rem powrót: w32tm /config /manualpeerlist:"time.windows.com,0x9" /syncfromflags:manual /reliable:no /update
```

Panel: **`http://192.168.7.1/`** (zegar, `CNR`, `RSSI`, status `NTP Stratum 1`, przełączniki `Monitor` / `Zegar NTP` / `Własny` (z checkboxami) / `BOOTLOADER`, `Wi-Fi` oraz tryb odbiornika `PCSK-225` / `Jedynka AM`).

**Linux (`chrony`):** `echo 'server 192.168.7.1 iburst' | sudo tee /etc/chrony/conf.d/eczas.conf && sudo systemctl restart chrony && chronyc sources -v`.

- **Wi-Fi zostaje WYŁĄCZONE:** `ADC2` 8 kS/s pracuje bez przerwy (`ovf=0`, `adc_miss=0`). DHCP radia daje komputerowi `192.168.7.2…9/24` **bez bramy domyślnej i bez DNS** (`gw=0.0.0.0`, opcja router wyłączona, `CONFIG_LWIP_DHCPS_ADD_DNS=n`) — internet laptopa dalej idzie przez jego własne Wi-Fi / Ethernet.
- **`WIFI ON` w trybie Zegar NTP:** oba interfejsy działają jednocześnie (HTTP/NTP słuchają na `INADDR_ANY`); `WIFI OFF` nie zatrzymuje serwerów, dopóki działa USB-NCM. Wi-Fi przełączysz też z panelu (`POST /api/wifi?on=1|0`).
- **Powrót do Monitor (zawsze możliwy):** przycisk **Monitor** na `http://192.168.7.1/` lub `curl -X POST "http://192.168.7.1/api/usb?mode=monitor"`, `USB MODE MONITOR` na porcie NMEA trybu `Własny`, menu LCD (`Tryb USB`), pokrętło wciśnięte przy włączaniu (ATS-Mini) / `BOOT` trzymany 3 s (XIAO). Wgrywanie: `POST /api/usb?mode=boot`, komenda `BOOTLOADER` lub `Tryb wgrywania (BOOT)` w `MENU PROJEKTU` (ROM `303A:1001`).
- **Po wgraniu patcha SSB** w trybie Monitor radio samo przełącza się w `Zegar NTP`.
- **XIAO ESP32-S3:** w trybie `Zegar NTP` też jest USB-NCM `192.168.7.1`, a fizyczny `UART1` (D6/D7) dalej wysyła NMEA + 1PPS.

---

## Ścieżka DIY / stacjonarna: własne płytki Rev 2.2 (`HEAD` + `MAIN`) + Seeed Studio XIAO ESP32-S3

Jeśli potrzebujesz sprzętowego wyjścia **1PPS (100 ms)**, portu **NMEA `$GPRMC`**, jednoczesnego odbioru **Zegara 225 kHz + Polskiego Radia Jedynka AM** oraz **serwera Wi-Fi / `/radio.wav` / NTP Stratum 1** działającego równolegle z `ADC1` bez przerywania odbioru:

- **Pobierz gotowe paczki JLCPCB PCBA i oba obrazy firmware `.bin` (GitHub Releases):**
  **<https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest>**
- **Poradnik DIY „Start w 10 minut” (zakupy, JLCPCB, antena bez nawijania, strojenie, FAQ):**
  👉 **[`doc/START.md`](doc/START.md)**
- **Wgrywanie z terminala dla XIAO:** `.\tools\flash.ps1 -Board xiao` (Windows) lub `./tools/flash.sh --board xiao` (Linux/macOS)

| Płytka antenowa `HEAD` (`45 × 28 mm`) | Płytka główna `MAIN` (`94 × 56 mm`) |
| --- | --- |
| ![Płytka HEAD top](ESP32/hardware/head/eczas_head_top.png) | ![Płytka MAIN top](ESP32/hardware/main/eczas_main_top.png) |
| Antena ferrytowa `L1` (~1,5 mH) + obwód LC 225 kHz + wtórnik JFET `MMBFJ310` (**9 SMD JLCPCB**, strefa `NO GND` pod cewką) | Wzmacniacz RF `MCP6022` + mieszacz `74HC4053D` + szerokopasmowy filtr IF 15,6 kHz MFB + wyjście audio `J6` (`D2/GPIO3`) + LDO `+3.3VA` + 4 diody LED + **Seeed Studio XIAO ESP32-S3** (**50 SMD JLCPCB**) |

### Najważniejsze cechy architektury
- **Wspólny przenośny silnik DSP C11 (`core/` + `app/` + `am_radio_dsp` + `net_proto` + `si4732_proto` + `ats_mini_ui`):** dekoder koherentny i różnicowy, CRC-8, Reed-Solomon RS(15,9), 2-godzinny holdover, obsługa sekund przestępnych oraz 29 testów automatycznych CTest (w tym testy na prawdziwych nagraniach radiowych 225 kHz).
- **Jednoczesny odbiór Zegara 225 kHz + Polskiego Radia Jedynka AM na płytce XIAO Rev 2.2:** przełączany w locie (`MODE TIME` / `MODE RADIO`), z wyjściem analogowym `J6 AUDIO_OUT (D2/GPIO3)` i opcjonalnym strumieniem `AUD <base64>` (G.711 µ-law, domyślnie WYŁ) do Web Audio (DSP DNR i AI mowy domyślnie WYŁ).
- **Opcjonalny serwer Wi-Fi, Web Radio (`/radio.wav`) i NTP Stratum 1 (`UDP:123`) na rdzeniu Core 0:** **domyślnie WYŁĄCZONY przy każdym starcie** (moc **11 dBm**, Bluetooth wyłączony) dla maksymalnej ciszy RF na 225 kHz.
- **KiCad 10 z wynikiem `0/0 ERC` i `0/0 DRC`** na schemacie modyfikacji **ATS-Mini V4** oraz obu płytkach Rev 2.2 (`HEAD` + `MAIN`), weryfikowany automatycznie w CI skryptem [`ESP32/hardware/verify_hardware.py`](ESP32/hardware/verify_hardware.py).

---

## Struktura repozytorium

| Ścieżka | Zawartość |
| --- | --- |
| [`doc/`](doc/) | **Główny przewodnik [ATS-Mini V4](doc/ATS_MINI.md)**, poradnik DIY ([`doc/START.md`](doc/START.md)), spis dokumentacji ([`doc/README.md`](doc/README.md)) oraz 4 oficjalne specyfikacje PDF w [`doc/spec/`](doc/spec/). |
| [`site/`](site/) | Statyczna strona **GitHub Pages**: Web Flasher 1 kliknięciem (domyślnie **ATS-Mini V4** + przełącznik **XIAO ESP32-S3**) + Monitor na żywo (Web Serial), zegar atomowy PL/UTC, sterowanie ATS-Mini V4 + lokalny uploader patcha SSB oraz filtry Web Audio. |
| [`tools/`](tools/) | Skrypty 1-komendowego wgrywania firmware z terminala ([`flash.ps1`](tools/flash.ps1), [`flash.sh`](tools/flash.sh) — domyślnie `ats-mini`, z opcją `xiao`) oraz testy parsera webowego ([`test_web_parser.mjs`](tools/test_web_parser.mjs)). |
| [`ESP32/core/`](ESP32/core/) | Przenośna biblioteka DSP C11 (CRC-8, RS(15,9), scrambling, demodulator strumieniowy) — bez zależności od ESP-IDF/FreeRTOS. |
| [`ESP32/app/`](ESP32/app/) | Maszyna stanów FIX, zegar z 2 h holdoverem, sekundy przestępne, harmonogram 1PPS, NMEA `$GPRMC`, logi `STS`/`FRM`/`EVT` i sterowanie LED. |
| [`ESP32/host/`](ESP32/host/) | Syntezator sygnału 225 kHz, obsługa WAV, symulowany HAL i narzędzie CLI `eczas-host` (`synth`, `decode`, `selftest`, `board`). |
| [`ESP32/firmware/`](ESP32/firmware/) | Firmware ESP-IDF 5.5.3 dla **ATS-Mini V4 (`ats_mini_esp32s3`)** i **Seeed Studio XIAO ESP32-S3 (`seeed_xiao_esp32s3`)** ([`ESP32/firmware/README.md`](ESP32/firmware/README.md)) oraz skrypt scalający obraz pod adres `0x0` ([`merge_bin.py`](ESP32/firmware/scripts/merge_bin.py)). |
| [`ESP32/hardware/`](ESP32/hardware/) | Projekt modyfikacji **[ATS-Mini V4](ESP32/hardware/ats_mini/)** (KiCad 10 `0/0 ERC` + schemat HD PNG/SVG) oraz kompletny projekt DIY KiCad 10 **Rev 2.2** ([`ESP32/hardware/README.md`](ESP32/hardware/README.md): `head/`, `main/`, pakiety `jlcpcb/`, `verify_hardware.py`). |
| [`ESP32/tests/`](ESP32/tests/) | 29 testów CTest (kodek, RS, CRC, demodulator, aplikacja, `am_radio_dsp`, `net_proto`, `ats_mini` / `si4732_proto`, matematyka HAL i testy integracyjne PTY). |
| [`ESP32/tools/`](ESP32/tools/) | Skrypt pełnych testów hosta (`ci_host.sh`) oraz pobieranie referencyjnych nagrań radiowych 225 kHz (`fetch_samples.sh`). |

---

## Dla programistów (budowanie i testy lokalne)

### 1. Testy hosta C11 (Clang, GCC, ASan/UBSan, 29 CTests + selftest)
```sh
./ESP32/tools/fetch_samples.sh   # opcjonalnie: włącza testy na realnych nagraniach 225 kHz (demod_real_wav, S15)
./ESP32/tools/ci_host.sh         # pełna weryfikacja: Clang -Werror, GCC Release + ASan/UBSan, selftest --quick
```

### 2. Kompilacja firmware (PlatformIO / ESP-IDF 5.5.3) dla obu płytek
```sh
cd ESP32/firmware
# Główna płytka: ATS-Mini V4
pio run -e ats_mini_esp32s3
python3 scripts/merge_bin.py \
  --build-dir .pio/build/ats_mini_esp32s3 \
  --output .pio/build/ats_mini_esp32s3/eczas-ats-mini-v4-merged.bin

# Własna płytka DIY: Seeed Studio XIAO ESP32-S3 (Rev 2.2)
pio run -e seeed_xiao_esp32s3
python3 scripts/merge_bin.py \
  --build-dir .pio/build/seeed_xiao_esp32s3 \
  --output .pio/build/seeed_xiao_esp32s3/eczas-xiao-esp32s3-merged.bin
```

### 3. Weryfikacja sprzętu i parsera Web Monitora
```sh
python3 ESP32/hardware/verify_hardware.py   # ATS-Mini V4 mod + KiCad 10 HEAD/MAIN, JLCPCB i zgodność pinów
node --test tools/test_web_parser.mjs       # testy jednostkowe parsera STS/FRM/EVT/CFG/NET/AUD/ATS i manifestów
```

---

## CI/CD i automatyzacja (GitHub Actions)

| Workflow | Zadanie |
| --- | --- |
| [**`ci.yml`**](.github/workflows/ci.yml) | Równoległe zadania przy każdym push/PR: `host-ci` (`shellcheck`, `cppcheck`, JS + `test_web_parser.mjs`, Clang `-Werror`, GCC Release + ASan/UBSan, 29 CTests, `selftest --quick`), pełny build **obu** środowisk ESP32-S3 (`ats_mini_esp32s3` oraz `seeed_xiao_esp32s3` + `merge_bin.py`) oraz `hardware-check` (`verify_hardware.py`). |
| [**`pages.yml`**](.github/workflows/pages.yml) | Buduje oba obrazy firmware (`ats_mini_esp32s3` + `seeed_xiao_esp32s3`), generuje `manifest-ats-mini.json` i `manifest.json` oraz publikuje Web Flasher + Monitor na żywo na **GitHub Pages**. |
| [**`release.yml`**](.github/workflows/release.yml) | Na każdy tag `v*` weryfikuje sprzęt, buduje oba firmware (`eczas-ats-mini-v4-merged.bin` + `eczas-xiao-esp32s3-merged.bin`), dołącza schematy ATS-Mini V4 (`ats_mini_eczas_mod.pdf`, `ats_mini_v4_wiring_render.png`), pakiety JLCPCB PCBA (`HEAD`/`MAIN`) i `SHA256SUMS.txt` w **GitHub Releases**. |

---

## Dokumentacja i oficjalne specyfikacje

Pełny spis dokumentacji znajduje się w **[`doc/README.md`](doc/README.md)**, a wszystkie 4 oficjalne dokumenty PDF (GUM / PCSK-225, wersje PL i EN) oraz artykuł z pomiarami jakości sygnału (IEEE Access 2026) w katalogu **[`doc/spec/`](doc/spec/)**.

---

## Licencja

Kod, firmware, strona WWW i projekty sprzętowe są udostępnione na licencji **MIT** — © 2024 e-CzasPL (oryginalny projekt referencyjny GUM), © 2026 cino893 (ten projekt). Pełny tekst: [`LICENSE`](LICENSE). Dokumenty w [`doc/spec/`](doc/spec/) zachowują prawa i licencje swoich autorów (specyfikacje GUM; artykuł IEEE Access — CC BY-NC-ND 4.0, dołączony bez zmian). Patch SSB `patch_full.h` (pu2clr/SI4735) nie jest częścią repozytorium — pobierasz go sam.

---

## English summary

Open-source **PCSK-225** (225 kHz, Solec Kujawski, Poland) long-wave atomic time & **Polskie Radio Program I (Jedynka) AM** receiver for **ESP32-S3** (PCSK-225 is the GUM designation of the official time signal; e-CzasPL is the GUM project and e-Czas Radio its radio service), supporting two hardware paths:

1. **Primary / Recommended: Off-the-shelf [ATS-Mini V4](doc/ATS_MINI.md)** (`ESP32-S3-WROOM-1` + `SI4732-A10` + 320×170 auto-detected `ST7789`/`GC9307` parallel LCD + rotary encoder + battery) — plays **Polskie Radio Jedynka 225 kHz AM** out-of-the-box with zero soldering, and becomes a standalone **PCSK-225** atomic clock with a verified 1-wire audio mod to **Pin 19 = `IO11` (`ADC2_CH0`)** and the required client-side local SI4732 SSB patch (`patch_full.h` uploaded to NVS in the **⚡ Flash** tab; KiCad 10 `0/0 ERC` + HD wiring render; zero proprietary binary blobs committed).
2. **Secondary / DIY Stationary: Custom Rev 2.2 Two-Board PCB (`HEAD` + `MAIN`, JLCPCB PCBA)** on **Seeed Studio XIAO ESP32-S3** with hardware **1PPS**, **NMEA `$GPRMC`**, simultaneous clock + AM audio (`J6 AUDIO_OUT`), and opt-in Core 0 Wi-Fi / `/radio.wav` / Stratum-1 NTP server (OFF by default, 11 dBm).

- **1-Click Browser Web Flasher & Live Monitor (ATS-Mini V4 default, PL/EN):** <https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/>
- **Prebuilt Firmware & Hardware Packages:** <https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest>
- **First start after assembly (5 steps):** screw the 225 kHz ferrite antenna (e.g. a DCF77 clock coil) into the SMA jack, broadside to Solec Kujawski and away from monitors / switching PSUs → switch the radio on and keep **`Internal speaker: OFF`** (the default since v3.1; the speaker amplifier disturbs 225 kHz) → hold the encoder for **`Menu Projektu`** → **`Auto-strojenie ant.`** (one click, SI4732 `ANTCAP` scan; `AUTO` usually wins with a DCF77 coil) → watch the decoder **`CNR`** on the clock screen (`+12…+20 dB` is good; the SI4732 `SNR` reads `0–2 dB` in SSB even on a clean signal) until it turns green **`SYNCHR.`** → plug in a USB data cable: in **`NTP Clock`** mode the radio shows up as a driverless network adapter `192.168.7.1`.
- **3 driverless TinyUSB Plug & Play USB modes (v3.1, both boards):** `Monitor` CDC-ACM `303A:4001` (fresh-flash default: Web Monitor, CLI, SSB patch upload, `AUD` stream), **`NTP Clock`** USB-NCM `303A:4002` (selected automatically after the SSB patch upload) — the radio becomes a USB network adapter at **`192.168.7.1`** serving **NTP Stratum 1** to the built-in Windows Time or Linux `chrony` (`server 192.168.7.1 iburst`) plus a web panel at `http://192.168.7.1/`, with Wi-Fi OFF — and the opt-in **`Custom`** (`Własny`) composite `303A:4003`: its three LCD checkboxes (`NTP + WWW`, `Radio (Audio)` = UAC1 16 kHz microphone, `Time (NMEA)` = COM port with `$GPZDA` + `$GPRMC`) only appear in the menu once `Custom` is selected. The ESP32-S3 OTG FS has 4 IN endpoints besides EP0, so NTP + Radio + NMEA cannot all be on (NTP ↔ NMEA are swapped automatically) and Radio always comes with NTP or NMEA (a control channel); every mask gets its own USB serial (`<MAC>K<mask>`). Verified on Windows 11 ARM64: NTP + Radio, Radio + NMEA, NTP + NMEA. The DHCP server offers no gateway and no DNS, so the computer keeps its own internet.
- **Windows time from the radio:** double-click [`tools/windows-ntp-usb.cmd`](tools/windows-ntp-usb.cmd) (asks for UAC itself; menu: set + sync now / check / web panel / restore `time.windows.com`), or *Control Panel → Date and Time (`timedate.cpl`) → Internet Time → Change settings… → `192.168.7.1` → Update now*, or `w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update` + `w32tm /resync /force`. Back to Monitor: the panel button / `POST /api/usb?mode=monitor`, the LCD menu, or the encoder held at power-on.
- **ATS-Mini V4 Guide (Polish):** [`doc/ATS_MINI.md`](doc/ATS_MINI.md) · **DIY XIAO Guide (Polish):** [`doc/START.md`](doc/START.md) · **Technical DSP Docs (English):** [`ESP32/README.md`](ESP32/README.md)
- **License:** MIT — © 2024 e-CzasPL, © 2026 cino893 ([`LICENSE`](LICENSE)). Documents in [`doc/spec/`](doc/spec/) keep their authors' rights (GUM specifications; the IEEE Access paper is CC BY-NC-ND 4.0, included unmodified).

