// Mode=smooth: a one-PC check of how evenly the companion walks. A made-up peer
// crosses in front of the player at real walking and running speeds. Its poses
// arrive late and irregularly, as over a network. Every leg ends with one line of
// numbers. LiveTest.ps1 films the feet at each FILM mark.
#pragma once
#include "link.h"
#include "memory.h"
#include <emmintrin.h>
#include <algorithm>
#include <vector>

namespace lt {
inline void log(const char* format, ...);

// The script reports positions ten times a second, too slowly to see a hitch
// between two moves. This finds the game's own copies of the companion's position
// in our memory and follows them, read only.
class Frames {
    static constexpr int MaxHits = 48; static constexpr size_t Chunk = 256 * 1024;
    struct Hit { uint8_t* at; float v[3]; double seen; std::vector<std::pair<float, float>> moves; }; // milliseconds, units
    alignas(16) uint8_t buffer_[Chunk + 16];
    Hit hits_[MaxHits]; int count_{}; float want_[3]{}; std::atomic<bool> stop_{}; HANDLE thread_{}; SRWLOCK lock_ = SRWLOCK_INIT;
    static double clock() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return double(c.QuadPart) * 1000 / double(f.QuadPart); }
    static bool near_(const float* a, const float* b, float by) { return std::fabs(a[0] - b[0]) < by && std::fabs(a[1] - b[1]) < by && std::fabs(a[2] - b[2]) < by; }
    void find() {
        const __m128 x = _mm_set1_ps(want_[0]), by = _mm_set1_ps(0.02f), sign = _mm_set1_ps(-0.f);
        walkMemory(buffer_, Chunk, stop_, [&](uint8_t* from, size_t size) {
            for (size_t i = 0; i + 16 <= size; i += 16) {
                int mask = _mm_movemask_ps(_mm_cmplt_ps(_mm_andnot_ps(sign, _mm_sub_ps(_mm_load_ps(reinterpret_cast<float*>(buffer_ + i)), x)), by));
                for (size_t p = i; mask; p += 4, mask >>= 1) {
                    float f[3]; if (!(mask & 1) || p + 12 > size || count_ == MaxHits) continue;
                    std::memcpy(f, buffer_ + p, 12);
                    if (near_(f, want_, 0.02f)) { Hit& h = hits_[count_++]; h.at = from + p; std::memcpy(h.v, f, 12); h.seen = 0; }
                }
            }
        });
        std::memset(buffer_, 0, sizeof buffer_);
        done = true;
        while (!stop_) {
            const double now = clock();
            AcquireSRWLockExclusive(&lock_);
            for (int i = 0; i < count_; i++) {
                Hit& h = hits_[i]; float f[3];
                if (!lt_copy(f, h.at, 12) || !std::memcmp(f, h.v, 12)) continue;
                const float step = std::sqrt((f[0] - h.v[0]) * (f[0] - h.v[0]) + (f[2] - h.v[2]) * (f[2] - h.v[2]));
                if (step < 2 && h.seen > 0 && h.moves.size() < 4000) h.moves.push_back({float(now - h.seen), step});
                std::memcpy(h.v, f, 12); h.seen = now;
            }
            ReleaseSRWLockExclusive(&lock_);
            Sleep(2);
        }
    }
    static DWORD WINAPI main(void* self) { static_cast<Frames*>(self)->find(); return 0; }
public:
    std::atomic<bool> done{};
    bool started() const { return thread_ != nullptr; }
    void start(const float at[3]) { std::memcpy(want_, at, 12); thread_ = CreateThread(nullptr, 0, main, this, 0, nullptr); if (!thread_) done = true; }
    void stop() { stop_ = true; if (thread_) { WaitForSingleObject(thread_, 5000); CloseHandle(thread_); thread_ = nullptr; } }
    void clear() { AcquireSRWLockExclusive(&lock_); for (int i = 0; i < count_; i++) { hits_[i].moves.clear(); hits_[i].seen = 0; } ReleaseSRWLockExclusive(&lock_); }
    // A hitch is a frame that moved less than a third of the usual distance, or a
    // position that stayed put for more than one frame.
    void report(const char* name) {
        AcquireSRWLockExclusive(&lock_);
        const Hit* best = nullptr;
        for (int i = 0; i < count_; i++) if (!best || hits_[i].moves.size() > best->moves.size()) best = &hits_[i];
        if (!best || best->moves.size() < 15) log("FRAMES %s: no copy of the companion's position to follow (%d places)", name, count_);
        else {
            std::vector<float> gaps, steps; for (const auto& m : best->moves) { gaps.push_back(m.first); steps.push_back(m.second); }
            const size_t half = steps.size() / 2; std::sort(gaps.begin(), gaps.end()); std::sort(steps.begin(), steps.end());
            int small = 0, late = 0, big = 0;
            for (const auto& m : best->moves) { small += m.second < steps[half] / 3; big += m.second > steps[half] * 2; late += m.first > gaps[half] * 1.7f; }
            log("FRAMES %s: %d moves, usual gap %.1f ms, usual step %.4f, short %d, long %d, skipped %d", name, int(steps.size()), gaps[half], steps[half], small, big, late);
            char line[1200]; int n = 0; // the raw steps of about one second, in thousandths of a unit
            for (size_t i = half; i < best->moves.size() && i < half + 60 && n < 1100; i++) n += snprintf(line + n, sizeof line - size_t(n), " %.0f", best->moves[i].second * 1000);
            line[n] = 0; log("FRAMES %s raw:%s", name, line);
        }
        ReleaseSRWLockExclusive(&lock_);
    }
};

class Smooth {
    // Everything is measured from the player: ahead, and to one side.
    struct Leg { const char* name; char kind; double speed, side; bool judged; };
    static constexpr double Ahead = 6, Radius = 3, Period = 103, Settle = 2500, Pi = 3.14159265358979;
    static const Leg* legs(int& count) {
        static constexpr Leg all[] = {{"start", 'l', 2, -4, false}, {"walk", 'l', 1.5, 4, true}, {"slow-walk", 'l', 0.8, 0, true}, {"jog", 'l', 3, -4, true},
            {"run", 'l', 5.5, 4, true}, {"jog-circle", 'c', 3, 1, true}, {"run-circle", 'c', 5.5, 2, true}};
        count = int(sizeof all / sizeof *all); return all;
    }
    Motion motion_; Frames frames_;
    int leg_ = -1, wait_{}, passed_{}, judged_{}, sent_{}; unsigned random_ = 12345; bool filmed_{}, framed_{}, over_{};
    double fx_{}, fz_{}, home_[3]{}, from_[2]{}, to_[2]{}, long_{}; int64_t legAt_{}, start_{};
    struct Post { int64_t due; Pose pose; }; std::vector<Post> post_;
    float seen_[2]{}; int64_t seenAt_{}; double uneven_{}, sum_{}; int even_{}, halts_{}, back_{};

    void place(double t, double& x, double& z, double& yaw) const { // t in seconds from the leg's start
        int n; const Leg& g = legs(n)[leg_];
        const double gone = std::fmin(long_, std::fmax(0, t) * g.speed);
        if (g.kind == 'l') {
            const double k = long_ > 0 ? gone / long_ : 0;
            x = from_[0] + (to_[0] - from_[0]) * k; z = from_[1] + (to_[1] - from_[1]) * k; yaw = std::atan2(to_[0] - from_[0], to_[1] - from_[1]);
        } else { // sideways is +Radius from the centre at the start
            const double a = gone / Radius, side = std::cos(a) * Radius - Radius, ahead = std::sin(a) * Radius;
            x = from_[0] + ahead * fx_ + side * fz_; z = from_[1] + ahead * fz_ - side * fx_;
            const double da = std::cos(a), ds = -std::sin(a); yaw = std::atan2(da * fx_ + ds * fz_, da * fz_ - ds * fx_);
        }
    }
    void begin(int leg, const Pose& at, int64_t now) {
        int n; const Leg& g = legs(n)[leg];
        if (leg == 0) { from_[0] = at.a[0]; from_[1] = at.a[2]; } else { double yaw; place(1e6, from_[0], from_[1], yaw); }
        leg_ = leg; legAt_ = now; filmed_ = framed_ = false; uneven_ = sum_ = 0; even_ = halts_ = back_ = 0;
        if (g.kind == 'l') { to_[0] = home_[0] + fx_ * Ahead + fz_ * g.side; to_[1] = home_[2] + fz_ * Ahead - fx_ * g.side; long_ = std::hypot(to_[0] - from_[0], to_[1] - from_[1]); }
        else long_ = 2 * Pi * Radius * g.side; // full turns
        frames_.clear();
    }
    void finish(const Pose& replica) {
        int n; const Leg& g = legs(n)[leg_]; double x, z, yaw; place(1e6, x, z, yaw);
        const double rest = std::hypot(replica.a[0] - x, replica.a[2] - z), uneven = even_ ? uneven_ / even_ * 100 : 100;
        if (!g.judged) return;
        const bool ok = uneven <= 15 && !halts_ && !back_ && rest < 0.4; judged_++; passed_ += ok;
        log("SMOOTH %s at %.1f units/s: uneven %.0f%%, average speed %.2f, stops %d of %d, steps back %d, rest %.2f off %s", g.name, g.speed, uneven, even_ ? sum_ / even_ : 0, halts_, even_, back_, rest, ok ? "ok" : "ROUGH");
    }
public:
    void stop() { frames_.stop(); }
    bool over() const { return over_; }
    const char* gait() const { return motion_.gait; }
    // Returns false when the companion should be left alone.
    bool run(const Pose& me, const Pose& replica, const float* prior, int seq, float d[3]) {
        const int64_t now = me.ms;
        if (over_) return false;
        int count; const Leg* all = legs(count);
        if (leg_ < 0) { // hold still, then look for the position copies
            if (!wait_++) log("Smooth: getting ready");
            if (wait_ == 20) frames_.start(replica.a);
            if (wait_ < 20 || (!frames_.done && wait_ < 300)) { d[0] = d[2] = 0; d[1] = Hold; return true; }
            const double yaw = me.a[4] * Pi / 180; fx_ = std::sin(yaw); fz_ = std::cos(yaw);
            for (int i = 0; i < 3; i++) home_[i] = me.a[i];
            start_ = now; begin(0, replica, now); log("Smooth: start");
        } else {
            const double t = double(seenAt_ - legAt_) / 1000, dt = double(now - seenAt_) / 1000, sx = replica.a[0] - seen_[0], sz = replica.a[2] - seen_[1], speed = std::hypot(sx, sz) / dt, whole = long_ / all[leg_].speed;
            if (t > 0.9 && t < whole) { even_++; sum_ += speed; uneven_ += std::fabs(speed - all[leg_].speed) / all[leg_].speed; halts_ += speed < 0.3 * all[leg_].speed; }
            double x, z, yaw; place(whole, x, z, yaw);
            if (t > whole + 0.5) back_ += sx * std::sin(yaw) + sz * std::cos(yaw) < -0.02;
            log("S %s %.1f step=%.3f gait=%s", all[leg_].name, t, std::hypot(sx, sz), motion_.gait);
            if (!filmed_ && all[leg_].judged && t > std::fmin(0.9, whole / 3)) { filmed_ = true; log("FILM %d-%s", leg_, all[leg_].name); }
            if (!framed_ && all[leg_].judged && t > whole) { framed_ = true; frames_.report(all[leg_].name); }
            if (now - legAt_ > int64_t(whole * 1000 + Settle)) {
                finish(replica);
                if (leg_ + 1 == count) { over_ = true; log("SMOOTH DONE: %d of %d legs even", passed_, judged_); return false; }
                begin(leg_ + 1, replica, now);
            }
        }
        seen_[0] = replica.a[0]; seen_[1] = replica.a[2]; seenAt_ = now;
        for (; start_ + int64_t(sent_ * Period) <= now; sent_++) { // the peer's own clock
            const int64_t at = start_ + int64_t(sent_ * Period); double x, z, yaw; place(double(at - legAt_) / 1000, x, z, yaw);
            Pose p{at, sent_ + 1, false, {float(x), replica.a[1], float(z), 0, float(yaw * 180 / Pi), 0}};
            random_ = random_ * 1103515245 + 12345; post_.push_back({at + 20 + int64_t(random_ >> 16) % 40, p});
        }
        while (!post_.empty() && post_.front().due <= now) { motion_.receive(post_.front().pose, now, post_.front().pose.seq == 1); post_.erase(post_.begin()); }
        return motion_.move(me, replica, seq, prior, now, d);
    }
};
} // namespace lt
