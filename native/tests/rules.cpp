// Unit checks, plus a movement trace that is compared with src/PartyLink.cs.
#include "fight.h"
#include "herd.h"
#include "clock.h"
#include "memory.h"
#include "roster.h"
#include "party.h"
#include "story.h"
#include "ui_pad.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
inline void lt::log(const char*, ...) {}
using namespace lt;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static int trace(bool place) { // stdin: now got ms seq battle peer[6] own[3] ownYaw ownBattle replica[3]; prior is the last output
    Motion m; m.canPlace = place; float prior[3]; bool have = false; double r[19];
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
    float health = 0, most = 0, taken = 0, at[3]{}; int64_t ready = -1; bool dying = false; int kills = 0, made = 0; float size = 1000, regen = 0; uint8_t target = 0;
    FightView view() const { return {health, most, taken, {at[0], at[1], at[2]}, 0, 0, target}; }
    void run(const FightOrder& o, int64_t now, bool loads) {
        if (health > 0) health = std::fmin(most, health + regen); // after the DLL read it, before its order runs
        if (o.number == 1 && most == 0 && ready < 0) { ready = now + 900; std::memcpy(at, o.spot, 12); taken = 0; if (!loads) ready = -1; }
        if (o.number == 2 && most > 0 && o.value > taken) { health -= o.value - taken; taken = o.value; if (health <= 0) { health = 0; kills++; } }
        if (o.number == 3) health = most = 0;
        if (o.number == 8) std::memcpy(at, o.spot, 12);
        if (o.number == 12) target = uint8_t(o.value);
        if (ready >= 0 && now >= ready) { ready = -1; health = most = size; made++; }
    }
};
static int fights() {
    int seed = 1; const auto dice = [&](int n) { seed = int((uint32_t(seed) * 1103515245u + 12345u) & 0x7fffffff); return (seed >> 8) % n; };
    for (int game = 0; game < 400; game++) {
        Fight f[2]; World w[2]; f[0].reset(true); f[1].reset(false); w[1].size = game % 5 ? 1000 : 1500; // a guest with a stronger enemy
        Pose me[2]{}; me[1].a[0] = 3; FightMsg queue[2][8]; int64_t due[2][8]{}; int slot[2]{};
        const int loss = dice(4) * 15, lag = 20 + dice(300); const bool heals = game % 3 == 0; if (heals && game % 2) w[0].regen = w[1].regen = 5; double hurt[2]{}; // seen in the real game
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
    // The guest's copy follows the host's, whatever its own AI does, and goes for the same person.
    for (int game = 0; game < 40; game++) {
        Fight f[2]; World w[2]; f[0].reset(true); f[1].reset(false); w[0].regen = w[1].regen = 5; Pose me[2]{}; me[1].a[0] = 3; me[0].ms = me[1].ms = 1000; FightOrder o; FightMsg last[2][4]{};
        int64_t now = 1000; double sum = 0, worst = 0; int n = 0, agree = 0, orders = 0; CHECK(!f[0].start(me[0], &me[1]));
        for (int i = 0; i < 400; i++) {
            now += 100;
            for (int k = 0; k < 2; k++) {
                if (dice(10)) f[k].receive(last[1 - k][(i + 1) % 4], now);      // 300 ms late, a tenth lost
                if (w[k].most > 0) { const double a = i * .05 * (k ? -1 : 1) + game; w[k].at[0] += float(.25 * sin(a)); w[k].at[2] += float(.25 * cos(a)); if (!k && i % 60 == 0) w[k].target = uint8_t(1 + dice(4)); if (k && dice(50) == 0) w[k].target = uint8_t(dice(5)); }
                const bool go = f[k].tick(w[k].view(), nullptr, -1, &me[1 - k], now, o); w[k].run(go ? o : FightOrder{}, now, true); orders += k && go;
                last[k][i % 4] = f[k].message();
            }
            if (i > 60) { const double d = std::hypot(w[0].at[0] - w[1].at[0], w[0].at[2] - w[1].at[2]); sum += d; worst = std::fmax(worst, d); n++; agree += w[0].target == w[1].target; }
        }
        if (!game || !(sum / n < 2 && worst < 4 && agree > n * 8 / 10 && orders < 300)) printf("game %d mean %.2f worst %.2f agree %d of %d, orders %d\n", game, sum / n, worst, agree, n, orders);
        CHECK(sum / n < 2 && worst < 4 && agree > n * 8 / 10 && orders < 300);
    }
    { // refusals, a game that cannot load the enemy, and the companion's leash
        Fight f; World w; FightOrder o; f.reset(true); Pose me{}, mate{}, there{}; me.ms = 1000; there.a[0] = 50;
        CHECK(f.start(me, &there)); me.battle = true; CHECK(f.start(me, nullptr)); me.battle = false; CHECK(!f.active());
        CHECK(!f.start(me, nullptr)); int asks = 0; int64_t now = 1000;
        for (int i = 0; i < 600; i++, now += 100) if (f.tick(w.view(), nullptr, -1, nullptr, now, o)) { CHECK(o.number == 1); asks++; }
        CHECK(asks == 3 && f.message().stage == FightMsg::Ended);
        me.ms = now; CHECK(!f.start(me, nullptr)); w.health = w.most = 0;
        CHECK(f.tick(w.view(), nullptr, -1, nullptr, now, o) && o.number == 1); w.health = w.most = 1000; f.tick(w.view(), nullptr, -1, nullptr, now += 100, o);
        there.a[0] = 9; CHECK(!f.tick(w.view(), &mate, 1, &there, now += 200, o));   // close enough: leave it to the AI
        there.a[0] = 12; int pulls = 0;
        for (int i = 0; i < 40; i++) if (f.tick(w.view(), &mate, 1, &there, now += 100, o)) { CHECK(o.number == 5 && o.spotted && o.spot[0] == 12); pulls++; if (pulls == 2) mate.a[0] = o.spot[0]; }
        CHECK(pulls == 2 && mate.a[0] == 12); // asked again after 2 s, then left to the AI
    }
    for (float regen : {0.f, 5.f, 60.f}) { // the friend alone beats an enemy that keeps recovering, as in the first live test
        Fight f; World w; FightOrder o; f.reset(true); Pose me{}; me.ms = 1000; int64_t now = 1000; f.start(me, nullptr);
        for (int i = 0; i < 20; i++, now += 100) w.run(f.tick(w.view(), nullptr, -1, nullptr, now, o) ? o : FightOrder{}, now, true);
        w.regen = regen; FightMsg mate = f.message(); mate.dealt = 250; mate.stage = FightMsg::Alive;
        for (int i = 0; i < 60; i++, now += 100) { f.receive(mate, now); w.run(f.tick(w.view(), nullptr, -1, nullptr, now, o) ? o : FightOrder{}, now, true); }
        CHECK(w.health > 740 && w.health <= 750 + 2 * regen && f.message().dealt == 0);
        mate.dealt = w.most;
        for (int i = 0; i < 20; i++, now += 100) { f.receive(mate, now); w.run(f.tick(w.view(), nullptr, -1, nullptr, now, o) ? o : FightOrder{}, now, true); }
        CHECK(w.kills == 1 && f.message().stage == FightMsg::Dead && f.message().dealt == 0);
    }
    return 0;
}
// Two games with the same enemies, as src/World.ps1 holds them. The link loses and delays, and either
// game may stand still for a while.
static int herds() {
    int seed = 5; const auto dice = [&](int n) { seed = int((uint32_t(seed) * 1103515245u + 12345u) & 0x7fffffff); return (seed >> 8) % n; };
    double sum = 0, worst = 0; int n = 0;
    for (int game = 0; game < 300; game++) {
        struct Side { Herd h; HerdView v[HerdMsg::Count]{}; HerdMake making{}; int64_t born = 0; int answer = 0, removed = 0; HerdMsg queue[8]; int64_t due[8]{}; int slot = 0, kills = 0; int64_t stop = 0, go = 0; } s[2];
        s[0].h.reset(true, 1000 + game); s[1].h.reset(false, 2000 + game);
        const int count = 2 + dice(4), loss = dice(4) * 15, lag = 20 + dice(300); const bool missing = game % 3 == 0, heals = game % 4 == 1, refuse = game % 6 == 3, extra = game % 7 == 4; const int here = count - (missing && refuse);
        // kind and number of each enemy, so the test knows which are the same
        for (int g = 0; g < 2; g++) for (int k = 0; k < count; k++) {
            const int p = g ? count - 1 - k : k; if (g && missing && k == 0) continue;
            const float most = k % 2 && g ? 1200.f : 800.f;
            s[g].v[p] = {most, most, 0, {float(k * 20 + dice(3)), 70, float(dice(3))}, float(100 + k % 2), 1};
        }
        if (extra) s[1].v[6] = {300, 300, 0, {20, 70, 20}, 999, 1};      // only the guest has this one
        double hurt[7]{}; int64_t now = 50000; bool wrong = false;
        if (game % 5 == 2) { s[game % 2].stop = now + 8000; s[game % 2].go = now + 23000; }   // 15 s in a menu
        const auto step = [&](bool hits) {
            now += 100;
            for (int g = 0; g < 2; g++) {
                Side& a = s[g]; if (now >= a.stop && now < a.go) continue;
                for (int q = 0; q < 8; q++) if (a.due[q] && a.due[q] <= now) { a.due[q] = 0; a.h.receive(a.queue[q], now); }
                for (int p = 0; p < HerdMsg::Count; p++) {
                    HerdView& v = a.v[p]; const int k = p < count ? g ? count - 1 - p : p : p == 6 && extra ? 6 : 0; if (!v.there() || v.health <= 0) continue;
                    v.spot[0] += float(dice(5) - 2) * .15f; v.spot[2] += float(dice(5) - 2) * .15f;
                    if (hits && dice(8) == 0) { const float d = float(std::fmin(v.health, 1 + dice(50))); v.health -= d; hurt[k] += double(d) / v.most; if (v.health <= 0) a.kills++; }
                    if (heals && v.health > 0 && dice(40) == 0) v.health = std::fmin(v.most, v.health + 20);
                }
                HerdOrder o[HerdMsg::Count]; HerdMake m; const float me[3]{40, 70, 0}; a.h.tick(a.v, me, true, a.answer, now, o, m);
                if (m.go) { wrong |= !g || a.born || a.v[m.place].most > 0; a.making = m; a.born = now + 900; a.answer = 1; }
                if (a.born && now >= a.born) { a.born = 0; a.answer = 2; if (!refuse) a.v[a.making.place] = {900, 900, 0, {a.making.spot[0], a.making.spot[1], a.making.spot[2]}, a.making.character, 2}; else a.answer = 3; }
                for (int p = 0; p < HerdMsg::Count; p++) {
                    HerdView& v = a.v[p]; wrong |= (!v.there() && (o[p].move || o[p].total || o[p].remove)) || (!g && o[p].remove); if (o[p].remove) { v = {}; a.removed++; continue; } if (v.health <= 0) continue;
                    if (o[p].move) std::memcpy(v.spot, o[p].spot, 12);
                    if (o[p].total > v.taken) { v.health = std::floor(v.health - (o[p].total - v.taken)); v.taken = o[p].total; if (v.health <= 0) { v.health = 0; a.kills++; } }
                }
                Side& b = s[1 - g];
                if (dice(100) >= loss) { const int q = b.slot++ % 8; b.queue[q] = a.h.message(); b.due[q] = now + lag; }
            }
        };
        for (int i = 0; i < 65; i++) step(false);
        CHECK(s[1].h.shared() == here && s[0].h.alone() == count - here && s[1].h.made() == int(missing && !refuse) && s[1].removed == int(extra));
        for (int i = 0; i < 200; i++) { step(i < 20); if (game % 5 != 2 && !loss) for (int p = 0; p < count; p++) if (s[1].h.apart(p) >= 0) { const double d = s[1].h.apart(p); sum += d; worst = std::fmax(worst, d); n++; } }
        for (int k = 0; k < count; k++) {
            const HerdView &a = s[0].v[k], &b = s[1].v[missing && !k ? 7 : count - 1 - k]; if (missing && refuse && k == 0) { CHECK(!a.taken); continue; }
            CHECK((a.health <= 0) == (b.health <= 0));
            if (!heals && a.health > 0) { if (std::fabs(a.health / a.most - (1 - hurt[k])) > .01 || std::fabs(b.health / b.most - (1 - hurt[k])) > .01) printf("herd %d enemy %d: %.3f %.3f, wanted %.3f\n", game, k, a.health / a.most, b.health / b.most, 1 - hurt[k]); CHECK(std::fabs(a.health / a.most - (1 - hurt[k])) < .01 && std::fabs(b.health / b.most - (1 - hurt[k])) < .01); }
        }
        // The game takes one away here. It is made again, whole, and has to catch up with the friend's.
        if (!heals && !refuse && s[1].v[0].health > 0) {
            s[1].v[0] = {}; for (int i = 0; i < 60; i++) step(false);
            const HerdView &a = s[0].v[count - 1], &b = s[1].v[missing ? 6 : 7]; CHECK(s[1].h.shared() == count && a.health > 0 && std::fabs(a.health / a.most - b.health / b.most) < .01);
        }
        for (int i = 0; i < 4000; i++) { bool left = false; for (auto& a : s) for (auto& v : a.v) left |= v.health > 0; if (!left) break; step(true); }
        for (int i = 0; i < 40; i++) step(false);
        if (wrong || s[0].kills != count || s[1].kills != here) { printf("herd %d: wrong %d kills %d %d of %d\n", game, int(wrong), s[0].kills, s[1].kills, count); for (int g = 0; g < 2; g++) for (int p = 0; p < count; p++) printf("  %d.%d %g taken %g at %g key %d stage %d dealt %g\n", g, p, s[g].v[p].health, s[g].v[p].taken, s[g].v[p].spot[0], s[g].h.message().foe[p].key, s[g].h.message().foe[p].stage, s[g].h.message().foe[p].dealt); }
        CHECK(!wrong && s[0].kills == count && s[1].kills == here);
        // New ones in the same places get new keys and start whole.
        for (auto& a : s) for (auto& v : a.v) v = {};
        for (int i = 0; i < 10; i++) step(false);
        for (auto& a : s) for (int p = 0; p < 2; p++) a.v[p] = {500, 500, 0, {float(p * 20), 70, 5}, 300, 1};
        for (int i = 0; i < 40; i++) step(false);
        CHECK(s[1].h.shared() == 2 && s[0].v[0].health == 500 && s[1].v[1].health == 500);
    }
    printf("300 herds: copies %.2f apart, worst %.2f\n", sum / n, worst); CHECK(sum / n < 1.5 && worst < 8);
    return 0;
}
// Enemies that run, each game's by its own AI: 7 units a second, and half of the time to another place than the friend's.
static int runners() {
    srand(3); double sum = 0; int n = 0, far_ = 0, jumps = 0; double steps = 0; int moves = 0;
    for (int game = 0; game < 60; game++) {
        Herd h[2]; HerdView v[2][HerdMsg::Count]{}; h[0].reset(true, 10 + game); h[1].reset(false, 20 + game); HerdMsg queue[2][32]; int64_t due[2][32]{}; int slot[2]{}; float goal[2][2]{}; int64_t turn = 0, now = 50000; const int lag = 60 + rand() % 120;
        for (auto& a : v) a[0] = {800, 800, 0, {0, 70, 0}, 50925, 1};
        for (int i = 0; i < 600; i++) {
            now += 105;
            if (now > turn) { turn = now + 1200 + rand() % 2500; const bool same = rand() % 2; for (int g = 0; g < 2; g++) for (int j = 0; j < 2; j++) goal[g][j] = g && same ? goal[0][j] : float(rand() % 31 - 15); }
            for (int g = 0; g < 2; g++) {
                HerdView& w = v[g][0]; const float x = goal[g][0] - w.spot[0], z = goal[g][1] - w.spot[2], d = std::hypot(x, z); if (d > .8f) { w.spot[0] += x / d * .73f; w.spot[2] += z / d * .73f; }
                for (int q = 0; q < 32; q++) if (due[g][q] && due[g][q] <= now) { due[g][q] = 0; h[g].receive(queue[g][q], now); }
                HerdOrder o[HerdMsg::Count]; HerdMake m; const float me[3]{0, 70, 0}; h[g].tick(v[g], me, true, 0, now, o, m); CHECK(!m.go && (g || !o[0].move));
                if (o[0].move) { const double s = std::hypot(o[0].spot[0] - w.spot[0], o[0].spot[2] - w.spot[2]); steps += s; moves++; jumps += s > 3; std::memcpy(w.spot, o[0].spot, 12); }
                if (rand() % 100 > 5) { const int q = slot[g]++ % 32; queue[1 - g][q] = h[g].message(); due[1 - g][q] = now + lag; }
            }
            if (i > 40) { const double d = std::hypot(v[0][0].spot[0] - v[1][0].spot[0], v[0][0].spot[2] - v[1][0].spot[2]); sum += d; far_ += d > 2; n++; }
        }
    }
    printf("runners: copies %.2f apart, over 2 for %d%% of the time, %.2f units a move, %d%% of the moves over 3\n", sum / n, 100 * far_ / n, steps / moves, 100 * jumps / moves); CHECK(sum / n < 1.1 && far_ * 20 < n && !jumps);
    return 0;
}
// Two players on a delayed, lossy link, picking at random. Each side's script takes
// a while to change character and sometimes ignores the first way of asking.
struct Copy { Roster r; int me = 0, lane = 1, to = -1, at = 0; bool deaf{}, events{}; };
static bool swaps(unsigned seed) {
    srand(seed);
    static Copy side[2]; int64_t now = 1000;
    int sent[2][64][2]; const int delay = rand() % 8, busy = 3 + rand() % 30;
    for (int i = 0; i < 2; i++) { side[i].me = i && rand() % 2 ? rand() % 4 : 0; side[i].lane = rand() % 4; side[i].to = -1; side[i].deaf = rand() % 3 == 0; side[i].events = rand() % 2; side[i].r.begin(i == 0, rand() % 4 ? -1 : rand() % 4); }
    memset(sent, -1, sizeof sent);
    int plays[2]{-1, -1}, wants[2]{-1, -1};
    for (int n = 0; n < 1500; n++, now += 100) {
        const bool quiet = n > 900;                        // nobody picks any more: it must settle
        for (int i = 0; i < 2; i++) {
            Copy& s = side[i]; Roster& r = s.r;
            if (s.to >= 0 && n >= s.at) { s.me = s.to; s.to = -1; }
            r.events(s.events); r.script(s.me, s.lane, 15, false, now); r.check(now);
            sent[i][n % 64][0] = r.me(); sent[i][n % 64][1] = r.want();
            const int from = n - delay - 1;
            if (from >= 0 && (quiet || rand() % 5)) { plays[i] = sent[1 - i][from % 64][0]; wants[i] = sent[1 - i][from % 64][1]; }
            r.peer(from >= 0, plays[i] >= 0, plays[i], wants[i], now);
            if (!quiet && rand() % 40 == 0) r.pick(rand() % 4, now);
            if (!quiet && rand() % 400 == 0 && s.to < 0) s.me = rand() % 4; // changed in the game's own menu
            const float y = r.command(now);
            if (y != 0) {
                r.sent(y, now); const int code = int(y - Roster::Ask);
                if (code >= 10 && code < 15) s.lane = code - 10;
                else if (s.to < 0 && code % 5 != s.me && (code >= 5 ? s.events || code < 15 : !s.deaf)) { s.to = code % 5; s.at = n + busy; }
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
    r.script(0, 2, 7, false, t); r.pick(1, t); CHECK(r.want() == 1 && r.command(t) == Roster::Force + 1 && !r.steady()); r.sent(Roster::Force + 1, t);
    CHECK(r.command(t + 100) == 0); r.check(t + 1500); CHECK(r.command(t + 1500) == Roster::Ask + 1); r.sent(Roster::Ask + 1, t + 1500); r.script(1, 2, 7, false, t + 3000);
    CHECK(r.steady() && !strcmp(r.way(), "game request")); r.pick(0, t + 6000); CHECK(r.command(t + 6000) == Roster::Ask); // the way that worked comes first
    for (int n = 60; n < 180; n++) { r.check(t + n * 100); const float y = r.command(t + n * 100); if (y != 0) r.sent(y, t + n * 100); }
    CHECK(r.want() == 1 && r.explain(why, 96, t + 18000) && strstr(why, "did not switch"));
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(3, t); CHECK(r.command(t) == Roster::Force + 3); r.sent(Roster::Force + 3, t); // direct first, then the game's own switch
    r.check(t + 1400); CHECK(r.command(t + 1400) == 0); r.check(t + 1500); CHECK(r.command(t + 1500) == Roster::Event + 3); r.sent(Roster::Event + 3, t + 1500);
    r.check(t + 5500); CHECK(r.command(t + 5500) == Roster::Both + 3); r.sent(Roster::Both + 3, t + 5500); r.check(t + 9500); CHECK(r.command(t + 9500) == Roster::Force + 3); r.sent(Roster::Force + 3, t + 9500);
    r.script(3, 1, 15, false, t + 10000); CHECK(r.me() == 3 && r.steady() && !strcmp(r.way(), "direct change"));
    r.only(2); r.pick(1, t + 26000); CHECK(r.command(t + 26000) == Roster::Force + 1); r.sent(Roster::Force + 1, t + 26000); r.check(t + 27500); CHECK(r.command(t + 27500) == Roster::Force + 1);
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(1, t);                                          // the game undoes the change, after a long pause
    for (int go = 0; go < 3; go++) {
        const float way[] = {Roster::Force, Roster::Event, Roster::Both};
        t += 3000; r.script(0, 1, 15, false, t); CHECK(r.command(t) == way[go] + 1); r.sent(way[go] + 1, t);
        r.script(1, 1, 15, false, t + 400); CHECK(r.want() == 1); t += 90000; r.script(1, 1, 15, false, t); r.script(0, 1, 15, false, t + 100); CHECK(r.want() == (go < 2 ? 1 : 0));
    }
    CHECK(r.explain(why, 96, t + 200) && strstr(why, "put you back")); t = 1000;
    // As recorded: the direct change is ignored, the switch is undone after 1.4 s and the full change does nothing. It must give up.
    { int me = 0, back = -1, changes = 0; r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(3, t);
      for (int n = 1; n < 900; n++) { const int64_t w = t + n * 100; if (n == back) me = 0; r.script(me, 1, 15, false, w); r.check(w); const float y = r.command(w); if (y != 0) { r.sent(y, w); if (y == Roster::Event + 3) { me = 3; back = n + 14; changes++; } } }
      CHECK(changes >= 1 && changes <= 4 && r.want() == 0 && me == 0); }
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(1, t); r.sent(Roster::Force + 1, t); r.script(1, 1, 15, false, t + 400);
    for (int n = 0; n < 60; n++) r.script(1, 1, 15, false, t + 500 + n * 100);
    r.script(0, 1, 15, false, t + 7000); CHECK(r.want() == 0);                                                          // F5 later on is the player's own choice
    r.begin(true); r.events(true); r.only(Roster::Direct); r.script(0, 1, 15, false, t); r.peer(true, true, 3, 3, t); r.pick(1, t); r.script(0, 3, 15, false, t); // the same character again
    CHECK(!r.refresh(t) && r.command(t) == Roster::Force + 1); r.sent(Roster::Force + 1, t); r.script(1, 3, 15, false, t + 300); CHECK(r.steady() && r.refresh(t + 400) && r.refreshing() && !r.steady());
    CHECK(r.command(t + 400) == Roster::Force); r.sent(Roster::Force, t + 400); r.script(0, 3, 15, false, t + 700); CHECK(r.want() == 1 && r.refreshing() && r.command(t + 700) == Roster::Force + 1);
    r.sent(Roster::Force + 1, t + 700); r.script(1, 3, 15, false, t + 1000); CHECK(!r.refreshing() && r.steady() && r.want() == 1 && r.command(t + 1100) == 0 && !r.refresh(t + 2000));
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); CHECK(!r.refresh(t));                                 // Noctis in front of a wall, never changed by the mod
    r.begin(false); r.script(0, 1, 15, false, t); r.peer(true, false, -1, -1, t); CHECK(r.want() == 1);                 // joiner starts as Gladio
    r.script(1, 1, 15, false, t); CHECK(r.command(t) == Roster::Lane); r.script(1, 0, 15, false, t);
    CHECK(r.theirs() == 0); r.peer(true, false, -1, -1, t + 4000); CHECK(!r.can(0, why, 96, t + 4000) && r.theirs() == 0);               // an older host is Noctis
    r.peer(false, false, -1, -1, t + 5000); CHECK(r.theirs() == 0); r.peer(true, true, 3, 3, t + 6000); r.peer(false, true, 3, 3, t + 7000); CHECK(r.theirs() == 3); r.end(); CHECK(r.theirs() == -1); // the menu keeps him while the signal is gone
    r.begin(false); r.script(0, 1, 15, false, t); CHECK(r.theirs() == -1);
    // The party change leaves the friend's character alone for 0.3 s only. FFXV's own switch still gets 2 s.
    for (int way : {int(Roster::Party), int(Roster::Switch)}) {
        const int wait = way == Roster::Party ? 300 : 2000;
        r.begin(true); r.events(true); r.parties(true); r.only(way); r.script(0, 1, 15, false, t); r.pick(2, t); r.sent(r.command(t), t); r.script(2, 1, 15, false, t + 200);
        r.script(2, 1, 15, false, t + 100 + wait); CHECK(!r.steady()); r.script(2, 1, 15, false, t + 200 + wait); CHECK(r.steady());
    }
    CHECK(character(2) == Roster::Ignis && character(3) == Roster::Prompto && character(-1) == -1);
    for (unsigned seed = 1; seed <= 3000; seed++) if (!swaps(seed)) return 1;
    return 0;
}
// After a character change the companion is put beside the friend at once, unless he is only a few steps off.
// At any other time he walks there.
static int placedAfterChange() {
    for (float off : {2.f, 5.f}) for (bool change : {false, true}) {
        Motion m; m.canPlace = true; float d[3]; Pose me{}, friend_{}, companion{}; friend_.a[0] = 30; companion.a[0] = 30 - off;
        for (int i = 0; i < 5; i++) { friend_.seq = i + 1; friend_.ms = 1000 + i * 100; m.receive(friend_, friend_.ms, i == 0); }
        if (change) m.newCompanion();
        CHECK(m.move(me, companion, 6, nullptr, 1450, d)); CHECK((d[1] > PlaceLow) == (change && off > 3));
        if (change && off > 3) { const float put[3]{d[0], d[1], d[2]}; companion.a[0] = 30; CHECK(m.move(me, companion, 7, put, 1500, d) && d[1] == Hold && !m.fresh); }
    }
    return 0;
}
// Names, distances and angles for the lobby.
static int words() {
    char s[128]; View v;
    // Live pictures: Noctis at yaw -72.6 with Gladio at +0.45,+1.94 on his left.
    CHECK(bearingTo(.45f, 1.94f, -72.6f) < -60 && bearingTo(.45f, 1.94f, -72.6f) > -120);
    CHECK(std::fabs(bearingTo(0, 5, 0)) < .01f && std::fabs(bearingTo(-5, 0, 0) - 90) < .01f && std::fabs(std::fabs(bearingTo(0, -5, 0)) - 180) < .01f);
    v.live = true; v.metres = 34.4f; distanceText(v, s, sizeof s); CHECK(!strcmp(s, "34 m"));
    v.climb = -6; distanceText(v, s, sizeof s); CHECK(!strcmp(s, "34 m, 6 m below you"));
    v.metres = 1500; v.climb = 0; distanceText(v, s, sizeof s); CHECK(!strcmp(s, "1.5 km"));
    for (int i = 0; i < int(State::Count); i++) for (int join = 0; join < 2; join++) for (int waited : {0, 90}) {
        v.state = State(i); v.join = join != 0; strcpy(v.friendName, "WWWWWWWWWWWWWWWW"); headline(v, s, sizeof s);
        CHECK(s[0] && strlen(s) < 48 && advice(v, waited)[0] && strlen(advice(v, waited)) < 100);
    }
    char n[48];
    cleanName("  Nyx\n\x01 Ulric  ", 48, n); CHECK(!strcmp(n, "Nyx Ulric"));
    cleanName("\xe2\x80\xae" "abc", 48, n); CHECK(!strcmp(n, "abc"));                    // right-to-left override
    cleanName("\xff\xfe", 48, n); CHECK(!n[0]);                                        // not UTF-8
    cleanName("\xe3\x83\x8e\xe3\x82\xaf\xe3\x83\x88", 48, n); CHECK(strlen(n) == 9);   // Japanese survives
    cleanName("abcdefghijklmnopqrstuvwxyz", 48, n); CHECK(strlen(n) == 16);
    Pad pad; XINPUT_GAMEPAD g{}; g.wButtons = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    CHECK(!pad.decode(g, 1000) && !pad.decode(g, 1400) && pad.decode(g, 1500) == PadToggle && !pad.decode(g, 9000)); // once per hold
    g.wButtons = XINPUT_GAMEPAD_LEFT_THUMB; CHECK(!pad.decode(g, 9100));                                          // sprint alone does nothing
    g.wButtons = XINPUT_GAMEPAD_DPAD_DOWN; CHECK(pad.decode(g, 9200) == PadDown && !pad.decode(g, 9500) && pad.decode(g, 9601) == PadDown);
    g.wButtons = XINPUT_GAMEPAD_A; CHECK(pad.decode(g, 9700) == PadGo && !pad.decode(g, 9999));
    return 0;
}
// When a joining player is taken to the friend, and when not.
static int trips() {
    float me[3] = {20000, 73, 13750}, peer[3] = {12210, 289.77f, 14667}, d[3]; int64_t t = 1000; Travel v;
    Travel::Seen s{me, peer, true, true, false, false, Where::Map, Where::Map};
    const auto wait = [&](int n) { for (int i = 0; i < n; i++) { t += 100; if (v.tick(s, t, d)) return true; } return false; };
    CHECK(!wait(100) && v.offered(s) && !v.pending());        // never by itself
    CHECK(!Travel::stop(me, peer) && !Travel::stop(peer, me)); peer[0] = 9000; { const float* p = Travel::stop(me, peer); CHECK(p && p[0] < 15000); } peer[0] = 12210;
    v.ask(); s.friendBusy = true; CHECK(!wait(300) && v.note(t)); s.friendBusy = false; s.live = false; CHECK(!wait(300)); s.live = true; CHECK(wait(200));
    CHECK(d[0] == peer[0] && d[2] == peer[2] && std::fabs(d[1] - 1100000 - 290) < .2f && Travel::onMap(d[0], d[2]));
    v.sent(d[1], t); CHECK(v.going() && v.moved() && !wait(20)); std::memcpy(me, peer, 12); me[1] = 290; CHECK(!wait(300) && v.going()); // hangs in the air: no ground yet
    me[1] = 289.77f; CHECK(wait(30) && d[1] == Travel::Shown && !v.pending() && v.trips() == 1 && v.landed()); v.sent(d[1], t); CHECK(wait(1) && d[1] == Travel::Guard);
    while (v.guarding()) v.sent(Travel::Guard, t);
    CHECK(!wait(100) && !v.offered(s));                       // already there
    peer[0] = 23293;
    v.ask(); s.theirs = Where::Elsewhere; CHECK(!v.offered(s) && !wait(50) && v.note(t) && !v.holding() && v.pending()); CHECK(!wait(700) && !v.pending()); // gives up after a minute
    s.theirs = Where::Unknown; peer[0] = 0; CHECK(!v.offered(s)); peer[0] = 23293; CHECK(v.offered(s)); s.mine = Where::Elsewhere; CHECK(!v.offered(s)); s.mine = Where::Map;
    v.ask(); int n = 0; for (int i = 0; i < 40; i++) { peer[1] += 1; if (wait(1)) n++; } CHECK(!n); CHECK(wait(120)); // waits for a jumping friend, but not for ever
    v = Travel{}; me[0] = 21930; v.ask(); CHECK(wait(200)); const float x = d[0]; v.sent(d[1], t); CHECK(!wait(2390) && wait(60) && d[0] == x && std::fabs(d[1] - 1060000 - peer[1] - .25f) < .2f); v.sent(d[1], t); // not moved: the other way
    CHECK(!wait(990) && wait(20) && d[1] == Travel::Shown && !v.moved() && !v.pending()); v.sent(d[1], t); CHECK(wait(1) && d[1] == Travel::Allow); // never left: saving is allowed again
    v = Travel{}; me[0] = 21930; v.ask(); CHECK(wait(200)); v.sent(d[1], t); std::memcpy(me, peer, 12); me[1] = -500; for (int i = 0; i < 300; i++) { me[1] -= 3; CHECK(!wait(1)); } CHECK(!wait(2000) && wait(150) && d[1] < 1080000); // fell: the other way
    { // a friend too far for one trip: a stop on the way, saving stays blocked, and then on to them
        float a[3] = {12210, 289.77f, 14667}, b[3] = {23293, 30, 14301}; s.me = a; s.friend_ = b; v = Travel{}; v.ask(); CHECK(wait(200) && d[0] == 20118.16f && d[1] > 1080000); v.sent(d[1], t);
        a[0] = d[0]; a[1] = 79.75f; a[2] = d[2]; CHECK(!wait(100)); a[1] = 79.43f; CHECK(!v.lost(t) && wait(30) && d[1] == Travel::Shown && v.pending() && !v.landed() && !v.trips()); v.sent(d[1], t); CHECK(wait(1) && d[1] == Travel::Guard);
        while (v.guarding()) v.sent(Travel::Guard, t);
        CHECK(!wait(700) && v.note(t) && wait(400) && d[0] == b[0] && d[1] > 1080000); v.sent(d[1], t); a[0] = b[0]; a[1] = 30.25f; a[2] = b[2]; CHECK(!wait(50)); a[1] = 30; CHECK(wait(30) && v.landed() && v.trips() == 1 && !v.pending());
        v = Travel{}; a[0] = 21930; v.ask(); CHECK(wait(200)); v.sent(d[1], t); CHECK(!v.lost(t + 299000) && v.lost(t + 300000) && !v.lost(t + 400000)); s.me = me; s.friend_ = peer; // the script never came back
    }
    { // FFXV's event mode: wait for its end, and end it when it stays after the trip
        float a[3] = {20000, 73, 13750}; s.me = a; s.scene = true; v = Travel{}; v.ask(); CHECK(!wait(400) && v.note(t) && v.pending()); s.scene = false; CHECK(!wait(90) && wait(60)); v.sent(d[1], t);
        const auto land = [&] { std::memcpy(a, peer, 12); a[1] = peer[1] + .25f; CHECK(!wait(50)); a[1] = peer[1]; CHECK(wait(30) && d[1] == Travel::Shown && v.watching()); while (v.guarding()) v.sent(Travel::Guard, t); return 0; };
        if (land()) return 1;
        CHECK(!wait(5) && !v.watching());                     // FFXV showed its displays by itself
        a[0] = 20000; v.ask(); CHECK(wait(1200)); v.sent(d[1], t); s.scene = true; if (land()) return 1;
        CHECK(!wait(15) && wait(20) && d[1] == Travel::Free && wait(1)); v.sent(d[1], t); CHECK(!wait(35) && v.watching()); s.scene = false; CHECK(!wait(5) && !v.watching());
        a[0] = 20000; v.ask(); CHECK(wait(1200)); v.sent(d[1], t); s.scene = true; if (land()) return 1;
        int asked = 0; for (int i = 0; i < 600; i++) if (wait(1)) { CHECK(d[1] == Travel::Free); v.sent(d[1], t); asked++; } CHECK(asked == 3 && !v.watching()); // and not for ever
        a[0] = 20000; v.ask(); CHECK(!wait(1700) && wait(200)); s.scene = false; s.me = me;
    }
    s.able = false; v = Travel{}; v.ask(); CHECK(!wait(1) && !v.pending());
    return 0;
}
// Who is brought back into the party, when, and what is left behind.
static int parties() {
    static Roster cast; for (unsigned list : {15u, 1u}) { // everyone stands here. Only the first time are they all in the party too
        cast.begin(false); cast.events(true); cast.parties(true); cast.script(0, 1, 15, false, 1000, list); cast.pick(1, 1000); cast.script(0, 1, 15, false, 1100, list);
        const float y = cast.command(1100); CHECK(y == (list == 15 ? Roster::Group : Roster::Force) + 1);
    }
    unsigned have = 1, here = 15; bool bodies = true; int leaves = 0, other = 0, frees = 0, parks = 0, me = 0; bool battle = false, together = true; int64_t t = 1000; Party p; int asks = 0; bool obeys = true; unsigned last = 0;
    const auto run = [&](int n) { asks = 0; for (int i = 0; i < n; i++) { t += 100; const float y = p.tick({have, here, me, battle, true, together}, t); if (y != 0) { if (!Party::command(y)) return false; p.sent(y, t); if (y < Party::Set) { if (y < Party::Park) frees++; else parks++; continue; } if (y > Party::Leave) { here &= ~(1u << int(y - Party::Leave)); leaves++; continue; } asks++; last = unsigned(y - Party::Set) | 1; if (y == Party::Set + float(last - 1)) other++; if (obeys) have = last; if (bodies) here |= have; } } return true; };
    CHECK(run(40) && !asks); battle = true; CHECK(run(100) && !asks); battle = false; together = false; CHECK(run(100) && !asks && !p.finish()); together = true; // too soon, in battle, alone
    p = Party{}; CHECK(run(60) && asks == 1 && have == 3 && p.returned(t) == -1); CHECK(run(30) && last == 3 && p.returned(t) == 1 && p.returned(t) == -1 && p.note(t)); CHECK(run(500) && !asks);
    p.players(3, 2); CHECK(run(60) && asks == 1 && last == 15); p.players(2, 2); CHECK(run(60) && !asks);                // the players took other characters
    p.players(0, 1); have = 3; p.found(); CHECK(run(1) && !p.finish()); p = Party{}; have = 1; CHECK(run(60) && have == 3);
    p.found(); CHECK(p.pending()); CHECK(p.finish() && run(10) && last == 1 && have == 1 && !p.finish());               // only a menu: the story's party is put back at the end
    p = Party{}; have = 5; CHECK(run(60) && have == 7); have = 13; CHECK(run(60) && have == 15); CHECK(p.finish() && run(5) && have == 13); // the story changed it meanwhile
    p = Party{}; have = 1; CHECK(run(60) && have == 3); have = 15; CHECK(run(60) && !asks && !p.finish() && run(10) && have == 15); // it brought everyone back itself: they stay
    p = Party{}; have = 1; CHECK(run(60) && have == 3); obeys = false; p.players(0, 3); CHECK(run(200) && asks >= 1 && have == 3); obeys = true; CHECK(p.finish() && run(60) && have == 1); // a later change fails
    p = Party{}; have = 1; for (int i = 0; i < 6; i++) { CHECK(run(100)); have = 1; } CHECK(run(100) && !asks && have == 1); // the story insists
    p.found(); CHECK(run(60) && asks == 1 && have == 3); me = 1; CHECK(p.finish() && run(5) && !asks && have == 3 && !p.finish()); // never without the character being played
    me = 0; obeys = false; p = Party{}; have = 1; CHECK(run(2000) && asks == 3); CHECK(Party::command(Party::Set) && Party::command(Party::Leave + 3) && !Party::command(Party::Leave) && !Party::command(Travel::Guard) && other > 0);
    // The party and the bodies are two things. A list with him in it is not enough, and a body without him in it is not either.
    obeys = true; p = Party{}; have = 1; here = 1; leaves = 0; CHECK(run(90) && asks == 1 && have == 3 && here == 3 && p.returned(t) == 1); CHECK(p.finish() && run(10) && have == 1 && here == 1 && leaves == 1 && !p.finish()); // he came, and goes with the session
    p = Party{}; have = 3; here = 1; CHECK(run(60) && asks == 1 && here == 3);                                           // in the party, but nowhere to be seen
    p = Party{}; have = 1; here = 1; bodies = false; other = 0; CHECK(run(60) && asks == 1 && have == 3 && p.returned(t) == -1); CHECK(run(120) && other == 1); bodies = true; CHECK(run(200) && here == 3 && p.returned(t) == 1); // the other way next
    p = Party{}; have = 0; CHECK(run(200) && !asks); have = 1; CHECK(run(60) && asks == 1);                             // no answer yet
    // Chapter 13 leaves them standing, tied. He is untied once he is in the party, and only then given to a player. At the end the chapter ties them again.
    p = Party{}; have = 1; here = 15; frees = parks = leaves = 0; CHECK(run(60) && have == 3 && frees == 1 && p.returned(t) == -1 && !parks); CHECK(run(30) && p.returned(t) == 1 && run(300) && frees == 1); CHECK(p.finish() && run(10) && have == 1 && parks == 1 && !leaves && !p.finish());
    p = Party{}; p.players(0, 2); have = 11; here = 15; CHECK(run(60) && have == 15 && frees == 2 && p.finish() && run(10) && have == 11 && parks == 2);
    p = Party{}; have = 1; here = 1; frees = parks = 0; CHECK(run(90) && have == 3 && !frees && p.finish() && run(10) && !parks && here == 1);
    p = Party{}; have = 1; here = 1; leaves = 0; CHECK(run(60) && here == 3); me = 1; CHECK(p.finish() && run(10) && here == 3 && !leaves); me = 0; // never the character being played
    return 0;
}
// Two real links on this PC: names arrive, forged and replayed messages do not.
static int names() {
    uint8_t key[16] = {1, 2, 3}, wrong[16] = {9}; static Link host, guest, thief; const uint32_t here = htonl(0x7F000001); Pose p{}; p.ms = 1;
    CHECK(host.open(false, here, key) && guest.open(true, here, key) && thief.open(true, here, wrong));
    strcpy(host.me.name, "Nyx"); strcpy(guest.me.name, "Crowe\n"); host.me.character = 0; host.me.wants = 2; guest.me.character = 1; guest.me.wants = 9; host.where = Where::Map; guest.where = Where::Title;
    for (int i = 0; i < 40; i++) { p.ms += 100; guest.exchange(p); thief.exchange(p); Sleep(5); host.exchange(p); Sleep(5); }
    CHECK(host.connected() && host.friendKnown && guest.friendKnown && !thief.friendKnown && !strcmp(guest.other.name, "Nyx") && !strcmp(host.other.name, "Crowe"));
    CHECK(guest.other.character == 0 && guest.other.wants == 2 && host.other.character == 1 && host.other.wants == 255);
    CHECK(host.friendWhere == Where::Title && guest.friendWhere == Where::Map);
    host.close(); guest.close(); thief.close(); return 0;
}
// A save crosses the link: only when the host agrees, whole, in spite of loss, and refused if it was changed.
static int stories() {
    CHECK(Story::slotOf(L"C:\\x\\gameplay\\slot12\\gameplay0.save") == 12 && Story::slotOf(L"C:\\slot2\\gameplay0.save") == 2 && Story::slotOf(L"C:\\slot\\gameplay0.save") < 0 && Story::slotOf(L"C:\\x2\\gameplay0.save") < 0 && Story::slotOf(L"C:\\slot1\\universal_data.save") < 0);
    static Share host, guest; Note n; std::vector<uint8_t> save(3215797); unsigned seed = 7; for (auto& b : save) b = uint8_t((seed = seed * 1664525 + 1013904223) >> 24);
    static uint8_t piece[Share::Piece];
    const auto run = [&](int updates, int loss, bool harm) {
        for (int64_t t = 1000; updates--; t += 100) {
            if (guest.next(true, t, n) && int((seed = seed * 1664525 + 1013904223) >> 25) >= loss) {
                host.heard(false, n); const Note want = n;
                if (n.kind == Note::Need) for (uint32_t i = 0; i < uint32_t(Share::Span); i++) if (want.bits[i / 8] >> i % 8 & 1 && host.piece(want.id, want.base + i, piece)) {
                    if (harm) piece[5] ^= 1;
                    if (int((seed = seed * 1664525 + 1013904223) >> 25) >= loss) guest.arrived(want.id, want.base + i, piece);
                }
            }
            if (host.next(false, t, n)) guest.heard(true, n);
        }
    };
    run(20, 0, false); CHECK(guest.guest() == Share::Guest::Off && host.host() == Share::Host::Quiet);
    guest.ask(5); run(20, 0, false); CHECK(host.host() == Share::Host::Asked && guest.guest() == Share::Guest::Asking && !host.piece(5, 0, piece)); // nothing leaves before the answer
    host.refuse(); run(5, 0, false); CHECK(guest.guest() == Share::Guest::Refused && guest.take().empty());
    host.give(save, 7); CHECK(host.host() == Share::Host::Refused);          // no is no, until a new question
    guest.ask(6); run(5, 0, false); host.give({}, 0); run(5, 0, false); CHECK(guest.guest() == Share::Guest::NoSave);
    guest.ask(7); run(5, 0, false); host.give(save, 7); run(60, 0, false); CHECK(guest.guest() == Share::Guest::Ready && guest.take() == save && guest.slot() == 7 && host.host() == Share::Host::Sent);
    guest.ask(8); run(5, 0, false); host.give(save, 7); run(600, 25, false); CHECK(guest.guest() == Share::Guest::Ready && guest.take() == save); // a fifth of everything lost
    guest.ask(9); run(5, 0, false); host.give(save, 7); run(60, 0, true); CHECK(guest.guest() == Share::Guest::Damaged && guest.take().empty());
    return 0;
}
// A friend who steps over something small and then jumps three times. The companion answers a
// push as two recorded PCs did: it rises 13.5 times the push squared, under a gravity of 18.
static int jumps() {
    for (float phase = 0; phase < .11f; phase += .01f) {
        Motion m; m.canPlace = true; float prior[3]{}; bool have = false; double y = 0, speed = 0; int64_t now = 100000; int pushes = 0; double top[4]{};
        for (int i = 0; i < 180; i++, now += 113) {
            Pose p{}, own{}, rep{}; p.seq = i + 1; p.ms = own.ms = now; own.a[0] = 3;
            const float t = float(i % 40) * .113f - 2 + phase; const int round = i / 40;
            if (round == 0 && t > 0 && t < .4f) p.a[1] = .2f;
            if (round > 0 && t > 0) p.a[1] = std::fmax(0.f, 8.66f * t - 12.5f * t * t);
            rep.a[1] = float(y); m.receive(p, now, i == 0);
            float d[3]; const bool go = m.move(own, rep, i + 1, have ? prior : nullptr, now, d); have = go; if (go) std::memcpy(prior, d, 12);
            if (go && d[1] > 2.01f && d[1] < 3) { pushes++; speed = std::sqrt(2 * 18 * 13.5) * (d[1] - 2); }
            for (int k = 0; k < 113; k++) { y += speed * .001; speed -= .018; if (y <= 0) y = speed = 0; if (round < 4) top[round] = std::fmax(top[round], y); }
        }
        CHECK(pushes >= 3 && pushes <= 5); for (int k = 1; k < 4; k++) CHECK(top[k] > 1.1 && top[k] < 1.9);
    }
    return 0;
}
// A guest's clock against a host's, with late messages, stops of either game and jumps by the host.
static int clocks() {
    int seed = 5; const auto dice = [&](int n) { seed = int((uint32_t(seed) * 1103515245u + 12345u) & 0x7fffffff); return (seed >> 8) % n; };
    CHECK(Clock::ahead(1, 23) == 2 && Clock::ahead(23, 1) == -2 && Clock::ahead(5, 5) == 0);
    for (int game = 0; game < 500; game++) {
        Clock k; ClockOrder o; double host = 3 + dice(2400) / 2400., mine = 3 + dice(2400) / 2400., speed = 32; int64_t now = 1000000; int sets = 0, late = 0, hold = 0, busy = 0;
        ClockMsg old[4]{}; for (auto& m : old) m = {float((host - std::floor(host)) * 24), 3};
        const int lag = dice(4), slow = 900 + dice(300);
        for (int i = 0; i < 1500; i++) {
            now += 100; if (hold) hold--; else host += (game % 3 == 2 && i >= 900 && i < slow ? 2.7 : 3.2) / 86400; // or a fight slows it a little
            if (i == 500 && game % 3 == 0) hold = 100;                 // the host loads for 10 s
            if (i == 700 && game % 3 == 1) host = std::floor(host) + 1.25; // the host camps
            mine += speed * .1 / 86400;
            old[i % 4] = {float((host - std::floor(host)) * 24), float(std::floor(host))};
            const ClockView v{float((mine - std::floor(mine)) * 24), float(std::floor(mine))}; const double was = mine;
            if (!k.tick(v, &old[(i + 4 - lag) % 4], now, o)) continue;
            if (i > 1300 && o.number < 4) busy++;
            CHECK(o.number >= 1 && o.number <= 4 && (o.number > 2 || (o.value >= 0 && o.value < 1)));
            if (o.number < 3) { mine = std::floor(mine) + o.value; if (o.number == 2 && was > mine) mine += 1; sets++; late = i; CHECK(o.number == 1 || mine > was); }
            else speed = o.number == 3 ? o.value : 32;
        }
        double d = mine - host; d -= std::round(d);
        CHECK(std::fabs(d) * 86400 < 32 && !busy && sets <= 1 + (game % 3 == 1) && late < 710 && !k.changed() && speed == 32);
        k.tick({5, 3}, &old[0], now, o); int frees = 0; bool ends = false;  // then the link is lost
        for (int i = 0; i < 100; i++) { now += 100; if (k.tick({5, 3}, nullptr, now, o)) { CHECK(o.number == 4); frees++; } ends = !k.changed(); }
        CHECK(ends && frees <= 3);
    }
    return 0;
}
// A host that leaves closes its socket at once, and the guest's next message may bounce before it has read the goodbye.
static int goodbyeBeforeBounce() {
    uint8_t key[16] = {4, 5, 6}; static Link host, guest; const uint32_t here = htonl(0x7F000001); Pose p{}; p.ms = 1;
    for (int round = 0; round < 30; round++) { // whether the bounce comes first is up to the system
        CHECK(host.open(false, here, key) && guest.open(true, here, key));
        for (int i = 0; i < 8; i++) { p.ms += 100; guest.exchange(p); Sleep(2); host.exchange(p); Sleep(2); }
        CHECK(guest.connected() && !guest.other.left);
        host.bye(); host.close(); Sleep(round % 3); p.ms += 100; guest.exchange(p);
        CHECK(!guest.connected() && guest.other.left);
        guest.close();
    }
    return 0;
}

int main(int c, char** v) {
    if (c > 1) return trace(!strcmp(v[1], "place"));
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
    uint32_t ip; uint8_t key[16], back[16]; char text[64] = "LTX-192.168.1.20-";
    for (int i = 0; i < 16; i++) key[i] = uint8_t(i * 37 + 200);
    encodeKey(key, text + strlen(text));
    CHECK(decodeInvite(text, ip, back) && !memcmp(key, back, 16));
    CHECK(!decodeInvite("LTX-1.2.3.4-AAAAAAAAAAAAAAAAAAAAAA==", ip, back)); // public address
    CHECK(!decodeInvite("LT8-10.0.0.1-AAAAAAAAAAAAAAAAAAAAAA==", ip, back));
    CHECK(!decodeInvite("LTX-10.0.0.1-AAAA", ip, back));
    CHECK(wrap(181) == -179 && wrap(-181) == 179);
    if (jumps() || clocks() || fights() || herds() || runners() || rosterRules() || placedAfterChange() || goodbyeBeforeBounce() || trips() || parties() || words() || stories() || names()) return 1;
    puts("PASS jumps at the height a player jumps, clock rules, character rules, the story's party, trips to a friend, 3000 random sessions settle, atomic inbox write, fault recovery, invites, wording, names, controller, a shared save, 400 shared fights and 300 herds with loss, delay and healing");
    return 0;
}
