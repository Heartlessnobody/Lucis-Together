// Unit checks, plus a movement trace that is compared with src/PartyLink.cs.
#include "link.h"
#include "memory.h"
#include "roster.h"
#include <cstdio>
#include <cstdlib>
using namespace lt;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static int trace() { // stdin: now got ms seq battle peer[6] own[3] ownYaw ownBattle replica[3]; prior is the last output
    Motion m; float prior[3]; bool have = false; double r[19];
    int n = 0;
    for (;;) {
        for (double& v : r) if (scanf("%lf", &v) != 1) return 0;
        const int64_t now = int64_t(r[0]);
        Pose p{int64_t(r[2]), int(r[3]), r[4] != 0, {}}, own{}, rep{};
        for (int i = 0; i < 6; i++) p.a[i] = float(r[5 + i]);
        for (int i = 0; i < 3; i++) { own.a[i] = float(r[11 + i]); rep.a[i] = float(r[16 + i]); }
        own.a[4] = float(r[14]); own.battle = r[15] != 0;
        if (r[1] == 2) m.drop(); else if (r[1] == 1) m.receive(p, now, n == 0);
        float d[3];
        const bool go = m.move(own, rep, ++n, have ? prior : nullptr, now, d);
        if (go) printf("%.5f %.5f %.5f %s\n", d[0], d[1], d[2], m.gait); else printf("none %s\n", m.away);
        have = go; if (go) memcpy(prior, d, 12);
    }
}
// Two players on a delayed, lossy link, picking at random. Each side's script takes
// a while to change character and sometimes ignores the first way of asking.
struct Copy { Roster r; int me = 0, lane = 1, to = -1, at = 0; bool deaf{}; };
static bool swaps(unsigned seed) {
    srand(seed);
    static Copy side[2]; int64_t now = 1000;
    int sent[2][64][2]; const int delay = rand() % 8, busy = 3 + rand() % 30;
    for (int i = 0; i < 2; i++) { side[i].me = i && rand() % 2 ? rand() % 4 : 0; side[i].lane = rand() % 4; side[i].to = -1; side[i].deaf = rand() % 3 == 0; side[i].r.begin(i == 0, rand() % 4 ? -1 : rand() % 4); }
    memset(sent, -1, sizeof sent);
    int plays[2]{-1, -1}, wants[2]{-1, -1};
    for (int n = 0; n < 1500; n++, now += 100) {
        const bool quiet = n > 900;                        // nobody picks any more: it must settle
        for (int i = 0; i < 2; i++) {
            Copy& s = side[i]; Roster& r = s.r;
            if (s.to >= 0 && n >= s.at) { s.me = s.to; s.to = -1; }
            r.script(s.me, s.lane, 15, false, now); r.check(now);
            sent[i][n % 64][0] = r.me(); sent[i][n % 64][1] = r.want();
            const int from = n - delay - 1;
            if (from >= 0 && (quiet || rand() % 5)) { plays[i] = sent[1 - i][from % 64][0]; wants[i] = sent[1 - i][from % 64][1]; }
            r.peer(from >= 0, plays[i] >= 0, plays[i], wants[i], now);
            if (!quiet && rand() % 40 == 0) r.pick(rand() % 4, now);
            if (!quiet && rand() % 400 == 0 && s.to < 0) s.me = rand() % 4; // changed in the game's own menu
            const float y = r.command(now);
            if (y != 0) {
                r.sent(y, now); const int code = int(y - Roster::Ask);
                if (code >= 10) s.lane = code - 10;
                else if (s.to < 0 && code % 5 != s.me && (code >= 5 || !s.deaf)) { s.to = code % 5; s.at = n + busy; }
            }
        }
    }
    const Copy &a = side[0], &b = side[1];
    if (a.me == b.me || a.lane != b.me || b.lane != a.me || !a.r.steady() || !b.r.steady()) { printf("seed %u: host %d companion %d, joiner %d companion %d\n", seed, a.me, a.lane, b.me, b.lane); return false; }
    return true;
}
static int rosterRules() {
    char why[96]; static Roster r; int64_t t = 1000;
    r.begin(true); CHECK(!r.can(1, why, 96, t) && strstr(why, "Waiting") == nullptr && strstr(why, "2.0 mod"));
    r.fixed(Roster::Noctis); CHECK(!r.can(1, why, 96, t) && strstr(why, "2.0 mod") && r.steady() && r.command(t) == 0); // 1.9.1 mod
    r.script(0, 1, 7, false, t); CHECK(r.want() == 0 && r.command(t) == 0 && r.steady());
    CHECK(!r.can(0, why, 96, t) && !strcmp(why, "You are playing Noctis")); CHECK(!r.can(3, why, 96, t) && !strcmp(why, "Ignis is not in your party"));
    CHECK(r.can(2, why, 96, t) && !why[0]);
    r.peer(true, true, 2, 2, t); CHECK(!r.can(2, why, 96, t) && !strcmp(why, "Your friend is playing Prompto")); CHECK(!r.steady() && r.command(t) == Roster::Lane + 2);
    r.script(0, 2, 7, true, t); CHECK(!r.can(1, why, 96, t) && !strcmp(why, "Finish the battle first"));
    r.script(0, 2, 7, false, t); r.pick(1, t); CHECK(r.want() == 1 && r.command(t) == Roster::Ask + 1 && !r.steady()); r.sent(Roster::Ask + 1, t);
    CHECK(r.command(t + 100) == 0); r.check(t + 4000); CHECK(r.command(t + 4000) == Roster::Force + 1); r.sent(Roster::Force + 1, t + 4000); r.script(1, 2, 7, false, t + 5000);
    CHECK(r.steady() && r.lastDirect()); r.pick(0, t + 6000); CHECK(r.command(t + 6000) == Roster::Force); // the way that worked comes first
    for (int n = 60; n < 260; n++) { r.check(t + n * 100); const float y = r.command(t + n * 100); if (y != 0) r.sent(y, t + n * 100); }
    CHECK(r.want() == 1 && r.explain(why, 96, t + 22500) && strstr(why, "did not switch"));
    r.begin(false); r.script(0, 1, 15, false, t); r.peer(true, false, -1, -1, t); CHECK(r.want() == 1);                 // joiner starts as Gladio
    r.script(1, 1, 15, false, t); CHECK(r.command(t) == Roster::Lane); r.script(1, 0, 15, false, t);
    r.peer(true, false, -1, -1, t + 4000); CHECK(!r.can(0, why, 96, t + 4000) && r.theirs(t + 4000) == 0);               // an older host is Noctis
    CHECK(character(2) == Roster::Ignis && character(3) == Roster::Prompto && character(-1) == -1);
    for (unsigned seed = 1; seed <= 3000; seed++) if (!swaps(seed)) return 1;
    return 0;
}
int main(int c, char**) {
    if (c > 1) return trace();
    AddVectoredExceptionHandler(1, onFault);
    alignas(16) Vec slot{0, 5, 0, 9}, want{0, 5, 0, 9}, next{1, 2, 3, 9}, got{};
    CHECK(lt_swap(&slot, &want, &next) == 1 && !memcmp(&slot, &next, 16));
    CHECK(lt_swap(&slot, &want, &next) == 0);                 // someone else got there first
    CHECK(lt_copy(&got, &slot, 16) && !memcmp(&got, &slot, 16));
    auto* p = static_cast<char*>(VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD old; VirtualProtect(p + 4096, 4096, PAGE_NOACCESS, &old);
    CHECK(lt_copy(&got, p + 4080, 16) == 1);
    CHECK(lt_copy(&got, p + 4090, 16) == 0);                  // faults half way through
    CHECK(lt_swap(p + 4096, &want, &next) == 0);
    CHECK(lt_store12(p + 4096, &next) == 0);
    VirtualFree(p, 0, MEM_RELEASE);
    CHECK(lt_copy(&got, p, 16) == 0 && lt_swap(p, &want, &next) == 0);
    uint32_t ip; uint8_t key[16], back[16]; char text[64] = "LT9-192.168.1.20-";
    for (int i = 0; i < 16; i++) key[i] = uint8_t(i * 37 + 200);
    encodeKey(key, text + strlen(text));
    CHECK(decodeInvite(text, ip, back) && !memcmp(key, back, 16));
    CHECK(!decodeInvite("LT9-1.2.3.4-AAAAAAAAAAAAAAAAAAAAAA==", ip, back)); // public address
    CHECK(!decodeInvite("LT8-10.0.0.1-AAAAAAAAAAAAAAAAAAAAAA==", ip, back));
    CHECK(!decodeInvite("LT9-10.0.0.1-AAAA", ip, back));
    CHECK(wrap(181) == -179 && wrap(-181) == 179);
    if (rosterRules()) return 1;
    puts("PASS character rules, 3000 random sessions settle, atomic inbox write, fault recovery, invites");
    return 0;
}
