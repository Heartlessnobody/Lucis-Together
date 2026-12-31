// Unit checks, plus a movement trace that is compared with src/PartyLink.cs.
#include "fight.h"
#include "memory.h"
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
// The script's half of the fight, as src/Combat.ps1 does it.
struct World {
    float health = 0, most = 0, taken = 0, at[3]{}; int64_t ready = -1; bool dying = false; int kills = 0, made = 0; float size = 1000;
    FightView view() const { return {health, most, taken, {at[0], at[1], at[2]}}; }
    void run(const FightOrder& o, int64_t now, bool loads) {
        if (o.number == 1 && most == 0 && ready < 0) { ready = now + 900; std::memcpy(at, o.spot, 12); taken = 0; if (!loads) ready = -1; }
        if (o.number == 2 && most > 0 && o.value > taken) { health -= o.value - taken; taken = o.value; if (health <= 0) { health = 0; kills++; } }
        if (o.number == 3) health = most = 0;
        if (o.number == 8) std::memcpy(at, o.spot, 12);
        if (ready >= 0 && now >= ready) { ready = -1; health = most = size; made++; }
    }
};
static int fights() {
    int seed = 1; const auto dice = [&](int n) { seed = int((uint32_t(seed) * 1103515245u + 12345u) & 0x7fffffff); return (seed >> 8) % n; };
    for (int game = 0; game < 400; game++) {
        Fight f[2]; World w[2]; f[0].reset(true); f[1].reset(false); w[1].size = game % 5 ? 1000 : 1500; // a guest with a stronger enemy
        Pose me[2]{}; me[1].a[0] = 3; FightMsg queue[2][8]; int64_t due[2][8]{}; int slot[2]{};
        const int loss = dice(4) * 15, lag = 20 + dice(300); const bool heals = game % 3 == 0; double hurt[2]{};
        const bool byGuest = game % 2; int64_t now = 100000 + dice(100000);
        FightOrder o;
        const auto step = [&](bool hits) {
            now += 100; me[0].ms = me[1].ms = now;
            for (int i = 0; i < 2; i++) {
                for (int k = 0; k < 8; k++) if (due[i][k] && due[i][k] <= now) { due[i][k] = 0; f[i].receive(queue[i][k], now); } // may arrive out of order
                if (f[i].asked()) f[i].start(me[i], &me[1 - i]);
                if (hits && w[i].health > 0 && dice(4) == 0) { const float d = float(std::fmin(w[i].health, 1 + dice(70))); w[i].health -= d; hurt[i] += d / w[i].size; if (w[i].health <= 0) w[i].kills++; }
                if (heals && w[i].health > 0 && dice(40) == 0) w[i].health = std::fmin(w[i].most, w[i].health + 30);
                if (f[i].tick(w[i].view(), nullptr, -1, &me[1 - i], now, o)) w[i].run(o, now, true); else w[i].run({}, now, true);
                if (dice(100) >= loss) { const int k = slot[1 - i]++ % 8; queue[1 - i][k] = f[i].message(); due[1 - i][k] = now + lag; }
            }
        };
        for (int i = 0; i < 20; i++) step(false);
        CHECK(!f[byGuest].start(me[byGuest], &me[1 - byGuest]));
        for (int i = 0; i < 120 && !(f[0].message().stage == FightMsg::Alive && f[1].message().stage == FightMsg::Alive); i++) step(false);
        CHECK(f[0].message().stage == FightMsg::Alive && f[1].message().stage == FightMsg::Alive && w[0].made == 1 && w[1].made == 1);
        CHECK(std::fabs(w[0].at[0] - w[1].at[0]) < 1e-3 && std::fabs(w[0].at[2] - w[1].at[2]) < 1e-3);
        for (int i = 0; i < 15; i++) step(true);
        for (int i = 0; i < 60; i++) step(false);
        if (!heals && w[0].health > 0) for (int i = 0; i < 2; i++) {            // both games agree, and no damage is lost or counted twice
            CHECK(std::fabs(w[i].health / w[i].size - (1 - hurt[0] - hurt[1])) < 0.004);
        }
        for (int i = 0; i < 3000 && !(w[0].health <= 0 && w[1].health <= 0); i++) step(true);
        for (int i = 0; i < 40; i++) step(true);
        CHECK(w[0].kills == 1 && w[1].kills == 1 && f[0].message().stage == FightMsg::Dead && f[1].message().stage == FightMsg::Dead);
        // The next one clears the body away first. Then the guest calls it off.
        CHECK(!f[0].start(me[0], &me[1]));
        for (int i = 0; i < 120 && !(f[0].message().stage == FightMsg::Alive && f[1].message().stage == FightMsg::Alive); i++) step(false);
        CHECK(w[0].made == 2 && w[1].made == 2 && w[0].health == w[0].size && w[1].health == w[1].size);
        CHECK(!f[1].start(me[1], &me[0]));
        for (int i = 0; i < 60; i++) step(false);
        CHECK(f[0].message().stage == FightMsg::Ended && f[1].message().stage == FightMsg::Ended && w[0].most == 0 && w[1].most == 0);
    }
    { // refusals, a game that cannot load the enemy, and the companion's leash
        Fight f; World w; FightOrder o; f.reset(true); Pose me{}, mate{}, there{}; me.ms = 1000; there.a[0] = 50;
        CHECK(f.start(me, &there)); me.battle = true; CHECK(f.start(me, nullptr)); me.battle = false; CHECK(!f.active());
        CHECK(!f.start(me, nullptr)); int asks = 0; int64_t now = 1000;
        for (int i = 0; i < 600; i++, now += 100) if (f.tick(w.view(), nullptr, -1, nullptr, now, o)) { CHECK(o.number == 1); asks++; }
        CHECK(asks == 3 && f.message().stage == FightMsg::Ended);
        me.ms = now; CHECK(!f.start(me, nullptr)); w.health = w.most = 0;
        CHECK(f.tick(w.view(), nullptr, -1, nullptr, now, o) && o.number == 1); w.health = w.most = 1000; f.tick(w.view(), nullptr, -1, nullptr, now += 100, o);
        there.a[0] = 5; CHECK(!f.tick(w.view(), &mate, 1, &there, now += 200, o));   // close enough: leave it to the AI
        there.a[0] = 9; int pulls = 0;
        for (int i = 0; i < 40; i++) if (f.tick(w.view(), &mate, 1, &there, now += 100, o)) { CHECK(o.number == 5 && o.spotted && std::fabs(o.spot[0] - mate.a[0]) <= 1.41f); mate.a[0] = o.spot[0]; pulls++; }
        CHECK(pulls == 5 && there.a[0] - mate.a[0] < 2.6f);
    }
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
    if (fights()) return 1;
    puts("PASS atomic inbox write, fault recovery, invites, 400 shared fights with loss, delay and healing");
    return 0;
}
