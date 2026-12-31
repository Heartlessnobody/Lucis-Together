// Stand-in for ffxv_s.exe. It runs the 1.9.1 graph's data protocol from
// src/Graph.ps1 (two phases, 100 ms apart) over private heap memory and prints
// what each actor did. It has no AI, collision, animation or engine scheduling,
// so a pass here says nothing about how the companion looks in FFXV.
#include <windows.h>
#include <unknwn.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <xmmintrin.h>

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID*, IUnknown*);
struct Vec { float x, y, z, w; };
struct Actor { double x, y, z, yaw, climb = 0; bool pushed = false; };
static int option(int c, char** v, const char* name, int fallback) {
    for (int i = 1; i + 1 < c; i++) if (!strcmp(v[i], name)) return atoi(v[i + 1]);
    return fallback;
}
// Copies of the actors' transforms, as the engine would keep them.
static float* transforms;
static void publish(const Actor& a, const Actor& b) {
    if (!transforms) transforms = static_cast<float*>(VirtualAlloc(nullptr, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    const Actor* actors[] = {&a, &b};
    for (int i = 0; i < 2; i++) {
        const float h = float(actors[i]->yaw / 57.29577951), s = sinf(h), c = cosf(h); float* m = transforms + 100 + i * 400;
        const float world[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, float(actors[i]->x), float(actors[i]->y), float(actors[i]->z), 1};
        memcpy(m, world, sizeof world);
        const float pair[8] = {float(actors[i]->x), float(actors[i]->y), float(actors[i]->z), 1, 0, sinf(h / 2), 0, cosf(h / 2)};
        memcpy(m + 40, pair, sizeof pair);
        memcpy(m + 80, world + 12, 12); m[87] = 1; // a position with an unrelated unit vector behind it
    }
}
static int violations;
static void violation(const char* what, Vec v) { violations++; printf("VIOLATION %s %g %g %g %g\n", what, v.x, v.y, v.z, v.w); }

struct Side { // five live slots, six with mod 2.0, separated by canaries as neighbouring node fields would be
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

// The fight loop of src/Combat.ps1, with a loading delay and an enemy that loses
// `hits` health per update to this game's own party.
struct Fight {
    Side side; int phase = 0, loading = 0, dying = 0, created = 0, killed = 0, orders = 0, hits = 0; bool fresh = true, alive = false, battle = false, stubborn = false; double regen = 0;
    double health = 0, most = 0, taken = 0, local = 0; float at[3]{};
    static constexpr float State = 7121521, Place = 7221637, Spot = 7321843, Order = 7331957, Idle = -4567123;
    void open(int h, int m) { hits = h; most = m; side.create(0, false); }
    void remove() { alive = false; health = taken = 0; dying = 0; }
    void tick(Actor& own, Actor* cast, int player) {
        if (alive && health > 0) health = fmin(most, health + regen); // seen in the real game: about 5 per update
        const Vec spot = side.get(2), in = side.get(3); const int n = int(in.y);
        if (!fresh && (spot.w != Spot + (phase ^ 1) || in.w != Order + (phase ^ 1))) violation("fight tag", in);
        if (!fresh && in.y != Idle) {
            orders++;
            if (n < 1 || n > 11 || in.y != float(n)) violation("fight order", in);
            const bool placed = spot.y != Idle; if (placed != (n == 1 || (n > 3 && n < 9))) violation("fight spot", spot);
            if (n == 1 && !alive && !loading) { loading = 12; memcpy(at, &spot, 12); }
            if (n == 2 && alive && in.x > taken) { health -= in.x - taken; taken = in.x; }
            if (n == 3 && alive) remove();
            if (n >= 4 && n <= 7) { // a companion, never the one the player controls
                Actor& a = cast[n - 4];
                if (n - 4 == player) violation("moved player", spot);
                else { a.x = spot.x; a.y = spot.y; a.z = spot.z; }
            }
            if (n == 9 && alive) battle = true;
            if (n == 11 || (n == 10 && !stubborn)) battle = false; // the real game does not end it by itself
            if (n == 8 && alive) memcpy(at, &spot, 12);
        }
        if (loading && !--loading) { alive = true; health = most; taken = 0; created++; printf("ENEMY created %.2f %.2f %.2f, player %.2f %.2f\n", at[0], at[1], at[2], own.x, own.z); }
        if (alive && health > 0) { const double hit = fmin(hits, health); health -= hit; local += hit; }
        if (alive && health <= 0) { health = 0; if (!dying++) { killed++; puts("ENEMY killed"); } else if (dying > 10) remove(); }
        side.put(0, {float(health), alive ? float(most) : 0, float(taken), State + phase});
        side.put(1, {alive ? at[0] : 0, alive ? at[1] : 0, alive ? at[2] : 0, Place + phase});
        side.put(2, {0, Idle, 0, Spot + phase}); side.put(3, {0, Idle, 0, Order + phase});
        phase ^= 1; fresh = false;
    }
};

// A window for the lobby to sit on. Echoes the invite box so the test can read it.
static DWORD WINAPI windowThread(void* size) {
    WNDCLASSW k{}; k.lpfnWndProc = DefWindowProcW; k.lpszClassName = L"FakeGame"; k.hbrBackground = HBRUSH(GetStockObject(DKGRAY_BRUSH)); RegisterClassW(&k);
    const int height = int(INT_PTR(size));
    const HWND w = CreateWindowW(L"FakeGame", L"FINAL FANTASY XV WINDOWS EDITION", WS_POPUP | WS_VISIBLE, 0, 0, height * 16 / 9, height, nullptr, nullptr, nullptr, nullptr);
    SetForegroundWindow(w); SetTimer(w, 1, 200, nullptr);
    wchar_t last[96]{}; bool wasOpen = false; MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        const HWND lobby = FindWindowW(L"LucisTogetherLobby", L"Lucis Together");
        if (const HWND edit = lobby ? GetDlgItem(lobby, 10) : nullptr) {
            wchar_t now[96]{}; SendMessageW(edit, WM_GETTEXT, 96, LPARAM(now));
            if (wcscmp(now, last)) { wcscpy(last, now); printf("INVITE %ls\n", now); }
            const bool open = IsWindowVisible(lobby); if (open != wasOpen) { wasOpen = open; puts(open ? "LOBBY open" : "LOBBY closed"); }
        }
        DispatchMessageW(&m);
    }
    return 0;
}

int main(int c, char** v) {
    if (const int h = option(c, v, "--window", 0)) CreateThread(nullptr, 0, windowThread, reinterpret_cast<void*>(INT_PTR(h)), 0, nullptr);
    setvbuf(stdout, nullptr, _IONBF, 0);
    static const GUID anyId{};
    void* unused{};
    if (option(c, v, "--import", 0)) printf("DirectInput8Create -> %08lx\n", DirectInput8Create(GetModuleHandleW(nullptr), 0x800, anyId, &unused, nullptr));
    const int seconds = option(c, v, "--seconds", 20), seed = option(c, v, "--seed", 0), reload = option(c, v, "--reload", 0),
              battle = option(c, v, "--battle", 0), ballast = option(c, v, "--ballast", 64), misalign = option(c, v, "--misalign", 0),
              walk = option(c, v, "--walk", 1), jump = option(c, v, "--jump", 0);
    const double lift = option(c, v, "--lift", 180) / 100.0; // 1.8 at the recorded 30 fps
    for (int i = 0; i < ballast; i++) {
        auto* p = static_cast<float*>(VirtualAlloc(nullptr, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        for (int j = 0; j < 1 << 18; j++) p[j] = float((j * 7919 + i) % 200000) * 0.5f;
    }
    // Compiled template copies: right tags, never updated.
    Side templates[2]; templates[0].create(6517421, false); templates[1].create(6617421, false);
    const float marks[5] = {6317421, 0, 8439513, 7423721, 7543381};
    for (auto& t : templates) for (int i = 0; i < 5; i++) t.put(i, {0, i > 2 ? -4567123.f : 0, 0, (i == 1 ? t.tag : marks[i])});

    // --mod2: the four-lane script of mod 2.0. Members in the game's order.
    const bool mod2 = option(c, v, "--mod2", 0) != 0, requests = option(c, v, "--requests", 1) != 0;
    const int party = option(c, v, "--party", 15), menuAt = option(c, v, "--menu-at", 0), menuTo = option(c, v, "--menu-to", 0);
    int player = option(c, v, "--player", 0), stale = 0, lane = 1, changeAt = -1, changeTo = 0;
    Actor cast[4] = {{100, 73, 200, 37}, {102, 73, 200, 0}, {101, 73, 202, 0}, {99, 73, 202, 0}};
    Actor &noctis = cast[0], &gladio = cast[1];
    bool joined = false; Side side; side.create(6517421, misalign, mod2 ? 6 : 5);
    Fight fight; if (const int hits = option(c, v, "--hits", 0)) fight.open(hits, option(c, v, "--health", 1000)); fight.regen = option(c, v, "--regen", 0); fight.stubborn = option(c, v, "--stubborn", 0);
    bool fresh = true; int phase = 0, ticks = 0, commands = 0, challenges = 0, switchAt = -1, reloadAt = reload * 10;
    float moveX = 0, moveY = 0, moveZ = 0; double moved = 0;
    for (int n = 0; n < seconds * 10; n++) {
        Actor& own = mod2 ? cast[player] : joined ? gladio : noctis; Actor& puppet = mod2 ? cast[lane] : joined ? noctis : gladio;
        if (switchAt >= 0) { // the role change stops the old loop for a while
            if (n < switchAt) { Sleep(100); continue; }
            switchAt = -1; joined = true; side.check(); side.destroy(); side.create(6617421, misalign); phase = 0; fresh = true; printf("SWITCHED\n"); continue;
        }
        if (reloadAt && n == reloadAt) { side.check(); side.destroy(); printf("RELOAD\n"); Sleep(1500); side.create(joined ? 6617421 : 6517421, misalign, mod2 ? 6 : 5); fresh = true; }
        const bool fighting = fight.battle || (battle && n >= battle * 10 && n < battle * 10 + 20);
        const Vec in = side.get(4);
        if (!fresh && (in.w != 7543381.f + (phase ^ 1) || !(in.x * in.x + in.z * in.z <= 0.8111f))) violation("inbox", in);
        side.put(0, {float(puppet.x), float(puppet.y), float(puppet.z), 6317421.f + phase});
        side.put(1, {float(own.x), float(own.y), float(own.z), side.tag + phase + (fighting ? 10000 : 0)});
        side.put(2, {0, float(own.yaw), 0, 8439513.f + phase});
        side.put(3, {in.x, in.y, in.z, 7423721.f + phase});
        side.put(4, {0, -4567123, 0, 7543381.f + phase});
        if (mod2) side.put(5, {2, float(party), float(1 << player | 16 * (lane + 1)), 6817421.f + phase});
        ticks++; fresh = false;
        moveX = moveY = moveZ = 0; bool push = false;
        if (lane != player) stale = 0;
        const int code = mod2 && in.y >= 999900 && in.y < 999920 ? int(in.y) - 999900 : -1;
        int nextLane = lane;
        if (code >= 10) { if (code < 14) nextLane = code - 10; else violation("lane", in); }
        else if (code >= 0) {
            const int to = code % 5; const bool direct = code >= 5;
            if (to > 3 || !(party >> to & 1)) violation("change", in);
            else if (!fighting && to != player && changeAt < 0 && (direct || requests)) { changeTo = to; changeAt = n + (direct ? 5 : 15); }
            printf("ASK %s %d\n", direct ? "direct" : "request", to);
        }
        if (menuAt && n == menuAt * 10) { changeTo = menuTo; changeAt = n; } // the game's own character menu
        if (code >= 0) {}
        else if (in.y == 999999) { if (joined) violation("late join", in); else switchAt = n + 20; }
        else if (in.y > 0 && mod2 && (lane == player || !(party >> lane & 1))) { if (++stale > 1) violation("kept moving the player or nobody", in); } // the script drops these
        else if (in.y > 0 && !fighting) {
            commands++;
            const bool step = in.y >= 3 && in.y < 999997 && (in.x != 0 || in.z != 0);
            // One turn command ends after 0.098 s, long before a real turn is complete.
            if (in.y == 999997 || step) { const double left = remainder(atan2(in.x, in.z) * 57.29577951 - puppet.yaw, 360); puppet.yaw = remainder(puppet.yaw + fmax(-16, fmin(16, left)), 360); }
            if (in.y == 999997) {}
            else if (in.y != 999998) { moveX = in.x; moveZ = in.z; push = in.y < 3; }
        } else if (in.y < 0 && in.y != -4567123) challenges++;
        // From a recorded FFXV run, matched to within 0.07 units: a vertical command
        // sets a speed 1.8 times its size, consecutive ones add up, gravity acts.
        if (push) { const double w = lift * (in.y - 2); puppet.climb = w + (puppet.pushed && w * puppet.climb > 0 ? puppet.climb : 0); }
        puppet.pushed = push; moveY = float(fmax(73 - puppet.y, puppet.climb - 0.05)); puppet.climb = puppet.y + moveY <= 73.0001 ? 0 : puppet.climb - 0.1;
        FILETIME f; GetSystemTimeAsFileTime(&f);
        printf("T %lld %d %.4f %.4f %.4f %.2f %.4f %.4f %.4f %.2f %d %d\n", ((int64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000,
               joined, own.x, own.y, own.z, own.yaw, puppet.x, puppet.y, puppet.z, puppet.yaw, mod2 ? player : joined, mod2 ? lane : !joined);
        for (int frame = 0; frame < 6; frame++) { // ~60 fps
            Sleep(16); publish(own, puppet); if (frame == 3 && fight.side.page) fight.tick(own, cast, mod2 ? player : joined);
            puppet.x += moveX / 6; puppet.y += moveY / 6; puppet.z += moveZ / 6;
            moved += sqrt(moveX * moveX + moveZ * moveZ) / 6;
            if (walk && n > 130 && n < seconds * 10 - 30) { // stop near the end so both sides can settle
                const double a = n * 0.04 + seed, step = 0.025; // stay inside the 12-unit link range
                own.x += step * sin(a); own.z += step * cos(a); own.yaw = a * 57.29577951; own.yaw -= 360 * floor((own.yaw + 180) / 360);
            }
            if (jump && n >= jump * 10 && n < jump * 10 + 8) own.y = 73 + 1.05 * sin((n - jump * 10 + frame / 6.0) / 8 * 3.14159265);
            else if (jump) own.y = 73;
        }
        phase ^= 1; lane = nextLane;
        if (changeAt >= 0 && n >= changeAt) { player = changeTo; changeAt = -1; printf("PLAYING %d\n", player); }
    }
    side.check(); if (fight.side.page) { fight.side.check(); printf("FIGHT created=%d killed=%d orders=%d local=%.0f alive=%d\n", fight.created, fight.killed, fight.orders, fight.local, fight.alive); }
    for (auto& t : templates) t.check();
    for (auto& t : templates) for (int i = 0; i < 5; i++) if (t.get(i).w != (i == 1 ? t.tag : marks[i]) || t.get(i).x != 0) violation("template", t.get(i));
    printf("END joined=%d ticks=%d commands=%d challenges=%d moved=%.3f violations=%d\n", joined, ticks, commands, challenges, moved, violations);
    return violations != 0;
}
