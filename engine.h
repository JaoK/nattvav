// Nattväv - spelregler, utan beroende till Windows så att de kan testas fristående.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

struct State {
    uint8_t n[10], col[10][104], up[104];
    uint8_t stock[50], stockN, suits, done, doneSuit[8];
    int32_t moves;
};
struct Stats { uint32_t played, won, bestMoves, bestMs; };
struct SaveData {
    uint32_t magic, seed, elapsedMs, flags; // flags: 1 = räknad som spelad, 2 = vunnen
    State cur, start;
    Stats stats[3];
};
static const uint32_t SAVE_MAGIC = 0x3156564E;
struct Move { int from, idx, to, score; };

inline int rankOf(int id) { return id % 13; } // 0 = ess, 12 = kung
inline int suitOf(const State& s, int id) { return (id / 13) % s.suits; }

inline uint32_t rnd(uint64_t& x) {
    x += 0x9E3779B97F4A7C15ull; uint64_t z = x;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((z ^ (z >> 31)) >> 32);
}
inline void newGame(State& s, uint32_t seed, int suits) {
    memset(&s, 0, sizeof s);
    s.suits = (uint8_t)suits;
    uint8_t d[104]; for (int i = 0; i < 104; i++) d[i] = (uint8_t)i;
    uint64_t r = seed;
    for (int i = 103; i > 0; i--) std::swap(d[i], d[rnd(r) % (i + 1)]);
    for (int i = 0; i < 54; i++) { int c = i % 10; s.col[c][s.n[c]++] = d[i]; }
    for (int c = 0; c < 10; c++) s.up[s.col[c][s.n[c] - 1]] = 1;
    memcpy(s.stock, d + 54, 50); s.stockN = 50;
}
// Första index i den sammanhängande följd i samma färg som ligger sist i kolumnen.
inline int runStart(const State& s, int c) {
    int i = s.n[c] - 1;
    while (i > 0) {
        int a = s.col[c][i - 1], b = s.col[c][i];
        if (!s.up[a] || rankOf(a) != rankOf(b) + 1 || suitOf(s, a) != suitOf(s, b)) break;
        i--;
    }
    return i;
}
inline bool canPick(const State& s, int c, int i) { return s.n[c] && i >= runStart(s, c) && i < s.n[c]; }
inline bool canMove(const State& s, int c, int i, int to) {
    if (c == to || !canPick(s, c, i)) return false;
    return !s.n[to] || rankOf(s.col[to][s.n[to] - 1]) == rankOf(s.col[c][i]) + 1;
}
inline void reveal(State& s, int c) { if (s.n[c]) s.up[s.col[c][s.n[c] - 1]] = 1; }
inline void collect(State& s, int c) {
    if (s.n[c] < 13) return;
    int r = runStart(s, c), top = s.col[c][s.n[c] - 1];
    if (rankOf(top) != 0 || s.n[c] - r != 13) return;
    s.doneSuit[s.done++] = (uint8_t)suitOf(s, top);
    s.n[c] -= 13; reveal(s, c);
}
inline bool doMove(State& s, int c, int i, int to) {
    if (!canMove(s, c, i, to)) return false;
    int k = s.n[c] - i;
    memcpy(s.col[to] + s.n[to], s.col[c] + i, k);
    s.n[to] += k; s.n[c] -= k; s.moves++;
    reveal(s, c); collect(s, to);
    return true;
}
inline bool hasEmpty(const State& s) { for (int c = 0; c < 10; c++) if (!s.n[c]) return true; return false; }
inline bool doDeal(State& s) {
    if (!s.stockN || hasEmpty(s)) return false;
    for (int c = 0; c < 10; c++) { int id = s.stock[--s.stockN]; s.up[id] = 1; s.col[c][s.n[c]++] = id; }
    s.moves++;
    for (int c = 0; c < 10; c++) collect(s, c);
    return true;
}
// Meningsfulla drag, bäst först.
inline std::vector<Move> hints(const State& s) {
    std::vector<Move> v;
    for (int c = 0; c < 10; c++) if (s.n[c]) {
        int r = runStart(s, c), n = s.n[c];
        bool hidden = r > 0 && !s.up[s.col[c][r - 1]];
        for (int i = r; i < n; i++) for (int t = 0; t < 10; t++) if (canMove(s, c, i, t)) {
            int sc = 0, id = s.col[c][i];
            if (!s.n[t]) { if (i == r && r > 0) sc = hidden ? 15 : 10; }
            else if (suitOf(s, s.col[t][s.n[t] - 1]) == suitOf(s, id)) {
                int len = s.n[t] - runStart(s, t) + n - i;
                if (i == r) sc = 60 + len + (hidden ? 10 : 0);
                else if (len > n - r) sc = 50 + len;
            } else if (i == r) {
                if (r == 0) sc = 40;
                else if (hidden) sc = 30;
                else if (rankOf(s.col[c][r - 1]) != rankOf(id) + 1) sc = 20;
            }
            if (sc) v.push_back({c, i, t, sc});
        }
    }
    std::stable_sort(v.begin(), v.end(), [](const Move& a, const Move& b) { return a.score > b.score; });
    return v;
}
inline bool anyMove(const State& s) {
    for (int c = 0; c < 10; c++) if (s.n[c]) for (int i = runStart(s, c); i < s.n[c]; i++)
        for (int t = 0; t < 10; t++) if (canMove(s, c, i, t)) return true;
    return false;
}
// Kontrollerar en position (används även mot skadade sparfiler).
inline bool valid(const State& s) {
    if (s.suits != 1 && s.suits != 2 && s.suits != 4) return false;
    if (s.stockN > 50 || s.stockN % 10 || s.done > 8 || s.moves < 0) return false;
    bool seen[104] = {}; int cnt = 0;
    auto add = [&](int id) { if (id > 103 || seen[id]) return false; seen[id] = true; cnt++; return true; };
    for (int c = 0; c < 10; c++) {
        if (s.n[c] > 104) return false;
        for (int i = 0; i < s.n[c]; i++) if (!add(s.col[c][i])) return false;
        if (s.n[c] && !s.up[s.col[c][s.n[c] - 1]]) return false;
    }
    for (int i = 0; i < s.stockN; i++) if (!add(s.stock[i])) return false;
    for (int i = 0; i < s.done; i++) if (s.doneSuit[i] >= s.suits) return false;
    return cnt + 13 * s.done == 104;
}
