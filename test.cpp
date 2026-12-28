// Regeltest: g++ -O2 test.cpp -o test && ./test [sparfil-nära-vinst]
#include "engine.h"
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#define CHECK(x) do { if (!(x)) { printf("FEL rad %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static State blank(int suits) { State s; memset(&s, 0, sizeof s); s.suits = suits; return s; }
static void put(State& s, int c, int id) { s.col[c][s.n[c]++] = id; s.up[id] = 1; }
static std::string key(const State& s) {
    std::string k; for (int c = 0; c < 10; c++) { k += (char)200; for (int i = 0; i < s.n[c]; i++) k += (char)(rankOf(s.col[c][i]) + 13 * suitOf(s, s.col[c][i])); }
    return k + (char)s.stockN;
}
int main(int argc, char** argv) {
    State s; newGame(s, 1, 4); CHECK(valid(s));
    for (int c = 0; c < 10; c++) { CHECK(s.n[c] == (c < 4 ? 6 : 5)); for (int i = 0; i < s.n[c]; i++) CHECK(s.up[s.col[c][i]] == (i == s.n[c] - 1)); }
    int cnt[4][13] = {}; for (int i = 0; i < 104; i++) cnt[suitOf(s, i)][rankOf(i)]++;
    for (auto& a : cnt) for (int x : a) CHECK(x == 2);
    // blandad färg får läggas på men inte lyftas som följd
    s = blank(4); put(s, 0, 6); put(s, 1, 13 + 5); put(s, 2, 7);
    CHECK(doMove(s, 1, 0, 0)); CHECK(!canPick(s, 0, 0)); CHECK(canPick(s, 0, 1)); CHECK(!canMove(s, 0, 0, 2));
    CHECK(!canMove(s, 2, 0, 0)); CHECK(canMove(s, 2, 0, 5));
    // full följd plockas bort och kortet under vänds
    s = blank(4); put(s, 0, 20); s.up[20] = 0; for (int r = 12; r > 0; r--) put(s, 0, r); put(s, 1, 0);
    CHECK(doMove(s, 1, 0, 0)); CHECK(s.done == 1 && s.n[0] == 1 && s.up[20]);
    // utdelning är tillåten även med tom kolumn
    newGame(s, 3, 1); s.n[4] = 0; CHECK(doDeal(s) && s.n[4] == 1 && s.stockN == 40);

    bool saved = false;
    for (int suits : {1, 2, 4}) {
        int wins = 0; long steps = 0;
        for (int seed = 0; seed < 1500; seed++) {
            newGame(s, seed, suits); std::set<std::string> seen; State prev = s;
            for (;;) {
                seen.insert(key(s)); CHECK(valid(s)); steps++;
                if (s.done == 8) { wins++; break; }
                bool ok = false; prev = s;
                for (auto& m : hints(s)) { State t = s; CHECK(doMove(t, m.from, m.idx, m.to)); if (!seen.count(key(t))) { s = t; ok = true; break; } }
                if (ok) continue;
                for (int e = 0; e < 10 && s.stockN && seed % 2; e++) if (!s.n[e]) // fyll tomma kolumner före utdelning
                    for (int c = 0; c < 10; c++) if (s.n[c] > 1) { doMove(s, c, s.n[c] - 1, e); break; }
                if (!doDeal(s)) break;
            }
            if (s.done == 8 && !saved && argc > 1) {
                SaveData d; memset(&d, 0, sizeof d); d.magic = SAVE_MAGIC; d.seed = seed; d.elapsedMs = 754000; d.flags = 1;
                d.cur = prev; newGame(d.start, seed, suits); d.stats[0].played = 1;
                FILE* f = fopen(argv[1], "wb"); fwrite(&d, sizeof d, 1, f); fclose(f); saved = true;
                Move m = hints(prev)[0]; printf("sista draget: kolumn %d index %d -> %d\n", m.from, m.idx, m.to);
            }
        }
        printf("%d farg(er): %d/1500 vunna av testroboten, %ld lagen kontrollerade\n", suits, wins, steps);
        if (suits == 1) CHECK(wins > 0);
    }
    puts("ALLA TESTER OK");
}
