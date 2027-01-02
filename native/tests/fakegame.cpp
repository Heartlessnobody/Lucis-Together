// Stand-in for ffxv_s.exe. It runs the 1.9.1 graph's data protocol from
// src/Graph.ps1 (two phases, 100 ms apart) over private heap memory and prints
// what each actor did. It has no AI, collision, animation or engine scheduling,
// so a pass here says nothing about how the companion looks in FFXV.
#include <io.h>
#include <windows.h>
#include <unknwn.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <xmmintrin.h>

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID*, IUnknown*);
struct Vec { float x, y, z, w; };
struct Actor { double x, y, z, yaw, climb = 0; bool pushed = false; };
static int option(int c, char** v, const char* name, int fallback) {
    for (int i = 1; i + 1 < c; i++) if (!strcmp(v[i], name)) return atoi(v[i + 1]);
    return fallback;
}
static int violations, lite; // lite: the plain fight script, without party health and targets
static void violation(const char* what, Vec v) { violations++; printf("VIOLATION %s %g %g %g %g\n", what, v.x, v.y, v.z, v.w); }

struct Side { // five live slots, seven with mod 2.0, separated by canaries as neighbouring node fields would be
    uint8_t* page{}; int offset{}, count = 5; float tag{};
    float* slot(int i) const { return reinterpret_cast<float*>(page + 4096 + offset + i * 208); }
    void create(float ownTag, bool misalign, int slots = 5) {
        count = slots;
        tag = ownTag; offset = misalign ? 4 : 0;
        page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        memset(page, 0xA5, 65536);
        for (int i = 0; i < count; i++) put(i, {0, 0, 0, 0});
    }
    void destroy() { VirtualFree(page, 0, MEM_RELEASE); page = nullptr; }
    void put(int i, Vec v) const { if (offset) memcpy(slot(i), &v, 16); else _mm_store_ps(slot(i), _mm_loadu_ps(&v.x)); }
    Vec get(int i) const { Vec v; if (offset) memcpy(&v, slot(i), 16); else _mm_storeu_ps(&v.x, _mm_load_ps(slot(i))); return v; }
    void check() const {
        for (int i = 0; i < 65536; i++) {
            const int r = i - 4096 - offset;
            if (r >= 0 && r < count * 208 && r % 208 < 16) continue;
            if (page[i] != 0xA5) { violation("canary", {float(i), 0, 0, 0}); return; }
        }
    }
};

static struct { float health, most; const float* left; } focus; // the made enemy that the fight's orders go to
// The fight loop of src/Combat.ps1, with a loading delay and an enemy that loses
// `hits` health per update to this game's own party.
struct Fight {
    Side side; int phase = 0, loading = 0, dying = 0, lonely = 0, created = 0, killed = 0, orders = 0, hits = 0, shy = 0, beats = 0, party = 1800, target = 0, drift = 0, seed = 0, ordinary = 0; Vec answer{}; float motion = 100; bool fresh = true, alive = false, battle = false, stubborn = false; double regen = 0;
    double health = 0, most = 0, taken = 0, local = 0; float at[3]{};
    static constexpr float State = 7121521, Place = 7221637, Spot = 7321843, Order = 7331957, Team = 7441871, Aim = 7551233, Idle = -4567123;
    void open(int h, int m) { hits = h; most = m; side.create(0, false, lite ? 4 : 6); }
    void remove() { beats = 0; alive = false; health = taken = 0; dying = 0; }
    const float* held = nullptr; // whom the battle area belongs to. The real game ends the battle about a second after it dies. Taking it away may not end it
    bool keep = false; // as when the last to die is not the one the area belongs to: the battle goes on
    void tick(Actor& own, Actor* cast, int player, bool fighting) {
        if (!battle) held = nullptr, lonely = 0; else if (!keep && held && *held <= 0 && ++lonely > 10) { puts("AREA gone"); battle = false; }
        if (alive && health > 0) health = fmin(most, health + regen); // seen in the real game: about 5 per update
        const Vec spot = side.get(2), in = side.get(3); const int n = int(in.y);
        if (!fresh && (spot.w != Spot + (phase ^ 1) || in.w != Order + (phase ^ 1))) violation("fight tag", in);
        if (!fresh && in.y != Idle) {
            orders++;
            if (n < 1 || n > (lite ? 12 : 14) || in.y != float(n)) violation("fight order", in);
            const bool placed = spot.y != Idle; if (placed != (n == 1 || (n > 3 && n < 9))) violation("fight spot", spot);
            if (n == 1 && !alive && !loading) { loading = 12; memcpy(at, &spot, 12); }
            if (n == 2 && alive && in.x > taken) { health -= in.x - taken; taken = in.x; }
            if (n == 3 && alive) remove();
            if (n >= 4 && n <= 7) { // a companion, never the one the player controls
                Actor& a = cast[n - 4];
                if (n - 4 == player) violation("moved player", spot);
                else { a.x = spot.x; a.y = spot.y; a.z = spot.z; }
            }
            if (n == 9 && (alive || focus.most > 0)) { if (!battle) { puts("AREA made"); held = alive ? nullptr : focus.left; } battle = true; }
            if (n == 12 && alive && shy == 1) shy = 0; // shy: 1 attacks once it has a target, 2 never does
            if (n == 12 && alive) target = in.x ? int(in.x) : player + 1;
            if (n == 13 && alive) { motion = in.x; if (in.x == 500) beats = 39; }
            if (n == 14 && !alive) { const int k = int(in.x); if (fighting && k < ordinary) answer = {5000.f + k, 300.f + k, k + 1.f, 0}; else answer.z = -in.x - 1; }
            if (n == 11 || (n == 10 && !stubborn)) battle = false; // the real game does not end it by itself
            if (n == 8 && alive) memcpy(at, &spot, 12);
        }
        if (loading && !--loading) { alive = true; target = 1 + (player + seed) % 4; health = most; taken = 0; created++; printf("ENEMY created %.2f %.2f %.2f, player %.2f %.2f\n", at[0], at[1], at[2], own.x, own.z); }
        if (alive && health > 0) { const double hit = fmin(hits, health); health -= hit; local += hit; }
        if (alive && health > 0 && battle && !shy) { beats++; motion = beats % 40 > 30 || beats % 40 == 0 ? 500.f : 100.f; if (beats % 40 == 0) party -= 30; }
        if (alive && health > 0 && drift) { // each game's own AI: towards its target, and a habit of its own
            const Actor& to = target - 1 == player ? own : cast[target - 1]; const double x = to.x - at[0], z = to.z - at[2], far_ = hypot(x, z), a = orders + beats * .1 * (seed ? -1 : 1);
            if (far_ > 2) { at[0] += float(.25 * x / far_); at[2] += float(.25 * z / far_); }
            at[0] += float(.12 * sin(a)); at[2] += float(.12 * cos(a));
            if (beats % 50 == 49) target = 1 + (target + seed) % 4;
            FILETIME f; GetSystemTimeAsFileTime(&f); printf("FOE %lld %.2f %.2f %d\n", ((int64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000, at[0], at[2], target);
        }
        if (alive && health <= 0) { health = 0; if (!dying++) { killed++; puts("ENEMY killed"); } else if (dying > 10) remove(); }
        if (focus.most > 0 && battle && ++beats % 40 == 0) party -= 30;
        if (focus.most > 0) side.put(0, {focus.health, focus.most, 0, State + phase}); else side.put(0, {float(health), alive ? float(most) : 0, float(taken), State + phase});
        side.put(1, {alive ? at[0] : 0, alive ? at[1] : 0, alive ? at[2] : 0, Place + phase});
        side.put(2, {0, Idle, 0, Spot + phase}); side.put(3, {0, Idle, 0, Order + phase});
        if (!lite) side.put(4, {alive || focus.most > 0 ? 700.f : 0, alive || focus.most > 0 ? float(party) : 0, alive || focus.most > 0 ? 1.f : 0, Team + phase});
        if (!lite) side.put(5, alive ? Vec{float(target), 0, motion, Aim + phase} : Vec{answer.x, answer.y, answer.z, Aim + phase});
        phase ^= 1; fresh = false;
    }
};

// The clock loop of src/Clock.ps1. As in the real game it only runs while the script does.
struct Sky {
    Side side; int phase = 0, n = 0, rest = 0; bool fresh = true, deaf = false; double day = 0, speed = 32;
    static constexpr float Clock = 7823117, Order = 7923119, Idle = -4567123;
    void open(int hhmm) { day = 3 + (hhmm / 100 + hhmm % 100 / 60.) / 24; side.create(0, false, 2); }
    void tick() {
        day += speed * .1 / 86400;
        const Vec in = side.get(1);
        if (!fresh && in.w != Order + (phase ^ 1)) violation("clock tag", in);
        if (!fresh && in.y != Idle) {
            const int what = int(in.y); const double whole = floor(day), now = day - whole;
            if (what < 1 || what > 4 || in.y != float(what) || (what < 3 && !(in.x >= 0 && in.x < 1))) violation("clock order", in);
            if (what < 3 && !deaf) day = whole + in.x + (what == 2 && now > in.x);
            if (what == 3) speed = in.x;
            if (what == 4) speed = 32;
            printf("CLOCKORDER %d %.5f\n", what, in.x);
        }
        if (rest && n == rest * 10) { day = ceil(day) + .25; puts("RESTED"); } // the player camps until 6:00
        side.put(0, {float((day - floor(day)) * 24), float(floor(day)), 0, Clock + phase}); side.put(1, {0, Idle, 0, Order + phase});
        phase ^= 1; fresh = false;
        if (n++ % 5 == 0) { FILETIME f; GetSystemTimeAsFileTime(&f); printf("SKY %lld %.5f %.0f\n", ((int64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000, day, speed); }
    }
};

// The party loop: place, facing and order of each member. Those without an order wander, as the game's AI
// does, in a way of their own in each game.
struct Party {
    Side side; bool holds = false, along = false; int phase = 0, orders = 0, odd = 0, mad[4]{}, seed = 0, free_[4]{9, 9, 9, 9}; bool fresh = true;
    static constexpr float Tag[3] = {8011101, 8023101, 8035101}, Idle = -4567123;
    void open() { side.create(0, false, 12); }
    void tick(Actor* cast, int player, int lane, int party, bool fighting, bool host, bool changing, int n) {
        for (int k = 0; k < 4; k++) {
            Actor& a = cast[k]; const Vec in = side.get(8 + k);
            if (!fresh && in.w != Tag[2] + 10 * k + (phase ^ 1)) violation("party tag", in);
            const bool ordered = !fresh && in.y != Idle; if (ordered) orders++;
            const bool refused = k == player || k == lane || !(party >> k & 1) || (fighting && !holds) || changing;
            if (ordered && host) violation("party order on the host", in);
            if (!refused) mad[k] = 0; else if (ordered && (odd++, ++mad[k] > 2)) violation("party order refused too often", in); // an order or two may cross each change
            if (ordered && in.y <= 1000000 && in.x * in.x + in.z * in.z > 0.8111f) violation("party step", in);
            if (ordered && !refused) {
                free_[k] = 0;
                if (in.y > 1000000) { a.x = in.x; a.y = in.y - 1020000; a.z = in.z; }
                else if (in.y == 999997) { const double left = remainder(atan2(in.x, in.z) * 57.29577951 - a.yaw, 360); a.yaw = remainder(a.yaw + fmax(-16, fmin(16, left)), 360); }
                else if (in.y >= 3 && in.y < 999997) { a.x += in.x; a.z += in.z; a.yaw = atan2(in.x, in.z) * 57.29577951; }
            } else if (k != player && k != lane && !fighting && ++free_[k] > 2) {
                const double w = n * .05 + k + seed * 2, x = cast[player].x - a.x, z = cast[player].z - a.z, far_ = hypot(x, z);
                if (along && far_ > 6) { a.x += .7 * x / far_; a.z += .7 * z / far_; a.yaw = atan2(x, z) * 57.29577951; continue; } // keeps up with the player
                a.x += .2 * sin(w); a.z += .2 * cos(w); a.yaw = remainder(w * 57.29577951, 360);
            }
        }
        for (int k = 0; k < 4; k++) {
            const bool in = party >> k & 1; const Actor& a = cast[k]; const float w = float(10 * k + phase);
            side.put(k, in ? Vec{float(a.x), float(a.y), float(a.z), Tag[0] + w} : Vec{0, Idle, 0, Tag[0] + w});
            side.put(4 + k, in ? Vec{0, float(a.yaw), 0, Tag[1] + w} : Vec{0, Idle, 0, Tag[1] + w}); side.put(8 + k, {0, Idle, 0, Tag[2] + w});
        }
        FILETIME f; GetSystemTimeAsFileTime(&f); printf("PARTY %lld", ((int64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000);
        for (int k = 0; k < 4; k++) printf(" %.2f %.2f", cast[k].x, cast[k].z);
        puts(""); phase ^= 1; fresh = false;
    }
};

static int stealAt; // seconds until the game takes the keyboard, as after a click on its title bar
static LRESULT CALLBACK gameProc(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_KEYDOWN) printf("GAMEKEY %d\n", int(a)); if (m == WM_CLOSE) { puts("CLOSED normally"); ExitProcess(0); } return DefWindowProcW(w, m, a, b); }
// A window for the lobby to sit on. Echoes the invite box so the test can read it.
static DWORD WINAPI windowThread(void* size) {
    WNDCLASSW k{}; k.lpfnWndProc = gameProc; k.lpszClassName = L"FakeGame"; k.hbrBackground = HBRUSH(GetStockObject(DKGRAY_BRUSH)); RegisterClassW(&k);
    const int height = int(INT_PTR(size));
    const HWND w = CreateWindowW(L"FakeGame", L"FINAL FANTASY XV WINDOWS EDITION", WS_POPUP | WS_VISIBLE, 0, 0, height * 16 / 9, height, nullptr, nullptr, nullptr, nullptr);
    SetForegroundWindow(w); SetTimer(w, 1, 200, nullptr);
    wchar_t last[96]{}; bool wasOpen = false, wasShown = false; MSG m; const DWORD began = GetTickCount();
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        const HWND lobby = FindWindowW(L"LucisTogetherLobby", L"Lucis Together");
        if (const HWND edit = lobby ? GetDlgItem(lobby, 10) : nullptr) {
            wchar_t now[96]{}; SendMessageW(edit, WM_GETTEXT, 96, LPARAM(now));
            if (wcscmp(now, last)) { wcscpy(last, now); printf("INVITE %ls\n", now); }
            const bool open = IsWindowVisible(lobby); if (open != wasOpen) { wasOpen = open; puts(open ? "LOBBY open" : "LOBBY closed"); }
        }
        const HWND strip = FindWindowW(L"LucisTogetherLobby", L"Lucis Together status"); const bool shown = strip && IsWindowVisible(strip); if (shown != wasShown) { wasShown = shown; puts(shown ? "BAR shown" : "BAR hidden"); }
        if (stealAt && GetTickCount() - began > DWORD(stealAt) * 1000) { stealAt = 0; SetForegroundWindow(w); SetFocus(w); puts("STOLE the keyboard"); }
        DispatchMessageW(&m);
    }
    return 0;
}

// The co-op menu mod's vectors: two menus, two session flags, and file data that never changes.
static Vec* menuPage;
static DWORD WINAPI menuThread(void* opens) { // each menu: closed, first page, a sub page, first page, closed
    const int at = int(INT_PTR(opens)); bool visible = false; float last[2]{};
    for (int n = 0;; n++) {
        const int t = n - at * 10, which = t >= 80 && t < 160, u = which ? t - 80 : t;
        if (at && t >= 0 && t < 160 && u < 70) {
            const Vec q{u < 40 || u >= 50 ? 1.f : 0.f, 0, 0, (which ? 7643617.f : 7643517.f) + float(n & 1)}, r{q.x, u < 5 ? 1.f : 0.f, float(n), q.w}; _mm_store_ps(&menuPage[which * 8].x, _mm_loadu_ps(&r.x)); // paused for the first half second
            if (u == 0) printf("MENU open %d\n", which + 1);
            if (u == 69) { const Vec z{0, 0, 0, which ? 7643617.f : 7643517.f}; _mm_store_ps(&menuPage[which * 8].x, _mm_loadu_ps(&z.x)); printf("MENU closed %d\n", which + 1); }
        }
        for (int i = 0; i < 2; i++) { // the script only reads these
            Vec f; _mm_storeu_ps(&f.x, _mm_load_ps(&menuPage[16 + i * 8].x));
            if ((f.x != 0 && f.x != 1) || f.y != 0 || f.z != 0 || f.w != 7743629) violation("session flag", f);
            if (f.x != last[i]) { last[i] = f.x; printf("COOP%d %g\n", i, f.x); }
        }
        const HWND e = FindWindowW(L"LucisTogetherLobby", L"Lucis Together entry"); const bool now = e && IsWindowVisible(e);
        if (now != visible) { visible = now; puts(now ? "ENTRY shown" : "ENTRY hidden"); }
        Sleep(100);
    }
}

// The places of src/World.ps1, with ordinary enemies that a battle near the player holds.
struct Places {
    struct Foe { bool alive; float x, y, z, health, most, taken, id; int origin; int go; int dead = 0; } *focused = nullptr;
    Side side; Foe wild[3]{}, *in[8]{}, made[8]{}; int phase = 0, loading = 0, goal = 0, moves = 0, hurts = 0, removed = 0, created = 0; float born = 0, index = 0, place = 0, id = 0, where[3]{}; bool fresh = true;
    static float tag(int i) { return i < 40 ? 7611001.f + i % 5 * 10000 + i / 5 * 20 : 7661001.f + (i - 40) * 10000; }
    int bodies = 0; /* a beaten enemy stays this many updates */ bool stubborn = true; int hit = -1; bool next = false; float force = 0, until = 0; // the player here hurts one of them
    void open(int count, float shift) { side.create(0, false, 43); for (int k = 0; k < count; k++) wild[k] = {true, 105.f + 6 * k + shift, 73, 206, 800, 800, 0, 50925, 1, 0}; }
    void tick(bool battle) {
        if (next && hit >= 0 && hit < 2 && wild[hit].health <= 0) hit++;
        if (battle && hit >= 0 && wild[hit].health > until && phase) wild[hit].health = std::fmax(0.f, wild[hit].health - force);
        for (int k = 0; k < 8; k++) {
            const Vec spot = side.get(k * 5 + 3), act = side.get(k * 5 + 4); Foe* f = in[k];
            if (!fresh && (spot.w != tag(k * 5 + 3) + (phase ^ 1) || act.w != tag(k * 5 + 4) + (phase ^ 1))) violation("place tag", spot);
            if (fresh || !f) continue;
            if (spot.y != -4567123) { f->x = spot.x; f->y = spot.y; f->z = spot.z; moves++; }
            if (act.y == 1 && act.x > f->taken) { f->health -= act.x - f->taken; f->taken = act.x; hurts++; }
            if (act.y == 3) { f->health = 0; removed++; }
            if (act.y == 2 && !(stubborn && f->origin == 1)) { f->alive = false; removed++; }
            if (act.y != -4567123 && act.y != 1 && act.y != 2 && act.y != 3) violation("place order", act);
        }
        const Vec o = side.get(40), s = side.get(41);
        if (!fresh && o.y == 1) {
            const int n = int(o.x); Foe* f = nullptr; int seen = 0; for (Foe& w : wild) if (battle && w.alive && seen++ == n) f = &w;
            if (!f) index = -o.x - 1, place = 0;
            else { index = o.x + 1; place = 0; for (int k = 0; k < 8; k++) if (in[k] == f) place = float(k + 1); for (int k = 0; k < 8 && !place; k++) if (!in[k]) { in[k] = f; f->origin = 1; place = float(k + 1); } }
        }
        if (!fresh && o.y == 4) { if (!in[int(o.x)]) violation("focus", o); else focused = in[int(o.x)]; }
        if (focused && focused->origin == 1) focused = nullptr;
        focus.most = focused && (focused->health > 0 || focused->dead < bodies) && focused->alive ? focused->most : 0; focus.health = focus.most ? focused->health : 0; if (focus.most) focus.left = &focused->health;
        if (!fresh && (o.y == 2 || o.y == 3)) { goal = int(o.z); if (goal < 0 || goal > 7 || in[goal] || loading) violation("create", o); id = o.y == 2 ? o.x : in[int(o.x)] ? in[int(o.x)]->id : 0; where[0] = s.x; where[1] = s.y; where[2] = s.z; made[goal].origin = int(o.y); loading = 10; born = 1; }
        if (loading && !--loading) { made[goal] = {true, where[0], where[1], where[2], 800, 800, 0, id, made[goal].origin, 1}; in[goal] = &made[goal]; born = 2; created++; }
        for (int k = 0; k < 8; k++) if (in[k] && (!in[k]->alive || (in[k]->health <= 0 && ++in[k]->dead > bodies))) in[k] = nullptr; else if (in[k] && in[k]->go) in[k]->x += .1f;
        for (int k = 0; k < 8; k++) {
            const Foe* f = in[k]; const float t = float(phase);
            side.put(k * 5, f ? Vec{f->health, f->most, f->taken, tag(k * 5) + t} : Vec{0, 0, 0, tag(k * 5) + t});
            side.put(k * 5 + 1, f ? Vec{f->x, f->y, f->z, tag(k * 5 + 1) + t} : Vec{0, 0, 0, tag(k * 5 + 1) + t});
            side.put(k * 5 + 2, f ? Vec{f->id, 30, float(f->origin), tag(k * 5 + 2) + t} : Vec{0, 0, 0, tag(k * 5 + 2) + t});
            side.put(k * 5 + 3, {0, -4567123, 0, tag(k * 5 + 3) + t}); side.put(k * 5 + 4, {0, -4567123, 0, tag(k * 5 + 4) + t});
        }
        side.put(42, {index, place, born, tag(42) + phase}); side.put(41, {0, -4567123, 0, tag(41) + phase}); side.put(40, {0, -4567123, 0, tag(40) + phase});
        phase ^= 1; fresh = false;
    }
};
// The way FFXV finds its saves: below USERPROFILE. Prints the first bytes of each slot, and saves into slot 1 as an autosave would.
static void story(bool write) {
    char own[1024]; if (write && GetEnvironmentVariableA("LT_TEST_OWN", own, sizeof own)) { // a program that still knows the player's own file, as Steam does
        FILE* f = fopen(own, "r+b"); const bool put = f && fputs("DAMAGE", f) >= 0; if (f) fclose(f);
        printf("OWN FILE %s\n", put || DeleteFileA(own) || MoveFileA(own, (std::string(own) + "x").c_str()) ? "DAMAGED" : "safe");
    }
    char home[512]{}, at[1024], b[17]{}; GetEnvironmentVariableA("USERPROFILE", home, sizeof home);
    for (int i = 0; i < 3; i++) {
        snprintf(at, sizeof at, "%s\\Documents\\My Games\\FINAL FANTASY XV\\Steam\\76561197960265729\\savestorage\\gameplay\\slot%d", home, i); if (write && i == 1) CreateDirectoryA(at, nullptr);
        strcat(at, "\\gameplay0.save"); memset(b, 0, sizeof b);
        if (write && i == 1) { if (FILE* f = fopen(at, "wb")) { fputs("AUTOSAVE", f); fclose(f); } }
        if (FILE* f = fopen(at, "rb")) { fread(b, 1, 16, f); fclose(f); printf("SLOT%d %s\n", i, b); }
    }
}

// One write per line, so two threads can't mix their lines.
template <class... A> static void say(const char* form, A... a) { char line[256]; const int n = snprintf(line, sizeof line, form, a...); _write(1, line, unsigned(n)); }
// The program's own pause, tip box and dialog window, at the real game's offsets. A tip opens every 4 s for 1.5 s, and every third one closes
// at once. A dialog opens in between, and some open over a tip. Leaving at a count of 0 does nothing, so a count that is off leaves the world stopped.
static uint8_t world[0x4E00000]; // no file size: it only makes the offsets exist
static DWORD WINAPI tipThread(void*) {
    alignas(16) static uint8_t manager[0x400], tip[0x400], settings[32]; static void *tipMethods[16], *methods[16], *holder[2];
    const auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); int counter = 0;
    volatile uint8_t &holds = tip[0x258], &wanted = settings[0xD], &paused = settings[0xC]; volatile int& handle = *reinterpret_cast<int*>(tip + 0x220); handle = -1;
    if (base + 0x45E0090 < world || base + 0x4CEDDE0 > world + sizeof world) { say("TIPS have no room\n"); return 0; }
    tipMethods[11] = base + 0x12B89C0; *reinterpret_cast<void***>(tip) = tipMethods; *reinterpret_cast<void**>(manager + 0x1E8) = tip; *reinterpret_cast<void**>(base + 0x45E0090) = manager;
    methods[3] = base + 0x692D3C0; methods[4] = base + 0xD8C9F0; *reinterpret_cast<void***>(settings) = methods; holder[1] = settings; *reinterpret_cast<void***>(base + 0x4CEDDD8) = holder;
    const auto enter = [&] { if (++counter == 1) wanted = 1; }; const auto leave = [&] { if (--counter == 0) wanted = 0; else if (counter < 0) counter = 0; };
    bool window = false; int opened = 0;
    for (int n = 0;; n++, Sleep(10)) {
        const int t = n % 400;
        if (t == 200) { holds = 1; handle = ++opened; enter(); say("TIP open %d\n", opened); }
        if (opened && t == 200 + (opened % 3 == 0 ? 6 : 150)) { handle = -1; if (holds) leave(); holds = 0; say("TIP closed\n"); }
        const bool dialog = (t >= 20 && t < 120) || (opened % 4 == 1 && t >= 250 && t < 300); // the second kind opens over a tip
        if (dialog != window) { window = dialog; if (dialog) enter(); else leave(); say("DIALOG %s\n", dialog ? "open" : "closed"); const Vec d{dialog ? 1.f : 0.f, float(paused), float(n), 7644017}; _mm_store_ps(&menuPage[56].x, _mm_loadu_ps(&d.x)); }
        else if (dialog && n % 10 == 0) { const Vec d{1, float(paused), float(n), 7644017.f + float(n / 10 & 1)}; _mm_store_ps(&menuPage[56].x, _mm_loadu_ps(&d.x)); }
        if (t == 199) say("TIPS count=%d wanted=%d\n", counter, wanted);
        if (paused != wanted) { paused = wanted; say("WORLD %s\n", paused ? "stops" : "runs"); } // once a frame
    }
}

int main(int c, char** v) {
    if (option(c, v, "--story", 0)) { setvbuf(stdout, nullptr, _IONBF, 0); LoadLibraryW(L"steam_api64.dll"); LoadLibraryW(L"flagrum\\Drautos.dll"); story(option(c, v, "--autosave", 0) != 0); }
    lite = option(c, v, "--lite", 0); const bool lasting = option(c, v, "--lasting", 0) != 0; stealAt = option(c, v, "--steal", 0);
    if (const int h = option(c, v, "--window", 0)) CreateThread(nullptr, 0, windowThread, reinterpret_cast<void*>(INT_PTR(h)), 0, nullptr);
    setvbuf(stdout, nullptr, _IONBF, 0);
    static const GUID anyId{};
    void* unused{};
    if (option(c, v, "--import", 0)) printf("DirectInput8Create -> %08lx\n", DirectInput8Create(GetModuleHandleW(nullptr), 0x800, anyId, &unused, nullptr));
    const int seconds = option(c, v, "--seconds", 20), seed = option(c, v, "--seed", 0), reload = option(c, v, "--reload", 0),
              battle = option(c, v, "--battle", 0), ballast = option(c, v, "--ballast", 64), misalign = option(c, v, "--misalign", 0),
              walk = option(c, v, "--walk", 1), jump = option(c, v, "--jump", 0), again = option(c, v, "--again", 0); // again: jump again this often, in seconds
    // Wall: the companion cannot walk past this x. Trek: both walk apart to this far and back.
    const int wall = option(c, v, "--wall", 0), trek = option(c, v, "--trek", 0), loaded = option(c, v, "--loaded", 0);
    const int calls = option(c, v, "--calls", 0), battleFor = option(c, v, "--battle-for", 2) * 10; int walked = 0, freed = 0, called = 0; // calls: the game pulls a far companion to the player, as recorded
    int ignored = 0;
    const double lift = option(c, v, "--lift", 180) / 100.0; // 1.8 at the recorded 30 fps
    for (int i = 0; i < ballast; i++) {
        auto* p = static_cast<float*>(VirtualAlloc(nullptr, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        for (int j = 0; j < 1 << 18; j++) p[j] = float((j * 7919 + i) % 200000) * 0.5f;
    }
    if (const int m = option(c, v, "--menus", -1); m >= 0) {
        menuPage = static_cast<Vec*>(VirtualAlloc(nullptr, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        menuPage[0] = menuPage[64] = {0, 0, 0, 7643517}; menuPage[8] = menuPage[72] = {0, 0, 0, 7643617}; menuPage[16] = menuPage[24] = {0, 0, 0, 7743629};
        menuPage[80] = {5, 0, 0, 7743629}; // not ours: x is neither 0 nor 1
        if (option(c, v, "--tips", 0)) { menuPage[56] = menuPage[60] = {0, 0, 0, 7644017}; CreateThread(nullptr, 0, tipThread, nullptr, 0, nullptr); }
        CreateThread(nullptr, 0, menuThread, reinterpret_cast<void*>(INT_PTR(m)), 0, nullptr);
    }
    // Compiled template copies: right tags, never updated.
    Side templates[2]; templates[0].create(6517421, false); templates[1].create(6617421, false);
    const float marks[5] = {6317421, 0, 8439513, 7423721, 7543381};
    for (auto& t : templates) for (int i = 0; i < 5; i++) t.put(i, {0, i > 2 ? -4567123.f : 0, 0, (i == 1 ? t.tag : marks[i])});

    // --mod2: the four-lane script of mod 2.0. Members in the game's order.
    const bool mod2 = option(c, v, "--mod2", 0) != 0, requests = option(c, v, "--requests", 1) != 0, directs = option(c, v, "--direct", 1) != 0, events = option(c, v, "--events", 1) != 0, parties = option(c, v, "--parties", 1) != 0;
    const int features = option(c, v, "--features", 191), stuck = option(c, v, "--stuck", 0), out = option(c, v, "--out", 0); // out: the second from which Gladio walks out
    const bool live = option(c, v, "--live", 0) != 0; int backAt = -1, backTo = 0; // live: as recorded with alpha 5. The game's switch takes 0.4 s and is undone 1.4 s later, and the full change does nothing
    int away = 0; // a party change takes everyone away for a moment
    bool whole = true; int undo = option(c, v, "--undo", 0); // stuck: past this x, a character taken directly stops answering
    // --picky: the first way to set the party brings no bodies. --bare: story scripts take the bodies too. Otherwise the people they remove stay where they are, as FFXV's own party change leaves them.
    // --solo: the second from which the story leaves only --solo-party. --insist: how often it takes them out again.
    const bool bare = option(c, v, "--bare", 0), picky = option(c, v, "--picky", 0); bool bring = true; int besideAt[4]{}; int party = option(c, v, "--party", 15), here = party, partyTo = 0, partyAt = -1, insist = option(c, v, "--insist", 0), insistAt = -1; const int story = option(c, v, "--solo", 0), storyParty = option(c, v, "--solo-party", 1);
    // --tied: whoever the story takes out of the party is moved to a far spot and tied there, as in chapter 13. Nothing moves him until he is untied.
    const bool ties = option(c, v, "--tied", 0); int tied = 0; const auto tie = [&](int who, auto& all) { for (int i = 1; i < 4; i++) if (who >> i & 1) { tied |= 1 << i; all[i].x = 60; all[i].z = 160; printf("TIED %d\n", i); } };
    const int menuAt = option(c, v, "--menu-at", 0), menuTo = option(c, v, "--menu-to", 0), deaf = option(c, v, "--deaf", 0); // deaf: the second from which every change is ignored
    int player = option(c, v, "--player", 0), stale = 0, lane = 1, changeAt = -1, changeTo = 0;
    Actor cast[4] = {{100, 73, 200, 37}, {102, 73, 200, 0}, {101, 73, 202, 0}, {99, 73, 202, 0}};
    Actor &noctis = cast[0], &gladio = cast[1];
    // --at-x, --at-z: where everyone starts. --title: seconds at the main menu, where no script runs. --saves-off: what the DLL is told to do.
    for (auto& a : cast) { a.x += option(c, v, "--at-x", 0); a.z += option(c, v, "--at-z", 0); a.y = 73; }
    // --refuse: 1, the first way does nothing. 2, no way works. 3, the first way loads the script anew as well.
    const int refuse = option(c, v, "--refuse", 0); int goAt = -1, goBack = -1, goLand = -1, trips = 0, blocks = 0; bool saving = true; Vec goTo{};
    if (const int t = option(c, v, "--title", 0)) { puts("TITLE"); Sleep(DWORD(t) * 1000); puts("LOADED"); }
    if (ties) { tie(15 & ~party, cast); here = 15; }
    Fight fight; fight.keep = option(c, v, "--keep", 0); if (const int hits = option(c, v, "--hits", 0)) fight.open(hits, option(c, v, "--health", 1000)); fight.regen = option(c, v, "--regen", 0); fight.stubborn = option(c, v, "--stubborn", 0); fight.shy = option(c, v, "--shy", 0); fight.drift = option(c, v, "--drift", 0); fight.seed = option(c, v, "--seed", 0); fight.ordinary = option(c, v, "--ordinary", 0);
    static Places places; if (option(c, v, "--world", 0)) { places.open(int(option(c, v, "--wild", 3)), float(option(c, v, "--shift", 0))); places.hit = int(option(c, v, "--hit-wild", -1)); places.force = float(option(c, v, "--force", 0)); places.until = float(option(c, v, "--until", 0)); places.next = option(c, v, "--next", 0); places.bodies = int(option(c, v, "--bodies", 0)); }
    // --scene: FFXV is in its event mode for this many seconds after the load, and for about a second after each trip. A trip that starts in it leaves it on.
    int sceneTo = option(c, v, "--scene", 0) * 10; const bool keeps = option(c, v, "--keeps", 0) != 0;
    bool joined = false; Side side; side.create(6517421, misalign, mod2 ? 7 : 5);
    Sky sky; if (const int at = option(c, v, "--clock", 0)) sky.open(at); sky.deaf = option(c, v, "--deaf-clock", 0); sky.rest = option(c, v, "--rest", 0);
    const bool holds = features & 32768; const int slow = option(c, v, "--slow", 0); ULONGLONG heldAt = 0; // slow: more milliseconds for each update, as on a slower PC
    Party group; if (features & 4096) { group.seed = option(c, v, "--seed", 0); group.along = option(c, v, "--along", 0); group.holds = features & 32768; group.open(); }
    bool fresh = true; int phase = 0, ticks = 0, commands = 0, challenges = 0, placed = 0, switchAt = -1, reloadAt = reload * 10; const int leave = option(c, v, "--leave", 0) * 10; // load the save again this often, and walk out of the outpost
    float moveX = 0, moveY = 0, moveZ = 0, lastX = 0, lastZ = 0; double moved = 0; int gliding = 0;
    for (int n = 0; n < seconds * 10; n++) {
        Actor& own = mod2 ? cast[player] : joined ? gladio : noctis; Actor& puppet = mod2 ? cast[lane] : joined ? noctis : gladio;
        if (switchAt >= 0) { // the role change stops the old loop for a while
            if (n < switchAt) { Sleep(100); continue; }
            switchAt = -1; joined = true; side.check(); side.destroy(); side.create(6617421, misalign); phase = 0; fresh = true; printf("SWITCHED\n"); continue;
        }
        if (reloadAt && n == reloadAt) { side.check(); side.destroy(); printf("RELOAD\n"); Sleep(1500); side.create(joined ? 6617421 : 6517421, misalign, mod2 ? 7 : 5); fresh = true; }
        if (leave && n && n % leave == 0) { side.check(); side.destroy(); player = 0; joined = false; whole = true; changeAt = -1; cast[0].x = 100; cast[1].x = 102; printf("RELOAD\n"); Sleep(1500); side.create(6517421, misalign, mod2 ? 7 : 5); fresh = true; continue; }
        // Recorded: Gladio's first switch ended with tips that stopped the script, and Noctis was back 0.6 s after they were closed.
        if (undo == 1 && player == 1) { undo = n + 6; side.check(); side.destroy(); printf("TIPS\n"); Sleep(4000); side.create(6517421, misalign, 7); fresh = true; }
        else if (undo > 1 && n >= undo) { undo = 0; player = 0; printf("PUT BACK\n"); }
        if (goAt >= 0 && n >= goAt) { // the script puts the party there. The player hangs in the air while the land loads
            goAt = -1; const int way = int((goTo.y - 1040000) / 40000); const float y = goTo.y - 1060000 - 40000 * float(way); // way 1: the game loads the area anew. 0: the script moves the player
            if (refuse != 2 && !(refuse == 1 && way)) {
                for (int i = 0; i < 4; i++) { cast[i].x = goTo.x + (i ? 2 : 0); cast[i].y = y; cast[i].z = goTo.z + i; cast[i].climb = 0; }
                printf("WENT %d %.2f %.2f %.2f\n", way, goTo.x, y, goTo.z); goLand = n + (way ? 160 : 80); // seen: ground after 16 s, with the script still running
                if (way && refuse == 3) { side.check(); side.destroy(); goBack = -1; player = 0; lane = 1; Sleep(8000); side.create(6517421, misalign, 7); fresh = true; continue; } // seen as well: the script is loaded anew too
            }
        }
        if (goLand >= 0 && n >= goLand) { goLand = -1; trips++; for (auto& a : cast) a.y -= .25; }
        if (goBack >= 0 && n >= goBack) goBack = -1;
        if (n == backAt) { player = backTo; printf("PUT BACK\n"); }
        if (n && (n == option(c, v, "--stall", 0) * 10 || n == option(c, v, "--restall", 0) * 10)) { printf("STALL\n"); Sleep(DWORD(option(c, v, "--blip", option(c, v, "--for", 6) * 1000))); printf("GO\n"); } // a menu stops the script
        const bool fighting = fight.battle || (battle && n >= battle * 10 && (lasting || n < battle * 10 + battleFor));
        const Vec in = side.get(4);
        if (!fresh && (in.w != 7543381.f + (phase ^ 1) || !((mod2 && in.y > 1000000 && in.y <= (features & 2048 ? 1120000 : 1040000)) || in.x * in.x + in.z * in.z <= 0.8111f))) violation("inbox", in);
        side.put(0, {float(puppet.x), float(puppet.y), float(puppet.z), 6317421.f + phase});
        side.put(1, {float(own.x), float(own.y), float(own.z), side.tag + phase + (fighting ? 10000 : 0)});
        side.put(2, {0, float(own.yaw), 0, 8439513.f + phase});
        side.put(3, {in.x, in.y, in.z, 7423721.f + phase});
        side.put(4, {0, -4567123, 0, 7543381.f + phase});
        const bool scene = n < sceneTo;
        if (mod2) { side.put(5, {float(features + (features & 8192 && !scene ? 1024 : 0)), n < away && n > away - 15 ? 0.f : float(features & 512 ? here + 16 * party : here), float((n < away && n > away - 15 ? 0 : 1 << player) | 16 * (lane + 1)), 6817421.f + phase}); side.put(6, {0, float(puppet.yaw), 0, 6917421.f + phase}); }
        ticks++; fresh = false;
        moveX = moveY = moveZ = 0; bool push = false;
        if (lane != player) stale = 0;
        const int code = mod2 && in.y >= 999900 && in.y < 999960 ? int(in.y) - 999900 : -1;
        int nextLane = lane;
        const bool go = mod2 && in.y > 1040000;
        if (go) { if (fighting || changeAt >= 0) violation("go", in); if (goBack >= 0) violation("too soon", in); else { goTo = in; goAt = n + 12; goBack = n + 900; if (scene) printf("CUT SHORT\n"); sceneTo = scene || keeps ? 1 << 30 : n + 185; saving = false; blocks++; printf("GOING %.2f %.2f %.2f\n", in.x, in.y, in.z); } }
        else if (code >= 40) { // set the party
            const int to = code - 40;
            if (!(features & 512) || code == 56) violation("party", in);
            else if (code > 56) { printf("LEAVE %d\n", code - 56); if (!fighting && code - 56 != player && !(party >> (code - 56) & 1)) here &= ~(1 << (code - 56)); }
            else if (!fighting && changeAt < 0 && ((to | 1) >> player & 1)) { bring = !picky || !(to & 1); partyTo = to | 1; partyAt = n + 8; }
            if (code < 56) printf("SET %d\n", to);
        }
        else if (code >= 34 && code < 40) {
            if (!(features & 512)) violation("party", in);
            if (code < 37) { const int who = code - 33; printf("FREE %d\n", who); if (!fighting && who != player && (here & party) >> who & 1) { tied &= ~(1 << who); besideAt[who] = n + 8; } }
            else if (code == 39) { tied |= 2; puts("TIED 1"); } else { puts("PARK"); if (ties) tie(code == 37 ? 14 : 4, cast); }
        }
        else if (code >= 25 && code < 30) { if (!(features & 64) || code > (features & 8192 ? 29 : features & 16384 ? 28 : 27)) violation("save", in); if (code < 27) { saving = code == 26; blocks++; } else if (code == 29) { puts("FREED"); sceneTo = 0; } else if (code == 28) { puts("SAVED"); if (option(c, v, "--story", 0)) ::story(true); } else puts("SHOWN"); }
        else if (code >= 10 && code < 15) { if (code < 14) nextLane = code - 10; else violation("lane", in); }
        else if (code >= 0) {
            const int to = code % 5; const bool direct = code >= 5 && code < 15, event = code >= 15, full = code >= 20 && code < 25, group = code >= 30;
            if ((event && !(features & 32)) || (group && !(features & 128))) violation("event", in);
            if (to > 3 || !(here >> to & 1)) violation("change", in);
            else if (!fighting && !(deaf && n >= deaf * 10) && to != player && changeAt < 0 && (live && full ? false : group ? parties : event ? events : direct ? directs : requests)) { changeTo = to; changeAt = n + (event ? 30 : direct ? 5 : 15); whole = !direct || cast[to].x >= stuck; if (full) changeAt = n + 5; if (group) { party = here = 15; changeAt = n + 25; away = n + 25; } if (live && event && !group) { changeAt = n + 4; backAt = n + 18; backTo = player; } }
            printf("ASK %s %d\n", group ? "party" : full ? "full" : event ? "switch" : direct ? "direct" : "request", to);
        }
        if (story && n == story * 10) { party = storyParty; if (bare) here = party; if (ties) tie(15 & ~party, cast); printf("STORY %d\n", party); }
        for (int i = 0; i < 4; i++) if (besideAt[i] && n >= besideAt[i]) { besideAt[i] = 0; if (i == player) violation("played before he was placed", in); else { cast[i].x = own.x + 1.6; cast[i].y = own.y; cast[i].z = own.z; } }
        if (partyAt >= 0 && n >= partyAt) { party = partyTo; if (bring) for (int i = 0; i < 4; i++) if (party & ~here & 1 << i) { cast[i].x = own.x + 151; cast[i].y = own.y; cast[i].z = own.z - 28; besideAt[i] = n + 8; printf("FAR %d\n", i); } if (bring) here |= party; partyAt = -1; // as seen: he comes back far away, and the script places him beside the player
            printf("PARTY %d\n", party); if (insist && n > story * 10) { insist--; insistAt = n + 20; } }
        if (insistAt >= 0 && n >= insistAt) { insistAt = -1; party = storyParty; if (bare) here = party; printf("STORY %d\n", party); }
        if (menuAt && n == menuAt * 10) { changeTo = menuTo; changeAt = n; } // the game's own character menu
        if (tied >> player & 1) violation("played while tied", in);
        if (code >= 0 || go) {}
        else if (in.y == 999999) { if (joined) violation("late join", in); else switchAt = n + 20; }
        else if (in.y > 0 && mod2 && (lane == player || !(here >> lane & 1))) { if (++stale > 1) violation("kept moving the player or nobody", in); } // the script drops these
        else if (in.y > 0 && (!fighting || holds)) {
            commands++;
            ignored = 0;
            const bool step = in.y >= 3 && in.y < 999997 && (in.x != 0 || in.z != 0);
            // One turn command ends after 0.098 s, long before a real turn is complete.
            if (in.y == 999997 || step) { const double left = remainder(atan2(in.x, in.z) * 57.29577951 - puppet.yaw, 360); puppet.yaw = remainder(puppet.yaw + fmax(-16, fmin(16, left)), 360); }
            if (in.y > 1000000) { // the ground check: no loaded ground, no move
                if (!(tied >> lane & 1) && (!loaded || hypot(in.x - own.x, in.z - own.z) < loaded)) { puppet.x = in.x; puppet.y = in.y - 1020000; puppet.z = in.z; puppet.climb = 0; placed++; printf("PLACE %.2f %.2f %.2f\n", in.x, in.y - 1020000, in.z); }
            } else if (in.y == 999997) {}
            else if (in.y != 999998) { moveX = in.x; moveZ = in.z; push = in.y < 3; }
        } else if (in.y < 0 && in.y != -4567123) challenges++;
        // Recorded on two PCs: in a battle the game calls a far companion at once and again later. The script of
        // feature 32768 keeps hold of him there. A hold runs out by itself after 42 s, or 600 s. Outside a battle a
        // free companion is called within an update while he walks, and after about a second if he stands.
        if (calls) {
            const ULONGLONG at = GetTickCount64(); bool held = in.y > 0 && (!fighting || holds);
            if (!held || at - heldAt > (holds ? 600000u : 42000u)) { held = held && !heldAt; heldAt = held ? at : 0; }
            freed = held ? 0 : freed + 1;
            if (freed && hypot(own.x - puppet.x, own.z - puppet.z) > 25 && (fighting ? freed == 1 || freed % 20 == 0 : freed == 1 ? walked > 0 : freed > 10)) { puppet.x = own.x - 10; puppet.y = own.y; puppet.z = own.z; called++; say("CALLED %d\n", n); }
            walked = moveX != 0 || moveZ != 0 ? 9 : walked > 0 ? walked - 1 : 0; // the stop takes nine updates
        }
        // The party AI runs after the player once nothing holds the companion.
        if (!(in.y > 0) && ++ignored > 4) {
            const double dx = own.x - puppet.x, dz = own.z - puppet.z, gap = hypot(dx, dz);
            if ((trek || loaded) && gap > 3) { moveX = float(dx / gap * .5); moveZ = float(dz / gap * .5); }
        }
        // Recorded too: every move ends in a stopping animation of nine updates, 0.41 to 0.58 units long.
        if (moveX != 0 || moveZ != 0) { lastX = moveX; lastZ = moveZ; gliding = 1; }
        else if (gliding && gliding < 10) {
            static const float glide[] = {.045f, .067f, .065f, .061f, .055f, .047f, .038f, .028f, .017f}; // sum 0.423
            const float size = std::sqrt(lastX * lastX + lastZ * lastZ), f = glide[gliding++ - 1] * (0.4f + 0.35f * size) / 0.423f / size; moveX = lastX * f; moveZ = lastZ * f;
        }
        // From a recorded FFXV run, matched to within 0.07 units: a vertical command
        // sets a speed 1.8 times its size, consecutive ones add up, gravity acts.
        if (push) { const double w = lift * (in.y - 2); puppet.climb = w + (puppet.pushed && w * puppet.climb > 0 ? puppet.climb : 0); }
        puppet.pushed = push; 
        const double ground = loaded && hypot(puppet.x - own.x, puppet.z - own.z) > loaded ? -1000 : 73; // nothing to stand on out there
        if (ground == 73 && puppet.y < 70) puppet.y = 73;
        moveY = float(fmax(ground - puppet.y, puppet.climb - 0.05)); puppet.climb = puppet.y + moveY <= ground + .0001 ? 0 : puppet.climb - 0.1;
        if (mod2 && tied >> lane & 1) moveX = moveY = moveZ = 0;
        FILETIME f; GetSystemTimeAsFileTime(&f);
        say("T %lld %d %.4f %.4f %.4f %.2f %.4f %.4f %.4f %.2f %d %d\n", ((int64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000,
               joined, own.x, own.y, own.z, own.yaw, puppet.x, puppet.y, puppet.z, puppet.yaw, mod2 ? player : joined, mod2 ? lane : !joined);
        if (slow) Sleep(slow);
        for (int frame = 0; frame < 6; frame++) { // ~60 fps
            Sleep(16); if (frame == 3 && fight.side.page) fight.tick(own, cast, mod2 ? player : joined, fighting);
            if (frame == 3 && places.side.page) places.tick(fighting);
            if (frame == 1 && sky.side.page) sky.tick();
            if (frame == 1 && group.side.page) group.tick(cast, player, lane, mod2 ? here : party, fighting, seed == 0, changeAt >= 0, n);
            if (!wall || puppet.x + moveX / 6 < wall || puppet.x >= wall) puppet.x += moveX / 6;
            puppet.y += moveY / 6; puppet.z += moveZ / 6;
            moved += sqrt(moveX * moveX + moveZ * moveZ) / 6;
            if (walk && n > 130 && n < seconds * 10 - 30) { // stop near the end so both sides can settle
                const double a = n * 0.04 + seed, step = 0.025; // stay inside the 12-unit link range
                own.x += step * sin(a); own.z += step * cos(a); own.yaw = a * 57.29577951; own.yaw -= 360 * floor((own.yaw + 180) / 360);
            }
            if (trek && n > 150) { const double t = (n - 150 + frame / 6.0) * .55; own.x = (joined ? 102 : 100) + (joined ? 0 : t < trek ? t : fmax(0, 2 * trek - t)); }
            if (((leave || (out && n >= out * 10)) && (mod2 ? player == 1 : joined)) && (whole || !stuck || own.x < stuck)) own.x += 0.12;
            if (const int up = jump ? n - jump * 10 : -1, air = again && up >= 0 ? up % (again * 10) : up; air >= 0 && air < 7) { const double t = (air + frame / 6.0) / 10; own.y = 73 + fmax(0, 8.66 * t - 12.5 * t * t); } // 1.5 units, as recorded
            else if (jump) own.y = 73;
        }
        if (mod2) for (int i = 1; i < 4; i++) if (tied >> i & 1) cast[i].climb = 0;
        phase ^= 1; if (lane != nextLane) gliding = 0; lane = nextLane;
        if (changeAt >= 0 && n >= changeAt) { player = changeTo; changeAt = -1; printf("PLAYING %d\n", player); }
    }
    if (places.side.page) { places.side.check(); printf("PLACES moves=%d hurts=%d removed=%d created=%d\n", places.moves, places.hurts, places.removed, places.created); for (auto& w : places.wild) printf("WILD %g of %g at %g taken %g\n", double(w.health), double(w.most), double(w.x), double(w.taken)); }
    if (sky.side.page) sky.side.check();
    side.check(); if (fight.side.page) { fight.side.check(); printf("FIGHT created=%d killed=%d orders=%d local=%.0f alive=%d\n", fight.created, fight.killed, fight.orders, fight.local, fight.alive); }
    if (group.side.page) { group.side.check(); printf("PARTYSUM orders=%d refused=%d\n", group.orders, group.odd); }
    for (auto& t : templates) t.check();
    for (auto& t : templates) for (int i = 0; i < 5; i++) if (t.get(i).w != (i == 1 ? t.tag : marks[i]) || t.get(i).x != 0) violation("template", t.get(i));
    if (menuPage && (menuPage[80].x != 5 || menuPage[64].x != 0 || menuPage[72].x != 0)) violation("menu data", menuPage[80]);
    printf("END party=%d here=%d saving=%d trips=%d blocks=%d placed=%d joined=%d ticks=%d commands=%d challenges=%d moved=%.3f violations=%d\n", party, here, saving, trips, blocks, placed, joined, ticks, commands, challenges, moved, violations);
    return violations != 0;
}
