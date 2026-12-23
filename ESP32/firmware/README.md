# Firmware — ATS-Mini V4 & Seeed Studio XIAO ESP32-S3 (ESP-IDF 5.5.3)

Firmware w środowisku PlatformIO `framework = espidf` (czysty ESP-IDF 5.5.3, bez Arduino) wspierający **dwa cele sprzętowe** z tej samej bazy kodu DSP (`ESP32/core/` + `ESP32/app/`):

1. **`[env:ats_mini_esp32s3]` (⭐ cel główny, polecany):** kieszonkowe radio **ATS-Mini V4** (`ESP32-S3-WROOM-1`, `SI4732-A10` po I2C, ekran 8-bit i80 `320×170` z auto-detekcją `ST7789`/`GC9307`, enkoder `IO1/IO2/IO21`, bateria `IO4`, `8 kS/s` GPTimer + potokowy odczyt RTC `SENS` na `Pin 19 = IO11 / ADC2_CH0`, CPU `240 MHz` przez `sdkconfig.defaults.ats_mini`, wymagany do zegara lokalny patch SSB w NVS; **przetestowany na fizycznym ATS-Mini V4** — synchronizacja PCSK-225 `OK_RS` / `FIX`). Zobacz **[`doc/ATS_MINI.md`](../../doc/ATS_MINI.md)**.
2. **`[env:seeed_xiao_esp32s3]` (cel DIY / stacjonarny):** moduł **Seeed Studio XIAO ESP32-S3** (płytki **Rev 2.2 KiCad 10** `HEAD` + `MAIN`: `ADC1_CH0 / GPIO1`, heterodyna LO LEDC, wyjście audio PWM `D2/GPIO3`, sprzętowy 1PPS GPTimer, dedykowany `UART_NUM_1` NMEA, 4 LED). Zobacz **[`doc/START.md`](../../doc/START.md)**.

> **Chcesz po prostu wgrać firmware bez kompilowania?**
> - **1 klik w przeglądarce (Chrome / Edge — ATS-Mini V4 domyślnie):** <https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/>
> - **1 komenda z terminala (pobiera gotowy obraz z GitHub Releases):**
>   - Windows (PowerShell): `.\tools\flash.ps1` *(ATS-Mini V4)* lub `.\tools\flash.ps1 -Board xiao` *(XIAO)*
>   - Linux / macOS (Bash): `./tools/flash.sh` *(ATS-Mini V4)* lub `./tools/flash.sh --board xiao` *(XIAO)*
> - **Przewodnik główny (ATS-Mini V4):** [`doc/ATS_MINI.md`](../../doc/ATS_MINI.md) · **Poradnik DIY (XIAO):** [`doc/START.md`](../../doc/START.md)

---

## Architektura oprogramowania

Komponenty [`ESP32/core/`](../core/) i [`ESP32/app/`](../app/) są dołączane jako niezależne komponenty ESP-IDF bez żadnych nagłówków FreeRTOS/ESP-IDF. Jedyną warstwą wywołującą API ESP-IDF jest HAL w katalogu [`src/`](src/).

Przypięta wersja platformy: **`espressif32@6.13.0`**, która dostarcza `framework-espidf` 3.50503.0 (**ESP-IDF 5.5.3**) z obsługą `adc_continuous`, LEDC oraz GPTimer (szczegóły w [`ESP32/NOTES.md`](../NOTES.md)).

- **`dsp_task` (rdzeń 1)** uruchamia demodulator 225 kHz. Jego callbacki wyłącznie kopiują zdarzenia DCD, ramek i statystyk do statycznej kolejki.
- **`app_task` (rdzeń 0)** jest jedynym wątkiem wywołującym `eczas_app_*`. Przetwarza kolejkę zdarzeń, gdy do kolejnego zbocza 1PPS, LED lub zmiany stanu FIX pozostaje co najmniej 50 ms (oraz tuż po wysłaniu ramki NMEA), dzięki czemu dekodowanie ramki nie wprowadza jittera impulsu 1PPS ani znaku `$`. W stanie oczekiwania blokuje się na `xQueuePeek` / `vTaskDelay`, dbając o watchdog rdzenia 0 (`CONFIG_FREERTOS_HZ=1000` jest wymuszane podczas kompilacji).
- `hal_pps_schedule` oraz `pps_on_alarm` współdzielą spinlock `s_pps_mux`, co gwarantuje czyste rozbrojenie nieaktualnego alarmu i synchroniczne przełączanie wyjścia 1PPS oraz diody LED4 (`D4`) w pojedynczym zapisie rejestru GPIO banku 0 (`W1TS` / `W1TC`).
- **Opt-in serwer Wi-Fi + HTTP + NTP Stratum 1 na rdzeniu Core 0 (`wifi_server.c` + `net_proto.c`):** Bluetooth jest wyłączony, a **Wi-Fi pozostaje domyślnie WYŁĄCZONE przy starcie** (`CONFIG_ECZAS_WIFI_DEFAULT_ON=n`), aby zapewnić pełną ciszę RF na 225 kHz. Po włączeniu komendą USB-Serial (`WIFI ON` lub `WIFI SET <ssid> <haslo>`) radio uruchamia się z obniżoną mocą TX **11 dBm** (`CONFIG_ECZAS_WIFI_TX_POWER_DBM=11`, `esp_wifi_set_max_tx_power(44)`) i udostępnia na rdzeniu 0:
  - `GET /` — polski panel WWW z czasem UTC/PL, statusem `FIX`/`DCD`/`FRM`/`CNR` i odtwarzaczem `<audio src="/radio.wav">`,
  - `GET /api/status` — JSON z telemetrią odbiornika, statusem sieci, nazwą urządzenia (`"hostname"`), parametrami okna nasłuchu (`"auto_sync"`, `"sync_window_min":57`, `"sync_window_dur_s":180` na ATS-Mini V4) slotami patcha (`patch_crc`, `am_patch_crc`, `patch_bytes`, `am_patch_bytes`, `ssb_on`, `am_on`) oraz zasilaniem ATS-Mini V4 (`usb_power`, `si4732_ok`, `vbat_mv`). `ssb_on` jest prawdziwe, gdy SI4732 właśnie używa wgranego patcha SSB. `am_on` jest prawdziwe, gdy SI4732 właśnie używa wgranego patcha AM. Pusty slot ma CRC `00000000` i `0` bajtów,
  - `GET /radio.wav` — asynchroniczny ciągły strumień 8 kHz 16-bit mono PCM zasilany bezblokadowym buforem kołowym SPSC (`pcm_ringbuf_t`, 4096 próbek) z rdzenia Core 1,
  - `UDP:123` — lokalny **serwer NTP Stratum 1 (RFC 5905)** z identyfikatorem referencyjnym `ECZ` (lub `Stratum 16 / INIT` przed uzyskaniem `FIX`).
  Tablica partycji [`partitions.csv`](partitions.csv) rezerwuje **2 MB** na partycję aplikacyjną `factory` (w 8 MB flash XIAO ESP32-S3) oraz 24 KB `nvs` do zapamiętywania poświadczeń Wi-Fi. Pin `PIN_ADC = GPIO1` należy do **`ADC1_CHANNEL_0`**, dzięki czemu nie występuje żaden konflikt sprzętowy z Wi-Fi na ESP32-S3. Komenda `WIFI OFF` zatrzymuje serwer NTP/HTTP i całkowicie wyłącza radio Wi-Fi.

- **Moduły specyficzne dla ATS-Mini V4 (`BOARD_ATS_MINI_V4=1`):**
  - `si4732_proto.{h,c}`, `ats_mini_font.{h,c}`, `ats_mini_ui.{h,c}` oraz `ats_mini_render.c` — czysty kod C bez zależności od ESP-IDF (w 100% testowany na hoście w `test_ats_mini.c` z ASan/UBSan, Clang `-Werror` i `cppcheck`): kodowanie komend `SI4732-A10`, parser `AM_RSQ_STATUS`, walidator `CRC-32` patcha SSB, wbudowana polska czcionka UTF-8 we Flash `.rodata` (pełne znaki `ĄĆĘŁŃÓŚŹŻąćęłńóśźż`), maszyna stanów enkodera dla 4 ekranów + dedykowanej **`Zakładki PCSK-225`** z graficznymi checkboxami (`Serwer HTTP + Wi-Fi`, `DNR`, `Audio USB`, `Głośnik`), krzywa LiPo i renderer paskowy RGB565 `320×170`.
  - `ats_mini_si4732.{h,c}` — sterownik I2C dla `SI4732-A10` (`0x11` z fallbackiem `0x63`), strojenie 225 kHz AM / 224 kHz USB SSB z BFO oraz bezpieczny zapis/odczyt **wyłącznie wgrywanych przez użytkownika** patchy SI4732 w NVS (`ssb_patch` oraz opcjonalnie `am_patch`). Repozytorium **nie zawiera** żadnych binariów ani nagłówków patcha; eksperymentalne patche społecznościowe też muszą pochodzić od użytkownika.
  - `ats_mini_lcd.{h,c}` — sterownik 8-bit i80 `esp_lcd_panel_io_i80` z automatycznym rozpoznawaniem panelu przez `RDDID (0x04)` (`GC9307`, `ST7789-HG`, `ST7789V`), podświetleniem PWM LEDC (`GPIO38`) i niskim zużyciem RAM dzięki renderowaniu w paskach `320×17` (zero wymagań PSRAM).
  - `ats_mini_board.{h,c}` — inicjalizacja zasilania (`GPIO15`), obsługa enkodera (`IO1/IO2/IO21`), pomiar baterii (`adc_oneshot` na `GPIO4 / ADC1_CH3`), odświeżanie LCD na Core 0 oraz koordynacja `ADC2_CH0` (`GPIO11`) z opcjonalnym Wi-Fi (`WIFI ON` czysto wstrzymuje `ADC2`, a `WIFI OFF` wznawia próbkowanie `8 kS/s` RTC oneshot ISR). Czysto-C planista `ats_sync_sched_*` (testowany na hoście i w parytecie C-vs-JS) co godzinę o `xx:57:00` na maks. 180 s wstrzymuje Wi-Fi + HTTP/NTP, wznawia `ADC2 (IO11)` i przywraca Wi-Fi po nowej zweryfikowanej ramce PCSK-225 lub o `xx:00:00`.

### Tryby USB (TinyUSB USB-OTG) — od `v3.1`: Monitor + Zegar NTP + Własny

Konsola USB-Serial/JTAG jest wyłączona (`CONFIG_ESP_CONSOLE_NONE=y`): wewnętrzny PHY USB (`GPIO19/20`) obsługuje **TinyUSB** (`espressif/tinyusb 0.21.0~6` z [`src/idf_component.yml`](src/idf_component.yml), konfiguracja w [`src/tusb/tusb_config.h`](src/tusb/tusb_config.h): `CFG_TUD_CDC=1`, `CFG_TUD_NCM=1`, `CFG_TUD_AUDIO=1`). Czysto-C logika (tablica trybów/PID, maska trybu `Własny` z budżetem endpointów ESP32-S3, migracja NVS z v2.2, parser komend CLI/HTTP, wyzwalacze 1200 baud / esptool, numer seryjny, MAC hosta, `$GPZDA` z `$GPRMC`, plan adresów `192.168.7.0/24`) jest w [`src/usb_mode_proto.{h,c}`](src/usb_mode_proto.c), tor audio UAC1 (upsampler ×2, notch 988,7 Hz, pierścień SPSC) w [`src/usb_audio_proto.{h,c}`](src/usb_audio_proto.c) — oba z testem CTest `usb_mode_proto`; deskryptory (+ BOS / MS OS 2.0 `WINNCM`, składany deskryptor trybu `Własny`), CDC, UAC1 i restart do bootloadera w [`src/usb_device.{h,c}`](src/usb_device.c), most TinyUSB NCM ↔ `esp_netif` (lwIP `ethernetif`, DHCP server bez bramy i DNS) w [`src/usb_net.{h,c}`](src/usb_net.c). Tryb jest zapisany w NVS `eczas_usb/usb_mode`, maska `Własny` w `eczas_usb/custom_mask` (świeży flash: `Monitor`, maska `NTP + Radio`; v2.2: `1`/`3` → `Zegar NTP`, `2` → `Własny`).

| Tryb | PID (`VID 0x303A`, `bcdDevice 0x0300`) | Deskryptor | Strumień |
| --- | --- | --- | --- |
| `MONITOR` (0) | `0x4001` „PCSK-225 Monitor”, serial `<MAC>` | CDC-ACM (IAD, itf 0+1, EP `0x81`/`0x02`/`0x82`), `bcdUSB 0x0200` | CLI + telemetria + `ESP_LOG` + `AUD` |
| `NTP` (1) | `0x4002` „PCSK-225 Zegar NTP”, serial `<MAC>NCM` | CDC-NCM (IAD, itf 0+1, NTB 2048 B), `bcdUSB 0x0201` + BOS MS OS 2.0 `WINNCM` | sieć `192.168.7.1/24`: NTP `UDP:123` + HTTP `:80` |
| `CUSTOM` (2) | `0x4003` „PCSK-225 Wlasny …”, serial `<MAC>K<maska>` | składany przy starcie: IAD{CDC-NCM itf 0+1} → IAD{UAC1 AC+AS} → IAD{CDC-ACM NMEA}; endpointy IN `0x81…0x84` w tej kolejności (OUT = numer IN), BOS/`WINNCM` tylko z NCM (`bFirstInterface = 0`) | maska `1` NTP, `3` NTP+Radio, `4` NMEA, `5` NTP+NMEA, `6` Radio+NMEA |

- **Limit ESP32-S3 OTG FS:** `dwc2_esp32.h` → `ep_in_count = 5` z EP0 (4 FIFO TX `DIEPTXF1..4`), FIFO 256 słów. NCM = 2 IN, UAC1 = 1 IN (ISO 34 B), CDC = 2 IN → `NTP + Radio + NMEA` (5 IN) jest odrzucane (`usb_custom_sanitize()` → `NTP + Radio`, `usb_custom_set()` zamienia NTP ↔ NMEA). Samo Radio też nie (brak kanału sterowania z komputera) → `NTP + Radio`. Zestaw `NTP + NMEA` (4 IN, ~160 z 256 słów FIFO) działa na Windows 11.
- **UAC1:** mikrofon `16 kHz / 16 bit / mono` (async ISO IN, `wMaxPacketSize 34`, Feature Unit mute + volume). W `PCSK-225` próbki ADC2 przechodzą przez notch `988,7 Hz` (Q 4), w `Jedynka AM` idą bez zmian. Pierścień 8 kHz (4096 próbek = 512 ms, 8 KB sterty alokowane przy pierwszym otwarciu strumienia) + upsampler ×2 w przerwaniu TinyUSB; start i każdy restart po niedoborze z zapasem 250 ms (przebieg dekodera potrafi zająć ~0,2 s).
- **NMEA (CDC):** `$GPZDA` (tylko przy fixie) + `$GPRMC` co sekundę; nieodczytane stare bajty są kasowane. Komendy (np. `USB MODE MONITOR`) działają też na tym porcie — odpowiedzi to linie bez `$`, reszta telemetrii jest wyciszona.

- **Ścieżka danych NCM:** wszystkie wywołania `tud_network_*` są w zadaniu TinyUSB. Ramka TX z wątku lwIP jest kopiowana do kolejki (8 ramek) i przekazywana przez `usbd_defer_func()`; RX kopiuje datagram do bufora `esp_netif_receive()` i od razu zwalnia NTB. Opóźnienie NTP na Windows 11: ~2 ms.
- **DHCP:** `gw=0.0.0.0`, `ESP_NETIF_ROUTER_SOLICITATION_ADDRESS=0`, `ESP_NETIF_DOMAIN_NAME_SERVER=0` i `CONFIG_LWIP_DHCPS_ADD_DNS=n` (`sdkconfig.defaults`) — komputer dostaje `192.168.7.2…9/24` bez trasy domyślnej i bez DNS.
- **Usługi:** HTTP + NTP z [`src/wifi_services.c`](src/wifi_services.c) mają właścicieli (`WIFI_SVC_OWNER_WIFI` / `_USB`): startują przy pierwszym, stopują dopiero po ostatnim — `WIFI OFF` nie zatrzymuje serwera USB. `esp_netif_init()` / `esp_event_loop_create_default()` są idempotentne (`eczas_netif_stack_init()`, `ESP_ERR_INVALID_STATE` = OK).
- **HTTP API:** `/`, `/api/status`, `GET /api/usb`, `POST /api/usb?mode=monitor|ntp|custom|boot[&mask=ntp,audio|1|3|4|5|6]`, `POST /api/wifi?on=0|1`, `POST /api/radio?mode=eczas|am` (jedyna droga do przełączeń bez portu COM).
- `BOOTLOADER`, 1200 baud (spadek DTR przy 1200), w trybie `MONITOR` także sekwencja esptool (DTR=0/RTS=1 → DTR=1/RTS=0 w < 1 s), `POST /api/usb?mode=boot` i `Tryb wgrywania (BOOT)` w menu ATS-Mini → ROM USB download (`303A:1001`).

- Awaryjnie: pokrętło ATS-Mini wciśnięte przy włączaniu lub `BOOT` (`GPIO0`) na XIAO trzymany 3 s w trakcie pracy → `MONITOR`.
- **XIAO ESP32-S3:** w trybie `Zegar NTP` też jest USB-NCM `192.168.7.1`, a fizyczny `UART1` (`D6`/`D7`) dalej wysyła NMEA + 1PPS.

### Komendy sterujące przez USB (port CDC-ACM TinyUSB)

#### A. Komendy dedykowane dla ATS-Mini V4 (`[env:ats_mini_esp32s3]`)

| Komenda | Działanie |
| --- | --- |
| `PATCH AM STATUS` | `PATCH AM status loaded=0\|1 bytes=<n> crc=<CRC-32> active=0\|1`. `active=1`, gdy SI4732 właśnie używa wgranego patcha AM. Tego odczytu nie sprawdzono na radiu |
| `ATS` | Wypisuje pełną linię telemetrii `ATS mode=... freq=... bfo=... rssi=... snr=... antcap=... antcap_rd=... vol=... spk=... vbat=... pct=... patch=... am_patch=... patch_crc=... am_patch_crc=... patch_bytes=... am_patch_bytes=... panel=... adc=... wifi_pause=... sync_win=0\|1 sync_rem=<s> usb_mode=monitor\|ntp\|custom usb_cust=<1..6>`. Pusty slot ma CRC `00000000` i `0` bajtów. Web Monitor pokazuje CRC i liczbę bajtów wgranego slotu. Tego odczytu nie sprawdzono na radiu |
| `RADIO AM` | Przełączenie na **Polskie Radio Jedynka 225 kHz AM** (działa od razu bez patcha SSB) |
| `RADIO ECZAS` | Przełączenie na tryb **PCSK-225 (224 kHz USB)** + BFO (wymaga własnego lokalnego patcha SSB w NVS) |
| `RADIO LW [kHz]` | Ręczne strojenie fal długich LW (`153..279 kHz`) |
| `BFO <Hz>` | Ustawienie odstrojenia BFO (`-2000..+2000 Hz`, domyślnie `+11 Hz`) |
| `VOL <0..63>` | Ustawienie głośności `SI4732-A10` |
| `SPK ON\|OFF` | `Głośnik wewnętrzny: WŁ / WYŁ` (wzmacniacz `GPIO10`; domyślnie WYŁ, bo zakłóca odbiór 225 kHz) |
| `BL <10..100>` | Jasność podświetlenia ekranu LCD (`GPIO38`, PWM w procentach) |
| `VIEW [CLOCK\|RADIO\|ANT\|ECZAS\|MENU\|CAL]` | Przełączenie ekranu LCD (`Zegar Atomowy`, `PR Jedynka`, `Strojenie Anteny`, `Zakładka PCSK-225`, `Menu Projektu`, `Kalibracja czasu`) |
| `LOC [JO92AA]` / `LAT …` / `LON …` / `DELAY <analog_us> [prop_us\|AUTO]` / `GROUND` / `PPM` / `LOG` | Kalibracja lokalizacji i opóźnień. `AUTO` liczy propagację na elipsoidzie WGS-84 ze współczynnikiem załamania i podaje wynik w ns. `GROUND` to osobna poprawka fali przyziemnej. `PPM` wypisuje ESP32 z niepewnością dopasowania, `SI4732`, offset fazy, źródło czasu i wiek synchronizacji. `LOG` zapisuje linię CSV. Domyślna lokalizacja: `52.24183 N, 21.00084 E` |
| `PATCH BEGIN <size> <crc32_hex>` / `PATCH DATA <hex>` / `PATCH END` | Strumieniowe wgranie lokalnego patcha SSB użytkownika do NVS (`ssb_patch`) z walidacją CRC-32 (Web Monitor). Alias: `PATCH SSB …`. Limit: wielokrotność 8 B, ramki `0x15`/`0x16`, max 16384 B |
| `PATCH STATUS` / `PATCH CLEAR` | Status lub usunięcie patcha SSB (`PATCH SSB STATUS` / `PATCH SSB CLEAR` — te same sloty). Po zapisie firmware wypisuje `PATCH ok saved_and_active bytes=<n> crc=<CRC-32>` albo `PATCH AM ok saved bytes=<n> crc=<CRC-32>`. Web Monitor porównuje CRC i liczbę bajtów z wysłanym plikiem, a późniejszy `PATCH STATUS` zostawia to potwierdzenie, chyba że zapisany CRC albo liczba bajtów się różni. Starsze firmware bez `bytes=` nadal potwierdza zapis. Tego porównania nie sprawdzono na radiu. Po usunięciu slot w RAM jest pusty od razu, a firmware wypisuje `PATCH ok cleared` albo `PATCH AM ok cleared`. Kasowanie NVS następuje w zadaniu UI |
| `PATCH AM BEGIN <size> <crc32_hex>` / `PATCH AM DATA <hex>` / `PATCH AM END <crc>` / `PATCH AM CLEAR` / `PATCH AM STATUS` | Opcjonalny patch AM użytkownika w NVS (`am_patch`). AM/LW: jeśli slot jest ważny, `POWER_UP` w trybie patcha i pobranie; w przeciwnym razie stock `POWER_UP 0x11`. Patch SSB nigdy nie jest stosowany w AM i odwrotnie |
| `ANT TUNE` / `ANT TUNE V` / `ANT STOP` | Auto-strojenie anteny (`MENU PROJEKTU` → **`Auto-strojenie ant.`**): skan `ANTCAP 1..6143` + porównanie z `AUTO`, zapis najlepszego ustawienia w NVS (`V` = każdy punkt) |
| `ANTCAP AUTO\|<0..6143>` | Ręczne `ANTCAP` `SI4732` (`0` = automatyczny dobór), zapisywane w NVS (`ats_cfg` v4) |
| `LANG PL\|EN\|ZH` | Język ekranu LCD i `MENU PROJEKTU` (`Polski` / `English` / `中文`, ostre glify CJK `11×10` w `.rodata`), zapis w NVS (`ats_cfg` v4, starsze v2/v3 → `Polski`); telemetria `ATS … lang=pl\|en\|zh` |

#### B. Komendy wspólne oraz dla Seeed Studio XIAO ESP32-S3 (`[env:seeed_xiao_esp32s3]`)

| Komenda | Działanie |
| --- | --- |
| `MODE TIME` / `MODE RADIO` | *(XIAO)* Przełączenie między wąskim IF zegara (`LO = 225,989 kHz`) a szerokim IF zegar + Polskie Radio Jedynka AM (`LO = 215,054 kHz`) |
| `AUDIO PIN ON\|OFF` | *(XIAO)* Włączenie / wyłączenie sprzętowego wyjścia PWM audio na `D2/GPIO3` (`J6 AUDIO_OUT`) |
| `AUDIO USB ON\|OFF` | Włączenie / wyłączenie strumienia audio `AUD <base64>` (8 kHz G.711 µ-law) przez USB-C (domyślnie WYŁ) |
| `DNR ON\|OFF` | Włączenie / wyłączenie filtra impulsowego (Noise Blanker) w DSP na kanale AM (domyślnie WYŁ) |
| `WIFI ON` / `WIFI OFF` | Włączenie (STA lub SoftAP: ATS-Mini V4 `eczas-ats-mini-serwer`, XIAO `eCzas-225kHz`; 11 dBm; nazwa hosta DHCP ustawiana przez `esp_netif_set_hostname()`) / całkowite wyłączenie radia Wi-Fi (domyślnie WYŁ; na ATS-Mini V4 automatycznie pauzuje/wznawia `ADC2`, a przy włączonym Wi-Fi co godzinę o `xx:57` otwiera maks. 3-minutowe okno nasłuchu czasu) |
| `WIFI SET <ssid> [haslo]` | Zapisanie sieci Wi-Fi w NVS i natychmiastowe połączenie (nazwy ze spacjami w cudzysłowie `"Moja Siec"`) |
| `USB MODE MONITOR\|NTP\|CUSTOM` (alias `TIME`, `WLASNY`) / `USB CUSTOM <NTP\|AUDIO\|NMEA …>` / `USB CUSTOM MASK 1\|3\|4\|5\|6` / `USB STATUS` / `BOOTLOADER` | Zmiana trybu USB Plug & Play (NVS + restart, nowy PID) / funkcje trybu `Własny` / bieżący profil USB z maską (`mask=`) / restart do ROM bootloadera |
| `WIFI STATUS` / `STATUS` | Wypisanie aktualnego stanu (`CFG ...`, `NET state=... host=eczas-ats-mini-serwer ssid=...`, a na ATS-Mini V4 również `ATS ...`) |

---

## Rozkład wyprowadzeń — ATS-Mini V4 (`[env:ats_mini_esp32s3]` — ⭐ cel główny)

| Sygnał | GPIO ESP32-S3 | Uwagi sprzętowe |
| --- | --- | --- |
| **Audio ADC Mod (`PIN_ADC_IN`)** | **`GPIO11`** (**Pin 19** WROOM-1) | `ADC2_CH0`, 12-bit, `8 kS/s` GPTimer + potokowy odczyt RTC `SENS` (ISR `~2,8 µs`, bufor 64 × 10 ms; 5. pad od lewej na dolnej krawędzi modułu) |
| **Zasilanie RF/LCD (`PIN_POWER_ON`)** | `GPIO15` | `1` = włącza LDO 3,3 V dla SI4732 i LCD (inicjalizowane jako pierwsze) |
| **SI4732 Reset / I2C SCL / SDA** | `GPIO16` / `GPIO17` / `GPIO18` | Reset aktywny stanem niskim; I2C `0x11` (fallback `0x63`) |
| **Audio Mute / Wzmacniacz (`AMP_EN`)** | `GPIO3` / `GPIO10` | `GPIO3=0` odmutowanie; `GPIO10=1` włącza wbudowany głośnik |
| **LCD i80 8-bit (`RST/CS/DC/WR/RD/BL`)** | `5 / 6 / 7 / 8 / 9 / 38` | `D0..D7 = GPIO 39, 40, 41, 42, 45, 46, 47, 48`; `RDDID (0x04)` auto-detekcja `ST7789`/`GC9307` |
| **Enkoder (`ENC_B / ENC_A / ENC_SW`)** | `GPIO1` / `GPIO2` / `GPIO21` | Kwadratura Gray-code + przycisk z pull-up (aktywny stanem niskim) |
| **Pomiar baterii (`VBAT_MON`)** | `GPIO4` | `ADC1_CH3`, dzielnik 1:2, odczyt co 2 s przez `adc_oneshot` (brak konfliktu z `ADC2`) |
| **USB (diagnostyka, NTP po USB-NCM, wgrywanie)** | `GPIO19` / `GPIO20` | USB-OTG TinyUSB (3 tryby Plug & Play: CDC-ACM Monitor, CDC-NCM Zegar NTP, Własny: NCM / UAC1 / CDC-ACM NMEA); bootloader ROM przez USB-Serial/JTAG `303A:1001` |

---

## Rozkład wyprowadzeń — Seeed Studio XIAO ESP32-S3 (`[env:seeed_xiao_esp32s3]` — cel DIY)

| Sygnał | Pin XIAO | GPIO | Opis |
| --- | --- | --- | --- |
| **ADC** | `D0` | `GPIO1` | `ADC1_CH0` (`ADC_CHANNEL_0`), 12-bit, tłumienie 12 dB, 40 kHz, ramki DMA TYPE2 po 400 próbek |
| **LO** | `D10` | `GPIO9` | LEDC low-speed (`LEDC_LOW_SPEED_MODE`), 1-bit, zegar APB 80 MHz, żądane 225 989 Hz |
| **1PPS** | `D8` | `GPIO7` | Impuls 100 ms HIGH z alarmu GPTimer (`J5` pin 3 przez rezystor `R26` 100 Ω) |
| **NMEA TX** | `D6` | `GPIO43` | `UART_NUM_1`, 8N1, domyślnie `115200` baud (konfigurowalne przez Kconfig `ECZAS_NMEA_BAUD`, `J5` pin 2) |
| **NMEA RX** | `D7` | `GPIO44` | `UART_NUM_1`, opcjonalne, z wewnętrznym podciągnięciem pull-up (`J5` pin 4) |
| **Diagnostyka** | USB-C | Native USB | USB-OTG TinyUSB: tryb `Monitor` (CDC-ACM) z buforowanym pierścieniem diagnostycznym, `CONFIG_ESP_CONSOLE_NONE=y` |
| **LED1 FRM** | `D1` | `GPIO2` | Stan wysoki — odebrana ramka (`D1` czerwona na płytce `MAIN` Rev 2.1) |
| **LED2 DCD** | `D3` | `GPIO4` | Stan wysoki — wykryta nośna 225 kHz (`D2` biała) |
| **LED3 FIX** | `D4` | `GPIO5` | Stan wysoki — czas zsynchronizowany (`D3` zielona) |
| **LED4 PPS** | `D5` | `GPIO6` | Stan wysoki — impuls 1PPS (`D4` żółta), sterowana wspólnym zapisem GPIO w ISR z `GPIO7` |

---

## Budowanie, scalanie obrazu (`merge_bin.py`) i wgrywanie z PlatformIO

### 1. ATS-Mini V4 (`[env:ats_mini_esp32s3]` — cel główny)
```sh
cd ESP32/firmware
pio run -e ats_mini_esp32s3
python3 scripts/merge_bin.py \
  --build-dir .pio/build/ats_mini_esp32s3 \
  --output .pio/build/ats_mini_esp32s3/eczas-ats-mini-v4-merged.bin
pio run -e ats_mini_esp32s3 -t upload
pio device monitor -e ats_mini_esp32s3
```

### 2. Seeed Studio XIAO ESP32-S3 (`[env:seeed_xiao_esp32s3]` — płytka DIY Rev 2.2)
```sh
cd ESP32/firmware
pio run -e seeed_xiao_esp32s3
python3 scripts/merge_bin.py \
  --build-dir .pio/build/seeed_xiao_esp32s3 \
  --output .pio/build/seeed_xiao_esp32s3/eczas-xiao-esp32s3-merged.bin
pio run -e seeed_xiao_esp32s3 -t upload
pio device monitor -e seeed_xiao_esp32s3
```

Skrypt [`scripts/merge_bin.py`](scripts/merge_bin.py) odczytuje dokładne offsety z `flasher_args.json` (bootloader + tablica partycji + aplikacja), łączy je przez `esptool` (kompatybilny z wersją v4 i v5) oraz weryfikuje rozmiar (> 64 KiB) i bajt magiczny ESP32-S3 (`0xE9` pod adresem `0x0`).

### Zmiana prędkości NMEA (`ECZAS_NMEA_BAUD`)

Prędkość portu NMEA (`115200`, `9600` lub `4800`) ustawisz przez `pio run -e seeed_xiao_esp32s3 -t menuconfig` w menu **„PCSK-225 receiver”** (lub makro preprocesora `ECZAS_NMEA_BAUD`). Natywna konsola diagnostyczna USB-Serial/JTAG działa niezależnie od wybranej prędkości NMEA.

---

## Komunikaty startowe i diagnostyka (USB-C)

W trybie USB `Monitor` na porcie CDC-ACM TinyUSB (dowolna prędkość, np. 115200, lub bezpośrednio w [Monitorze na żywo](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/)) pojawiają się poniższe komunikaty. Uwaga: logi wypisane przed startem TinyUSB (`LO conf`, `NMEA UART1` z `eczas_hal_bringup()`) nie mają już dokąd trafić, a baner bootloadera ESP-IDF idzie wyłącznie na `UART0`:

- Baner ESP-IDF, a po nim `I (...) eczas: LO conf=0x........ div=0x........ ... get_freq=... hw=...`.
- Poprawny start heterodyny LO to dzielnik `0xb100` (177,0 w formacie Q10.8, część ułamkowa 0), `tick=1` (APB) oraz **brak** linii `EVT,LO`. Wartość `get_freq` równa `225989` jest prawidłowa (ESP-IDF 5.5.3 zaokrągla `80 MHz / 354 = 225 988,70 Hz` do `225989`). `EVT,LO` oznacza inny dzielnik w rejestrze `LEDC_LSTIMER0_CONF_REG` lub błąd konfiguracji LEDC.
- `I (...) eczas: NMEA UART1 115200 8N1 TX 43 RX 44`
- `I (...) eczas: ADC1 ch0 GPIO1 40 kHz frame 400`
- `I (...) eczas: tasks started`
- `I (...) eczas: adc raw 0x.... 0x....` po odebraniu pierwszego bufora DMA.
- Po ok. 1 s od startu konwersji pojawiają się co sekundę linie `STS,...`. Pola `adc_min`, `adc_max` i `adc_rms` to surowe 12-bitowe kody ADC (`0..4095`).
- Po ok. 2 s od pierwszej zachowanej ramki wypisywana jest pojedyncza linia `EVT,adc fs <całość>.<dziesiąte> Hz`. Dopisek `drops N` oznacza, że `N` ramek DMA nie zmieściło się w kolejce próbek; kolejne ewentualne dropy raportowane są jako `EVT,adc drops <delta>` (nie częściej niż raz na 10 s).
- **ATS-Mini V4:** `STATUS` wypisuje dodatkowo `INF DSP state=running adc_run=1 frames=… queued=… ovf=… heap=… min_heap=… dsp_hwm=… app_hwm=… isr_us=<śr>/<max> demod_max_us=… demod_load=…% ring=<szczyt>/63 adc_miss=…`. `ovf` to ramki 10 ms zgubione przez pełny bufor (zmierzone na sprzęcie: `0`; `isr_us≈2.82/…`, `demod_max_us≈180000–260000` (180–260 ms) przy dekodowaniu ramki, szczyt `ring≈26/63`), `adc_miss` to konwersje ADC2 zastąpione poprzednią próbką. Pola `isr_us`, `demod_max_us`, `demod_load` i `ring` liczą się od poprzedniego `STATUS`.
- `EVT,adc <step> failed (<err>)` oznacza błąd startu sterownika ADC (uchwyt jest zwalniany i próbki nie napływają).
- W normalnej pracy nigdy nie powinny pojawić się linie `EVT,app call off app_task` (wywołanie spoza `app_task`) ani `EVT,evq drops N` (przepełnienie kolejki zdarzeń demodulatora).

Dedykowany port NMEA (`UART_NUM_1`, `GPIO43` / `D6`) wysyła co sekundę `$GPRMC,,V,,,,,,,,,,N*53` do momentu uzyskania synchronizacji `FIX`, a po synchronizacji pełną ważną ramkę `$GPRMC` w czasie UTC (znak `$` jest wysyłany z `app_task` natychmiast po powiadomieniu z ISR 1PPS).

---

## Czego nie da się zweryfikować bez fizycznej płytki (XIAO ESP32-S3 Rev 2.2)

ATS-Mini V4 został już sprawdzony na sprzęcie (odbiór PCSK-225 z `FIX`, `ovf=0`, `dsp_hwm≈7,9 KB` wolnego stosu, `WIFI ON` → `WIFI OFF` z `~26 KB` wolnej sterty przy Wi-Fi). Poniższa lista dotyczy płytki XIAO:

- Rzeczywistej częstotliwości próbkowania ADC względem 40 kHz (`EVT,adc fs`).
- Jittera generatora LO oraz sprzętowego odczytu `ledc_get_freq` i `LEDC_LSTIMER0_CONF_REG`.
- Zgodności fazy impulsu 1PPS względem odbiornika GPS oraz opóźnienia znaku `$` na UART NMEA (< 2 ms od zbocza GPIO).
- Transmisji NMEA na fizycznej linii dla prędkości 9600 i 4800 baud.
- Polaryzacji i jasności diod LED.
- Poziomów `STS` (`adc_min` / `adc_max` / `adc_rms`) dla rzeczywistego sygnału 225 kHz z anteny.
- Braku emisji radiowej Bluetooth oraz poziomu zakłóceń RF po włączeniu opcjonalnego Wi-Fi 11 dBm (domyślnie `CONFIG_ECZAS_WIFI_DEFAULT_ON=n`, wyłączone przy starcie).
- Zapasu stosu `dsp_task` podczas dekodowania i braku zdarzeń `EVT,app call off app_task` / `EVT,evq drops` / `EVT,adc drops` w pracy ciągłej.

---

## Developer note (English)

PlatformIO (`espressif32@6.13.0`, ESP-IDF 5.5.3) dual-target firmware for **ATS-Mini V4** (`[env:ats_mini_esp32s3]`, primary recommended target) and **Seeed Studio XIAO ESP32-S3** (`[env:seeed_xiao_esp32s3]`, DIY Rev 2.2 PCB target). Build with `pio run -e ats_mini_esp32s3` or `pio run -e seeed_xiao_esp32s3`, create single `0x0` merged flash images with `python3 scripts/merge_bin.py`, or flash prebuilt releases via the [Web Flasher](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/), `.\tools\flash.ps1` (Windows), or `./tools/flash.sh` (Linux/macOS).

