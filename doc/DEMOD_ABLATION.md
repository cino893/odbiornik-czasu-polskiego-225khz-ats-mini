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

Bank ramp odczytany przy każdej ramce OK* na tych plikach: `224k_2102.wav` 65 razy 19 ms, `224k_1836.wav` 3 razy 19 ms. Ani razu nie wybrano 1 ms ani 10 ms. Bank zostaje, bo scenariusze `S10-ramp1` i `S10-ramp10` nadal wymagają 99% na syntetycznych rampach 1 ms i 10 ms. Dopasowanie długości zbocza na tych samych ramkach OK*: na `224k_2102.wav` `frame_ramp_fit` było od 14,00 ms do 19,00 ms, średnio 18,58 ms, a wartość utrzymana została 19 ms. Na `224k_1836.wav` wszystkie 3 ramki miały 19,00 ms. To pokazuje, że dopasowanie ruszało część ramek. Nie pokazuje, ile ramek OK* zniknęłoby bez `refine_t0`. Nie zmierzono osobno `refine_t0` przez wyłączenie i drugiego przebiegu fazy. Żaden z tych mechanizmów nie został usunięty. Test `demod_mode_ablation` powtarza liczby trybów, gdy publiczne WAV są w `ESP32/.samples`.

Ponowny przegląd LPF na tych samych plikach, tryb łączony, IF 1000 Hz, bez zmiany kodu: 40 Hz daje 65 i 3 ramki OK*. 30 Hz daje 66 i 2, więc spada poniżej progu 3 na `224k_1836.wav`. 50, 60 i 80 Hz zostają na 65 albo 66 oraz 3. Domyślne 40 Hz zostaje, bo wcześniejszy test syntetyczny CNR 15 dB przy 50 Hz schodził z 60/60 do 59/60. To nie jest pomiar na radiu.

Do pełnej tabeli potrzebne jest krótkie nagranie audio z IO11, dzień i noc, oraz zgoda na publikację. Bez tej zgody nagranie nie trafia do repozytorium.

A, B i C nie były mierzone na sprzęcie przy tej ablacji.
