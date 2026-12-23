# ATS-Mini V4 — Przewodnik główny (1 kabelek + zegar atomowy PCSK-225 + Jedynka AM)

> **To jest główna, najprostsza i zalecana ścieżka uruchomienia projektu PCSK-225!**
>
> Zegar po pierwszym `FIX` nie skacze przy błędzie do 50 ms. Faza wyjścia zostaje ciągła, a dociąganie w stanie ustalonym jest ograniczone do 3 ns/s. Start ma osobny szybki krok (`EVT,STEP`), bo tak wolna pętla długo dochodziłaby do fazy. Radio zostaje przy jednym istniejącym kabelku audio. Tego zachowania nie mierzono ponownie na sprzęcie.
> Nie musisz zamawiać własnych płytek PCB ani lutować 59 elementów SMD. Wystarczy gotowe kieszonkowe radio **ATS-Mini V4** (`ESP32-S3-WROOM-1` + `SI4732-A10` + ekran LCD `320×170` + enkoder obrotowy + akumulator), **1 kliknięcie w przeglądarce** oraz **1 prosty przewód** do wolnego pinu `IO11` (`Pin 19`).

> [!IMPORTANT]
> **✅ Status: przetestowane na prawdziwym ATS-Mini V4 (16 grudnia 2026).** Egzemplarz ze zdjęć poniżej zdekodował czas atomowy PCSK-225 z Solca Kujawskiego (`FRM,…,OK_RS,1,…,2026-12-16T20:20:09Z` → `EVT,STEP` → `EVT,FIX on`), pokazuje go na LCD i wystawia aktywne zdania NMEA (`$GPZDA` + `$GPRMC,…,A,…`) przez USB.
> - **Zweryfikowane na sprzęcie:** moduł `ESP32-S3-N16R8` (opis `SGFK`), LCD `ST7789` (autodetekcja, domyślny obrót `MADCTL 0xA0`), `SI4732-A10` + patch SSB w NVS (`patch=1`, `224 kHz USB`, `BFO -21` → `f_if ≈ 989 Hz`), **Wariant B (⭐ zalecany: rezystor `1 kΩ` z Pin 1 `LOUT` do Pin 19 `IO11`)**, próbkowanie `ADC2` 8 kS/s z `ovf=0` i `adc_miss=0`, odbiór 225 kHz na ferrytowej cewce DCF77 (`CNR 11–20 dB`, `phase_rms 7–8,5°`), TinyUSB `Monitor` (`303A:4001`) i `Zegar NTP` (USB-NCM `303A:4002`, `192.168.7.1` — `UsbNcm Host Device`, `ping` 0% strat, `w32tm` Stratum 1 ~2 ms na Windows 11 ARM64), komenda `BOOTLOADER` (`303A:1001`) oraz `WIFI ON` → `WIFI OFF`.
> - **Jeszcze nie testowane na sprzęcie:** `Zegar NTP` na Linux / macOS, panele `ST7789-HG` / `GC9307`, **Wariant A** (gniazdo 3,5 mm). **Zweryfikowane:** `Zegar NTP` (USB-NCM `303A:4002`, `192.168.7.1`) na Windows 11 ARM64 z `w32tm` (Stratum 1, ~2 ms) oraz 3. tryb `Własny` (`303A:4003`) w zestawach `NTP + Radio`, `Radio + NMEA` i `NTP + NMEA`.

> [!WARNING]
> **Głośnik wewnętrzny zakłóca odbiór 225 kHz — do dekodowania czasu zostaw `Głośnik wewnętrzny: WYŁ`** (od v3.1 domyślnie; menu `[ ] Głośnik wewnętrzny`, komenda USB `SPK OFF`). Wzmacniacz głośnika (`AMP_EN = IO10`) podnosi tło szumu przy 225 kHz i potrafi zerwać synchronizację demodulatora. Kto chce posłuchać Jedynki, włącza `Głośnik wewnętrzny: WŁ` w menu; do testów słuchaj po cichu (`VOL 10`) albo przez słuchawki.

![Zsynchronizowany zegar atomowy PCSK-225 na fizycznym ATS-Mini V4: ekran SYNCHR. 21:26:51, Środa 16.12.2026 CET, CNR +14.7 dB, antena ferrytowa z zegarka DCF77 na SMA](images/20261216_212651.jpg)

*Przetestowane: fizyczny ATS-Mini V4 zsynchronizował czas atomowy PCSK-225 na antenie ferrytowej z zegarka DCF77 — `SYNCHR.`, `21:26:51`, `Środa 16.12.2026 CET`, `CNR +14,7 dB`, `RSSI 51 SNR 2`, `Poziom ADC stały (58) | Głośnik: WYŁ`. Nazwa pliku zdjęcia to znacznik czasu aparatu (`20261216_212651`) — zgadza się z zegarem na LCD co do sekundy.*

| Rewers płytki ATS-Mini V4 (przed lutowaniem) | Po przylutowaniu Wariantu B (⭐ zalecany): rezystor `1 kΩ` z `SI4732-A10` Pin 1 (`LOUT`) do Pin 19 (`IO11`) |
| :---: | :---: |
| ![Rewers płytki ATS-Mini V4 przed lutowaniem: moduł ESP32-S3-N16R8 i układ SI4732-A10](images/ats_mini_v4_pcb_back.jpg) | ![Płytka ATS-Mini V4 z przylutowanym rezystorem 1 kΩ między SI4732 a IO11](images/ats_mini_v4_1k_mod_pcb.jpg) |

---

## 0. Pierwsze uruchomienie krok po kroku (po złożeniu)

1. **Antena:** wkręć antenę ferrytową 225 kHz (np. cewkę z zegarka DCF77, punkt 4) w złącze SMA i połóż pręt **prostopadle (bokiem) do kierunku na Solec Kujawski**, z dala od monitora i zasilaczy impulsowych.
2. **Włącz radio** suwakiem z boku i upewnij się, że **`Głośnik wewnętrzny` jest wyłączony (`WYŁ`)** — to ustawienie domyślne. Wbudowany wzmacniacz głośnika zakłóca odbiór fal długich 225 kHz.
3. **Auto-strojenie anteny:** przytrzymaj pokrętło, żeby otworzyć **`Menu Projektu`** → wybierz **`Auto-strojenie ant.`** → kliknij raz. Układ `SI4732` przeskanuje rezonans anteny i dobierze najlepsze strojenie (`ANTCAP`; dla cewki DCF77 zazwyczaj wygrywa `AUTO`).
4. **Zegar:** wróć na ekran **`Zegar Atomowy`** (krótkie kliknięcie przełącza ekrany robocze, w tym **`Strojenie Anteny`**). Patrz na **`CNR`** z dekodera — dobry odbiór to `+12…+20 dB`. Wskaźnik `SNR` samego układu `SI4732` w trybie SSB naturalnie pokazuje `0–2 dB` nawet przy bardzo czystym sygnale i **nie oznacza źle dostrojonej anteny**. Po kilkudziesięciu sekundach status zmieni się na zielone **`SYNCHR.`** z dokładnym czasem urzędowym.
5. **Komputer:** podłącz kabel USB (z transmisją danych). W trybie **`Zegar NTP`** (włącza się sam po wgraniu patcha SSB, punkt 6) radio pojawi się w Windows 10/11 bez sterowników jako karta sieciowa `192.168.7.1`: panel `http://192.168.7.1/` i serwer NTP Stratum 1 dla zegara Windows (`w32time`, punkt 6c).

---

## Schemat podłączenia modyfikacji (HD 2400×1500)

![Schemat podłączenia modyfikacji PCSK-225 na ATS-Mini V4 (Pin 19 = IO11)](../ESP32/hardware/ats_mini/ats_mini_v4_wiring_render.png)

- **Pełny schemat KiCad 10 (0 błędów, 0 ostrzeżeń ERC):** [`ESP32/hardware/ats_mini/ats_mini_eczas_mod.pdf`](../ESP32/hardware/ats_mini/ats_mini_eczas_mod.pdf) · [`ats_mini_eczas_mod.svg`](../ESP32/hardware/ats_mini/ats_mini_eczas_mod.svg)
- **Web Flasher 1 kliknięciem (ATS-Mini V4 wybrana domyślnie):** **<https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/>**
- **🖥️ Symulator ekranu LCD + enkodera (wypróbuj menu i zakładkę PCSK-225 w przeglądarce):** <https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html?lang=pl> (również [`?lang=en`](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html?lang=en) / [`?lang=zh`](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html?lang=zh) — ekran LCD startuje w języku strony)

---

## 1. Co działa od razu, a do czego służy modyfikacja 1-przewodowa?

| Funkcja na ATS-Mini V4 | Bez lutowania (samo wgranie firmware) | Po dodaniu modyfikacji `IO11` (Pin 19) |
| --- | :---: | :---: |
| **Polskie Radio Jedynka 225 kHz AM** (głośnik + słuchawki) | **Działa od razu!** | **Działa od razu!** |
| **Fale długie LW (153–279 kHz)** + miernik RSSI/SNR na LCD | **Działa od razu!** | **Działa od razu!** |
| **Auto-detekcja LCD** (`ST7789` / `ST7789-HG` / `GC9307`) + bateria | **Działa od razu!** | **Działa od razu!** |
| **Dekoder czasu atomowego PCSK-225** (DSP w ESP32-S3) | Wymaga sygnału audio na `IO11` | **Pełny zegar atomowy na LCD + USB!** *(wymaga też własnego patcha SSB w NVS — patrz sekcja 5)* |

---

## 2. Krok 1 — Wgraj firmware na ATS-Mini V4 (1 kliknięcie)

Możesz wgrać firmware jeszcze zanim otworzysz obudowę radia!

### Metoda zalecana (przeglądarka Chrome / Edge / Opera / Brave)
1. Otwórz: **<https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/>**
2. Upewnij się, że w kroku 1 wybrana jest karta **ATS-Mini V4 (ESP32-S3 + SI4732)** *(jest zaznaczona domyślnie!)*.
3. Podłącz **ATS-Mini V4** kablem USB-C (z transmisją danych) i włącz zasilanie radia.
4. Kliknij **„Wgraj firmware (1 klik)”** i wybierz port `USB JTAG/serial debug unit`.
5. Po ~20 sekundach na ekranie LCD radia uruchomi się interfejs **PCSK-225 / Jedynka 225 kHz**, a komputer wykryje nowe urządzenie **„PCSK-225 Monitor”** (`303A:4001`, tryb USB `Monitor` — domyślny po świeżym wgraniu).

> **Ponowne wgrywanie (firmware `v2.2.0+` już na radiu):** aplikacja korzysta z USB-OTG (TinyUSB), więc przed kolejnym wgraniem wejdź w bootloader ROM: w `MENU PROJEKTU` wybierz **`Tryb wgrywania (BOOT)`**, albo w Web Monitorze kliknij **⚙️ Tryb BOOT** (komenda `BOOTLOADER`), albo „dotknij” port prędkością **1200 baud**. Radio pokaże `TRYB BOOTLOADER...` i zgłosi się jako `USB JTAG/serial debug unit` (`303A:1001`) — wybierz ten port w Web Flasherze. W trybie `Monitor` Web Flasher sam wyzwala bootloader sekwencją DTR/RTS, ale port zmienia się po drodze, więc kliknij „Wgraj” drugi raz i wybierz nowy port.

### Metoda z terminala (Windows / Linux / macOS — domyślnie wgrywa ATS-Mini V4)
- **Windows (PowerShell):**
  ```powershell
  .\tools\flash.ps1
  ```
- **Linux / macOS (Bash):**
  ```bash
  ./tools/flash.sh
  ```

> **Wskazówka (tryb bootloadera):** gdyby port USB nie chciał rozpocząć wgrywania, przytrzymaj wciśnięty przycisk `BOOT` / `GPIO0` podczas włączania zasilania lub podłączania kabla USB-C. Wciśnięte pokrętło enkodera przy włączaniu przywraca tryb USB `Monitor` (gdy np. został wybrany `Radio (Audio)` bez portu COM).

---

## 3. Krok 2 — Modyfikacja audio → ADC (`Pin 19 = IO11 / ADC2_CH0`)

> ⚠️ **Zasada bezpieczeństwa przed otwarciem obudowy:**
> 1. **Odłącz kabel USB-C** i **przełącz wyłącznik zasilania w pozycję OFF** (a najlepiej wypnij złącze akumulatora LiPo).
> 2. Na module **ESP32-S3-WROOM-1** (widok z góry, antena PCB u góry) odnajdź **Pin 19 = `IO11` (`ADC2_CH0`)** — to jest **5. pad kasztelowy od lewej na dolnej krawędzi modułu** (licząc: `15=IO3`, `16=IO46`, `17=IO9`, `18=IO10`, **`19=IO11`**, `20=IO12`).
> 3. Po przylutowaniu sprawdź lupą lub multimetrem, czy nie ma zwarcia między **Pin 19 (`IO11`)** a sąsiednimi padami **Pin 18 (`IO10` — wzmacniacz głośnika)** i **Pin 20 (`IO12`)**.

Wybierz **jeden** z dwóch wariantów (oba są w pełni wspierane przez ten sam firmware — **polecamy Wariant B**, bo wymaga tylko jednego rezystora i jest już zweryfikowany na fizycznym ATS-Mini V4):

### ⭐ Wariant B (ZALECANY) — Najprostszy: sam rezystor `1 kΩ` z SI4732 do IO11
Najmniej elementów i najczystsze połączenie — **zaledwie jeden zwykły rezystor `1 kΩ`** (przetestowane na zdjęciu płytki powyżej!):

- Połącz **`SI4732-A10` Pin 1 (`LOUT / DFS`, tuż przy kropce oznaczającej Pin 1 — przed kondensatorem sprzęgającym)** przez szeregowy rezystor **`R4 = 1 kΩ`** prosto do **ESP32-S3 Pin 19 (`IO11`)**.
- Wyjście `LOUT` ma już wewnętrzną polaryzację stałoprądową (na testowanym ATS-Mini V4 ok. `0,65–0,7 V` DC na ADC, w innych rewizjach do ~`1,2–1,6 V` DC), więc nie potrzebuje żadnego dzielnika ani kondensatora! Dodatkowo dźwięk trafia do ADC nawet wtedy, gdy wyciszysz wbudowany głośnik (`SPK OFF`, `IO10 = 0`).
- **Uwaga na orientację `SI4732-A10` na płytce ATS-Mini V4:** napis na układzie może być do góry nogami — szukaj **kropki Pin 1 (`●`)** na obudowie (na zdjęciu powyżej znajduje się w prawym górnym rogu `SI4732-A10`, a nóżka Pin 1 to 1. nóżka od prawej w górnym rzędzie). Zaizoluj nóżki opornika (np. koszulką termokurczliwą lub taśmą), żeby nie dotykały metalowej puszki ESP32 ani kwarcu.
- Jeśli w danej rewizji płytki na wybranym padzie napięcie DC przy włączonym radiu wynosi `0 V` (punkt jest już za kondensatorem sprzęgającym), zastosuj alternatywny **Wariant A** poniżej.

> ⚠️ **KRYTYCZNE OSTRZEŻENIE DOTYCZĄCE PINÓW SI4732-A10 (SOIC-16):**
> - **Pin 1** = **`LOUT`** (lewy kanał audio — prawidłowy punkt dla Wariantu B).
> - **Pin 16** = **`ROUT`** (prawy kanał audio, po przeciwnej stronie kropki Pin 1).
> - **Pin 2** = **`GPO3 / DCLK` (wyprowadzenie rezonatora kwarcowego 32,768 kHz!)** — **NIE WOLNO łączyć ani przypadkowo zewrzeć Pin 1 (`LOUT`) z Pin 2 (`GPO3/DCLK`), ponieważ zatrzyma to generator kwarcowy 32,768 kHz i całkowicie unieruchomi układ SI4732!**
> - **Pin 13** = wejście zegara referencyjnego **`RCLK` (32,768 kHz)** — **NIE lutuj tam przewodu audio!**

### Wariant A (alternatywny) — Z gniazda słuchawkowego 3,5 mm (4 elementy, duże pady)
Alternatywa dla osób, które nie chcą lutować bezpośrednio przy nóżkach SOIC-16 układu `SI4732-A10` *(jeszcze nie testowany na fizycznym egzemplarzu)*:

| Element | Wartość | Połączenie |
| --- | --- | --- |
| `C1` | `100 nF` (ceramiczny, dowolny) | Lewy kanał (`L`) gniazda 3,5 mm → węzeł polaryzacji |
| `R1` | `10 kΩ` | Węzeł polaryzacji → `+3V3` (np. Pin 2 ESP32-S3) |
| `R2` | `10 kΩ` | Węzeł polaryzacji → `GND` (np. masa gniazda 3,5 mm) |
| `R3` | `1 kΩ` (ochrona szeregowa) | Węzeł polaryzacji → **ESP32-S3 Pin 19 (`IO11`)** |

*Dlaczego `C1 + R1 + R2`?* Za kondensatorem sprzęgającym gniazda słuchawkowego sygnał audio ma średnią `0 V` (wchodzi w napięcia ujemne). Dzielnik `R1/R2` podnosi go do połowy zakresu przetwornika (`+1,65 V`), a `R3 = 1 kΩ` chroni wejście ADC.

---

## 4. Krok 3 — Prosta antena ferrytowa 225 kHz na złącze SMA

Dołączona do radia teleskopowa antena VHF/FM ma słabą skuteczność na falach długich 225 kHz (długość fali to aż 1333 m!). Najlepszy odbiór w mieszkaniu daje prosta **antena ferrytowa 225 kHz na wtyku SMA Male**:

- **Rdzeń:** pręt ferrytowy do fal długich/średnich (np. `Ø 10 × 140 mm` lub gotowa cewka ferrytowa LW ze starego radia / modułu DCF77).
- **Uzwojenie:** ok. **100 zwojów** drutu nawojowego `0,2–0,3 mm` (indukcyjność `L_ANT ≈ 330–500 µH`) — lub gotowa cewka `~470 µH` / `1,5 mH`.
- **Kondensator rezonansowy `C_TUNE` (równolegle z cewką, dielektryk C0G/NP0 lub foliowy MKP):**
  - dla `L ≈ 330 µH` → `C_TUNE ≈ 1,3–1,5 nF`,
  - dla `L ≈ 470 µH` → `C_TUNE ≈ 820 pF – 1,0 nF`,
  - dla `L ≈ 1,5 mH` (np. cewka DCF77 bez fabrycznego kondensatora 77,5 kHz) → `C_TUNE ≈ 270–330 pF`.
  - *Wskazówka strojenia z `ANTCAP`:* nastrój własny rezonans samego obwodu LC **nieco powyżej 225 kHz (ok. 235–250 kHz)**, aby wbudowany w `SI4732` automatyczny kondensator dostrojczy **`ANTCAP`** (dodający pojemność równoległą) mógł czysto dociągnąć rezonans dokładnie do `225,0 kHz`!
- Podłącz końcówki obwodu równoległego do wtyku **SMA Male** i wkręć w gniazdo antenowe ATS-Mini V4.
- **Ustawienie:** połóż pręt ferrytowy **prostopadle** (bokiem) do kierunku na **Solec Kujawski** i z dala od zasilaczy impulsowych / monitora.

<details>
<summary><b>📡 Jak jeszcze bardziej poprawić zasięg i odbiór anteny 225 kHz?</b></summary>

1. **Dłuższy i grubszy pręt ferrytowy** — np. `Ø 10 × 140–200 mm` zamiast krótkiego pręcika z zegarka DCF77. Większa powierzchnia zbiorcza dla fali długiej 225 kHz daje wyraźnie silniejszy sygnał.
2. **Porządny drut miedziany** — drut nawojowy w emalii `0,2–0,3 mm` lub lica w.cz. oraz krótki miedziany przewód do wtyku SMA. Mniejsza rezystancja uzwojenia podnosi dobroć $Q$ obwodu rezonansowego i wzmacnia odbiór.
3. **Odsunięcie od źródeł zakłóceń** — laptop, kabel USB, monitor, zasilacze impulsowe. Najlepiej praca na baterii albo krótki przewód ekranowany.
4. **Ustawienie prostopadle (bokiem) do Solca Kujawskiego** — wtedy pręt zbiera najwięcej pola nadajnika.
5. **Kondensator zwykle zbędny** — z pomiarów: gdy `Auto-strojenie ant.` trafia w środek skali `ANTCAP` (ok. `2900/6143` dla cewki DCF77), obwód jest już w rezonansie i nie trzeba dokładać zewnętrznego kondensatora `C_TUNE`. Dobieraj go dopiero wtedy, gdy skan kończy się na krańcu skali (`1` lub `6143`).

</details>

---

## 4b. Ograniczenia sprzętowe ATS-Mini V4 (uczciwe podsumowanie)

Aby uniknąć niespodzianek podczas pracy z fizycznym radiem ATS-Mini V4:

1. **Współdzielenie `ADC2 (IO11)` z radiem Wi-Fi:** w `ESP32-S3` wszystkie piny `ADC1` na płytce ATS-Mini V4 są już zajęte (enkoder, LCD, pomiar baterii `IO4`), więc modyfikacja audio korzysta z `IO11 (ADC2_CH0)` próbkowanego sprzętowym timerem **GPTimer @ 8 kS/s z potokowym odczytem kontrolera RTC `SENS`** (co omija brak obsługi DMA dla ADC2 w ESP-IDF 5.5 oraz erratę `ADC-183`). Przerwanie odczytuje konwersję uruchomioną 125 µs wcześniej i od razu startuje następną, więc trwa średnio **`2,8 µs`** zamiast **`44 µs`** z `adc_oneshot_read_isr()` (które przy każdej próbce na nowo konfigurowało jednostkę, wpisywało kod kalibracji przez regi2c i czekało na koniec konwersji — zabierając 35 % rdzenia 1). Dekodowanie pełnej ramki czasu trwa do `~200 ms` (CPU `240 MHz`), dlatego bufor próbek ma **64 ramki po 10 ms (640 ms)** — w testach na żywym radiu szczytowe zapełnienie wyniosło `26/63`, a licznik zgubionych ramek `ovf=0` (wcześniej `EVT,adc drops 30…119`). Te liczby pokazuje linia `INF DSP … isr_us=… demod_max_us=… ring=…/63 adc_miss=…` po komendzie `STATUS`. Po włączeniu **Wi-Fi** dekoder `ADC2` jest automatycznie wstrzymywany (a po `WIFI OFF` wznawiany z pełnym resetem bazy czasu i demodulatora); przy `WIFI ON` zostaje ok. `26 KB` wolnej sterty (`6` statycznych buforów RX Wi-Fi zamiast `10`). Podczas pracy Wi-Fi serwer **NTP** działa na podtrzymaniu kwarcowym z uczciwą dyspersją RFC 5905 (`5 ms + 20 ppm × wiek`), a po 1 godzinie bez świeżej ramki przechodzi w `Stratum 16 / LI=3` — dlatego firmware **co godzinę automatycznie otwiera 3-minutowe okno nasłuchu czasu `xx:57:00 – xx:00:00`** (patrz punkt **4c** poniżej), dzięki któremu NTP Stratum 1 pozostaje stale zsynchronizowany. Strumień `/radio.wav` zwraca na ATS-Mini V4 uczciwy status **HTTP 503** (słuchaj radia przez głośnik/słuchawki SI4732 albo przez USB Audio przy wyłączonym Wi-Fi).
2. **Brak wyprowadzeń 1PPS / NMEA UART1:** kieszonkowa obudowa ATS-Mini V4 nie ma wolnych pinów na sprzętowe wyjście `1PPS` i `UART1 NMEA` (te funkcje są dostępne na autorskiej płytce **XIAO ESP32-S3**).
3. **Głośnik wyłączony i stały poziom `RX_VOLUME` w trybie PCSK-225:** w trybie **`PCSK-225` (SSB)** z wyłączonym głośnikiem (`SPK OFF`, domyślnie) firmware utrzymuje stały, skalibrowany poziom wyjściowy SI4732 **`RX_VOLUME = 58/63`** — optymalny poziom sygnału na `IO11`, niezależny od ustawionej głośności (na LCD: `Poziom ADC stały (58) | Głośnik: WYŁ`). Wbudowany głośnik (`AMP_EN = IO10`) jest domyślnie wyłączony, bo **wzmacniacz klasy D wyraźnie osłabia odbiór 225 kHz** (podnosi szum RF i potrafi zerwać synchronizację PLL dekodera). Po `SPK ON` (menu `Głośnik wewnętrzny`) `RX_VOLUME` podąża za ustawioną głośnością (na LCD `Głośn: … | BFO: …`), więc możesz posłuchać sygnału, ale do dekodowania czasu wróć do `SPK OFF`.
4. **Ciche podświetlenie LCD (`31,25 kHz`):** częstotliwość PWM podświetlenia LCD została ustawiona na **`31,25 kHz`** (najbliższe harmoniczne to `218,75 kHz` i `250,00 kHz` — ponad `6 kHz` od nośnej `225,000 kHz`), eliminując zakłócenia współkanałowe od przetwornicy/PWM.
5. **Filtr szumów `DNR` działa w torze cyfrowym (USB/PCM):** włączenie opcji **`Filtr szumów USB` / `Odszumianie (USB/PCM)`** filtruje impulsowe trzaski w strumieniu cyfrowym `USB Audio (AUD)` (nie zmienia analogowego toru głośnika wewnętrznego SI4732).

## 4c. Automatyczne 3-minutowe okno nasłuchu czasu przed pełną godziną (`xx:57:00 – xx:00:00`)

Gdy na ATS-Mini V4 zaznaczysz **`[✓] Serwer HTTP + Wi-Fi`**, możesz zostawić Wi-Fi, panel WWW i serwer NTP włączone na stałe — odbiornik sam dba o świeży czas atomowy:

1. **Co godzinę o `xx:57:00`** (3 minuty przed pełną godziną) firmware automatycznie **wstrzymuje Wi-Fi oraz serwer HTTP/NTP** i wznawia próbkowanie **`ADC2 (IO11)`**, aby nasłuchiwać świeżej ramki **PCSK-225** (to ten sam bezpieczny mechanizm pauzy/wznowienia z resetem bazy czasu i demodulatora co przy ręcznym `WIFI OFF`).
2. Na ekranie LCD widać wtedy pigułkę **`NASŁUCH`** (błękitna z bursztynową ramką) i odliczanie do powrotu Wi-Fi:
   - `ZEGAR ATOMOWY`: linia sieci **`NASŁUCH CZASU 225 kHz (Wi-Fi za 2:45)`**, a w górnym pasku **`za 2:45`**,
   - `PR JEDYNKA 225 kHz`: kafelek **`NASŁUCH CZASU`** / **`Wi-Fi za 2:45`**,
   - `STROJENIE ANTENY`: wejście `IO11` jest aktywne — status **`NASŁUCH CZASU 55%`** (zamiast `WSTRZ. (Wi-Fi)`),
   - `ZAKŁADKA PCSK-225`: **`NASŁUCH CZASU (Wi-Fi za 2:45)`**, a checkbox **`[✓] Serwer HTTP + Wi-Fi`** pozostaje zaznaczony (stan `NASŁUCH`).
3. **Wi-Fi + HTTP/NTP wracają automatycznie**, gdy tylko zostanie zdekodowana **nowa zweryfikowana ramka (CRC OK)** — np. już o `14:58:20` (w tej samej godzinie okno nie otworzy się ponownie) — albo najpóźniej o **`xx:00:00`**. Wi-Fi nigdy nie jest wyłączone dłużej niż **3 minuty**, nawet bez sygnału radiowego.
4. Gdy Wi-Fi pracuje normalnie, linia sieci na ekranach `ZEGAR ATOMOWY` i `ZAKŁADKA PCSK-225` pokazuje przypomnienie **`Synchr. :57`** (wyświetlane tylko wtedy, gdy mieści się bez nachodzenia na adres IP).
5. Jeśli włączysz Wi-Fi w trakcie slotu (np. o `14:58:10`), a ostatnia ramka jest świeża (`< 180 s`), Wi-Fi zostaje włączone od razu, a nasłuch nastąpi o `15:57:00`. Bez świeżej ramki okno startuje natychmiast i trwa do `15:00:00`.
6. **Bez znanego czasu** (jeszcze żadnej ramki) 3-minutowe okno otwiera się po każdych **57 minutach** ciągłej pracy Wi-Fi, więc odbiornik nigdy nie zostaje trwale niezsynchronizowany.
7. Ręczne wyłączenie Wi-Fi (`[ ]` lub `WIFI OFF`) w trakcie okna anuluje je — Wi-Fi zostaje wyłączone, a `ADC2` pracuje dalej. `WIFI ON` / `WIFI SET` w trakcie okna kończą je i od razu uruchamiają Wi-Fi.
8. Stan okna widać też w linii telemetrii (`ATS ... sync_win=1 sync_rem=165`), w logu USB (`INF SYNC window start/end`) oraz w `/api/status` (`"auto_sync":true,"sync_window_min":57,"sync_window_dur_s":180`).

Wi-Fi nadal jest **domyślnie WYŁĄCZONE przy każdym starcie** — okno nasłuchu działa wyłącznie wtedy, gdy sam włączysz serwer.

## 4d. Nazwa urządzenia w sieci (`eczas-ats-mini-serwer`)

- ATS-Mini V4 przedstawia się w sieci jako **`eczas-ats-mini-serwer`**: firmware wywołuje `esp_netif_set_hostname()` na interfejsie STA/AP zaraz po jego utworzeniu (przed startem klienta DHCP), więc router widzi tę nazwę w opcji DHCP 12 (lista klientów, często też `eczas-ats-mini-serwer.lan`).
- Bez zapisanej sieci (`WIFI SET`) radio uruchamia własny punkt dostępowy o tej samej nazwie: **`AP: eczas-ats-mini-serwer  192.168.4.1`** (widoczne na LCD).
- Nazwa jest widoczna w tytule i nagłówku panelu WWW (`/`), w `/api/status` (`"hostname":"eczas-ats-mini-serwer"`) oraz w linii `NET ... host=eczas-ats-mini-serwer ssid=...`.
- Zaawansowani mogą zmienić nazwę w `menuconfig` (`CONFIG_ECZAS_HOSTNAME`, `CONFIG_ECZAS_WIFI_AP_SSID`); płytka XIAO domyślnie używa `eczas-225khz-serwer` (SoftAP `eCzas-225kHz`).

---

## 5. Polski interfejs ekranu LCD (4 ekrany + zakładka `PCSK-225` z checkboxami) i enkoder obrotowy

Firmware ma wbudowany **100% polski interfejs z pełnymi polskimi znakami diakrytycznymi** (`ĄĆĘŁŃÓŚŹŻąćęłńóśźż`) zapisanymi we Flash (`.rodata`), zaprojektowany specjalnie dla **Zegara Atomowego PCSK-225** i **Polskiego Radia Jedynka**:

> **🌐 Język ekranu: `Polski` | `English` | `中文`.** Wszystkie 5 ekranów, menu, zakładka, stopki i ekrany restartu USB/bootloadera są dostępne po polsku (domyślnie), angielsku i chińsku uproszczonym. Wybór: `MENU PROJEKTU → Język` (`Language` / `语言`; klik → obrót `Polski ↔ English ↔ 中文` → klik zatwierdza, długie przytrzymanie anuluje) albo komenda USB `LANG PL|EN|ZH`. Język jest zapisywany w NVS (`ats_cfg` v4; starsze zapisy v2/v3 wczytują się z `Polski`). Znaki chińskie to ostre bitmapy `11×10 px` (156 glifów wygenerowanych z natywnych bitmap SimSun przez `ESP32/firmware/scripts/gen_cjk_font.py`, ~3,4 KB w `.rodata`, 0 B SRAM) o tej samej wysokości `10 px` co czcionka `5×10`, więc mieszają się w jednej linii z cyframi i ASCII. Wbudowany panel WWW (`http://192.168.7.1/`) ma własny przełącznik `PL | EN | 中文` (`?lang=` → `localStorage` → język przeglądarki). Poniżej nazwy w wersji polskiej.

### Cztery główne ekrany + zakładka `PCSK-225`
1. **Ekran 1 — `ZEGAR ATOMOWY` (domyślny ekran główny):**
   - Pasek górny: tryb (`PCSK-225` / `Jedynka AM` / `Fale Długie`), pigułka synchronizacji (`SYNCHR.` / `ODBIÓR` / `SZUKAM` / `Wi-Fi WŁ` / `NASŁUCH`), znacznik `Wi-Fi` (w oknie nasłuchu odliczanie `za 2:45`) i graficzna ikona baterii z procentami.
   - Centrum: wielki zegar `HH:MM:SS`, polski dzień tygodnia i data (`Poniedziałek 01.12.2026 CET/CEST`) oraz płynny pasek 60 sekund.
   - Pasek sygnału i sieci: na żywo `CNR (dB)` + `SI4732 RSSI / SNR` oraz linia sieci (`Serwer HTTP/Wi-Fi: WYŁ (Menu → włącz)` albo po włączeniu `HTTP/NTP: 192.168.x.x` + `Synchr. :57` / `AP: eczas-ats-mini-serwer  192.168.4.1`, a w oknie nasłuchu `NASŁUCH CZASU 225 kHz (Wi-Fi za 2:45)`).
   - Stopka: szybki podgląd `Głośn.` i `BFO` oraz podpowiedź `Klik:Ekran | Długi:Menu` (przy wyciszonym głośniku w `PCSK-225`: `Długi:Menu`).
2. **Ekran 2 — `PR JEDYNKA 225 kHz` (Polskie Radio Jedynka AM i streaming):**
   - Duży odczyt stacji (`PR JEDYNKA  225 kHz AM` lub bieżąca częstotliwość LW), szeroki graficzny S-meter (`RSSI dBµV` + `SNR dB`) oraz 4 kafelki stanu (`Głośnik` + `Głośność`, `Odszumianie DNR`, `Tryb USB` — np. `Radio (Audio)`, `Serwer WWW/Radio` z adresem `http://<ip>/radio.wav`).
3. **Ekran 3 — `STROJENIE ANTENY` (ustawianie pręta ferrytowego i test lutu `IO11`):**
   - Szerokie kolorowe paski `Jakość PCSK-225 (CNR)`, `Wejście ADC (IO11)` z natychmiastowym statusem (`SYGNAŁ OK` / `SŁABY` / `BRAK IO11` / `WSTRZ. (Wi-Fi)` / `NASŁUCH CZASU` w oknie `xx:57`), `SI4732 RSSI / SNR`, `BFO` oraz sloty patcha: CRC-32 i liczba bajtów wgranego slotu SSB albo AM, albo `BRAK` gdy slot jest pusty. Tego odczytu na LCD nie sprawdzono ponownie na radiu.
4. **Ekran 4 — `MENU PROJEKTU` + dedykowana `ZAKŁADKA PCSK-225` (przełączniki checkbox `[✓]` / `[ ]`):**
   - Pozycja nr 1 w menu to **`Zakładka PCSK-225 →`** — otwiera dedykowany panel projektu łączący:
     - **Kompaktowy podgląd na żywo PCSK-225** (czas/synchronizacja, `CNR dB`, poziom `IO11 ADC %` oraz adres `HTTP / AP`),
     - **Graficzne checkboxy `[✓]` / `[ ]` ustawiane tak samo jak każda inna opcja: klik → obrót → klik** (wszystkie opcje sieciowe i DSP są **domyślnie WYŁĄCZONE `[ ]`** przy starcie!):
       - `[ ]` **`Serwer HTTP + Wi-Fi`** — włącza/wyłącza Wi-Fi + panel WWW (`/`) + serwer czasu NTP (`UDP:123`), bezpiecznie wstrzymując i wznawiając `ADC2`; przy włączonym serwerze co godzinę o `xx:57` automatycznie nasłuchuje czasu (do 3 min, stan `NASŁUCH`)!
       - `[ ]` **`Odszumianie (USB/PCM)`** — włącza/wyłącza filtr redukcji szumów impulsowych w strumieniu cyfrowym USB/PCM,
       - `•` **`Tryb USB`** — obrót przełącza `Monitor` → `Zegar NTP` → `Własny`, drugi klik zapisuje tryb w NVS i restartuje USB (ekran `ZMIANA TRYBU USB`, nowy PID). W trybie `Zegar NTP` (lub `Własny` z `NTP + WWW`) przy wyłączonym Wi-Fi linia sieci na ekranie `Zegar Atomowy` / `Zakładka PCSK-225` pokazuje **`USB NTP: 192.168.7.1`**, a ekran radia kafelek `Serwer HTTP/NTP: USB` + `http://192.168.7.1` (kafelek `Tryb USB` pokazuje np. `Własny: NTP+Radio`).
       - `[ ]` **`Głośnik wewnętrzny`** — włącza/wyłącza wzmacniacz `AMP_EN (IO10)` *(domyślnie WYŁ: wzmacniacz zakłóca odbiór 225 kHz; wejście w tryb `PCSK-225` zawsze go wyłącza)*,
     - Szybkie skróty: **`Widok Zegara Atomowego`**, **`Strojenie Anteny 225 kHz`** i **`← Powrót do Menu`**.
   - **Jednolity model edycji (wszystkie ustawienia w `MENU PROJEKTU` i `ZAKŁADCE PCSK-225`):** **1. klik** wchodzi w edycję (pomarańczowa ramka i pomarańczowe pole wartości), **obrót** zmienia tylko proponowaną wartość (listy i `WYŁ ↔ WŁ` cyklicznie, liczby z ograniczeniem min/max) — **nic nie jest jeszcze stosowane** (Wi-Fi nie startuje, głośnik/ekran/USB/radio się nie zmieniają), **2. klik** zatwierdza i dopiero wtedy stosuje zmianę (bez zmiany wartości: nic się nie dzieje, brak zapisu NVS i restartu), **długie przytrzymanie** anuluje edycję i zostawia poprzednią wartość. Stopka podczas edycji: `Obrót: Zmień | Klik: Zatwierdź | Długi: Anuluj` (dla `Tryb USB` i checkboxów `USB: …`: `Klik: Restart USB`). Pozycje-akcje (`Zakładka PCSK-225 →`, `Auto-strojenie ant.`, `Tryb wgrywania (BOOT)`, skróty widoków, `Powrót`) działają jednym kliknięciem.
   - Pozostałe pozycje w **`MENU PROJEKTU`**: `Tryb pracy` (`PCSK-225` / `Jedynka AM` / `Fale Długie`), te same checkboxy (`Serwer HTTP + Wi-Fi`, `Filtr szumów USB`, `Głośnik wewnętrzny`), selektor **`Tryb USB`** (jak wyżej; **tylko gdy wybrany jest `Własny`**, tuż pod nim pojawiają się 3 checkboxy `USB: NTP + WWW`, `USB: Radio (Audio)`, `USB: Czas (NMEA)` — punkt 6b, menu ma wtedy 19 zamiast 16 pozycji), parametry liczbowe (`Głośność 0..63`, `Strojenie BFO -200..+200 Hz` krok `5 Hz`, `Częstotliwość LW 153..279 kHz`, `Jasność ekranu 10..100%`), **`Obrót ekranu`** (`0°` / `180°`), **`Auto-strojenie ant.`** (patrz niżej), **`Enkoder`** (`Pełny` / `Półkrok` dla różnych rewizji enkoderów ATS-Mini), **`Język`** (`Polski` / `English` / `中文`, zapis w NVS), **`Kalibracja czasu`** (lokalizator Maidenhead albo szerokość/długość, opóźnienie analogowe i propagacyjne; patrz niżej), **`Tryb wgrywania (BOOT)`** (jedno kliknięcie → ekran `TRYB BOOTLOADER...` i bootloader ROM USB `303A:1001`; wyjście: wyłącz i włącz zasilanie) oraz `Powrót`.
   - **`Kalibracja czasu`:** sześcioznakowy lokator `LOC` jest przybliżeniem (pole około 5,6 × 4,6 km, w rogu do około 12 µs). Do poprawki zegara podaj `LAT` i `LON`. Po zmianie lokalizacji zapisane punkty z ostatnich 2 h są przesuwane o różnicę opóźnienia. Domyślna lokalizacja to `52.24183 N, 21.00084 E`. Opóźnienie propagacji z Solca Kujawskiego jest liczone automatycznie na elipsoidzie WGS-84, ze współczynnikiem załamania `1.000315` (dla lokalizacji domyślnej `682757 ns`, na ekranie `683 µs`), i odejmowane w nanosekundach. Poprawka fali przyziemnej jest osobnym parametrem `GROUND`, domyślnie `0`, z niepewnością nie zmierzoną. Obrót wybiera komórkę, klik zatwierdza cyfrę, przecinek albo kropkę; długie przytrzymanie anuluje edycję. Na pasku kalibracji widać też `SI`, czyli błąd oscylatora `SI4732` z bieżącego IF. Poprawka `PPM` w nagłówku dotyczy zegara próbkowania ESP32. To samo da się ustawić z CLI: `LOC`, `LAT`, `LON`, `DELAY`, `PPM`. NTP po USB albo Wi-Fi nadaje się do ustawiania zegara komputera w skali milisekund. Do ciaśniejszego porównania czasu służy `1PPS` / NMEA. Znacznik `t0` jest początkiem zbocza fazy. Gdy zbocze nie ma długości 1, 10 albo 19 ms, demodulator dobiera długość z kilku ramek i przesuwa `t0` na początek tego zbocza. Przy domyślnym zboczu 19 ms test hosta trzyma `t0` w granicach 0,2 ms. Odległość od jednego nadajnika wymaga jeszcze niezależnego zegara: po zsynchronizowaniu z PCSK-225 opóźnienie propagacji chowa się w offsecie zegara.
   - **`Auto-strojenie ant.`** (`MENU PROJEKTU`, pod `Strojenie BFO`): po prawej `AUTO (2928)` (= `READANTCAP` wybrany przez `SI4732`), `Skan... 42%` w trakcie albo ręczny krok `1..6143`. Klik przy `AUTO` uruchamia nieblokujący skan `ANTCAP` (LCD i enkoder działają, stopka pokazuje postęp i wynik, np. `Wynik: AUTO najlepsze (RSSI 50 SNR 0)`), klik w trakcie przerywa skan, a klik przy ręcznym `ANTCAP` wraca do `AUTO`. Zmiana trybu/częstotliwości przerywa skan. Na żywym `SI4732-A10` z cewką DCF77 rezonans wypada przy `ANTCAP ≈ 2850..2950` (`AM 225 kHz`: `~50 dBµV` vs `~22 dBµV` na krańcach `1` / `6143`), a `AUTO` trafia w niego samo (`READANTCAP 2892` w AM, `2928` w SSB) — skan to wtedy potwierdza i zostawia `AUTO`. `RSSI` patcha SSB ustala się dopiero po `~0,5 s`, stąd rzadsza siatka i dłuższy skan w `PCSK-225`.
   - **Automatyczny zapis ustawień w NVS (`ats_cfg` v4):** zmiany trybu, częstotliwości LW, BFO, głośności, głośnika, jasności, obrotu ekranu, trybu enkodera, `ANTCAP` i języka LCD są automatycznie zapisywane w pamięci flash po **3 sekundach** od ostatniej zmiany (z ochroną flasha przed zużyciem i kontrolą CRC-32). Opcjonalne przełączniki **`Serwer HTTP + Wi-Fi`**, **`Filtr szumów USB (DNR)`** oraz strumień Web Serial `AUD` celowo **NIE** są zapamiętywane — przy każdym uruchomieniu radia startują bezpiecznie jako **WYŁ** (`[ ]`). **`Tryb USB`** jest zapisywany osobno (`eczas_usb/usb_mode` + maska trybu `Własny` w `eczas_usb/custom_mask`), bo wybiera klasę urządzenia USB widoczną dla komputera.

### Sterowanie enkoderem obrotowym (`IO1 / IO2 / IO21` — sprzętowe przerwania GPIO)

| Gdzie jesteś | Obrót pokrętłem | Krótkie kliknięcie (`< 650 ms`) | Długie przytrzymanie (`>= 650 ms`) |
| --- | --- | --- | --- |
| **Ekrany 1–2** (`Zegar`, `PR Jedynka`) | Szybka regulacja **Głośności** (`0..63`) | Przełącza ekran (`Zegar → Jedynka → Antena → Zegar`) | Otwiera **`MENU PROJEKTU`** |
| **Ekran 3** (`Strojenie Anteny`) | Szybkie **BFO `±5 Hz` (zakres `±100 Hz`)** *(lub `LW ±1 kHz` w trybie LW)* | Przełącza ekran (`Antena → Zegar`) | Otwiera **`MENU PROJEKTU`** |
| **`MENU PROJEKTU`** | Przewija listę *(w edycji: zmienia tylko proponowaną wartość, bez stosowania)* | Ustawienie: 1. klik = edycja, 2. klik = zatwierdzenie i zastosowanie; akcja (`Zakładka PCSK-225 →`, `Auto-strojenie ant.`, `Tryb wgrywania (BOOT)`, `Powrót`) = od razu | W edycji: anuluje (zostaje w menu); poza edycją: wraca na poprzedni ekran |
| **`ZAKŁADKA PCSK-225`** | Przewija opcje i skróty widoków *(w edycji: zmienia tylko proponowaną wartość)* | Opcja (`Serwer HTTP + Wi-Fi`, `Odszumianie`, `Tryb USB`, `Głośnik`): 1. klik = edycja, 2. klik = zatwierdzenie; skrót = przejście do widoku | W edycji: anuluje (zostaje w zakładce); poza edycją: wraca do **`MENU PROJEKTU`** |

---

## 6. Patch SSB SI4732 (wymagany do działania zegara PCSK-225)

> **Bardzo ważne:** bez wgranego patcha SSB **nie działa funkcja zegara atomowego PCSK-225 (`224 kHz USB`)** — bez patcha układ `SI4732-A10` odbiera wyłącznie zwykłe AM (**Polskie Radio Jedynka 225 kHz AM**).
> **To repozytorium celowo NIE zawiera żadnych zastrzeżonych plików binarnych patcha SSB.**
> Firmware przyjmuje wyłącznie patch, który **użytkownik wgrywa sam** (plik lokalny / CLI). Eksperymentalne patche społecznościowe, w tym opcjonalny patch AM, też są wyłącznie danymi użytkownika — nie są dostarczane ani osadzane w repozytorium.

Patch wgrywasz z **własnego lokalnego pliku**, w 100% po stronie przeglądarki, bezpośrednio w zakładce **[⚡ Wgrywanie](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/#flash)**:

1. **Pobierz `patch_full.h`** — otwórz bezpośredni link **[`patch_full.h` (PU2CLR SI4735)](https://raw.githubusercontent.com/pu2clr/SI4735/700ca41a033bb93f5f9c4cca68d2746d627c8e8a/src/patch_full.h)** i zapisz plik na dysku (`Ctrl+S` jako `patch_full.h`). Firmware akceptuje również nieskompresowany `patch_init.h` lub surowy `.bin` (nie używaj `patch_ssb_compressed.h`). Plik musi mieć bloki po 8 bajtów: nagłówek `0x15` z długością ładunku, wiersze `0x16` i końcowy nagłówek `LEN=0`. Publiczne `patch_full.h` (15832 bajty) i `patch_init.h` (8840 bajtów) spełniają ten układ. Same pliki nie są w repozytorium.
2. **Połącz radio przez USB i upuść plik** — w zakładce **[⚡ Wgrywanie](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/#flash)** w sekcji **Patch SSB SI4732** kliknij **„Połącz przez USB”** (po wgraniu firmware radio startuje w trybie USB **`Monitor`**), a następnie przeciągnij zapisany `patch_full.h` na pole upuszczania (lub kliknij, aby wybrać plik). Poprawny patch (`CRC-32`) trafia przez USB (`PATCH BEGIN / DATA / END`) do pamięci `nvs` (`ssb_patch`).
3. **Gotowe — Plug & Play `Zegar NTP`** — po poprawnej weryfikacji firmware odpowiada `PATCH ok saved_and_active bytes=<n> crc=<CRC-32>`, ustawia tryb `PCSK-225` (zapis w NVS) i automatycznie przełącza USB z `Monitor` w **`Zegar NTP`** (USB-NCM `303A:4002`, `192.168.7.1`, linia `USB MODE NTP (auto after patch; ...)`). Web Monitor porównuje ten CRC i tę liczbę bajtów z wysłanym plikiem, potem pyta o `PATCH STATUS`. Odpowiedź statusu aktualizuje pigułkę i zostawia potwierdzenie zapisu, chyba że zapisany CRC albo liczba bajtów się różni. Starsze firmware bez `crc=` albo bez `bytes=` nadal potwierdza zapis. Tego porównania nie sprawdzono na radiu. Web Serial nie jest już potrzebny; panel radia: `http://192.168.7.1/`.

Usunięcie patcha: przycisk **„Usuń patch z NVS”** lub komenda `PATCH CLEAR` (w trybie `Monitor`).

Opcjonalny patch AM (tylko plik użytkownika, CLI `PATCH AM BEGIN/DATA/END/CLEAR/STATUS`, NVS `am_patch`) może być pobrany przy starcie AM/LW. Bez niego radio zostaje przy stock `POWER_UP 0x11`. PCSK-225 nadal wymaga patcha SSB; sloty się nie mieszają. Zakładka **Wgrywanie** i skrót w monitorze przyjmują ten sam plik użytkownika i wysyłają `PATCH AM BEGIN/DATA/END`. Repozytorium nie zawiera patcha AM.

Stock tor SSB ustawia `AUDIOBW=1` (2,2 kHz). Ton pośredni zegara jest około 989 Hz, więc mieści się w tym ustawieniu stock. `AUDIOBW=4` to filtr pasmowy 250–750 Hz i nie przepuściłby tego tonu; firmware go nie wybiera. `AUDIOBW=0` (1,2 kHz) i `AUDIOBW=5` (500–1500 Hz) też obejmują 989 Hz według tabeli AN332; na radiu tego nie sprawdzono. Patch V2 ma własny demodulator i własne filtry; tych filtrów nie ma w repozytorium i nie sprawdzono na radiu, czy V2 przepuszcza 989 Hz. Zalecenie domyślnego patcha zostaje bez zmian. Porównanie stock / V1 / V2 opisuje [`doc/SI4732_PATCH_COMPARE.md`](SI4732_PATCH_COMPARE.md).

---

## 6b. Tryby USB Plug & Play (TinyUSB, Windows + Linux + macOS bez sterowników)

| Tryb na LCD | Komenda | VID:PID / nazwa urządzenia | Co widzi komputer |
| --- | --- | --- | --- |
| **`Monitor`** (domyślny po świeżym wgraniu) | `USB MODE MONITOR` | `303A:4001` „PCSK-225 Monitor” | Port CDC-ACM: CLI, telemetria (`ATS`, `STS`, `FRM`, `NET`, `CFG`), patch SSB, strumień `AUD` |
| **`Zegar NTP`** (sam po wgraniu patcha SSB) | `USB MODE NTP` (alias `USB MODE TIME`) | `303A:4002` „PCSK-225 Zegar NTP” | **Karta sieciowa USB-NCM** (`UsbNcm Host Device` w Windows 10/11 — MS OS 2.0 `WINNCM`, bez sterowników; `cdc_ncm` w Linux) z radiem pod **`192.168.7.1`**: NTP Stratum 1 (`UDP:123`) i panel `http://192.168.7.1/` |
| **`Własny`** (opcjonalny, domyślnie nieużywany) | `USB MODE CUSTOM`, `USB CUSTOM …` | `303A:4003` „PCSK-225 Wlasny …”, serial `<MAC>K<maska>` | Composite (IAD) z checkboxów: **`NTP + WWW`** (USB-NCM `192.168.7.1`), **`Radio (Audio)`** (mikrofon UAC1 `16 kHz / 16 bit / mono`: w `PCSK-225` z wyciętym gwizdem nośnej `988,7 Hz`, w `Jedynka AM` czyste AM), **`Czas (NMEA)`** (port COM: `$GPZDA` + `$GPRMC` co 1 s) |

> Do wgrania patcha SSB przez Web Serial albo do pracy z CLI zawsze możesz wrócić do **`Monitor`**: `Menu Projektu → Tryb USB → Monitor`, przycisk **„Tryb Monitor”** na `http://192.168.7.1/`, albo przytrzymaj pokrętło przy włączaniu zasilania.

**Tryb `Własny` — checkboxy w menu i limity ESP32-S3:**

- W trybach `Monitor` i `Zegar NTP` w `MENU PROJEKTU` **nie ma żadnych dodatkowych checkboxów USB**. Dopiero po zatwierdzeniu `Tryb USB: Własny` pod nim pojawiają się `USB: NTP + WWW` `[✓]`, `USB: Radio (Audio)` `[✓]`, `USB: Czas (NMEA)` `[ ]` (domyślna maska `NTP + Radio`); każdy edytujesz dwuklikiem (klik → obrót `WYŁ ↔ WŁ` → klik zapisuje maskę w NVS i restartuje USB; długie przytrzymanie anuluje).
- Kontroler USB-OTG FS w ESP32-S3 ma oprócz EP0 **4 endpointy IN** (4 FIFO nadawcze, razem 1 KB FIFO): `NTP` zajmuje 2, `Radio` 1, `NMEA` 2. **`NTP + Radio + NMEA` (5 IN) się nie mieści** — włączenie `NMEA` przy `NTP + Radio` wyłącza `NTP`, a włączenie `NTP` (albo `Radio` przy `NTP + NMEA`) wyłącza `NMEA`. Radio nie może zostać samo (bez `NTP` / `NMEA` komputer nie miałby jak przełączyć trybu), więc ostatniej z tych dwóch funkcji nie da się wyłączyć. Działające zestawy (maski): `NTP` (1), `NTP + Radio` (3), `NMEA` (4), `NTP + NMEA` (5), `Radio + NMEA` (6).
- Sprawdzone na Windows 11 ARM64: `NTP + Radio` → `UsbNcm Host Device` + `Mikrofon (PCSK-225 Radio 16 kHz)`, `Radio + NMEA` → mikrofon + `Urządzenie szeregowe USB (COMx)` (`$GPZDA`/`$GPRMC`), `NTP + NMEA` → `UsbNcm` + COM (`ping`, `w32tm` i NMEA jednocześnie); bez wykrzykników, `adc_ovf=0`, `adc_miss=0`. Każda maska ma własny serial USB (`<MAC>K3`…), NCM zawsze `bFirstInterface = 0` z MS OS 2.0 `WINNCM`.
- Audio UAC1: bufor `512 ms` (8 kHz, alokowany dopiero przy pierwszym otwarciu mikrofonu) startuje z zapasem `250 ms`, więc dłuższe przebiegi dekodera PCSK-225 nie robią przerw w dźwięku; `USB STATUS` pokazuje `uac_stream`, `uac_drop`, `uac_underrun`.
- CLI (port Monitor albo port NMEA): `USB MODE CUSTOM`, `USB CUSTOM NTP AUDIO`, `USB CUSTOM NMEA+RADIO`, `USB CUSTOM MASK 1|3|4|5|6`, `USB STATUS`. HTTP: `POST /api/usb?mode=custom&mask=ntp,audio`.

**6c. Zegar Windows z radia (`192.168.7.1`):**

- **Skrypt na dwuklik:** [`tools/windows-ntp-usb.cmd`](../tools/windows-ntp-usb.cmd) (do pobrania też ze strony: [`/tools/windows-ntp-usb.cmd`](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/tools/windows-ntp-usb.cmd)) sam poprosi o uprawnienia Administratora (okno UAC) i pokaże menu: `[1]` ustaw zegar Windows na ATS-Mini V4 i zsynchronizuj teraz, `[2]` sprawdź połączenie i różnicę czasu (`ping` + `w32tm /stripchart`), `[3]` otwórz panel WWW, `[4]` przywróć `time.windows.com`, `[0]` zakończ. Z wiersza poleceń: `windows-ntp-usb.cmd set|check|panel|reset`.
- **Bez skryptu (same kliknięcia):** *Panel sterowania → Zegar i region → Data i godzina* (`timedate.cpl`) → zakładka **„Czas z Internetu”** → **„Zmień ustawienia…”** → wpisz `192.168.7.1` → **„Aktualizuj teraz”** → **OK**.
- **Dla zaawansowanych (CMD jako administrator):** `w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update`, `w32tm /resync /force`, test `w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3`; powrót: `w32tm /config /manualpeerlist:"time.windows.com,0x9" /syncfromflags:manual /reliable:no /update`. **Linux (`chrony`, jeszcze nie testowane na sprzęcie — podobnie jak macOS):** `echo 'server 192.168.7.1 iburst' | sudo tee /etc/chrony/conf.d/eczas.conf && sudo systemctl restart chrony && chronyc sources -v`.
- **Bez przejęcia internetu:** DHCP radia (`192.168.7.2…9/24`) nie wysyła bramy (router) ani DNS — komputer nie dostaje trasy domyślnej przez radio.
- **Wi-Fi WYŁ:** USB-NCM nie włącza radia Wi-Fi, więc `ADC2`/`IO11` odbiera 225 kHz bez przerw (`ovf=0`). Po `WIFI ON` (menu LCD lub `POST /api/wifi?on=1`) działają oba interfejsy; `WIFI OFF` nie zatrzymuje serwera USB. Wolna sterta (sprzęt, v3.1): ~60 KB przy USB-NCM + Wi-Fi WYŁ (~58 KB w `Własny` NTP + Radio); przy USB-NCM + SoftAP v3.0 miało ~26 KB, a v3.1 dokłada ~1,5 KB statycznych buforów UAC1 (pierścień audio 8 KB powstaje dopiero po otwarciu mikrofonu, a przy Wi-Fi WŁ `ADC2` i tak jest wstrzymane).
- **Panel / API:** `GET /api/status` (`fix`, `stratum`, `ntp`, `cnr_db`, `rssi_dbuv`, `adc_ovf`, `heap_free`, `usb_ip`, `usb_custom_mask`, `usb_funcs`, `radio`, `patch`, `am_patch`, `patch_crc`, `am_patch_crc`, `patch_bytes`, `am_patch_bytes`…). Pusty slot ma CRC `00000000` i `0` bajtów. Panel NTP pokazuje CRC i liczbę bajtów wgranego slotu obok `TAK` / `NIE`, a także zasilanie USB albo baterię w mV oraz stan SI4732. `GET /api/usb`, `POST /api/usb?mode=monitor|ntp|custom|boot[&mask=…]`, `POST /api/wifi?on=0|1`, `POST /api/radio?mode=eczas|am` (tryb odbiornika `PCSK-225` / `Jedynka AM`). Panel ma przyciski `Monitor` / `Zegar NTP` / `Własny` z checkboxami funkcji, `BOOTLOADER`, `Wi-Fi` i `PCSK-225` / `Jedynka AM`. Tego panelu nie sprawdzono ponownie na radiu.
- **Powrót do `Monitor`:** przycisk na panelu, `curl -X POST "http://192.168.7.1/api/usb?mode=monitor"`, `USB MODE MONITOR` na porcie NMEA trybu `Własny`, `Tryb USB` w menu LCD lub pokrętło wciśnięte przy włączaniu. **BOOT:** `POST /api/usb?mode=boot` albo `Tryb wgrywania (BOOT)` w `MENU PROJEKTU` (ROM `303A:1001`).
- **Starsze ustawienie z v2.2 w NVS** (`Czas NMEA` / `Radio+Czas`) uruchamia się jako `Zegar NTP`, `Radio (Audio)` jako `Własny` (`NTP + Radio`).

---

## 7. Komendy USB-Serial (port CDC-ACM; prędkość dowolna, np. 115200)

Poza standardowymi komendami `STATUS` i `WIFI ON/OFF/SET`, firmware ATS-Mini V4 obsługuje:

| Komenda | Działanie |
| --- | --- |
| `ATS` | Wypisuje linię telemetrii `ATS mode=... freq=... bfo=... rssi=... snr=... antcap=... antcap_rd=... vol=... spk=... bl=... rot=0\|180 vbat=... pct=... patch=... am_patch=... patch_crc=... am_patch_crc=... patch_bytes=... am_patch_bytes=... panel=... adc=... wifi_pause=... sync_win=0\|1 sync_rem=<s> usb_mode=... usb_cust=... lang=pl\|en\|zh`. `patch_crc` i `am_patch_crc` to CRC-32 wgranego slotu, albo `00000000` gdy slot jest pusty. `patch_bytes` i `am_patch_bytes` to liczba bajtów slotu, albo `0` gdy slot jest pusty. `am_on=1` oznacza, że SI4732 właśnie używa wgranego patcha AM; `am_on=0` oznacza, że slot AM nie jest aktywny. Web Monitor dopisuje `aktywny` albo `nieaktywny` przy wgranym slocie AM, gdy linia ma `am_on=`. Panel NTP pokazuje to samo z pola `am_on` w `/api/status`. Panel NTP dopisuje `aktywny` albo `nieaktywny` przy wgranym slocie SSB z pola `ssb_on`. Tego odczytu na panelu NTP nie sprawdzono na radiu. `ssb_on=1` oznacza, że SI4732 właśnie używa wgranego patcha SSB; `ssb_on=0` oznacza, że patch SSB nie jest aktywny. Web Monitor dopisuje `aktywny` albo `nieaktywny` przy wgranym slocie SSB, gdy linia ma `ssb_on=`. Starsza linia bez `ssb_on=` zostawia pigułkę SSB bez tego dopisku. Tego dopisku w Monitorze nie sprawdzono na radiu. Ekran zegara, gdy nie ma jeszcze czasu, a patch SSB jest wgrany i nieaktywny, pokazuje `Patch SSB wgrany, ale nieaktywny`. W menu tryb PCSK-225 jest wtedy bursztynowy, a nie cyjanowy. Tego komunikatu nie sprawdzono na radiu. Ekran anteny dopisuje `ON` przy wgranym slocie SSB albo AM, gdy ten slot jest aktywny. Audyt i18n potwierdza, że linia z `ON` mieści się na LCD 320 px. Tego dopisku nie sprawdzono na radiu. Starsza linia bez `am_on=` zostawia sam CRC i liczbę bajtów. Starsza linia bez `ssb_on=` zostawia podgląd LCD przy trybie PCSK-225, wgranym patchu SSB i odpowiedzi SI4732. Web Monitor pokazuje CRC i liczbę bajtów obok wgranego slotu, a także zasilanie USB z `usb=` i stan SI4732 z `si4732=`. Starsza linia bez tych pól zostawia pigułkę SI4732 jako `—`, a zasilanie USB nadal ocenia po napięciu od 4300 mV. Tego odczytu w Monitorze nie sprawdzono na radiu. Symulator używa przykładowego CRC `A1B2C3D4` i `15832` bajtów, gdy przełącznik patcha SSB jest włączony. Przełącznik patcha AM jest domyślnie wyłączony; po włączeniu pokazuje przykładowe `01020304` i `8840` bajtów. Slot AM jest aktywny w trybie Jedynka AM i na falach długich. Zegar PCSK-225 nadal używa patcha SSB, a fallback bez patcha SSB zostaje przy stock AM. Przełącznik `SI4732 odpowiada` pozwala pokazać ekran anteny bez odpowiedzi układu: wtedy nie ma SSB ani dekodowania PCSK-225. Podgląd LCD na stronie wgrywania pokazuje ekran `Strojenie Anteny` z przykładowym CRC i liczbą bajtów. Po odczycie z radia pokazuje CRC i liczbę bajtów z telemetrii albo z `PATCH STATUS`, a także BFO, RSSI, SNR, poziom ADC, nazwę panelu, okno nasłuchu, zasilanie USB, stan SI4732, obrót, jasność i język LCD z linii `ATS` oraz CNR, IF i stan synchronizacji z linii `STS`. Tego podglądu nie sprawdzono na radiu |
| `RADIO AM` | Tryb Polskie Radio Jedynka `225 kHz AM` (działa bez patcha SSB) |
| `RADIO ECZAS` | Tryb zegara atomowego PCSK-225 (`224 kHz USB`) (wymaga patcha SSB w NVS) |
| `RADIO LW [kHz]` | Ręczne strojenie fal długich (`153..279 kHz`) |
| `BFO <Hz>` | Ustawienie odstrojenia BFO (`-16000..+16000 Hz`, domyślnie **`-11 Hz`** → `989 Hz ≈ 988,70 Hz`) |
| `VOL <0..63>` | Ustawienie głośności SI4732 |
| `SPK ON\|OFF` | `Głośnik wewnętrzny: WŁ / WYŁ` (wzmacniacz `IO10`; domyślnie WYŁ) |
| `BL <10..100>` | Jasność podświetlenia LCD w procentach |
| `ROT 0\|180` | Obrót ekranu LCD na żywo (`0°` lub `180°`, zapisywany automatycznie w NVS) |
| `LANG PL\|EN\|ZH` | Język ekranu LCD (`Polski` / `English` / `中文`, wielkość liter dowolna; także `POLSKI`, `ENGLISH`, `CN`, `ZH-CN`); zapis w NVS (`ats_cfg` v4). Samo `LANG` wypisuje `LANG lang=pl\|en\|zh` |
| `CFG RESET` | Kasuje zapisane ustawienia z NVS (`ats_cfg`) i przywraca domyślne wartości |
| `ANT TUNE` / `ANT TUNE V` | Auto-strojenie anteny: skan `ANTCAP` `SI4732` (zgrubny + dokładny wokół maksimum `RSSI`, `SNR` rozstrzyga remisy) i porównanie z `AUTO`; ręczne `ANTCAP` zostaje zapisane w NVS tylko, gdy bije `AUTO` o `≥ 1 dB RSSI` (lub `+2 dB SNR`). Wynik: `ANT TUNE done best_antcap=... rssi=... snr=... (auto_rssi=... auto_snr=... auto_rd=...) -> AUTO kept\|antcap=...`; `V` wypisuje każdy punkt (`ANT PT ...`). `AM` ≈ `13 s` (46 pkt), `SSB` ≈ `16 s` (26 pkt, wolniejsze `RSSI` patcha) |
| `ANT STOP` / `ANT` / `ANT SWEEP <lo> <hi> <krok> [settle_ms]` | Przerwanie skanu (przywraca poprzednie `ANTCAP`), status, diagnostyczny przegląd liniowy bez zapisu |
| `ANTCAP AUTO\|<0..6143>` | Ręczne `ANTCAP` (`0`/`AUTO` = automatyczny dobór przez `SI4732`, `1..6143` = `7 pF + 95 fF × N`); zapis w NVS (`ats_cfg` v4; stare v2 wczytują się z `AUTO`) |
| `VIEW [CLOCK\|RADIO\|ANT\|ECZAS\|MENU\|CAL]` | Przełączenie ekranu LCD (`Zegar Atomowy`, `PR Jedynka`, `Strojenie Anteny`, `Zakładka PCSK-225`, `Menu Projektu`, `Kalibracja czasu`) |
| `LOC [JO92AA]` | Odczyt albo ustawienie lokalizatora Maidenhead; przelicza szerokość i długość. Sześcioznakowy lokator to pole około 5,6 × 4,6 km, w rogu do około 12 µs błędu drogi. To przybliżenie. Do poprawki zegara podaj `LAT` i `LON` |
| `LAT [52,2418\|52.2418]` / `LON [21,0456\|21.0456]` | Odczyt albo ustawienie współrzędnych odbioru (przecinek albo kropka) |
| `DELAY <analog_us> [prop_us\|AUTO]` | Opóźnienie analogowe i propagacyjne w µs; `AUTO` liczy propagację z lokalizacji |
| `PPM` | `PPM ppm=<ESP32> +/-<niepewność> si=<SI4732> si_unc=unmeasured loop_phase_ns=<faza pętli> src=<PCSK-225\|holdover\|unset> age_s=<wiek>`: `ppm` to dryf zegara próbkowania ESP32 względem PCSK-225, z niepewnością 1 sigma z reszt dopasowania. Sąsiednie ramki są skorelowane, bo demodulator oddaje `t0` z prostej przez ostatnie ramki, więc dodatnia autokorelacja reszt powiększa tę niepewność. `loop_phase_ns` to różnica zegara wyjściowego i własnego modelu, a nie błąd UTC i nie błąd kwarcu. `si` to błąd oscylatora `SI4732`. Niepewność `si` nie była mierzona. Nominalne IF to `225000 - tune_hz + bfo_hz`. Dodatnie `si` = za szybki oscylator SI. Znak BFO nie był sprawdzany na żywym radiu. Niepewność nie jest pomiarem na sprzęcie |
| `LOG` / `LOG ON` / `LOG OFF` | Jedna linia `CSV,sample=...,local_ns=...,loop_phase_ns=...,ppm=...,si=...,temp_c=...,cnr_db=...,loop=...,patch_crc=...,am_patch_crc=...` albo ciągły zapis przy telemetrii. `patch_crc` i `am_patch_crc` to CRC-32 wgranego patcha, albo `00000000` gdy slot jest pusty. `temp_c=nan`, gdy czujnik układu nie odpowiada. Skrypt `tools/adev.py` liczy z takiego logu ADEV, TDEV i jitter peak-to-peak fazy pętli, z czasem lokalnym w ns i numerem próbki. To opis pętli, nie stabilności zegara i nie pomiar na sprzęcie |
| `GROUND [<ns> [unc_ns]]` | Osobna poprawka fali przyziemnej w ns. Domyślnie `0`, a niepewność jest `unmeasured`, dopóki nie zostanie podana. Nie jest ukrytą stałą |
| `PATCH STATUS` / `PATCH CLEAR` | `PATCH status loaded=0\|1 bytes=<n> crc=<CRC-32> active=0\|1`. `active=1`, gdy SI4732 właśnie używa wgranego patcha SSB. `PATCH AM STATUS` dopisuje `active=0\|1`: `1`, gdy SI4732 właśnie używa wgranego patcha AM. Starszy Monitor bez tego pola nadal czyta CRC i liczbę bajtów. Web Monitor ustawia dopisek `aktywny` albo `nieaktywny` z tego pola. Tego pola w `PATCH STATUS` nie sprawdzono na radiu. `CLEAR` opróżnia slot w RAM od razu, kasuje NVS w zadaniu UI i radio odpowiada `PATCH ok cleared` albo `PATCH AM ok cleared`. Web Monitor po połączeniu pyta o oba statusy, pokazuje odpowiedź i ustawia pigułki CRC oraz liczbę bajtów z tej odpowiedzi, z zapisu i z usunięcia. Po zapisie i po usunięciu pyta ponownie o status: pigułka się aktualizuje, a potwierdzenie zostaje, dopóki zapisany CRC, liczba bajtów albo stan po usunięciu się zgadza. Tego zapytania nie sprawdzono na radiu |
| `USB MODE MONITOR\|NTP\|CUSTOM` (aliasy `TIME`, `WLASNY`, `0\|1\|2`) | Zmiana trybu USB Plug & Play (zapis w NVS + restart USB z nowym PID) |
| `USB CUSTOM <NTP\|AUDIO\|NMEA …>` / `USB CUSTOM MASK 1\|3\|4\|5\|6` | Funkcje trybu `Własny` (np. `USB CUSTOM NTP AUDIO`, `USB CUSTOM NMEA+RADIO`) + przełączenie w `Własny`; `NTP AUDIO NMEA` i samo `AUDIO` → `ERR USB CUSTOM …` |
| `USB STATUS` | `USB mode=monitor\|ntp\|custom pid=0x400x vid=0x303A profile=CDC-ACM\|CDC-NCM\|NCM+UAC1\|… cdc=0\|1 ncm=0\|1 uac=0\|1 nmea=0\|1 mask=<1..6> ip=192.168.7.1\|- product="..."` (+ `uac_stream=… uac_drop=… uac_underrun=…` z Radiem) |
| `BOOTLOADER` | Restart do bootloadera ROM USB (`303A:1001`) — wgrywanie w Web Flasherze |

---

## 8. Rozwiązywanie problemów (checklista)

- **Wskaźnik `IO11 ADC` pokazuje `0%` w widoku diagnostycznym:**
  1. Zwiększ głośność `VOL` w radiu (np. na `45`).
  2. Sprawdź ciągłość połączenia od punktu poboru audio (gniazdo 3,5 mm `L` lub SI4732 Pin 1) przez rezystor `1 kΩ` do **Pin 19 (`IO11`)**.
  3. Jeśli używasz **Wariantu A** (gniazdo 3,5 mm), upewnij się, że masz podłączone wszystkie 3 elementy pasywne (`C1 100 nF`, `R1 10 kΩ` do `+3V3`, `R2 10 kΩ` do `GND`) i że `SPK` lub tor słuchawkowy nie jest wyciszony.
- **Ekran jest odwrócony lub ma dziwne kolory:** firmware automatycznie odczytuje identyfikator sterownika (`RDDID 0x04`) przy starcie i dobiera tablicę inicjalizacyjną dla **GC9307 (`0x009307`)**, **ST7789-HG (`0x858552`)** lub standardowego **ST7789V**. Typ wykrytego panelu widać na ekranie diagnostycznym oraz w linii `ATS ... panel=...`.
- **Dlaczego po włączeniu `WIFI ON` zatrzymuje się dekoder PCSK-225?**
  W układzie **ESP32-S3** przetwornik **`ADC2`** (`IO11 / ADC2_CH0`) nie może sprzętowo pracować równocześnie z radiem Wi-Fi (wszystkie piny `ADC1` na ATS-Mini V4 są już zajęte przez enkoder, LCD i baterię). Dlatego po wydaniu `WIFI ON` firmware bezpiecznie wstrzymuje `ADC2` (na LCD widać `Wi-Fi WŁ`), a po `WIFI OFF` automatycznie wznawia próbkowanie **`8 kS/s` (RTC oneshot ISR)** na `IO11` wraz z czystym resetem bazy czasu i demodulatora. Nie musisz jednak wyłączać Wi-Fi, aby zegar był aktualny: co godzinę o **`xx:57:00`** odbiornik sam na maks. 3 minuty wstrzymuje Wi-Fi i nasłuchuje ramki PCSK-225 (`NASŁUCH CZASU`), po czym wznawia serwer HTTP/NTP.
- **Router pokazuje nieznane urządzenie `espressif`:** od wersji `v2.1.2` ATS-Mini V4 zgłasza się w DHCP jako **`eczas-ats-mini-serwer`** (a własny punkt dostępowy ma tę samą nazwę). Jeśli nadal widzisz starą nazwę, wgraj najnowszy firmware i ponownie włącz Wi-Fi.
- **Słaby odbiór 225 kHz (RSSI < 20 dBµV):** antena teleskopowa słabo odbiera fale długie — podłącz prostą antenę ferrytową na SMA (sekcja 4) i odsuń radio od zasilacza laptopa/monitora.

---

## Rozkład wyprowadzeń ATS-Mini V4 (zweryfikowany sprzętowo)

| Funkcja | GPIO ESP32-S3 | Uwagi |
| --- | --- | --- |
| **Audio ADC Mod (PCSK-225)** | **`GPIO11`** (**Pin 19**, `ADC2_CH0`) | Wolny pad (5. od lewej na dolnej krawędzi WROOM-1) |
| **Zasilanie sekcji RF/LCD (`PIN_POWER_ON`)** | `GPIO15` | Stan `1` włącza LDO 3,3 V dla SI4732 i LCD |
| **SI4732 Reset / I2C SCL / SDA** | `GPIO16` / `GPIO17` / `GPIO18` | Adres I2C `0x11` (fallback `0x63`) |
| **Audio Mute / Wzmacniacz głośnika (`AMP_EN`)** | `GPIO3` / `GPIO10` | `GPIO3=0` odmutowanie, `GPIO10=1` włącza głośnik |
| **LCD i80 8-bit (`RST/CS/DC/WR/RD/BL`)** | `5 / 6 / 7 / 8 / 9 / 38` | `D0..D7 = GPIO 39, 40, 41, 42, 45, 46, 47, 48` |
| **Enkoder (`ENC_B / ENC_A / ENC_SW`)** | `GPIO1` / `GPIO2` / `GPIO21` | Kwadratura + przycisk aktywny stanem niskim |
| **Pomiar baterii (`VBAT_MON`)** | `GPIO4` (`ADC1_CH3`) | Bez konfliktu z `ADC2` |
| **USB-Serial / JTAG** | `GPIO19` / `GPIO20` | Natywne złącze USB-C |
