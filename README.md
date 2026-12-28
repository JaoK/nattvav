# Nattväv

En spindelpatiens för Windows med eget utseende. En, två eller fyra färger, obegränsat ångra, tips, statistik och automatisk sparning.

## Spela

Ladda ned `Nattvav.exe` och dubbelklicka. Ingen installation behövs (64-bitars Windows 10 eller 11).
Filen är osignerad, så Windows kan varna: välj "Mer information" och sedan "Kör ändå".

Sparat spel och statistik ligger i `%APPDATA%\Nattvav`.

| Tangent | Gör |
| --- | --- |
| Ctrl+Z | Ångra |
| T | Tips |
| D | Dela ut |
| N | Nytt spel |
| F1 | Regler |
| F11 | Helskärm |

## Bygga

Kräver mingw-w64 (Ubuntu: `apt install g++-mingw-w64-x86-64`).

```sh
sh build.sh
```

Regeltester:

```sh
g++ -O2 test.cpp -o test && ./test
```

`engine.h` innehåller reglerna, `main.cpp` fönster, grafik och inmatning.
