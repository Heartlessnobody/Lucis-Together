// Mode=leave: does a changed character still answer the keys outside an outpost?
// Live, one PC. Each time a save is loaded, the next way of becoming Gladiolus is
// used. The tester holds W and walks out. This only watches where he goes: it
// notes when he has stood still for three seconds, and when he got far enough.
// As the last step of Mode=all it runs once, without a load, in the way normal play uses.
#pragma once
#include "roster.h"
#include <cmath>

namespace lt {
void log(const char* format, ...);
class LeaveTest {
    static constexpr float Far = 120;
    int round_{}, start_{}, since_{}, stage_{}, still_{}, held_{}; bool stuck_{}, single_{}, done_{}, known_{}, first_{}; float from_[3]{}, last_[3]{}, at_[3]{}, far_{};
    static constexpr int Rounds = 3, ways[] = {Roster::Switch, Roster::Full, Roster::Direct};
    static constexpr const char* names[] = {"locked-switch", "full-change", "direct-change"};
    static float gap(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    const char* name(bool modded) const { return !modded ? "1.9.1-join" : single_ ? "normal-play" : names[round_ - 1]; }
public:
    void begin(bool single = false) { *this = LeaveTest{}; single_ = single; }
    bool done() const { return done_; }
    void loaded(int seq) { if (done_) return; start_ = seq; first_ = true; if (stage_) held_ = stage_; stage_ = 0; } // a save was loaded, or a menu had stopped the script
    void joined(int seq) { start_ = since_ = seq; stage_ = 1; }                   // 1.9.1: the script starts over when Gladio is taken
    // True when the 1.9.1 script should be told to join now.
    bool tick(const float at[3], int me, bool modded, bool battle, int seq, int64_t now) {
        if (done_) return false;
        const bool same = known_ && gap(at, at_) < 3; known_ = true; for (int i = 0; i < 3; i++) at_[i] = at[i];
        if (stage_ == 0) {
            const bool first = first_; first_ = false;
            if (held_ && modded && same && first) { stage_ = held_; still_ = 0; log("LEAVE: the game was paused"); return false; } // a load moves the player
            if (seq - start_ < 30) return false;           // let the save settle
            if (modded && me != Roster::Noctis) { if (seq - start_ == 30) log("LEAVE: load a save that starts as Noctis"); return false; }
            round_++; since_ = seq; stage_ = 1; held_ = 0;
            log("LEAVE %d %s: changing to Gladiolus. Then hold W and leave the outpost", round_, name(modded));
            if (!modded) return true;
            roster.only(single_ ? -1 : ways[round_ - 1]); roster.pick(Roster::Gladio, now);
            return false;
        }
        const int t = seq - since_;
        if (stage_ == 1) {
            if (me == Roster::Gladio) {
                log("LEAVE %d %s: playing Gladiolus after %.1f s, %s", round_, name(modded), double(t) / 10, modded ? roster.way() : "join");
                stage_ = 2; since_ = seq; still_ = 0; stuck_ = false; far_ = 0; for (int i = 0; i < 3; i++) from_[i] = last_[i] = at[i];
            } else if (modded && t % 100 == 50 && roster.want() == me) roster.pick(Roster::Gladio, now);
            else if (t >= 700) { log("LEAVE %d %s: NO CHANGE in 70 s", round_, name(modded)); over(modded); }
            return false;
        }
        if (stage_ != 2) return false;
        if (modded && me != Roster::Gladio) {
            if (roster.refreshing()) return false;
            log("LEAVE %d %s: PUT BACK as %s after %.1f s", round_, name(true), Roster::name(me), double(t) / 10); log("SHOT %d-%s-put-back-%d", round_, name(true), seq); stage_ = 1; since_ = seq; return false;
        }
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
    void over(bool modded) {
        stage_ = 3;
        if (!modded || single_ || round_ == Rounds) { done_ = true; log("LEAVE DONE"); } else log("LEAVE: load the save again for the next way");
    }
};
} // namespace lt
