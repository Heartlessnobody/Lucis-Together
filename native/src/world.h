// The game's own enemies, as src/World.ps1 publishes them: eight places, each with
// its own orders, and one order for all. herd.h decides the orders. Mode=world plays
// the host for it, to check the guest's side on one PC.
#pragma once
// Included by bridge.h after Slot.

namespace lt {
static constexpr float TagWorld = 7611001, TagWorldOrder = 7661001, TagWorldSpot = 7671001, TagWorldAnswer = 7681001; // src/World.ps1
static constexpr int Places = HerdMsg::Count;
// The tag of a vector of World.ps1, or 0. Five for each place, 10000 apart, and the places 20 apart.
inline float worldTag(float w) {
    if (w < TagWorld || w > TagWorldAnswer + 1) return 0;
    const int d = int(w) - int(TagWorld), kind = d / 10000, k = d % 10000;
    return kind < 5 ? k % 20 < 2 && k / 20 < Places ? w - float(k % 20) : 0 : k < 2 ? w - float(k) : 0;
}

class World {
    Slot at_[Places][5], order_, spot_, answer_; bool ready_; int phase_; int64_t bindAt_, seen_;
    int next_; int64_t askedAt_; bool busy_;
    struct Now { float health, most, taken, spot[3], character, yaw; int origin; bool there() const { return most > 0 && health > 0; } } now_[Places];
    bool bind(Slot* slots, int count) {
        Slot* found[Places * 5 + 3]{};
        for (int i = 0; i < count; i++) {
            Slot& s = slots[i];
            if (!worldTag(s.tag) || !s.sample() || s.flips < 3) continue;
            const int d = int(s.tag) - int(TagWorld), k = d / 10000 < 5 ? d % 10000 / 20 * 5 + d / 10000 : Places * 5 + d / 10000 - 5;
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
public:
    void reset() { std::memset(static_cast<void*>(this), 0, sizeof *this); }
    void drop() { ready_ = false; }
    bool ready() const { return ready_; }
    void view(HerdView v[]) const { for (int k = 0; k < Places; k++) { const Now& n = now_[k]; v[k] = {n.health, n.most, n.taken, {n.spot[0], n.spot[1], n.spot[2]}, n.character, n.origin}; } }
    void give(int k, const HerdOrder& o) { if (o.remove) remove(k); else if (o.total > 0) hurt(k, o.total); if (o.move) move(k, o.spot); }
    // Gives every enemy of the battle a place, one look a time.
    void look(int64_t t) { if (busy_ || t - askedAt_ < 200) return; askedAt_ = t; if (answer_.v.x < 0) next_ = 0; ask(1, float(next_)); next_ = (next_ + 1) % 12; }
    // True once for each script update.
    bool poll(Slot* slots, int count, int64_t t) {
        if (!ready_) { if (t - bindAt_ < 100) return false; bindAt_ = t; if (!bind(slots, count)) return false; seen_ = t; }
        if (!answer_.sample()) { ready_ = t - seen_ < 1000; return false; }
        if (answer_.phase == phase_) return false;
        Sleep(3);
        const int phase = answer_.phase;
        for (auto& p : at_) for (Slot& s : p) if (!s.sample() || s.phase != phase) return false;
        if (!order_.sample() || order_.phase != phase || !spot_.sample() || spot_.phase != phase) return false;
        phase_ = phase; seen_ = t;
        for (int k = 0; k < Places; k++) { const Vec &a = at_[k][0].v, &b = at_[k][1].v, &c = at_[k][2].v; now_[k] = {a.x, a.y, a.z, {b.x, b.y, b.z}, c.x, c.y, int(c.z)}; }
        busy_ = false; return true;
    }
    int answer() const { return int(answer_.v.z); }
    // One order for all a time: make an enemy, or let the shared fight's orders go to the one in a place.
    bool make(const HerdMake& m) { busy_ = true; if (ask(2, m.character, m.place, m.spot)) return true; log("The order to make an enemy missed its update"); return false; }
    void focus(int k) { busy_ = true; ask(4, float(k)); }
};

// A made-up host for one PC. Its two enemies are not in this game, so the herd has to make them.
// Each step ends with one result line.
class Rehearsal {
    HerdMsg host_; int step_; int64_t at_, calm_, wrote_; bool ok_, shot_; float home_[3], near_[2][3], sum_, team_, lost_; int n_, hits_, outside_; char line_[200];
    template <class... A> void say(const char* f, A... a) { snprintf(line_, sizeof line_, f, a...); }
    void result(const char* name, bool ok) { ok_ &= ok; log("WORLD %s %s: %s", name, ok ? "PASS" : "FAIL", line_); }
    void go(int64_t t) { step_++; at_ = t; shot_ = false; }
    static int placeOf(const HerdView v[], const Herd& h, uint16_t key) { for (int k = 0; k < Places; k++) if (v[k].there() && h.key(k) == key) return k; return -1; }
public:
    void reset() { std::memset(static_cast<void*>(this), 0, sizeof *this); ok_ = true; }
    bool looking() const { return step_ == 0; }
    const HerdMsg& message() const { return host_; }
    // `team`: the party's health together. `me`: the player here.
    void tick(const HerdView v[], const Herd& h, const Pose& me, float team, int64_t t) {
        HerdFoe &a = host_.foe[0], &b = host_.foe[1]; const int pa = placeOf(v, h, 1), pb = placeOf(v, h, 2);
        if (!at_) { at_ = t; log("World: stand still in the open, with no enemies near and no tip on the screen"); }
        switch (step_) {
        case 0:
            if (me.battle) { at_ = t; return; }
            for (int k = 0; k < Places; k++) outside_ += v[k].there() && !(outside_ >> 8);
            if (t - at_ < 4000) return;
            log("WORLD listed outside battle: %s", outside_ ? "yes" : "none"); std::memcpy(home_, me.a, 12);
            a = {1, HerdFoe::Alive, 50925, {home_[0] + 8, home_[1], home_[2] + 6}, 0, 800}; b = {2, HerdFoe::Alive, 50474, {home_[0] - 8, home_[1], home_[2] + 6}, 0, 1300};
            go(t); return;
        case 1:
            if ((pa < 0 || pb < 0) && t - at_ < 20000) return;
            say("Sabertusk %s, small garula %s after %.1f s", pa < 0 ? "missing" : "there", pb < 0 ? "missing" : "there", double(t - at_) / 1000); result("make", pa >= 0 && pb >= 0);
            if (pa < 0) { step_ = 6; go(t); return; }
            go(t); return;
        case 2: { // the host's Sabertusk walks to and fro
            const double w = double(t - at_) / 1000; a.spot[0] = home_[0] + 8 - 6 * float(std::sin(w * .5)); if (!shot_ && w > 2) { shot_ = true; log("SHOT world-made"); }
            if (w > 1.5 && h.apart(pa) >= 0) { sum_ += h.apart(pa); n_++; }
            if (w < 12 && pa >= 0) return;
            say("%.1f units from where the host has it, on average", n_ ? sum_ / n_ : 99.f); result("follow", n_ && sum_ / n_ < 2.5f); go(t); return; }
        case 3: // leave them to the game. The host's stand wherever they go
            if (pa >= 0) std::memcpy(a.spot, v[pa].spot, 12);
            if (pb >= 0) std::memcpy(b.spot, v[pb].spot, 12);
            if (t - at_ < 200) std::memcpy(near_[0], a.spot, 12), std::memcpy(near_[1], b.spot, 12), team_ = team;
            for (int k = 0; k < 2; k++) { const float* p = host_.foe[k].spot; const float x = p[0] - near_[k][0], z = p[2] - near_[k][2]; if (x * x + z * z > 4) hits_ |= 1 << k; }
            if (team > 0 && team_ > team) { lost_ += team_ - team; log("World: the party lost %.0f health", team_ - team); }
            team_ = team;
            if (!shot_ && t - at_ > 8000) { shot_ = true; log("SHOT world-alone"); }
            if (t - at_ < 20000) return;
            say("%s", me.battle ? "the game is in battle" : "no battle came on"); result("battle", me.battle);
            say("Sabertusk %s, garula %s by itself", hits_ & 1 ? "moved" : "stood still", hits_ & 2 ? "moved" : "stood still"); result("alive", hits_ & 1);
            say("the party lost %.0f health", lost_); result("attack", lost_ > 0); go(t); return;
        case 4: // the host's player beats the Sabertusk
            if (a.stage == HerdFoe::Alive && t - wrote_ > 500) { wrote_ = t; a.dealt += 160; if (a.dealt >= a.most) { a.dealt = a.most; a.stage = HerdFoe::Dead; } }
            if ((pa >= 0 && v[pa].health > 0) && t - at_ < 10000) return;
            say("the Sabertusk has %.0f health after %.1f s", pa < 0 ? 0.f : v[pa].health, double(t - at_) / 1000); result("host-beats-it", pa < 0 || v[pa].health <= 0); b.stage = HerdFoe::Gone; go(t); return;
        case 5: // the host's game takes the garula away
            if (pb >= 0 && t - at_ < 8000) return;
            say("the garula is %s after %.1f s", pb < 0 ? "gone" : "still there", double(t - at_) / 1000); result("host-loses-it", pb < 0); go(t); return;
        case 6:
            if (me.battle && t - at_ < 20000) return;
            say("%s after %.1f s", me.battle ? "still in battle" : "the battle is over", double(t - at_) / 1000); result("calm", !me.battle); go(t); return;
        case 7: log("WORLD DONE: %s", ok_ ? "PASS" : "FAIL"); go(t); return;
        default: return;
        }
    }
};
} // namespace lt
