// Takes a joining player to the host, wherever the host is on the main map.
// Only the friend's position arrives over the network. The script in src/Graph.ps1 makes the move:
// it has the game load the area anew around the player or, if that fails, moves the player and looks
// for ground. It often keeps running, so the player's height tells when there is ground: the player is
// put slightly above it, hangs there while the land loads, and then drops. The script blocks saving first.
// A long way is split, see stops_.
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
    static constexpr float Go = 1040000, GoEnd = 1200000, Guard = 999925, Allow = 999926, Shown = 999927, Free = 999929; // commands, see src/Graph.ps1
    static constexpr float Far = 100;                      // nearer than this, the companion simply walks over
    struct Seen { const float* me; const float* friend_; bool live, able, busy, friendBusy; Where mine, theirs; bool scene = false; }; // scene: FFXV is in its event mode and hides its displays. Older mods never say so
    enum class Stage { Off, Ready, Going }; // Going: the command is out
private:
    static constexpr float Base = 1060000, Anew = 1100000, Lift = 0.25f; // the lift: floats this large step by an eighth. Rather above the ground than below
    static constexpr int Tries = 2, Settle = 30, First = 100, Restless = 100;    // First: once a save is loaded, FFXV may still show its loading screen
    static constexpr int64_t Patience = 240000;            // loading the whole area took more than 30 s on one PC
    static constexpr int64_t Limit = 100000;               // the script takes no other trip for 90 s, and by then gives the player their weight back
    // In FFXV, trips of 1622 and 7952 units ended on the ground. One of about 11085 units never did: the
    // script was loaded anew and the loading screen stayed, in three runs out of three. So a longer way has
    // a stop at one of the places to which FFXV itself returns the party, which have ground.
    static constexpr float Reach = 8000;
    static constexpr float stops_[8][3] = {{21324, 42.26f, 11760.66f}, {23293.57f, 30.59f, 14301.44f}, {21286.73f, 127.12f, 15164.08f}, {20118.16f, 79.43f, 13925.51f},
        {14316.33f, 215.51f, 10472.59f}, {12209.76f, 289.77f, 14666.67f}, {13685.81f, 231.65f, 11173.19f}, {11808.91f, 347.94f, 15760.01f}};
    static constexpr int64_t Lost = 300000;
    // Loading the area anew puts FFXV in its event mode: no health display, and no menu. In two live runs out of two
    // it stayed in it after the first trip, and not after the later ones. Why is not known. The script then ends it,
    // soon after the arrival. FFXV's own script does so half a second after the picture starts to return.
    // A trip also waits for the end of a scene, but not forever.
    static constexpr int64_t SceneMost = 180000, Hidden = 2500, Again = 4000; static constexpr int Frees = 3;
    int64_t sceneAt_{}, shownAt_{}, freedAt_{}; int frees_{}; bool watch_{}, freeing_{}, settled_{}, bored_{};
    Stage stage_ = Stage::Off; bool via_{}, lost_{};       // via_: this trip ends at a stop, not at the friend
    float target_[3]{}, lastY_{}, far_{}, hung_{}, order_{}; int ticks_{}, steady_{}, tries_{}, guard_{}, trips_{}; int64_t sentAt_{}, thereAt_{}, noteAt_{}, warnedAt_{}; char note_[96]{}; bool moved_{}, warned_{}, dropped_{}, landed_{};
    static float gap(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return std::sqrt(x * x + z * z); }
    void say(int64_t t, const char* text) { snprintf(note_, sizeof note_, "%s", text); noteAt_ = t; }
    void end() { stage_ = Stage::Off; tries_ = 0; }
public:
    static bool onMap(float x, float z) { return x > 5000 && x < 36000 && z > 1000 && z < 34000; }
    static bool onMap(const float* p) { return onMap(p[0], p[2]) && std::fabs(p[1]) < 5000; }
    // The stop on the way to a friend who is too far for one trip, or null.
    static const float* stop(const float* me, const float* to) {
        const float* best = nullptr; float left = gap(me, to); if (left <= Reach) return nullptr;
        for (const auto& p : stops_) { const float on = gap(p, to); if (gap(me, p) <= Reach && on < left - 500) { best = p; left = on; } }
        return best;
    }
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
    bool watching() const { return watch_; }               // FFXV has not shown its displays since the last trip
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
        if (guard_ > 0 && stage_ != Stage::Going) { out[0] = out[2] = 0; out[1] = guard_ > 3 ? Shown : order_; return true; }
        if (watch_ && stage_ != Stage::Going && displays(s, t)) { out[0] = out[2] = 0; out[1] = Free; return true; }
        if (stage_ == Stage::Off) return false;
        ticks_++;
        if (stage_ == Stage::Going) return arrive(s, t);
        if (!s.able) { end(); return false; }              // the older mod: alpha 5's way of joining. It has no trip to wait for
        if (ticks_ >= Settle && !watch_ && s.able && s.live && s.mine == Where::Elsewhere && (s.theirs == Where::Elsewhere || s.theirs == Where::Unknown) && gap(s.me, s.friend_) <= Far) { end(); return false; } // together in a story area already. Unknown: an older version does not say
        if (ticks_ < (settled_ ? Settle : First) || watch_) return false; // let the save settle first
        if (const char* no = refusal(s)) {
            if (!s.live) return false;
            if (!warned_) { warned_ = true; warnedAt_ = t; log("TRAVEL: %s", no); }
            say(t, no); if (t - warnedAt_ > 60000) end();  // nobody is moved by surprise much later. The menu still offers it
            return false;
        }
        warned_ = false;
        if (!tries_ && gap(s.me, s.friend_) <= Far) { end(); return false; } // after a failed try the player is there, but in the air
        if (s.busy || s.friendBusy) { say(t, "You go to your friend after the battle"); return false; }
        if (s.scene) {
            if (!sceneAt_) { sceneAt_ = t; log("TRAVEL: waiting, FFXV shows a scene or is still loading"); }
            say(t, "You go to your friend after this scene"); if (t - sceneAt_ < SceneMost) return false;
            if (!bored_) { bored_ = true; log("TRAVEL: FFXV is still in its event mode after three minutes. Going anyway"); }
        } else if (sceneAt_) { sceneAt_ = 0; bored_ = false; ticks_ = 0; return false; }
        // Not while the friend jumps or falls: there would be no ground at that height.
        if (sentAt_ && t - sentAt_ < Limit) { say(t, "You go on to your friend in a moment"); return false; }
        steady_ = std::fabs(s.friend_[1] - lastY_) < 0.06f ? steady_ + 1 : 0; lastY_ = s.friend_[1];
        if (steady_ < 5 && ticks_ < Settle + Restless) return false;
        const float* rest = stop(s.me, s.friend_); via_ = rest != nullptr;
        std::memcpy(target_, rest ? rest : s.friend_, sizeof target_);
        out[0] = target_[0]; out[2] = target_[2]; out[1] = (tries_ ? Base : Anew) + target_[1] + Lift;
        far_ = gap(s.me, target_);
        return true;
    }
    // The script has the command.
    void sent(float y, int64_t t) {
        if (y == Guard || y == Allow || y == Shown) { guard_--; return; }
        if (y == Free) { freeing_ = false; return; }
        log("TRAVEL: going %.0f units to %.1f,%.1f,%.1f%s", far_, target_[0], target_[1], target_[2], tries_ ? ", moving the player there" : ", loading the area anew");
        if (via_) log("TRAVEL: that is a stop. Your friend is too far for one trip");
        settled_ = true; bored_ = false; sceneAt_ = 0; watch_ = freeing_ = false;
        stage_ = Stage::Going; lost_ = false; sentAt_ = t; thereAt_ = 0; steady_ = 0; dropped_ = landed_ = false; tries_++; moved_ = true;
    }
    // While the script is away. True once, when the loading has taken too long.
    bool lost(int64_t t) {
        if (stage_ != Stage::Going || lost_ || t - sentAt_ < Lost) return false;
        log("TRAVEL: FFXV is still loading after five minutes. It will not finish. Close the game"); return lost_ = true;
    }
    const char* note(int64_t t) const { return noteAt_ && t - noteAt_ < 6000 ? note_ : nullptr; }
private:
    // The game may be shown again. The script blocked saving: say it again, or allow it if this player never left.
    void order(float what) { order_ = what; guard_ = 4; moved_ = what == Guard; watch_ = true; freeing_ = false; shownAt_ = freedAt_ = 0; frees_ = 0; }
    // After a trip. True: the script should end FFXV's event mode now.
    bool displays(const Seen& s, int64_t t) {
        if (freeing_) return true;
        if (!shownAt_) shownAt_ = t;
        if (!s.scene) { watch_ = false; log("TRAVEL: FFXV shows its displays, %.1f s after the trip%s", double(t - shownAt_) / 1000, frees_ ? ", with the mod's help" : ""); return false; }
        if (t - shownAt_ < Hidden || (freedAt_ && t - freedAt_ < Again)) return false;
        if (frees_ == Frees) { watch_ = false; log("TRAVEL: FFXV STILL HIDES its displays and menu. Load a save to get them back"); say(t, "No menu? Close FFXV and load your save again"); return false; }
        frees_++; freedAt_ = t; log("TRAVEL: FFXV still hides its displays. Ending its event mode, try %d", frees_); return freeing_ = true;
    }
    bool arrive(const Seen& s, int64_t t) {
        const float y = s.me[1], fell = std::fabs(y - lastY_); lastY_ = y;
        if (gap(s.me, target_) <= Far && (thereAt_ || std::fabs(y - target_[1]) < 20)) {
            if (!thereAt_) { thereAt_ = t; hung_ = y; log("TRAVEL: at the target after %.1f s, waiting for the ground", double(t - sentAt_) / 1000); return false; }
            if (std::fabs(y - hung_) > 0.05f || y - target_[1] < 0.12f) dropped_ = true; // the land may already be there
            steady_ = dropped_ && fell < 0.12f && y > target_[1] - 20 ? steady_ + 1 : 0;
            if (steady_ >= 20) {                           // not only the start of a fall
                log("TRAVEL: on the ground after %.1f s, %.1f off the target, %.1f higher", double(t - sentAt_) / 1000, gap(s.me, target_), y - target_[1]);
                if (via_) { order(Guard); stage_ = Stage::Ready; ticks_ = steady_ = tries_ = 0; return false; }
                landed_ = true; trips_++; order(Guard); say(t, "You are with your friend. Don't save your game here"); end(); return false;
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
