import {
  parseSerialLine,
  buildDemoFrameHex,
  parseSsbPatchFile,
  diagnoseSsbPatchFile,
  buildUsbModeCommand,
  buildSsbPatchCommands,
  buildAmPatchCommands,
  buildUsbAudioToggleCommands,
} from './parser.js';
import { createAudioMonitor } from './audio_denoiser.js';
import { initPageLang, bindLangSwitch, HTML_LANG, DATE_LOCALE, LCD_LANG } from './lang.js';

const BOARDS = {
  'ats-mini': {
    manifest: './manifest-ats-mini.json',
    binUrl: 'https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest/download/eczas-ats-mini-v4-merged.bin',
    cliPs: '.\\tools\\flash.ps1',
    cliSh: './tools/flash.sh',
  },
  xiao: {
    manifest: './manifest.json',
    binUrl: 'https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest/download/eczas-xiao-esp32s3-merged.bin',
    cliPs: '.\\tools\\flash.ps1 -Board xiao',
    cliSh: './tools/flash.sh --board xiao',
  },
};

const I18N = {
  pl: {
    nav_flash: '⚡ Wgrywanie',
    nav_monitor: '📡 Monitor USB',
    nav_simulator: '🖥️ Symulator',
    nav_quickstart: 'Start w 10 min',
    nav_releases: 'Wydania',
    board_recommended: 'Polecana',
    board_diy: 'DIY',
    board_ats_desc: 'Gotowe radio + 1 kabelek',
    board_xiao_desc: 'Własna płytka HEAD + MAIN',
    flash_eyebrow: 'Bez instalacji • Chrome / Edge / Opera',
    flash_title: 'Zegar atomowy PCSK‑225 w 1 klik',
    hero_lead_ats: 'Zamień kieszonkowe radio ATS-Mini V4 w zegar synchronizowany sygnałem czasu PCSK-225 (225 kHz) z Solca Kujawskiego — Jedynka AM działa od razu.',
    hero_lead_xiao: 'Wgraj firmware na stacjonarny odbiornik XIAO ESP32-S3 dla sygnału czasu PCSK-225 (225 kHz) — z wyjściem 1PPS, NMEA i 4 diodami statusu.',
    flash_step1_ats: 'Podłącz <strong>ATS-Mini V4</strong> i wgraj firmware',
    flash_step1_xiao: 'Podłącz <strong>XIAO</strong> przez USB-C',
    flash_step2_ats: 'Wgraj <strong>Patch SSB</strong> poniżej (wymagany!)',
    flash_step2_xiao: 'Wybierz port <code>USB JTAG/serial</code>',
    flash_step3_ats: '<strong>Gotowe</strong> — zegar PCSK-225 działa',
    flash_step3_xiao: '<strong>Gotowe</strong> — otwórz Monitor USB',
    flash_btn: 'Wgraj firmware (1 klik)',
    flash_unsupported: 'Twoja przeglądarka nie obsługuje Web Serial (użyj Chrome, Edge, Opera lub Brave albo skryptu CLI poniżej).',
    flash_not_allowed: 'Wgrywanie przez przeglądarkę wymaga połączenia HTTPS (lub localhost).',
    flash_dl_bin: '↓ Pobierz .bin',
    flash_ats_guide: 'Przewodnik krok po kroku',
    flash_simulator: '🖥️ Symulator ekranu',
    show_ats_caption: 'Prawdziwy interfejs firmware — renderowany na żywo',
    show_ats_f1: 'Ekran 320×170 PL / EN / 中文',
    show_ats_f2: 'Jedynka AM + PCSK-225',
    show_ats_f3: 'Auto-synchr. :57',
    show_ats_sim: 'Otwórz symulator 320×170 →',
    show_ats_wiring: 'Schemat lutowania',
    show_xiao_caption: 'Stacjonarny odbiornik HEAD + MAIN (Rev 2.2)',
    show_xiao_f1: '1PPS + NMEA UART',
    show_xiao_f2: '4 diody LED',
    show_xiao_docs: 'Montaż i pliki produkcyjne ↓',
    ats_prev_title: 'Modyfikacja sprzętowa ATS-Mini V4 (⭐ Wariant B: 1 rezystor 1 kΩ do Pin 19 = IO11)',
    disc_tag_15min: '~15 min',
    ats_prev_desc: 'Polskie Radio Jedynka 225 kHz AM działa od razu bez lutowania. Aby odbierać czas atomowy PCSK-225 w ESP32-S3, przylutuj <strong>⭐ zalecany Wariant B</strong> (sprawdzony na fizycznym ATS-Mini V4): <strong>SI4732 Pin 1 (LOUT)</strong> → sam rezystor <strong>1 kΩ</strong> → <strong>ESP32-S3 Pin 19 = IO11</strong> (5. pad od lewej na dolnej krawędzi ESP32-S3-WROOM-1). Opcjonalna alternatywa: Wariant A z gniazda 3,5 mm (duże pady, 3 elementy pasywne). Kliknij rysunek, aby otworzyć go w pełnej rozdzielczości HD.',
    spk_warn: '🔇 <strong>Do odbioru czasu PCSK-225 zostaw <code>Głośnik wewnętrzny: WYŁ</code></strong> (od v3.1 domyślnie; komenda USB <code>SPK OFF</code>). Wbudowany wzmacniacz głośnika silnie zakłóca odbiór 225 kHz; przy wyłączonym głośniku firmware utrzymuje optymalny poziom <code>RX_VOLUME = 58/63</code> na <code>IO11</code>. Jedynki przez głośnik posłuchasz po włączeniu <code>Głośnik wewnętrzny: WŁ</code> w menu.',
    first_title: 'Pierwsze uruchomienie krok po kroku (po złożeniu)',
    first_tag: '5 kroków',
    first_s1: '<strong>Antena:</strong> wkręć antenę ferrytową 225 kHz (np. cewkę z zegarka DCF77) w złącze SMA i połóż pręt <strong>prostopadle (bokiem) do kierunku na Solec Kujawski</strong>, z dala od monitora i zasilaczy impulsowych.',
    first_s2: '<strong>Włącz radio</strong> suwakiem z boku i upewnij się, że <strong><code>Głośnik wewnętrzny</code> jest wyłączony (<code>WYŁ</code>)</strong> — to ustawienie domyślne; wbudowany wzmacniacz głośnika zakłóca odbiór fal długich 225 kHz.',
    first_s3: '<strong>Auto-strojenie anteny:</strong> przytrzymaj pokrętło, żeby otworzyć <strong><code>Menu Projektu</code></strong> → wybierz <strong><code>Auto-strojenie ant.</code></strong> → kliknij raz. Układ <code>SI4732</code> przeskanuje rezonans anteny i dobierze najlepsze strojenie (<code>ANTCAP</code>; dla cewki DCF77 zwykle wygrywa <code>AUTO</code>).',
    first_s4: '<strong>Zegar:</strong> wróć na ekran <strong><code>Zegar Atomowy</code></strong> (krótkie kliknięcie przełącza ekrany robocze, w tym <code>Strojenie Anteny</code>). Patrz na <strong><code>CNR</code></strong> z dekodera — dobry odbiór to <code>+12…+20 dB</code>. <code>SNR</code> samego układu <code>SI4732</code> w trybie SSB naturalnie pokazuje <code>0–2 dB</code> nawet przy bardzo czystym sygnale i nie oznacza źle dostrojonej anteny. Po kilkudziesięciu sekundach status zmieni się na zielone <strong><code>SYNCHR.</code></strong> z dokładnym czasem urzędowym.',
    first_s5: '<strong>Komputer:</strong> podłącz kabel USB (z transmisją danych). W trybie <strong><code>Zegar NTP</code></strong> (włącza się sam po wgraniu patcha SSB) radio pojawi się w Windows 10/11 bez sterowników jako karta sieciowa <code>192.168.7.1</code>: panel <code>http://192.168.7.1/</code> i serwer NTP Stratum 1 dla zegara Windows (<code>w32time</code>).',
    wintime_title: 'Zegar Windows z radia (<code>192.168.7.1</code>)',
    wintime_tag: '2 minuty',
    wintime_script: '<strong>Skrypt na dwuklik:</strong> pobierz <code>windows-ntp-usb.cmd</code> i kliknij dwa razy. Sam poprosi o uprawnienia Administratora (okno UAC) i pokaże proste menu: <code>[1]</code> ustaw zegar Windows na ATS-Mini V4 i zsynchronizuj teraz, <code>[2]</code> sprawdź połączenie i różnicę czasu (<code>ping</code> + <code>w32tm /stripchart</code>), <code>[3]</code> otwórz panel WWW, <code>[4]</code> przywróć <code>time.windows.com</code>, <code>[0]</code> zakończ. Z wiersza poleceń: <code>windows-ntp-usb.cmd set|check|panel|reset</code>.',
    wintime_dl: '⬇️ Pobierz windows-ntp-usb.cmd',
    wintime_click: '<strong>Bez skryptu (same kliknięcia):</strong> Panel sterowania → Zegar i region → Data i godzina (<code>timedate.cpl</code>) → zakładka „Czas z Internetu” → „Zmień ustawienia…” → wpisz <code>192.168.7.1</code> → „Aktualizuj teraz” → OK.',
    wintime_cmd: '<strong>Dla zaawansowanych (CMD jako administrator):</strong> <code>w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update</code>, <code>w32tm /resync /force</code>, test <code>w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3</code>; powrót: <code>w32tm /config /manualpeerlist:"time.windows.com,0x9" /syncfromflags:manual /reliable:no /update</code>.',
    ats_open_hd: 'Otwórz schemat HD (PNG)',
    ats_open_pdf: 'Schemat KiCad 10 (PDF, 0/0 ERC)',
    hw_diy_title: 'Montaż odbiornika XIAO ESP32-S3 (HEAD + MAIN, 4 kroki)',
    step1_t: 'Cewka L1',
    step1_d: 'Przylutuj 2 wyprowadzenia anteny ferrytowej (~1,5 mH z modułu DCF77) do padów <code>L1</code> na płytce <code>HEAD</code>. Trymer <code>CT1</code> nie jest wymagany (DNP).',
    step2_t: 'Kabelek 3-pin HEAD↔MAIN',
    step2_d: 'Połącz złącza <code>J1</code> ↔ <code>J2</code> kablem 3-żyłowym w ekranie (0,5–2 m: <code>+5V_HEAD</code>, sygnał, <code>GND</code>), aby odsunąć antenę od zakłóceń komputera.',
    step3_t: 'XIAO ESP32-S3',
    step3_d: 'Wlutuj 2 listwy żeńskie 1×7 w miejsce <code>U5</code> na płytce <code>MAIN</code> i wepnij moduł <strong>Seeed Studio XIAO ESP32-S3</strong> portem USB-C w stronę górnej krawędzi.',
    step4_t: 'USB-C + 1 klik',
    step4_d: 'Podłącz przewód USB-C, kliknij <strong>„Wgraj firmware (1 klik)”</strong> u góry strony i obróć pręt ferrytowy na najlepszy CNR.',
    head_cap: 'Antena ferrytowa L1 + wtórnik JFET (9 SMD JLCPCB)',
    main_cap: 'Odbiornik RF/IF 15,6 kHz + wyjście audio J6 + 4 LED + XIAO ESP32-S3 (50 SMD JLCPCB)',
    dl_head_zip: 'Pakiet HEAD (JLCPCB PCBA)',
    dl_main_zip: 'Pakiet MAIN (JLCPCB PCBA)',
    hw_docs_link: 'Instrukcja JLCPCB i BOM',
    cli_title: 'Instrukcja bootloadera (BOOT) i wgrywanie z terminala (CLI)',
    cli_desc: 'Ten sam obraz <code>.bin</code> wgrasz jednym poleceniem z katalogu repozytorium:',
    fallback_title: 'Brak obsługi Web Serial w tej przeglądarce (np. Firefox / Safari)',
    fallback_desc: 'Otwórz stronę w Chrome/Edge lub wgraj firmware poleceniem CLI (rozwinięte poniżej).',
    flash_boot_tip_ats: '<strong>BOOT (ATS-Mini V4):</strong> gdyby port nie reagował, przytrzymaj wciśnięte pokrętło enkodera (lub przycisk BOOT / GPIO0) przy włączaniu zasilania lub podłączaniu USB-C.',
    flash_boot_tip_xiao: '<strong>BOOT (XIAO):</strong> gdyby port nie reagował, przytrzymaj przycisk <strong>BOOT (B)</strong> na XIAO, wciśnij i puść <strong>RESET (R)</strong>, a następnie puść <strong>BOOT</strong>.',
    mon_title: 'Monitor na żywo',
    mon_eyebrow: 'USB-C • 115200 baud • Web Serial',
    mon_connect: 'Połącz przez USB',
    mon_disconnect: 'Rozłącz',
    mon_demo: 'Tryb Demo',
    mon_demo_stop: 'Zatrzymaj Demo',
    conn_disconnected: 'Rozłączono',
    conn_connected: 'Połączono (USB)',
    conn_demo: 'Tryb Demo',
    clock_local_label: 'Czas lokalny (Polska)',
    clock_waiting: 'Oczekiwanie na sygnał 225 kHz…',
    clock_utc: 'UTC:',
    clock_age: 'Wiek ramki:',
    prog_title: 'Minuta • ramka PCSK-225 co 3 s',
    sig_title: 'Sygnał 225 kHz (CNR)',
    sig_hint: 'Obracaj pręt ferrytowy prostopadle do kierunku na Solec Kujawski, aby uzyskać maksymalny CNR i najmniejszy szum fazy.',
    sig_none: 'Brak danych',
    sig_weak: 'Słaby — obróć antenę',
    sig_fair: 'Dostateczny',
    sig_good: 'Dobry',
    sig_great: 'Świetny',
    met_phase: 'Szum fazy RMS',
    met_fif: 'IF (cel 988,70 Hz)',
    met_adc: 'ADC RMS (min..max)',
    met_last_frm: 'Ostatnia ramka',
    tab_ats: '📻 ATS-Mini V4',
    tab_audio: '🎧 Audio & Odszumianie',
    tab_wifi: '📶 Wi-Fi & Serwer NTP',
    tab_diag: '🛠️ Diagnostyka (LED & Konsola)',
    ats_card_title: 'Radio ATS-Mini V4 (SI4732)',
    ats_card_eyebrow: 'SI4732-A10 (I2C) • LCD 320×170 (ST7789/GC9307) • ADC2 IO11',
    ats_si_ok: 'SI4732: OK',
    ats_si_fail: 'SI4732: błąd',
    ats_si_unknown: 'SI4732: —',
    ats_patch_none: 'Patch SSB: brak',
    ats_patch_ok: 'Patch SSB: wgrany (NVS)',
    ats_met_mode: 'Tryb / Częstotliwość',
    ats_met_rf: 'SI4732 RSSI / SNR',
    ats_met_bfo: 'BFO / Głośność / Głośnik',
    ats_met_adc: 'Audio na IO11 (Pin 19)',
    ats_btn_am: 'Jedynka 225 kHz AM',
    ats_btn_eczas: 'PCSK-225 (224 kHz USB)',
    ats_btn_lw: 'Fale długie (LW)',
    ats_btn_spk: 'Głośnik',
    ats_btn_ant_tune: '📡 Auto-stroj. ant.',
    ats_btn_ant_stop: '⏹ Przerwij skan',
    ats_ant_manual: 'ręcznie',
    ats_ant_scanning: 'skan…',
    ats_patch_title: 'Patch SSB SI4732',
    ats_patch_required_badge: 'Wymagany do zegara',
    ats_patch_required_desc: '<strong>Bardzo ważne:</strong> bez tego patcha <strong>nie działa funkcja zegara PCSK-225 (225 kHz)</strong> — radio odbiera wtedy tylko zwykłe AM (Jedynka 225 kHz).',
    ats_patch_dl_btn: 'Pobierz patch_full.h',
    ats_patch_hint: 'Połącz ATS-Mini V4 przez USB, aby wgrać <code>patch_full.h</code>. Plik jest przetwarzany wyłącznie lokalnie w Twojej przeglądarce.',
    ats_patch_upload: 'Wybierz plik (.h / .bin)',
    ats_patch_clear: 'Usuń patch z NVS',
    ats_patch_s1_t: 'Pobierz <code>patch_full.h</code>',
    ats_patch_s1_d: 'Otwórz link i zapisz plik (<code>Ctrl+S</code> jako <code>patch_full.h</code>).',
    ats_patch_s2_t: 'Połącz radio przez USB',
    ats_patch_s2_d: 'Po wgraniu firmware kliknij poniżej i wybierz port radia.',
    ats_patch_s3_t: 'Upuść plik — gotowe',
    ats_patch_s3_d: 'Przeciągnij <code>patch_full.h</code> poniżej. Radio zapisze patch w pamięci i uruchomi zegar.',
    ats_patch_drop: 'Przeciągnij tutaj patch_full.h',
    ats_patch_drop_sub: 'lub kliknij, aby wybrać plik z dysku (.h / .bin)',
    ats_patch_drop_off: 'Najpierw kliknij „Połącz przez USB” w kroku 2 powyżej.',
    ats_patch_err_html: 'Wygląda na zapisaną stronę HTML! Pobierz plik bezpośrednio z linku <strong>Pobierz patch_full.h</strong> powyżej (<code>Ctrl+S</code>).',
    ats_patch_err_compressed: 'Wygląda na wersję skompresowaną lub zły plik. Użyj pliku <code>patch_full.h</code> z linku powyżej.',
    ats_patch_err_empty: 'Plik jest pusty — wybierz pobrany plik <code>patch_full.h</code> (lub <code>.bin</code>).',
    ats_patch_err_too_large: 'Plik jest za duży (ponad 16 KB danych patcha). Użyj <code>patch_full.h</code> z linku powyżej.',
    ats_patch_sending: 'Wysyłanie patcha SSB ({len} B, CRC {crc})… {pct}%',
    ats_patch_sent: 'Wysłano patch SSB ({len} B, CRC {crc}) — czekam na potwierdzenie zapisu w NVS…',
    ats_patch_saved: '✅ Patch SSB zapisany w NVS i aktywny (PCSK-225).',
    ats_patch_saved_crc: '✅ Patch SSB zapisany w NVS i aktywny (PCSK-225), CRC {crc}.',
    ats_patch_saved_crc_len: '✅ Patch SSB zapisany w NVS i aktywny (PCSK-225), {len} B, CRC {crc}.',
    ats_patch_crc_mismatch: 'Radio zapisało inny CRC patcha SSB: oczekiwano {want}, radio podało {got}.',
    ats_patch_len_mismatch: 'Radio zapisało inną długość patcha SSB: oczekiwano {want} B, radio podało {got} B.',
    ats_patch_cleared: 'Patch SSB usunięty z NVS.',
    ats_patch_clear_mismatch: 'Radio nadal zgłasza patch SSB po usunięciu.',
    ats_patch_auto_time: '✅ Patch SSB zapisany w NVS! ATS-Mini V4 uruchamia się ponownie w trybie Plug &amp; Play <strong>Zegar NTP</strong> (USB-NCM 303A:4002, karta sieciowa <code>192.168.7.1</code>) — Web Serial nie jest już potrzebny. Otwórz <code>http://192.168.7.1/</code>; powrót do <strong>Monitor</strong>: przycisk na tej stronie radia, menu LCD („Tryb USB”) albo pokrętło wciśnięte przy włączaniu.',
    ats_patch_err_fw: 'Radio odrzuciło patch ({why}). Użyj pliku <code>patch_full.h</code> z linku powyżej.',
    ats_patch_moved_note: 'Patch SSB SI4732 (wymagany do działania zegara PCSK-225) wgrywasz bezpośrednio w zakładce <strong>⚡ Wgrywanie</strong>.',
    ats_goto_flash_patch: '⚡ Wgraj Patch SSB →',
    ats_am_patch_unknown: 'Patch AM: —',
    ats_am_patch_none: 'Patch AM: brak',
    ats_am_patch_ok: 'Patch AM: wgrany (NVS)',
    ats_am_patch_active: 'aktywny',
    ats_am_patch_idle: 'nieaktywny',
    ats_am_patch_title: 'Opcjonalny patch AM',
    ats_am_patch_desc: 'Plik wgrywasz sam. Bez niego radio zostaje przy zwykłym AM. Patch AM nie zastępuje patcha SSB i nie jest potrzebny do zegara PCSK-225.',
    ats_am_patch_drop: 'Przeciągnij tutaj plik patcha AM',
    ats_am_patch_drop_sub: 'lub kliknij, aby wybrać plik z dysku (.h / .bin)',
    ats_am_patch_hint: 'Połącz radio w trybie Monitor, aby wgrać własny patch AM. Plik zostaje w przeglądarce.',
    ats_am_patch_upload: 'Wybierz plik AM (.h / .bin)',
    ats_am_patch_clear: 'Usuń patch AM z NVS',
    ats_am_patch_sending: 'Wysyłanie patcha AM ({len} B, CRC {crc})… {pct}%',
    ats_am_patch_sent: 'Wysłano patch AM ({len} B, CRC {crc}) — czekam na potwierdzenie zapisu w NVS…',
    ats_am_patch_saved: '✅ Patch AM zapisany w NVS.',
    ats_am_patch_saved_crc: '✅ Patch AM zapisany w NVS, CRC {crc}.',
    ats_am_patch_saved_crc_len: '✅ Patch AM zapisany w NVS, {len} B, CRC {crc}.',
    ats_am_patch_crc_mismatch: 'Radio zapisało inny CRC patcha AM: oczekiwano {want}, radio podało {got}.',
    ats_am_patch_len_mismatch: 'Radio zapisało inną długość patcha AM: oczekiwano {want} B, radio podało {got} B.',
    ats_am_patch_cleared: 'Patch AM usunięty z NVS.',
    ats_am_patch_clear_mismatch: 'Radio nadal zgłasza patch AM po usunięciu.',
    ats_am_patch_err: 'Radio odrzuciło patch AM ({why}).',
    ats_am_patch_err_file: 'Ten plik nie jest nieskompresowanym patchem AM. Użyj własnego pliku .h albo .bin.',
    ats_goto_flash_am: '⚡ Wgraj patch AM →',
    tab_usb: '🔌 Tryb USB (Plug & Play)',
    usb_title: 'Tryb USB (Plug & Play Linux + Windows)',
    usb_eyebrow: 'ESP32-S3 USB-OTG • TinyUSB • bez sterowników',
    usb_m_monitor: 'Monitor (domyślny)',
    usb_m_monitor_d: 'Ta strona: CLI, telemetria, patch SSB, audio AUD.',
    usb_m_ntp: 'Zegar NTP (USB-NCM)',
    usb_m_ntp_d: 'Karta sieciowa po kablu USB: <code>192.168.7.1</code> — NTP Stratum 1 i panel WWW. Wi-Fi zostaje WYŁ.',
    usb_m_custom: 'Własny (opcjonalny)',
    usb_m_custom_d: 'Własny zestaw z checkboxów w menu LCD: <code>NTP + WWW</code>, <code>Radio (Audio)</code> (mikrofon USB 16 kHz), <code>Czas (NMEA)</code> (port COM). Checkboxy pojawiają się w menu dopiero po wybraniu tego trybu.',
    usb_ntp_howto: 'Zegar Windows z radia: pobierz skrypt <a href="./tools/windows-ntp-usb.cmd" download>windows-ntp-usb.cmd</a> i kliknij dwa razy (sam poprosi o uprawnienia Administratora) albo bez skryptu: <code>timedate.cpl</code> → „Czas z Internetu” → „Zmień ustawienia…” → <code>192.168.7.1</code> → „Aktualizuj teraz”. Ręcznie (CMD jako administrator): <code>w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update</code> i <code>w32tm /resync /force</code> · test: <code>w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3</code>. Linux (<code>chrony</code>): <code>server 192.168.7.1 iburst</code>. Panel: <code>http://192.168.7.1/</code>. DHCP radia nie podaje bramy ani DNS — internet komputera działa dalej przez jego Wi-Fi.',
    usb_note: 'Po zmianie trybu radio zapisuje wybór w NVS i restartuje się — komputer wykryje nowe urządzenie USB (nowy PID). Po wgraniu patcha SSB radio samo przechodzi w <strong>Zegar NTP</strong>; ten tryb nie ma portu COM: do wgrania patcha przez Web Serial albo do CLI wróć do Monitora przyciskiem „Tryb Monitor” na <code>http://192.168.7.1/</code> (lub <code>curl -X POST http://192.168.7.1/api/usb?mode=monitor</code>), w menu LCD (<code>Tryb USB → Monitor</code>) albo trzymając pokrętło przy włączaniu.',
    usb_boot_btn: '⚙️ Tryb BOOT (wgrywanie)',
    usb_boot_hint: 'Wysyła <code>BOOTLOADER</code> → ROM ESP32-S3 (port „USB JTAG/serial”, 303A:1001). W Web Flasherze wybierz potem ten nowy port. Bez portu COM: menu ATS-Mini „Tryb wgrywania (BOOT)” lub przycisk BOOT.',
    usb_switching: '🔄 Przełączanie na „{mode}” — radio zapisuje NVS i restartuje USB. Port zniknie na chwilę; w trybie Monitor połącz się ponownie, w trybie Zegar NTP otwórz <code>http://192.168.7.1/</code>.',
    usb_already: 'Tryb „{mode}” jest już aktywny.',
    usb_boot_sent: '⚙️ Radio wchodzi w tryb BOOT (ROM). Otwórz zakładkę „Wgrywanie” i wybierz port „USB JTAG/serial debug unit” (303A:1001).',
    usb_reboot_disconnected: 'Urządzenie USB uruchamia się ponownie (zmiana trybu) — to normalne. Połącz ponownie, gdy pojawi się nowy port.',
    usb_pill_unknown: 'USB: —',
    show_ats_patch: '⚠️ Patch SSB — wymagany do zegara ↓',
    show_ats_verified: '✅ Sprawdzone na fizycznym ATS-Mini V4 — zdjęcia ↓',
    hwv_title: 'Przetestowano na fizycznym ATS-Mini V4',
    hwv_badge: '✓ Sprawdzone 16.12.2026',
    hwv_lead: 'Firmware z tego projektu zsynchronizował czas atomowy PCSK-225 z Solca Kujawskiego na prawdziwym radiu — z anteną ferrytową z zegarka DCF77 i <strong>⭐ zalecanym Wariantem B (<code>1 kΩ</code>)</strong>.',
    hwv_chk_sync: 'Zegar PCSK-225 <strong>SYNCHR.</strong> — <code>21:26:51</code>, Środa 16.12.2026 CET, <code>CNR +14,7 dB</code>',
    hwv_chk_nmea: 'Zegar NTP po kablu USB (USB-NCM <code>303A:4002</code>, <code>192.168.7.1</code>): Windows 11 ARM64 <code>UsbNcm</code> bez instalowania sterowników, <code>w32tm</code> Stratum 1 z opóźnieniem ~2 ms, internet laptopa bez zmian',
    hwv_chk_mod: '⭐ Wariant B: SI4732 Pin 1 <code>LOUT</code> → sam rezystor <code>1 kΩ</code> → ESP32 Pin 19 <code>IO11</code>',
    hwv_chk_ant: 'Auto-strojenie anteny <code>ANTCAP</code>: <code>AUTO</code> trafia w rezonans cewki DCF77 (<code>READANTCAP ≈ 2900</code>)',
    hwv_cap_clock: '<strong>Zegar PCSK-225 zsynchronizowany</strong> — antena ferrytowa DCF77, <code>Głośnik: WYŁ</code>. Nazwa pliku <code>20261216_212651</code> = sekunda zrobienia zdjęcia, zgodna z LCD.',
    hwv_cap_back: '<strong>Rewers płytki przed lutowaniem</strong> — moduł <code>ESP32-S3-N16R8</code> i <code>SI4732-A10</code>.',
    hwv_cap_mod: '<strong>⭐ Wariant B wlutowany</strong> — sam rezystor <code>1 kΩ</code> z SI4732 Pin 1 <code>LOUT</code> do ESP32-S3 Pin 19 <code>IO11</code>.',
    hwv_untested: '<strong>Jeszcze nie testowane na sprzęcie:</strong> tryb Zegar NTP na Linux (<code>cdc_ncm</code> + <code>chrony</code>) i macOS, Wariant A (gniazdo 3,5 mm) oraz płytka XIAO ESP32-S3 Rev 2.2 (<code>HEAD</code> + <code>MAIN</code>) — dla nich są na razie testy hosta, CI i symulator.',
    flash_boot_note: 'Radio ma już firmware v2.2+? Najpierw wejdź w <strong>Tryb BOOT</strong> (ATS-Mini: przytrzymaj pokrętło → MENU PROJEKTU → „Tryb wgrywania (BOOT)”, albo Monitor USB → 🔌 Tryb USB → ⚙️ Tryb BOOT), potem kliknij „Wgraj” i wybierz port <code>USB JTAG/serial debug unit</code>.',
    audio_title: 'Polskie Radio Jedynka AM — odsłuch i odszumianie',
    audio_eyebrow: 'Zegar 225 kHz + Jedynka AM jednocześnie (Rev 2.2)',
    audio_demo_start: '▶ Testuj odsłuch (Demo)',
    audio_demo_stop: '■ Zatrzymaj test odsłuchu',
    rx_mode_label: 'Tryb odbioru (ESP32-S3)',
    rx_ctrl_disconnected: 'Połącz przez USB-C, aby przełączać tryb odbioru i wyjścia audio.',
    rx_ctrl_connected: 'Sterowanie na żywo przez komendy USB-Serial.',
    mode_time: 'Zegar 225 kHz (wąskie IF)',
    mode_radio: 'Zegar + Jedynka AM (szerokie IF)',
    grp_device: 'Na urządzeniu (ESP32-S3)',
    grp_browser: 'W przeglądarce (0% obciążenia ESP32)',
    sw_usb_label: 'Odsłuch na żywo przez USB',
    sw_usb_sub: '8 kHz G.711 µ-law → Web Audio. Domyślnie WYŁ.',
    sw_pin_label: 'Wyjście audio J6 AUDIO_OUT (D2 / GPIO3)',
    sw_pin_sub: 'Analogowe PWM 312,5 kHz + filtr RC na płytce MAIN Rev 2.2.',
    sw_esp_dnr_label: 'ESP32 Noise Blanker (DNR)',
    sw_esp_dnr_sub: 'Tłumi trzaski impulsowe na kanale AM 8 kHz. Domyślnie WYŁ.',
    sw_dsp_label: 'Odszumianie DSP (DNR)',
    sw_dsp_sub: 'Pasmo mowy 300–3100 Hz + Auto-Notch (100 Hz, 989 Hz, 4,2 kHz).',
    sw_ai_label: 'Odszumianie AI mowy',
    sw_ai_sub: 'Eksperymentalna widmowa bramka mowy w Web Audio API.',
    details_tech: 'Szczegóły techniczne',
    audio_honest_note: '<strong>Rev 2.2 na żywo:</strong> Jednoczesny odbiór <strong>Polskiego Radia Program I (Jedynka, AM na 225 kHz)</strong> i <strong>zegara atomowego PCSK-225 (PM na 225 kHz)</strong> działa na pojedynczym XIAO ESP32-S3. W trybie szerokopasmowym (LO = 215,05 kHz, IF = 9,95 kHz) DSP rozdziela kanał zegara (DDC → 988,7 Hz) oraz obwiednię AM 8 kHz (ortogonalną do modulacji fazy ±1 rad) na sprzętowe wyjście <code>J6 AUDIO_OUT (D2/GPIO3)</code> i opcjonalny strumień USB. Oba filtry Web Audio (DSP DNR i AI mowy) działają w 100% lokalnie w przeglądarce (domyślnie WYŁ, 0% obciążenia ESP32).',
    wifi_title: 'Serwer Wi-Fi, Web Radio i NTP',
    wifi_eyebrow: 'Opcjonalny • domyślnie WYŁ • HTTP + /radio.wav + NTP UDP:123',
    wifi_st_off: 'WYŁ',
    wifi_st_ap: 'AP',
    wifi_st_connecting: 'Łączenie…',
    wifi_st_connected: 'Połączono',
    wifi_sw_label: 'Włącz serwer Wi-Fi',
    wifi_sw_sub: 'Domyślnie WYŁ (cisza RF na 225 kHz). Bez zapisanej sieci startuje własny AP: <code>eczas-ats-mini-serwer</code> (XIAO: <code>eCzas-225kHz</code>).',
    wifi_sync_info: '⏱️ ATS-Mini V4 co godzinę o <strong>xx:57</strong> wstrzymuje Wi-Fi i nasłuchuje PCSK-225, a po zweryfikowanej ramce (CRC OK, najpóźniej o xx:00) wznawia HTTP i NTP.',
    wifi_creds_title: 'Zapisz własną sieć Wi-Fi (SSID i hasło)',
    wifi_ssid_label: 'Nazwa sieci Wi-Fi (SSID)',
    wifi_pass_label: 'Hasło (puste = sieć otwarta)',
    wifi_save_btn: 'Zapisz sieć i połącz',
    wifi_link_dash: 'Panel WWW (zegar i status)',
    wifi_link_radio: 'Strumień audio (telefon / VLC)',
    wifi_link_ntp: 'Serwer czasu NTP Stratum 1',
    wifi_honest_note: '<strong>Cisza RF przede wszystkim:</strong> Wi-Fi jest <strong>domyślnie WYŁĄCZONE przy każdym starcie</strong>, a po włączeniu pracuje z obniżoną mocą <strong>11 dBm</strong> na rdzeniu Core 0 (bez konfliktu z <code>ADC1_CH0 / GPIO1</code>). Dla najwyższego CNR na falach długich 225 kHz trzymaj płytkę antenową <code>HEAD</code> w odległości <strong>1–2 m</strong> od płytki <code>MAIN</code> z XIAO ESP32-S3.',
    leds_title: 'Diody statusowe',
    leds_sub: 'D1–D4 płytki MAIN (odwzorowane z telemetrii)',
    led_frm_desc: 'Ramka (D1)',
    led_dcd_desc: 'Nośna (D2)',
    led_fix_desc: 'Zegar OK (D3)',
    led_pps_desc: 'Impuls 1 Hz (D4)',
    cmd_send: 'Wyślij',
    state_off: 'WYŁ',
    state_on: 'WŁ',
    chain_bypass: 'Tor: Surowy (bypass)',
    chain_dsp: 'Tor: DSP (DNR)',
    chain_ai: 'Tor: AI mowy',
    chain_both: 'Tor: DSP + AI mowy',
    log_all: 'Wszystkie',
    log_autoscroll: 'Autoprzewijanie',
    log_pause: 'Pauza',
    log_resume: 'Wznów',
    log_copy: 'Kopiuj',
    log_copied: 'Skopiowano!',
    log_clear: 'Wyczyść',
    hw_ats_link: 'Przewodnik ATS-Mini V4',
    footer_hw: 'Sprzęt DIY (XIAO)',
    footer_left: 'Odbiornik czasu PCSK-225 (225 kHz, GUM / Solec Kujawski) • Open Source',
    tz_winter: 'CET (zimowy UTC+1)',
    tz_summer: 'CEST (letni UTC+2)',
    clip_warn: 'PRZESTEROWANIE!',
    a_home: 'PCSK-225 — strona główna',
    a_fw_version: 'Wersja firmware (manifest ESP Web Tools)',
    a_board_select: 'Wybór płytki / odbiornika',
    a_steps: '3 kroki',
    a_board_preview: 'Podgląd wybranej płytki',
    a_open_sim: 'Otwórz symulator ekranu ATS-Mini V4',
    a_img_main_xiao: 'Płytka główna MAIN 94x56 mm z XIAO ESP32-S3 (widok od góry)',
    a_open_wiring: 'Otwórz pełny schemat lutowania ATS-Mini V4 (2400×1500)',
    a_img_wiring: 'Schemat podłączenia modyfikacji PCSK-225 na płycie ATS-Mini V4 (Pin 19 IO11)',
    a_img_head: 'Płytka antenowa HEAD 45x28 mm (widok od góry)',
    a_img_main: 'Płytka główna MAIN 94x56 mm (widok od góry)',
    a_cnr_meter: 'Poziom CNR w dB',
    a_mon_panels: 'Panele monitora',
    a_ats_mode: 'Tryb radia ATS-Mini V4',
    a_ats_bfo_vol: 'BFO i głośność ATS-Mini V4',
    a_ats_ant: 'Auto-strojenie anteny ATS-Mini V4 (ANTCAP SI4732)',
    a_ats_lang: 'Język ekranu LCD ATS-Mini V4 (komenda LANG PL|EN|ZH, zapis w NVS)',
    a_ats_ant_pill: 'SI4732 ANTCAP (0 = AUTO, 1..6143 ręcznie) / READANTCAP',
    a_ats_ant_tune: 'ANT TUNE: skan ANTCAP 1..6143 i porównanie z AUTO (~13–16 s), lepsze ustawienie trafia do NVS',
    a_ats_ant_auto: 'ANTCAP AUTO: automatyczny dobór kondensatora antenowego przez SI4732',
    a_open_photo: 'Otwórz zdjęcie w pełnej rozdzielczości',
    a_img_hwv_clock: 'Zsynchronizowany zegar atomowy PCSK-225 na fizycznym ATS-Mini V4: SYNCHR., 21:26:51, Środa 16.12.2026 CET, CNR +14,7 dB, antena ferrytowa DCF77',
    a_img_hwv_back: 'Rewers płytki ATS-Mini V4 przed lutowaniem: moduł ESP32-S3-N16R8 i układ SI4732-A10',
    a_img_hwv_mod: 'Płytka ATS-Mini V4 z przylutowanym rezystorem 1 kΩ z SI4732 Pin 1 (LOUT) do ESP32-S3 Pin 19 (IO11)',
    a_rx_mode: 'Tryb odbioru',
    a_led_d1: 'D1 (GPIO2) — odebrana ramka czasu (500 ms)',
    a_led_d2: 'D2 (GPIO4) — wykryta nośna 225 kHz',
    a_led_d3: 'D3 (GPIO5) — synchronizacja czasu (FIX)',
    a_led_d4: 'D4 (GPIO6) — impuls sekundowy 1PPS (100 ms)',
    a_log_filter: 'Filtr logów',
    a_docs: 'Dokumentacja',
    page_title: 'PCSK-225 (225 kHz) — Wgrywanie firmware i monitor zegara (ATS-Mini V4 & XIAO ESP32-S3)',
    ant_tips_title: 'Jak jeszcze bardziej poprawić zasięg i odbiór anteny 225 kHz?',
    ant_tips_tag: '5 wskazówek',
    ant_tips_1: '<strong>Dłuższy i grubszy pręt ferrytowy</strong> — np. <code>Ø 10 × 140–200 mm</code> zamiast krótkiego pręcika z zegarka DCF77. Większa powierzchnia zbiorcza dla fali długiej 225 kHz daje wyraźnie silniejszy sygnał.',
    ant_tips_2: '<strong>Porządny drut miedziany</strong> — drut nawojowy w emalii <code>0,2–0,3 mm</code> lub lica w.cz. oraz krótki miedziany przewód do wtyku SMA. Mniejsza rezystancja uzwojenia podnosi dobroć <em>Q</em> obwodu rezonansowego i wzmacnia odbiór.',
    ant_tips_3: '<strong>Odsunięcie od źródeł zakłóceń</strong> — laptop, kabel USB, monitor, zasilacze impulsowe. Najlepiej praca na baterii albo krótki przewód ekranowany.',
    ant_tips_4: '<strong>Ustawienie prostopadle (bokiem) do Solca Kujawskiego</strong> — wtedy pręt zbiera najwięcej pola nadajnika.',
    ant_tips_5: '<strong>Kondensator zwykle zbędny</strong> — z pomiarów: gdy <code>Auto-strojenie ant.</code> trafia w środek skali <code>ANTCAP</code> (ok. <code>2900/6143</code> dla cewki DCF77), obwód jest już w rezonansie i nie trzeba dokładać zewnętrznego kondensatora.',
    frame_counter: 'OK: {ok} • RS: {rs} • Błędy: {bad}',
    ats_adc_listen: 'NASŁUCH CZASU {pct}% (Wi-Fi za {rem})',
    ats_adc_paused: 'Wi-Fi WŁ (ADC2 wstrz.)',
    wifi_st_listen: 'NASŁUCH CZASU (xx:57)',
    err_prefix: 'Błąd',
    clock_flag_tzc: 'TZC (zmiana czasu)',
  },
  en: {
    nav_flash: '⚡ Flash',
    nav_monitor: '📡 USB Monitor',
    nav_simulator: '🖥️ Simulator',
    nav_quickstart: '10-Min Start',
    nav_releases: 'Releases',
    board_recommended: 'Recommended',
    board_diy: 'DIY',
    board_ats_desc: 'Off-the-shelf radio + 1 wire',
    board_xiao_desc: 'Custom HEAD + MAIN boards',
    flash_eyebrow: 'Zero install • Chrome / Edge / Opera',
    flash_title: 'PCSK‑225 atomic clock in 1 click',
    hero_lead_ats: 'Turn the ATS-Mini V4 pocket radio into a clock disciplined by the PCSK-225 time signal (225 kHz) from Solec Kujawski — Jedynka AM works out of the box.',
    hero_lead_xiao: 'Flash the stationary XIAO ESP32-S3 receiver for the PCSK-225 time signal (225 kHz) — with 1PPS, NMEA output and 4 status LEDs.',
    flash_step1_ats: 'Connect <strong>ATS-Mini V4</strong> &amp; flash firmware',
    flash_step1_xiao: 'Plug in <strong>XIAO</strong> via USB-C',
    flash_step2_ats: 'Upload <strong>SSB Patch</strong> below (required!)',
    flash_step2_xiao: 'Pick the <code>USB JTAG/serial</code> port',
    flash_step3_ats: '<strong>Done</strong> — PCSK-225 clock works',
    flash_step3_xiao: '<strong>Done</strong> — open USB Monitor',
    flash_btn: 'Flash firmware (1 click)',
    flash_unsupported: 'Your browser does not support Web Serial (use Chrome, Edge, Opera, or Brave, or the CLI scripts below).',
    flash_not_allowed: 'Browser flashing requires HTTPS (or localhost).',
    flash_dl_bin: '↓ Download .bin',
    flash_ats_guide: 'Step-by-step guide',
    flash_simulator: '🖥️ LCD Simulator',
    show_ats_caption: 'The real firmware UI — rendered live',
    show_ats_f1: '320×170 LCD: PL / EN / 中文',
    show_ats_f2: 'Jedynka AM + PCSK-225',
    show_ats_f3: 'Auto-sync :57',
    show_ats_sim: 'Open 320×170 simulator →',
    show_ats_wiring: 'Wiring diagram',
    show_xiao_caption: 'Stationary HEAD + MAIN receiver (Rev 2.2)',
    show_xiao_f1: '1PPS + NMEA UART',
    show_xiao_f2: '4 status LEDs',
    show_xiao_docs: 'Assembly & production files ↓',
    ats_prev_title: 'ATS-Mini V4 hardware mod (⭐ Variant B: 1 × 1 kΩ resistor to Pin 19 = IO11)',
    disc_tag_15min: '~15 min',
    ats_prev_desc: 'Polskie Radio Jedynka 225 kHz AM works out-of-the-box without soldering. To decode PCSK-225 atomic time inside ESP32-S3, solder the <strong>⭐ recommended Variant B</strong> (verified on a physical ATS-Mini V4): <strong>SI4732 Pin 1 (LOUT)</strong> → a single <strong>1 kΩ</strong> resistor → <strong>ESP32-S3 Pin 19 = IO11</strong> (5th bottom-edge pad from the left on ESP32-S3-WROOM-1). Optional alternative: Variant A from the 3.5 mm jack (large pads, 3 passives). Click the diagram for full HD.',
    spk_warn: '🔇 <strong>Keep <code>Internal speaker: OFF</code> to receive PCSK-225 time</strong> (the default since v3.1; USB command <code>SPK OFF</code>). The built-in speaker amplifier heavily disturbs 225 kHz reception; with the speaker off the firmware keeps the optimal <code>RX_VOLUME = 58/63</code> level on <code>IO11</code>. To listen to Jedynka on the speaker, switch <code>Głośnik wewnętrzny: WŁ</code> (on) in the menu.',
    first_title: 'First start, step by step (after assembly)',
    first_tag: '5 steps',
    first_s1: '<strong>Antenna:</strong> screw the 225 kHz ferrite antenna (e.g. a DCF77 clock coil) into the SMA jack and lay the rod <strong>broadside (sideways) to the direction of Solec Kujawski</strong>, away from monitors and switching power supplies.',
    first_s2: '<strong>Switch the radio on</strong> with the side slider and make sure <strong><code>Głośnik wewnętrzny</code> (internal speaker) is <code>WYŁ</code> (off)</strong> — the default; the built-in speaker amplifier disturbs 225 kHz long-wave reception.',
    first_s3: '<strong>Antenna auto-tune:</strong> hold the encoder to open <strong><code>Menu Projektu</code></strong> → pick <strong><code>Auto-strojenie ant.</code></strong> → click once. The <code>SI4732</code> scans the antenna resonance and picks the best tuning (<code>ANTCAP</code>; with a DCF77 coil <code>AUTO</code> usually wins).',
    first_s4: '<strong>Clock:</strong> go back to the <strong><code>Zegar Atomowy</code></strong> screen (a short click cycles the live screens, including <code>Strojenie Anteny</code>). Watch the decoder <strong><code>CNR</code></strong> — good reception is <code>+12…+20 dB</code>. The <code>SI4732</code> chip <code>SNR</code> naturally reads <code>0–2 dB</code> in SSB even on a very clean signal and does not mean a badly tuned antenna. After a few tens of seconds the status turns green <strong><code>SYNCHR.</code></strong> with the exact official time.',
    first_s5: '<strong>Computer:</strong> plug in a USB data cable. In <strong><code>NTP Clock</code></strong> mode (selected automatically after the SSB patch upload) the radio shows up in Windows 10/11 without drivers as a network adapter <code>192.168.7.1</code>: web panel <code>http://192.168.7.1/</code> and an NTP Stratum 1 server for the Windows clock (<code>w32time</code>).',
    wintime_title: 'Windows clock from the radio (<code>192.168.7.1</code>)',
    wintime_tag: '2 minutes',
    wintime_script: '<strong>Double-click script:</strong> download <code>windows-ntp-usb.cmd</code> and double-click it. It asks for administrator rights itself (UAC prompt) and shows a simple menu: <code>[1]</code> set the Windows clock to the ATS-Mini V4 and sync now, <code>[2]</code> check the connection and time offset (<code>ping</code> + <code>w32tm /stripchart</code>), <code>[3]</code> open the web panel, <code>[4]</code> restore <code>time.windows.com</code>, <code>[0]</code> exit. From the command line: <code>windows-ntp-usb.cmd set|check|panel|reset</code>.',
    wintime_dl: '⬇️ Download windows-ntp-usb.cmd',
    wintime_click: '<strong>Without a script (just clicks):</strong> Control Panel → Clock and Region → Date and Time (<code>timedate.cpl</code>) → “Internet Time” tab → “Change settings…” → enter <code>192.168.7.1</code> → “Update now” → OK.',
    wintime_cmd: '<strong>Advanced (CMD as administrator):</strong> <code>w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update</code>, <code>w32tm /resync /force</code>, test <code>w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3</code>; back: <code>w32tm /config /manualpeerlist:"time.windows.com,0x9" /syncfromflags:manual /reliable:no /update</code>.',
    ats_open_hd: 'Open HD diagram (PNG)',
    ats_open_pdf: 'KiCad 10 schematic (PDF, 0/0 ERC)',
    hw_diy_title: 'Assemble the XIAO ESP32-S3 receiver (HEAD + MAIN, 4 steps)',
    step1_t: 'L1 Ferrite Coil',
    step1_d: 'Solder the 2 leads of the ~1.5 mH ferrite rod coil (e.g. from a DCF77 module) to <code>L1</code> on <code>HEAD</code>. Trimmer <code>CT1</code> is optional (DNP).',
    step2_t: '3-pin HEAD↔MAIN Cable',
    step2_d: 'Connect <code>J1</code> ↔ <code>J2</code> with a shielded 3-wire cable (0.5–2 m: <code>+5V_HEAD</code>, signal, <code>GND</code>) to keep the antenna away from PC noise.',
    step3_t: 'XIAO ESP32-S3',
    step3_d: 'Solder two 1×7 female headers into <code>U5</code> on <code>MAIN</code> and plug in <strong>Seeed Studio XIAO ESP32-S3</strong> with USB-C facing the top edge.',
    step4_t: 'USB-C + 1 click',
    step4_d: 'Plug in USB-C, click <strong>“Flash firmware (1 click)”</strong> at the top, and rotate the ferrite rod for peak CNR.',
    head_cap: 'L1 ferrite tank + JFET follower (9 JLCPCB SMDs)',
    main_cap: '15.6 kHz RF/IF frontend + J6 audio out + 4 LEDs + XIAO ESP32-S3 (50 JLCPCB SMDs)',
    dl_head_zip: 'HEAD bundle (JLCPCB PCBA)',
    dl_main_zip: 'MAIN bundle (JLCPCB PCBA)',
    hw_docs_link: 'JLCPCB guide & BOM',
    cli_title: 'Bootloader (BOOT) tips & flashing from the terminal (CLI)',
    cli_desc: 'Flash the exact same <code>.bin</code> image with one command from the repository root:',
    fallback_title: 'Web Serial is unavailable in this browser (e.g. Firefox / Safari)',
    fallback_desc: 'Open this page in Chrome/Edge, or flash with the CLI command (expanded below).',
    flash_boot_tip_ats: '<strong>BOOT (ATS-Mini V4):</strong> if the port does not respond, hold the rotary encoder push-button (or BOOT / GPIO0) while powering on or plugging in USB-C.',
    flash_boot_tip_xiao: '<strong>BOOT (XIAO):</strong> if the port does not respond, hold <strong>BOOT (B)</strong> on XIAO, press & release <strong>RESET (R)</strong>, then release <strong>BOOT</strong>.',
    mon_title: 'Live Monitor',
    mon_eyebrow: 'USB-C • 115200 baud • Web Serial',
    mon_connect: 'Connect USB',
    mon_disconnect: 'Disconnect',
    mon_demo: 'Demo Mode',
    mon_demo_stop: 'Stop Demo',
    conn_disconnected: 'Disconnected',
    conn_connected: 'Connected (USB)',
    conn_demo: 'Demo Mode',
    clock_local_label: 'Local time (Poland)',
    clock_waiting: 'Waiting for 225 kHz signal…',
    clock_utc: 'UTC:',
    clock_age: 'Frame age:',
    prog_title: 'Minute • PCSK-225 frame every 3 s',
    sig_title: '225 kHz Signal (CNR)',
    sig_hint: 'Rotate the ferrite rod perpendicular to Solec Kujawski to maximize CNR and minimize phase noise.',
    sig_none: 'No data',
    sig_weak: 'Weak — rotate antenna',
    sig_fair: 'Fair',
    sig_good: 'Good',
    sig_great: 'Excellent',
    met_phase: 'Phase RMS noise',
    met_fif: 'IF (target 988.70 Hz)',
    met_adc: 'ADC RMS (min..max)',
    met_last_frm: 'Last frame',
    tab_ats: '📻 ATS-Mini V4',
    tab_audio: '🎧 Audio & Denoising',
    tab_wifi: '📶 Wi-Fi & NTP Server',
    tab_diag: '🛠️ Diagnostics (LEDs & Console)',
    ats_card_title: 'ATS-Mini V4 Radio (SI4732)',
    ats_card_eyebrow: 'SI4732-A10 (I2C) • 320×170 LCD (ST7789/GC9307) • ADC2 IO11',
    ats_si_ok: 'SI4732: OK',
    ats_si_fail: 'SI4732: error',
    ats_si_unknown: 'SI4732: —',
    ats_patch_none: 'SSB Patch: none',
    ats_patch_ok: 'SSB Patch: loaded (NVS)',
    ats_met_mode: 'Mode / Frequency',
    ats_met_rf: 'SI4732 RSSI / SNR',
    ats_met_bfo: 'BFO / Volume / Speaker',
    ats_met_adc: 'IO11 (Pin 19) Audio Level',
    ats_btn_am: 'Jedynka 225 kHz AM',
    ats_btn_eczas: 'PCSK-225 (224 kHz USB)',
    ats_btn_lw: 'Long Wave (LW)',
    ats_btn_spk: 'Speaker',
    ats_btn_ant_tune: '📡 Antenna auto-tune',
    ats_btn_ant_stop: '⏹ Stop scan',
    ats_ant_manual: 'manual',
    ats_ant_scanning: 'scanning…',
    ats_patch_title: 'SI4732 SSB Patch',
    ats_patch_required_badge: 'Required for clock',
    ats_patch_required_desc: '<strong>Very important:</strong> without this patch, the <strong>PCSK-225 (225 kHz) atomic clock will NOT work</strong> — the radio can only receive regular AM (Jedynka 225 kHz).',
    ats_patch_dl_btn: 'Download patch_full.h',
    ats_patch_hint: 'Connect your ATS-Mini V4 over USB to upload <code>patch_full.h</code>. The file is processed locally inside your browser.',
    ats_patch_upload: 'Choose file (.h / .bin)',
    ats_patch_clear: 'Clear patch from NVS',
    ats_patch_s1_t: 'Download <code>patch_full.h</code>',
    ats_patch_s1_d: 'Open the link and save the file (<code>Ctrl+S</code> as <code>patch_full.h</code>).',
    ats_patch_s2_t: 'Connect radio via USB',
    ats_patch_s2_d: 'After flashing firmware, click below and select the radio port.',
    ats_patch_s3_t: 'Drop the file — done',
    ats_patch_s3_d: 'Drag <code>patch_full.h</code> below. The radio saves it to NVS and starts the clock.',
    ats_patch_drop: 'Drop patch_full.h here',
    ats_patch_drop_sub: 'or click to choose a file from disk (.h / .bin)',
    ats_patch_drop_off: 'Click “Connect USB” in step 2 above first.',
    ats_patch_err_html: 'This looks like a saved HTML page! Download the file directly from the <strong>Download patch_full.h</strong> link above (<code>Ctrl+S</code>).',
    ats_patch_err_compressed: 'This looks like a compressed version or wrong file. Use <code>patch_full.h</code> from the link above.',
    ats_patch_err_empty: 'The file is empty — choose the downloaded <code>patch_full.h</code> file (or raw <code>.bin</code>).',
    ats_patch_err_too_large: 'The file is too large (more than 16 KB of patch data). Use <code>patch_full.h</code> from the link above.',
    ats_patch_sending: 'Uploading SSB patch ({len} B, CRC {crc})… {pct}%',
    ats_patch_sent: 'SSB patch sent ({len} B, CRC {crc}) — waiting for the NVS save confirmation…',
    ats_patch_saved: '✅ SSB patch saved to NVS and active (PCSK-225).',
    ats_patch_saved_crc: '✅ SSB patch saved to NVS and active (PCSK-225), CRC {crc}.',
    ats_patch_saved_crc_len: '✅ SSB patch saved to NVS and active (PCSK-225), {len} B, CRC {crc}.',
    ats_patch_crc_mismatch: 'The radio saved a different SSB patch CRC: expected {want}, radio reported {got}.',
    ats_patch_len_mismatch: 'The radio saved a different SSB patch length: expected {want} B, radio reported {got} B.',
    ats_patch_cleared: 'SSB patch cleared from NVS.',
    ats_patch_clear_mismatch: 'The radio still reports the SSB patch after it was cleared.',
    ats_patch_auto_time: '✅ SSB patch saved to NVS! The ATS-Mini V4 is rebooting into Plug &amp; Play <strong>NTP Clock</strong> mode (USB-NCM 303A:4002, network adapter <code>192.168.7.1</code>) — Web Serial is no longer needed. Open <code>http://192.168.7.1/</code>; back to <strong>Monitor</strong>: the button on that radio page, the LCD menu (“Tryb USB”) or hold the encoder at power-on.',
    ats_patch_err_fw: 'The radio rejected the patch ({why}). Use <code>patch_full.h</code> from the link above.',
    ats_patch_moved_note: 'Upload the SI4732 SSB patch (required for the PCSK-225 clock) directly in the <strong>⚡ Flash</strong> tab.',
    ats_goto_flash_patch: '⚡ Upload SSB Patch →',
    ats_am_patch_unknown: 'AM patch: —',
    ats_am_patch_none: 'AM patch: none',
    ats_am_patch_ok: 'AM patch: loaded (NVS)',
    ats_am_patch_active: 'active',
    ats_am_patch_idle: 'inactive',
    ats_am_patch_title: 'Optional AM patch',
    ats_am_patch_desc: 'You upload the file yourself. Without it the radio stays on stock AM. An AM patch does not replace the SSB patch and is not required for the PCSK-225 clock.',
    ats_am_patch_drop: 'Drop the AM patch file here',
    ats_am_patch_drop_sub: 'or click to choose a file from disk (.h / .bin)',
    ats_am_patch_hint: 'Connect the radio in Monitor mode to upload your own AM patch. The file stays in the browser.',
    ats_am_patch_upload: 'Choose AM file (.h / .bin)',
    ats_am_patch_clear: 'Clear AM patch from NVS',
    ats_am_patch_sending: 'Uploading AM patch ({len} B, CRC {crc})… {pct}%',
    ats_am_patch_sent: 'AM patch sent ({len} B, CRC {crc}) — waiting for the NVS save confirmation…',
    ats_am_patch_saved: '✅ AM patch saved to NVS.',
    ats_am_patch_saved_crc: '✅ AM patch saved to NVS, CRC {crc}.',
    ats_am_patch_saved_crc_len: '✅ AM patch saved to NVS, {len} B, CRC {crc}.',
    ats_am_patch_crc_mismatch: 'The radio saved a different AM patch CRC: expected {want}, radio reported {got}.',
    ats_am_patch_len_mismatch: 'The radio saved a different AM patch length: expected {want} B, radio reported {got} B.',
    ats_am_patch_cleared: 'AM patch cleared from NVS.',
    ats_am_patch_clear_mismatch: 'The radio still reports the AM patch after it was cleared.',
    ats_am_patch_err: 'The radio rejected the AM patch ({why}).',
    ats_am_patch_err_file: 'This file is not an uncompressed AM patch. Use your own .h or .bin file.',
    ats_goto_flash_am: '⚡ Upload AM patch →',
    tab_usb: '🔌 USB Mode (Plug & Play)',
    usb_title: 'USB Mode (Plug & Play Linux + Windows)',
    usb_eyebrow: 'ESP32-S3 USB-OTG • TinyUSB • no drivers',
    usb_m_monitor: 'Monitor (default)',
    usb_m_monitor_d: 'This page: CLI, telemetry, SSB patch, AUD audio.',
    usb_m_ntp: 'NTP Clock (USB-NCM)',
    usb_m_ntp_d: 'Network adapter over the USB cable: <code>192.168.7.1</code> — NTP Stratum 1 and a web panel. Wi-Fi stays OFF.',
    usb_m_custom: 'Custom (optional)',
    usb_m_custom_d: 'Your own set from the LCD menu checkboxes: <code>NTP + WWW</code>, <code>Radio (Audio)</code> (16 kHz USB microphone), <code>Time (NMEA)</code> (COM port). The checkboxes only appear in the menu once this mode is selected.',
    usb_ntp_howto: 'Windows time from the radio: download <a href="./tools/windows-ntp-usb.cmd" download>windows-ntp-usb.cmd</a> and double-click it (it asks for administrator rights itself), or without a script: <code>timedate.cpl</code> → “Internet Time” → “Change settings…” → <code>192.168.7.1</code> → “Update now”. Manually (CMD as administrator): <code>w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update</code> and <code>w32tm /resync /force</code> · test: <code>w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3</code>. Linux (<code>chrony</code>): <code>server 192.168.7.1 iburst</code>. Panel: <code>http://192.168.7.1/</code>. The radio DHCP hands out no gateway and no DNS — the computer keeps its internet over its own Wi-Fi.',
    usb_note: 'After a mode change the radio stores it in NVS and reboots — your computer detects a new USB device (new PID). After the SSB patch upload the radio switches to <strong>NTP Clock</strong> by itself; that mode has no COM port: to upload the patch over Web Serial or use the CLI, go back to Monitor with the “Monitor mode” button on <code>http://192.168.7.1/</code> (or <code>curl -X POST http://192.168.7.1/api/usb?mode=monitor</code>), the LCD menu (<code>Tryb USB → Monitor</code>) or by holding the encoder at power-on.',
    usb_boot_btn: '⚙️ BOOT mode (flashing)',
    usb_boot_hint: 'Sends <code>BOOTLOADER</code> → ESP32-S3 ROM (port “USB JTAG/serial”, 303A:1001). Then pick that new port in the Web Flasher. Without a COM port: ATS-Mini menu “Tryb wgrywania (BOOT)” or the BOOT button.',
    usb_switching: '🔄 Switching to “{mode}” — the radio stores NVS and restarts USB. The port disappears for a moment; in Monitor mode reconnect, in NTP Clock mode open <code>http://192.168.7.1/</code>.',
    usb_already: '“{mode}” mode is already active.',
    usb_boot_sent: '⚙️ The radio is entering BOOT (ROM) mode. Open the “Flash” tab and pick the “USB JTAG/serial debug unit” port (303A:1001).',
    usb_reboot_disconnected: 'The USB device is rebooting (mode change) — this is expected. Reconnect once the new port appears.',
    usb_pill_unknown: 'USB: —',
    show_ats_patch: '⚠️ SSB Patch — required for clock ↓',
    show_ats_verified: '✅ Verified on a physical ATS-Mini V4 — photos ↓',
    hwv_title: 'Tested on a physical ATS-Mini V4',
    hwv_badge: '✓ Verified 16 Dec 2026',
    hwv_lead: 'This project\'s firmware synchronized PCSK-225 atomic time from Solec Kujawski on a real radio — with a ferrite rod antenna from a DCF77 clock and the <strong>⭐ recommended Variant B (<code>1 kΩ</code>)</strong>.',
    hwv_chk_sync: 'PCSK-225 clock <strong>SYNCHR.</strong> — <code>21:26:51</code>, Wednesday 16.12.2026 CET, <code>CNR +14.7 dB</code>',
    hwv_chk_nmea: 'NTP Clock over the USB cable (USB-NCM <code>303A:4002</code>, <code>192.168.7.1</code>): Windows 11 ARM64 <code>UsbNcm</code> with no driver install, <code>w32tm</code> Stratum 1 at ~2 ms delay, laptop internet unchanged',
    hwv_chk_mod: '⭐ Variant B: SI4732 Pin 1 <code>LOUT</code> → a single <code>1 kΩ</code> resistor → ESP32 Pin 19 <code>IO11</code>',
    hwv_chk_ant: 'Antenna auto-tune <code>ANTCAP</code>: <code>AUTO</code> hits the DCF77 coil resonance (<code>READANTCAP ≈ 2900</code>)',
    hwv_cap_clock: '<strong>PCSK-225 clock synchronized</strong> — DCF77 ferrite antenna, <code>Głośnik: WYŁ</code> (speaker off). File name <code>20261216_212651</code> = the second the photo was taken, matching the LCD.',
    hwv_cap_back: '<strong>Board rear before soldering</strong> — <code>ESP32-S3-N16R8</code> module and <code>SI4732-A10</code>.',
    hwv_cap_mod: '<strong>⭐ Variant B soldered</strong> — a single <code>1 kΩ</code> resistor from SI4732 Pin 1 <code>LOUT</code> to ESP32-S3 Pin 19 <code>IO11</code>.',
    hwv_untested: '<strong>Not yet tested on hardware:</strong> NTP Clock mode on Linux (<code>cdc_ncm</code> + <code>chrony</code>) and macOS, Variant A (3.5 mm jack) and the XIAO ESP32-S3 Rev 2.2 board (<code>HEAD</code> + <code>MAIN</code>) — so far covered only by host tests, CI and the simulator.',
    flash_boot_note: 'Radio already runs firmware v2.2+? Enter <strong>BOOT mode</strong> first (ATS-Mini: long-press the knob → MENU PROJEKTU → “Tryb wgrywania (BOOT)”, or USB Monitor → 🔌 USB Mode → ⚙️ BOOT mode), then click “Flash” and pick the <code>USB JTAG/serial debug unit</code> port.',
    audio_title: 'Polskie Radio Jedynka AM — Live Audio & Denoising',
    audio_eyebrow: '225 kHz clock + Jedynka AM simultaneously (Rev 2.2)',
    audio_demo_start: '▶ Test audio (Demo)',
    audio_demo_stop: '■ Stop audio test',
    rx_mode_label: 'Receiver mode (ESP32-S3)',
    rx_ctrl_disconnected: 'Connect over USB-C to switch receiver mode and audio outputs.',
    rx_ctrl_connected: 'Live control via USB-Serial commands.',
    mode_time: '225 kHz Clock (narrow IF)',
    mode_radio: 'Clock + Jedynka AM (wide IF)',
    grp_device: 'On the device (ESP32-S3)',
    grp_browser: 'In the browser (0% ESP32 load)',
    sw_usb_label: 'Live USB audio',
    sw_usb_sub: '8 kHz G.711 µ-law → Web Audio. OFF by default.',
    sw_pin_label: 'J6 AUDIO_OUT (D2 / GPIO3)',
    sw_pin_sub: 'Analog 312.5 kHz PWM + RC filter on MAIN Rev 2.2.',
    sw_esp_dnr_label: 'ESP32 Noise Blanker (DNR)',
    sw_esp_dnr_sub: 'Suppresses impulse crackle on the 8 kHz AM channel. OFF by default.',
    sw_dsp_label: 'DSP Denoising (DNR)',
    sw_dsp_sub: '300–3100 Hz speech band + Auto-Notch (100 Hz, 989 Hz, 4.2 kHz).',
    sw_ai_label: 'AI Speech Denoising',
    sw_ai_sub: 'Experimental spectral voice gate in Web Audio API.',
    details_tech: 'Technical details',
    audio_honest_note: '<strong>Live in Rev 2.2:</strong> Simultaneous reception of <strong>Polskie Radio Program I (Jedynka, AM on 225 kHz)</strong> and the <strong>PCSK-225 atomic clock (PM on 225 kHz)</strong> runs on a single XIAO ESP32-S3. In wideband mode (LO = 215.05 kHz, IF = 9.95 kHz), the DSP separates the clock channel (DDC → 988.7 Hz) and the 8 kHz AM envelope (orthogonal to ±1 rad PM) to both hardware <code>J6 AUDIO_OUT (D2/GPIO3)</code> and opt-in USB audio. Both browser Web Audio filters (DSP DNR & AI speech) remain OFF by default with 0% ESP32 CPU load.',
    wifi_title: 'Wi-Fi, Web Radio & NTP Server',
    wifi_eyebrow: 'Opt-in • OFF by default • HTTP + /radio.wav + NTP UDP:123',
    wifi_st_off: 'OFF',
    wifi_st_ap: 'AP',
    wifi_st_connecting: 'Connecting…',
    wifi_st_connected: 'Connected',
    wifi_sw_label: 'Enable Wi-Fi server',
    wifi_sw_sub: 'OFF by default (225 kHz RF silence). Without a saved network it starts its own AP: <code>eczas-ats-mini-serwer</code> (XIAO: <code>eCzas-225kHz</code>).',
    wifi_sync_info: '⏱️ Every hour at <strong>xx:57</strong> the ATS-Mini V4 pauses Wi-Fi to listen for PCSK-225, then resumes HTTP and NTP after a verified frame (CRC OK, at the latest by xx:00).',
    wifi_creds_title: 'Save your own Wi-Fi network (SSID & password)',
    wifi_ssid_label: 'Wi-Fi network name (SSID)',
    wifi_pass_label: 'Password (blank = open network)',
    wifi_save_btn: 'Save network & connect',
    wifi_link_dash: 'Web Dashboard (clock & status)',
    wifi_link_radio: 'Audio stream (phone / VLC)',
    wifi_link_ntp: 'Stratum-1 NTP Time Server',
    wifi_honest_note: '<strong>RF silence first:</strong> Wi-Fi is <strong>OFF by default on every boot</strong>, and runs at reduced <strong>11 dBm</strong> TX power on Core 0 when enabled (zero conflict with <code>ADC1_CH0 / GPIO1</code>). For best 225 kHz long-wave CNR, keep the <code>HEAD</code> ferrite antenna <strong>1–2 m</strong> away from the <code>MAIN</code> board.',
    leds_title: 'Status LEDs',
    leds_sub: 'MAIN board D1–D4 (mirrored from telemetry)',
    led_frm_desc: 'Frame (D1)',
    led_dcd_desc: 'Carrier (D2)',
    led_fix_desc: 'Time Lock (D3)',
    led_pps_desc: '1 Hz Pulse (D4)',
    cmd_send: 'Send',
    state_off: 'OFF',
    state_on: 'ON',
    chain_bypass: 'Chain: Raw (bypass)',
    chain_dsp: 'Chain: DSP (DNR)',
    chain_ai: 'Chain: AI Speech',
    chain_both: 'Chain: DSP + AI Speech',
    log_all: 'All',
    log_autoscroll: 'Autoscroll',
    log_pause: 'Pause',
    log_resume: 'Resume',
    log_copy: 'Copy',
    log_copied: 'Copied!',
    log_clear: 'Clear',
    hw_ats_link: 'ATS-Mini V4 Guide',
    footer_hw: 'DIY hardware (XIAO)',
    footer_left: 'PCSK-225 Time Receiver (225 kHz, GUM / Solec Kujawski) • Open Source',
    tz_winter: 'CET (winter UTC+1)',
    tz_summer: 'CEST (summer UTC+2)',
    clip_warn: 'CLIPPING!',
    a_home: 'PCSK-225 — home page',
    a_fw_version: 'Firmware version (ESP Web Tools manifest)',
    a_board_select: 'Board / receiver selection',
    a_steps: '3 steps',
    a_board_preview: 'Selected board preview',
    a_open_sim: 'Open the ATS-Mini V4 screen simulator',
    a_img_main_xiao: 'MAIN board 94x56 mm with XIAO ESP32-S3 (top view)',
    a_open_wiring: 'Open the full ATS-Mini V4 soldering diagram (2400×1500)',
    a_img_wiring: 'PCSK-225 mod wiring diagram on the ATS-Mini V4 board (Pin 19 IO11)',
    a_img_head: 'HEAD antenna board 45x28 mm (top view)',
    a_img_main: 'MAIN board 94x56 mm (top view)',
    a_cnr_meter: 'CNR level in dB',
    a_mon_panels: 'Monitor panels',
    a_ats_mode: 'ATS-Mini V4 radio mode',
    a_ats_bfo_vol: 'ATS-Mini V4 BFO and volume',
    a_ats_ant: 'ATS-Mini V4 antenna auto-tune (SI4732 ANTCAP)',
    a_ats_lang: 'ATS-Mini V4 LCD language (LANG PL|EN|ZH command, saved in NVS)',
    a_ats_ant_pill: 'SI4732 ANTCAP (0 = AUTO, 1..6143 manual) / READANTCAP',
    a_ats_ant_tune: 'ANT TUNE: scans ANTCAP 1..6143 and compares with AUTO (~13–16 s); the better setting is saved to NVS',
    a_ats_ant_auto: 'ANTCAP AUTO: let the SI4732 pick the antenna tuning capacitor automatically',
    a_open_photo: 'Open the full-resolution photo',
    a_img_hwv_clock: 'Synchronized PCSK-225 atomic clock on a physical ATS-Mini V4: SYNCHR., 21:26:51, Wednesday 16.12.2026 CET, CNR +14.7 dB, DCF77 ferrite antenna',
    a_img_hwv_back: 'ATS-Mini V4 board rear before soldering: ESP32-S3-N16R8 module and SI4732-A10 chip',
    a_img_hwv_mod: 'ATS-Mini V4 board with a 1 kΩ resistor soldered from SI4732 Pin 1 (LOUT) to ESP32-S3 Pin 19 (IO11)',
    a_rx_mode: 'Receive mode',
    a_led_d1: 'D1 (GPIO2) — time frame received (500 ms)',
    a_led_d2: 'D2 (GPIO4) — 225 kHz carrier detected',
    a_led_d3: 'D3 (GPIO5) — time sync (FIX)',
    a_led_d4: 'D4 (GPIO6) — 1PPS second pulse (100 ms)',
    a_log_filter: 'Log filter',
    a_docs: 'Documentation',
    page_title: 'PCSK-225 (225 kHz) — Firmware flasher & clock monitor (ATS-Mini V4 & XIAO ESP32-S3)',
    ant_tips_title: 'How to boost 225 kHz antenna reception?',
    ant_tips_tag: '5 tips',
    ant_tips_1: '<strong>A longer, thicker ferrite rod</strong> — e.g. <code>Ø 10 × 140–200 mm</code> instead of the short rod from a DCF77 clock. A larger collecting area for the 225 kHz long wave gives a clearly stronger signal.',
    ant_tips_2: '<strong>Good copper wire</strong> — <code>0.2–0.3 mm</code> enamelled winding wire or RF litz wire, plus a short copper lead to the SMA plug. Lower winding resistance raises the <em>Q</em> factor of the resonant circuit and strengthens reception.',
    ant_tips_3: '<strong>Keep away from noise sources</strong> — laptop, USB cable, monitor, switching power supplies. Running on battery or using a short shielded cable works best.',
    ant_tips_4: '<strong>Broadside (sideways) to Solec Kujawski</strong> — that is where the rod picks up the most of the transmitter field.',
    ant_tips_5: '<strong>Usually no capacitor needed</strong> — measured: when <code>Auto-strojenie ant.</code> lands mid-scale on <code>ANTCAP</code> (about <code>2900/6143</code> with a DCF77 coil), the circuit is already resonant and no external capacitor is needed.',
    frame_counter: 'OK: {ok} • RS: {rs} • Err: {bad}',
    ats_adc_listen: 'TIME LISTEN {pct}% (Wi-Fi in {rem})',
    ats_adc_paused: 'Wi-Fi ON (ADC2 paused)',
    wifi_st_listen: 'TIME LISTEN (xx:57)',
    err_prefix: 'Error',
    clock_flag_tzc: 'TZC (DST change)',
  },
  zh: {
    nav_flash: '⚡ 烧录',
    nav_monitor: '📡 USB 监视器',
    nav_simulator: '🖥️ 模拟器',
    nav_quickstart: '10 分钟上手',
    nav_releases: '版本发布',
    board_recommended: '推荐',
    board_diy: 'DIY',
    board_ats_desc: '现成收音机 + 1 根线',
    board_xiao_desc: '自制 HEAD + MAIN 电路板',
    flash_eyebrow: '免安装 • Chrome / Edge / Opera',
    flash_title: '一键打造 PCSK‑225 原子钟',
    hero_lead_ats: '把 ATS-Mini V4 口袋收音机变成由 Solec Kujawski 发射的 PCSK-225（225 kHz）授时信号校准的时钟——Jedynka AM 广播开箱即听。',
    hero_lead_xiao: '为固定式 XIAO ESP32-S3 接收机烧录 PCSK-225（225 kHz）授时固件——带 1PPS、NMEA 输出和 4 个状态指示灯。',
    flash_step1_ats: '连接 <strong>ATS-Mini V4</strong> 并烧录固件',
    flash_step1_xiao: '用 USB-C 连接 <strong>XIAO</strong>',
    flash_step2_ats: '在下方上传 <strong>SSB 补丁</strong>（必需！）',
    flash_step2_xiao: '选择 <code>USB JTAG/serial</code> 端口',
    flash_step3_ats: '<strong>完成</strong>——PCSK-225 时钟开始工作',
    flash_step3_xiao: '<strong>完成</strong>——打开 USB 监视器',
    flash_btn: '烧录固件（一键）',
    flash_unsupported: '您的浏览器不支持 Web Serial（请使用 Chrome、Edge、Opera 或 Brave，或使用下方的命令行脚本）。',
    flash_not_allowed: '浏览器烧录需要 HTTPS 连接（或 localhost）。',
    flash_dl_bin: '↓ 下载 .bin',
    flash_ats_guide: '分步指南',
    flash_simulator: '🖥️ 屏幕模拟器',
    show_ats_caption: '真实固件界面——实时渲染',
    show_ats_f1: '320×170 屏幕：PL / EN / 中文',
    show_ats_f2: 'Jedynka AM + PCSK-225',
    show_ats_f3: ':57 自动对时',
    show_ats_sim: '打开 320×170 模拟器 →',
    show_ats_wiring: '焊接示意图',
    show_xiao_caption: '固定式 HEAD + MAIN 接收机（Rev 2.2）',
    show_xiao_f1: '1PPS + NMEA UART',
    show_xiao_f2: '4 个状态 LED',
    show_xiao_docs: '组装与生产文件 ↓',
    ats_prev_title: 'ATS-Mini V4 硬件改装（⭐ 方案 B：1 个 1 kΩ 电阻接到第 19 脚 = IO11）',
    disc_tag_15min: '约 15 分钟',
    ats_prev_desc: '波兰广播电台 Jedynka 225 kHz AM 无需焊接即可收听。若要在 ESP32-S3 中解码 PCSK-225 原子钟时间，请焊接 <strong>⭐ 推荐方案 B</strong>（已在实体 ATS-Mini V4 上验证）：<strong>SI4732 第 1 脚（LOUT）</strong> → 仅 1 个 <strong>1 kΩ</strong> 电阻 → <strong>ESP32-S3 第 19 脚 = IO11</strong>（ESP32-S3-WROOM-1 底边从左数第 5 个焊盘）。可选备选方案：方案 A，从 3.5 mm 耳机插孔取信号（焊盘大，3 个无源元件）。点击图片可查看高清全图。',
    spk_warn: '🔇 <strong>接收 PCSK-225 授时信号时请保持 <code>Głośnik wewnętrzny: WYŁ</code>（内置扬声器：关闭）</strong>（v3.1 起为默认设置；USB 命令 <code>SPK OFF</code>）。内置扬声器功放会严重干扰 225 kHz 接收；扬声器关闭时，固件会在 <code>IO11</code> 上保持最佳电平 <code>RX_VOLUME = 58/63</code>。如需用扬声器收听 Jedynka，请在菜单中将 <code>Głośnik wewnętrzny</code> 设为 <code>WŁ</code>（开启）。',
    first_title: '组装后首次启动（分步说明）',
    first_tag: '5 步',
    first_s1: '<strong>天线：</strong>将 225 kHz 磁棒天线（例如 DCF77 电波钟的线圈）拧到 SMA 接口上，让磁棒<strong>侧面朝向（垂直于）Solec Kujawski 方向</strong>，并远离显示器和开关电源。',
    first_s2: '<strong>用侧面拨动开关打开收音机</strong>，并确认 <strong><code>Głośnik wewnętrzny</code>（内置扬声器）为 <code>WYŁ</code>（关闭）</strong>——这是默认设置；内置扬声器功放会干扰 225 kHz 长波接收。',
    first_s3: '<strong>天线自动调谐：</strong>长按旋钮打开 <strong><code>Menu Projektu</code></strong>（项目菜单）→ 选择 <strong><code>Auto-strojenie ant.</code></strong>（天线自动调谐）→ 单击一次。<code>SI4732</code> 会扫描天线谐振点并选出最佳调谐（<code>ANTCAP</code>；使用 DCF77 线圈时通常 <code>AUTO</code> 最佳）。',
    first_s4: '<strong>时钟：</strong>回到 <strong><code>Zegar Atomowy</code></strong>（原子钟）界面（短按可在各工作界面间切换，包括 <code>Strojenie Anteny</code> 天线调谐界面）。关注解码器的 <strong><code>CNR</code></strong>——良好接收为 <code>+12…+20 dB</code>。<code>SI4732</code> 芯片自身的 <code>SNR</code> 在 SSB 模式下即使信号非常干净也只显示 <code>0–2 dB</code>，这并不代表天线没调好。几十秒后状态将变为绿色 <strong><code>SYNCHR.</code></strong>（已同步），并显示精确的官方时间。',
    first_s5: '<strong>电脑：</strong>插入 USB 数据线。在 <strong><code>Zegar NTP</code></strong>（NTP 时钟）模式下（上传 SSB 补丁后自动启用），收音机在 Windows 10/11 中免驱显示为网卡 <code>192.168.7.1</code>：网页面板 <code>http://192.168.7.1/</code>，以及供 Windows 时钟（<code>w32time</code>）使用的 NTP Stratum 1 服务器。',
    wintime_title: '用收音机校准 Windows 时钟（<code>192.168.7.1</code>）',
    wintime_tag: '2 分钟',
    wintime_script: '<strong>双击脚本：</strong>下载 <code>windows-ntp-usb.cmd</code> 并双击运行。它会自动请求管理员权限（UAC 窗口）并显示简单菜单：<code>[1]</code> 将 Windows 时钟设为 ATS-Mini V4 并立即同步，<code>[2]</code> 检查连接和时间偏差（<code>ping</code> + <code>w32tm /stripchart</code>），<code>[3]</code> 打开网页面板，<code>[4]</code> 恢复 <code>time.windows.com</code>，<code>[0]</code> 退出。命令行用法：<code>windows-ntp-usb.cmd set|check|panel|reset</code>。',
    wintime_dl: '⬇️ 下载 windows-ntp-usb.cmd',
    wintime_click: '<strong>不用脚本（只需点击）：</strong>控制面板 → 时钟和区域 → 日期和时间（<code>timedate.cpl</code>）→「Internet 时间」选项卡 →「更改设置…」→ 输入 <code>192.168.7.1</code> →「立即更新」→ 确定。',
    wintime_cmd: '<strong>高级用法（以管理员身份运行 CMD）：</strong><code>w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update</code>，<code>w32tm /resync /force</code>，测试 <code>w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3</code>；恢复：<code>w32tm /config /manualpeerlist:"time.windows.com,0x9" /syncfromflags:manual /reliable:no /update</code>。',
    ats_open_hd: '打开高清示意图（PNG）',
    ats_open_pdf: 'KiCad 10 原理图（PDF，0/0 ERC）',
    hw_diy_title: '组装 XIAO ESP32-S3 接收机（HEAD + MAIN，4 步）',
    step1_t: 'L1 磁棒线圈',
    step1_d: '将约 1.5 mH 磁棒线圈（例如取自 DCF77 模块）的 2 根引线焊到 <code>HEAD</code> 板的 <code>L1</code> 焊盘上。微调电容 <code>CT1</code> 不需要（DNP）。',
    step2_t: 'HEAD↔MAIN 三芯线',
    step2_d: '用 3 芯屏蔽线（0.5–2 m：<code>+5V_HEAD</code>、信号、<code>GND</code>）连接 <code>J1</code> ↔ <code>J2</code>，让天线远离电脑干扰。',
    step3_t: 'XIAO ESP32-S3',
    step3_d: '在 <code>MAIN</code> 板的 <code>U5</code> 位置焊上 2 条 1×7 排母，并插入 <strong>Seeed Studio XIAO ESP32-S3</strong>，USB-C 口朝向上边缘。',
    step4_t: 'USB-C + 一键',
    step4_d: '插上 USB-C 线，点击页面顶部的 <strong>“烧录固件（一键）”</strong>，然后旋转磁棒以获得最高 CNR。',
    head_cap: 'L1 磁棒谐振回路 + JFET 跟随器（JLCPCB 贴片 9 个）',
    main_cap: '15.6 kHz 射频/中频前端 + J6 音频输出 + 4 个 LED + XIAO ESP32-S3（JLCPCB 贴片 50 个）',
    dl_head_zip: 'HEAD 资料包（JLCPCB PCBA）',
    dl_main_zip: 'MAIN 资料包（JLCPCB PCBA）',
    hw_docs_link: 'JLCPCB 指南与 BOM',
    cli_title: '引导模式（BOOT）提示与命令行（CLI）烧录',
    cli_desc: '在仓库根目录用一条命令烧录完全相同的 <code>.bin</code> 镜像：',
    fallback_title: '此浏览器不支持 Web Serial（例如 Firefox / Safari）',
    fallback_desc: '请在 Chrome/Edge 中打开本页，或使用命令行烧录（见下方展开内容）。',
    flash_boot_tip_ats: '<strong>BOOT（ATS-Mini V4）：</strong>如果端口无响应，请在上电或插入 USB-C 时按住旋钮按键（或 BOOT / GPIO0 按钮）。',
    flash_boot_tip_xiao: '<strong>BOOT（XIAO）：</strong>如果端口无响应，按住 XIAO 上的 <strong>BOOT（B）</strong>，按下并松开 <strong>RESET（R）</strong>，然后松开 <strong>BOOT</strong>。',
    mon_title: '实时监视器',
    mon_eyebrow: 'USB-C • 115200 波特 • Web Serial',
    mon_connect: '通过 USB 连接',
    mon_disconnect: '断开连接',
    mon_demo: '演示模式',
    mon_demo_stop: '停止演示',
    conn_disconnected: '未连接',
    conn_connected: '已连接（USB）',
    conn_demo: '演示模式',
    clock_local_label: '本地时间（波兰）',
    clock_waiting: '正在等待 225 kHz 信号…',
    clock_utc: 'UTC：',
    clock_age: '帧龄：',
    prog_title: '分钟 • 每 3 秒一帧 PCSK-225',
    sig_title: '225 kHz 信号（CNR）',
    sig_hint: '将磁棒旋转至与 Solec Kujawski 方向垂直，以获得最高 CNR 和最低相位噪声。',
    sig_none: '无数据',
    sig_weak: '弱——请旋转天线',
    sig_fair: '一般',
    sig_good: '良好',
    sig_great: '极佳',
    met_phase: '相位噪声 RMS',
    met_fif: '中频（目标 988.70 Hz）',
    met_adc: 'ADC RMS（最小..最大）',
    met_last_frm: '最后一帧',
    tab_ats: '📻 ATS-Mini V4',
    tab_audio: '🎧 音频与降噪',
    tab_wifi: '📶 Wi-Fi 与 NTP 服务器',
    tab_diag: '🛠️ 诊断（LED 与控制台）',
    ats_card_title: 'ATS-Mini V4 收音机（SI4732）',
    ats_card_eyebrow: 'SI4732-A10（I2C）• 320×170 LCD（ST7789/GC9307）• ADC2 IO11',
    ats_si_ok: 'SI4732：正常',
    ats_si_fail: 'SI4732：故障',
    ats_si_unknown: 'SI4732：—',
    ats_patch_none: 'SSB 补丁：无',
    ats_patch_ok: 'SSB 补丁：已加载（NVS）',
    ats_met_mode: '模式 / 频率',
    ats_met_rf: 'SI4732 RSSI / SNR',
    ats_met_bfo: 'BFO / 音量 / 扬声器',
    ats_met_adc: 'IO11（第 19 脚）音频电平',
    ats_btn_am: 'Jedynka 225 kHz AM',
    ats_btn_eczas: 'PCSK-225（224 kHz USB）',
    ats_btn_lw: '长波（LW）',
    ats_btn_spk: '扬声器',
    ats_btn_ant_tune: '📡 天线自动调谐',
    ats_btn_ant_stop: '⏹ 停止扫描',
    ats_ant_manual: '手动',
    ats_ant_scanning: '扫描中…',
    ats_patch_title: 'SI4732 SSB 补丁',
    ats_patch_required_badge: '时钟功能必需',
    ats_patch_required_desc: '<strong>非常重要：</strong>没有此补丁，<strong>PCSK-225（225 kHz）原子钟功能无法工作</strong>——收音机只能接收普通 AM（Jedynka 225 kHz）。',
    ats_patch_dl_btn: '下载 patch_full.h',
    ats_patch_hint: '通过 USB 连接 ATS-Mini V4 以上传 <code>patch_full.h</code>。文件仅在您的浏览器本地处理。',
    ats_patch_upload: '选择文件（.h / .bin）',
    ats_patch_clear: '从 NVS 删除补丁',
    ats_patch_s1_t: '下载 <code>patch_full.h</code>',
    ats_patch_s1_d: '打开链接并保存文件（<code>Ctrl+S</code>，另存为 <code>patch_full.h</code>）。',
    ats_patch_s2_t: '通过 USB 连接收音机',
    ats_patch_s2_d: '烧录固件后，点击下方按钮并选择收音机端口。',
    ats_patch_s3_t: '拖入文件——完成',
    ats_patch_s3_d: '将 <code>patch_full.h</code> 拖到下方。收音机会把补丁保存到存储器中并启动时钟。',
    ats_patch_drop: '将 patch_full.h 拖到此处',
    ats_patch_drop_sub: '或点击从磁盘选择文件（.h / .bin）',
    ats_patch_drop_off: '请先在上方第 2 步点击“通过 USB 连接”。',
    ats_patch_err_html: '这看起来是保存下来的 HTML 网页！请直接通过上方 <strong>下载 patch_full.h</strong> 链接下载文件（<code>Ctrl+S</code>）。',
    ats_patch_err_compressed: '这看起来是压缩版本或错误的文件。请使用上方链接中的 <code>patch_full.h</code>。',
    ats_patch_err_empty: '文件为空——请选择已下载的 <code>patch_full.h</code>（或原始 <code>.bin</code>）。',
    ats_patch_err_too_large: '文件过大（补丁数据超过 16 KB）。请使用上方链接中的 <code>patch_full.h</code>。',
    ats_patch_sending: '正在上传 SSB 补丁（{len} B，CRC {crc}）… {pct}%',
    ats_patch_sent: 'SSB 补丁已发送（{len} B，CRC {crc}）——正在等待 NVS 保存确认…',
    ats_patch_saved: '✅ SSB 补丁已保存到 NVS 并已启用（PCSK-225）。',
    ats_patch_saved_crc: '✅ SSB 补丁已保存到 NVS 并已启用（PCSK-225），CRC {crc}。',
    ats_patch_saved_crc_len: '✅ SSB 补丁已保存到 NVS 并已启用（PCSK-225），{len} B，CRC {crc}。',
    ats_patch_crc_mismatch: '收音机保存了不同的 SSB 补丁 CRC：期望 {want}，收音机报告 {got}。',
    ats_patch_len_mismatch: '收音机保存了不同的 SSB 补丁长度：期望 {want} B，收音机报告 {got} B。',
    ats_patch_cleared: 'SSB 补丁已从 NVS 删除。',
    ats_patch_clear_mismatch: '删除后收音机仍报告 SSB 补丁。',
    ats_patch_auto_time: '✅ SSB 补丁已保存到 NVS！ATS-Mini V4 正在以即插即用 <strong>Zegar NTP</strong>（NTP 时钟）模式重启（USB-NCM 303A:4002，网卡 <code>192.168.7.1</code>）——不再需要 Web Serial。请打开 <code>http://192.168.7.1/</code>；返回 <strong>Monitor</strong>（监视器）模式：使用该收音机页面上的按钮、LCD 菜单（“Tryb USB”）或上电时按住旋钮。',
    ats_patch_err_fw: '收音机拒绝了该补丁（{why}）。请使用上方链接中的 <code>patch_full.h</code>。',
    ats_patch_moved_note: 'SI4732 SSB 补丁（PCSK-225 时钟必需）请直接在 <strong>⚡ 烧录</strong> 页面上传。',
    ats_goto_flash_patch: '⚡ 上传 SSB 补丁 →',
    ats_am_patch_unknown: 'AM 补丁：—',
    ats_am_patch_none: 'AM 补丁：无',
    ats_am_patch_ok: 'AM 补丁：已加载（NVS）',
    ats_am_patch_active: '使用中',
    ats_am_patch_idle: '未使用',
    ats_am_patch_title: '可选 AM 补丁',
    ats_am_patch_desc: '文件由你自己上传。没有该文件时，收音机保持普通 AM。AM 补丁不能代替 SSB 补丁，PCSK-225 时钟也不需要它。',
    ats_am_patch_drop: '将 AM 补丁文件拖到此处',
    ats_am_patch_drop_sub: '或点击从磁盘选择文件（.h / .bin）',
    ats_am_patch_hint: '请在 Monitor 模式下连接收音机，以上传你自己的 AM 补丁。文件只留在浏览器中。',
    ats_am_patch_upload: '选择 AM 文件（.h / .bin）',
    ats_am_patch_clear: '从 NVS 删除 AM 补丁',
    ats_am_patch_sending: '正在上传 AM 补丁（{len} B，CRC {crc}）… {pct}%',
    ats_am_patch_sent: 'AM 补丁已发送（{len} B，CRC {crc}）——正在等待 NVS 保存确认…',
    ats_am_patch_saved: '✅ AM 补丁已保存到 NVS。',
    ats_am_patch_saved_crc: '✅ AM 补丁已保存到 NVS，CRC {crc}。',
    ats_am_patch_saved_crc_len: '✅ AM 补丁已保存到 NVS，{len} B，CRC {crc}。',
    ats_am_patch_crc_mismatch: '收音机保存了不同的 AM 补丁 CRC：期望 {want}，收音机报告 {got}。',
    ats_am_patch_len_mismatch: '收音机保存了不同的 AM 补丁长度：期望 {want} B，收音机报告 {got} B。',
    ats_am_patch_cleared: 'AM 补丁已从 NVS 删除。',
    ats_am_patch_clear_mismatch: '删除后收音机仍报告 AM 补丁。',
    ats_am_patch_err: '收音机拒绝了 AM 补丁（{why}）。',
    ats_am_patch_err_file: '该文件不是未压缩的 AM 补丁。请使用你自己的 .h 或 .bin 文件。',
    ats_goto_flash_am: '⚡ 上传 AM 补丁 →',
    tab_usb: '🔌 USB 模式（即插即用）',
    usb_title: 'USB 模式（Linux + Windows 即插即用）',
    usb_eyebrow: 'ESP32-S3 USB-OTG • TinyUSB • 免驱',
    usb_m_monitor: 'Monitor 监视器（默认）',
    usb_m_monitor_d: '本页面使用：CLI、遥测、SSB 补丁、AUD 音频。',
    usb_m_ntp: 'NTP 时钟（USB-NCM）',
    usb_m_ntp_d: '通过 USB 线的网卡：<code>192.168.7.1</code>——NTP Stratum 1 和网页面板。Wi-Fi 保持关闭。',
    usb_m_custom: '自定义（可选）',
    usb_m_custom_d: '通过 LCD 菜单复选框自由组合：<code>NTP + WWW</code>、<code>Radio (Audio)</code>（16 kHz USB 麦克风）、<code>Czas (NMEA)</code>（COM 口）。只有选择此模式后，这些复选框才会出现在菜单中。',
    usb_ntp_howto: '用收音机校准 Windows 时间：下载 <a href="./tools/windows-ntp-usb.cmd" download>windows-ntp-usb.cmd</a> 并双击（会自动请求管理员权限），或者不用脚本：<code>timedate.cpl</code> →「Internet 时间」→「更改设置…」→ <code>192.168.7.1</code> →「立即更新」。手动（以管理员身份运行 CMD）：<code>w32tm /config /manualpeerlist:"192.168.7.1,0x8" /syncfromflags:manual /reliable:yes /update</code> 和 <code>w32tm /resync /force</code> · 测试：<code>w32tm /stripchart /computer:192.168.7.1 /dataonly /samples:3</code>。Linux（<code>chrony</code>）：<code>server 192.168.7.1 iburst</code>。面板：<code>http://192.168.7.1/</code>。收音机的 DHCP 不提供网关和 DNS——电脑仍通过自己的 Wi-Fi 上网。',
    usb_note: '切换模式后，收音机会把选择保存到 NVS 并重启——电脑会检测到新的 USB 设备（新的 PID）。上传 SSB 补丁后，收音机会自动切换到 <strong>NTP 时钟</strong>；该模式没有 COM 口：如需通过 Web Serial 上传补丁或使用 CLI，请通过 <code>http://192.168.7.1/</code> 上的“Monitor 模式”按钮（或 <code>curl -X POST http://192.168.7.1/api/usb?mode=monitor</code>）、LCD 菜单（<code>Tryb USB → Monitor</code>）或上电时按住旋钮返回 Monitor 模式。',
    usb_boot_btn: '⚙️ BOOT 模式（烧录）',
    usb_boot_hint: '发送 <code>BOOTLOADER</code> → ESP32-S3 ROM（端口“USB JTAG/serial”，303A:1001）。然后在 Web Flasher 中选择这个新端口。没有 COM 口时：ATS-Mini 菜单“Tryb wgrywania (BOOT)”或 BOOT 按钮。',
    usb_switching: '🔄 正在切换到“{mode}”——收音机正在保存 NVS 并重启 USB。端口会短暂消失；Monitor 模式下请重新连接，NTP 时钟模式下请打开 <code>http://192.168.7.1/</code>。',
    usb_already: '“{mode}”模式已处于激活状态。',
    usb_boot_sent: '⚙️ 收音机正在进入 BOOT（ROM）模式。请打开“烧录”页面并选择“USB JTAG/serial debug unit”端口（303A:1001）。',
    usb_reboot_disconnected: 'USB 设备正在重启（切换模式）——这是正常现象。新端口出现后请重新连接。',
    usb_pill_unknown: 'USB：—',
    show_ats_patch: '⚠️ SSB 补丁——时钟功能必需 ↓',
    show_ats_verified: '✅ 已在实体 ATS-Mini V4 上验证——照片 ↓',
    hwv_title: '已在实体 ATS-Mini V4 上测试',
    hwv_badge: '✓ 2026-12-16 验证',
    hwv_lead: '本项目固件已在真实收音机上同步了来自 Solec Kujawski 的 PCSK-225 原子钟时间——使用 DCF77 电波钟的磁棒天线和 <strong>⭐ 推荐方案 B（<code>1 kΩ</code>）</strong>。',
    hwv_chk_sync: 'PCSK-225 时钟 <strong>SYNCHR.</strong>（已同步）——<code>21:26:51</code>，2026-12-16 星期三 CET，<code>CNR +14.7 dB</code>',
    hwv_chk_nmea: '通过 USB 线的 NTP 时钟（USB-NCM <code>303A:4002</code>，<code>192.168.7.1</code>）：Windows 11 ARM64 <code>UsbNcm</code> 无需安装驱动，<code>w32tm</code> Stratum 1 延迟约 2 ms，笔记本网络不受影响',
    hwv_chk_mod: '⭐ 方案 B：SI4732 第 1 脚 <code>LOUT</code> → 仅 1 个 <code>1 kΩ</code> 电阻 → ESP32 第 19 脚 <code>IO11</code>',
    hwv_chk_ant: '天线自动调谐 <code>ANTCAP</code>：<code>AUTO</code> 正好落在 DCF77 线圈的谐振点（<code>READANTCAP ≈ 2900</code>）',
    hwv_cap_clock: '<strong>PCSK-225 时钟已同步</strong>——DCF77 磁棒天线，<code>Głośnik: WYŁ</code>（扬声器关闭）。文件名 <code>20261216_212651</code> = 拍照的精确秒数，与 LCD 一致。',
    hwv_cap_back: '<strong>焊接前的电路板背面</strong>——<code>ESP32-S3-N16R8</code> 模块和 <code>SI4732-A10</code>。',
    hwv_cap_mod: '<strong>⭐ 方案 B 已焊接</strong>——仅 1 个 <code>1 kΩ</code> 电阻，从 SI4732 第 1 脚 <code>LOUT</code> 接到 ESP32-S3 第 19 脚 <code>IO11</code>。',
    hwv_untested: '<strong>尚未在硬件上测试：</strong>Linux（<code>cdc_ncm</code> + <code>chrony</code>）和 macOS 上的 NTP 时钟模式、方案 A（3.5 mm 插孔）以及 XIAO ESP32-S3 Rev 2.2 电路板（<code>HEAD</code> + <code>MAIN</code>，目前为理论方案）——目前仅有主机测试、CI 和模拟器覆盖。',
    flash_boot_note: '收音机已运行 v2.2+ 固件？请先进入 <strong>BOOT 模式</strong>（ATS-Mini：长按旋钮 → MENU PROJEKTU →“Tryb wgrywania (BOOT)”，或 USB 监视器 → 🔌 USB 模式 → ⚙️ BOOT 模式），然后点击“烧录”并选择 <code>USB JTAG/serial debug unit</code> 端口。',
    audio_title: '波兰广播电台 Jedynka AM——收听与降噪',
    audio_eyebrow: '225 kHz 时钟 + Jedynka AM 同时接收（Rev 2.2）',
    audio_demo_start: '▶ 试听（演示）',
    audio_demo_stop: '■ 停止试听',
    rx_mode_label: '接收模式（ESP32-S3）',
    rx_ctrl_disconnected: '通过 USB-C 连接后可切换接收模式和音频输出。',
    rx_ctrl_connected: '通过 USB 串口命令实时控制。',
    mode_time: '225 kHz 时钟（窄中频）',
    mode_radio: '时钟 + Jedynka AM（宽中频）',
    grp_device: '设备端（ESP32-S3）',
    grp_browser: '浏览器端（ESP32 负载 0%）',
    sw_usb_label: 'USB 实时音频',
    sw_usb_sub: '8 kHz G.711 µ-law → Web Audio。默认关闭。',
    sw_pin_label: 'J6 AUDIO_OUT（D2 / GPIO3）',
    sw_pin_sub: 'MAIN Rev 2.2 板上的 312.5 kHz 模拟 PWM + RC 滤波。',
    sw_esp_dnr_label: 'ESP32 噪声消隐（DNR）',
    sw_esp_dnr_sub: '抑制 8 kHz AM 通道上的脉冲噼啪声。默认关闭。',
    sw_dsp_label: 'DSP 降噪（DNR）',
    sw_dsp_sub: '300–3100 Hz 语音频段 + 自动陷波（100 Hz、989 Hz、4.2 kHz）。',
    sw_ai_label: 'AI 语音降噪',
    sw_ai_sub: '基于 Web Audio API 的实验性频谱语音门限。',
    details_tech: '技术细节',
    audio_honest_note: '<strong>Rev 2.2 实时功能：</strong>单个 XIAO ESP32-S3 可同时接收 <strong>波兰广播电台第一套节目（Jedynka，225 kHz AM）</strong>和 <strong>PCSK-225 原子钟（225 kHz 相位调制）</strong>。在宽带模式下（LO = 215.05 kHz，IF = 9.95 kHz），DSP 将时钟通道（DDC → 988.7 Hz）与 8 kHz AM 包络（与 ±1 rad 相位调制正交）分离，输出到硬件 <code>J6 AUDIO_OUT (D2/GPIO3)</code> 和可选的 USB 音频。两个浏览器 Web Audio 滤波器（DSP DNR 与 AI 语音）默认关闭，ESP32 CPU 负载为 0%。',
    wifi_title: 'Wi-Fi、网络电台与 NTP 服务器',
    wifi_eyebrow: '可选 • 默认关闭 • HTTP + /radio.wav + NTP UDP:123',
    wifi_st_off: '关闭',
    wifi_st_ap: 'AP',
    wifi_st_connecting: '连接中…',
    wifi_st_connected: '已连接',
    wifi_sw_label: '启用 Wi-Fi 服务器',
    wifi_sw_sub: '默认关闭（保持 225 kHz 射频安静）。未保存网络时会启动自己的 AP：<code>eczas-ats-mini-serwer</code>（XIAO：<code>eCzas-225kHz</code>）。',
    wifi_sync_info: '⏱️ ATS-Mini V4 每小时 <strong>xx:57</strong> 会暂停 Wi-Fi 以接收 PCSK-225，在收到经校验的帧后（CRC OK，最迟 xx:00）恢复 HTTP 和 NTP。',
    wifi_creds_title: '保存您自己的 Wi-Fi 网络（SSID 和密码）',
    wifi_ssid_label: 'Wi-Fi 网络名称（SSID）',
    wifi_pass_label: '密码（留空 = 开放网络）',
    wifi_save_btn: '保存网络并连接',
    wifi_link_dash: '网页面板（时钟与状态）',
    wifi_link_radio: '音频流（手机 / VLC）',
    wifi_link_ntp: 'NTP Stratum 1 时间服务器',
    wifi_honest_note: '<strong>射频安静优先：</strong>Wi-Fi <strong>每次启动时默认关闭</strong>，启用后在 Core 0 上以降低的 <strong>11 dBm</strong> 发射功率运行（与 <code>ADC1_CH0 / GPIO1</code> 无冲突）。为获得最佳 225 kHz 长波 CNR，请让 <code>HEAD</code> 磁棒天线与 <code>MAIN</code> 板保持 <strong>1–2 m</strong> 距离。',
    leds_title: '状态指示灯',
    leds_sub: 'MAIN 板 D1–D4（根据遥测同步显示）',
    led_frm_desc: '帧（D1）',
    led_dcd_desc: '载波（D2）',
    led_fix_desc: '时间锁定（D3）',
    led_pps_desc: '1 Hz 脉冲（D4）',
    cmd_send: '发送',
    state_off: '关',
    state_on: '开',
    chain_bypass: '链路：原始（直通）',
    chain_dsp: '链路：DSP（DNR）',
    chain_ai: '链路：AI 语音',
    chain_both: '链路：DSP + AI 语音',
    log_all: '全部',
    log_autoscroll: '自动滚动',
    log_pause: '暂停',
    log_resume: '继续',
    log_copy: '复制',
    log_copied: '已复制！',
    log_clear: '清空',
    hw_ats_link: 'ATS-Mini V4 指南',
    footer_hw: 'DIY 硬件（XIAO）',
    footer_left: 'PCSK-225 授时接收机（225 kHz，GUM / Solec Kujawski）• 开源',
    tz_winter: 'CET（冬令时 UTC+1）',
    tz_summer: 'CEST（夏令时 UTC+2）',
    clip_warn: '削波！',
    a_home: 'PCSK-225——首页',
    a_fw_version: '固件版本（ESP Web Tools 清单）',
    a_board_select: '选择电路板 / 接收机',
    a_steps: '3 个步骤',
    a_board_preview: '所选电路板预览',
    a_open_sim: '打开 ATS-Mini V4 屏幕模拟器',
    a_img_main_xiao: '带 XIAO ESP32-S3 的 94x56 mm MAIN 主板（俯视图）',
    a_open_wiring: '打开完整的 ATS-Mini V4 焊接示意图（2400×1500）',
    a_img_wiring: 'ATS-Mini V4 电路板上的 PCSK-225 改装接线图（第 19 脚 IO11）',
    a_img_head: '45x28 mm HEAD 天线板（俯视图）',
    a_img_main: '94x56 mm MAIN 主板（俯视图）',
    a_cnr_meter: 'CNR 电平（dB）',
    a_mon_panels: '监视器面板',
    a_ats_mode: 'ATS-Mini V4 收音机模式',
    a_ats_bfo_vol: 'ATS-Mini V4 BFO 与音量',
    a_ats_ant: 'ATS-Mini V4 天线自动调谐（SI4732 ANTCAP）',
    a_ats_lang: 'ATS-Mini V4 屏幕语言（LANG PL|EN|ZH 命令，保存在 NVS）',
    a_ats_ant_pill: 'SI4732 ANTCAP（0 = AUTO，1..6143 手动）/ READANTCAP',
    a_ats_ant_tune: 'ANT TUNE：扫描 ANTCAP 1..6143 并与 AUTO 比较（约 13–16 秒）；较好的设置会保存到 NVS',
    a_ats_ant_auto: 'ANTCAP AUTO：让 SI4732 自动选择天线调谐电容',
    a_open_photo: '查看全分辨率照片',
    a_img_hwv_clock: '实体 ATS-Mini V4 上已同步的 PCSK-225 原子钟：SYNCHR.，21:26:51，2026-12-16 星期三 CET，CNR +14.7 dB，DCF77 磁棒天线',
    a_img_hwv_back: '焊接前的 ATS-Mini V4 电路板背面：ESP32-S3-N16R8 模块和 SI4732-A10 芯片',
    a_img_hwv_mod: '从 SI4732 第 1 脚（LOUT）到 ESP32-S3 第 19 脚（IO11）焊接了 1 kΩ 电阻的 ATS-Mini V4 电路板',
    a_rx_mode: '接收模式',
    a_led_d1: 'D1（GPIO2）——收到时间帧（500 ms）',
    a_led_d2: 'D2（GPIO4）——检测到 225 kHz 载波',
    a_led_d3: 'D3（GPIO5）——时间同步（FIX）',
    a_led_d4: 'D4（GPIO6）——1PPS 秒脉冲（100 ms）',
    a_log_filter: '日志过滤',
    a_docs: '文档',
    page_title: 'PCSK-225（225 kHz）——固件烧录与时钟监视器（ATS-Mini V4 & XIAO ESP32-S3）',
    ant_tips_title: '如何进一步增强 225 kHz 天线接收效果？',
    ant_tips_tag: '5 条建议',
    ant_tips_1: '<strong>更长、更粗的磁棒</strong>——例如用 <code>Ø 10 × 140–200 mm</code> 的磁棒代替 DCF77 电波钟里的短磁棒。更大的有效截获面积能让 225 kHz 长波信号明显增强。',
    ant_tips_2: '<strong>优质铜线</strong>——使用 <code>0.2–0.3 mm</code> 漆包线或高频利兹线绕制，并用较短的铜导线连接 SMA 插头。绕组电阻越小，谐振回路的品质因数 <em>Q</em> 越高，接收越强。',
    ant_tips_3: '<strong>远离干扰源</strong>——笔记本电脑、USB 线、显示器、开关电源。最好使用电池供电，或使用短的屏蔽线。',
    ant_tips_4: '<strong>侧面朝向（垂直于）Solec Kujawski 方向</strong>——此时磁棒拾取的发射台磁场最强。',
    ant_tips_5: '<strong>通常无需外加电容</strong>——实测表明：当 <code>Auto-strojenie ant.</code>（天线自动调谐）落在 <code>ANTCAP</code> 刻度中部（DCF77 线圈约为 <code>2900/6143</code>）时，回路已经谐振，无需再外接电容。',
    frame_counter: 'OK：{ok} • RS：{rs} • 错误：{bad}',
    ats_adc_listen: '授时接收 {pct}%（Wi-Fi {rem} 后恢复）',
    ats_adc_paused: 'Wi-Fi 开（ADC2 已暂停）',
    wifi_st_listen: '授时接收中（xx:57）',
    err_prefix: '错误',
    clock_flag_tzc: 'TZC（夏令时切换）',
  },
};

const MAX_LOG_ENTRIES = 500;

const state = {
  lang: initPageLang(),
  board: 'ats-mini', // Domyślnie główna polecana płytka: ATS-Mini V4
  view: 'flash',
  monTab: 'ats',
  serialPort: null,
  serialReader: null,
  serialWriter: null,
  serialWritePipe: null,
  serialClosing: false,
  demoTimer: null,
  demoTick: 0,
  logPaused: false,
  logFilter: 'all',
  logs: [],
  counts: { ok: 0, rs: 0, bad: 0 },
  lastUtcMs: null,
  lastTzHours: null,
  lastFlags: { tzc: 0, ls: 0, lss: 0 },
  lastFix: false,
  lastSts: null,
  ledTimers: { frm: null, pps: null },
  ats: null,
  patchView: { ssbLoaded: null, ssbCrc: null, ssbBytes: null, amLoaded: null, amCrc: null, amBytes: null, amActive: null },
  antTuneBusy: false,
  antTuneTimer: null,
  antTuneResult: '',
  patchUploading: false,
  pendingSsbCrc: null,
  pendingAmCrc: null,
  pendingSsbBytes: null,
  pendingAmBytes: null,
  confirmSsb: null,
  confirmAm: null,
  usbMode: null,
  usbRebootExpected: false,
  rxConfig: {
    mode: 'time',
    audioPin: true,
    audioUsb: false,
    dnr: false,
    loHz: 225989,
  },
  net: {
    state: 'off',
    ip: '0.0.0.0',
    rssi: 0,
    txDbm: 11,
    ntp: false,
    ssid: '',
  },
};

const $ = (id) => document.getElementById(id);

function t(key) {
  return (I18N[state.lang] && I18N[state.lang][key]) || I18N.pl[key] || key;
}

function applyTranslations() {
  document.documentElement.lang = HTML_LANG[state.lang] || 'pl';
  document.title = t('page_title');
  document.querySelectorAll('[data-i18n]').forEach((el) => {
    const key = el.getAttribute('data-i18n');
    const val = t(key);
    if (val.includes('<')) {
      el.innerHTML = val;
    } else {
      el.textContent = val;
    }
  });
  // data-i18n-attr="title:key;aria-label:key2" — translates tooltips / aria-labels / alt texts
  document.querySelectorAll('[data-i18n-attr]').forEach((el) => {
    el.getAttribute('data-i18n-attr').split(';').forEach((pair) => {
      const [attr, key] = pair.split(':').map((s) => s.trim());
      if (attr && key) el.setAttribute(attr, t(key));
    });
  });
  applyBoardSelection(false);
  updateConnectionUi();
  updateAudioUi();
  updateRadioControlsUi();
  updateWifiUi();
  updateAtsUi();
  $('btn-log-pause').textContent = state.logPaused ? t('log_resume') : t('log_pause');
  if (state.lastUtcMs !== null) {
    renderClock(state.lastUtcMs);
  }
}

function applyBoardSelection(reloadVersion = true) {
  const isAts = state.board !== 'xiao';
  const cfg = isAts ? BOARDS['ats-mini'] : BOARDS.xiao;

  const btnAts = $('btn-board-ats');
  const btnXiao = $('btn-board-xiao');
  if (btnAts) {
    btnAts.classList.toggle('active', isAts);
    btnAts.setAttribute('aria-pressed', isAts ? 'true' : 'false');
  }
  if (btnXiao) {
    btnXiao.classList.toggle('active', !isAts);
    btnXiao.setAttribute('aria-pressed', !isAts ? 'true' : 'false');
  }

  const installBtn = $('esp-install-btn');
  if (installBtn && installBtn.getAttribute('manifest') !== cfg.manifest) {
    installBtn.setAttribute('manifest', cfg.manifest);
  }
  const dlBtn = $('btn-dl-bin');
  if (dlBtn) dlBtn.href = cfg.binUrl;

  const step1 = $('flash-step1');
  if (step1) step1.innerHTML = t(isAts ? 'flash_step1_ats' : 'flash_step1_xiao');
  const step2 = $('flash-step2');
  if (step2) step2.innerHTML = t(isAts ? 'flash_step2_ats' : 'flash_step2_xiao');
  const step3 = $('flash-step3');
  if (step3) step3.innerHTML = t(isAts ? 'flash_step3_ats' : 'flash_step3_xiao');
  const tip = $('flash-boot-tip');
  if (tip) tip.innerHTML = t(isAts ? 'flash_boot_tip_ats' : 'flash_boot_tip_xiao');
  const lead = $('hero-lead');
  if (lead) lead.textContent = t(isAts ? 'hero_lead_ats' : 'hero_lead_xiao');

  $('ats-patch-flow')?.classList.toggle('hidden', !isAts);
  $('ats-patch-shortcut')?.classList.toggle('hidden', !isAts && !state.ats);
  const preview = $('ats-wiring-preview');
  if (preview) preview.classList.toggle('hidden', !isAts);
  const guideBtn = $('btn-ats-guide');
  if (guideBtn) guideBtn.classList.toggle('hidden', !isAts);
  $('xiao-hw-details')?.classList.toggle('hidden', isAts);
  $('showcase-ats')?.classList.toggle('hidden', !isAts);
  $('showcase-xiao')?.classList.toggle('hidden', isAts);
  syncLcdPreview();

  const cliPs = $('cli-ps-cmd');
  if (cliPs) cliPs.textContent = cfg.cliPs;
  const cliSh = $('cli-sh-cmd');
  if (cliSh) cliSh.textContent = cfg.cliSh;

  if (reloadVersion) {
    loadManifestVersion();
  }
  updateRadioControlsUi();
}

function initMinuteSlots() {
  const host = $('minute-slots');
  host.innerHTML = '';
  for (let i = 0; i < 20; i += 1) {
    const slot = document.createElement('div');
    slot.className = 'minute-slot';
    host.appendChild(slot);
  }
}

function initImageFallbacks() {
  document.querySelectorAll('img[data-fallback]').forEach((img) => {
    const origSrc = img.getAttribute('src');
    img.addEventListener('error', () => {
      const fb = img.getAttribute('data-fallback');
      if (fb && img.src !== fb) {
        img.src = fb;
        // Full-size photo link pointing at the same local file follows the fallback too
        const link = img.closest('a[href]');
        if (link && link.getAttribute('href') === origSrc) link.href = fb;
      }
    });
  });
}

async function loadManifestVersion() {
  try {
    const cfg = state.board === 'xiao' ? BOARDS.xiao : BOARDS['ats-mini'];
    const res = await fetch(cfg.manifest, { cache: 'no-store' });
    if (!res.ok) return;
    const data = await res.json();
    if (data && data.version) {
      const v = String(data.version);
      $('fw-version-pill').textContent = /^\d/.test(v) ? `v${v}` : v;
    }
  } catch {
    // Lokalny podgląd file:// lub brak manifestu
  }
}

function setLed(id, on) {
  const el = $(id);
  if (!el) return;
  el.classList.toggle('on', Boolean(on));
}

function pulseLed(key, id, durationMs) {
  setLed(id, true);
  if (state.ledTimers[key]) {
    window.clearTimeout(state.ledTimers[key]);
  }
  state.ledTimers[key] = window.setTimeout(() => {
    setLed(id, false);
    state.ledTimers[key] = null;
  }, durationMs);
}

function renderClock(utcMs, leap60 = false) {
  state.lastUtcMs = utcMs;
  const date = new Date(utcMs);

  // Czas lokalny Polski (Europe/Warsaw)
  const locale = DATE_LOCALE[state.lang] || 'pl-PL';
  const timeFmt = new Intl.DateTimeFormat(locale, {
    timeZone: 'Europe/Warsaw',
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
    hour12: false,
  });
  const dateFmt = new Intl.DateTimeFormat(locale, {
    timeZone: 'Europe/Warsaw',
    weekday: 'long',
    day: 'numeric',
    month: 'long',
    year: 'numeric',
  });

  let localStr = timeFmt.format(date);
  if (leap60) {
    localStr = localStr.replace(/:\d{2}$/, ':60');
  }
  $('clock-local').textContent = localStr;
  const dateStr = dateFmt.format(date);
  $('clock-date').textContent = dateStr.charAt(0).toUpperCase() + dateStr.slice(1);

  const p2 = (v) => String(v).padStart(2, '0');
  const secVal = leap60 ? 60 : date.getUTCSeconds();
  $('clock-utc').textContent =
    `${date.getUTCFullYear()}-${p2(date.getUTCMonth() + 1)}-${p2(date.getUTCDate())} ` +
    `${p2(date.getUTCHours())}:${p2(date.getUTCMinutes())}:${p2(secVal)}`;

  // Strefa czasowa z pola TZ ramki PCSK-225 albo z Europe/Warsaw
  let tzHours = state.lastTzHours;
  if (tzHours === null) {
    const tzName = new Intl.DateTimeFormat('en-GB', {
      timeZone: 'Europe/Warsaw',
      timeZoneName: 'shortOffset',
    })
      .formatToParts(date)
      .find((p) => p.type === 'timeZoneName')?.value || 'GMT+1';
    tzHours = tzName.includes('+2') ? 2 : 1;
  }
  const tzBadge = $('tz-badge');
  tzBadge.textContent = tzHours === 2 ? t('tz_summer') : t('tz_winter');
  tzBadge.className = 'pill pill-accent';

  // Pasek postępu minuty (0..59 s)
  const sec = date.getUTCSeconds();
  const pct = ((sec + 1) / 60) * 100;
  $('minute-bar').style.width = `${pct.toFixed(1)}%`;
  const slotIdx = Math.floor(sec / 3) + 1;
  $('minute-sec-label').textContent = `${p2(sec)} / 60 s (slot ${slotIdx}/20)`;

  // Flagi TZC / LS z ramki
  const flagParts = [];
  if (state.lastFlags.tzc) flagParts.push(t('clock_flag_tzc'));
  if (state.lastFlags.ls) flagParts.push(state.lastFlags.lss ? 'LS (-1s)' : 'LS (+1s)');
  const flagEl = $('clock-flags');
  if (flagParts.length > 0) {
    flagEl.textContent = flagParts.join(' • ');
    flagEl.classList.remove('hidden');
  } else {
    flagEl.classList.add('hidden');
  }
}

function renderCnr(cnrDb) {
  const clamped = Math.max(0, Math.min(40, cnrDb));
  $('cnr-value').textContent = `${cnrDb.toFixed(1)} dB`;
  $('cnr-bar').style.width = `${(clamped / 40) * 100}%`;

  const badge = $('cnr-quality');
  if (cnrDb < 10) {
    badge.textContent = t('sig_weak');
    badge.className = 'pill pill-bad';
  } else if (cnrDb < 18) {
    badge.textContent = t('sig_fair');
    badge.className = 'pill pill-warn';
  } else if (cnrDb < 26) {
    badge.textContent = t('sig_good');
    badge.className = 'pill pill-ok';
  } else {
    badge.textContent = t('sig_great');
    badge.className = 'pill pill-ok';
  }
}

function renderFrameCounters() {
  const { ok, rs, bad } = state.counts;
  $('frame-counter').textContent = fmt(t('frame_counter'), { ok, rs, bad });
}

function appendLog(entry) {
  state.logs.push(entry);
  if (state.logs.length > MAX_LOG_ENTRIES) {
    state.logs.shift();
  }
  if (!state.logPaused) {
    renderLogLineIfMatches(entry);
  }
}

function entryMatchesFilter(entry) {
  if (state.logFilter === 'all') return true;
  if (state.logFilter === 'sts') return entry.type === 'STS';
  if (state.logFilter === 'frm_evt') {
    return entry.type === 'FRM' || entry.type === 'EVT' || entry.type === 'NET' || entry.type === 'NMEA_RMC' || entry.type === 'NMEA_ZDA';
  }
  return true;
}

function cssClassForEntry(entry) {
  if (entry.type === 'STS') return 'log-sts';
  if (entry.type === 'FRM') return entry.accepted ? 'log-frm-ok' : 'log-frm-bad';
  if (entry.type === 'EVT') return entry.kind === 'warn' ? 'log-evt-warn' : 'log-evt';
  if (entry.type === 'NET') return 'log-evt';
  if (entry.type === 'NMEA_RMC' || entry.type === 'NMEA_ZDA') return 'log-nmea';
  if (entry.type === 'TX') return 'log-tx';
  return 'log-esp';
}

function renderLogLineIfMatches(entry) {
  if (!entryMatchesFilter(entry)) return;
  const term = $('serial-log');
  const span = document.createElement('span');
  span.className = `log-line ${cssClassForEntry(entry)}`;
  span.textContent = `${entry.raw}\n`;
  term.appendChild(span);
  while (term.childNodes.length > MAX_LOG_ENTRIES) {
    term.removeChild(term.firstChild);
  }
  if ($('chk-autoscroll').checked) {
    term.scrollTop = term.scrollHeight;
  }
}

function rerenderAllLogs() {
  const term = $('serial-log');
  term.innerHTML = '';
  for (const entry of state.logs) {
    renderLogLineIfMatches(entry);
  }
}

function handleParsedLine(parsed) {
  if (!parsed) return;

  // Ramki audio 50 Hz (AUD <base64>) kierujemy prosto do Web Audio bez zaśmiecania terminala
  if (parsed.type === 'AUD') {
    if (audioMonitor.getState().liveRunning) {
      audioMonitor.pushLivePcm(parsed.pcm, parsed.sampleRate);
    }
    return;
  }

  appendLog(parsed);

  if (parsed.type === 'ATS') {
    state.ats = parsed;
    state.patchView = {
      ssbLoaded: parsed.patchLoaded,
      ssbCrc: parsed.patchCrc,
      ssbBytes: parsed.patchBytes,
      amLoaded: parsed.amPatchLoaded,
      amCrc: parsed.amPatchCrc,
      amBytes: parsed.amPatchBytes,
      amActive: parsed.amPatchActive,
      ssbActive: parsed.ssbPatchActive,
    };
    if (parsed.usbMode) state.usbMode = parsed.usbMode;
    updateAtsUi();
    updateRadioControlsUi();
    updateUsbUi();
    return;
  }

  if (parsed.type === 'USB') {
    state.usbMode = parsed.mode;
    updateUsbUi();
    return;
  }

  if (parsed.type === 'USB_SWITCH') {
    if (parsed.rebooting) state.usbRebootExpected = true;
    if (parsed.autoAfterPatch) {
      setPatchStatus(t('ats_patch_auto_time'), 'ok');
      setUsbStatus(fmt(t('usb_switching'), { mode: usbModeLabel(parsed.mode) }), 'ok');
    } else if (parsed.already) {
      state.usbMode = parsed.mode;
      setUsbStatus(fmt(t('usb_already'), { mode: usbModeLabel(parsed.mode) }), '');
    } else if (parsed.rebooting) {
      setUsbStatus(fmt(t('usb_switching'), { mode: usbModeLabel(parsed.mode) }), 'ok');
    }
    updateUsbUi();
    return;
  }

  if (parsed.type === 'USB_BOOT') {
    state.usbRebootExpected = true;
    setUsbStatus(t('usb_boot_sent'), 'warn');
    return;
  }

  if (parsed.type === 'RAW' && /^ANT (TUNE|STOP)\b/.test(parsed.raw)) {
    if (/^ANT TUNE start\b/.test(parsed.raw)) {
      setAntTuneBusy(true);
    } else if (/^ANT TUNE (done|cancelled|err)\b/.test(parsed.raw)) {
      state.antTuneResult = parsed.raw.trim();
      setAntTuneBusy(false);
    }
    return;
  }

  if (parsed.type === 'PATCH' || (parsed.type === 'RAW' && parsed.raw.startsWith('PATCH '))) {
    const raw = parsed.raw;
    if (raw.startsWith('PATCH ok saved_and_active')) {
      const got = parsed.crc || null;
      const gotLen = Number.isInteger(parsed.bytes) ? parsed.bytes : null;
      if (state.pendingSsbCrc && got && got !== state.pendingSsbCrc) {
        setPatchStatus(fmt(t('ats_patch_crc_mismatch'), { want: state.pendingSsbCrc, got }), 'err');
      } else if (state.pendingSsbBytes != null && gotLen != null && gotLen !== state.pendingSsbBytes) {
        setPatchStatus(fmt(t('ats_patch_len_mismatch'), { want: state.pendingSsbBytes, got: gotLen }), 'err');
      } else if (got && gotLen != null) {
        setPatchStatus(fmt(t('ats_patch_saved_crc_len'), { crc: got, len: gotLen }), 'ok');
      } else {
        setPatchStatus(got ? fmt(t('ats_patch_saved_crc'), { crc: got }) : t('ats_patch_saved'), 'ok');
      }
      applyPatchSlot('ssb', true, got, gotLen);
      state.confirmSsb = {
        kind: 'saved',
        crc: state.pendingSsbCrc,
        bytes: state.pendingSsbBytes,
      };
      state.pendingSsbCrc = null;
      state.pendingSsbBytes = null;
      sendSerialCommand('PATCH STATUS');
    } else if (raw.startsWith('PATCH err')) {
      setPatchStatus(fmt(t('ats_patch_err_fw'), { why: raw.slice(10).trim() || '?' }), 'err');
      state.pendingSsbCrc = null;
      state.pendingSsbBytes = null;
      state.confirmSsb = null;
    } else if (raw.startsWith('PATCH AM ok saved')) {
      const got = parsed.crc || null;
      const gotLen = Number.isInteger(parsed.bytes) ? parsed.bytes : null;
      if (state.pendingAmCrc && got && got !== state.pendingAmCrc) {
        setAmPatchStatus(fmt(t('ats_am_patch_crc_mismatch'), { want: state.pendingAmCrc, got }), 'err');
      } else if (state.pendingAmBytes != null && gotLen != null && gotLen !== state.pendingAmBytes) {
        setAmPatchStatus(fmt(t('ats_am_patch_len_mismatch'), { want: state.pendingAmBytes, got: gotLen }), 'err');
      } else if (got && gotLen != null) {
        setAmPatchStatus(fmt(t('ats_am_patch_saved_crc_len'), { crc: got, len: gotLen }), 'ok');
      } else {
        setAmPatchStatus(got ? fmt(t('ats_am_patch_saved_crc'), { crc: got }) : t('ats_am_patch_saved'), 'ok');
      }
      applyPatchSlot('am', true, got, gotLen);
      state.confirmAm = {
        kind: 'saved',
        crc: state.pendingAmCrc,
        bytes: state.pendingAmBytes,
      };
      state.pendingAmCrc = null;
      state.pendingAmBytes = null;
      sendSerialCommand('PATCH AM STATUS');
    } else if (raw.startsWith('PATCH ok cleared')) {
      setPatchStatus(t('ats_patch_cleared'), 'ok');
      applyPatchSlot('ssb', false, null, 0);
      state.confirmSsb = { kind: 'cleared' };
      sendSerialCommand('PATCH STATUS');
    } else if (raw.startsWith('PATCH AM ok cleared')) {
      setAmPatchStatus(t('ats_am_patch_cleared'), 'ok');
      applyPatchSlot('am', false, null, 0);
      state.confirmAm = { kind: 'cleared' };
      sendSerialCommand('PATCH AM STATUS');
    } else if (raw.startsWith('PATCH AM err')) {
      setAmPatchStatus(fmt(t('ats_am_patch_err'), { why: raw.slice(13).trim() || '?' }), 'err');
      state.pendingAmCrc = null;
      state.pendingAmBytes = null;
      state.confirmAm = null;
    } else if (raw.startsWith('PATCH AM status ')) {
      applyPatchSlot('am', raw.includes('loaded=1'), parsed.crc || null, parsed.bytes);
      if (parsed.active === true || parsed.active === false) {
        state.patchView.amActive = parsed.active;
        if (state.ats) state.ats.amPatchActive = parsed.active;
        renderPatchPills([$('ats-patch-pill'), $('flash-patch-pill')].filter(Boolean));
      }
      applyPatchStatusReply('am', raw, parsed);
    } else if (raw.startsWith('PATCH status ')) {
      applyPatchSlot('ssb', raw.includes('loaded=1'), parsed.crc || null, parsed.bytes);
      if (parsed.active === true || parsed.active === false) {
        state.patchView.ssbActive = parsed.active;
        if (state.ats) state.ats.ssbPatchActive = parsed.active;
        renderPatchPills([$('ats-patch-pill'), $('flash-patch-pill')].filter(Boolean));
      }
      applyPatchStatusReply('ssb', raw, parsed);
    }
    return;
  }

  if (parsed.type === 'NET') {
    state.net = {
      state: parsed.state,
      ip: parsed.ip,
      rssi: parsed.rssi,
      txDbm: parsed.txDbm,
      ntp: parsed.ntp,
      ssid: parsed.ssid,
      host: parsed.host,
    };
    updateWifiUi();
    return;
  }

  if (parsed.type === 'CFG') {
    if (parsed.usbMode) {
      state.usbMode = parsed.usbMode;
      updateUsbUi();
    }
    state.rxConfig.mode = parsed.mode;
    state.rxConfig.audioPin = parsed.audioPin;
    state.rxConfig.audioUsb = parsed.audioUsb;
    state.rxConfig.dnr = parsed.dnr;
    if (parsed.loHz > 0) {
      state.rxConfig.loHz = parsed.loHz;
    }
    if (parsed.audioUsb && state.serialPort && !audioMonitor.getState().liveRunning) {
      audioMonitor.startLive().catch(() => {});
    } else if (!parsed.audioUsb && audioMonitor.getState().liveRunning) {
      audioMonitor.stopLive().catch(() => {});
    }
    updateRadioControlsUi();
    return;
  }

  if (parsed.type === 'STS') {
    state.lastSts = parsed;
    state.lastFix = parsed.fix;
    setLed('led-fix', parsed.fix);
    // DCD na 1 Hz statystykach: obecność czystej nośnej w pasmie IF
    const carrierPresent =
      parsed.cnrDb >= 10 && parsed.phaseRmsDeg < 45 && Math.abs(parsed.fIfHz - 988.7) < 40;
    setLed('led-dcd', carrierPresent);
    pulseLed('pps', 'led-pps', 120);

    if (parsed.utcMs !== null) {
      renderClock(parsed.utcMs);
    }
    $('clock-age').textContent = parsed.ageSec === null ? '—' : `${parsed.ageSec} s`;

    renderCnr(parsed.cnrDb);
    $('met-phase').textContent = `${parsed.phaseRmsDeg.toFixed(1)} °`;
    $('met-fif').textContent = `${parsed.fIfHz.toFixed(2)} Hz`;

    const clipped = parsed.adcMin <= 20 || parsed.adcMax >= 4075;
    $('met-adc').textContent =
      `${parsed.adcRms.toFixed(1)} (${parsed.adcMin}..${parsed.adcMax})` +
      (clipped ? ` ${t('clip_warn')}` : '');
    return;
  }

  if (parsed.type === 'FRM') {
    if (parsed.accepted) {
      pulseLed('frm', 'led-frm', 500);
      setLed('led-dcd', true);
      if (parsed.status === 'OK') state.counts.ok += 1;
      else state.counts.rs += 1;
      if (parsed.fields) {
        if (parsed.fields.tz === 1 || parsed.fields.tz === 2) {
          state.lastTzHours = parsed.fields.tz;
        }
        state.lastFlags = {
          tzc: parsed.fields.tzc,
          ls: parsed.fields.ls,
          lss: parsed.fields.lss,
        };
      }
      if (parsed.utcMs !== null) {
        renderClock(parsed.utcMs);
      }
    } else if (parsed.status !== 'OTHER1F') {
      state.counts.bad += 1;
    }
    renderFrameCounters();
    const rsTxt = parsed.rsNerr >= 0 ? `RS:${parsed.rsNerr}` : 'RS:fail';
    $('met-last-frm').textContent = `${parsed.status} • ${rsTxt} • D:${parsed.dDeg.toFixed(1)}° (${parsed.detector})`;
    return;
  }

  if (parsed.type === 'EVT') {
    if (parsed.kind === 'fix_on') {
      state.lastFix = true;
      setLed('led-fix', true);
    } else if (parsed.kind === 'fix_off') {
      state.lastFix = false;
      setLed('led-fix', false);
    }
    return;
  }

  if (parsed.type === 'NMEA_RMC' || parsed.type === 'NMEA_ZDA') {
    pulseLed('pps', 'led-pps', 120);
    if (parsed.type === 'NMEA_RMC') {
      state.lastFix = parsed.valid;
      setLed('led-fix', parsed.valid);
    }
    if (parsed.utcMs !== null) {
      renderClock(parsed.utcMs, parsed.leap60);
    }
  }
}

function updateConnectionUi() {
  const badge = $('conn-badge');
  const flashBadge = $('flash-conn-badge');
  const btnConnect = $('btn-connect');
  const btnPatchConnect = $('btn-patch-connect');
  const btnDemo = $('btn-demo');

  if (state.serialPort) {
    badge.textContent = t('conn_connected');
    badge.className = 'pill pill-ok';
    btnConnect.textContent = t('mon_disconnect');
    if (flashBadge) {
      flashBadge.textContent = t('conn_connected');
      flashBadge.className = 'pill pill-ok';
    }
    if (btnPatchConnect) btnPatchConnect.textContent = t('mon_disconnect');
  } else if (state.demoTimer !== null) {
    badge.textContent = t('conn_demo');
    badge.className = 'pill pill-accent';
    btnConnect.textContent = t('mon_connect');
    if (flashBadge) {
      flashBadge.textContent = t('conn_demo');
      flashBadge.className = 'pill pill-accent';
    }
    if (btnPatchConnect) btnPatchConnect.textContent = t('mon_connect');
  } else {
    badge.textContent = t('conn_disconnected');
    badge.className = 'pill pill-muted';
    btnConnect.textContent = t('mon_connect');
    if (flashBadge) {
      flashBadge.textContent = t('conn_disconnected');
      flashBadge.className = 'pill pill-muted';
    }
    if (btnPatchConnect) btnPatchConnect.textContent = t('mon_connect');
  }

  btnDemo.textContent = state.demoTimer !== null ? t('mon_demo_stop') : t('mon_demo');

  const liveDot = $('nav-live-dot');
  if (liveDot) {
    liveDot.classList.toggle('live', Boolean(state.serialPort));
    liveDot.classList.toggle('demo', !state.serialPort && state.demoTimer !== null);
  }
  const cmdInput = $('inp-serial-cmd');
  if (cmdInput) cmdInput.disabled = !state.serialPort;
  const cmdSend = $('btn-serial-send');
  if (cmdSend) cmdSend.disabled = !state.serialPort;

  updateRadioControlsUi();
  updateWifiUi();
  updateAtsUi();
  updateUsbUi();
}

function updateAtsUi() {
  const connected = Boolean(state.serialPort);
  const a = state.ats;
  const ctrlDisabled = !connected || state.patchUploading;

  $('ats-patch-shortcut')?.classList.toggle('hidden', state.board === 'xiao' && !a);

  ['btn-ats-am', 'btn-ats-eczas', 'btn-ats-lw', 'btn-ats-bfo-dn', 'btn-ats-bfo-up',
    'btn-ats-vol-dn', 'btn-ats-vol-up', 'btn-ats-spk', 'btn-ats-ant-tune', 'btn-ats-ant-auto',
    'btn-ats-lang-pl', 'btn-ats-lang-en', 'btn-ats-lang-zh', 'btn-patch-pick', 'btn-patch-clear',
    'btn-am-patch-pick', 'btn-am-patch-clear']
    .forEach((id) => {
      const el = $(id);
      if (el) el.disabled = ctrlDisabled;
    });

  const tuneBtn = $('btn-ats-ant-tune');
  if (tuneBtn) {
    tuneBtn.textContent = t(state.antTuneBusy ? 'ats_btn_ant_stop' : 'ats_btn_ant_tune');
    tuneBtn.classList.toggle('active', state.antTuneBusy);
  }
  renderAntPill(a);
  $('ats-spk-warn')?.classList.toggle('is-active', Boolean(a && a.spk));

  const panelPill = $('ats-panel-pill');
  const battPill = $('ats-batt-pill');
  const siPill = $('ats-si-pill');
  const patchPills = [$('ats-patch-pill'), $('flash-patch-pill')].filter(Boolean);

  if (!a) {
    if (panelPill) panelPill.textContent = 'LCD: —';
    if (battPill) battPill.textContent = 'BAT: —';
    if (siPill) {
      siPill.textContent = t('ats_si_unknown');
      siPill.className = 'pill pill-muted';
    }
    renderPatchPills(patchPills);
    return;
  }

  if (panelPill) {
    panelPill.textContent = `LCD: ${a.panel}`;
    panelPill.className = 'pill pill-accent';
  }
  if (battPill) {
    const vStr = (a.vbatMv / 1000).toFixed(2);
    const usb = a.usbPower === true || (a.usbPower == null && a.vbatMv >= 4300);
    battPill.textContent = usb ? `USB (${vStr} V)` : `BAT: ${a.battPct}% (${vStr} V)`;
    battPill.className = a.battPct > 25 || usb ? 'pill pill-ok' : 'pill pill-warn';
  }
  if (siPill) {
    if (a.si4732Ok === true) {
      siPill.textContent = t('ats_si_ok');
      siPill.className = 'pill pill-ok';
    } else if (a.si4732Ok === false) {
      siPill.textContent = t('ats_si_fail');
      siPill.className = 'pill pill-warn';
    } else {
      siPill.textContent = t('ats_si_unknown');
      siPill.className = 'pill pill-muted';
    }
  }
  renderPatchPills(patchPills);

  const modeLabel = a.mode === 'eczas' ? 'PCSK-225 USB' : a.mode === 'am' ? 'Jedynka AM' : 'LW';
  if ($('ats-met-mode')) $('ats-met-mode').textContent = `${modeLabel} • ${a.freqKhz} kHz`;
  if ($('ats-met-rf')) $('ats-met-rf').textContent = `${a.rssi} dBµV / ${a.snr} dB`;
  if ($('ats-met-bfo')) {
    const bfoSign = a.bfoHz >= 0 ? '+' : '';
    $('ats-met-bfo').textContent = `${bfoSign}${a.bfoHz} Hz • VOL ${a.vol} • ${a.spk ? t('state_on') : t('state_off')}`;
  }
  if ($('ats-met-adc')) {
    const rem = a.syncRemS || 0;
    $('ats-met-adc').textContent = a.syncWindow
      ? fmt(t('ats_adc_listen'), { pct: a.adcRmsPct, rem: `${Math.floor(rem / 60)}:${String(rem % 60).padStart(2, '0')}` })
      : a.wifiPaused ? t('ats_adc_paused') : `${a.adcRmsPct}%`;
  }

  if ($('btn-ats-am')) $('btn-ats-am').classList.toggle('active', a.mode === 'am');
  if ($('btn-ats-eczas')) $('btn-ats-eczas').classList.toggle('active', a.mode === 'eczas');
  if ($('btn-ats-lw')) $('btn-ats-lw').classList.toggle('active', a.mode === 'lw');
  if ($('btn-ats-spk')) $('btn-ats-spk').classList.toggle('active', a.spk);
  if ($('btn-ats-ant-auto')) $('btn-ats-ant-auto').classList.toggle('active', a.antCap === 0 && !state.antTuneBusy);
  document.querySelectorAll('[data-ats-lang]').forEach((b) => b.classList.toggle('active', b.dataset.atsLang === a.lcdLang));
}

// SI4732 ANTCAP pill: AUTO (READANTCAP) / manual step / scan in progress; "—" on firmware without antcap=
function renderAntPill(a) {
  const pill = $('ats-ant-pill');
  if (!pill) return;
  let text = 'ANT: —';
  let cls = 'pill pill-muted';
  if (state.antTuneBusy) {
    text = `ANT: ${t('ats_ant_scanning')}`;
    cls = 'pill pill-warn';
  } else if (a && Number.isInteger(a.antCap)) {
    if (a.antCap === 0) {
      text = a.antCapRead > 0 ? `ANT: AUTO (${a.antCapRead})` : 'ANT: AUTO';
      cls = 'pill pill-ok';
    } else {
      text = `ANT: ${a.antCap} (${t('ats_ant_manual')})`;
      cls = 'pill pill-accent';
    }
  }
  pill.textContent = text;
  pill.className = cls;
  pill.title = state.antTuneResult || t('a_ats_ant_pill');
}

function setAntTuneBusy(busy) {
  state.antTuneBusy = Boolean(busy);
  if (state.antTuneTimer) {
    window.clearTimeout(state.antTuneTimer);
    state.antTuneTimer = null;
  }
  // Safety net if the "ANT TUNE done" line is lost (scan takes ~13–16 s)
  if (state.antTuneBusy) {
    state.antTuneTimer = window.setTimeout(() => setAntTuneBusy(false), 45000);
  }
  updateAtsUi();
}

function fmt(template, vars) {
  return String(template).replace(/\{(\w+)\}/g, (m, k) => (vars && vars[k] !== undefined ? String(vars[k]) : m));
}

function setStatusEl(el, html, kind) {
  if (!el) return;
  el.innerHTML = html;
  el.removeAttribute('data-i18n');
  el.classList.toggle('status-ok', kind === 'ok');
  el.classList.toggle('status-err', kind === 'err');
  el.classList.toggle('status-warn', kind === 'warn');
}

function setPatchStatus(html, kind = '') {
  setStatusEl($('ats-patch-status'), html, kind);
}

function applyPatchStatusReply(slot, raw, parsed) {
  const confirm = slot === 'am' ? state.confirmAm : state.confirmSsb;
  const loaded = raw.includes('loaded=1');
  const gotCrc = parsed.crc || null;
  const gotLen = Number.isInteger(parsed.bytes) ? parsed.bytes : null;
  const setStatus = slot === 'am' ? setAmPatchStatus : setPatchStatus;
  const crcKey = slot === 'am' ? 'ats_am_patch_crc_mismatch' : 'ats_patch_crc_mismatch';
  const lenKey = slot === 'am' ? 'ats_am_patch_len_mismatch' : 'ats_patch_len_mismatch';
  const clearKey = slot === 'am' ? 'ats_am_patch_clear_mismatch' : 'ats_patch_clear_mismatch';
  if (slot === 'am') state.confirmAm = null;
  else state.confirmSsb = null;
  if (!confirm) {
    setStatus(raw, loaded ? 'ok' : 'warn');
    return;
  }
  if (confirm.kind === 'cleared') {
    if (loaded) setStatus(t(clearKey), 'err');
    return;
  }
  if (confirm.crc && gotCrc && gotCrc !== confirm.crc) {
    setStatus(fmt(t(crcKey), { want: confirm.crc, got: gotCrc }), 'err');
    return;
  }
  if (confirm.bytes != null && gotLen != null && gotLen !== confirm.bytes) {
    setStatus(fmt(t(lenKey), { want: confirm.bytes, got: gotLen }), 'err');
  }
}

function patchByteText(bytes) {
  return Number.isInteger(bytes) && bytes > 0 ? ` ${bytes} B` : '';
}

function applyPatchSlot(slot, loaded, crc, bytes) {
  const slotBytes = loaded ? (Number.isInteger(bytes) ? bytes : null) : 0;
  if (slot === 'am') {
    state.patchView.amLoaded = loaded;
    state.patchView.amCrc = loaded ? crc : null;
    state.patchView.amBytes = slotBytes;
    if (!loaded) state.patchView.amActive = false;
    if (state.ats) {
      state.ats.amPatchLoaded = loaded;
      state.ats.amPatchCrc = loaded ? crc : null;
      state.ats.amPatchBytes = slotBytes;
      if (!loaded) state.ats.amPatchActive = false;
    }
  } else {
    state.patchView.ssbLoaded = loaded;
    state.patchView.ssbCrc = loaded ? crc : null;
    state.patchView.ssbBytes = slotBytes;
    if (!loaded) state.patchView.ssbActive = false;
    if (state.ats) {
      state.ats.patchLoaded = loaded;
      state.ats.patchCrc = loaded ? crc : null;
      state.ats.patchBytes = slotBytes;
      if (!loaded) state.ats.ssbPatchActive = false;
    }
  }
  updateAtsUi();
}

function renderPatchPills(patchPills) {
  const view = state.patchView;
  patchPills.forEach((pill) => {
    if (view.ssbLoaded === true) {
      const ssbState = view.ssbActive === true ? ` ${t('ats_am_patch_active')}` : view.ssbActive === false ? ` ${t('ats_am_patch_idle')}` : '';
      pill.textContent = t('ats_patch_ok') + (view.ssbCrc ? ` ${view.ssbCrc}` : '') + patchByteText(view.ssbBytes) + ssbState;
      pill.className = 'pill pill-ok';
    } else if (view.ssbLoaded === false) {
      pill.textContent = t('ats_patch_none');
      pill.className = 'pill pill-warn';
    } else {
      pill.textContent = t('ats_patch_none');
      pill.className = 'pill pill-muted';
    }
  });
  const amPill = $('ats-am-patch-pill');
  if (!amPill) return;
  if (view.amLoaded === true) {
    const amState = view.amActive === true ? ` ${t('ats_am_patch_active')}` : view.amActive === false ? ` ${t('ats_am_patch_idle')}` : '';
    amPill.textContent = t('ats_am_patch_ok') + (view.amCrc ? ` ${view.amCrc}` : '') + patchByteText(view.amBytes) + amState;
    amPill.className = 'pill pill-ok';
  } else if (view.amLoaded === false) {
    amPill.textContent = t('ats_am_patch_none');
    amPill.className = 'pill pill-muted';
  } else {
    amPill.textContent = t('ats_am_patch_unknown');
    amPill.className = 'pill pill-muted';
  }
}

function setAmPatchStatus(html, kind = '') {
  setStatusEl($('ats-am-patch-status'), html, kind);
}

function setUsbStatus(html, kind = '') {
  setStatusEl($('usb-status'), html, kind);
}

const USB_MODE_I18N = { monitor: 'usb_m_monitor', ntp: 'usb_m_ntp', custom: 'usb_m_custom' };
const USB_MODE_PID = { monitor: '303A:4001', ntp: '303A:4002', custom: '303A:4003' };

function usbModeLabel(mode) {
  return USB_MODE_I18N[mode] ? t(USB_MODE_I18N[mode]) : mode;
}

function updateUsbUi() {
  const connected = Boolean(state.serialPort);
  document.querySelectorAll('[data-usb-mode]').forEach((btn) => {
    const mode = btn.getAttribute('data-usb-mode');
    const on = state.usbMode === mode;
    btn.disabled = !connected || state.patchUploading;
    btn.classList.toggle('active', on);
    btn.setAttribute('aria-checked', on ? 'true' : 'false');
  });
  const boot = $('btn-usb-boot');
  if (boot) boot.disabled = !connected || state.patchUploading;
  const pill = $('usb-mode-pill');
  if (pill) {
    if (state.usbMode) {
      pill.textContent = `USB: ${usbModeLabel(state.usbMode)} • ${USB_MODE_PID[state.usbMode]}`;
      pill.className = 'pill pill-ok';
    } else {
      pill.textContent = t('usb_pill_unknown');
      pill.className = 'pill pill-muted';
    }
  }
  const dz = $('patch-dropzone');
  if (dz) {
    const ready = connected && !state.patchUploading;
    dz.classList.toggle('disabled', !ready);
    dz.setAttribute('aria-disabled', ready ? 'false' : 'true');
  }
  const amDz = $('am-patch-dropzone');
  if (amDz) {
    const ready = connected && !state.patchUploading;
    amDz.classList.toggle('disabled', !ready);
    amDz.setAttribute('aria-disabled', ready ? 'false' : 'true');
  }
}

async function requestUsbMode(mode) {
  const cmd = buildUsbModeCommand(mode);
  if (!cmd || !state.serialWriter) return;
  if (state.usbMode === mode) {
    setUsbStatus(fmt(t('usb_already'), { mode: usbModeLabel(mode) }), '');
    return;
  }
  await sendSerialCommand(cmd);
}

async function readPatchFile(file) {
  const isBin = file.name.toLowerCase().endsWith('.bin');
  return isBin ? new Uint8Array(await file.arrayBuffer()) : file.text();
}

async function uploadSsbPatchFile(file) {
  if (!file) return;
  if (!state.serialWriter) {
    setPatchStatus(t('ats_patch_drop_off'), 'warn');
    return;
  }
  state.patchUploading = true;
  updateAtsUi();
  updateUsbUi();
  try {
    const diag = diagnoseSsbPatchFile(await readPatchFile(file), file.name);
    if (!diag.ok) {
      setPatchStatus(t(`ats_patch_err_${diag.code}`), 'err');
      return;
    }
    const parsed = diag.info;
    const vars = { len: parsed.length, crc: parsed.crc32Hex };
    state.pendingSsbCrc = parsed.crc32Hex;
    state.pendingSsbBytes = parsed.length;
    const cmds = buildSsbPatchCommands(parsed, 64);
    for (let i = 0; i < cmds.length; i += 1) {
      await sendSerialCommand(cmds[i]);
      if (i === 0 || i === cmds.length - 1 || i % 10 === 0) {
        setPatchStatus(fmt(t('ats_patch_sending'), { ...vars, pct: Math.round(((i + 1) / cmds.length) * 100) }));
      }
      await new Promise((r) => window.setTimeout(r, 25));
    }
    setPatchStatus(fmt(t('ats_patch_sent'), vars));
    await sendSerialCommand('ATS');
  } catch (err) {
    setPatchStatus(`${t('err_prefix')}: ${err.message || err}`, 'err');
  } finally {
    state.patchUploading = false;
    updateAtsUi();
    updateUsbUi();
  }
}

async function uploadAmPatchFile(file) {
  if (!file) return;
  if (!state.serialWriter) {
    setAmPatchStatus(t('ats_patch_drop_off'), 'warn');
    return;
  }
  state.patchUploading = true;
  updateAtsUi();
  updateUsbUi();
  try {
    const diag = diagnoseSsbPatchFile(await readPatchFile(file), file.name);
    if (!diag.ok) {
      setAmPatchStatus(t('ats_am_patch_err_file'), 'err');
      return;
    }
    const parsed = diag.info;
    const vars = { len: parsed.length, crc: parsed.crc32Hex };
    state.pendingAmCrc = parsed.crc32Hex;
    state.pendingAmBytes = parsed.length;
    const cmds = buildAmPatchCommands(parsed, 64);
    for (let i = 0; i < cmds.length; i += 1) {
      await sendSerialCommand(cmds[i]);
      if (i === 0 || i === cmds.length - 1 || i % 10 === 0) {
        setAmPatchStatus(fmt(t('ats_am_patch_sending'), { ...vars, pct: Math.round(((i + 1) / cmds.length) * 100) }));
      }
      await new Promise((r) => window.setTimeout(r, 25));
    }
    setAmPatchStatus(fmt(t('ats_am_patch_sent'), vars));
    await sendSerialCommand('PATCH AM STATUS');
  } catch (err) {
    setAmPatchStatus(`${t('err_prefix')}: ${err.message || err}`, 'err');
  } finally {
    state.patchUploading = false;
    updateAtsUi();
    updateUsbUi();
  }
}

function bindAmPatchDropzone() {
  const dz = $('am-patch-dropzone');
  if (!dz) return;
  const pick = () => {
    if (!state.serialWriter) {
      setAmPatchStatus(t('ats_patch_drop_off'), 'warn');
      return;
    }
    $('inp-am-patch')?.click();
  };
  dz.addEventListener('click', pick);
  dz.addEventListener('keydown', (ev) => {
    if (ev.key === 'Enter' || ev.key === ' ') {
      ev.preventDefault();
      pick();
    }
  });
  ['dragenter', 'dragover'].forEach((type) => dz.addEventListener(type, (ev) => {
    ev.preventDefault();
    dz.classList.add('dragover');
  }));
  ['dragleave', 'dragend'].forEach((type) => dz.addEventListener(type, () => dz.classList.remove('dragover')));
  dz.addEventListener('drop', (ev) => {
    ev.preventDefault();
    dz.classList.remove('dragover');
    const file = ev.dataTransfer && ev.dataTransfer.files && ev.dataTransfer.files[0];
    if (file) uploadAmPatchFile(file);
  });
}

function bindPatchDropzone() {
  const dz = $('patch-dropzone');
  if (!dz) return;
  const pick = () => {
    if (!state.serialWriter) {
      setPatchStatus(t('ats_patch_drop_off'), 'warn');
      return;
    }
    $('inp-ssb-patch')?.click();
  };
  dz.addEventListener('click', pick);
  dz.addEventListener('keydown', (ev) => {
    if (ev.key === 'Enter' || ev.key === ' ') {
      ev.preventDefault();
      pick();
    }
  });
  ['dragenter', 'dragover'].forEach((type) => dz.addEventListener(type, (ev) => {
    ev.preventDefault();
    dz.classList.add('dragover');
  }));
  ['dragleave', 'dragend'].forEach((type) => dz.addEventListener(type, () => dz.classList.remove('dragover')));
  dz.addEventListener('drop', (ev) => {
    ev.preventDefault();
    dz.classList.remove('dragover');
    const file = ev.dataTransfer && ev.dataTransfer.files && ev.dataTransfer.files[0];
    if (file) uploadSsbPatchFile(file);
  });
}

function updateWifiUi() {
  const connected = Boolean(state.serialPort);
  const net = state.net;
  const isOn = net.state !== 'off';

  const sw = $('sw-wifi-on');
  const stTxt = $('sw-wifi-state');
  const inpSsid = $('inp-wifi-ssid');
  const inpPass = $('inp-wifi-pass');
  const btnSave = $('btn-wifi-save');
  const badge = $('wifi-state-badge');
  const rssiPill = $('wifi-rssi-pill');
  const txPill = $('wifi-tx-pill');
  const linksBox = $('wifi-links-box');

  if (sw) {
    sw.disabled = !connected;
    sw.checked = isOn;
  }
  if (stTxt) {
    stTxt.textContent = isOn ? t('state_on') : t('state_off');
    stTxt.classList.toggle('on', isOn);
  }
  if (inpSsid) inpSsid.disabled = !connected;
  if (inpPass) inpPass.disabled = !connected;
  if (btnSave) btnSave.disabled = !connected;

  if (badge) {
    const host = net.host ? ` • ${net.host}` : '';
    if (net.state === 'connected') {
      badge.textContent = (net.ssid ? `${t('wifi_st_connected')}: ${net.ssid}` : t('wifi_st_connected')) + host;
      badge.className = 'pill pill-ok';
    } else if (net.state === 'ap') {
      badge.textContent = net.ssid ? `${t('wifi_st_ap')}: ${net.ssid}` : t('wifi_st_ap');
      badge.className = 'pill pill-accent';
    } else if (net.state === 'connecting') {
      badge.textContent = t('wifi_st_connecting');
      badge.className = 'pill pill-warn';
    } else if (state.ats && state.ats.syncWindow) {
      badge.textContent = t('wifi_st_listen');
      badge.className = 'pill pill-accent';
    } else {
      badge.textContent = t('wifi_st_off');
      badge.className = 'pill pill-muted';
    }
  }

  if (rssiPill) {
    rssiPill.textContent = net.state === 'connected' && net.rssi < 0 ? `RSSI: ${net.rssi} dBm` : 'RSSI: —';
  }
  if (txPill) {
    txPill.textContent = `TX: ${net.txDbm} dBm`;
  }

  const hasIp = isOn && net.ip && net.ip !== '0.0.0.0';
  if (linksBox) {
    linksBox.classList.toggle('hidden', !hasIp);
    if (hasIp) {
      const rootUrl = `http://${net.ip}/`;
      const wavUrl = `http://${net.ip}/radio.wav`;
      const linkRoot = $('wifi-link-root');
      const linkWav = $('wifi-link-wav');
      const ntpAddr = $('wifi-ntp-addr');
      if (linkRoot) {
        linkRoot.href = rootUrl;
        linkRoot.textContent = rootUrl;
      }
      if (linkWav) {
        linkWav.href = wavUrl;
        linkWav.textContent = wavUrl;
      }
      if (ntpAddr) {
        ntpAddr.innerHTML = `<code>${net.ip}:123</code>${net.ntp ? ' (UDP)' : ''}`;
      }
    }
  }
}

function isAtsMiniBoard() {
  return state.board === 'ats-mini' || Boolean(state.ats);
}

function updateRadioControlsUi() {
  const connected = Boolean(state.serialPort);
  const cfg = state.rxConfig;
  const atsBoard = isAtsMiniBoard();

  const btnTime = $('btn-mode-time');
  const btnRadio = $('btn-mode-radio');
  const swUsb = $('sw-audio-usb');
  const swPin = $('sw-audio-pin');
  const swEspDnr = $('sw-esp-dnr');
  const hint = $('rx-ctrl-hint');
  const loPill = $('rx-lo-pill');

  if (btnTime) {
    btnTime.disabled = !connected;
    btnTime.classList.toggle('active', atsBoard || cfg.mode === 'time');
  }
  if (btnRadio) {
    /* H1: Wideband MODE RADIO is XIAO-only; ATS-Mini uses SI4732 hardware AM/SSB modes */
    btnRadio.classList.toggle('hidden', atsBoard);
    btnRadio.disabled = !connected || atsBoard;
    btnRadio.classList.toggle('active', !atsBoard && cfg.mode === 'radio');
  }
  if (swUsb) {
    swUsb.disabled = !connected;
    swUsb.checked = Boolean(cfg.audioUsb);
  }
  if (swPin) {
    swPin.disabled = !connected;
    swPin.checked = Boolean(cfg.audioPin);
  }
  if (swEspDnr) {
    swEspDnr.disabled = !connected;
    swEspDnr.checked = Boolean(cfg.dnr);
  }

  const setSt = (id, on) => {
    const el = $(id);
    if (!el) return;
    el.textContent = on ? t('state_on') : t('state_off');
    el.classList.toggle('on', Boolean(on));
  };
  setSt('sw-usb-state', cfg.audioUsb);
  setSt('sw-pin-state', cfg.audioPin);
  setSt('sw-esp-dnr-state', cfg.dnr);

  if (hint) {
    hint.textContent = connected ? t('rx_ctrl_connected') : t('rx_ctrl_disconnected');
  }
  if (loPill) {
    const khz = (cfg.loHz / 1000).toFixed(2).replace('.', state.lang === 'pl' ? ',' : '.');
    loPill.textContent = `LO: ${khz} kHz`;
    loPill.className = cfg.mode === 'radio' ? 'pill pill-accent' : 'pill pill-muted';
  }
}

async function sendSerialCommand(cmd) {
  if (!state.serialWriter) return;
  try {
    await state.serialWriter.write(`${cmd}\n`);
  } catch (err) {
    appendLog({ type: 'EVT', kind: 'warn', raw: `EVT,TX: ${err.message || err}` });
  }
}

async function disconnectSerial() {
  state.serialClosing = true;
  try {
    await audioMonitor.stopLive().catch(() => {});
    if (state.serialWriter) {
      await state.serialWriter.close().catch(() => {});
      state.serialWriter.releaseLock();
      state.serialWriter = null;
    }
    if (state.serialWritePipe) {
      await state.serialWritePipe.catch(() => {});
      state.serialWritePipe = null;
    }
    if (state.serialReader) {
      await state.serialReader.cancel();
      state.serialReader.releaseLock();
      state.serialReader = null;
    }
    if (state.serialPort) {
      await state.serialPort.close();
      state.serialPort = null;
    }
  } catch {
    state.serialWriter = null;
    state.serialWritePipe = null;
    state.serialReader = null;
    state.serialPort = null;
  } finally {
    state.serialClosing = false;
    state.rxConfig.audioUsb = false;
    state.ats = null;
    state.lastSts = null;
    state.patchView = { ssbLoaded: null, ssbCrc: null, ssbBytes: null, amLoaded: null, amCrc: null, amBytes: null, amActive: null, ssbActive: null };
    state.antTuneResult = '';
    setAntTuneBusy(false);
    state.usbMode = null;
    state.net = { state: 'off', ip: '0.0.0.0', rssi: 0, txDbm: 11, ntp: false, ssid: '' };
    updateConnectionUi();
  }
}

async function connectSerial() {
  if (!('serial' in navigator)) {
    showNoWebSerial(true);
    return;
  }
  stopDemo();

  try {
    const port = await navigator.serial.requestPort();
    await port.open({
      baudRate: 115200,
      dataBits: 8,
      stopBits: 1,
      parity: 'none',
    });
    state.serialPort = port;

    if (port.writable) {
      const encoder = new TextEncoderStream();
      state.serialWritePipe = encoder.readable.pipeTo(port.writable).catch(() => {});
      state.serialWriter = encoder.writable.getWriter();
    }

    state.usbRebootExpected = false;
    updateConnectionUi();

    const decoder = new TextDecoderStream();
    const pipeDone = port.readable.pipeTo(decoder.writable).catch(() => {});
    const reader = decoder.readable.getReader();
    state.serialReader = reader;
    await sendSerialCommand('STATUS');
    await sendSerialCommand('USB STATUS');
    await sendSerialCommand('ATS');
    await sendSerialCommand('PATCH STATUS');
    await sendSerialCommand('PATCH AM STATUS');

    let buffer = '';
    while (true) {
      const { value, done } = await reader.read();
      if (done) break;
      if (value) {
        buffer += value;
        const lines = buffer.split(/\r?\n/);
        buffer = lines.pop() || '';
        for (const line of lines) {
          handleParsedLine(parseSerialLine(line));
        }
      }
    }
    await pipeDone;
  } catch (err) {
    if (state.usbRebootExpected) {
      setUsbStatus(t('usb_reboot_disconnected'), 'warn');
    } else if (!state.serialClosing && err && err.name !== 'NotFoundError') {
      appendLog({ type: 'EVT', kind: 'warn', raw: `EVT,WebSerial: ${err.message || err}` });
    }
  } finally {
    if (!state.serialClosing) {
      await disconnectSerial();
    }
  }
}

function stopDemo() {
  if (state.demoTimer !== null) {
    window.clearInterval(state.demoTimer);
    state.demoTimer = null;
    updateConnectionUi();
  }
}

function startDemo() {
  if (state.serialPort) {
    disconnectSerial();
  }
  state.demoTick = 0;
  handleParsedLine(parseSerialLine('I (312) eczas: ADC1 ch0 GPIO1 40 kHz frame 400'));
  handleParsedLine(parseSerialLine('EVT,adc fs 40000.0 Hz'));
  handleParsedLine(parseSerialLine('EVT,FIX on'));

  const emitDemoSecond = () => {
    state.demoTick += 1;
    const nowMs = Math.floor(Date.now() / 1000) * 1000;
    const iso = new Date(nowMs).toISOString().replace(/\.\d{3}Z$/, 'Z');
    const sec = new Date(nowMs).getUTCSeconds();

    // Delikatna realistyczna fluktuacja CNR i fazy
    const cnr = 24.8 + Math.sin(state.demoTick * 0.35) * 2.4;
    const phase = 5.8 + Math.cos(state.demoTick * 0.4) * 1.1;
    const fif = 988.70 + Math.sin(state.demoTick * 0.2) * 0.04;
    const age = sec % 3;
    const adcRms = 148.5 + Math.sin(state.demoTick * 0.5) * 4.2;

    const stsLine = `STS,${iso},1,${age},1790,2310,${adcRms.toFixed(1)},${fif.toFixed(2)},${cnr.toFixed(1)},${phase.toFixed(1)}`;
    handleParsedLine(parseSerialLine(stsLine));
    if (state.board === 'ats-mini' && (state.demoTick === 1 || state.demoTick % 2 === 0)) {
      const rssi = Math.round(42 + Math.sin(state.demoTick * 0.25) * 3);
      const snr = Math.round(19 + Math.cos(state.demoTick * 0.3) * 2);
      handleParsedLine(parseSerialLine(
        `ATS mode=eczas freq=224 bfo=-11 rssi=${rssi} snr=${snr} vol=42 spk=0 vbat=4080 pct=89 usb=0 adc=34 si4732=1 patch=1 ssb_on=1 am_patch=0 am_on=0 patch_crc=A1B2C3D4 am_patch_crc=00000000 patch_bytes=15832 am_patch_bytes=0 panel=ST7789 wifi_pause=0 antcap=0 antcap_rd=2928`
      ));
    }

    if (age === 0) {
      const unixSec = Math.floor(nowMs / 1000);
      const tzName = new Intl.DateTimeFormat('en-GB', {
        timeZone: 'Europe/Warsaw',
        timeZoneName: 'shortOffset',
      })
        .formatToParts(new Date(nowMs))
        .find((p) => p.type === 'timeZoneName')?.value || 'GMT+1';
      const tz = tzName.includes('+2') ? 2 : 1;
      const hex = buildDemoFrameHex(unixSec, { tz, ls: 0, lss: 0, tzc: 0, sk: 0 });
      const rsErr = state.demoTick % 12 === 0 ? 1 : 0;
      const status = rsErr > 0 ? 'OK_RS' : 'OK';
      const frmLine = `FRM,${state.demoTick * 1000000},${hex},${status},${rsErr},-22.4,C,${iso}`;
      handleParsedLine(parseSerialLine(frmLine));
    }
  };

  emitDemoSecond();
  state.demoTimer = window.setInterval(emitDemoSecond, 1000);
  updateConnectionUi();
}

// --- Eksperymentalny tor Web Audio (oba przełączniki WYŁ domyślnie) ---
const audioMonitor = createAudioMonitor({
  onStateChange: () => updateAudioUi(),
});

function updateAudioUi() {
  const { running, dspEnabled, aiEnabled } = audioMonitor.getState();

  const swDsp = $('sw-dsp-dnr');
  const swAi = $('sw-ai-speech');
  if (swDsp) swDsp.checked = dspEnabled;
  if (swAi) swAi.checked = aiEnabled;

  const stDsp = $('sw-dsp-state');
  const stAi = $('sw-ai-state');
  if (stDsp) {
    stDsp.textContent = dspEnabled ? t('state_on') : t('state_off');
    stDsp.classList.toggle('on', dspEnabled);
  }
  if (stAi) {
    stAi.textContent = aiEnabled ? t('state_on') : t('state_off');
    stAi.classList.toggle('on', aiEnabled);
  }

  const pill = $('audio-chain-pill');
  if (pill) {
    if (dspEnabled && aiEnabled) {
      pill.textContent = t('chain_both');
      pill.className = 'pill pill-ok';
    } else if (dspEnabled) {
      pill.textContent = t('chain_dsp');
      pill.className = 'pill pill-accent';
    } else if (aiEnabled) {
      pill.textContent = t('chain_ai');
      pill.className = 'pill pill-warn';
    } else {
      pill.textContent = t('chain_bypass');
      pill.className = 'pill pill-muted';
    }
  }

  const btnAudio = $('btn-audio-demo');
  if (btnAudio) {
    const demoRunning = Boolean(audioMonitor.getState().demoRunning);
    btnAudio.textContent = demoRunning ? t('audio_demo_stop') : t('audio_demo_start');
  }
}

// --- Widoki (Wgrywanie / Monitor USB), podzakładki monitora i rozwijane sekcje ---
const VIEWS = ['flash', 'monitor'];
const MON_TABS = ['ats', 'audio', 'wifi', 'usb', 'diag'];

function setView(view, { updateHash = true } = {}) {
  const next = VIEWS.includes(view) ? view : 'flash';
  state.view = next;
  VIEWS.forEach((v) => {
    const panel = $(`view-${v}`);
    if (panel) panel.hidden = v !== next;
    const tab = $(`nav-tab-${v}`);
    if (tab) {
      tab.classList.toggle('active', v === next);
      tab.setAttribute('aria-selected', v === next ? 'true' : 'false');
      tab.tabIndex = v === next ? 0 : -1;
    }
  });
  if (updateHash) {
    const hash = next === 'flash' ? '' : `#${next}`;
    if (window.location.hash !== hash) {
      window.history.replaceState(null, '', `${window.location.pathname}${window.location.search}${hash}`);
    }
  }
  syncLcdPreview();
}

function setMonitorTab(tab, focus = false) {
  const next = MON_TABS.includes(tab) ? tab : 'ats';
  state.monTab = next;
  try {
    localStorage.setItem('eczas_mon_tab', next);
  } catch {
    // Prywatny tryb przeglądarki bez localStorage
  }
  MON_TABS.forEach((k) => {
    const btn = $(`mon-tab-${k}`);
    const panel = $(`mon-panel-${k}`);
    const on = k === next;
    if (panel) panel.hidden = !on;
    if (btn) {
      btn.classList.toggle('active', on);
      btn.setAttribute('aria-selected', on ? 'true' : 'false');
      btn.tabIndex = on ? 0 : -1;
      if (on && focus) btn.focus();
    }
  });
}

function viewFromHash() {
  const h = window.location.hash.replace('#', '');
  return VIEWS.includes(h) ? h : 'flash';
}

function openDetails(id, scroll = true) {
  const el = $(id);
  if (!el) return;
  el.open = true;
  if (scroll) el.scrollIntoView({ behavior: 'smooth', block: 'start' });
}

function showNoWebSerial(reveal = false) {
  $('no-webserial-box')?.classList.remove('hidden');
  const cli = $('cli-details');
  if (cli) cli.open = true;
  if (reveal) {
    setView('flash');
    $('no-webserial-box')?.scrollIntoView({ behavior: 'smooth', block: 'center' });
  }
}

// Strzałki ←/→ przełączają zakładki (wzorzec WAI-ARIA tabs)
function bindArrowKeys(selector, activate) {
  const tabs = () => Array.from(document.querySelectorAll(selector));
  tabs().forEach((tab) => {
    tab.addEventListener('keydown', (ev) => {
      if (ev.key !== 'ArrowRight' && ev.key !== 'ArrowLeft') return;
      const list = tabs();
      const idx = list.indexOf(tab);
      const nextIdx = (idx + (ev.key === 'ArrowRight' ? 1 : -1) + list.length) % list.length;
      ev.preventDefault();
      activate(list[nextIdx]);
    });
  });
}

// --- Podgląd ekranu ATS-Mini V4 na żywo (ten sam renderer co symulator / firmware) ---
const lcd = { mod: null, ui: null, tel: null, frame: null, image: null, ctx: null, timer: null, loading: false };

function lcdPreviewWanted() {
  return state.board !== 'xiao' && state.view === 'flash' && Boolean($('lcd-preview'));
}

function previewPatchCrc(hex) {
  return typeof hex === 'string' && /^[0-9A-Fa-f]{8}$/.test(hex) ? Number.parseInt(hex, 16) : 0;
}

function applyLcdPreviewRadio() {
  const a = state.ats;
  const sts = state.lastSts;
  if (!a && !sts) {
    lcd.ui.mode = lcd.mod.MODE.ECZAS_SSB;
    lcd.ui.bfo_hz = -11;
    lcd.tel.cnr_db = Math.fround(24.6);
    lcd.tel.f_if_hz = Math.fround(988.7);
    lcd.tel.rssi_dbuv = 44;
    lcd.tel.snr_db = 21;
    lcd.tel.adc_rms_pct = 34;
    lcd.tel.vbat_mv = 4080;
    lcd.tel.ssb_active = true;
    lcd.tel.wifi_paused_adc = false;
    lcd.tel.panel_name = 'ST7789';
    lcd.tel.wifi_sync_window = false;
    lcd.tel.wifi_sync_rem_s = 0;
    lcd.tel.usb_power = false;
    lcd.tel.si4732_ok = true;
    lcd.ui.rotate_180 = false;
    lcd.ui.backlight_pct = 100; // sample preview stays full brightness
    lcd.ui.wifi_on = false;
    lcd.tel.fix_ok = true;
    lcd.tel.frame_sync = true;
    return;
  }
  if (a) {
    if (a.mode === 'am') lcd.ui.mode = lcd.mod.MODE.JEDYNKA_AM;
    else if (a.mode === 'lw') lcd.ui.mode = lcd.mod.MODE.LW_TUNE;
    else lcd.ui.mode = lcd.mod.MODE.ECZAS_SSB;
    if (Number.isFinite(a.bfoHz)) lcd.ui.bfo_hz = a.bfoHz;
    if (Number.isFinite(a.rssi)) lcd.tel.rssi_dbuv = a.rssi;
    if (Number.isFinite(a.snr)) lcd.tel.snr_db = a.snr;
    if (Number.isFinite(a.adcRmsPct)) lcd.tel.adc_rms_pct = a.adcRmsPct;
    if (Number.isFinite(a.vbatMv)) lcd.tel.vbat_mv = a.vbatMv;
    if (a.ssbPatchActive === true || a.ssbPatchActive === false) lcd.tel.ssb_active = a.ssbPatchActive;
    else lcd.tel.ssb_active = a.mode === 'eczas' && a.patchLoaded === true && a.si4732Ok !== false;
    lcd.tel.wifi_paused_adc = a.wifiPaused === true;
    if (typeof a.panel === 'string' && a.panel.length > 0) lcd.tel.panel_name = a.panel;
    lcd.tel.wifi_sync_window = a.syncWindow === true;
    lcd.tel.wifi_sync_rem_s = Number.isFinite(a.syncRemS) ? a.syncRemS : 0;
    if (a.usbPower === true || a.usbPower === false) lcd.tel.usb_power = a.usbPower;
    else if (Number.isFinite(a.vbatMv)) lcd.tel.usb_power = a.vbatMv >= 4300;
    if (a.si4732Ok === true || a.si4732Ok === false) lcd.tel.si4732_ok = a.si4732Ok;
    if (a.rotDeg === 180 || a.rotDeg === 0) lcd.ui.rotate_180 = a.rotDeg === 180;
    if (Number.isFinite(a.backlightPct)) lcd.ui.backlight_pct = a.backlightPct;
    if (a.lcdLang && LCD_LANG[a.lcdLang] !== undefined) lcd.ui.lang = LCD_LANG[a.lcdLang];
    lcd.ui.wifi_on = a.wifiOn === true;
  }
  if (sts) {
    if (Number.isFinite(sts.cnrDb)) lcd.tel.cnr_db = Math.fround(sts.cnrDb);
    if (Number.isFinite(sts.fIfHz)) lcd.tel.f_if_hz = Math.fround(sts.fIfHz);
    lcd.tel.fix_ok = sts.fix === true;
    lcd.tel.frame_sync = sts.fix === true;
  }
}

function applyLcdPreviewPatch() {
  const view = state.patchView;
  if (view.ssbLoaded === null && view.amLoaded === null) {
    lcd.tel.patch_loaded = true;
    lcd.tel.ssb_active = true;
    lcd.tel.patch_crc = 0xA1B2C3D4;
    lcd.tel.patch_bytes = 15832;
    lcd.tel.am_patch_loaded = false;
    lcd.tel.am_patch_active = false;
    lcd.tel.am_patch_crc = 0;
    lcd.tel.am_patch_bytes = 0;
    return;
  }
  if (view.ssbLoaded !== null) {
    lcd.tel.patch_loaded = view.ssbLoaded === true;
    lcd.tel.patch_crc = view.ssbLoaded ? previewPatchCrc(view.ssbCrc) : 0;
    lcd.tel.patch_bytes = view.ssbLoaded && Number.isInteger(view.ssbBytes) ? view.ssbBytes : 0;
    if (view.ssbActive === true || view.ssbActive === false) {
      lcd.tel.ssb_active = view.ssbLoaded === true && view.ssbActive === true;
    }
  }
  if (view.amLoaded !== null) {
    lcd.tel.am_patch_loaded = view.amLoaded === true;
    lcd.tel.am_patch_crc = view.amLoaded ? previewPatchCrc(view.amCrc) : 0;
    lcd.tel.am_patch_bytes = view.amLoaded && Number.isInteger(view.amBytes) ? view.amBytes : 0;
    lcd.tel.am_patch_active = view.amLoaded === true && view.amActive === true;
  }
}

function drawLcdPreview(force = false) {
  if (document.hidden && !force) return;
  const m = lcd.mod;
  const tm = m.polishLocalTime(Date.now() / 1000);
  Object.assign(lcd.tel, tm);
  applyLcdPreviewRadio();
  applyLcdPreviewPatch();
  if (!(state.ats && state.ats.lcdLang && LCD_LANG[state.ats.lcdLang] !== undefined)) {
    lcd.ui.lang = LCD_LANG[state.lang] ?? 0;
  }
  m.renderFrameRgb565(lcd.ui, lcd.tel, lcd.frame);
  m.rgb565ToImageData(lcd.frame, lcd.image.data, lcd.ui.rotate_180 === true, lcd.ui.backlight_pct);
  lcd.ctx.putImageData(lcd.image, 0, 0);
  $('lcd-preview').classList.add('ready');
}

function syncLcdPreview() {
  if (!lcdPreviewWanted()) {
    if (lcd.timer !== null) {
      window.clearInterval(lcd.timer);
      lcd.timer = null;
    }
    return;
  }
  if (lcd.timer !== null) return;
  if (!lcd.mod) {
    if (lcd.loading) return;
    lcd.loading = true;
    import('./ats_sim.js')
      .then((m) => {
        const canvas = $('lcd-preview');
        lcd.ctx = canvas.getContext('2d');
        lcd.image = lcd.ctx.createImageData(m.ATS_LCD_W, m.ATS_LCD_H);
        lcd.frame = new Uint16Array(m.ATS_LCD_W * m.ATS_LCD_H);
        lcd.ui = m.createSimState();
        lcd.ui.view = m.VIEW.ANTENNA;
        lcd.ui.mode = m.MODE.ECZAS_SSB;
        lcd.ui.bfo_hz = -11;
        lcd.tel = Object.assign(m.createDefaultTelemetry(), {
          has_time: true,
          fix_ok: true,
          frame_sync: true,
          cnr_db: Math.fround(24.6),
          f_if_hz: Math.fround(988.7),
          rssi_dbuv: 44,
          snr_db: 21,
          adc_rms_pct: 34,
          vbat_mv: 4080,
          ssb_active: true,
          patch_loaded: true,
          patch_crc: 0xA1B2C3D4,
          patch_bytes: 15832,
          am_patch_loaded: false,
          am_patch_bytes: 0,
        });
        lcd.mod = m;
        lcd.loading = false;
        syncLcdPreview();
      })
      .catch(() => {
        // Bez renderera zostaje statyczny podgląd CSS
        lcd.loading = false;
      });
    return;
  }
  drawLcdPreview(true);
  lcd.timer = window.setInterval(drawLcdPreview, 1000);
}

function initLayout() {
  document.querySelectorAll('[data-nav-view]').forEach((btn) => {
    btn.addEventListener('click', () => setView(btn.getAttribute('data-nav-view')));
  });
  bindArrowKeys('[data-nav-view]', (tab) => {
    setView(tab.getAttribute('data-nav-view'));
    tab.focus();
  });

  document.querySelectorAll('[data-mon-tab]').forEach((btn) => {
    btn.addEventListener('click', () => setMonitorTab(btn.getAttribute('data-mon-tab')));
  });
  bindArrowKeys('[data-mon-tab]', (tab) => setMonitorTab(tab.getAttribute('data-mon-tab'), true));

  document.querySelectorAll('[data-open-details]').forEach((btn) => {
    btn.addEventListener('click', () => openDetails(btn.getAttribute('data-open-details')));
  });

  window.addEventListener('hashchange', () => setView(viewFromHash(), { updateHash: false }));
  document.addEventListener('visibilitychange', () => {
    if (lcd.timer !== null) drawLcdPreview();
  });

  let savedTab = 'ats';
  try {
    savedTab = localStorage.getItem('eczas_mon_tab') || 'ats';
  } catch {
    // brak localStorage
  }
  setMonitorTab(savedTab);
  setView(viewFromHash(), { updateHash: false });
}

function initEvents() {
  // Przełącznik języka PL / EN / 中文
  bindLangSwitch($('lang-switch'), () => state.lang, (lang) => {
    state.lang = lang;
    applyTranslations();
    renderFrameCounters();
    if (lcd.mod && lcd.timer !== null) drawLcdPreview(true);
  });

  // Wybór płytki (ATS-Mini V4 domyślnie vs XIAO ESP32-S3)
  document.querySelectorAll('[data-board]').forEach((btn) => {
    btn.addEventListener('click', () => {
      state.board = btn.getAttribute('data-board') === 'xiao' ? 'xiao' : 'ats-mini';
      applyBoardSelection(true);
    });
  });

  // Sterowanie ATS-Mini V4 przez Web Serial
  $('btn-ats-am')?.addEventListener('click', () => sendSerialCommand('RADIO AM'));
  $('btn-ats-eczas')?.addEventListener('click', () => sendSerialCommand('RADIO ECZAS'));
  $('btn-ats-lw')?.addEventListener('click', () => sendSerialCommand('RADIO LW 225'));
  $('btn-ats-bfo-dn')?.addEventListener('click', () => {
    const next = ((state.ats && state.ats.bfoHz) || 0) - 10;
    sendSerialCommand(`BFO ${next}`);
  });
  $('btn-ats-bfo-up')?.addEventListener('click', () => {
    const next = ((state.ats && state.ats.bfoHz) || 0) + 10;
    sendSerialCommand(`BFO ${next}`);
  });
  $('btn-ats-vol-dn')?.addEventListener('click', () => {
    const next = Math.max(0, ((state.ats && state.ats.vol) ?? 42) - 4);
    sendSerialCommand(`VOL ${next}`);
  });
  $('btn-ats-vol-up')?.addEventListener('click', () => {
    const next = Math.min(63, ((state.ats && state.ats.vol) ?? 42) + 4);
    sendSerialCommand(`VOL ${next}`);
  });
  $('btn-ats-spk')?.addEventListener('click', () => {
    const on = !(state.ats && state.ats.spk);
    sendSerialCommand(on ? 'SPK ON' : 'SPK OFF');
  });
  // Auto-strojenie anteny (ANTCAP SI4732): click = scan, click while scanning = stop
  $('btn-ats-ant-tune')?.addEventListener('click', () => {
    if (state.antTuneBusy) {
      sendSerialCommand('ANT STOP');
    } else {
      setAntTuneBusy(true);
      sendSerialCommand('ANT TUNE');
    }
  });
  $('btn-ats-ant-auto')?.addEventListener('click', () => {
    if (state.antTuneBusy) sendSerialCommand('ANT STOP');
    setAntTuneBusy(false);
    sendSerialCommand('ANTCAP AUTO');
  });
  // Język ekranu LCD radia (LANG PL|EN|ZH, firmware zapisuje go w NVS)
  document.querySelectorAll('[data-ats-lang]').forEach((btn) => {
    btn.addEventListener('click', () => sendSerialCommand(`LANG ${btn.dataset.atsLang.toUpperCase()}`));
  });

  // Wymagany lokalny uploader patcha SSB (w zakładce Wgrywanie)
  $('btn-patch-connect')?.addEventListener('click', () => {
    if (state.serialPort) {
      disconnectSerial();
    } else {
      connectSerial();
    }
  });
  $('btn-patch-pick')?.addEventListener('click', () => {
    const inp = $('inp-ssb-patch');
    if (inp) {
      inp.value = '';
      inp.click();
    }
  });
  $('inp-ssb-patch')?.addEventListener('change', (ev) => {
    const file = ev.target && ev.target.files && ev.target.files[0];
    if (file) uploadSsbPatchFile(file);
  });
  $('btn-patch-clear')?.addEventListener('click', () => sendSerialCommand('PATCH CLEAR'));
  bindPatchDropzone();
  $('btn-am-patch-pick')?.addEventListener('click', () => {
    const inp = $('inp-am-patch');
    if (inp) {
      inp.value = '';
      inp.click();
    }
  });
  $('inp-am-patch')?.addEventListener('change', (ev) => {
    const file = ev.target && ev.target.files && ev.target.files[0];
    if (file) uploadAmPatchFile(file);
  });
  $('btn-am-patch-clear')?.addEventListener('click', () => sendSerialCommand('PATCH AM CLEAR'));
  bindAmPatchDropzone();
  document.querySelectorAll('[data-usb-mode]').forEach((btn) => {
    btn.addEventListener('click', () => requestUsbMode(btn.getAttribute('data-usb-mode')));
  });
  $('btn-usb-boot')?.addEventListener('click', () => sendSerialCommand('BOOTLOADER'));
  document.querySelectorAll('[data-goto-patch]').forEach((btn) => {
    btn.addEventListener('click', () => {
      if (state.board !== 'ats-mini') {
        state.board = 'ats-mini';
        applyBoardSelection(true);
      }
      setView('flash');
      $('ats-patch-flow')?.scrollIntoView({ behavior: 'smooth', block: 'start' });
    });
  });
  document.querySelectorAll('[data-goto-am-patch]').forEach((btn) => {
    btn.addEventListener('click', () => {
      if (state.board !== 'ats-mini') {
        state.board = 'ats-mini';
        applyBoardSelection(true);
      }
      setView('flash');
      $('ats-am-patch-flow')?.scrollIntoView({ behavior: 'smooth', block: 'start' });
    });
  });

  // Web Serial + Demo
  $('btn-connect').addEventListener('click', () => {
    if (state.serialPort) {
      disconnectSerial();
    } else {
      connectSerial();
    }
  });

  $('btn-demo').addEventListener('click', () => {
    if (state.demoTimer !== null) {
      stopDemo();
    } else {
      startDemo();
    }
  });

  // Filtry i kontrolki logów
  document.querySelectorAll('[data-log-filter]').forEach((btn) => {
    btn.addEventListener('click', () => {
      state.logFilter = btn.getAttribute('data-log-filter') || 'all';
      document.querySelectorAll('[data-log-filter]').forEach((b) => {
        b.classList.toggle('active', b === btn);
      });
      rerenderAllLogs();
    });
  });

  $('btn-log-pause').addEventListener('click', () => {
    state.logPaused = !state.logPaused;
    $('btn-log-pause').textContent = state.logPaused ? t('log_resume') : t('log_pause');
    if (!state.logPaused) {
      rerenderAllLogs();
    }
  });

  $('btn-log-copy').addEventListener('click', async () => {
    const text = state.logs.map((l) => l.raw).join('\n');
    try {
      await navigator.clipboard.writeText(text);
      const btn = $('btn-log-copy');
      btn.textContent = t('log_copied');
      window.setTimeout(() => {
        btn.textContent = t('log_copy');
      }, 1500);
    } catch {
      // Brak uprawnień schowka
    }
  });

  $('btn-log-clear').addEventListener('click', () => {
    state.logs = [];
    $('serial-log').innerHTML = '';
  });

  // Ręczna komenda USB-Serial (np. STATUS, ATS, WIFI ON)
  $('serial-cmd-form')?.addEventListener('submit', async (ev) => {
    ev.preventDefault();
    const inp = $('inp-serial-cmd');
    const cmd = (inp?.value || '').trim();
    if (!cmd || !state.serialWriter) return;
    appendLog({ type: 'TX', raw: `> ${cmd}` });
    inp.value = '';
    await sendSerialCommand(cmd);
  });

  // Przełączniki audio — ZAWSZE oba Web Audio + USB + ESP DNR WYŁĄCZONE przy załadowaniu strony
  const swDsp = $('sw-dsp-dnr');
  const swAi = $('sw-ai-speech');
  const swUsb = $('sw-audio-usb');
  const swPin = $('sw-audio-pin');
  const swEspDnr = $('sw-esp-dnr');

  swDsp.checked = false;
  swAi.checked = false;
  if (swUsb) swUsb.checked = false;
  if (swEspDnr) swEspDnr.checked = false;
  audioMonitor.setDspEnabled(false);
  audioMonitor.setAiEnabled(false);

  swDsp.addEventListener('change', () => {
    audioMonitor.setDspEnabled(swDsp.checked);
  });
  swAi.addEventListener('change', () => {
    audioMonitor.setAiEnabled(swAi.checked);
  });

  // Sterowanie odbiornikiem ESP32-S3 (Rev 2.2)
  $('btn-mode-time').addEventListener('click', async () => {
    state.rxConfig.mode = 'time';
    updateRadioControlsUi();
    await sendSerialCommand('MODE TIME');
  });

  $('btn-mode-radio').addEventListener('click', async () => {
    if (isAtsMiniBoard()) return;
    state.rxConfig.mode = 'radio';
    updateRadioControlsUi();
    await sendSerialCommand('MODE RADIO');
  });

  if (swUsb) {
    swUsb.addEventListener('change', async () => {
      const on = swUsb.checked;
      const atsBoard = isAtsMiniBoard();
      const cmds = buildUsbAudioToggleCommands(atsBoard, on, state.rxConfig.mode);
      state.rxConfig.audioUsb = on;
      if (cmds.includes('MODE RADIO')) {
        state.rxConfig.mode = 'radio';
      }
      updateRadioControlsUi();
      if (on) {
        try {
          await audioMonitor.startLive();
        } catch (err) {
          appendLog({ type: 'EVT', kind: 'warn', raw: `EVT,WebAudio: ${err.message || err}` });
        }
        for (const cmd of cmds) {
          await sendSerialCommand(cmd);
        }
      } else {
        for (const cmd of cmds) {
          await sendSerialCommand(cmd);
        }
        await audioMonitor.stopLive().catch(() => {});
      }
    });
  }

  if (swPin) {
    swPin.addEventListener('change', async () => {
      state.rxConfig.audioPin = swPin.checked;
      updateRadioControlsUi();
      await sendSerialCommand(swPin.checked ? 'AUDIO PIN ON' : 'AUDIO PIN OFF');
    });
  }

  if (swEspDnr) {
    swEspDnr.addEventListener('change', async () => {
      state.rxConfig.dnr = swEspDnr.checked;
      updateRadioControlsUi();
      await sendSerialCommand(swEspDnr.checked ? 'DNR ON' : 'DNR OFF');
    });
  }

  // Opcjonalny serwer Wi-Fi, Web Radio (/radio.wav) i NTP Stratum 1 (domyślnie WYŁ)
  const swWifi = $('sw-wifi-on');
  if (swWifi) {
    swWifi.checked = false;
    swWifi.addEventListener('change', async () => {
      const on = swWifi.checked;
      if (on) {
        state.net.state = 'connecting';
        updateWifiUi();
        await sendSerialCommand('WIFI ON');
      } else {
        state.net = { state: 'off', ip: '0.0.0.0', rssi: 0, txDbm: state.net.txDbm, ntp: false, ssid: '' };
        updateWifiUi();
        await sendSerialCommand('WIFI OFF');
      }
    });
  }

  const btnWifiSave = $('btn-wifi-save');
  if (btnWifiSave) {
    btnWifiSave.addEventListener('click', async () => {
      const ssid = ($('inp-wifi-ssid')?.value || '').trim();
      const pass = $('inp-wifi-pass')?.value || '';
      if (!ssid) return;
      const fmtSsid = /\s/.test(ssid) ? `"${ssid.replace(/"/g, '')}"` : ssid;
      const cmd = pass.length > 0 ? `WIFI SET ${fmtSsid} ${pass}` : `WIFI SET ${fmtSsid}`;
      state.net.state = 'connecting';
      state.net.ssid = ssid;
      updateWifiUi();
      await sendSerialCommand(cmd);
    });
  }

  $('btn-audio-demo').addEventListener('click', async () => {
    if (audioMonitor.getState().demoRunning) {
      await audioMonitor.stopDemo();
    } else {
      try {
        await audioMonitor.startDemo();
      } catch (err) {
        appendLog({ type: 'EVT', kind: 'warn', raw: `EVT,WebAudio: ${err.message || err}` });
      }
    }
  });
}

// Start
initMinuteSlots();
initImageFallbacks();
initLayout();
initEvents();
if (!('serial' in navigator)) {
  showNoWebSerial();
}
applyTranslations();
renderFrameCounters();
loadManifestVersion();


