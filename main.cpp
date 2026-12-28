// Nattväv - en spindelpatiens för Windows. Win32 + GDI+, inga externa beroenden.
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <string>
#include <cmath>
#include <cstdio>
#include "engine.h"
using namespace Gdiplus;
using std::string; using std::wstring; using std::vector;

enum { C_NEW = 1, C_RESTART, C_UNDO, C_HINT, C_STATS, C_HELP, C_CLOSE, C_DEAL, C_S1, C_S2, C_S4, C_SET, C_T0, C_T1, C_T2, C_T3, C_T4, C_T5, C_T6, C_O0, C_O1, C_O2, C_O3, C_L0, C_L1, C_L2, C_IMPORT };
enum { O_NONE, O_NEW, O_STATS, O_HELP, O_WIN, O_SET, O_IMPORT };
struct Btn { RectF r; wstring t; int cmd; bool on, primary; };

static HWND W; static int CW = 1, CH = 1; static float UI = 1; // UI = skala för text och knappar
static SaveData G; static vector<State> hist;
static int overlay = O_NONE, hover = 0, pressed = 0;
static vector<Btn> bar, dlg;
static wstring toast; static ULONGLONG toastEnd;
static vector<Move> hintList; static size_t hintPos; static Move hintNow; static ULONGLONG hintEnd; static bool hintDeal;
static ULONGLONG clockFrom; static bool active = true, newBest = false;

static float cw, ch, gap, left_, top_, railX, barH, botH;
static float fx[104], fy[104], tx[104], ty[104]; static ULONGLONG t0[104]; static int dur[104];
static int snapC = -1, snapI, snapY; static float snapAcc; static bool mouseIn;
static bool dragging = false, dragMoved; static int dCol, dIdx; static POINT dStart, mouse; static float dox, doy;

static Bitmap *face[4][13], *backB, *bgB, *frameB;
static const Color INK(255, 30, 33, 52), CREAM(255, 247, 241, 227), GOLD(255, 232, 171, 66), MUTED(255, 171, 176, 201);
static const Color SUIT[4] = { Color(255, 36, 42, 78), Color(255, 196, 44, 58), Color(255, 22, 116, 92), Color(255, 199, 98, 14) };
static const wchar_t* RANK[13] = { L"E", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"10", L"Kn", L"D", L"K" };

// Inställningar, sparas i en egen fil och gäller tills de ändras
enum { S_HIGHLIGHT, S_AUTOTIP, S_WARN, S_MOUSE, S_PILE, S_SNAP, S_FRAME };
static int opt[7] = { 2, 30, 1, 0, 0, 0, 1 }; // highlight: 0 av, 1 endast kort, 2 kolumn. tips: sekunder, 0 av. varning: 0/1. mus: 0 låg, 1 mellan, 2 hög. nya kort: 0 uppe, 1 nere. fäst: 0/1. blå ram: 0/1
static int dropOpen = -1; // vilken inställnings lista som är utfälld
static vector<Btn> dropList;
static ULONGLONG idleFrom; // senaste drag, för automatiska tips
static ULONGLONG armedEnd; // så länge väntar högen på ett andra klick, när det finns drag kvar

// Utökad statistik i egen fil: siffror inlagda från ett tidigare spel, och summor för avslutade spel här
struct OldStats { uint32_t played, won, bestScore, avgScore, bestMs, avgMs, suites; };
struct SumStats { uint32_t games, suites; uint64_t ms; };
static struct { uint32_t magic, pad; OldStats old[3]; SumStats sum[3]; } X = { 0x3258564E, 0, {}, {} };
static OldStats paste; static int pasteLvl, statLvl;

static ULONGLONG now() { return GetTickCount64(); }
static void dirty() { InvalidateRect(W, nullptr, FALSE); }
static uint32_t elapsed() { return G.elapsedMs + (clockFrom ? (uint32_t)(now() - clockFrom) : 0); }
static void clockStop() { G.elapsedMs = elapsed(); clockFrom = 0; }
static void clockRun() { if (!clockFrom && active && overlay == O_NONE && (G.flags & 1) && !(G.flags & 2)) clockFrom = now(); }
static int sIdx() { return G.cur.suits == 4 ? 2 : G.cur.suits - 1; }

// ---------- sparfil ----------
static wstring savePath(bool make, const wchar_t* file = L"spel.dat") {
    wchar_t p[MAX_PATH]; if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, p))) return L"";
    wstring d = wstring(p) + L"\\Nattvav"; if (make) CreateDirectoryW(d.c_str(), nullptr);
    return d + L"\\" + file;
}
static void save() {
    wstring p = savePath(true); if (p.empty()) return;
    SaveData d = G; d.elapsedMs = elapsed(); wstring t = p + L".tmp"; DWORD w = 0;
    HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    BOOL ok = WriteFile(h, &d, sizeof d, &w, nullptr); CloseHandle(h);
    if (ok && w == sizeof d) MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
}
static bool load() {
    HANDLE h = CreateFileW(savePath(false).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    SaveData d; DWORD r = 0; BOOL ok = ReadFile(h, &d, sizeof d, &r, nullptr); CloseHandle(h);
    if (!ok || r != sizeof d || d.magic != SAVE_MAGIC || !valid(d.cur) || !valid(d.start) || d.cur.suits != d.start.suits) return false;
    G = d; return true;
}

static void saveStats() {
    wstring p = savePath(true, L"statistik.dat"), t = p + L".tmp"; DWORD w = 0;
    HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    BOOL ok = WriteFile(h, &X, sizeof X, &w, nullptr); CloseHandle(h);
    if (ok && w == sizeof X) MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
}
static void loadStats() {
    HANDLE h = CreateFileW(savePath(false, L"statistik.dat").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    auto d = X; DWORD n = 0; BOOL ok = ReadFile(h, &d, sizeof d, &n, nullptr); CloseHandle(h);
    if (ok && n == sizeof d && d.magic == X.magic) X = d;
}
static void gameEnded() { SumStats& a = X.sum[sIdx()]; a.games++; a.suites += G.cur.done; a.ms += elapsed(); saveStats(); }
// Läser statistik från ett tidigare spel ur urklipp, en uppgift per rad: "Spelade spel: 120"
static bool readPaste() {
    if (!OpenClipboard(W)) return false;
    wstring t; if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (const wchar_t* p = (const wchar_t*)GlobalLock(h)) { t.assign(p, std::min<size_t>(wcslen(p), 4000)); GlobalUnlock(h); }
    CloseClipboard(); paste = {}; pasteLvl = -1;
    for (size_t a = 0; a < t.size();) {
        size_t e = t.find(L'\n', a); if (e == wstring::npos) e = t.size();
        wstring l = t.substr(a, e - a); a = e + 1; size_t c = l.find(L':'); if (c == wstring::npos) continue;
        wstring k = l.substr(0, c); uint64_t n = 0, part = 0; bool colon = false;
        for (size_t i = c + 1; i < l.size(); i++) { if (l[i] >= L'0' && l[i] <= L'9') part = std::min<uint64_t>(part * 10 + (l[i] - L'0'), 1000000000); else if (l[i] == L':') { n = (n + part) * 60; part = 0; colon = true; } }
        n = std::min<uint64_t>(n + part, 1000000000); uint32_t v = (uint32_t)n, ms = colon && n < 1000000 ? v * 1000 : 0;
        auto has = [&](const wchar_t* w) { return k.find(w) != wstring::npos; };
        if (has(L"Niv")) pasteLvl = n == 1 ? 0 : n == 2 ? 1 : n == 4 ? 2 : -1;
        else if (has(L"Spelade")) paste.played = v; else if (has(L"Vunna")) paste.won = v;
        else if (has(L"ngrekord")) paste.bestScore = v; else if (has(L"nittlig po")) paste.avgScore = v;
        else if (has(L"Rekordtid")) paste.bestMs = ms; else if (has(L"nittlig tid")) paste.avgMs = ms;
        else if (has(L"Totalt")) paste.suites = v;
    }
    return pasteLvl >= 0 && paste.played && paste.won <= paste.played;
}
static void saveOpts() {
    static const char* H[3] = { "av", "kort", "kolumn" };
    string t = string("highlight=") + H[opt[S_HIGHLIGHT]] + "\r\nautotips=" + (opt[S_AUTOTIP] ? std::to_string(opt[S_AUTOTIP]) : "av") + "\r\nvarning=" + (opt[S_WARN] ? "1" : "0") + "\r\nmus=" + (opt[S_MOUSE] == 2 ? "hog" : opt[S_MOUSE] ? "mellan" : "lag") + "\r\nnyakort=" + (opt[S_PILE] ? "nere" : "uppe") + "\r\nfast=" + (opt[S_SNAP] ? "1" : "0") + "\r\nram=" + (opt[S_FRAME] ? "1" : "0") + "\r\n";
    HANDLE h = CreateFileW(savePath(true, L"installningar.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD w;
    if (h == INVALID_HANDLE_VALUE) return;
    WriteFile(h, t.data(), (DWORD)t.size(), &w, nullptr); CloseHandle(h);
}
static void loadOpts() {
    HANDLE h = CreateFileW(savePath(false, L"installningar.txt").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    char b[256]; DWORD n = 0; if (!ReadFile(h, b, sizeof b, &n, nullptr)) n = 0;
    CloseHandle(h); string t(b, n);
    auto val = [&](const char* k) { size_t p = t.find(string(k) + "="); if (p == string::npos) return string(); p += strlen(k) + 1; return t.substr(p, t.find_first_of("\r\n", p) - p); };
    string v = val("highlight"); if (v == "av" || v == "0") opt[S_HIGHLIGHT] = 0; else if (v == "kort") opt[S_HIGHLIGHT] = 1; // "1" från version 1.3 = kolumn
    v = val("autotips"); if (v == "av" || v == "0") opt[S_AUTOTIP] = 0; else if (v == "10") opt[S_AUTOTIP] = 10; else if (v == "20") opt[S_AUTOTIP] = 20;
    if (val("varning") == "0") opt[S_WARN] = 0;
    v = val("mus"); if (v == "mellan") opt[S_MOUSE] = 1; else if (v == "hog") opt[S_MOUSE] = 2;
    if (val("nyakort") == "nere") opt[S_PILE] = 1;
    if (val("fast") == "1") opt[S_SNAP] = 1;
    if (val("ram") == "0") opt[S_FRAME] = 0;
}

// ---------- grafik ----------
static void roundRect(GraphicsPath& p, RectF r, float d) {
    d = std::min(d, std::min(r.Width, r.Height));
    p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90); p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}
static void fillRR(Graphics& g, RectF r, float d, Color c) { GraphicsPath p; roundRect(p, r, d); SolidBrush b(c); g.FillPath(&b, &p); }
static void lineRR(Graphics& g, RectF r, float d, Color c, float w) { GraphicsPath p; roundRect(p, r, d); Pen n(c, w); g.DrawPath(&n, &p); }
static void text(Graphics& g, const wstring& s, RectF r, float px, Color c, int style = FontStyleRegular,
                 StringAlignment h = StringAlignmentNear, StringAlignment v = StringAlignmentCenter, const wchar_t* fam = L"Segoe UI") {
    FontFamily ff(fam); FontFamily alt(L"Tahoma");
    Font f(ff.IsAvailable() ? &ff : alt.IsAvailable() ? &alt : FontFamily::GenericSansSerif(), px, style, UnitPixel);
    StringFormat sf(StringFormat::GenericTypographic()); sf.SetFormatFlags(StringFormatFlagsNoClip); sf.SetAlignment(h); sf.SetLineAlignment(v);
    SolidBrush b(c); g.DrawString(s.c_str(), -1, &f, r, &sf, &b);
}
static void suitShape(Graphics& g, int s, float x, float y, float r, Color c) { // mittpunkt och halv storlek
    GraphicsPath p(FillModeWinding);
    auto drop = [&](float k, float cy, float q) {
        PointF a[] = { {x, cy + k*q}, {x - q*.35f, cy + k*q*.5f}, {x - q, cy + k*q*.2f}, {x - q, cy - k*q*.35f},
            {x - q, cy - k*q*1.0f}, {x - q*.2f, cy - k*q*1.05f}, {x, cy - k*q*.42f},
            {x + q*.2f, cy - k*q*1.05f}, {x + q, cy - k*q*1.0f}, {x + q, cy - k*q*.35f},
            {x + q, cy + k*q*.2f}, {x + q*.35f, cy + k*q*.5f}, {x, cy + k*q} };
        p.StartFigure(); p.AddBeziers(a, 13); p.CloseFigure();
    };
    auto stem = [&] { PointF t[] = { {x, y + r*.1f}, {x + r*.38f, y + r}, {x - r*.38f, y + r} }; p.StartFigure(); p.AddPolygon(t, 3); };
    if (s == 1) drop(1, y, r);
    else if (s == 0) { drop(-1, y - r * .1f, r * .88f); stem(); }
    else if (s == 2) { float q = r * .47f;
        p.AddEllipse(x - q, y - r, 2*q, 2*q); p.AddEllipse(x - r, y - r*.2f, 2*q, 2*q); p.AddEllipse(x + r - 2*q, y - r*.2f, 2*q, 2*q);
        p.AddEllipse(x - q*.5f, y - q*.5f, q, q); stem(); }
    else { PointF d[] = { {x, y - r}, {x + r*.74f, y}, {x, y + r}, {x - r*.74f, y} }; p.AddPolygon(d, 4); }
    SolidBrush b(c); g.FillPath(&b, &p);
}
static void quality(Graphics& g) { g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); }
static Bitmap* newCard() { return new Bitmap((int)cw, (int)ch, PixelFormat32bppPARGB); }
// Vävmönster: omväxlande vågräta och lodräta trådar
static void weave(Graphics& g, RectF r, float q, Color a, Color b) {
    SolidBrush x(a), y(b); int nx = (int)std::ceil(r.Width / q), ny = (int)std::ceil(r.Height / q);
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        float px = r.X + i * q, py = r.Y + j * q; bool h = (i + j) & 1;
        for (int k = 0; k < 3; k++) { float o = q * (.12f + k * .29f);
            if (h) g.FillRectangle(&x, px, py + o, q, q * .18f); else g.FillRectangle(&y, px + o, py, q * .18f, q); }
    }
}
// Antal symboler som på vanliga kort. x: -1, 0, 1 och y: 0 till 1
static void pips(Graphics& g, int s, int n, float w, float h) {
    float r = w * (n <= 3 ? .135f : n <= 6 ? .115f : .092f), y0 = h * .345f + r, y1 = h * .945f - r;
    auto P = [&](int x, float y) { suitShape(g, s, w * (.5f + x * .25f), y0 + (y1 - y0) * y, r, SUIT[s]); };
    auto two = [&](float y) { P(-1, y); P(1, y); };
    if (n == 2 || n == 3) { P(0, 0); P(0, 1); }
    if (n >= 4) { two(0); two(1); }
    if (n == 6 || n == 7 || n == 8) two(.5f);
    if (n >= 9) { two(1 / 3.f); two(2 / 3.f); }
    if (n == 3 || n == 5 || n == 9) P(0, .5f);
    if (n == 7 || n == 8) P(0, .25f);
    if (n == 8) P(0, .75f);
    if (n == 10) { P(0, 1 / 6.f); P(0, 5 / 6.f); }
}
// Egna porträtt: 0 = knekt med fjäderhatt, 1 = dam med långt hår, 2 = kung med krona och skägg
static void portrait(Graphics& g, int who, int s, float w, float h) {
    RectF p(w * .10f, h * .335f, w * .80f, h * .615f); GraphicsPath cp; roundRect(cp, p, w * .10f);
    SolidBrush bg(Color(255, 236, 219, 183)), suit(SUIT[s]), skin(Color(255, 242, 206, 172)), dark(Color(255, 40, 34, 40)), gold(Color(255, 226, 164, 48)), white(Color(255, 252, 250, 244)), lip(Color(255, 186, 52, 60));
    SolidBrush hair(who == 0 ? Color(255, 176, 112, 48) : who == 1 ? Color(255, 104, 56, 36) : Color(255, 214, 214, 218));
    g.FillPath(&bg, &cp); g.SetClip(&cp);
    float cx = w * .5f, oy = p.Y;
    auto E = [&](Brush& b, float x, float y, float rx, float ry) { g.FillEllipse(&b, cx + (x - rx) * w, oy + (y - ry) * w, 2 * rx * w, 2 * ry * w); };
    auto Poly = [&](Brush& b, std::initializer_list<PointF> v) { vector<PointF> q; for (auto& a : v) q.push_back(PointF(cx + a.X * w, oy + a.Y * w)); g.FillPolygon(&b, q.data(), (INT)q.size()); };
    if (who == 1) { E(hair, 0, .37f, .215f, .22f); Poly(hair, { {-.215f, .37f}, {.215f, .37f}, {.25f, .74f}, {-.25f, .74f} }); }
    if (who == 2) E(hair, 0, .38f, .185f, .19f);
    if (who == 0) E(hair, 0, .38f, .175f, .17f);
    // axlar och hals
    E(suit, 0, .93f, .39f, .31f); Poly(skin, { {-.06f, .50f}, {.06f, .50f}, {.08f, .68f}, {-.08f, .68f} });
    if (who == 0) Poly(white, { {-.17f, .64f}, {0, .78f}, {.17f, .64f}, {.09f, .60f}, {0, .68f}, {-.09f, .60f} });
    if (who == 1) { E(skin, 0, .64f, .13f, .07f); for (int i = -3; i <= 3; i++) E(white, i * .04f, .70f - i * i * .007f, .021f, .021f); }
    if (who == 2) { Poly(white, { {-.33f, .72f}, {-.2f, .63f}, {.2f, .63f}, {.33f, .72f}, {.25f, .82f}, {-.25f, .82f} }); for (int i = -2; i <= 2; i++) E(dark, i * .11f, .755f, .012f, .02f); }
    E(skin, 0, .42f, .145f, .175f);
    if (who == 2) { // skägg och mustasch
        GraphicsPath b; auto Q = [&](float x, float y) { return PointF(cx + x * w, oy + y * w); };
        b.AddBezier(Q(-.15f, .41f), Q(-.17f, .62f), Q(-.08f, .74f), Q(0, .76f)); b.AddBezier(Q(0, .76f), Q(.08f, .74f), Q(.17f, .62f), Q(.15f, .41f));
        b.AddBezier(Q(.15f, .41f), Q(.11f, .50f), Q(.06f, .47f), Q(0, .47f)); b.AddBezier(Q(0, .47f), Q(-.06f, .47f), Q(-.11f, .50f), Q(-.15f, .41f)); g.FillPath(&hair, &b);
        E(lip, 0, .535f, .045f, .016f);
    } else E(lip, 0, .515f, who == 1 ? .042f : .036f, who == 1 ? .02f : .012f);
    for (int i = -1; i <= 1; i += 2) { E(dark, i * .06f, .395f, .017f, .021f); Pen b(who == 2 ? Color(255, 150, 150, 158) : Color(255, 84, 52, 36), w * .014f); g.DrawLine(&b, cx + i * .035f * w, oy + .352f * w, cx + i * .088f * w, oy + .356f * w); }
    if (who == 1) { Poly(hair, { {-.16f, .37f}, {-.13f, .26f}, {0, .23f}, {.13f, .26f}, {.16f, .37f}, {.06f, .29f}, {0, .275f}, {-.06f, .29f} });
        Poly(gold, { {-.15f, .245f}, {-.13f, .15f}, {-.07f, .20f}, {0, .11f}, {.07f, .20f}, {.13f, .15f}, {.15f, .245f}, {0, .225f} }); E(suit, 0, .185f, .021f, .025f); }
    if (who == 2) { Poly(gold, { {-.17f, .30f}, {-.21f, .08f}, {-.10f, .17f}, {0, .04f}, {.10f, .17f}, {.21f, .08f}, {.17f, .30f} });
        for (int i = -1; i <= 1; i++) E(suit, i * .10f, .245f, .022f, .025f); E(gold, -.21f, .075f, .025f, .025f); E(gold, .21f, .075f, .025f, .025f); }
    if (who == 0) { Poly(gold, { {.09f, .22f}, {.20f, .04f}, {.33f, .02f}, {.30f, .13f}, {.17f, .25f} });
        E(suit, -.02f, .20f, .23f, .10f); Poly(suit, { {-.17f, .20f}, {.17f, .20f}, {.165f, .29f}, {-.165f, .29f} }); Pen b(Color(255, 226, 164, 48), w * .022f); g.DrawLine(&b, cx - .165f * w, oy + .285f * w, cx + .165f * w, oy + .285f * w); }
    g.ResetClip(); Pen edge(SUIT[s], w * .018f); g.DrawPath(&edge, &cp);
}
static void freeCards() { for (auto& a : face) for (auto& b : a) { delete b; b = nullptr; } delete backB; backB = nullptr; }
static void makeCards() {
    freeCards(); float w = (float)(int)cw, h = (float)(int)ch, rad = w * .13f, lw = std::max(1.f, w * .012f);
    RectF full(lw / 2, lw / 2, w - lw, h - lw);
    for (int s = 0; s < 4; s++) for (int r = 0; r < 13; r++) {
        Bitmap* b = face[s][r] = newCard(); Graphics g(b); quality(g);
        fillRR(g, full, rad, CREAM); lineRR(g, full, rad, Color(110, 30, 33, 52), lw);
        text(g, RANK[r], RectF(w * .07f, h * .005f, w * .62f, h * .29f), h * .265f, SUIT[s], FontStyleBold, StringAlignmentNear, StringAlignmentCenter);
        suitShape(g, s, w * .80f, h * .15f, w * .14f, SUIT[s]);
        if (r >= 10) portrait(g, r - 10, s, w, h);
        else if (r) pips(g, s, r + 1, w, h);
        else suitShape(g, s, w * .5f, h * .64f, w * .34f, SUIT[s]);
    }
    backB = newCard(); Graphics g(backB); quality(g);
    fillRR(g, full, rad, Color(255, 226, 205, 176)); lineRR(g, full, rad, Color(150, 30, 33, 52), lw);
    float m = w * .055f; RectF in(m, m, w - 2 * m, h - 2 * m); GraphicsPath cp; roundRect(cp, in, rad * .75f);
    SolidBrush pb(Color(255, 138, 48, 62)); g.FillPath(&pb, &cp); g.SetClip(&cp);
    weave(g, in, in.Width / 7, Color(255, 201, 98, 84), Color(255, 100, 33, 54));
}
static void makeBg() {
    delete bgB; delete frameB; bgB = new Bitmap(CW, CH, PixelFormat32bppPARGB); frameB = new Bitmap(CW, CH, PixelFormat32bppPARGB);
    Graphics g(bgB); quality(g); g.Clear(INK);
    // trådar från nedre högra hörnet
    float R = std::sqrt((float)CW * CW + (float)CH * CH); Pen p(Color(20, 190, 198, 240), std::max(1.f, UI)); const int N = 9;
    for (int i = 0; i <= N; i++) { float a = 3.14159f + i * 1.5708f / N; g.DrawLine(&p, (float)CW, (float)CH, CW + R * std::cos(a), CH + R * std::sin(a)); }
    for (float q = .12f; q < 1; q += .11f) for (int i = 0; i < N; i++) {
        float a = 3.14159f + i * 1.5708f / N, b = a + 1.5708f / N, c = (a + b) / 2, k = R * q * .93f;
        g.DrawBezier(&p, CW + R*q*std::cos(a), CH + R*q*std::sin(a), CW + k*std::cos(c), CH + k*std::sin(c), CW + k*std::cos(c), CH + k*std::sin(c), CW + R*q*std::cos(b), CH + R*q*std::sin(b)); }
    SolidBrush bb(Color(255, 21, 23, 38)); g.FillRectangle(&bb, 0.f, 0.f, (float)CW, barH);
}

// ---------- layout och animation ----------
static void curPos(int id, float& x, float& y) {
    ULONGLONG t = now(); if (t <= t0[id]) { x = fx[id]; y = fy[id]; return; }
    float k = dur[id] ? (float)(t - t0[id]) / dur[id] : 1; if (k >= 1) { x = tx[id]; y = ty[id]; return; }
    k = 1 - (1 - k) * (1 - k) * (1 - k); x = fx[id] + (tx[id] - fx[id]) * k; y = fy[id] + (ty[id] - fy[id]) * k;
}
static bool moving(int id) { return now() < t0[id] + dur[id]; }
static void aim(int id, float x, float y, bool snap, int delay = 0) {
    x = std::floor(x); y = std::floor(y);
    if (!snap && x == tx[id] && y == ty[id]) return;
    if (snap) { fx[id] = x; fy[id] = y; dur[id] = 0; t0[id] = 0; }
    else { float a, b; curPos(id, a, b); fx[id] = a; fy[id] = b; dur[id] = 320; t0[id] = now() + delay; }
    tx[id] = x; ty[id] = y;
}
static float colX(int c) { return left_ + c * (cw + gap); }
static float floorY() { return CH - botH; } // spelplanens nederkant
static RectF stockRect() { return RectF(railX, opt[S_PILE] ? std::floor(floorY() - ch * 1.52f) : top_, cw, ch); }
static RectF doneRect(int i) { float h = botH * .78f, w = h * .82f; return RectF(CW / 2.f - 4 * w - 3.5f * w * .28f + i * w * 1.28f, floorY() + (botH - h) / 2, w, h); }
static RectF doneBox() { return RectF(0, floorY(), (float)CW, botH); }
static void place(bool snap, bool deal = false) {
    const State& s = G.cur; bool in[104] = {}; armedEnd = 0; snapC = -1;
    float avail = floorY() - top_ - gap - ch;
    for (int c = 0; c < 10; c++) {
        int down = 0, open = 0; for (int i = 0; i + 1 < s.n[c]; i++) (s.up[s.col[c][i]] ? open : down)++;
        // får kolumnen inte plats trycks de dolda korten ihop först, så att siffrorna syns så länge det går
        float fd = .1f * ch, fu = .30f * ch, y = top_;
        if (down * fd + open * fu > avail && down) fd = std::max(.04f * ch, (avail - open * fu) / down);
        if (down * fd + open * fu > avail && open) fu = (avail - down * fd) / open;
        for (int i = 0; i < s.n[c]; i++) { int id = s.col[c][i]; in[id] = true;
            aim(id, colX(c), y, snap, deal && i == s.n[c] - 1 ? c * 35 : 0); y += s.up[id] ? fu : fd; }
    }
    RectF q = stockRect(); for (int i = 0; i < s.stockN; i++) { int id = s.stock[i]; in[id] = true; aim(id, q.X, q.Y, true); }
    RectF d = doneRect(std::max(0, s.done - 1));
    for (int id = 0; id < 104; id++) if (!in[id]) aim(id, d.X, d.Y, snap, (12 - rankOf(id)) * 18);
    dirty();
}
static void buildUi();
static void layout() {
    RECT r; GetClientRect(W, &r); CW = std::max(1, (int)r.right); CH = std::max(1, (int)r.bottom);
    UI = std::max(GetDpiForWindow(W) / 96.f, std::min(CW / 1366.f, CH / 700.f)); barH = 72 * UI; top_ = barH + 14 * UI; botH = std::floor(66 * UI);
    cw = CW / (11 + 12 * .12f + .25f); cw = std::floor(std::min(cw, (CH - top_ - botH) / (1.4f * 3.f))); cw = std::max(cw, 24.f);
    ch = std::floor(cw * 1.4f); gap = std::floor(cw * .12f);
    float tot = 11 * cw + 10 * gap + cw * .25f; left_ = std::floor((CW - tot) / 2); railX = std::floor(colX(10) + cw * .25f);
    makeBg(); makeCards(); buildUi(); place(true);
}
static wstring fmtTime(uint32_t ms) { wchar_t b[32]; uint32_t s = ms / 1000; if (s >= 3600) swprintf(b, 32, L"%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60); else swprintf(b, 32, L"%u:%02u", s / 60, s % 60); return b; }

static wstring num(uint64_t n) { wstring s = std::to_wstring(n); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, 1, L'\u00A0'); return s; }

static RectF panel() {
    float w = 520, h = overlay == O_NEW ? 330 : overlay == O_WIN ? 270 : overlay == O_STATS ? 500 : overlay == O_IMPORT ? 270 : overlay == O_SET ? 555 : 440;
    float k = std::min(UI * 1.45f, std::min(CW / (w + 20), CH / (h + 20)));
    w *= k; h *= k; return RectF(std::floor((CW - w) / 2), std::floor((CH - h) / 2), std::floor(w), std::floor(h));
}
static float pk() { return panel().Width / 520; }
static void buildUi() {
    bar.clear(); dlg.clear(); dropList.clear(); float x = 12 * UI;
    float k = std::min(1.f, CW / (1080 * UI));
    auto add = [&](const wchar_t* t, float w, int c, bool on) { bar.push_back({ RectF(x, 8 * UI, w * UI * k, 56 * UI), t, c, on, false }); x += (w + 14) * UI * k; };
    add(L"Nytt spel", 160, C_NEW, true); add(L"Ångra", 130, C_UNDO, !hist.empty() && !(G.flags & 2)); add(L"Tips", 110, C_HINT, !(G.flags & 2)); add(L"Hjälp", 120, C_HELP, true); add(L"Inställningar", 200, C_SET, true);
    if (!overlay) return;
    RectF p = panel(); float u = pk(); auto d = [&](const wchar_t* t, float bx, float by, float w, int c, bool pr) { dlg.push_back({ RectF(p.X + bx * u, p.Y + by * u, w * u, 40 * u), t, c, true, pr }); };
    if (overlay == O_NEW) { d(L"En färg", 32, 92, 150, C_S1, true); d(L"Två färger", 32, 144, 150, C_S2, true); d(L"Fyra färger", 32, 196, 150, C_S4, true); d(L"Avbryt", 368, 266, 120, C_CLOSE, false); if (G.cur.moves) d(L"Börja om samma spel", 32, 266, 200, C_RESTART, false); }
    else if (overlay == O_WIN) { d(L"Nytt spel", 32, 200, 150, C_NEW, true); d(L"Statistik", 194, 200, 120, C_STATS, false); }
    else if (overlay == O_IMPORT) { d(L"Ja, lägg in", 32, 200, 170, C_IMPORT, true); d(L"Avbryt", 368, 200, 120, C_STATS, false); }
    else { if (overlay == O_STATS) { const wchar_t* n[] = { L"En färg", L"Två färger", L"Fyra färger" }; for (int i = 0; i < 3; i++) d(n[i], 32 + i * 155, 74, 146, C_L0 + i, i == statLvl); }
        if (overlay == O_SET) {
            static const vector<const wchar_t*> L[7] = { { L"Av", L"Endast kort", L"Kolumn" }, { L"Av", L"10 sekunder", L"20 sekunder", L"30 sekunder" }, { L"Av", L"På" }, { L"Låg", L"Mellan (+15 %)", L"Hög (+30 %)" }, { L"Uppe till höger", L"Nere till höger" }, { L"Av", L"På" }, { L"Av", L"På" } };
            auto cur = [](int i) { return i == S_AUTOTIP ? opt[i] / 10 : opt[i]; };
            for (int i = 0; i < 7; i++) d(L[i][cur(i)], 308, 78 + i * 58.f, 180, C_T0 + i, (i == S_WARN || i == S_SNAP || i == S_FRAME) && opt[i]);
            if (dropOpen >= 0) for (int i = 0; i < (int)L[dropOpen].size(); i++) dropList.push_back({ RectF(p.X + 308 * u, p.Y + (78 + dropOpen * 58 + 44 + i * 42) * u, 180 * u, 40 * u), L[dropOpen][i], C_O0 + i, true, i == cur(dropOpen) });
        }
        d(L"Stäng", 368, p.Height / u - 64, 120, C_CLOSE, true); if (overlay == O_HELP) d(L"Statistik", 32, p.Height / u - 64, 120, C_STATS, false); }
}
static void openOv(int o) { if (o == O_STATS && overlay != O_IMPORT) statLvl = sIdx(); overlay = o; dropOpen = -1; idleFrom = now(); if (o) clockStop(); else clockRun(); hintEnd = 0; pressed = 0; buildUi(); dirty(); }
static void say(const wstring& s) { toast = s; toastEnd = now() + 7000; dirty(); }

// ---------- spelhändelser ----------
static void startGame(uint32_t seed, int suits) {
    if ((G.flags & 1) && !(G.flags & 2)) gameEnded();
    idleFrom = now(); G.seed = seed; newGame(G.start, seed, suits); G.cur = G.start; G.elapsedMs = 0; clockFrom = 0; G.flags = 0; hist.clear(); hintEnd = 0; hintList.clear(); toastEnd = 0;
    overlay = O_NONE; RectF q = stockRect();
    for (int id = 0; id < 104; id++) aim(id, q.X, q.Y, true);
    place(false); for (int c = 0; c < 10; c++) for (int i = 0; i < G.cur.n[c]; i++) t0[G.cur.col[c][i]] = now() + (i * 10 + c) * 9;
    buildUi(); save();
}
static void changed(const State& before, bool deal) {
    hist.push_back(before); idleFrom = now(); hintEnd = 0; hintList.clear(); toastEnd = 0;
    if (!(G.flags & 1)) { G.flags |= 1; G.stats[sIdx()].played++; }
    clockRun(); place(false, deal);
    if (G.cur.done == 8) {
        clockStop(); gameEnded(); G.flags |= 2; Stats& t = G.stats[sIdx()]; t.won++; newBest = !t.bestMoves || (uint32_t)G.cur.moves < t.bestMoves;
        if (newBest) t.bestMoves = G.cur.moves;
        if (!t.bestMs || G.elapsedMs < t.bestMs) t.bestMs = std::max(1u, (unsigned)G.elapsedMs);
        overlay = O_WIN;
    } else if (G.cur.done > before.done) say(L"Bra! En hel svit är färdig. Du har " + std::to_wstring(G.cur.done) + L" av 8.");
    if (G.cur.done < 8 && !G.cur.stockN && !anyMove(G.cur)) say(L"Inga drag kvar. Ångra eller börja om.");
    buildUi(); save();
}
static void deal() {
    if (G.flags & 2) return;
    if (opt[S_WARN] && G.cur.stockN && now() >= armedEnd && !hints(G.cur).empty()) { // samma bedömning som Tips
        armedEnd = now() + 15000; idleFrom = now(); dirty(); return;
    }
    armedEnd = 0;
    State b = G.cur;
    if (doDeal(G.cur)) changed(b, true);
    else say(L"Högen är slut. Det finns inga fler nya kort.");
}
static void cancelDrag() {
    if (!dragging) return; dragging = false; idleFrom = now();
    for (int i = dIdx; i < G.cur.n[dCol]; i++) { int id = G.cur.col[dCol][i]; if (dragMoved) { fx[id] = mouse.x - dox; fy[id] = mouse.y - doy + (ty[id] - ty[G.cur.col[dCol][dIdx]]); t0[id] = now(); dur[id] = 550; } }
    dirty();
}
static void hint() {
    if (G.flags & 2) return;
    idleFrom = now();
    if (hintList.empty()) { hintList = hints(G.cur); hintPos = 0; }
    hintDeal = false;
    if (!hintList.empty()) { hintNow = hintList[hintPos++ % hintList.size()]; hintEnd = now() + 7000; }
    else if (G.cur.stockN) { hintDeal = true; hintEnd = now() + 7000; say(L"Inget bra drag syns. Klicka på högen Dela ut nya kort."); }
    else say(anyMove(G.cur) ? L"Bara små omflyttningar kvar. Prova att ångra några drag." : L"Inga drag kvar. Ångra eller börja om.");
    dirty();
}
static void command(int c) {
    if (dragging) return;
    switch (c) {
    case C_NEW: openOv(O_NEW); break;
    case C_STATS: openOv(O_STATS); break;
    case C_HELP: openOv(O_HELP); break;
    case C_CLOSE: openOv(O_NONE); break;
    case C_L0: case C_L1: case C_L2: statLvl = c - C_L0; buildUi(); dirty(); break;
    case C_IMPORT: X.old[pasteLvl] = paste; statLvl = pasteLvl; saveStats(); openOv(O_STATS); break;
    case C_SET: openOv(O_SET); break;
    case C_T0: case C_T1: case C_T3: case C_T4: dropOpen = c - C_T0; buildUi(); dirty(); break;
    case C_T2: case C_T5: case C_T6: opt[c - C_T0] = !opt[c - C_T0]; saveOpts(); buildUi(); dirty(); break;
    case C_O0: case C_O1: case C_O2: case C_O3: if (dropOpen < 0) break;
        opt[dropOpen] = dropOpen == S_AUTOTIP ? (c - C_O0) * 10 : c - C_O0; dropOpen = -1; saveOpts(); buildUi(); place(true); break;
    case C_S1: case C_S2: case C_S4: { LARGE_INTEGER q; QueryPerformanceCounter(&q); uint64_t x = q.QuadPart ^ ((uint64_t)now() << 20) ^ GetCurrentProcessId(); startGame(rnd(x), c == C_S1 ? 1 : c == C_S2 ? 2 : 4); break; }
    case C_RESTART: if (G.cur.moves || !hist.empty()) startGame(G.seed, G.start.suits); break;
    case C_UNDO: if (!overlay && !hist.empty() && !(G.flags & 2)) { int m = G.cur.moves; G.cur = hist.back(); hist.pop_back(); G.cur.moves = m + 1; idleFrom = now(); hintEnd = 0; hintList.clear(); toastEnd = 0; place(false); buildUi(); save(); } break;
    case C_HINT: if (!overlay) hint(); break;
    case C_DEAL: if (!overlay) deal(); break;
    }
}
static int hitBtn(POINT p) { for (auto& b : dropOpen >= 0 ? dropList : overlay ? dlg : bar) if (b.on && b.r.Contains((float)p.x, (float)p.y)) return b.cmd; return 0; }
static bool hitCard(POINT p, int& c, int& i) {
    for (c = 0; c < 10; c++) if (p.x >= colX(c) && p.x < colX(c) + cw)
        for (i = G.cur.n[c] - 1; i >= 0; i--) { float y = ty[G.cur.col[c][i]]; if (p.y >= y && p.y < y + ch) return true; }
    return false;
}
static void mouseDown(POINT p) {
    mouse = p; if ((pressed = hitBtn(p))) { SetCapture(W); dirty(); return; }
    if (dropOpen >= 0) { dropOpen = -1; buildUi(); dirty(); return; } // klick utanför listan stänger den
    if (overlay || (G.flags & 2)) return;
    if (doneBox().Contains((float)p.x, (float)p.y)) { say(L"Här samlas färdiga sviter, kung till ess. Du har " + std::to_wstring(G.cur.done) + L" av 8. Vid 8 har du vunnit!"); return; }
    if (stockRect().Contains((float)p.x, (float)p.y)) { deal(); return; }
    int c, i; if (!hitCard(p, c, i)) return;
    if (!canPick(G.cur, c, i)) { if (G.cur.up[G.cur.col[c][i]]) say(L"Kortet sitter fast. Flytta korten som ligger på det först."); return; }
    {
        dragging = true; dragMoved = false; dCol = c; dIdx = i; dStart = p; int id = G.cur.col[c][i]; dox = p.x - tx[id]; doy = p.y - ty[id];
        hintEnd = 0; SetCapture(W); dirty(); }
}
// Kolumnen som de dragna korten tydligt ligger på, annars -1.
static int overColumn() {
    if (!dragging || !dragMoved) return -1;
    float x = mouse.x - dox, y = mouse.y - doy;
    for (int t = 0; t < 10; t++) if (std::fabs(colX(t) - x) <= cw * .4f) {
        float last = G.cur.n[t] ? ty[G.cur.col[t][G.cur.n[t] - 1]] : top_;
        return y > top_ - ch * .6f && y < last + ch * .9f ? t : -1;
    }
    return -1;
}
// Kolumnen där korten landar om de släpps nu. -1 betyder att de åker tillbaka.
static int dropTarget() { int t = overColumn(); return t >= 0 && canMove(G.cur, dCol, dIdx, t) ? t : -1; }
static void mouseUp(POINT p) {
    mouse = p;
    if (pressed) { int c = pressed; pressed = 0; ReleaseCapture(); dirty(); if (hitBtn(p) == c) command(c); return; }
    if (!dragging) return;
    int t = dropTarget(); cancelDrag(); ReleaseCapture();
    if (t >= 0) { State b = G.cur; if (doMove(G.cur, dCol, dIdx, t)) changed(b, false); }
}

// ---------- ritning ----------
static void drawCard(Graphics& g, int id, float x, float y) { Bitmap* b = G.cur.up[id] ? face[suitOf(G.cur, id)][rankOf(id)] : backB; g.DrawImage(b, (INT)std::lround(x), (INT)std::lround(y), (INT)cw, (INT)ch); }
static void drawBtn(Graphics& g, const Btn& b, float px) {
    bool h = hover == b.cmd && b.on, dn = pressed == b.cmd && h;
    Color f = b.primary ? (dn ? Color(255, 205, 146, 44) : h ? Color(255, 250, 206, 124) : GOLD) : dn ? Color(255, 205, 198, 182) : h ? Color(255, 255, 255, 255) : CREAM;
    if (b.on) fillRR(g, b.r, px * .8f, f); else lineRR(g, b.r, px * .8f, Color(255, 84, 89, 120), std::max(1.f, UI));
    text(g, b.t, b.r, px, b.on ? INK : Color(255, 140, 145, 172), FontStyleBold, StringAlignmentCenter);
}
static void drawOverlay(Graphics& g) {
    SolidBrush sh(Color(150, 10, 11, 20)); g.FillRectangle(&sh, 0, 0, CW, CH);
    RectF p = panel(); float u = pk(); fillRR(g, p, 20 * u, Color(255, 38, 42, 66));
    auto T = [&](const wstring& s, float x, float y, float w, float h, float px, Color c, int st = 0, StringAlignment a = StringAlignmentNear, StringAlignment v = StringAlignmentCenter) { text(g, s, RectF(p.X + x * u, p.Y + y * u, w * u, h * u), px * u, c, st, a, v); };
    if (overlay == O_NEW) {
        T(L"Nytt spel", 32, 26, 456, 40, 27, CREAM, FontStyleBold);
        const wchar_t* t[] = { L"Lättast. Bra att börja med.", L"Kräver planering.", L"Svårast." };
        for (int i = 0; i < 3; i++) { int ns = i == 2 ? 4 : i + 1; for (int k = 0; k < ns; k++) { RectF c(p.X + (200 + k * 27) * u, p.Y + (92 + i * 52 + 7) * u, 24 * u, 26 * u); fillRR(g, c, 6 * u, CREAM); suitShape(g, k, c.X + c.Width / 2, c.Y + c.Height / 2, 8 * u, SUIT[k]); }
            T(t[i], 200 + ns * 27 + 8, 92 + i * 52, 288 - ns * 27, 40, 15, CREAM); }
    } else if (overlay == O_STATS) {
        T(L"Statistik", 32, 26, 456, 40, 27, CREAM, FontStyleBold);
        const Stats& t = G.stats[statLvl]; const OldStats& o = X.old[statLvl]; const SumStats& a = X.sum[statLvl];
        bool open = sIdx() == statLvl && (G.flags & 1) && !(G.flags & 2); // pågående spel är varken vunnet eller förlorat
        uint64_t played = (uint64_t)t.played + o.played, won = (uint64_t)t.won + o.won, done = played - (open && played ? 1 : 0), lost = done > won ? done - won : 0;
        uint32_t best = !o.bestMs ? t.bestMs : !t.bestMs ? o.bestMs : std::min(o.bestMs, t.bestMs);
        uint64_t nt = a.games + (o.avgMs ? o.played : 0), ns = a.games + (o.suites ? o.played : 0), suites = (uint64_t)a.suites + o.suites;
        wstring avgS = L"–"; if (ns) { uint64_t x = (suites * 10 + ns / 2) / ns; avgS = std::to_wstring(x / 10) + L"," + std::to_wstring(x % 10); }
        vector<std::pair<wstring, wstring>> v = { { L"Spelade spel", num(played) }, { L"Vunna spel", num(won) }, { L"Förlorade spel", num(lost) },
            { L"Andel vunna", won + lost ? num((won * 100 + (won + lost) / 2) / (won + lost)) + L" %" : L"–" },
            { L"Bästa tid", best ? fmtTime(best) : L"–" }, { L"Tid per spel, i snitt", nt ? fmtTime((uint32_t)std::min<uint64_t>((a.ms + (uint64_t)o.avgMs * o.played + nt * 500) / nt, 0xFFFFFFFFu)) : L"–" },
            { L"Färdiga sviter totalt", num(suites) }, { L"Färdiga sviter per spel, i snitt", avgS }, { L"Minst antal drag", t.bestMoves ? num(t.bestMoves) : L"–" } };
        if (o.bestScore) v.push_back({ L"Poängrekord i gamla spelet", num(o.bestScore) });
        if (o.avgScore) v.push_back({ L"Poäng i snitt i gamla spelet", num(o.avgScore) });
        for (size_t i = 0; i < v.size(); i++) { float y = 124.f + i * 27; T(v[i].first, 32, y, 330, 27, 16, CREAM); T(v[i].second, 350, y, 138, 27, 17, CREAM, FontStyleBold, StringAlignmentFar);
            if (i) { Pen l(Color(255, 62, 67, 100), u); g.DrawLine(&l, p.X + 32 * u, p.Y + y * u, p.X + 488 * u, p.Y + y * u); } }
    } else if (overlay == O_IMPORT) {
        const wchar_t* n[] = { L"En färg", L"Två färger", L"Fyra färger" };
        T(L"Lägg in gammal statistik?", 32, 28, 456, 44, 27, GOLD, FontStyleBold);
        T(wstring(n[pasteLvl]) + L": " + num(paste.played) + L" spelade och " + num(paste.won) + L" vunna spel. Nya spel räknas vidare ovanpå." + (X.old[pasteLvl].played ? L" Det ersätter siffrorna som lades in tidigare." : L""), 32, 84, 456, 100, 18, CREAM, 0, StringAlignmentNear, StringAlignmentNear);
    } else if (overlay == O_HELP) {
        T(L"Hjälp", 32, 26, 456, 40, 27, CREAM, FontStyleBold);
        T(L"Dra ett kort med musen och släpp det på ett kort som är ett steg högre. Får det inte ligga där åker det tillbaka.\n"
          L"Lägg korten i ordning från kung (K) ner till ess (E). En hel svit i samma färg flyttas ner till Färdiga sviter. Med 8 färdiga sviter vinner du.\n"
          L"Kommer du inte vidare? Klicka på Tips. Blev det fel? Klicka på Ångra.\n"
          L"Finns inga drag kvar klickar du på högen Dela ut nya kort, till höger.\n"
          L"Spelet sparas av sig självt när du stänger det.", 32, 74, 456, 290, 17, CREAM, 0, StringAlignmentNear, StringAlignmentNear);
    } else if (overlay == O_SET) {
        T(L"Inställningar", 32, 26, 456, 40, 27, CREAM, FontStyleBold);
        const wchar_t* n[] = { L"Highlight", L"Automatiska tips", L"Varning före nya kort", L"Musens känslighet", L"Högen med nya kort", L"Fäst musen vid kort", L"Blå ram" };
        const wchar_t* e[] = { L"Visar i gult var kortet landar.", L"Tips när inget drag görs på en stund.", L"Säger till om det finns drag kvar.",
            L"Hur långt musen rör sig i spelet.", L"Var på skärmen högen ligger.", L"Musen går från kort till kort.", L"Visar vilka kort som följer med." };
        for (int i = 0; i < 7; i++) { float y = 74.f + i * 58; T(n[i], 32, y, 268, 26, 18, CREAM, FontStyleBold); T(e[i], 32, y + 25, 266, 46, 14.5f, CREAM, 0, StringAlignmentNear, StringAlignmentNear); }
    } else {
        T(L"Grattis, du vann!", 32, 28, 456, 44, 31, GOLD, FontStyleBold);
        T(std::to_wstring(G.cur.moves) + L" drag på " + fmtTime(G.elapsedMs), 32, 86, 456, 34, 21, CREAM);
        T(newBest ? L"Det är ditt lägsta antal drag på den här nivån." : L"Ditt rekord är " + std::to_wstring(G.stats[sIdx()].bestMoves) + L" drag.", 32, 124, 456, 30, 17, CREAM);
    }
    for (auto& b : dlg) { drawBtn(g, b, 15 * u);
        if (b.cmd == C_T0 || b.cmd == C_T1 || b.cmd == C_T3 || b.cmd == C_T4) { float x = b.r.X + b.r.Width - 20 * u, y = b.r.Y + b.r.Height / 2; PointF t[] = { {x - 7*u, y - 4*u}, {x + 7*u, y - 4*u}, {x, y + 5*u} }; SolidBrush k(INK); g.FillPolygon(&k, t, 3); } }
    if (dropOpen >= 0) { RectF a = dropList.front().r, z = dropList.back().r; RectF q(a.X - 6*u, a.Y - 6*u, a.Width + 12*u, z.Y + z.Height - a.Y + 12*u);
        fillRR(g, q, 16 * u, Color(255, 21, 23, 38)); lineRR(g, q, 16 * u, GOLD, 2 * u); for (auto& b : dropList) drawBtn(g, b, 15 * u); }
}
static void outline(Graphics& g, RectF r) { float w = std::max(3.f, cw * .075f); r.Inflate(w * .3f, w * .3f); lineRR(g, r, cw * .15f, GOLD, w); }
static void paint(HDC dc) {
    Graphics g(frameB); g.SetCompositingMode(CompositingModeSourceCopy); g.DrawImage(bgB, 0, 0, CW, CH); g.SetCompositingMode(CompositingModeSourceOver);
    quality(g); g.SetInterpolationMode(InterpolationModeNearestNeighbor); g.SetPixelOffsetMode(PixelOffsetModeNone);
    const State& s = G.cur; float lw = std::max(1.f, UI);
    for (auto& b : bar) drawBtn(g, b, 25 * UI * std::min(1.f, CW / (1080 * UI)));
    float k = std::min(1.f, CW / (1080 * UI));
    text(g, std::to_wstring(s.moves) + L" drag", RectF(CW - 270 * UI * k, 8 * UI, 250 * UI * k, 56 * UI), 25 * UI * k, CREAM, FontStyleBold, StringAlignmentFar);
    for (int c = 0; c < 10; c++) lineRR(g, RectF(colX(c), top_, cw, ch), cw * .13f, Color(70, 171, 176, 201), lw);
    // highlight: hela kolumnen under det dragna kortet, gul om det får ligga där och annars grå
    int over = opt[S_HIGHLIGHT] ? overColumn() : -1; if (over == dCol) over = -1;
    bool ok = over >= 0 && canMove(s, dCol, dIdx, over);
    if (over >= 0 && opt[S_HIGHLIGHT] == 2) { RectF z(colX(over) - gap * .5f, top_ - gap * .5f, cw + gap, floorY() - top_ - gap * .2f);
        fillRR(g, z, cw * .16f, ok ? Color(120, 232, 171, 66) : Color(60, 171, 176, 201)); lineRR(g, z, cw * .16f, ok ? GOLD : Color(255, 140, 145, 172), std::max(2.f, cw * (ok ? .04f : .02f))); }
    // hög
    RectF q = stockRect(); int deals = s.stockN / 10; bool arm = deals && now() < armedEnd; const Color RED(255, 190, 24, 40);
    if (deals) {
        for (int i = 0; i < deals; i++) g.DrawImage(backB, (INT)q.X, (INT)(q.Y + (deals - 1 - i) * ch * .035f), (INT)cw, (INT)ch);
        RectF tag(q.X + cw * (arm ? .01f : .05f), q.Y + ch * .27f, cw * (arm ? .98f : .9f), ch * .46f); fillRR(g, tag, cw * .14f, CREAM); lineRR(g, tag, cw * .14f, arm ? RED : GOLD, std::max(2.f, cw * .03f));
        text(g, arm ? L"Möjligt" : L"Dela ut", RectF(tag.X, tag.Y + tag.Height * .08f, tag.Width, tag.Height * .42f), cw * (arm ? .175f : .2f), arm ? RED : INK, FontStyleBold, StringAlignmentCenter);
        text(g, arm ? L"drag finns" : L"nya kort", RectF(tag.X, tag.Y + tag.Height * .48f, tag.Width, tag.Height * .42f), cw * (arm ? .165f : .2f), arm ? RED : INK, FontStyleBold, StringAlignmentCenter);
    } else { // tydligt avstängd
        fillRR(g, q, cw * .13f, Color(255, 24, 26, 42)); Pen x(Color(255, 150, 80, 88), cw * .07f); x.SetStartCap(LineCapRound); x.SetEndCap(LineCapRound);
        float cx = q.X + cw / 2, cy = q.Y + ch / 2, a = cw * .26f; g.DrawLine(&x, cx - a, cy - a, cx + a, cy + a); g.DrawLine(&x, cx + a, cy - a, cx - a, cy + a);
    }
    text(g, arm ? L"Klicka igen\nför nya kort" : deals ? (deals == 1 ? L"1 gång kvar" : std::to_wstring(deals) + L" gånger kvar") : L"Högen är slut", RectF(q.X - gap, q.Y + ch * 1.17f, cw + 2 * gap, ch * (arm ? .33f : .2f)), cw * .16f, CREAM, FontStyleBold, StringAlignmentCenter);
    RectF db = doneBox(); SolidBrush fl(Color(255, 21, 23, 38)); g.FillRectangle(&fl, db); Pen fp(MUTED, std::max(2.f, 2 * UI)); g.DrawLine(&fp, 0.f, db.Y, (float)CW, db.Y);
    { float x0 = doneRect(0).X, x1 = doneRect(7).X + doneRect(7).Width, m = 18 * UI;
        text(g, L"Färdiga sviter", RectF(0, db.Y, x0 - m, botH), std::min(25 * UI, x0 * .1f), CREAM, FontStyleBold, StringAlignmentFar);
        text(g, std::to_wstring(s.done) + L" av 8", RectF(x1 + m, db.Y, CW - x1 - m, botH), std::min(29 * UI, x0 * .12f), GOLD, FontStyleBold); }
    for (int i = 0; i < 8; i++) { RectF d = doneRect(i); float w = d.Width;
        if (i < s.done) { fillRR(g, d, w * .2f, CREAM); suitShape(g, s.doneSuit[i], d.X + w * .34f, d.Y + d.Height * .36f, w * .24f, SUIT[s.doneSuit[i]]);
            Pen c(Color(255, 22, 128, 74), w * .12f); c.SetStartCap(LineCapRound); c.SetEndCap(LineCapRound); c.SetLineJoin(LineJoinRound);
            PointF v[] = { {d.X + w * .46f, d.Y + d.Height * .70f}, {d.X + w * .60f, d.Y + d.Height * .84f}, {d.X + w * .86f, d.Y + d.Height * .50f} }; g.DrawLines(&c, v, 3); }
        else lineRR(g, d, w * .2f, Color(130, 171, 176, 201), lw); }
    // kort: först stilla, sedan de i rörelse, sist de som dras
    bool in[104] = {}; for (int i = 0; i < s.stockN; i++) in[s.stock[i]] = true;
    auto held = [&](int c, int i) { return dragging && c == dCol && i >= dIdx; };
    for (int pass = 0; pass < 2; pass++) for (int c = 0; c < 10; c++) for (int i = 0; i < s.n[c]; i++) { int id = s.col[c][i]; in[id] = true; if (held(c, i) || moving(id) != (pass == 1)) continue; float x, y; curPos(id, x, y); drawCard(g, id, x, y); }
    for (int r = 12; r >= 0; r--) for (int id = r; id < 104; id += 13) if (!in[id] && moving(id)) { float x, y; curPos(id, x, y); drawCard(g, id, x, y); }
    if (opt[S_FRAME] && mouseIn && !dragging && !overlay && !(s.done == 8)) { int c, i; // visar vilka kort som följer med
        if (hitCard(mouse, c, i) && canPick(s, c, i)) { float w = std::max(3.f, cw * .045f), a = ty[s.col[c][i]]; lineRR(g, RectF(colX(c), a, cw, ty[s.col[c][s.n[c] - 1]] - a + ch), cw * .13f, Color(255, 64, 150, 240), w); } }
    if (now() < hintEnd) { if (hintDeal) outline(g, q); else { const Move& m = hintNow; int a = s.col[m.from][m.idx], z = s.col[m.from][s.n[m.from] - 1];
        outline(g, RectF(tx[a], ty[a], cw, ty[z] - ty[a] + ch)); outline(g, RectF(colX(m.to), s.n[m.to] ? ty[s.col[m.to][s.n[m.to] - 1]] : top_, cw, ch)); } }
    if (ok) { RectF z(colX(over), s.n[over] ? ty[s.col[over][s.n[over] - 1]] : top_, cw, ch);
        if (opt[S_HIGHLIGHT] == 1) fillRR(g, z, cw * .13f, Color(130, 232, 171, 66));
        outline(g, z); }
    if (dragging) { float dx = dragMoved ? mouse.x - dStart.x : 0, dy = dragMoved ? mouse.y - dStart.y : 0; for (int i = dIdx; i < s.n[dCol]; i++) { int id = s.col[dCol][i]; drawCard(g, id, tx[id] + dx, ty[id] + dy); } }
    if (now() < toastEnd && !overlay) { float w = std::min(900 * UI, CW - 20.f), h = 66 * UI; RectF r((CW - w) / 2, floorY() - h - 12 * UI, w, h); fillRR(g, r, 14 * UI, Color(255, 21, 23, 38)); lineRR(g, r, 14 * UI, GOLD, lw); text(g, toast, r, std::min(25 * UI, w * .029f), CREAM, 0, StringAlignmentCenter); }
    if (overlay) drawOverlay(g);
    Graphics o(dc); o.SetCompositingMode(CompositingModeSourceCopy); o.DrawImage(frameB, 0, 0, CW, CH);
}
// Musens känslighet: förlänger rörelsen bara inne i spelet, datorns inställning rörs inte
static bool mouseKnown; static POINT mouseLast; static float restX, restY;
static void boostMouse(HWND h) {
    static const float K[3] = { 0, .15f, .3f };
    POINT p; if (!GetCursorPos(&p)) return;
    if ((GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700) { mouseKnown = false; return; } // pekskärm och penna
    if (!mouseKnown) { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t); mouseKnown = true; mouseLast = p; restX = restY = 0; return; }
    float x = (p.x - mouseLast.x) * K[opt[S_MOUSE]] + restX, y = (p.y - mouseLast.y) * K[opt[S_MOUSE]] + restY; int ix = (int)x, iy = (int)y; restX = x - ix; restY = y - iy;
    if (ix || iy) { SetCursorPos(p.x + ix, p.y + iy); GetCursorPos(&p); }
    mouseLast = p;
}
// Fäster musen vid mitten av varje korts synliga remsa. Små rörelser i höjdled hålls kvar,
// en tydlig rörelse går vidare till nästa kort. I sidled rör sig musen fritt.
static float snapMid(int c, int i) { const uint8_t* k = G.cur.col[c]; float y = ty[k[i]]; return y + (i + 1 < G.cur.n[c] ? ty[k[i + 1]] - y : ch * .3f) / 2; }
static void snapMouse(HWND h, POINT& p) {
    if ((GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700) { snapC = -1; return; }
    int c = -1; for (int k = 0; k < 10; k++) if (p.x >= colX(k) && p.x < colX(k) + cw) c = k;
    if (c < 0 || !G.cur.n[c]) { snapC = -1; return; }
    int n = G.cur.n[c]; auto open = [&](int i) { return i >= 0 && i < n && G.cur.up[G.cur.col[c][i]]; };
    float y = (float)p.y;
    if (c != snapC) {
        snapC = -1;
        for (int i = 0; i < n; i++) if (open(i)) { float a = ty[G.cur.col[c][i]], m = snapMid(c, i); if (y >= a && y < m * 2 - a) { snapC = c; snapI = i; snapAcc = y - m; } }
        if (snapC < 0) return;
    } else snapAcc += y - snapY;
    for (;;) {
        int d = snapAcc > 0 ? 1 : -1; bool more = open(snapI + d);
        float step = more ? std::fabs(snapMid(c, snapI + d) - snapMid(c, snapI)) : 2 * (snapMid(c, snapI) - ty[G.cur.col[c][snapI]]);
        if (std::fabs(snapAcc) <= step * .6f) break;
        if (!more) { y = snapMid(c, snapI) + snapAcc; snapC = -1; break; } // ut ur raden av kort, musen är fri igen
        snapI += d; snapAcc -= d * step;
    }
    if (snapC >= 0) y = snapMid(c, snapI);
    POINT q = { p.x, (LONG)std::lround(y) };
    if (q.y != p.y) { ClientToScreen(h, &q); SetCursorPos(q.x, q.y); GetCursorPos(&q); mouseLast = q; ScreenToClient(h, &q); p = q; }
    snapY = p.y;
}
static void fullscreen() {
    static WINDOWPLACEMENT wp = { sizeof wp }; LONG st = GetWindowLongW(W, GWL_STYLE);
    if (st & WS_OVERLAPPEDWINDOW) { MONITORINFO mi = { sizeof mi }; GetWindowPlacement(W, &wp); GetMonitorInfoW(MonitorFromWindow(W, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(W, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW); SetWindowPos(W, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else { SetWindowLongW(W, GWL_STYLE, st | WS_OVERLAPPEDWINDOW); SetWindowPlacement(W, &wp); SetWindowPos(W, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    switch (m) {
    case WM_SIZE: if (W && w != SIZE_MINIMIZED) { cancelDrag(); layout(); } return 0;
    case WM_DPICHANGED: { RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); layout(); return 0; }
    case WM_GETMINMAXINFO: { UINT d = W ? GetDpiForWindow(h) : 96; ((MINMAXINFO*)l)->ptMinTrackSize = { MulDiv(640, d, 96), MulDiv(440, d, 96) }; return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); if (frameB) paint(dc); EndPaint(h, &ps); return 0; }
    case WM_TIMER: {
        if (opt[S_AUTOTIP] && active && !overlay && !dragging && !(G.flags & 2) && now() - idleFrom >= (ULONGLONG)opt[S_AUTOTIP] * 1000) {
            hintList.clear(); hint(); if (!hintList.empty()) say(L"Tips: flytta kortet mellan de gula ramarna."); } static ULONGLONG lastEnd; static uint32_t sec; bool a = false; for (int i = 0; i < 104 && !a; i++) a = moving(i);
        static bool was; ULONGLONG e = std::max(hintEnd, toastEnd); static bool wasArmed; bool ar = now() < armedEnd; if (ar != wasArmed) { wasArmed = ar; dirty(); } bool exp = lastEnd && now() >= std::min(hintEnd > now() ? hintEnd : lastEnd, lastEnd); lastEnd = e > now() ? e : 0;
        static bool hOn; bool hn = now() < hintEnd;
        if (a || was || exp || hOn != hn || elapsed() / 1000 != sec) { sec = elapsed() / 1000; dirty(); } was = a; hOn = hn; return 0; }
    case WM_LBUTTONDOWN: mouseDown(p); return 0;
    case WM_LBUTTONDBLCLK: // knappar och högen ska inte utlösas två gånger, men ett kort ska alltid gå att ta tag i
        if (!hitBtn(p) && !stockRect().Contains((float)p.x, (float)p.y)) mouseDown(p);
        return 0;
    case WM_LBUTTONUP: mouseUp(p); return 0;
    case WM_CAPTURECHANGED: if ((HWND)l != h) { cancelDrag(); pressed = 0; dirty(); } return 0;
    case WM_MOUSELEAVE: mouseKnown = mouseIn = false; snapC = -1; dirty(); return 0;
    case WM_MOUSEMOVE: { if (opt[S_MOUSE] && active) { boostMouse(h); GetCursorPos(&p); ScreenToClient(h, &p); }
        if (!mouseIn) { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t); mouseIn = true; }
        bool aimable = active && !dragging && !pressed && !overlay && !(G.flags & 2);
        if (opt[S_SNAP] && aimable) snapMouse(h, p); else snapC = -1;
        if (opt[S_FRAME] && aimable) { static int was = -1; int c, i, id = hitCard(p, c, i) ? c * 200 + i : -1; if (id != was) { was = id; dirty(); } }
        mouse = p; if (dragging) { if (std::abs(p.x - dStart.x) + std::abs(p.y - dStart.y) > 4 * UI) dragMoved = true; if (dragMoved) dirty(); return 0; }
        int b = hitBtn(p); if (b != hover) { hover = b; dirty(); } return 0; }
    case WM_ACTIVATE: active = LOWORD(w) != WA_INACTIVE; idleFrom = now(); if (active) clockRun(); else clockStop(); return 0;
    case WM_KEYDOWN: { bool c = GetKeyState(VK_CONTROL) < 0;
        if (w == VK_F11) fullscreen(); else if (w == VK_ESCAPE) { if (dropOpen >= 0) { dropOpen = -1; buildUi(); dirty(); } else if (overlay) command(C_CLOSE); }
        else if (c && w == 'Z') command(C_UNDO);
        else if (c && w == 'V' && overlay == O_STATS) { if (readPaste()) openOv(O_IMPORT); } else if (!c && w == 'T') command(C_HINT); else if (!c && w == 'D') command(C_DEAL);
        else if ((w == 'N' && !c) || w == VK_F2) command(C_NEW); else if (w == VK_F1) command(C_HELP); return 0; }
    case WM_ENDSESSION: if (w) save(); return 0;
    case WM_DESTROY: save(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
    GdiplusStartupInput si; ULONG_PTR tok; if (GdiplusStartup(&tok, &si, nullptr) != Ok) return 1;
    loadOpts(); loadStats(); bool had = load(); if (!had) { memset(&G, 0, sizeof G); G.magic = SAVE_MAGIC; newGame(G.start, 1, 1); G.cur = G.start; G.seed = 1; }
    WNDCLASSEXW wc = {}; wc.cbSize = sizeof wc; wc.style = CS_DBLCLKS; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"Nattvav";
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0); RegisterClassExW(&wc);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); float k = GetDpiForSystem() / 96.f; int aw = wa.right - wa.left, ah = wa.bottom - wa.top;
    int w = std::min((int)(1180 * k), aw * 95 / 100), h = std::min((int)(800 * k), ah * 95 / 100);
    HWND x = CreateWindowExW(0, wc.lpszClassName, L"Nattväv", WS_OVERLAPPEDWINDOW, wa.left + (aw - w) / 2, wa.top + (ah - h) / 2, w, h, nullptr, nullptr, hi, nullptr);
    if (!x) return 1;
    W = x; overlay = !had ? O_NEW : (G.flags & 2) ? O_WIN : O_NONE; layout(); ShowWindow(W, SW_SHOWMAXIMIZED); clockRun(); SetTimer(W, 1, 10, nullptr);
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    freeCards(); delete bgB; delete frameB; GdiplusShutdown(tok); return 0;
}
