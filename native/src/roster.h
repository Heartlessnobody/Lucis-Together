// Who plays whom. Decides which character this player controls, which companion
// stands in for the friend, and who gives way when both want the same one.
// Needs mod 2.0, whose script reports the party and accepts character commands.
// Time is passed in so tests can replay it exactly.
#pragma once
#include "ui_status.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace lt {
class Roster {
public:
    // The game's own player numbers. The lobby and the network use another order,
    // see character() below.
    enum { Noctis, Gladio, Prompto, Ignis, Unknown = -1 };
    static constexpr float Ask = 999900, Force = 999905, Lane = 999910, Event = 999915, Both = 999920, Group = 999930; // inbox commands, plus a player number
    static const char* name(int c) { static const char* n[] = {"Noctis", "Gladiolus", "Prompto", "Ignis"}; return c >= 0 && c < 4 ? n[c] : "nobody"; }
    static bool control(float y) { return y >= Ask && y < 999960; }
    enum Way { Switch, Request, Direct, Full, Party };
private:
    static constexpr int Tries = 4;
    // Party: a new party led by the character, as in FFXV's multiplayer mode. In a live test he kept
    // his own weapon and moves and answered outside the outpost. It names all four, so it needs all
    // four present. Direct: control only, without the character's body, moves and weapons. It takes
    // 0.2 s and stays, but he may stop answering when the player leaves an outpost, see refresh().
    // Switch: FFXV's own switch, started by its script event. The game undid it after 1.4 s, twice.
    // Full: Direct and then Switch, in one command. It did nothing then. Request: the game's change
    // request, ignored every time. Older scripts have only Direct and Request.
    int64_t patience() const { return way_ == Direct ? 1500 : 4000; }
    Way other() const {
        if (only_ >= 0) return Way(only_);
        if (!events_) return way_ == Direct ? Request : Direct;
        return way_ == Party ? Direct : way_ == Direct ? Switch : way_ == Switch ? Full : parties_ ? Party : Direct;
    }
    mutable SRWLOCK lock_ = SRWLOCK_INIT;
    struct Guard { SRWLOCK* l; explicit Guard(SRWLOCK& x) : l(&x) { AcquireSRWLockExclusive(l); } ~Guard() { ReleaseSRWLockExclusive(l); } };
    bool active_{}, modded_{}, host_{}, battle_{}, heard_{}, linked_{}, met_{}; // met_: linked at least once this session
    int me_ = Unknown, want_ = Unknown, previous_ = Unknown, lane_ = Unknown, prefer_ = Unknown;
    unsigned party_{};
    int friend_ = Unknown, friendWant_ = Unknown;
    int64_t linkedAt_{}, asked_{}, laneAt_{}, rest_{}, noteAt_{};
    int tries_{}, only_ = -1; Way way_ = Direct; int got_ = Unknown, age_{}, undone_{}, via_ = Unknown; int64_t again_{}; // via_: played for a moment while refreshing
     bool events_{}, parties_{}, lacking_{}, moved_{}, calm_ = true; int64_t calmAt_{}; // way_: worked last, or is tried next. moved_: a request is out. lacking_: someone is away, so no party change
    char note_[96]{};

    bool in(int c) const { return c >= 0 && (party_ >> c & 1); }
    // An older DLL or overlay never says who it plays: its host is Noctis, its joiner Gladio.
    bool silent(int64_t now) const { return linked_ && !heard_ && now - linkedAt_ > 3000; }
    int assumed() const { return host_ ? Gladio : Noctis; }
    bool taken(int c, int64_t now) const { return linked_ && (heard_ ? c == friend_ || c == friendWant_ : silent(now) && c == assumed()); }
    int stand() const { return heard_ && friend_ >= 0 ? friend_ : assumed(); } // the companion that follows the friend
    int freeOne(int64_t now) const {
        for (int c : {previous_, int(Gladio), int(Noctis), int(Ignis), int(Prompto)}) if (in(c) && c != want_ && !taken(c, now)) return c;
        return me_;
    }
    void say(int64_t now, const char* format, const char* a, const char* b = "") { snprintf(note_, sizeof note_, format, a, b); noteAt_ = now; }
    void aim(int c) { want_ = c; asked_ = 0; tries_ = 0; moved_ = false; }
    void settle(int64_t now) { // both hold or want the same character
        if (!linked_ || want_ < 0 || now < rest_ || (heard_ ? friendWant_ != want_ : !taken(want_, now))) return;
        if (host_ && heard_) return;                       // the joiner gives way
        const int c = freeOne(now), lost = want_;
        if (c == want_ || c < 0) return;
        aim(c); say(now, "Your friend has %s. Switching you to %s", name(lost), name(c));
    }
    const char* refusal(int c, int64_t now, const char*& who) const {
        who = name(c);
        if (!active_) return "Host or join first";
        if (!modded_) return "Needs the 2.0 mod in Flagrum on this PC";
        if (me_ < 0) return "Waiting for the game";
        if (c == want_) return me_ == want_ ? "You are playing %s" : "Switching to %s";
        if (!in(c)) return "%s is not in your party";
        if (taken(c, now)) return "Your friend is playing %s";
        if (battle_) return "Finish the battle first";
        if (want_ != me_) { who = name(want_); return "Switching to %s"; }
        return nullptr;
    }
public:
    void begin(bool host, int prefer = Unknown) {
        Guard g(lock_);
        active_ = true; host_ = host; prefer_ = prefer; modded_ = battle_ = heard_ = linked_ = met_ = moved_ = events_ = parties_ = lacking_ = false; got_ = via_ = Unknown; again_ = 0; age_ = undone_ = 0; way_ = Direct; only_ = -1; calm_ = true; calmAt_ = 0;
        me_ = want_ = previous_ = lane_ = friend_ = friendWant_ = Unknown; party_ = 0;
        linkedAt_ = asked_ = laneAt_ = rest_ = noteAt_ = 0; tries_ = 0; note_[0] = 0;
    }
    // Whether the script can start the game's own switch. Call before script().
    void events(bool on) { Guard g(lock_); if (on != events_) { events_ = on; way_ = Direct; } if (only_ >= 0) way_ = Way(only_); }
    void parties(bool on) { Guard g(lock_); if (on != parties_) { parties_ = on; way_ = on ? Party : Direct; lacking_ = false; } if (only_ >= 0) way_ = Way(only_); } // the script has the party change
    void only(int way) { Guard g(lock_); only_ = way; if (way >= 0) way_ = Way(way); } // for tests: no other way is tried
    void end() { Guard g(lock_); active_ = linked_ = false; }
    // The 1.9.1 script: fixed characters.
    void fixed(int me) { Guard g(lock_); modded_ = false; me_ = want_ = me; party_ = 3; }
    // What the 2.0 script reported. Returns true when the companion changed.
    bool script(int me, int lane, unsigned party, bool battle, int64_t now, unsigned list = 0) { // list: the game's party, 0 if the script does not say. party: who stands here
        Guard g(lock_); const bool whole = party == 15 && (!list || list == 15); // the party change makes everyone a member, which is wrong where the story sent someone away
        modded_ = true; party_ = party; battle_ = battle; calm_ = now >= calmAt_;
        const bool changed = lane != lane_; lane_ = lane;
        if (++age_ >= 50 && me_ == want_ && via_ < 0) undone_ = 0; // he stayed. Counted in updates: a pause may last minutes
        if (want_ != me_ && !asked_ && only_ < 0 && parties_) { // choose before asking: the change itself may take people away for a moment
            if (way_ == Party && !whole) { way_ = Direct; lacking_ = true; }
            else if (lacking_ && whole) { way_ = Party; lacking_ = false; }
        }
        if (me < 0 || me == me_) return changed;
        const int before = me_; me_ = me;
        if (via_ >= 0) {                                   // on the way out of and back into the same character
            if (me == want_) { via_ = Unknown; moved_ = false; }
            asked_ = 0; age_ = 0; return changed;
        }
        // The old character is still becoming a companion. The party change is over by now. Left alone
        // after it, the game's AI walks the friend's character away.
        if (before >= 0 && events_ && way_ != Direct) { calmAt_ = now + (way_ == Party && moved_ ? 300 : 2000); calm_ = false; }
        if (before < 0) {                                  // first report of this session
            if (want_ < 0) aim(me);
            if (prefer_ >= 0 && in(prefer_)) aim(prefer_);
            else if (!host_ && me == Noctis) aim(in(Gladio) ? int(Gladio) : freeOne(now));
        } else if (me == want_) {
            say(now, "You are playing %s", name(me)); got_ = moved_ ? me : int(Unknown); age_ = 0; aim(me);
        } else if (want_ == before && got_ == before && age_ < 50) { // the game undid a change it had just made
            got_ = Unknown;
            if (++undone_ <= 2) { way_ = other(); aim(before); }
            else { undone_ = 0; say(now, "FFXV put you back as %s. Try again outside the outpost", name(me)); aim(me); rest_ = now + 30000; }
        } else if (want_ == before) {                      // changed in the game's own menu
            if (taken(me, now)) { aim(before); say(now, "Your friend is playing %s", name(me)); } else aim(me);
        }
        if (before != me) previous_ = before;
        return changed;
    }
    // Who the friend plays and wants. heard: the friend's version reports it.
    // Returns true when the friend changed character.
    bool peer(bool linked, bool heard, int plays, int wants, int64_t now) {
        Guard g(lock_);
        if (linked && !linked_) linkedAt_ = now;
        linked_ = linked; met_ |= linked;
        const int before = stand();
        if (heard && plays >= 0) { heard_ = true; friend_ = plays; friendWant_ = wants >= 0 ? wants : plays; }
        settle(now);
        return stand() != before;
    }
    // The command to send now, or 0. Call sent() once the script has it.
    float command(int64_t now) const {
        Guard g(lock_);
        if (!modded_ || me_ < 0 || battle_) return 0;
        const int s = stand();
        if (s != lane_ && s != me_ && in(s) && (!laneAt_ || now - laneAt_ >= 500)) return Lane + float(s);
        if (want_ != me_ && in(want_) && calm_ && (!asked_ || now - asked_ >= patience())) return (way_ == Switch ? Event : way_ == Full ? Both : way_ == Party ? Group : way_ == Direct ? Force : Ask) + float(want_);
        if (via_ >= 0 && me_ == want_ && (!asked_ || now - asked_ >= patience())) return Force + float(via_);
        return 0;
    }
    // Takes the same character again directly, through someone else for a moment. A direct change made
    // outside an outpost works there. One made inside stops answering outside. False if not possible now, or if the mod did not put him there.
    bool refresh(int64_t now) {
        Guard g(lock_);
        if (!modded_ || way_ != Direct || got_ != me_ || battle_ || me_ < 0 || me_ != want_ || via_ >= 0 || now < again_) return false;
        for (int c = 0; c < 4; c++) if (in(c) && c != me_ && (via_ < 0 || c != lane_)) { via_ = c; if (c != lane_) break; }
        if (via_ < 0) return false;
        again_ = now + 20000; asked_ = 0; tries_ = 0; moved_ = false; return true;
    }
    // The game loaded the world again, which gives the player Noctis. Take the wanted character once more.
    void again(int c, int64_t now) { Guard g(lock_); if (in(c) && c != me_ && !taken(c, now)) { undone_ = 0; via_ = Unknown; aim(c); } }
    bool refreshing() const { Guard g(lock_); return via_ >= 0; }
    void sent(float y, int64_t now) {
        Guard g(lock_);
        if (y >= Lane && y < Event) { laneAt_ = now; return; }
        asked_ = now; tries_++; moved_ = true;
    }
    // Gives up on, or changes the way of, a request the game did not carry out.
    void check(int64_t now) {
        Guard g(lock_);
        if (via_ >= 0 && want_ == me_ && asked_ && now - asked_ >= 3000) { via_ = Unknown; asked_ = 0; return; } // the first half never happened
        if (want_ == me_ || !asked_ || now - asked_ < patience() || !moved_) return;
        moved_ = false; if (via_ < 0) way_ = other(); asked_ = 0; // try the other way at once
        if (tries_ < Tries) return;
        via_ = Unknown;
        say(now, "The game did not switch to %s. Try again in a moment", name(want_));
        aim(me_); rest_ = now + 10000;
    }
    void pick(int c, int64_t now) { Guard g(lock_); const char* who; if (!refusal(c, now, who)) { undone_ = 0; via_ = Unknown; aim(c); } }
    bool can(int c, char* why, int size, int64_t now) const {
        Guard g(lock_); const char* who; const char* no = refusal(c, now, who);
        if (why && size > 0) { if (no) snprintf(why, size_t(size), no, who); else why[0] = 0; }
        return !no;
    }
    // False while the companion must not be moved: it is not the friend's character yet, or a change is under way.
    bool steady() const { Guard g(lock_); return !modded_ || (calm_ && via_ < 0 && me_ >= 0 && want_ == me_ && lane_ == stand() && lane_ != me_); }
    bool modded() const { Guard g(lock_); return modded_; }
    const char* way() const { Guard g(lock_); return way_ == Switch ? "game switch" : way_ == Full ? "full change" : way_ == Party ? "party change" : way_ == Direct ? "direct change" : "game request"; }
    int me() const { Guard g(lock_); return me_; }
    static int wayNamed(const char* s) { const char* n[] = {"switch", "request", "direct", "full", "party"}; for (int i = 0; i < 5; i++) if (!_stricmp(s, n[i])) return i; return -1; }
    int want() const { Guard g(lock_); return want_; }
    int lane() const { Guard g(lock_); return lane_; }
    int standIn() const { Guard g(lock_); return stand(); }
    // Who the friend plays, for the menu. Kept while the signal is gone, because they still play him.
    int theirs() const { Guard g(lock_); return !active_ || !met_ ? int(Unknown) : stand(); }
    // Why the companion waits, or the latest news, for the status panel.
    bool explain(char* out, int size, int64_t now) const {
        Guard g(lock_);
        if (!modded_) return false;
        const int s = stand();
        if (me_ >= 0 && want_ != me_) snprintf(out, size_t(size), battle_ ? "Switching to %s after the battle" : "Switching to %s", name(want_));
        else if (linked_ && s == me_) snprintf(out, size_t(size), "You both have %s. One of you must switch", name(me_));
        else if (linked_ && !in(s)) snprintf(out, size_t(size), "%s is not in your party on this save", name(s));
        else if (noteAt_ && now - noteAt_ < 5000) snprintf(out, size_t(size), "%s", note_);
        else return false;
        return true;
    }
};
inline Roster roster;

// Lobby and network order: Noctis, Gladiolus, Ignis, Prompto. The game has the last two the other way round.
inline int character(int c) { return c == 2 ? 3 : c == 3 ? 2 : c; }
inline bool canPick(int c, char* why, int size) { return roster.can(character(c), why, size, int64_t(GetTickCount64())); }
inline void pickCharacter(int c) { roster.pick(character(c), int64_t(GetTickCount64())); }
inline int myCharacter() { return character(roster.me()); }
inline int friendCharacter() { return character(roster.theirs()); }
} // namespace lt
