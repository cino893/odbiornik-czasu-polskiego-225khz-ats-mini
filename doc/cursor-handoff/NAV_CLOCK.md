# Zadanie dla Cursora: zegar nawigacyjny na ATS-Mini V4

Stan kodu, na którym powstał ten dokument: `75b85e1` (PR 46 już w `main`).

## Po przeczytaniu

1. Przepisz zadania Z1-Z8 i kryteria odbioru do własnej listy zadań i do opisu swojego PR-a.
2. Usuń dokładnie te dwa pliki w pierwszym commicie swojej gałęzi:
   ```sh
   git rm doc/cursor-handoff/NAV_CLOCK.md .cursor/rules/nav-clock-handoff.mdc
   ```
   Nic więcej nie usuwaj. `.cursor/mcp.json` zostaje.
3. Dopiero potem zacznij kodować.

## Cel

Właściciel chce zegara, który mógłby posłużyć do nawigacji: kwarc ESP32 i kwarc SI4732
skompensowane do 0 ppm, jitter najwyżej 10 ns. 10 ns to 3 m drogi fali.

"10 ns" trzeba rozbić na trzy wielkości. Mierz je i opisuj osobno, nigdy jedną liczbą:

| Wielkość | Cel | Czy osiągalne na tym sprzęcie |
| --- | --- | --- |
| **A. Jitter wyjścia 1PPS** względem lokalnej skali czasu | <= 10 ns peak-to-peak | Tak, po Z3-Z5, na sprzętowym timerze |
| **B. Błąd częstotliwości** ("0 ppm") | <= 1 ppb z podaną niepewnością | Do sprawdzenia, realnie po Z6 |
| **C. Błąd bezwzględny względem UTC** | 10 ns | **Nie z samego PCSK-225.** Tylko z zewnętrznym 1PPS z GNSS (Z7) |

Dlaczego C nie wyjdzie z samego radia (dane z publikacji w `doc/spec/Evaluation_of_the_e-Czas...pdf`):

- odchylenie standardowe chwili odbioru ramki, uśrednione: 21 µs o 10:00 i ponad 43 µs o 22:00;
- nośna i generator ramek mają prawdopodobnie wspólny zegar, który nie jest zsynchronizowany z UTC:
  dryf 5,44e-4 µs/s, czyli 0,54 ppb albo 47 µs na dobę. "0 ppm względem PCSK-225" to nie "0 ppm względem UTC";
- nawet gdyby szum był biały, zejście z 21 µs do 10 ns wymaga ok. 4,4 mln ramek, czyli ok. 150 dni
  przy ramce co 3 s. Szum biały nie jest, więc samo uśrednianie tego nie da;
- jeden nadajnik nie daje pozycji. Po synchronizacji z PCSK-225 nieznane opóźnienie propagacji
  chowa się w offsecie zegara (słusznie zapisałeś to w PR 46).

Nie pisz więc w UI, README ani w opisie PR-a "10 ns", "0 PPM" ani "do nawigacji" bez pomiaru
i bez wskazania, której wielkości (A, B czy C) to dotyczy.

## Co jest nie tak teraz

**1. CI na `main` jest czerwone** od `c69df9b`. `ESP32/firmware/src/ats_mini_render.c:1176`:
`summary[48]` jest za mały dla `"LOC %s  A %ld  P %ld%s  SI %+.1f"` i `-Werror` (format-truncation)
wywraca `Host CI` oraz `Web Simulator`. PR 46 wszedł przy czerwonym CI.

**2. `SI ppm` jest liczone od złego nominału.** `main.c:370` podaje na sztywno `988.70`, a oczekiwany
IF zależy od BFO: `1000 + bfo_hz`. Na zweryfikowanym radiu BFO = -21, a zmierzony IF to ok. 989 Hz:
kod pokaże ok. **-1,3 ppm**, a prawdziwy błąd to ok. **-44,6 ppm**. Ręczna kompensacja BFO ukrywa błąd kwarcu.

**3. `fit()` w `timekeeper.c` gubi precyzję.** Czas POSIX w µs to ok. 1,8e15, więc `double` ma tu krok
0,25 µs, a suma 2400 takich liczb w `sy` jeszcze większy. Ten sam algorytm przeliczony na idealnych punktach
bez szumu, porównany z arytmetyką dokładną: błąd 0 µs dla 100 punktów, **15 µs dla 600, 28 µs dla 2400**.

**4. Wyjście skacze po każdej ramce.** Poniżej `TK_SNAP_US` (50 µs) `eczas_tk_apply` robi
`copy_model_to_out`, czyli skok fazy. W symulacji z szumem 21 µs faza wyjścia między dopasowaniami
odległymi o 15 s zmieniała się o ok. 140 ns (odch. std.), maks. 500 ns. To samo w sobie przekracza cel A.

**5. ATS-Mini nie ma sprzętowego 1PPS.** `pins_pulse()` dla `BOARD_ATS_MINI_V4` jest puste. Na XIAO
impuls ustawia ISR z GPTimera o kroku 1 µs, więc ma kwantyzację 1000 ns i opóźnienie przerwania.

**6. Rozdzielczość całego toru to 1 µs:** `eczas_hal_reg_sample_to_us` zaokrągla do µs, tak samo
punkty timekeepera, opóźnienia kalibracyjne i `eczas_cal_prop_delay_us`.

**7. Opóźnienie propagacji ma błąd rzędu 2 µs.** `cal.c` liczy haversine na kuli, choć nagłówek mówi
o WGS-84. Różnica względem elipsoidy: ok. -1,9 µs dla lokalizacji domyślnej, ok. -2,7 µs dla Szczecina. Brakuje też
współczynnika załamania powietrza (0,2-0,4 µs) i opóźnienia fali przyziemnej nad lądem (do kilku µs).

**8. `analog_delay_us` domyślnie wynosi 0**, więc opóźnienie grupowe SI4732 i filtrów nie jest skalibrowane.

## Zadania, w tej kolejności

Jeden PR na zadanie. Nie merguj przy czerwonym CI.

### Z1. Zielone CI
Powiększ `summary` tak, by mieścił najgorszy przypadek, i sprawdź, czy tekst mieści się w ramce 312 px.
Odpowiednik w `site/ats_sim.js` ma dalej dawać identyczne piksele.

### Z2. Poprawny `SI ppm`
- Przekaż rzeczywiste `ui->bfo_hz` i częstotliwość strojenia; nominał = `225000 - tune_hz + bfo_hz`.
- Test: BFO = -21 i IF = 989 Hz daje ok. -44,6 ppm; zmiana BFO przy tym samym kwarcu nie zmienia wyniku.
- Potwierdź znak BFO na żywym radiu (zmiana o +5 Hz ma przesunąć `f_if` o +5 Hz). Bez radia napisz, że niesprawdzone.
- Dopiero potem można dodać automatyczną korektę BFO z tego pomiaru.

### Z3. Timekeeper w nanosekundach
- Reprezentacja: `int64_t` w ns albo w tickach plus osobna część ułamkowa. Żadnego bezwzględnego czasu POSIX w `double`.
- W `fit()` odejmij najpierw całkowitoliczbowy punkt odniesienia, a dopiero potem licz sumy.
- `sample_q16` ma przechodzić do timekeepera bez zaokrąglenia do µs.
- Testy: 2400 idealnych punktów daje błąd < 1 ns; wynik nie zależy od daty (2026 i 2100).

### Z4. Sterowanie bez skoków
- Usuń skok poniżej 50 µs. Po uzyskaniu FIX wyjście ma być ciągłe w fazie: pętla PI albo filtr Kalmana
  (faza, częstotliwość), z limitem korekty **3 ns na sekundę** w stanie ustalonym.
- Skok dozwolony tylko przy starcie i przy błędzie ponad progiem; zawsze z `EVT,STEP` i zdjętym statusem "precyzyjny".
- Odrzucaj wartości odstające (mediana/MAD) i zwiększaj niepewność w nocy, gdy rośnie rozrzut.
- Bez sygnału: holdover z rosnącą, raportowaną niepewnością.
- Kompromis zapisz w dokumentacji: tak wolna pętla długo dochodzi do fazy, więc start potrzebuje osobnego, szybkiego trybu.

### Z5. Sprzętowe 1PPS na ATS-Mini
- Pin: `IO12` (pin 20 modułu). `gen_ats_mini_mod.py` oznacza go `FREE`, a `doc/ATS_MINI.md` twierdzi, że wolnych
  pinów nie ma. Rozstrzygnij to na schemacie płytki V4 i popraw dokumentację. Wyjście przez rezystor szeregowy.
- ESP32-S3 nie ma ETM, więc zbocze niech generuje **MCPWM** z `PLL_F160M` (tick 6,25 ns), a nie ISR.
  Szkic: timer chodzi ciągle z okresem 64000 ticków (400 µs), a ISR w okresie poprzedzającym sekundę tylko uzbraja
  komparator, który zatrzaskuje się na granicy okresu. Opóźnienie ISR do kilkuset µs nie wpływa wtedy na zbocze.
- Sprawdź, czy sterownik ESP-IDF naprawdę daje 160 MHz, a nie 80 MHz po domyślnym prescalerze grupy.
- Reszty ułamkowe ticka akumuluj, żeby nie powstał dryf. Budżet: 6,25 ns kwantyzacji + 3 ns sterowania z Z4.
  To zostawia bardzo mało zapasu na jitter PLL, więc wynik rozstrzyga pomiar, a nie ten rachunek.
- GPTimer czasu i próbkowania ustaw na 40 MHz (25 ns) zamiast 1 MHz. Nie włączaj DFS ani light sleep.
- Faza między GPTimerem i MCPWM po starcie jest nieznana: zmierz ją pętlą zwrotną przez MCPWM capture.
- USB, NTP i NMEA nie są wyjściem precyzyjnym. Dokładny jest tylko pin.

### Z6. Wspólny zegar ESP32 i SI4732
To najważniejsza zmiana dla częstotliwości. Dziś są dwa niezależne kwarce, więc faza nośnej 225 kHz mówi
o kwarcu SI4732, a kwarc ESP32 widać tylko przez zaszumione czasy ramek.

- Podaj SI4732 zegar z ESP32 na `RCLK` (pin 13) zamiast kwarcu 32,768 kHz. SI473x przyjmuje RCLK od 31,130 kHz
  do 40 MHz (nie każdą wartość), a po `REFCLK_PRESCALE` (1-4095) REFCLK musi wynosić 31,130-34,406 kHz.
- Wybierz całkowity podział z XTAL 40 MHz, bez dzielnika ułamkowego, który dodaje jitter. Kandydaci:
  40 MHz / 1250 = 32 000 Hz albo 40 MHz / 40 = 1 MHz z prescalerem 31 (32 258 Hz).
- Jeśli użyjesz LEDC, sprawdź wspólne źródło zegara timerów: podświetlenie LCD też korzysta z LEDC.
- W AN332 sprawdź: tabelę dozwolonych RCLK, adresy właściwości `REFCLK_FREQ` i `REFCLK_PRESCALE`, bit `XOSCEN`
  w `POWER_UP` (teraz jest włączony: 0x11 i 0x31) oraz poziomy napięć RCLK. Sprawdź też, czy patch SSB działa z REFCLK innym niż 32 768 Hz.
- Wtedy błąd IF mierzy wprost kwarc ESP32 względem nośnej: 1 mHz na 225 kHz to 4,4 ppb. Dalej śledź fazę nośnej w PLL.
- 10 ns to 0,81 stopnia fazy nośnej. Publikacja podaje zakłócenia fazy 15-20 stopni (185-247 ns) w czasie burzy,
  więc traktuj to jako granicę do zmierzenia, a nie obietnicę. Faza nośnej jest też niejednoznaczna co 4,44 µs.
- To wymaga lutowania i wyjęcia kwarcu. Przygotuj opcję kompilacji i opis, ale **zapytaj właściciela, zanim uznasz to za
  wariant domyślny**. Radio bez przeróbki musi działać jak dotąd.

### Z7. Wejście 1PPS z GNSS
- Wolny pin (`IO13` albo `IO14`, po sprawdzeniu na schemacie), MCPWM capture z zegara APB 80 MHz (12,5 ns).
- Służy do kalibracji `analog_delay`, pomiaru A, B i C oraz jako jedyne źródło dla bezwzględnych 10 ns.
  Typowy odbiornik GNSS sam ma ok. 15 ns (1 sigma), więc nawet z nim C wymaga uśredniania i dobrego oscylatora.
- Bez podłączonego GNSS firmware ma działać i jasno pokazywać "czas z PCSK-225".

### Z8. Uczciwe raportowanie i dokładniejsza propagacja
- `PPM` pokazuj z niepewnością, np. `+12,431 ±0,004 ppm`. Osobno: ESP32, SI4732, offset fazy, źródło czasu, wiek synchronizacji.
- Log CSV przez USB: faza, częstotliwość, temperatura układu, CNR, stan pętli. Do tego skrypt liczący ADEV, TDEV i jitter peak-to-peak.
- Odległość na elipsoidzie WGS-84, współczynnik załamania, wynik w ns. Poprawka na przewodność gruntu jako osobny,
  opisany parametr z niepewnością, a nie ukryta stała.
- Nawigacja jako osobny, późniejszy projekt: potrzebne są co najmniej trzy nadajniki (TDOA) albo stacja odniesienia
  z GNSS i pomiar różnicowy. Zacznij od pomiaru, jak stabilna jest różnica między dwoma odbiornikami.

## Kryteria odbioru

1. CI zielone; nowe testy hosta dla Z2, Z3 i Z4 najpierw nie przechodzą na starym kodzie.
2. Wielkość A: jitter 1PPS <= 10 ns peak-to-peak z co najmniej 1000 impulsów, zmierzony licznikiem albo oscyloskopem
   względem stabilnego wzorca, po odjęciu jego jittera i trendu częstotliwości. Pomiar tym samym ESP32 się nie liczy.
3. Wielkość B: błąd częstotliwości i ADEV dla 1, 10, 100 i 1000 s, mierzone względem GNSS, osobno dla dnia i nocy.
4. Wielkość C: podany zmierzony wynik, jaki by nie był.
5. Czego nie zmierzono na sprzęcie, przy tym stoi "nie sprawdzono na sprzęcie".

## Granice

- Nie dołączaj patchy SI4732 do repo i nie kopiuj kodu z cudzych odbiorników bez zgodnej licencji.
- Nie luzuj istniejących progów testów po to, żeby przeszły.
- Nie opisuj urządzenia jako przyrządu do nawigacji, od którego zależy czyjeś bezpieczeństwo.
