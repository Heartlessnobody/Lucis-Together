// The game's own enemies, shared between both games. The host decides.
//
// The host gives each of its enemies a key. The guest pairs its own enemies with them: the same
// kind, the nearest first. From then on both count the damage dealt in their own world, as the
// shared fight does, and send running totals. What is left is the highest health less both totals,
// so a lost packet or a pause does no harm: the next message catches up. The guest's enemy is moved
// to where the host's is.
//
// An enemy the guest lacks is made there, near the guest and after a short wait, in case the game
// brings its own. An enemy the host lacks is taken away from the guest, but only beside enemies the
// host does have: the host's game lists its enemies only during a battle.
// This file has no Windows calls, so tests can replay it.
#pragma once
#include "link.h"

namespace lt {
struct HerdView { float health, most, taken, spot[3], character; int origin; bool there() const { return most > 0; } };
struct HerdOrder { bool move, remove; float spot[3]; float total; }; // total: the remote damage it should have taken, or 0
struct HerdMake { bool go; float character, spot[3]; int place; };   // an enemy to make, one at a time

class Herd {
    static constexpr int N = HerdMsg::Count;
    static constexpr float Reach = 60, Lead = 150, Apart = 1, Close = .4f, Lost = 8, Near = 50, Beside = 40;
    struct Shared { int place = -1; float raw = 0, taken = 0; double seen = 0, theirs = 0; int64_t at = 0, moved = 0, hit = 0, lost = 0; bool steering = false; }; // theirs: of the whole, 0 to 1
    struct Missing { uint16_t key = 0; int tries = 0; int64_t since = 0, at = 0; }; // the host's enemies that are not here
    Missing missing_[N]; uint16_t making_ = 0; int goal_ = 0; int64_t makeAt_ = 0, extra_[N]{}, removed_[N]{};
    struct Pace { float x, z; } pace_[N]{}; // how fast each of the friend's enemies runs, units a second
    HerdMsg mine_{}, other_{}; Shared has_[N]; int64_t heard_ = -10000; uint16_t key_ = 0; int alone_ = 0;
    static float flat(const float a[3], const float b[3]) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    const HerdFoe* theirs(uint16_t key) const { for (const HerdFoe& f : other_.foe) if (key && f.key == key) return &f; return nullptr; }
    int at(int place) const { for (int i = 0; i < N; i++) if (mine_.foe[i].key && has_[i].place == place) return i; return -1; }
    // The other game's total may start again from zero, when that game was restarted.
    void count(int i) {
        const HerdFoe* f = theirs(mine_.foe[i].key); if (!f || !(f->most > 0)) return;
        Shared& s = has_[i]; const double part = double(f->dealt) / f->most; // a part, as its copy may have another highest health
        if (part < s.seen - .001) s.theirs += part; else s.theirs += std::fmax(0., part - s.seen);
        s.seen = part;
    }
    // A free line, or the one that ended longest ago. The other game no longer needs those it does not list.
    int line() const {
        int best = -1; int64_t score = 0;
        for (int i = 0; i < N; i++) {
            if (!mine_.foe[i].key) return i;
            if (has_[i].place >= 0) continue;
            const int64_t s = has_[i].at + (theirs(mine_.foe[i].key) ? int64_t(1) << 50 : 0);
            if (best < 0 || s < score) { best = i; score = s; }
        }
        return best;
    }
    void take(int i, uint16_t key, int place, const HerdView& v) {
        HerdFoe& m = mine_.foe[i];
        if (m.key != key) { m = HerdFoe{}; m.key = key; has_[i] = Shared{}; }   // the same key again: it came back, and keeps its totals
        m.dealt = m.most > 0 ? m.dealt * v.most / m.most : std::fmax(0.f, v.most - v.health - v.taken);
        m.stage = HerdFoe::Alive; m.most = v.most; m.character = v.character; std::memcpy(m.spot, v.spot, 12);
        Shared& s = has_[i]; s.place = place; s.raw = v.most - v.health - v.taken; s.taken = v.taken; s.steering = false; s.hit = s.moved = 0; count(i);
    }
    void pair(const HerdView v[], int64_t now) {
        if (host) { for (int p = 0; p < N; p++) if (v[p].there() && v[p].health > 0 && at(p) < 0) { const int i = line(); if (i < 0) return; if (!++key_) ++key_; take(i, key_, p, v[p]); } return; }
        if (now - heard_ > 1200) return;
        for (;;) {
            const HerdFoe* best = nullptr; int place = -1; float least = Reach;
            for (const HerdFoe& f : other_.foe) {
                if (!f.key || f.stage != HerdFoe::Alive) continue;
                bool had = false; for (int i = 0; i < N; i++) had |= mine_.foe[i].key == f.key && (has_[i].place >= 0 || mine_.foe[i].stage == HerdFoe::Dead);
                if (had) continue;
                for (int p = 0; p < N; p++) if (v[p].there() && v[p].health > 0 && v[p].character == f.character && at(p) < 0 && flat(v[p].spot, f.spot) < least) { least = flat(v[p].spot, f.spot); best = &f; place = p; }
            }
            if (!best) return;
            int i = -1; for (int k = 0; k < N; k++) if (mine_.foe[k].key == best->key) i = k;
            if (i < 0 && (i = line()) < 0) return;
            take(i, best->key, place, v[place]);
        }
    }
    bool mineHas(uint16_t key) const { for (int i = 0; i < N; i++) if (mine_.foe[i].key == key && (has_[i].place >= 0 || mine_.foe[i].stage == HerdFoe::Dead)) return true; return false; }
    Missing* missing(uint16_t key) { for (Missing& m : missing_) if (m.key == key) return &m; return nullptr; }
    // The guest's side: make what is missing. `answer`: the script's, 1 making, 2 made, 3 failed.
    void make(const HerdView v[], const float me[3], bool battle, int answer, int64_t now, HerdOrder out[], HerdMake& order) {
        for (Missing& m : missing_) if (m.key && (!theirs(m.key) || theirs(m.key)->stage != HerdFoe::Alive || mineHas(m.key))) m = Missing{};
        if (making_) {
            const HerdFoe* f = theirs(making_); Missing* m = missing(making_);
            if (v[goal_].there()) {
                const bool right = f && v[goal_].character == f->character;
                if (right && !mineHas(making_)) { int i = -1; for (int k = 0; k < N; k++) if (mine_.foe[k].key == making_) i = k; if (i < 0) i = line(); if (i >= 0) take(i, making_, goal_, v[goal_]); made_++; }
                else if (!right) { out[goal_].remove = true; removed_[goal_] = now; }
                making_ = 0;
            } else if ((answer == 3 && now - makeAt_ > 300) || now - makeAt_ > 12000) { if (m) m->at = now; refused_++; making_ = 0; }
            return;
        }
        if (now - heard_ > 1200 || answer == 1) return;
        for (const HerdFoe& f : other_.foe) {
            if (!f.key || f.stage != HerdFoe::Alive || mineHas(f.key)) continue;
            Missing* m = missing(f.key);
            if (!m) { if ((m = missing(0))) { m->key = f.key; m->since = now; } continue; }
            if (flat(f.spot, me) > Near) { m->since = now; continue; }
            // Outside battle the game does not list its own, so give it longer to start one.
            if (now - m->since < (battle ? 1500 : 4000) || m->tries >= 3 || (m->tries && now - m->at < 3000)) continue;
            int place = -1; for (int p = 0; p < N; p++) if (!(v[p].most > 0)) place = p;
            if (place < 0) return;
            m->tries++; m->at = makeAt_ = now; making_ = f.key; goal_ = place;
            order = HerdMake{true, f.character, {f.spot[0], f.spot[1], f.spot[2]}, place}; return;
        }
    }
    // The guest's side: take away what the host does not have.
    void clear(const HerdView v[], int64_t now, HerdOrder out[]) {
        int alive = 0; for (const HerdFoe& f : other_.foe) alive += f.key && f.stage == HerdFoe::Alive;
        for (int p = 0; p < N; p++) {
            const HerdView& w = v[p]; const int i = at(p); const HerdFoe* f = i < 0 ? nullptr : theirs(mine_.foe[i].key);
            bool extra = w.there() && w.health > 0 && now - heard_ < 1200 && !(making_ && p == goal_);
            if (i >= 0) extra = extra && w.origin > 1 && (!f || f->stage == HerdFoe::Gone);  // a copy whose original the host's game took away
            else if (w.origin == 1) {
                bool beside = false; for (const HerdFoe& h : other_.foe) beside |= h.key && h.stage == HerdFoe::Alive && flat(h.spot, w.spot) < Beside;
                extra = extra && beside && alive < N;    // a full list may leave some out
            }
            if (!extra) { extra_[p] = now; continue; }
            if (now - extra_[p] < 3000 || now - removed_[p] < 3000) continue;
            removed_[p] = now; out[p] = HerdOrder{}; out[p].remove = true; cleared_++;
        }
    }
    int made_ = 0, refused_ = 0, cleared_ = 0;
public:
    bool host = true;
    int made() const { return made_; }
    int refused() const { return refused_; }
    int cleared() const { return cleared_; }
    void reset(bool isHost, int64_t seed) { *this = Herd{}; host = isHost; key_ = uint16_t(seed * 7919); } // unlike the keys before a restart
    const HerdMsg& message() const { return mine_; }
    void receive(const HerdMsg& m, int64_t now) {
        const float s = std::fmax(.06f, float(now - heard_) / 1000);
        for (int i = 0; i < N; i++) {
            const HerdFoe &a = other_.foe[i], &b = m.foe[i]; const bool known = b.key && a.key == b.key && s < .6f && flat(a.spot, b.spot) < 4; Pace& p = pace_[i];
            p = known ? Pace{p.x * .5f + (b.spot[0] - a.spot[0]) / s * .5f, p.z * .5f + (b.spot[2] - a.spot[2]) / s * .5f} : Pace{};
        }
        other_ = m; heard_ = now; for (int i = 0; i < N; i++) if (mine_.foe[i].key) count(i); }
    uint16_t key(int place) const { const int i = at(place); return i < 0 ? uint16_t(0) : mine_.foe[i].key; }
    void parted() { other_ = HerdMsg{}; }    // the friend is gone. What was dealt so far stays counted
    int shared() const { int n = 0; for (int i = 0; i < N; i++) n += has_[i].place >= 0 && mine_.foe[i].key && theirs(mine_.foe[i].key); return n; }
    int alone() const { return alone_; }     // enemies here that the friend's game does not share
    // Distance to the friend's copy of the enemy in this place, or -1.
    float apart(int place) const { const int i = at(place); const HerdFoe* f = i < 0 ? nullptr : theirs(mine_.foe[i].key); return f && f->stage == HerdFoe::Alive ? flat(mine_.foe[i].spot, f->spot) : -1; }
    double left(int place) const { const int i = at(place); return i < 0 ? 1 : 1 - mine_.foe[i].dealt / double(mine_.foe[i].most) - has_[i].theirs; }

    // One script update, with the enemy in each place and one order for each.
    // `me`: where the player here stands.
    void tick(const HerdView v[], const float me[3], bool battle, int answer, int64_t now, HerdOrder out[], HerdMake& order) {
        for (int p = 0; p < N; p++) out[p] = HerdOrder{};
        order = HerdMake{};
        for (int i = 0; i < N; i++) {          // gone, or another enemy has its place
            HerdFoe& m = mine_.foe[i]; Shared& s = has_[i]; if (!m.key || s.place < 0) continue;
            const HerdView& w = v[s.place];
            if (w.there() && w.character == m.character && w.most == m.most && w.taken >= s.taken && !(m.stage == HerdFoe::Dead && w.health > 0)) continue;
            // Usually its body stays for a while. If it went at once, right after a hit that left it almost nothing, it was beaten.
            const double rest = m.most * (1 - s.theirs) - m.dealt;
            if (m.stage == HerdFoe::Alive && !w.there() && rest <= m.most * .1 && now - s.lost < 1500) { if (rest > 0) m.dealt += float(std::ceil(rest)); m.stage = HerdFoe::Dead; }
            s.place = -1; s.at = now; if (m.stage == HerdFoe::Alive) m.stage = HerdFoe::Gone;
        }
        if (!host) make(v, me, battle, answer, now, out, order);
        pair(v, now);
        alone_ = 0; for (int p = 0; p < N; p++) { const int i = at(p); alone_ += v[p].there() && v[p].health > 0 && (i < 0 || !theirs(mine_.foe[i].key)); }
        for (int i = 0; i < N; i++) {
            HerdFoe& m = mine_.foe[i]; Shared& s = has_[i]; if (!m.key || s.place < 0 || m.stage != HerdFoe::Alive) continue;
            const HerdView& w = v[s.place]; HerdOrder& o = out[s.place]; const HerdFoe* f = theirs(m.key);
            // What is missing and was not taken for the friend happened here. Health it recovers is taken away again.
            const float raw = w.most - w.health - w.taken; if (raw > s.raw) m.dealt += raw - s.raw;
            if (raw > s.raw || w.taken > s.taken) s.lost = now;
            if (!f && s.theirs <= 0) m.dealt = std::fmax(0.f, raw); // not shared, so it may recover
            s.raw = raw; s.taken = w.taken; std::memcpy(m.spot, w.spot, 12);
            double left = std::floor(double(m.most) * (1 - s.theirs) - m.dealt + .01);
            if (w.health <= 0) { if (left > 0) m.dealt += float(left); m.stage = HerdFoe::Dead; continue; } // beaten here, so the friend's total has to agree
            if (!host && f && f->stage == HerdFoe::Dead) left = 0;
            if (left <= 0) { if (now - s.hit >= 500) { s.hit = now; o.total = w.taken + w.most * 2; } continue; }
            if (w.health > left) o.total = w.taken + w.health - float(left);
            if (host || !f || f->stage != HerdFoe::Alive || now - heard_ > 1200) continue;
            // Aim at where it is by now: the message was on its way for a while, and the move takes an update.
            const Pace& p = pace_[f - other_.foe]; const float ahead = std::hypot(p.x, p.z) > 1.5f ? std::fmin(float(now - heard_) + Lead, 400.f) / 1000 : 0;
            const float goal[3]{f->spot[0] + p.x * ahead, f->spot[1], f->spot[2] + p.z * ahead}, far_ = flat(w.spot, goal);
            s.steering = far_ > (s.steering ? Close : Apart) && far_ < Reach * 2;
            if (!s.steering || now - s.moved < 90) continue;
            s.moved = now; o.move = true;
            const float k = far_ > Lost || far_ < .01f ? 1 : .5f;
            for (int j = 0; j < 3; j++) o.spot[j] = w.spot[j] + (goal[j] - w.spot[j]) * k;
        }
        if (!host) clear(v, now, out);
    }
};
} // namespace lt
