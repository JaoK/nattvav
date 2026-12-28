# Nattväv

En spindelpatiens för Windows med eget utseende. En, två eller fyra färger, obegränsat ångra, tips, statistik och automatisk sparning.

Gjord för att vara lätt att se och använda: spelet öppnas maximerat, har stora knappar och kort, och ett kort som släpps på fel ställe åker alltid tillbaka.

Till skillnad från de klassiska reglerna får nya kort delas ut även när en kolumn är tom.

## Spela

Ladda ned `Nattvav.exe` och dubbelklicka. Ingen installation behövs (64-bitars Windows 10 eller 11).
Filen är osignerad, så Windows kan varna: välj "Mer information" och sedan "Kör ändå".

Sparat spel, statistik och inställningar ligger i `%APPDATA%\Nattvav`.

## Inställningar

Alla är på från början och sparas tills de ändras.

- **Highlight:** kolumnen under kortet lyser när man drar, gult om kortet får ligga där och annars grått.
- **Automatiska tips:** visar ett tips när inget drag har gjorts på 30 sekunder.
- **Varning före nya kort:** frågar först om det finns drag kvar eller tomma kolumner.

| Tangent | Gör |
| --- | --- |
| Ctrl+Z | Ångra |
| T | Tips |
| D | Dela ut |
| N | Nytt spel |
| F1 | Hjälp |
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
