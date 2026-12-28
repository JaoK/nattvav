# Nattväv

En spindelpatiens för Windows med eget utseende. En, två eller fyra färger, obegränsat ångra, tips, statistik och automatisk sparning.

Gjord för att vara lätt att se och använda: spelet öppnas maximerat, har stora knappar och kort, och ett kort som släpps på fel ställe åker alltid tillbaka.

Till skillnad från de klassiska reglerna får nya kort delas ut även när en kolumn är tom.

## Spela

Ladda ned `Nattvav.exe` och dubbelklicka. Ingen installation behövs (64-bitars Windows 10 eller 11).
Filen är osignerad, så Windows kan varna: välj "Mer information" och sedan "Kör ändå".

Sparat spel, statistik och inställningar ligger i `%APPDATA%\Nattvav`.

## Inställningar

Sparas tills de ändras.

- **Highlight:** visar i gult var kortet landar när man drar det. Av, endast kort eller hela kolumnen.
- **Automatiska tips:** visar ett tips när inget drag har gjorts på 10, 20 eller 30 sekunder. Kan stängas av.
- **Varning före nya kort:** finns det drag kvar visas det i rött på högen, och man klickar en gång till för att dela ut.
- **Musens känslighet:** låg är datorns egen inställning, mellan ger 15 % och hög 30 % längre rörelse. Gäller bara i spelet.
- **Fäst musen vid kort:** musen går från kort till kort i en kolumn.
- **Blå ram:** visar vilka kort som följer med när man tar tag där musen är.
- **Högen med nya kort:** uppe eller nere till höger.

## Lägga in statistik från ett tidigare spel

Kopiera en text som den här med egna siffror, öppna Hjälp och sedan Statistik, tryck Ctrl+V och svara ja. Nya spel räknas vidare ovanpå. Klistrar man in igen ersätts de inlagda siffrorna.

```text
Nivå: 1 färg
Spelade spel: 100
Vunna spel: 60
Poängrekord: 1000
Genomsnittlig poäng: 500
Rekordtid: 9:30
Genomsnittlig tid: 14:00
Totalt antal högar: 550
```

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
