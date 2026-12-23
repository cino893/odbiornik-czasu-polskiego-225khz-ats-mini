# Ablacja demodulatora

`demod.c` nie był przepisywany. Poniższe liczby pochodzą z dwóch publicznych nagrań `224k_2102.wav` i `224k_1836.wav`, pobranych przez `ESP32/tools/fetch_samples.sh`. To nie są nagrania IO11 z tego radia, ani dzień i noc.

Tryb dekodera był przełączany bez zmiany kodu demodulatora.

| Nagranie | Tryb | OK* | obce | nieudane |
| --- | --- | ---: | ---: | ---: |
| `224k_2102.wav` | oba | 65 | 146 | 0 |
| `224k_2102.wav` | tylko koherentny | 65 | 146 | 0 |
| `224k_2102.wav` | tylko różnicowy | 64 | 129 | 1 |
| `224k_1836.wav` | oba | 3 | 35 | 0 |
| `224k_1836.wav` | tylko koherentny | 3 | 34 | 0 |
| `224k_1836.wav` | tylko różnicowy | 3 | 35 | 0 |

W trybie łączonym na `224k_2102.wav` 2 ramki OK* miały poprawkę chase, a żadna nie miała slipu. W trybie różnicowym 11 ramek OK* miało slip. Na `224k_1836.wav` tryb łączony nie użył ani chase, ani slipu.

Na tych dwóch plikach tryb koherentny daje tyle samo ramek OK* co tryb łączony. Tryb różnicowy traci jedną ramkę na `224k_2102.wav`. To nie wystarcza, żeby usunąć zapasowy detektor różnicowy: scenariusz `S2-diff` nadal wymaga 95%, a nagrań IO11 z dnia i z nocy nie ma. Chase też zostaje, bo na `224k_2102.wav` uratował 2 ramki.

Bank ramp odczytany przy każdej ramce OK* na tych plikach: `224k_2102.wav` 65 razy 19 ms, `224k_1836.wav` 3 razy 19 ms. Ani razu nie wybrano 1 ms ani 10 ms. Szybki selftest S10 liczy tylko ramki i przeszedł także przy banku ustawionym na stałe 19 ms. Bank zostaje, bo `demod_ramp` wymaga błędu t0 najwyżej 0,2 ms, a bez banku rampy 5, 8 i 10 ms tego progu nie trzymają. Dopasowanie długości zbocza na tych samych ramkach OK*: na `224k_2102.wav` `frame_ramp_fit` było od 14,00 ms do 19,00 ms, średnio 18,58 ms, a wartość utrzymana została 19 ms. Na `224k_1836.wav` wszystkie 3 ramki miały 19,00 ms.

Wyłączenie po jednym mechanizmie, na kopii roboczej, bez zapisu tej kopii do repozytorium. Nagrania publiczne, nie IO11. Szybki selftest i `demod_ramp` to testy syntetyczne.

| Wyłączone | `224k_2102` OK* | `224k_1836` OK* | najgorsze odchylenie siatki | szybki selftest | `demod_ramp` |
| --- | ---: | ---: | --- | --- | --- |
| nic | 65 | 3 | 0,0140 s i 0,0112 s | 25/25 | 40/40 |
| drugi przebieg fazy | 65 | 3 | 0,0148 s i 0,0112 s | 21/25: S2-coh 15/20, S3-coh 20/60, S3-10dB 0/60, S4 189/200 | nie uruchamiany |
| `refine_t0` | 65 | 3 | 0,0150 s i 0,0111 s | 23/25: S11-20dB PPS max 2,12 ms przy progu 1,0 ms, S12 bez FIX po 24 h | nie uruchamiany |
| bank ramp, zawsze 19 ms | 65 | 3 | 0,0140 s i 0,0112 s | 25/25, bo S10 liczy ramki, nie błąd 0,2 ms | 34/40: rampa 5 ms 0/28 i max 0,774 ms, 8 ms 22/28 i max 0,321 ms, 10 ms 0/28 i max 0,770 ms |
| chase | 64 | 3 | 0,0148 s i 0,0112 s | 21/25: S2-coh 17/20, S3-coh 30/60, S3-10dB 4/60, S4 193/200 | nie uruchamiany |
| slip różnicowy | 65 | 3 | 0,0140 s i 0,0112 s | 25/25, S2-diff 58/60 zamiast 59/60 | nie uruchamiany |

Żaden z tych mechanizmów nie został usunięty. Drugi przebieg fazy, `refine_t0`, bank ramp i chase psują istniejące progi. Slip różnicowy uratował jedną ramkę na S2-diff i jedną na różnicowym CNR 15 dB (47/60 zamiast 48/60); próg 95% nadal przechodzi, ale nagrań IO11 z dnia i z nocy nie ma. Fałszywe przyjęcia na wypisanych wierszach S3-false zostały 0. To nie jest pomiar na radiu. Test `demod_mode_ablation` powtarza liczby trybów, gdy publiczne WAV są w `ESP32/.samples`.

Ponowny przegląd LPF na tych samych plikach, tryb łączony, IF 1000 Hz, bez zmiany kodu: 40 Hz daje 65 i 3 ramki OK*. 30 Hz daje 66 i 2, więc spada poniżej progu 3 na `224k_1836.wav`. 50, 60 i 80 Hz zostają na 65 albo 66 oraz 3. Domyślne 40 Hz zostaje, bo wcześniejszy test syntetyczny CNR 15 dB przy 50 Hz schodził z 60/60 do 59/60. To nie jest pomiar na radiu.

Do pełnej tabeli potrzebne jest krótkie nagranie audio z IO11, dzień i noc, oraz zgoda na publikację. Bez tej zgody nagranie nie trafia do repozytorium.

A, B i C nie były mierzone na sprzęcie przy tej ablacji.
