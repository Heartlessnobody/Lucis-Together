// The time of day. The guest's clock follows the host's, and the host's is never touched.
//
// Both games run their clocks at the same speed, so from the same save little is left to do.
// They drift apart while one of them loads, when the host rests, and by up to a game minute
// in a fight: in the real game the host's clock lost 45 game seconds there while its script ran on. A large difference is set
// at once. A small one is worked off by stopping or rushing the guest's clock for a few seconds,
// so the sky does not jump. While the host's game stands still, so does its clock, and the guest
// ends up waiting for it. The script half is src/Clock.ps1. This file has no Windows calls.
#pragma once
#include "link.h"

namespace lt {
struct ClockView { float hour, day; };       // what the script last published
struct ClockOrder { int number; float value; };

class Clock {
    enum Run : uint8_t { Normal, Stopped, Rushed };
    static constexpr float Jump = 10 / 60.f, Off = 20 / 3600.f, Near = 10 / 3600.f; // hours of game time. Two linked games read up to 9 s apart when nothing is wrong
    static constexpr float Rush = 64;        // game seconds a second, twice the normal speed, so that it does not overshoot
    Run run_{}; int64_t again_{}, jumpAt_{}; int jumps_{}, frees_{};
    bool set(Run want, int64_t now, ClockOrder& o) {
        if (want != run_) { run_ = want; frees_ = want == Normal ? 2 : 0; }
        else if (now < again_ || (run_ == Normal && frees_ == 0)) return false;
        else if (run_ == Normal) frees_--;   // normal speed is asked for three times, as nothing corrects it later
        again_ = now + 2000;
        o = {run_ == Normal ? 4 : 3, run_ == Rushed ? Rush : 0};
        return true;
    }
public:
    // How far a is ahead of b, from -12 to 12 hours.
    static float ahead(float a, float b) { float d = std::fmod(a - b, 24.f); return d > 12 ? d - 24 : d < -12 ? d + 24 : d; }
    // Whether this game's clock may still run at a speed of ours.
    bool changed() const { return run_ != Normal || frees_ > 0; }
    bool deaf() const { return jumps_ > 3; } // it was set, and did not change
    // host: its latest clock, or null when not linked. Returns true with an order for the script.
    bool tick(const ClockView& mine, const ClockMsg* host, int64_t now, ClockOrder& o) {
        if (!host) { jumps_ = 0; jumpAt_ = 0; return set(Normal, now, o); }
        const float d = ahead(host->hour, mine.hour);
        if (std::fabs(d) > Jump) {
            if (now < jumpAt_) return false;
            jumpAt_ = now + (++jumps_ > 3 ? 30000 : 2000);
            o = {d > 0 && host->hour < mine.hour ? 2 : 1, std::fmin(host->hour / 24, .99999f)}; // 2: past midnight
            return true;
        }
        jumps_ = 0; jumpAt_ = 0;
        const bool rush = d > (run_ == Rushed ? Near : Off), stop = d < -(run_ == Stopped ? Near : Off);
        return set(rush ? Rushed : stop ? Stopped : Normal, now, o);
    }
};
} // namespace lt
