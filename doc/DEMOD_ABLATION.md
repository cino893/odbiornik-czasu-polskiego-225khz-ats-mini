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

Na tych dwóch plikach tryb koherentny daje tyle samo ramek OK* co tryb łączony. Tryb różnicowy traci jedną ramkę na `224k_2102.wav`. To nie wystarcza, żeby usunąć zapasowy detektor różnicowy: scenariusz `S2-diff` nadal wymaga 95%, a nagrań IO11 z dnia i z nocy nie ma.

Nie zmierzono osobno: bank ramp 1/10/19 ms, `refine_t0`, drugi przebieg fazy, chase do trzech bitów. Żaden z tych mechanizmów nie został usunięty.

Do pełnej tabeli potrzebne jest krótkie nagranie audio z IO11, dzień i noc, oraz zgoda na publikację. Bez tej zgody nagranie nie trafia do repozytorium.

A, B i C nie były mierzone na sprzęcie przy tej ablacji.
