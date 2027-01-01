// The game's own enemies, as src/World.ps1 publishes them: six places, each with
// its own orders, and one order for all. Mode=world checks them on one PC. With a friend, herd.h
// decides the orders.
#pragma once
// Included by bridge.h after Slot.

namespace lt {
static constexpr float TagPlace = 7611001, TagWorldOrder = 7661001, TagWorldSpot = 7671001, TagWorldAnswer = 7681001; // src/World.ps1
static constexpr int Places = 6;
// The tag of a vector of World.ps1, or 0. Five for each place, 10000 apart, and the places 20 apart.
inline float worldTag(float w) {
    if (w < TagPlace || w > TagWorldAnswer + 1) return 0;
    const int d = int(w) - int(TagPlace), kind = d / 10000, k = d % 10000;
    return kind < 5 ? k % 20 < 2 && k / 20 < Places ? w - float(k % 20) : 0 : k < 2 ? w - float(k) : 0;
}

class World {
    Slot at_[Places][5], order_, spot_, answer_; bool ready_; int phase_; int64_t bindAt_, seen_;
    int step_, next_, target_, made_, foe_, listed_; int64_t stepAt_, askedAt_, reportAt_; bool ok_, waiting_, gone_[Places]; float from_[3], to_[3], health_, best_; char line_[200];
    struct Now { float health, most, taken, spot[3], character, yaw; int origin; bool there() const { return most > 0 && health > 0; } } now_[Places];
    bool bind(Slot* slots, int count) {
        Slot* found[Places * 5 + 3]{};
        for (int i = 0; i < count; i++) {
            Slot& s = slots[i];
            if (!worldTag(s.tag) || !s.sample() || s.flips < 3) continue;
            const int d = int(s.tag) - int(TagPlace), k = d / 10000 < 5 ? d % 10000 / 20 * 5 + d / 10000 : Places * 5 + d / 10000 - 5;
            if (found[k]) return false; // never guess between two
            found[k] = &s;
        }
        for (Slot* s : found) if (!s) return false;
        for (int k = 0; k < Places; k++) for (int j = 0; j < 5; j++) at_[k][j] = *found[k * 5 + j];
        order_ = *found[Places * 5]; spot_ = *found[Places * 5 + 1]; answer_ = *found[Places * 5 + 2];
        phase_ = -1; log("Places for %d of the game's own enemies ready", Places); return ready_ = true;
    }
    bool ask(int number, float x, int place = 0, const float* spot = nullptr) {
        return (!spot || put(spot_, phase_, spot[0], spot[1], spot[2])) && put(order_, phase_, x, float(number), float(place));
    }
    bool move(int k, const float p[3]) { return put(at_[k][3], phase_, p[0], p[1], p[2]); }
    bool hurt(int k, float total) { return put(at_[k][4], phase_, total, 1, 0); }
    bool fall(int k) { return put(at_[k][4], phase_, 0, 3, 0); } // dies, without a reward
    bool remove(int k) { return put(at_[k][4], phase_, 0, 2, 0); }
    static float flat(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    int pick(int origin) const { for (int k = 0; k < Places; k++) if (now_[k].there() && now_[k].origin == origin) return k; return -1; }
    int empty() const { for (int k = Places - 1; k >= 0; k--) if (!(now_[k].most > 0)) return k; return -1; }
    void result(const char* name, bool ok) { ok_ &= ok; log("WORLD %s %s: %s", name, ok ? "PASS" : "FAIL", line_); }
    void go(int step, int64_t t) { step_ = step; stepAt_ = t; waiting_ = false; }
    template <class... A> void say(const char* f, A... a) { snprintf(line_, sizeof line_, f, a...); }

    // One-PC check in an ordinary battle. Each step ends with one result line.
    void check(const Pose& me, int64_t t) {
        const float near_[3]{me.a[0] + 4, me.a[1], me.a[2] + 4}, side_[3]{me.a[0] - 4, me.a[1], me.a[2] + 4};
        const auto making = [&](const char* name, int number, float x, const float* where, int next) {
            if (!waiting_) {
                if (answer_.v.z == 1 && t - stepAt_ < 15000) return; // the one before is still loading
                made_ = empty(); if (made_ < 0) { say("no free place"); result(name, false); go(next, t); return; }
                std::memcpy(to_, where, 12); if (ask(number, x, made_, where)) { waiting_ = true; stepAt_ = t; } return;
            }
            const Now& n = now_[made_];
            if (n.there()) {
                say("after %.1f s in place %d, character %.0f, health %.0f of %.0f, asked for %.1f,%.1f,%.1f, appeared at %.1f,%.1f,%.1f", double(t - stepAt_) / 1000, made_, n.character, n.health, n.most, to_[0], to_[1], to_[2], n.spot[0], n.spot[1], n.spot[2]);
                result(name, true); log("SHOT world-%s", name); std::memcpy(from_, n.spot, 12); go(next, t);
            } else if (answer_.v.z == 3 || t - stepAt_ > 12000) { say("%s after %.1f s", answer_.v.z == 3 ? "the game refused it" : answer_.v.z == 2 ? "it was made, but is not there" : "no answer", double(t - stepAt_) / 1000); result(name, false); made_ = -1; go(next, t); }
        };
        switch (step_) {
        case 0:
            if (!stepAt_) { stepAt_ = t; ok_ = true; log("World: walk to ordinary enemies and start a battle. Do not kill them quickly"); }
            if (!me.battle) return;
            go(1, t); listed_ = -1; return;
        case 1: // give each a place, one every 0.2 s
            if (t - askedAt_ > 200) { askedAt_ = t; if (answer_.v.x < 0) next_ = 0; ask(1, float(next_)); next_ = (next_ + 1) % 8; }
            if (t - stepAt_ < 4000) return;
            foe_ = pick(1); if (foe_ < 0) { if (me.battle) { if (t - stepAt_ > 20000) { say("no enemy got a place in 20 s of battle"); result("places", false); go(10, t); } return; } go(0, t); return; }
            { int n = 0; for (const Now& x : now_) n += x.there(); say("%d enemies have a place", n); result("places", true); log("SHOT world-places"); }
            std::memcpy(from_, now_[foe_].spot, 12); std::memcpy(to_, from_, 12); to_[0] += from_[0] < me.a[0] ? -2.f : 2.f; best_ = 99; go(2, t); return;
        case 2: // move one of them
            if (!now_[foe_].there()) { go(1, t); return; }
            best_ = std::fmin(best_, flat(now_[foe_].spot, to_));
            if (best_ > .6f && t - stepAt_ < 3000) { if (t - askedAt_ > 200) { askedAt_ = t; move(foe_, to_); } return; }
            say("came within %.1f of a spot 2.0 away", best_); result("move", best_ <= .6f); health_ = now_[foe_].health; go(3, t); return;
        case 3: { // take a tenth of its health
            const Now& n = now_[foe_]; const float want = std::ceil(n.most / 10);
            if (n.most > 0 && n.taken < want && t - stepAt_ < 2000) { if (t - askedAt_ > 300) { askedAt_ = t; health_ = n.health; hurt(foe_, want); } return; }
            say("asked for %.0f, script took %.0f, health %.0f, was %.0f", want, n.taken, n.health, health_); result("damage", n.taken >= want && n.health <= health_ - want * .8f); character_ = n.character; go(4, t); return; }
        case 4: making("create", 2, character_, near_, 5); return;
        case 5: // it should walk or turn by itself
            if (made_ >= 0 && now_[made_].there() && flat(now_[made_].spot, from_) < 1.5f && t - stepAt_ < 10000) return;
            if (made_ >= 0) { say("moved %.1f in %.1f s by itself, health %.0f of %.0f", flat(now_[made_].spot, from_), double(t - stepAt_) / 1000, now_[made_].health, now_[made_].most); result("alive", flat(now_[made_].spot, from_) >= 1.5f); }
            go(6, t); return;
        case 6: making("other", 2, 50474, near_, 7); return; // a small garula. This kind is not around here
        case 7: making("soldier", 2, 149417, side_, 8); return; // the one F9 makes, whose file is always loaded
        case 8: // take away everything made here and one of the game's own, each asked once
            if (!waiting_) { waiting_ = true; stepAt_ = t; foe_ = pick(1); for (int k = 0; k < Places; k++) if ((gone_[k] = now_[k].there() && (now_[k].origin > 1 || k == foe_))) remove(k); return; }
            if (t - stepAt_ < 2500) return;
            { int made = 0, still = 0; for (int k = 0; k < Places; k++) if (gone_[k] && k != foe_) { made++; still += now_[k].there(); }
              if (made) { say("%d of %d still there", still, made); result("remove-made", !still); }
              if (foe_ >= 0) { say("place %d, health %.0f", foe_, now_[foe_].health); result("remove-own", !now_[foe_].there()); } }
            log("SHOT world-remove"); go(now_[foe_ < 0 ? 0 : foe_].there() && foe_ >= 0 ? 9 : 10, t); return;
        case 9: // the other way, when it is still there
            if (!waiting_) { waiting_ = true; stepAt_ = t; fall(foe_); return; }
            if (now_[foe_].there() && t - stepAt_ < 2500) return;
            say("place %d, health %.0f after %.1f s", foe_, now_[foe_].health, double(t - stepAt_) / 1000); result("fall", !now_[foe_].there()); go(10, t); return;
        case 10: log("WORLD DONE: %s", ok_ ? "PASS" : "FAIL"); go(11, t); return;
        default: return;
        }
    }
    float character_;
public:
    void reset() { std::memset(static_cast<void*>(this), 0, sizeof *this); }
    void drop() { ready_ = false; }
    bool ready() const { return ready_; }
    void view(HerdView v[]) const { for (int k = 0; k < Places; k++) { const Now& n = now_[k]; v[k] = {n.health, n.most, n.taken, {n.spot[0], n.spot[1], n.spot[2]}, n.character}; } }
    void give(int k, const HerdOrder& o) { if (o.total > 0) hurt(k, o.total); if (o.move) move(k, o.spot); }
    // Gives every enemy of the battle a place, one look a time.
    void look(int64_t t) { if (t - askedAt_ < 200) return; askedAt_ = t; if (answer_.v.x < 0) next_ = 0; ask(1, float(next_)); next_ = (next_ + 1) % 12; }
    // True once for each script update.
    bool poll(Slot* slots, int count, int64_t t) {
        if (!ready_) { if (t - bindAt_ < 100) return false; bindAt_ = t; if (!bind(slots, count)) return false; seen_ = t; }
        if (!answer_.sample()) { ready_ = t - seen_ < 1000; return false; }
        if (answer_.phase == phase_) return false;
        Sleep(3);
        const int phase = answer_.phase;
        for (auto& p : at_) for (Slot& s : p) if (!s.sample() || s.phase != phase) return false;
        if (!order_.sample() || order_.phase != phase || !spot_.sample() || spot_.phase != phase) return false;
        if (t - seen_ > 500 && seen_) stepAt_ += t - seen_; // a menu or tip stopped the game
        phase_ = phase; seen_ = t;
        for (int k = 0; k < Places; k++) { const Vec &a = at_[k][0].v, &b = at_[k][1].v, &c = at_[k][2].v; now_[k] = {a.x, a.y, a.z, {b.x, b.y, b.z}, c.x, c.y, int(c.z)}; }
        return true;
    }
    void trial(const Pose& me, int64_t t) {
        check(me, t);
        if (t - reportAt_ > 1000 && step_ && step_ < 11) {
            reportAt_ = t;
            for (int k = 0; k < Places; k++) if (now_[k].most > 0) log("place %d: character %.0f from %d, health %.0f/%.0f taken=%.0f at %.1f,%.1f,%.1f yaw %.0f", k, now_[k].character, now_[k].origin, now_[k].health, now_[k].most, now_[k].taken, now_[k].spot[0], now_[k].spot[1], now_[k].spot[2], now_[k].yaw);
        }
    }
};
} // namespace lt
