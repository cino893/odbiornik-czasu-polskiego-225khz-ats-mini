# Porównanie patchy SI4732 na radiu stock

Radio zostaje stock, z jednym istniejącym kabelkiem audio. Bez dodatkowych przewodów, lutowania, RCLK, drugiego 1PPS i GNSS.

To jest procedura dla właściciela radia. Ten dokument nie zawiera plików patcha. Patch wgrywa użytkownik z własnego pliku.

## Co porównać

Trzy przebiegi, każdy po 2 godziny, ta sama antena, to samo BFO, to samo miejsce:

1. Stock patch SSB, ten który radio już ma w NVS, albo ponownie wgrany `patch_full.h`.
2. Eksperymentalny patch V1, plik użytkownika.
3. Eksperymentalny patch V2, plik użytkownika.

Nie zmieniaj zalecenia domyślnego na podstawie jednego przebiegu. V1 i V2 są eksperymentalne.

## Przed każdym przebiegiem

1. `PATCH STATUS` i zapisz `bytes` oraz `crc`. Linia `ATS` podaje te same wartości jako `patch_bytes` i `patch_crc`. W trybie `Zegar NTP` są one w `/api/status`. Panel NTP, pigułki Web Monitora i ekran anteny LCD pokazują je obok wgranego slotu. Podgląd LCD na stronie wgrywania też pokazuje ekran anteny: najpierw przykładowy CRC i liczbę bajtów, a po odczycie z radia wartości z telemetrii albo z `PATCH STATUS`, razem z BFO, RSSI, SNR, ADC, nazwą panelu, oknem nasłuchu, zasilaniem USB, stanem SI4732, obrotem, jasnością, językiem LCD, CNR, IF i stan synchronizacji. Tego odczytu z panelu, z Monitora, z LCD i z podglądu nie sprawdzono na radiu.
2. `PATCH AM STATUS` i zapisz CRC oraz liczbę bajtów slotu AM. W trybie `Zegar NTP` są one w `/api/status` jako `am_patch_crc` i `am_patch_bytes`. Do porównania SSB slot AM zostaje pusty, chyba że porównujesz osobno tor AM.
3. Ustaw to samo BFO. Na sprawdzonym wcześniej radiu było `BFO -21` i IF około 989 Hz. Znak BFO nie był sprawdzany ponownie.
4. `LOG ON`.
5. Zapisuj linie `CSV` przez 2 godziny. W każdej linii jest `patch_crc`.

Stock firmware ustawia `AUDIOBW=1`, czyli 2,2 kHz. 989 Hz mieści się w tym ustawieniu stock. `AUDIOBW=4` to filtr 250–750 Hz i odrzuciłby 989 Hz; firmware go nie wybiera. Czy filtr patcha V2 przepuszcza 989 Hz, nie sprawdzono: patcha nie ma w repozytorium i nie było pomiaru na radiu. Publiczna dyskusja nie podaje szerokości sześciu filtrów SSB w V2. Opublikowana lista siedmiu filtrów dotyczy patcha AM V3, nie SSB. Autor napisał później, że demodulacja Weavera w V2 okazała się złym dopasowaniem i że następna wersja wróci do zwykłego patcha SSB.

## Co zapisać osobno

- A, jitter 1PPS: nie da się zmierzyć samym kabelkiem audio. Bez osobnego pomiaru 1PPS wynik zostaje niezmierzony.
- B, błąd częstotliwości: `ppm` to zegar próbkowania ESP32, `si` to błąd odbiornika liczony z IF. To nie jest sam kwarc SI4732. Niepewność `si` nie była mierzona.
- C, bezwzględny błąd UTC: samo PCSK-225 tego nie daje. Nie zapisuj 10 ns ani 0 PPM bez pomiaru.

Odrzuć przebieg, jeśli `PATCH STATUS` pokaże inny CRC niż na początku, albo jeśli antena, BFO albo miejsce się zmieniły.

## Czego ta procedura nie obiecuje

Patch nie jest pętlą fazy do zewnętrznego zegara. Porównanie 2 godzin może pokazać różnicę odbioru. Nie jest pomiarem nawigacyjnym i nie było wykonane na sprzęcie przy pisaniu tej procedury.
