# Review: zegar nawigacyjny, Z1–Z4 i PR 53

Plik tymczasowy dla Cursora. Stan kodu: `main` = `fff2c89`, PR 53 = `a52a3db`.

## Po przeczytaniu

1. Przepisz zadania R1–R8 i kryteria odbioru do swojej listy oraz do opisu następnego PR-a.
2. W pierwszym commicie usuń oba pliki:
   `git rm doc/cursor-handoff/REVIEW_NAV_CLOCK.md .cursor/rules/nav-clock-review.mdc`
3. Nie usuwaj `.cursor/mcp.json`.

## Wynik review

| Zmiana | Ocena |
|---|---|
| Z1, zielone CI | Dobrze. |
| Z2, `SI ppm` z BFO i strojenia | Dobrze. Opis wyniku do poprawy, patrz R5. |
| Z3, nanosekundy bez POSIX w `double` | Dobrze. Test `app_tk_ns` sprawdza właściwą rzecz. |
| Z4, ciągła faza | **Dwa błędy w `main`: R1 i R2.** Testy ich nie łapią. |
| PR 53 (Z8) | WGS-84 i migracja NVS v1 są dobre. **Nie merguj przed R3 i R4.** |
| Usunięcie poprzednich instrukcji | Zrobione. |

Testy hosta na GCC 15: `main` i PR 53 bez błędów, 38 pozycji, w tym `demod_real_wav` pominięty.
Liczby niżej pochodzą z symulacji na prawdziwych `timekeeper.c` i `app.c`, nie z radia.

## R1. Pętla fazy po `settled` oscyluje (błąd w `main`)

`eczas_tk_apply_ns()`, blok „Steady state”:

```c
double want = tk->model_slope + err * 1.0e-9;
double delta = want - old_slope;      /* delta ograniczona do ±3e-9 */
tk->out_slope = old_slope + delta;
```

- `err * 1e-9` oznacza usunięcie całego błędu w 1 s, a korekta działa do następnej ramki, czyli co najmniej 3 s.
  Bez ogranicznika błąd mnoży się co ramkę przez −2.
- Limit 3 ns/s dotyczy **zmiany** nachylenia na jedno wywołanie, a nie korekty. Korekta narasta z ramki na ramkę
  i musi potem tak samo wolno maleć, więc wyjście przelatuje przez zero.
- `app_phase` patrzy tylko na pierwszą sekundę po zaburzeniu i dlatego przechodzi.

Symulacja: 8 h, kwarc 5 ppm, szum biały ramek o podanej sigmie, wyniki po pierwszej godzinie, jedno ziarno na wiersz:

| Sigma, odstęp ramek | Największa korekta | Największe odejście wyjścia od modelu |
|---|---|---|
| 21 µs, 3 s | 215 ns/s | 23,5 µs |
| 43 µs, 3 s | 722 ns/s | 262 µs |
| 43 µs, 6 s | 393 ns/s | 156 µs |
| 0, 60 s | 5 ns/s | 292 ns, choć wejście jest idealne |

**Do zrobienia:** licz korektę względem modelu, nie względem poprzedniego nachylenia:

```c
tau  = max(60 s, 4 * odstęp_od_ostatniej_aktualizacji);
corr = clamp(err / tau, -3.0, +3.0);          /* ns na sekundę */
out_slope = model_slope + corr * 1e-9;
```

Z tą zmianą korekta nigdzie nie przekracza 3 ns/s, a przypadek 0 / 60 s schodzi do 1 ns. Przy 43 µs i 3 s odejście
spada z 262 do 50 µs. To punkt wyjścia, nie gotowe strojenie: reszta błędu bierze się ze zbyt wczesnego `settled`
(około 1 min, gdy nachylenie modelu jest jeszcze słabo znane). Uzależnij `settled` od niepewności nachylenia
albo od długości okna, a nie od 20 aktualizacji i jednego `|err| < 1 µs`.

**Testy, które muszą paść na obecnym kodzie:** 8 h z szumem 21 i 43 µs dla odstępów 3, 6 i 60 s;
`|out_slope - model_slope| <= 3e-9` po `settled`; dla idealnego wejścia `|out - model|` nie rośnie z czasem.

## R2. Filtr odstających kasuje 2 h historii (błąd w `main`)

Ramka odrzucona przez medianę/MAD wpada w ścieżkę `SANITY_REJECT`. Ta ścieżka powstała dla błędów powyżej 50 ms:
gdy dwie kolejne odrzucone ramki pasują do siebie w granicach `APP_SANITY_US` (50 ms), wywołuje `lock_points()`,
czyli `eczas_tk_clear_points()` i skok wyjścia. Dwie ramki odrzucone za kilkadziesiąt µs zawsze spełniają ten warunek.
Po skoku model ma 2 punkty i złe nachylenie, więc rosną szanse na kolejne odrzucenia.

Symulacja `eczas_app_on_frame()`, 6 h, ramka co 3 s, 3 ziarna:

| Szum | Skasowania historii | Największy skok wyjścia |
|---|---|---|
| biały 21 µs | 12–25 | 149–192 µs |
| 21 µs uśredniony po 16 ramkach, jak w `grid_emit()` | 147–167 | 63–147 µs |

**Do zrobienia:**

- Odrzucenie przez MAD tylko pomija ramkę. Nie ustawia `app->reject` i nie prowadzi do `lock_points()`.
- Ponowna synchronizacja zostaje wyłącznie dla błędu powyżej 50 ms.
- Trwałe przesunięcie (na przykład 10 odrzuceń z rzędu z tym samym znakiem) obsłuż bez skoku: przyjmij nowe punkty
  i pozwól pętli dojść.
- Zeruj `resid_n` w `lock_points()`. Teraz zostają tam reszty liczone względem starego modelu.
- Próg licz z dłuższego okna niż 16 ramek albo dodaj dolną granicę zależną od szumu. 200 ns jest za mało przy 21 µs.

**Test:** 6 h z szumem 21 µs, białym i uśrednionym po 16 ramkach, daje dokładnie jedno `EVT,STEP`.

## R3. PR 53: czerwone CI

Symulator w JS nadal liczy haversine: `site/ats_sim.js:1066-1067` (`CAL_EARTH_M`). C daje 683 µs, JS 681 µs, więc pada
parytet w Host CI i Web Simulator. Przenieś do JS ten sam wzór WGS-84 i współczynnik 1,000315.
Popraw też „ok. 681 µs” w `doc/ATS_MINI.md`. Nie luzuj testu parytetu.

## R4. PR 53: liczby, które mówią za dużo

- `phase_ns` to wyjście minus własny model. Nie zawiera błędu względem UTC ani błędu kwarcu. ADEV policzony z tego
  w `tools/adev.py` opisuje pętlę, a nie stabilność zegara. Nazwij pole `loop_phase_ns`, a w `adev.py` wypisz to
  ostrzeżenie. Do prawdziwego ADEV potrzebne są stemple względem zewnętrznego 1PPS.
- `adev.py` bierze za czas numer linii. Dodaj do CSV czas lokalny w ns i numer próbki. Skrypt ma też pomijać linie
  bez `CSV,`, także wtedy, gdy log zaczyna się od innej linii.
- `ppm_unc` zakłada niezależne ramki, a `grid_emit()` oddaje `t0` z prostej przez ostatnie 16 ramek. Reszty są
  skorelowane, więc niepewność wychodzi za mała. Albo podawaj do timekeepera surowe `t0`, albo uwzględnij korelację.

## R5. Patche SI4732 od NeekeetosNee

Źródło: <https://github.com/esp32-si4732/ats-mini/discussions/377>. W repo nie ma tego firmware. Jest tylko ogólny
loader patchy użytkownika (`ssb_patch` i `am_patch` w NVS). Według dyskusji:

- V1 zmniejsza trzaski przy strojeniu. V2 (AM i SSB) dodatkowo poprawia liczenie częstotliwości i BFO względem
  zewnętrznego zegara. V3 (`AE5B`) jest tylko dla AM, więc nie nadaje się do trybu 224 kHz USB.
- Układ taktuje się z wewnętrznego oscylatora korygowanego krokami około 20–30 ppm. Przy 224 kHz to 4,5–6,7 Hz.
  V2 dostraja BFO dokładniej, ale autor pisze, że **nie jest to pętla fazowa** względem zewnętrznego zegara.
- Autor uznaje V2 i V3 za eksperymentalne i zgłasza w nich błędy. Następna wersja ma wyjść ze zwykłego patcha SSB.

Wnioski:

- `SI ppm` nie jest błędem samego kwarcu SI4732. Opisz go jako „błąd częstotliwości odbiornika”.
- Wspólny zegar przez RCLK (dawne Z6) nie daje sam z siebie spójnej fazy. Odłóż go do czasu pomiarów.
- Nie obiecuj „0 PPM” ani 10 ns z samego patcha.

**Do zrobienia:**

1. Format pasuje: wiersze po 8 bajtów `0x15`/`0x16`. SSB V2 ma według dyskusji około 13,3 KB, limit u nas to 16 KB.
   `si4732_patch_validate()` sprawdza tylko opcode, więc przepuści ucięty plik. Sprawdzaj też długości bloków
   i końcowy wiersz `LEN = 0`, tak jak `PatchParser.h` w `esp32-si4732/ats-mini`. Najpierw potwierdź, że obecnie
   zalecany `patch_full.h` spełnia tę regułę.
2. W `PATCH STATUS` i w CSV podawaj CRC-32 patcha, żeby każdy log mówił, na czym powstał.
3. V2 ma własny zestaw sześciu filtrów SSB. Sprawdź, co znaczy u niego `AUDIOBW = 1` i czy przepuszcza 989 Hz.
4. Przygotuj procedurę porównania na radiu: zwykły patch SSB, V1, V2, po 2 h, ta sama antena i BFO. Zapisuj `f_if`,
   skoki `f_if`, `phase_rms`, CNR i odsetek dobrych ramek. Właściciel wykona pomiar. Do tego czasu nie zmieniaj
   domyślnego zalecenia.
5. Plików patchy nadal nie dodawaj do repo. Nie mają formalnej licencji.

## R6. Lokalizacja w kalibracji czasu

Działa w `main`: `LOC`, `LAT`, `LON`, `DELAY`, edycja enkoderem i zapis w NVS. Opóźnienie jest odejmowane od znacznika
ramki. Zostały dwie rzeczy:

- Po zmianie lokalizacji `eczas_app_set_site()` przelicza tylko `d_total`. Punkty z ostatnich 2 h zostają ze starym
  opóźnieniem i mieszają się z nowymi. Przesuń zapisane punkty o różnicę opóźnień i dodaj test.
- Sześcioznakowy lokator to pole około 5,6 × 4,6 km, czyli do około 12 µs błędu w rogu. Napisz w dokumentacji i na
  ekranie, że do zegara nawigacyjnego trzeba podać `LAT`/`LON`, a `LOC` jest przybliżeniem.

## R7. `demod.c`

W [wątku na elektrodzie](https://www.elektroda.pl/rtvforum/topic4189953.html) padł zarzut, że demodulator jest zbyt
złożony jak na to zadanie. Nie wskazano tam konkretnego błędu. Plik ma 3105 linii i kilka nakładających się ścieżek
(MAP, Viterbi, chase, `diff_repair`, bank zboczy), więc pytanie jest zasadne. Nie przepisuj go w ciemno:

1. Dodaj test na prawdziwym nagraniu. `demod_real_wav` jest dziś zawsze pomijany, bo w repo nie ma `.samples`,
   więc CI sprawdza demodulator wyłącznie na sygnale z własnego syntezatora. Poproś właściciela o krótkie nagranie
   audio z IO11, dzienne i nocne, oraz o zgodę na jego publikację (zawiera audycję radiową).
2. Zrób tabelę ablacji: wyłączaj po jednym mechanizmie i podaj odsetek dobrych ramek, fałszywe przyjęcia i błąd `t0`
   dla kilku CNR oraz dla nagrań.
3. Usuń to, co nic nie wnosi. Resztę uzasadnij wynikami w `ESP32/NOTES.md`.
4. Nie kopiuj kodu z innych odbiorników bez licencji.

## R8. Kolejność

1. R1 i R2 w jednym PR-ze z testami, bo dotyczą kodu, który już jest w `main`.
2. R3 i R4 w PR 53, potem merge przy zielonym CI.
3. R6, potem R5 punkty 1–4, na końcu R7.

Z5 (sprzętowe 1PPS) i Z7 (wejście GNSS) wymagają dodatkowych połączeń. Bez nich nie da się potwierdzić jitteru 10 ns.
Nie zaczynaj ich bez zgody właściciela.

## Kryteria odbioru

- Nowe testy dla R1 i R2 najpierw padają na `fff2c89`, potem przechodzą. Nie luzuj istniejących progów.
- CI zielone przed każdym mergem.
- Rozdzielaj: jitter 1PPS, błąd częstotliwości i błąd względem UTC. Sam PCSK-225 nie da 10 ns względem UTC.
- Wszystko, czego nie zmierzono na radiu, oznacz „niesprawdzone na sprzęcie”.
- Nie opisuj urządzenia jako przyrządu do nawigacji, od której zależy bezpieczeństwo.
