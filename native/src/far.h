// Live check for Mode=far. No second player. Does the companion stay with a friend who is far away while this
// game has a battle of its own, and on a long walk? The game calls the party to the player from any distance,
// and two PCs showed that orders alone cannot undo that, so the script has to keep hold of him.
// The made-up friend stands at a point from LucisTogether-points.txt, 120 to 400 units away, and walks eight
// units to and fro there. First a minute without a battle, then 45 seconds of battle with the shared fight's
// enemy beside the player, then the end of it. Takes three to five minutes. The player only stands or fights.
#pragma once
#include "ground.h"

namespace lt {
class FarTest {
    enum Stage { Settle, Out, Walk, Battle, After, Done };
    struct Count { int updates, away; int64_t since, longest; float most; };
    int stage_{}; int64_t at_{}, seen_{}, fought_{}; const float* point_{}; bool first_ = true, fell_{}; Count count_[3]{};
    void enter(Stage s, int64_t t) { stage_ = s; at_ = t; }
    static float flat(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    bool finish() {
        static const char* names[] = {"walk", "battle", "after"}; bool good = true;
        for (int i = 0; i < 3; i++) {
            const Count& c = count_[i]; const bool ok = c.updates > 50 && !c.away; good = good && ok;
            log("FAR %s: %s, %d of %d updates away from the friend, %.1f s at the longest, %.0f units at most", names[i], ok ? "PASS" : "FAIL", c.away, c.updates, double(c.longest) / 1000, c.most);
        }
        log("FAR DONE: %s", good ? "PASS" : "FAIL"); stage_ = Done; return false;
    }
public:
    bool wantsFight() const { return stage_ == Battle; }
    bool over() const { return stage_ == Done; }
    bool tick(Motion& m, const Pose& me, const Pose& replica, int seq, const float* prior, float d[3], bool modded) {
        const int64_t t = me.ms; const int64_t step = seen_ ? std::min<int64_t>(t - seen_, 400) : 0; seen_ = t;
        if (stage_ == Done) return false;
        if (!modded || !m.canPlace) { log("STOP: the 2.0 mod is not loaded. Enable it in Flagrum."); stage_ = Done; return false; }
        if (!at_) at_ = t;
        roster.peer(true, true, roster.lane(), roster.lane(), t);
        if (stage_ == Settle) {
            if (me.battle || !roster.steady() || t - at_ < 3000) return false;
            for (int i = 0; i < GroundTest::count() && !point_; i++) { const float far_ = flat(GroundTest::point(i), me.a); if (far_ > 120 && far_ < 400) point_ = GroundTest::point(i); }
            if (!point_) { log("STOP: stand near Hammerhead. No test point is 120 to 400 units away"); stage_ = Done; return false; }
            log("FAR: playing %s, companion %s, friend %.0f units away, hold in battle %s", Roster::name(roster.me()), Roster::name(roster.lane()), flat(point_, me.a), m.holds ? "on" : "NOT in this mod");
            enter(Out, t);
        }
        const float way = float(double(t % 8000) / 4000), along = 8 * (way < 1 ? way : 2 - way); // two units a second
        Pose q = me; q.battle = false; q.a[0] = point_[0] + along; q.a[1] = point_[1] + (point_[3] - point_[1]) * along / 8; q.a[2] = point_[2]; q.a[4] = way < 1 ? 90.f : -90.f;
        const float off = flat(replica.a, q.a); const bool away = off > 8 || std::fabs(replica.a[1] - q.a[1]) > 8;
        if (stage_ == Out) { if (t - at_ > 6000) { if (away) { log("FAR: the companion did not get there, %.0f units off", off); return finish(); } log("SHOT far-1-walk"); enter(Walk, t); } }
        else {
            const int i = stage_ - Walk; Count& c = count_[i]; c.updates++; c.most = std::fmax(c.most, off);
            if (away) { c.away++; if (!c.since) { c.since = t; if (c.away < 200) log("FAR: pulled away, %.0f units from the friend and %.0f from the player%s", off, flat(replica.a, me.a), me.battle ? ", in battle" : ""); } c.longest = std::max(c.longest, t - c.since); }
            else c.since = 0;
            if (stage_ == Walk && t - at_ > 60000) enter(Battle, t);
            else if (stage_ == Battle) {
                if (me.battle) { if (!fought_) log("SHOT far-2-battle"); fought_ += step; }
                if (fought_ > 45000 || t - at_ > 180000) { log("FAR: %.0f s of battle", double(fought_) / 1000); if (fought_ < 20000) { log("FAR: too little battle to tell. Stand where weapons are allowed"); c.updates = 0; } enter(After, t); }
            } else if (stage_ == After && (t - at_ > 60000 || (t - at_ > 20000 && !me.battle))) return finish();
        }
        m.receive(q, t, first_); first_ = false;
        return m.move(me, replica, seq, prior, t, d);
    }
};
} // namespace lt
