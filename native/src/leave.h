// Mode=leave: does a changed character still answer the keys outside an outpost?
// Live, one PC. Each time a save is loaded, the next way of becoming Gladiolus is
// used. The tester holds W and walks out. This only watches where he goes: it
// notes when he has stood still for three seconds, and when he got far enough.
#pragma once
#include "roster.h"
#include <cmath>

namespace lt {
void log(const char* format, ...);
class LeaveTest {
    static constexpr float Far = 120;
    int round_{}, start_{}, since_{}, stage_{}, still_{}, held_{}; bool stuck_{}, single_{}; float from_[3]{}, last_[3]{}, far_{};
    static constexpr const char* names[] = {"game-switch", "game-request", "direct-change", "f6-key"};
    static float gap(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    const char* name(bool modded) const { return single_ ? "walk-out" : modded ? names[round_ - 1] : "1.9.1-join"; }
public:
    void begin() { *this = LeaveTest{}; }
    void loaded(int seq) { if (stage_ == 9) return; start_ = seq; if (stage_) held_ = stage_; stage_ = 0; } // the script came to life: a save was loaded, or a menu had stopped it
    // Mode=short: Gladio is played already, so only watch the walk.
    void watch(const float at[3], int seq) {
        begin(); single_ = true; round_ = 1; stage_ = 2; since_ = seq; for (int i = 0; i < 3; i++) from_[i] = last_[i] = at[i];
        log("SHORT: hold W and leave the outpost. Past the road, tap jump, then attack");
    }
    void joined(int seq) { start_ = since_ = seq; stage_ = 1; }                   // 1.9.1: the script starts over when Gladio is taken
    // True when the 1.9.1 script should be told to join now.
    bool tick(const float at[3], int me, bool modded, bool battle, int seq, int64_t now) {
        if (stage_ == 9) return false;
        if (stage_ == 0) {
            if (seq - start_ < 30) return false;           // let the save settle
            if (modded && me == Roster::Gladio && (held_ == 1 || held_ == 2)) { stage_ = held_; still_ = 0; return false; } // still the same walk
            if (single_) { if (me != Roster::Gladio) lost(me); else stage_ = 2; return false; }
            if (modded && me != Roster::Noctis) { if (seq - start_ == 30) log("LEAVE: load a save that starts as Noctis"); return false; }
            round_++; since_ = seq; stage_ = 1; held_ = 0;
            log("LEAVE %d %s: %s", round_, name(modded), modded && round_ == 4 ? "press F6 now, then hold W and leave the outpost" : "changing to Gladiolus. Then hold W and leave the outpost");
            if (!modded) return true;
            roster.only(round_ < 4 ? round_ - 1 : -1);
            if (round_ < 4) roster.pick(Roster::Gladio, now);
            return false;
        }
        const int t = seq - since_;
        if (single_ && me != Roster::Gladio) { lost(me); return false; }
        if (stage_ == 1) {
            if (me == Roster::Gladio) {
                log("LEAVE %d %s: playing Gladiolus after %.1f s", round_, name(modded), double(t) / 10);
                stage_ = 2; since_ = seq; still_ = 0; stuck_ = false; far_ = 0; for (int i = 0; i < 3; i++) from_[i] = last_[i] = at[i];
            } else if (t == 200) log("LEAVE %d %s: NO CHANGE in 20 s. Walk out as Noctis, in case it happens outside", round_, name(modded));
            else if (t >= 700) { log("LEAVE %d %s: NO CHANGE in 70 s", round_, name(modded)); over(modded); }
            return false;
        }
        if (stage_ != 2) return false;
        if (t == 30) log("SHOT %d-%s-changed", round_, name(modded));
        if (t % 10) return false;
        const float step = gap(at, last_); far_ = gap(at, from_); for (int i = 0; i < 3; i++) last_[i] = at[i];
        log("LEAVE %d %s: %.1f from the start, %.1f in the last second%s", round_, name(modded), far_, step, battle ? ", BATTLE" : "");
        still_ = step < 0.2f ? still_ + 1 : 0;
        if (still_ == 3 && far_ > 5) { stuck_ = true; log("LEAVE %d %s: STANDS STILL %.0f from the start. If W is held, he does not answer", round_, name(modded), far_); log("SHOT %d-%s-still-%.0f", round_, name(modded), far_); }
        if (stuck_ && step > 1) { stuck_ = false; log("LEAVE %d %s: moves again", round_, name(modded)); }
        if (far_ >= Far) { log("LEAVE %d %s: WALKED %.0f and still answers", round_, name(modded), far_); log("SHOT %d-%s-far", round_, name(modded)); over(modded); }
        return false;
    }
private:
    void lost(int me) { stage_ = 9; log("LEAVE 1 walk-out: Gladiolus was LOST, now playing %s", Roster::name(me)); log("SHORT DONE: NOT ALL"); }
    void over(bool modded) {
        stage_ = 3;
        if (single_) { stage_ = 9; log("SHORT DONE: walked out"); return; }
        if (!modded || round_ == 4) { stage_ = 9; log("LEAVE DONE"); } else log("LEAVE: load the save again for the next way");
    }
};
} // namespace lt
