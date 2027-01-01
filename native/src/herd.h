// The game's own enemies, shared between both games. The host decides.
//
// The host gives each of its enemies a key. The guest pairs its own enemies with them: the same
// kind, the nearest first. From then on both count the damage dealt in their own world, as the
// shared fight does, and send running totals. What is left is the highest health less both totals,
// so a lost packet or a pause does no harm: the next message catches up. The guest's enemy is moved
// to where the host's is. An enemy only one game has is left alone for now.
// This file has no Windows calls, so tests can replay it.
#pragma once
#include "link.h"

namespace lt {
struct HerdView { float health, most, taken, spot[3], character; bool there() const { return most > 0; } };
struct HerdOrder { bool move; float spot[3]; float total; }; // total: the remote damage it should have taken, or 0

class Herd {
    static constexpr int N = HerdMsg::Count;
    static constexpr float Reach = 60, Step = 1.2f, Apart = 1, Close = .4f, Lost = 8;
    struct Shared { int place = -1; float raw = 0, seen = 0, taken = 0; double theirs = 0; int64_t at = 0, moved = 0, hit = 0, lost = 0; bool steering = false; }; // theirs: of the whole, 0 to 1
    HerdMsg mine_{}, other_{}; Shared has_[N]; int64_t heard_ = -10000; uint16_t key_ = 0; int alone_ = 0;
    static float flat(const float a[3], const float b[3]) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    const HerdFoe* theirs(uint16_t key) const { for (const HerdFoe& f : other_.foe) if (key && f.key == key) return &f; return nullptr; }
    int at(int place) const { for (int i = 0; i < N; i++) if (mine_.foe[i].key && has_[i].place == place) return i; return -1; }
    // The other game's total may start again from zero, when that game was restarted.
    void count(int i) {
        const HerdFoe* f = theirs(mine_.foe[i].key); if (!f || !(f->most > 0)) return;
        Shared& s = has_[i]; s.theirs += double(f->dealt < s.seen ? f->dealt : f->dealt - s.seen) / f->most; s.seen = f->dealt;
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
public:
    bool host = true;
    void reset(bool isHost, int64_t seed) { *this = Herd{}; host = isHost; key_ = uint16_t(seed * 7919); } // unlike the keys before a restart
    const HerdMsg& message() const { return mine_; }
    void receive(const HerdMsg& m, int64_t now) { other_ = m; heard_ = now; for (int i = 0; i < N; i++) if (mine_.foe[i].key) count(i); }
    int shared() const { int n = 0; for (int i = 0; i < N; i++) n += has_[i].place >= 0 && mine_.foe[i].key && theirs(mine_.foe[i].key); return n; }
    int alone() const { return alone_; }     // enemies here that the friend's game does not share
    // Distance to the friend's copy of the enemy in this place, or -1.
    float apart(int place) const { const int i = at(place); const HerdFoe* f = i < 0 ? nullptr : theirs(mine_.foe[i].key); return f && f->stage == HerdFoe::Alive ? flat(mine_.foe[i].spot, f->spot) : -1; }
    double left(int place) const { const int i = at(place); return i < 0 ? 1 : 1 - mine_.foe[i].dealt / double(mine_.foe[i].most) - has_[i].theirs; }

    // One script update, with the enemy in each place and one order for each.
    void tick(const HerdView v[], int64_t now, HerdOrder out[]) {
        for (int p = 0; p < N; p++) out[p] = HerdOrder{};
        for (int i = 0; i < N; i++) {          // gone, or another enemy has its place
            HerdFoe& m = mine_.foe[i]; Shared& s = has_[i]; if (!m.key || s.place < 0) continue;
            const HerdView& w = v[s.place];
            if (w.there() && w.character == m.character && w.most == m.most && w.taken >= s.taken && !(m.stage == HerdFoe::Dead && w.health > 0)) continue;
            // Usually its body stays for a while. If it went at once, right after a hit that left it almost nothing, it was beaten.
            const double rest = m.most * (1 - s.theirs) - m.dealt;
            if (m.stage == HerdFoe::Alive && !w.there() && rest <= m.most * .1 && now - s.lost < 1500) { if (rest > 0) m.dealt += float(std::ceil(rest)); m.stage = HerdFoe::Dead; }
            s.place = -1; s.at = now; if (m.stage == HerdFoe::Alive) m.stage = HerdFoe::Gone;
        }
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
            const float far_ = flat(w.spot, f->spot);
            s.steering = far_ > (s.steering ? Close : Apart) && far_ < Reach * 2;
            if (!s.steering || now - s.moved < 190) continue;
            s.moved = now; o.move = true;
            const float k = far_ > Lost || far_ < .01f ? 1 : std::fmin(Step / far_, .5f);
            for (int j = 0; j < 3; j++) o.spot[j] = w.spot[j] + (f->spot[j] - w.spot[j]) * k;
        }
    }
};
} // namespace lt
