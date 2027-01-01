// Live check for Mode=roam. No second player: a made-up friend leads the companion
// away while Noctis stands still. It measures what FFXV does with a companion that
// is far from the player, which decides Motion::reach. Takes about five minutes.
#pragma once
#include "link.h"

namespace lt {
class Roam {
    enum Stage { Settle, Near, Out, Alone, Home, Direct, Meet, Done };
    static constexpr float Marks[] = {25, 50, 75, 100, 150, 200, 300, 400, 600, 800};
    static constexpr int MarkCount = int(sizeof Marks / sizeof *Marks);
    int stage_{}, at_{}, crumbs_{}, turns_{}, pause_{}, lastPlace_ = -100, pulls_{}, falls_{}, places_{};
    float peer_[3]{}, crumb_[MarkCount][3]{}, last_[3]{}, heading_{}, farthest_{}, turnedAt_{}, alone_{}, direct_{}; bool begun_{}, first_ = true, oneOk_{};
    static float apart(const float a[3], const float b[3]) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    static void renew(Motion& m) { const bool can = m.canPlace; m = Motion{}; m.canPlace = can; m.reach = 1e9f; }
    void enter(Stage s, int seq, Motion& m) { stage_ = s; at_ = seq; pause_ = 0; renew(m); first_ = true; }
    void put(const float p[3]) { std::memcpy(peer_, p, 12); }
    void beside(const Pose& me, float x) { peer_[0] = me.a[0] + x; peer_[1] = me.a[1]; peer_[2] = me.a[2]; }
public:
    bool done() const { return stage_ == Done; }
    bool tick(Motion& m, const Pose& me, const Pose& replica, int seq, const float* prior, float d[3], int missed) {
        if (stage_ == Done) return false;
        if (!begun_) { begun_ = true; at_ = seq; std::memcpy(last_, replica.a, 12); log("Roam: start, place command %s", m.canPlace ? "available" : "MISSING - install the new mod"); }
        const int n = seq - at_;
        const float far_ = apart(replica.a, me.a), hop = apart(replica.a, last_), from = apart(last_, me.a);
        if (prior && prior[1] > PlaceLow) { lastPlace_ = seq; places_++; log("PLACED at %.0f units, companion now %.3f,%.3f,%.3f", far_, replica.a[0], replica.a[1], replica.a[2]); }
        else if (hop > 4 && seq - lastPlace_ > 10) { pulls_++; log("PULLED by the game from %.0f to %.0f units, stage %d", from, far_, stage_); }
        const bool fell = replica.a[1] < last_[1] - 1.5f && seq - lastPlace_ > 10;
        if (fell) { falls_++; log("FALLING at %.0f units, height %.2f", far_, replica.a[1]); }
        std::memcpy(last_, replica.a, 12);
        if (seq % 10 == 0) log("R stage=%d far=%.1f companion=%.3f,%.3f,%.3f friend=%.3f,%.3f,%.3f state=%d %s", stage_, far_,
            replica.a[0], replica.a[1], replica.a[2], peer_[0], peer_[1], peer_[2], int(m.follow), m.gait);

        if (stage_ == Settle) { if (n < 20) return false; beside(me, 15); enter(Near, seq, m); return false; }
        if (stage_ == Near) {
            if (n >= 50) { oneOk_ = apart(replica.a, peer_) < 2; log("NEAR %s, off by %.2f", oneOk_ ? "ok" : "FAILED", apart(replica.a, peer_)); enter(Out, seq, m); put(replica.a); return false; }
        } else if (stage_ == Out) {
            farthest_ = std::fmax(farthest_, far_);
            const bool under = replica.a[1] < me.a[1] - 80;
            if (m.follow == Motion::State::Blocked) {
                turns_ = far_ > turnedAt_ + 10 ? 1 : turns_ + 1; turnedAt_ = far_; heading_ += 65;
                log("BLOCKED at %.0f units, turning to %.0f", far_, heading_); renew(m); first_ = true; put(replica.a);
            }
            if (crumbs_ == MarkCount || n >= 1800 || turns_ >= 6 || under) { log("OUT farthest=%.0f marks=%d", farthest_, crumbs_); enter(Alone, seq, m); return false; }
            peer_[1] = replica.a[1]; // not the real ground: on a slope this can put him inside a hill, where he falls. Mode=ground uses real heights
            if (crumbs_ < MarkCount && far_ >= Marks[crumbs_] && !pause_) { std::memcpy(crumb_[crumbs_], replica.a, 12); log("MARK %.0f units", Marks[crumbs_]); crumbs_++; pause_ = 20; }
            if (pause_) pause_--;
            else if (apart(replica.a, peer_) < 4) { peer_[0] += 0.6f * std::sin(heading_ * 0.0174532925f); peer_[2] += 0.6f * std::cos(heading_ * 0.0174532925f); }
        } else if (stage_ == Alone) { // what does the game do with a companion it gets back far away?
            if (n < 250) return false;
            alone_ = far_; log("ALONE for 25 s: companion is now %.0f units away", far_); beside(me, 2); enter(Home, seq, m); return false;
        } else if (stage_ == Home) {
            if (n >= 40) { log("HOME off by %.2f", apart(replica.a, peer_)); enter(Direct, seq, m); return false; }
        } else if (stage_ == Direct) { // one hop to each place he stood before, then stay for three seconds
            const int i = n / 50;
            if (i >= crumbs_) { beside(me, 14); enter(Meet, seq, m); return false; }
            if (n % 50 == 0) { renew(m); first_ = true; put(crumb_[i]); }
            if (n % 50 == 49) {
                const float off = apart(replica.a, peer_), drop = replica.a[1] - peer_[1]; const bool ok = off < 1.5f && std::fabs(drop) < 1;
                if (ok && direct_ >= (i ? Marks[i - 1] : 0)) direct_ = Marks[i];
                log("DIRECT %.0f units: %s, off by %.2f, height %+.2f", Marks[i], ok ? "ok" : "FAILED", off, drop);
            }
        } else if (stage_ == Meet) {
            if (n >= 80) {
                const bool ok = apart(replica.a, peer_) < 1;
                log("ROAM DONE: place %s, walked to %.0f, placed directly to %.0f, pulled back %d, falls %d, placed %d, left alone ended at %.0f, meeting again %s, %d missed",
                    oneOk_ ? "PASS" : "FAIL", farthest_, direct_, pulls_, falls_, places_, alone_, ok ? "PASS" : "FAIL", missed);
                stage_ = Done; return false;
            }
            if (n > 20 && peer_[0] > me.a[0] + 2) peer_[0] -= 0.4f;
        }
        Pose friend_ = me; std::memcpy(friend_.a, peer_, 12); friend_.a[4] = heading_;
        m.receive(friend_, me.ms, first_); first_ = false;
        return m.move(me, replica, seq, prior, me.ms, d);
    }
};
} // namespace lt
