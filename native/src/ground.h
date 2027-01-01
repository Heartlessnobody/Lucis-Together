// Live check for Mode=ground. No second player. How far from the player does FFXV
// keep solid ground, and around whom: Noctis, or the character being played?
// The companion is placed at known points, must stand there for five seconds, then
// walks eight units. This runs as Noctis and again as Gladiolus, whose player also
// has to keep his footing while Noctis is far away. Takes about six minutes.
// LucisTogether-points.txt holds the points, nearest first, one to a line: x y z and
// the height eight units further along x. They come from the game's own height data.
#pragma once
#include "link.h"
#include "roster.h"

namespace lt {
class GroundTest {
    static constexpr int Max = 32;
    static inline float points_[Max][4]; static inline int count_;
    enum Stage { Settle, Change, Out, Home, Done };
    int stage_{}, at_{}, round_{}, i_{}, solid_[2]{}, walks_[2]{}, far_[2]{}, slips_{}; float stand_[3]{}, peer_[3]{}; bool first_ = true, stood_{};
    static float apart(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    void enter(Stage s, int seq, Motion& m) { stage_ = s; at_ = seq; const bool can = m.canPlace; m = Motion{}; m.canPlace = can; m.reach = 1e9f; first_ = true; }
    const char* who() const { return round_ ? "Gladiolus" : "Noctis"; }
    bool finish(int missed) {
        log("GROUND DONE: as Noctis solid at %d of %d points, farthest %d; as Gladiolus solid at %d of %d, farthest %d; walked %d and %d, player slipped %d, %d missed",
            solid_[0], count_, far_[0], solid_[1], count_, far_[1], walks_[0], walks_[1], slips_, missed);
        stage_ = Done; return false;
    }
public:
    static int count() { return count_; }
    static const float* point(int i) { return points_[i]; }
    static bool load(const wchar_t* path) {
        count_ = 0;
        FILE* f = _wfopen(path, L"r"); if (!f) return false;
        while (count_ < Max) { float* p = points_[count_]; if (std::fscanf(f, "%f %f %f %f", p, p + 1, p + 2, p + 3) != 4) break; count_++; }
        std::fclose(f); return count_ > 0;
    }
    bool tick(Motion& m, const Pose& me, const Pose& replica, int seq, const float* prior, float d[3], int missed, bool modded) {
        if (stage_ == Done) return false;
        if (!modded || !m.canPlace) { log("STOP: the 2.0 mod is not loaded. Enable it in Flagrum."); stage_ = Done; return false; }
        if (!at_) at_ = seq;
        const int n = seq - at_, goal = round_ ? Roster::Gladio : Roster::Noctis, other = round_ ? Roster::Noctis : Roster::Gladio;
        roster.peer(true, true, other, other, me.ms);
        if (stage_ == Settle) {
            if (n < 20) return false;
            if (roster.me() != goal) roster.pick(goal, me.ms);
            enter(Change, seq, m); return false;
        }
        if (stage_ == Change) {
            if (roster.me() == goal && roster.steady() && n >= 50) {
                std::memcpy(stand_, me.a, 12); i_ = 0; log("GROUND: playing %s, companion %s, at %.1f,%.2f,%.1f", who(), Roster::name(roster.lane()), me.a[0], me.a[1], me.a[2]);
                enter(Out, seq, m);
            } else if (n > 600) { log("GROUND: could not play %s", who()); return finish(missed); }
            return false;
        }
        if (std::fabs(me.a[1] - stand_[1]) > 1.5f) { slips_++; log("PLAYER at %.1f,%.2f,%.1f, height changed by %+.2f with the companion %.0f units away", me.a[0], me.a[1], me.a[2], me.a[1] - stand_[1], apart(me.a, replica.a)); std::memcpy(stand_, me.a, 12); }
        if (seq % 10 == 0) log("G %d companion=%.2f,%.2f,%.2f player=%.2f,%.2f,%.2f far=%.0f %s", i_, replica.a[0], replica.a[1], replica.a[2], me.a[0], me.a[1], me.a[2], apart(me.a, replica.a), m.gait);
        if (stage_ == Out) {
            const float* p = points_[i_]; const int away = int(apart(p, me.a) + .5f);
            const float along = n < 50 ? 0 : std::fmin(8.f, .3f * float(n - 50));
            peer_[0] = p[0] + along; peer_[1] = p[1] + (p[3] - p[1]) * along / 8; peer_[2] = p[2];
            const float off = apart(replica.a, peer_), drop = replica.a[1] - peer_[1];
            if (n == 49) {
                stood_ = off < 1.5f && std::fabs(drop) < 1.5f; if (stood_) { solid_[round_]++; far_[round_] = away > far_[round_] ? away : far_[round_]; }
                log("POINT %d as %s, %d units: %s, off by %.2f, height %+.2f", i_ + 1, who(), away, stood_ ? "STANDS" : off > 20 ? "NOT PLACED" : "NO GROUND", off, drop);
            }
            if (n == 49 && !stood_) { enter(Home, seq, m); return false; }
            if (n >= 90) {
                const bool ok = off < 1.5f && std::fabs(drop) < 1.5f; walks_[round_] += ok;
                log("POINT %d as %s, %d units: %s, off by %.2f, height %+.2f", i_ + 1, who(), away, ok ? "WALKS" : "STUCK", off, drop);
                enter(Home, seq, m); return false;
            }
        } else { // back beside the player, so that every point starts the same way
            peer_[0] = me.a[0] + 2; peer_[1] = me.a[1]; peer_[2] = me.a[2];
            if (n >= 30) {
                if (++i_ < count_) { enter(Out, seq, m); return false; }
                if (round_++) return finish(missed);
                enter(Settle, seq, m); return false;
            }
        }
        Pose q = me; std::memcpy(q.a, peer_, 12); q.battle = false;
        m.receive(q, me.ms, first_); first_ = false;
        return m.move(me, replica, seq, prior, me.ms, d);
    }
};
} // namespace lt
