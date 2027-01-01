// Takes a joining player to the host, wherever the host is on the main map.
// Only the friend's position arrives over the network. The script in src/Graph.ps1 makes the move:
// it has the game load the area anew around the player or, if that fails, moves the player and looks
// for ground. It often keeps running, so the player's height tells when there is ground: the player is
// put slightly above it, hangs there while the land loads, and then drops. The script blocks saving first.
// Time is passed in so tests can replay it exactly.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace lt {
inline void log(const char* format, ...);
enum class Where : uint8_t { Unknown, Map, Elsewhere, Title }; // where a player is. Map: Leide, Duscae and Cleigne
class Travel {
public:
    static constexpr float Go = 1040000, GoEnd = 1200000, Guard = 999925, Allow = 999926, Shown = 999927; // commands, see src/Graph.ps1
    static constexpr float Far = 100;                      // nearer than this, the companion simply walks over
    struct Seen { const float* me; const float* friend_; bool live, able, busy, friendBusy; Where mine, theirs; };
    enum class Stage { Off, Ready, Going }; // Going: the command is out
private:
    static constexpr float Base = 1060000, Anew = 1100000, Lift = 0.25f; // the lift: floats this large step by an eighth. Rather above the ground than below
    static constexpr int Tries = 2, Settle = 30, Restless = 100;
    static constexpr int64_t Patience = 240000;            // loading the whole area took more than 30 s on one PC
    static constexpr int64_t Limit = 100000;               // the script takes no other trip for 90 s, and by then gives the player their weight back
    Stage stage_ = Stage::Off;
    float target_[3]{}, lastY_{}, far_{}, hung_{}, order_{}; int ticks_{}, steady_{}, tries_{}, guard_{}, trips_{}; int64_t sentAt_{}, thereAt_{}, noteAt_{}, warnedAt_{}; char note_[96]{}; bool moved_{}, warned_{}, dropped_{}, landed_{};
    static float gap(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    void say(int64_t t, const char* text) { snprintf(note_, sizeof note_, "%s", text); noteAt_ = t; }
    void end() { stage_ = Stage::Off; tries_ = 0; }
public:
    static bool onMap(float x, float z) { return x > 5000 && x < 36000 && z > 1000 && z < 34000; }
    static bool onMap(const float* p) { return onMap(p[0], p[2]) && std::fabs(p[1]) < 5000; }
    // At the title, before a save is loaded, or from the menu.
    void ask() { if (stage_ == Stage::Off) { stage_ = Stage::Ready; ticks_ = steady_ = tries_ = 0; noteAt_ = 0; warned_ = false; } }
    bool pending() const { return stage_ != Stage::Off; }
    // The player stays Noctis until the trip is over: a change now could go wrong while the land loads.
    bool holding() const { return pending() && !warned_; }
    bool going() const { return stage_ == Stage::Going; }
    bool moved() const { return moved_; }                  // this player's game does not save now
    bool landed() const { return landed_; }                // the last trip ended on solid ground
    int trips() const { return trips_; }
    bool guarding() const { return guard_ > 0; }
    // The script was found again, after a loading screen or a menu.
    void found() { if (stage_ == Stage::Ready) ticks_ = 0; }
    // Why it does not go, or null. Also decides whether the menu offers it.
    static const char* refusal(const Seen& s) {
        if (!s.able) return "Needs the new mod in Flagrum on this PC";
        if (!s.live) return "Waiting for your friend";
        if (s.theirs == Where::Elsewhere || !onMap(s.friend_)) return "Your friend is in a story area. Meet in the open world";
        if (s.mine != Where::Map) return "Load a save in Leide, Duscae or Cleigne first";
        return nullptr;
    }
    bool offered(const Seen& s) const { return !pending() && !refusal(s) && gap(s.me, s.friend_) > Far; }
    // Once per script update. True: out holds the command to send now.
    bool tick(const Seen& s, int64_t t, float out[3]) {
        if (guard_ > 0 && stage_ == Stage::Off) { out[0] = out[2] = 0; out[1] = guard_ > 3 ? Shown : order_; return true; }
        if (stage_ == Stage::Off) return false;
        ticks_++;
        if (stage_ == Stage::Going) return arrive(s, t);
        if (ticks_ < Settle) return false;                 // let the save settle first
        if (s.able && s.live && s.mine == Where::Elsewhere && (s.theirs == Where::Elsewhere || s.theirs == Where::Unknown) && gap(s.me, s.friend_) <= Far) { end(); return false; } // together in a story area already. Unknown: an older version does not say
        if (const char* no = refusal(s)) {
            if (!s.able) { end(); return false; }          // the older mod: alpha 5's way of joining
            if (!s.live) return false;
            if (!warned_) { warned_ = true; warnedAt_ = t; log("TRAVEL: %s", no); }
            say(t, no); if (t - warnedAt_ > 60000) end();  // nobody is moved by surprise much later. The menu still offers it
            return false;
        }
        warned_ = false;
        if (!tries_ && gap(s.me, s.friend_) <= Far) { end(); return false; } // after a failed try the player is there, but in the air
        if (s.busy || s.friendBusy) { say(t, "You go to your friend after the battle"); return false; }
        // Not while the friend jumps or falls: there would be no ground at that height.
        if (sentAt_ && t - sentAt_ < Limit) { say(t, "You go to your friend in a moment"); return false; }
        steady_ = std::fabs(s.friend_[1] - lastY_) < 0.06f ? steady_ + 1 : 0; lastY_ = s.friend_[1];
        if (steady_ < 5 && ticks_ < Settle + Restless) return false;
        std::memcpy(target_, s.friend_, sizeof target_);
        out[0] = target_[0]; out[2] = target_[2]; out[1] = (tries_ ? Base : Anew) + target_[1] + Lift;
        far_ = gap(s.me, target_);
        return true;
    }
    // The script has the command.
    void sent(float y, int64_t t) {
        if (y == Guard || y == Allow || y == Shown) { guard_--; return; }
        log("TRAVEL: going %.0f units to %.1f,%.1f,%.1f%s", far_, target_[0], target_[1], target_[2], tries_ ? ", moving the player there" : ", loading the area anew");
        stage_ = Stage::Going; sentAt_ = t; thereAt_ = 0; steady_ = 0; dropped_ = landed_ = false; tries_++; moved_ = true;
    }
    const char* note(int64_t t) const { return noteAt_ && t - noteAt_ < 6000 ? note_ : nullptr; }
private:
    // The game may be shown again. The script blocked saving: say it again, or allow it if this player never left.
    void order(float what) { order_ = what; guard_ = 4; moved_ = what == Guard; }
    bool arrive(const Seen& s, int64_t t) {
        const float y = s.me[1], fell = std::fabs(y - lastY_); lastY_ = y;
        if (gap(s.me, target_) <= Far && (thereAt_ || std::fabs(y - target_[1]) < 20)) {
            if (!thereAt_) { thereAt_ = t; hung_ = y; log("TRAVEL: at the target after %.1f s, waiting for the ground", double(t - sentAt_) / 1000); return false; }
            if (std::fabs(y - hung_) > 0.05f || y - target_[1] < 0.12f) dropped_ = true; // the land may already be there
            steady_ = dropped_ && fell < 0.12f && y > target_[1] - 20 ? steady_ + 1 : 0;
            if (steady_ >= 20) {                           // not only the start of a fall
                log("TRAVEL: on the ground after %.1f s, %.1f off the target, %.1f higher", double(t - sentAt_) / 1000, gap(s.me, target_), y - target_[1]);
                landed_ = true; trips_++; order(Guard); say(t, "You are with your friend. Your game doesn't save here"); end(); return false;
            }
        }
        if (t - sentAt_ < (tries_ > 1 ? Limit : Patience)) return false;
        log("TRAVEL: %s", !thereAt_ ? "the player was not moved" : y < target_[1] - 20 ? "the player fell through the world" : "there is still no ground");
        return retry(t);
    }
    bool retry(int64_t t) {
        if (tries_ < Tries) { stage_ = Stage::Ready; ticks_ = 0; steady_ = 0; return false; }
        log("TRAVEL FAILED"); order(thereAt_ || trips_ ? Guard : Allow); say(t, "FFXV did not take you there. Load a save near your friend"); end(); return false;
    }
};
} // namespace lt
