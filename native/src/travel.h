// Takes a joining player to the host, wherever the host is on the main map.
// Only the friend's position arrives over the network. The move itself is the game's own way of
// loading the world again around the player at a given spot, started by the script in
// src/Graph.ps1. It uses this player's own story state, and the script blocks saving first.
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
    static constexpr float Go = 1040000, GoEnd = 1200000, Guard = 999925; // commands, see src/Graph.ps1
    static constexpr float Far = 100;                      // nearer than this, the companion simply walks over
    struct Seen { const float* me; const float* friend_; bool live, able, busy, friendBusy; Where mine, theirs; };
    enum class Stage { Off, Ready, Going, Back }; // Going: the command is out. Back: the script runs again after the loading screen
private:
    // How to choose the area to load. First the game chooses. If that fails, by the internal
    // names' own places: area_duscae lies at the low end of x, area_cleigne between it and Leide.
    static constexpr float Auto = 1060000, Leide = 1100000, Duscae = 1140000, Cleigne = 1180000;
    static constexpr int Tries = 2, Settle = 30, Restless = 100;
    Stage stage_ = Stage::Off;
    float target_[3]{}, lastY_{}, far_{}; int ticks_{}, steady_{}, tries_{}, guard_{}, trips_{}; int64_t sentAt_{}, noteAt_{}, warnedAt_{}; char note_[96]{}; bool moved_{}, warned_{};
    static float gap(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    void say(int64_t t, const char* text) { snprintf(note_, sizeof note_, "%s", text); noteAt_ = t; }
    void end() { stage_ = Stage::Off; tries_ = 0; }
public:
    static bool onMap(float x, float z) { return x > 5000 && x < 36000 && z > 1000 && z < 34000; }
    static bool onMap(const float* p) { return onMap(p[0], p[2]) && std::fabs(p[1]) < 5000; }
    static float base(int attempt, const float* p) { return !attempt ? Auto : p[0] < 16100 ? Duscae : p[0] < 20000 ? Cleigne : Leide; }
    // At the title, before a save is loaded, or from the menu.
    void ask() { if (stage_ == Stage::Off) { stage_ = Stage::Ready; ticks_ = steady_ = tries_ = 0; noteAt_ = 0; warned_ = false; } }
    bool pending() const { return stage_ != Stage::Off; }
    // The player stays Noctis until the trip is over: a change now would be lost in the loading screen.
    bool holding() const { return pending() && !warned_; }
    bool going() const { return stage_ == Stage::Going || stage_ == Stage::Back; }
    bool moved() const { return moved_; }                  // this player's game does not save now
    int trips() const { return trips_; }
    bool guarding() const { return guard_ > 0; }
    // The script was found again, after a loading screen or a menu.
    void found() { if (stage_ == Stage::Going) { stage_ = Stage::Back; ticks_ = 0; } else if (stage_ == Stage::Ready) ticks_ = 0; }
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
        if (guard_ > 0 && stage_ == Stage::Off) { out[0] = out[2] = 0; out[1] = Guard; return true; } // the reload may have allowed saving again
        if (stage_ == Stage::Off) return false;
        ticks_++;
        if (stage_ == Stage::Going) {
            if (t - sentAt_ < 24000) return false;
            log("TRAVEL: the game did not start to load"); moved_ = trips_ > 0; // the script has given up as well, and allows saving again
            return retry(t);
        }
        if (stage_ == Stage::Back) {
            if (ticks_ < 5) return false;
            const float off = gap(s.me, target_);
            log("TRAVEL: loaded after %.1f s, %.1f off the target, %.1f higher", double(t - sentAt_) / 1000, off, s.me[1] - target_[1]);
            guard_ = 3; trips_++;
            if (off > Far) return retry(t);
            say(t, "You are with your friend. Your game doesn't save here"); end(); return false;
        }
        if (ticks_ < Settle) return false;                 // let the save settle first
        if (s.able && s.live && s.mine == Where::Elsewhere && s.theirs == Where::Elsewhere && gap(s.me, s.friend_) <= Far) { end(); return false; } // together in a story area already
        if (const char* no = refusal(s)) {
            if (!s.able) { end(); return false; }          // the older mod: alpha 5's way of joining
            if (!s.live) return false;
            if (!warned_) { warned_ = true; warnedAt_ = t; log("TRAVEL: %s", no); }
            say(t, no); if (t - warnedAt_ > 60000) end();  // nobody is moved by surprise much later. The menu still offers it
            return false;
        }
        warned_ = false;
        if (gap(s.me, s.friend_) <= Far) { end(); return false; }
        if (s.busy || s.friendBusy) { say(t, "You go to your friend after the battle"); return false; }
        // Not while the friend jumps or falls: there would be no ground at that height.
        steady_ = std::fabs(s.friend_[1] - lastY_) < 0.06f ? steady_ + 1 : 0; lastY_ = s.friend_[1];
        if (steady_ < 5 && ticks_ < Settle + Restless) return false;
        std::memcpy(target_, s.friend_, sizeof target_);
        out[0] = target_[0]; out[2] = target_[2]; out[1] = base(tries_, target_) + target_[1] + 0.25f; // floats this large step by an eighth. Rather above the ground than below
        far_ = gap(s.me, target_);
        return true;
    }
    // The script has the command.
    void sent(float y, int64_t t) {
        if (y == Guard) { guard_--; return; }
        const float b = base(tries_, target_);
        log("TRAVEL: going %.0f units to %.1f,%.1f,%.1f, area %s", far_, target_[0], target_[1], target_[2], b == Auto ? "chosen by the game" : b == Duscae ? "duscae" : b == Cleigne ? "cleigne" : "leide");
        stage_ = Stage::Going; sentAt_ = t; tries_++; moved_ = true;
    }
    const char* note(int64_t t) const { return noteAt_ && t - noteAt_ < 6000 ? note_ : nullptr; }
private:
    bool retry(int64_t t) {
        if (tries_ < Tries) { stage_ = Stage::Ready; ticks_ = 0; steady_ = 0; return false; }
        log("TRAVEL FAILED"); say(t, "FFXV did not take you there. Load a save near your friend"); end(); return false;
    }
};
} // namespace lt
