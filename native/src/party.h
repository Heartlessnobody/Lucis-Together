// Keeps both players' characters in the party where the story takes them out.
// The script sets the party with the game's own action, see src/Graph.ps1. This decides when:
// never in a battle, only once someone has been missing for a while, and not for ever if the
// game keeps taking them out again. The story's own party is put back when the session ends.
// Being in the party and standing in the world are two things. In a live test the game's list
// changed at once, while everyone stayed where he was: the story's scripts take the bodies away
// themselves. So somebody is back only when both are true, and someone who was brought in where
// the story had no body for him is taken away again at the end. Chapter 13 does neither: it ties them to
// a spot, so somebody who stood here outside the party is untied after he is back in it.
// Off unless KeepParty=1 is in the ini. It has not been proven in the real game.
// Time is passed in so tests can replay it exactly.
#pragma once
#include "roster.h"
#include "travel.h"
#include <cstdint>
#include <cstdio>

namespace lt {
void log(const char* format, ...);
class Party {
public:
    // Set: plus one bit per member, in the game's order. Noctis is always in, and without his bit it is the
    // game's other way to do the same. Leave: plus one character, whose body goes if he is not in the party.
    static constexpr float Set = 999940, Leave = 999956;
    // Free: plus one character, whom the story has tied to a spot. Unties him and places him beside this player.
    // Park: chapter 13's own script ties everybody again. ParkOne: only Prompto. Tie: Gladiolus, for tests.
    static constexpr float Free = 999933, Park = 999937, ParkOne = 999938, Tie = 999939;
    static bool command(float y) { return (y > Free && y < Set) || (y >= Set && y < Set + 16) || (y > Leave && y < Leave + 4); }
    static bool allowed(unsigned party) { return party < 16 && (party & 1); }
    struct Seen { unsigned list, here; int me; bool battle, able, together; }; // list: the game's party, 0 while unknown. here: who stands in the world. together: a friend is connected and nothing else is under way
private:
    static constexpr int64_t Missing = 5000, Patience = 12000, Lasting = 30000;
    static constexpr int Tries = 3;
    int first_ = Roster::Noctis, second_ = Roster::Gladio, tries_{}, back_ = Roster::Unknown;
    unsigned story_{}, asked_{}, kept_{}, added_{}, gone_{}, tied_{}, free_{}, freed_{}; float park_{}; bool changed_{}, stopped_{}, ending_{}, look_{}; // while changed_: story_ is the party as the story left it, kept_ the one it should have now, added_ who had no body before. gone_: whose body still has to go. tied_: who stood here without being in the party, so perhaps tied. free_: who still has to be untied. freed_: who was. park_: the command that ties them again
    int64_t since_{}, sentAt_{}, doneAt_{}, noteAt_{}, backAt_{}; char note_[96]{};
    static const char* missing(unsigned have, unsigned need) { for (int c = 0; c < 4; c++) if ((need & ~have) >> c & 1) return Roster::name(c); return "nobody"; }
    void say(int64_t t, const char* format, const char* who) { snprintf(note_, sizeof note_, format, who); noteAt_ = t; }
    unsigned need() const { return 1u | 1u << first_ | 1u << second_; }
public:
    // Who the two players are. Unknown, or both the same, keeps the last answer.
    void players(int mine, int theirs) { if (mine >= 0 && theirs >= 0 && mine != theirs) { first_ = mine; second_ = theirs; } }
    // The script was found again. After a loading screen the game has set the party itself.
    void found() { look_ = true; }
    Party() = default;
    Party(int first, int second, bool ending) : first_(first), second_(second), ending_(ending) {}
    // Once per script update. The command to send now, or 0.
    float tick(const Seen& s, int64_t t) {
        if (!s.list) return 0;                             // the script has not said yet
        if (look_) {
            look_ = false;
            if (changed_ && (s.list == kept_ || (sentAt_ && s.list == asked_))) tries_ = 0; // only a menu, or the change outlived the load
            else *this = Party(first_, second_, ending_);
        }
        if (changed_ && !sentAt_ && s.list != kept_) changed_ = false; // the story has set the party since. That is what counts now
        gone_ &= s.here & ~s.list; if (s.me >= 0) gone_ &= ~(1u << s.me);
        free_ &= s.list & s.here; if (ending_ || s.me < 0) free_ = 0; else free_ &= ~(1u << s.me);
        if (!s.able || s.battle || s.me < 0) { since_ = 0; return 0; }
        if (sentAt_) {                                     // a change is under way
            const bool back = ending_ && asked_ == story_;
            if (s.list == asked_ && (back || !(asked_ & ~s.here))) {
                log("PARTY: %s after %.1f s, party %u, standing here %u", back ? "put back" : "changed", double(t - sentAt_) / 1000, s.list, s.here);
                sentAt_ = 0; doneAt_ = t; since_ = 0; kept_ = s.list;
                if (back) { changed_ = false; gone_ = added_ & s.here & ~s.list & ~(1u << s.me); if (freed_ & ~s.list & ~(1u << s.me)) park_ = s.list == 1 ? Park : s.list == 11 ? ParkOne : 0; freed_ = 0; }
                if (ending_) return 0;
                free_ = tied_ & s.list & ~(1u << s.me); back_ = second_; backAt_ = t; say(t, "%s is back in the party", Roster::name(second_));
            } else if (t - sentAt_ < (ending_ && !back ? 1500 : Patience)) return 0; // the session waits only a few seconds
            else { log("PARTY: asked for %u, the game has %u, standing here %u", asked_, s.list, s.here); sentAt_ = 0; if (s.list == asked_) kept_ = s.list; if (back || kept_ == story_) changed_ = false; }
            return 0;
        }
        for (int c = 1; c < 4; c++) if (free_ >> c & 1) return Free + float(c);
        for (int c = 1; c < 4; c++) if (gone_ >> c & 1) return Leave + float(c);
        if (park_ != 0) return park_;
        if (ending_) return restore(s);
        if (!s.together || stopped_) { since_ = 0; return 0; }
        const unsigned want = s.list | need(), have = s.list & s.here;
        if (!(need() & ~have)) { since_ = 0; if (doneAt_ && t - doneAt_ > Lasting) tries_ = 0; return 0; }
        if (!since_) { since_ = t; return 0; }
        if (t - since_ < Missing) return 0;
        if (tries_ >= Tries) {
            stopped_ = true; log("PARTY: the story does not let %s in here", missing(have, need())); say(t, "The story keeps %s out here", missing(have, need())); return 0;
        }
        if (!changed_) { changed_ = true; story_ = s.list | 1; kept_ = s.list; added_ = freed_ = 0; }
        added_ |= need() & ~s.here; tied_ = need() & ~s.list & s.here;
        asked_ = want; say(t, "Bringing %s back into the party", missing(have, need()));
        return Set + float(want - (tries_ & 1)); // the second time the other way
    }
    void sent(float y, int64_t t) {
        if (y > Free && y < Park) { const int c = int(y - Free); free_ &= ~(1u << c); freed_ |= 1u << c; backAt_ = t; log("PARTY: %s is free to follow", Roster::name(c)); return; }
        if (y == Park || y == ParkOne) { park_ = 0; log("PARTY: the story may tie them again"); return; }
        if (y > Leave) { const int c = int(y - Leave); gone_ &= ~(1u << c); log("PARTY: %s leaves again", Roster::name(c)); return; }
        sentAt_ = t; tries_++; log("PARTY: asked for party %d%s, the story has %u", int(y - Set) | 1, int(y) & 1 ? "" : " the other way", story_);
    }
    bool stopped() const { return stopped_; }
    bool pending() const { return changed_ || gone_ || park_ != 0; }
    bool settling() const { return sentAt_ || back_ >= 0; } // nobody changes character until whoever comes back has been placed
    // The session ends. True while there is still something to put back.
    bool finish() { if (pending()) ending_ = true; return pending(); }
    // The character that came back, once, so that the player who had him takes him again. Not at once:
    // he appears far away, and the script needs up to three seconds to place him beside this player.
    int returned(int64_t t) { if (free_ || t - backAt_ < 3000) return Roster::Unknown; const int c = back_; back_ = Roster::Unknown; return c; }
    const char* note(int64_t t) const { return noteAt_ && t - noteAt_ < 5000 ? note_ : nullptr; }
private:
    float restore(const Seen& s) {
        if (!changed_) return 0;
        // The story's party without the character this player controls now would leave nobody to play.
        if (s.list == story_ || !(story_ >> s.me & 1)) { log("PARTY: left as it is, party %u", s.list); changed_ = false; return 0; }
        asked_ = story_; return Set + float(story_);
    }
};
// TestSolo=1, for tests with a save where nobody is missing: sends everybody but Noctis away before a
// session's own work starts, party and bodies, as the story does in a solo chapter. Autosaves are off
// from then on. The rest of the DLL is not told, so it has to cope as in a real solo chapter.
class SoloTest {
    enum { Off, Block, Empty, Bodies } stage_ = Off; int at_{}; unsigned left_{};
public:
    void begin() { stage_ = Block; at_ = 0; }
    bool pending() const { return stage_ != Off; }
    float tick(unsigned list, unsigned here, int me, bool battle, int seq) {
        if (!at_) at_ = seq;
        const int n = seq - at_;
        if (n > 300) { log("SOLO: FAILED, party %u, standing here %u", list, here); stage_ = Off; return 0; }
        if (battle || !list || me < 0 || (stage_ == Block && n < 30)) return 0; // let the save settle
        if (me != Roster::Noctis) { log("SOLO: FAILED, load the save as Noctis"); stage_ = Off; return 0; }
        if (stage_ == Block) return Travel::Guard;
        if (stage_ == Empty) return Party::Set + 1;
        if (list != 1) return 0;                           // a body only goes after its owner has left the party
        for (int c = 1; c < 4; c++) if (left_ >> c & 1) return Party::Leave + float(c);
        if (list == 1 && here == 1 && n >= 20) { log("SOLO: Noctis is alone now"); log("SHOT solo"); stage_ = Off; }
        return 0;
    }
    void sent(float y, int seq) {
        if (y == Travel::Guard) stage_ = Empty;
        else if (y > Party::Leave) left_ &= ~(1u << int(y - Party::Leave));
        else { stage_ = Bodies; left_ = 14; }
        at_ = seq;
    }
};
// Mode=party, one PC: can the script take members out and bring them back, also when their bodies are
// gone, as after a story script? Where the story has fewer, it brings everyone in, and then puts the
// story's party back. Autosaves are off meanwhile.
class PartyTest {
public:
    enum Kind { Set, Leave, Walk, Play, Tie, Free, None };
private:
    struct Step { Kind kind; unsigned who; };
    int step_ = -1, at_{}, passed_{}; unsigned was_{}, stood_{}, left_{}; bool other_{}, over_{};
    int steps() const { return was_ == 15 ? 15 : 5; }
    Step what() const {
        static constexpr Step whole[] = {{Set, 13}, {Tie, 2}, {Set, 15}, {Free, 2}, {Walk, 0}, {Set, 13}, {Leave, 2}, {Set, 15}, {Walk, 0}, {Set, 1}, {Leave, 14}, {Set, 3}, {Walk, 0}, {Play, 0}, {Set, 15}};
        const Step fewer[] = {{Set, 15}, {Walk, 0}, {Play, 0}, {Set, was_ | 1}, {Leave, 15 & ~was_ & ~stood_}};
        return was_ == 15 ? whole[step_] : fewer[step_];
    }
    void next(bool ok, int seq) { passed_ += ok; log("SHOT party-%d", step_ + 1); step_++; at_ = seq; other_ = false; enter(); }
    void enter() { left_ = step_ < steps() && what().who && what().kind != Set ? what().who : 0; ready_ = step_ < steps() && what().kind == Set; }
    bool ready_{};                                         // a party still has to be asked for
public:
    bool over() const { return over_; }
    void stop() { over_ = true; }
    // The command to send now goes into y. Walk or Play while Gladiolus has to walk or be played.
    // gap: how far away Gladiolus is.
    Kind tick(unsigned list, unsigned here, float gap, bool battle, int seq, float& y) {
        if (over_ || battle) return None;
        if (!at_) { at_ = seq; return None; }
        const int n = seq - at_;
        if (step_ < 0) {
            if (n < 30) return None;                      // let the save settle
            if (!list) { if (n > 100) { log("STOP: the game does not say who is in the party."); over_ = true; } return None; }
            was_ = list; stood_ = here; y = Travel::Guard; return None;
        }
        if (step_ >= steps()) { y = Travel::Allow; return None; }
        const Step s = what(); if (s.kind == Walk || s.kind == Play) return s.kind;
        if (left_ && s.kind != Leave) { y = s.kind == Tie ? Party::Tie : Party::Free + 1; return None; }
        for (int c = 1; c < 4; c++) if (left_ >> c & 1) { y = Party::Leave + float(c); return None; }
        if (ready_) { y = Party::Set + float(s.who - (other_ ? 1 : 0)); return None; }
        const bool ok = s.kind == Set ? list == s.who && (here & s.who) == s.who && (!(s.who & 2) || gap < 12) : s.kind == Leave ? !(here & s.who) : (here & s.who) == s.who && (s.kind == Tie || gap < 12);
        if (n < 40 || (!ok && n < 150)) return None;      // did it last? And let him appear for the picture
        if (!ok && s.kind == Set && !other_ && !(list == s.who && (here & s.who) == s.who)) { log("PARTY %d: party %u, standing here %u. Trying the other way", step_ + 1, list, here); other_ = ready_ = true; return None; }
        log("PARTY %d: wanted %s %u, party %u, standing here %u, Gladiolus %.1f away%s%s", step_ + 1, s.kind == Set ? "party" : s.kind == Leave ? "nobody of" : s.kind == Tie ? "tied" : "free", s.who, list, here, here & 2 ? gap : 0.f, other_ ? ", the other way" : "", ok ? ", ok" : ", FAILED");
        next(ok, seq); return None;
    }
    void did(bool ok, int seq) { next(ok, seq); }
    void sent(float y, int seq) {
        at_ = seq;
        if (y == Travel::Guard) { log("PARTY 0: party %u, standing here %u", was_, stood_); log("SHOT party-0"); step_ = 0; enter(); }
        else if (y == Travel::Allow) { log("PARTY DONE: %d of %d, %s", passed_, steps(), passed_ == steps() ? "PASS" : "NOT ALL"); over_ = true; }
        else if (y == Party::Tie || y == Party::Free + 1) left_ = 0;
        else if (y > Party::Leave) left_ &= ~(1u << int(y - Party::Leave));
        else ready_ = false;
    }
};
} // namespace lt
