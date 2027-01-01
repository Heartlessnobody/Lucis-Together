// The shared fight: one enemy that the script creates in both games.
//
// Each game counts the damage dealt in its own world and sends the running
// total. The enemy's health is its maximum minus both totals, so a lost,
// repeated or late packet does no harm. The script applies the friend's total
// (src/Combat.ps1). This file has no Windows calls, so tests can replay it.
#pragma once
#include "link.h"

namespace lt {
struct FightView {                     // what the script last published
    float health, most, taken, enemy[3], yaw, motion; uint8_t target; // target: 1 to 4, or 0
    bool present() const { return most > 0; }
};
struct FightOrder { int number; float value, spot[3]; bool spotted; };

class Fight {
    static constexpr int LoadWait = 12000, Tries = 3;
    static constexpr float Range = 40, Stray = 10, Step = 1.2f, Apart = 1, Close = .4f, Lost = 8;
    FightMsg mine_{}, other_{};
    int64_t heard_ = -10000, asked_ = -100000, moved_{}, pushed_{}, aimedAt_{}, hit_{}; int tries_{}, aims_{}; uint8_t aimed_{}; bool steering_{}; bool askSeen_{}; uint8_t asksDone_{};
    double raw_{}, healed_{}; bool cleared_{}; char text_[96]{};
    static float flat(const float a[3], const float b[3]) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    static void toward(const float from[3], const float to[3], float out[3]) {
        const float far_ = flat(from, to), k = far_ > Lost || far_ < .01f ? 1 : std::fmin(Step / far_, .5f);
        out[0] = from[0] + (to[0] - from[0]) * k; out[1] = from[1] + (to[1] - from[1]) * k; out[2] = from[2] + (to[2] - from[2]) * k;
    }
    void begin(uint32_t round, const float place[3]) {
        const uint8_t asks = mine_.asks; mine_ = FightMsg{}; mine_.asks = asks;
        mine_.round = round; mine_.stage = FightMsg::Loading; std::memcpy(mine_.place, place, 12);
        raw_ = healed_ = 0; tries_ = 0; asked_ = -100000; cleared_ = steering_ = false; aimed_ = 0; aims_ = 0; aimedAt_ = pushed_ = hit_ = 0; say("Getting the enemy ready");
    }
    void say(const char* s) { snprintf(text_, sizeof text_, "%s", s); }
    bool same(int64_t now) const { return now - heard_ < 1200 && other_.round == mine_.round; }
    // The friend's damage, in units of this game's enemy.
    double theirs() const {
        if (other_.round != mine_.round || !(other_.most > 0) || !(mine_.most > 0)) return 0;
        return std::fmax(0., std::ceil(double(other_.dealt) * mine_.most / other_.most - 1e-3));
    }
public:
    bool host = true;
    const FightMsg& message() const { return mine_; }
    const char* text() const { return text_; }
    bool active() const { return mine_.stage == FightMsg::Loading || mine_.stage == FightMsg::Alive; }
    // Distance between the two copies, or -1 when the friend has none.
    float apart() const { return active() && other_.round == mine_.round && other_.stage == FightMsg::Alive ? flat(mine_.enemy, other_.enemy) : -1; }
    const FightMsg& friends() const { return other_; }
    void reset(bool isHost) { *this = Fight{}; host = isHost; }

    // The player pressed the fight key. Returns what to tell them, or null if it started.
    // Only the host starts rounds. The friend's request travels in `asks`.
    const char* start(const Pose& me, const Pose* friend_) {
        if (active()) { mine_.stage = FightMsg::Ended; say("Fight called off"); return nullptr; }
        if (me.battle) return "Finish this battle first";
        if (friend_ && flat(me.a, friend_->a) > Range) return "Stand closer to your friend to start a fight";
        if (friend_ && friend_->battle) return "Your friend is still in a battle";
        if (!host) { mine_.asks++; say("Asked the host to start a fight"); return nullptr; }
        const float yaw = me.a[4] * 0.0174532925f;
        const float place[3]{me.a[0] + 6 * std::sin(yaw), me.a[1], me.a[2] + 6 * std::cos(yaw)};
        begin(uint32_t(me.ms) ? uint32_t(me.ms) : 1, place); // unlike any round before a restart
        return nullptr;
    }
    void receive(const FightMsg& m, int64_t now) {
        if (!host && m.round && m.round != mine_.round && m.stage == FightMsg::Loading) begin(m.round, m.place);
        other_ = m; heard_ = now;
        if (!askSeen_) { askSeen_ = true; asksDone_ = m.asks; }
    }
    // True once for each time the friend asked for a fight.
    bool asked() { if (!host || asksDone_ == other_.asks) return false; asksDone_ = other_.asks; return true; }
    // A new connection may be a different player or a restarted game.
    void lostPeer() { askSeen_ = false; other_ = FightMsg{}; heard_ = -10000; }

    // One script update. `companion` is the friend's character in this game and
    // `friend_` where the friend really is, both null when not linked.
    bool tick(const FightView& v, const Pose* companion, int character, const Pose* friend_, int64_t now, FightOrder& out) {
        out = FightOrder{};
        const auto order = [&](int number, float value = 0) { out.number = number; out.value = value; return true; };
        if (mine_.stage == FightMsg::Loading) {
            if (same(now) && (other_.stage == FightMsg::Ended || (other_.stage == FightMsg::Dead && !v.present()))) { mine_.stage = FightMsg::Ended; say("Your friend's game could not start the fight"); return false; }
            if (!cleared_) {           // an enemy from an earlier round has to go first
                if (v.present()) { if (now - asked_ < 1500) return false; asked_ = now; return order(3); }
                cleared_ = true; asked_ = -100000;
            }
            if (v.present()) {
                mine_.stage = FightMsg::Alive; mine_.most = v.most; raw_ = double(v.most) - v.health - v.taken;
                std::memcpy(mine_.enemy, v.enemy, 12); say("Fight on"); return false;
            }
            if (now - asked_ < LoadWait) return false;
            if (tries_++ == Tries) { mine_.stage = FightMsg::Ended; say("The game could not create the enemy"); return false; }
            asked_ = now; std::memcpy(out.spot, mine_.place, 12); out.spotted = true;
            return order(1);
        }
        if (mine_.stage == FightMsg::Ended) {
            if (!v.present() || now - asked_ < 1500 || !mine_.round) return false;
            asked_ = now; return order(3);
        }
        if (mine_.stage != FightMsg::Alive) return false;

        if (v.present()) {
            // Everything missing that the script did not take for the friend happened here.
            const double raw = double(v.most) - v.health - v.taken, change = raw - raw_;
            if (change > 0) mine_.dealt += float(change); else if (v.health > 0) healed_ -= change;
            raw_ = raw; std::memcpy(mine_.enemy, v.enemy, 12); mine_.yaw = v.yaw; mine_.motion = v.motion; mine_.target = v.target;
        }
        const double left = double(mine_.most) - mine_.dealt - theirs();
        snprintf(text_, sizeof text_, "Enemy %d%%   you %.0f   friend %.0f", int(std::fmax(0., std::ceil(left * 100 / mine_.most))), double(mine_.dealt), theirs());
        if (!v.present()) {            // gone: beaten, or the game took it away
            mine_.stage = left <= 0 ? FightMsg::Dead : FightMsg::Ended;
            say(left <= 0 ? "Enemy defeated" : "The enemy is gone"); return false;
        }
        if (v.health <= 0) {           // beaten here, whatever the sums say. The friend's total has to agree
            if (left > 0) mine_.dealt += float(std::ceil(left));
            mine_.stage = FightMsg::Dead; say("Enemy defeated"); return false;
        }
        // Both totals say it is beaten. It may recover health faster than exact totals can take it
        // away, so ask for far more than it has left. Repeated until it is down.
        if (left <= 0) { if (now - asked_ < 500) return false; asked_ = now; return order(2, v.taken + v.most * 2); }
        const double due = theirs() + healed_;
        // A running total, so every second update is enough. That leaves room for the other orders.
        if (due > v.taken && now - hit_ >= 190) { hit_ = now; return order(2, float(due)); }
        if (same(now) && other_.stage == FightMsg::Ended) { mine_.stage = FightMsg::Ended; asked_ = -100000; say("Fight called off"); return false; }

        // The game's own AI fights for the companion. Only bring it back, in one
        // jump, when it strays from where the friend stands.
        if (companion && friend_ && character >= 0 && character < 4) {
            const float far_ = flat(companion->a, friend_->a);
            if (far_ > Stray && far_ < Range * 2 && std::fabs(companion->a[1] - friend_->a[1]) < 3 && now - moved_ >= 2000) {
                moved_ = now; std::memcpy(out.spot, friend_->a, 12); out.spotted = true; return order(4 + character);
            }
        }
        // Each game plays its own copy of the enemy. The guest's goes for whom the host's goes for, so
        // both walk and attack alike, and small steps close the distance that is left.
        if (host || !same(now) || other_.stage != FightMsg::Alive) return false;
        // It may keep its own target for a while, so ask less often after three tries. The steps below still work.
        if (other_.target == v.target) aims_ = 0;
        if (other_.target && other_.target != v.target && now - aimedAt_ > (other_.target != aimed_ ? 400 : aims_ < 3 ? 1000 : 5000)) {
            aims_ = other_.target == aimed_ ? aims_ + 1 : 1; aimed_ = other_.target; aimedAt_ = now; return order(12, aimed_);
        }
        const float apart_ = apart();
        steering_ = apart_ > (steering_ ? Close : Apart) && std::fabs(v.enemy[1] - other_.enemy[1]) < 3;
        if (steering_ && now - pushed_ >= 190) { // every second update, so other orders get their turn
            pushed_ = now; toward(v.enemy, other_.enemy, out.spot); out.spotted = true; return order(8);
        }
        return false;
    }
};

// A battle of this game's own, with its own enemies. The game calls the whole party to the player, also
// the friend's character, who may be far away and not fighting at all. His AI cannot be held during a
// battle, so put him back where the friend is, with the same order as in a shared fight.
class Battle {
    static constexpr float Near = 40, Home = 25;
    int64_t next_{}; int pulled_{};
public:
    int moves{};
    bool tick(const Pose& me, const Pose& companion, const Pose& friend_, int character, float reach, int64_t now, FightOrder& out) {
        if (!me.battle) { *this = Battle{}; return false; }
        const auto flat = [](const Pose& a, const Pose& b) { const float x = a.a[0] - b.a[0], z = a.a[2] - b.a[2]; return std::sqrt(x * x + z * z); };
        const float apart = flat(me, friend_); const bool far_ = apart > Near;
        if (character < 0 || character > 3 || apart > reach || now < next_) return false;
        const bool fell = std::fabs(companion.a[1] - friend_.a[1]) > 12;
        if (flat(companion, friend_) <= (far_ ? 5 : 10) && !fell) return false; // near the player his AI may fight beside them
        next_ = now + (far_ ? 300 : 2000);
        // If the game keeps calling him back, or there is no ground, do not go on flashing him to and fro.
        if (moves && far_ && (fell || flat(companion, me) < Home) && ++pulled_ >= 12) { pulled_ = 0; next_ = now + 10000; return false; }
        moves++; out = FightOrder{}; out.number = 4 + character; std::memcpy(out.spot, friend_.a, 12); out.spotted = true;
        return true;
    }
};
} // namespace lt
