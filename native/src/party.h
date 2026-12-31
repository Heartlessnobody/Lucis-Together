// Keeps both players' characters in the party where the story takes them out.
// The script sets the party with the game's own action, see src/Graph.ps1. This decides when:
// never in a battle, only once someone has been missing for a while, and not for ever if the
// game keeps taking them out again. The story's own party is put back when the session ends.
// Off unless KeepParty=1 is in the ini. It has not been proven in the real game.
// Time is passed in so tests can replay it exactly.
#pragma once
#include "roster.h"
#include <cstdint>
#include <cstdio>

namespace lt {
void log(const char* format, ...);
class Party {
public:
    static constexpr float Set = 999940;                   // plus one bit per member, in the game's order. Noctis is always in
    static bool command(float y) { return y > Set && y < Set + 16; }
    static bool allowed(unsigned party) { return party < 16 && (party & 1); }
    struct Seen { unsigned party; int me; bool battle, able, together; }; // together: a friend is connected and nothing else is under way
private:
    static constexpr int64_t Missing = 5000, Patience = 12000, Lasting = 30000;
    static constexpr int Tries = 3;
    int first_ = Roster::Noctis, second_ = Roster::Gladio, tries_{}, back_ = Roster::Unknown;
    unsigned story_{}, asked_{}, kept_{}; bool changed_{}, stopped_{}, ending_{}; // while changed_: story_ is the party as the story left it, kept_ the one it should have now
    int64_t since_{}, sentAt_{}, doneAt_{}, noteAt_{}; char note_[96]{};
    static const char* missing(unsigned have, unsigned need) { for (int c = 0; c < 4; c++) if ((need & ~have) >> c & 1) return Roster::name(c); return "nobody"; }
    void say(int64_t t, const char* format, const char* who) { snprintf(note_, sizeof note_, format, who); noteAt_ = t; }
    unsigned need() const { return 1u | 1u << first_ | 1u << second_; }
public:
    // Who the two players are. Unknown, or both the same, keeps the last answer.
    void players(int mine, int theirs) { if (mine >= 0 && theirs >= 0 && mine != theirs) { first_ = mine; second_ = theirs; } }
    // The script was found again. After a loading screen the game has set the party itself.
    void found(unsigned party) {
        if (changed_ && (party == kept_ || (sentAt_ && party == asked_))) { tries_ = 0; return; } // only a menu, or the change outlived the load
        *this = Party(first_, second_, ending_);
    }
    Party() = default;
    Party(int first, int second, bool ending) : first_(first), second_(second), ending_(ending) {}
    // Once per script update. The command to send now, or 0.
    float tick(const Seen& s, int64_t t) {
        if (changed_ && !sentAt_ && s.party != kept_) changed_ = false; // the story has set the party since. That is what counts now
        if (!s.able || s.battle || s.me < 0) { since_ = 0; return 0; }
        if (sentAt_) {                                     // a change is under way
            const bool back = ending_ && asked_ == story_;
            if (s.party == asked_) {
                log("PARTY: %s after %.1f s, party %u", back ? "put back" : "changed", double(t - sentAt_) / 1000, s.party);
                sentAt_ = 0; doneAt_ = t; since_ = 0; kept_ = s.party;
                if (back) changed_ = false;
                if (ending_) return 0;
                back_ = second_; say(t, "%s is back in the party", Roster::name(second_));
            } else if (t - sentAt_ < (ending_ && !back ? 1500 : Patience)) return 0; // the session waits only a few seconds
            else { log("PARTY: asked for %u, the game still has %u", asked_, s.party); sentAt_ = 0; if (back || kept_ == story_) changed_ = false; }
            return 0;
        }
        if (ending_) return restore(s);
        if (!s.together || stopped_) { since_ = 0; return 0; }
        const unsigned want = s.party | need();
        if (want == s.party) { since_ = 0; if (doneAt_ && t - doneAt_ > Lasting) tries_ = 0; return 0; }
        if (!since_) { since_ = t; return 0; }
        if (t - since_ < Missing) return 0;
        if (tries_ >= Tries) {
            stopped_ = true; log("PARTY: the story does not let %s in here", missing(s.party, want)); say(t, "The story keeps %s out here", missing(s.party, want)); return 0;
        }
        if (!changed_) { changed_ = true; story_ = s.party | 1; kept_ = s.party; }
        asked_ = want; say(t, "Bringing %s back into the party", missing(s.party, want));
        return Set + float(want);
    }
    void sent(float y, int64_t t) { sentAt_ = t; tries_++; log("PARTY: asked for party %d, the story has %u", int(y - Set), story_); }
    bool pending() const { return changed_; }
    // The session ends. True while there is still something to put back.
    bool finish() { if (changed_) ending_ = true; return changed_; }
    // The character that came back, once, so that the player who had him takes him again.
    int returned() { const int c = back_; back_ = Roster::Unknown; return c; }
    const char* note(int64_t t) const { return noteAt_ && t - noteAt_ < 5000 ? note_ : nullptr; }
private:
    float restore(const Seen& s) {
        if (!changed_) return 0;
        // The story's party without the character this player controls now would leave nobody to play.
        if (s.party == story_ || !(story_ >> s.me & 1)) { log("PARTY: left as it is, party %u", s.party); changed_ = false; return 0; }
        asked_ = story_; return Set + float(story_);
    }
};
} // namespace lt
