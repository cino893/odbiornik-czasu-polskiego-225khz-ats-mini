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

Nie zmierzono osobno: bank ramp 1/10/19 ms, `refine_t0` i drugi przebieg fazy. Żaden z tych mechanizmów nie został usunięty. Test `demod_mode_ablation` powtarza te liczby, gdy publiczne WAV są w `ESP32/.samples`.

Ponowny przegląd LPF na tych samych plikach, tryb łączony, IF 1000 Hz, bez zmiany kodu: 40 Hz daje 65 i 3 ramki OK*. 30 Hz daje 66 i 2, więc spada poniżej progu 3 na `224k_1836.wav`. 50, 60 i 80 Hz zostają na 65 albo 66 oraz 3. Domyślne 40 Hz zostaje, bo wcześniejszy test syntetyczny CNR 15 dB przy 50 Hz schodził z 60/60 do 59/60. To nie jest pomiar na radiu.

Do pełnej tabeli potrzebne jest krótkie nagranie audio z IO11, dzień i noc, oraz zgoda na publikację. Bez tej zgody nagranie nie trafia do repozytorium.

A, B i C nie były mierzone na sprzęcie przy tej ablacji.
