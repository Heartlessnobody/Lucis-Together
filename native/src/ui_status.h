// What the lobby and the in-game panel say. Plain data and text, no windows, so
// tests/rules.cpp can check every sentence and angle.
#pragma once
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace lt {
inline volatile bool stickHeld, heldKey; // the left stick is pushed; HeldKey=1 in the settings
enum class State { Off, Searching, NoScript, Stopped, EndBattle, Switching, Waiting, Lost, Checking,
                   Apart, CatchingUp, Blocked, MyBattle, FriendBattle, FriendAway, Holding, Linked, Fight, Left, Title, Travelling, Count };
enum class Tone { Calm, Good, Busy, Problem };

struct View {
    State state = State::Off;
    bool join = false, gladio = false; // gladio: the script has made the switch and cannot go back until a restart
    bool fighting = false;             // the shared enemy stands in both games. note has the score
    bool live = false;                 // packets are arriving, so the numbers below are fresh
    bool placed = true;                // the friend has sent a real position
    float metres = 0, climb = 0;       // ground distance and height to the friend. One game unit is one metre: gravity is 9.8
    float bearing = 0;                 // degrees clockwise from the way this player's character faces
    int ack = -1, friendCharacter = -1;
    bool canGo = false;                // this player can be taken to the friend now
    bool moved = false;                // this player was taken to the friend, so the game does not save
    bool fresh = false;                // joined, and a first look has shown that no save is loaded
    char friendName[48] = "";
    char note[96] = "";                // news about who plays whom. Shown in place of the advice
};

// Opens the co-op menu. FFXV uses F5 to F8 to switch characters. LucisTogether.ini can name another: Key=F1 to F12.
inline int menuKey = 10;
inline const char* menuKeyName() { static const char* n[] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"}; return n[menuKey - 1]; }

inline const char* characterName(int c) {
    static const char* const names[] = {"Noctis", "Gladiolus", "Ignis", "Prompto"};
    return c >= 0 && c < 4 ? names[c] : "";
}

// Clockwise from the facing direction. The game's axes are right-handed with y up:
// at yaw -72.6 a companion at +0.5,+1.9 stood to Noctis's left in the live pictures.
inline float bearingTo(float dx, float dz, float yaw) {
    const float a = yaw * 0.01745329252f, ahead = dx * std::sin(a) + dz * std::cos(a), right = dz * std::sin(a) - dx * std::cos(a);
    return ahead == 0 && right == 0 ? 0 : std::atan2(right, ahead) * 57.29577951f;
}

inline const char* friendLabel(const View& v) { return v.friendName[0] ? v.friendName : "Your friend"; }

inline void distanceText(const View& v, char* out, size_t size) {
    if (!v.live || !v.placed) { out[0] = 0; return; }
    int n = v.metres < 1000 ? snprintf(out, size, "%.0f m", double(v.metres)) : snprintf(out, size, "%.1f km", double(v.metres) / 1000);
    if (std::fabs(v.climb) >= 3 && n > 0 && size_t(n) < size)
        snprintf(out + n, size - size_t(n), v.climb > 0 ? ", %.0f m above you" : ", %.0f m below you", double(std::fabs(v.climb)));
}

inline Tone tone(State s) {
    switch (s) {
    case State::Linked: case State::Title: case State::Fight: return Tone::Good;
    case State::NoScript: case State::Lost: return Tone::Problem;
    case State::Travelling: case State::Holding: case State::Blocked: case State::Searching: case State::Stopped: case State::Switching: case State::EndBattle: return Tone::Busy;
    default: return Tone::Calm;
    }
}

inline void headline(const View& v, char* out, size_t size) {
    const char* who = friendLabel(v);
    switch (v.state) {
    case State::Searching: snprintf(out, size, "Looking for your save"); break;
    case State::NoScript: snprintf(out, size, "Can't find the mod in this save"); break;
    case State::Stopped: snprintf(out, size, "Waiting for the game"); break;
    case State::EndBattle: snprintf(out, size, "Finish this battle to join"); break;
    case State::Switching: snprintf(out, size, v.note[0] ? "Changing character" : "Becoming Gladiolus"); break;
    case State::Waiting: snprintf(out, size, v.join ? "Contacting the host" : "Waiting for your friend"); break;
    case State::Lost: snprintf(out, size, "Lost contact with %s", v.friendName[0] ? who : "your friend"); break;
    case State::Left: snprintf(out, size, "%s left", who); break;
    case State::Checking: snprintf(out, size, "%s is here", who); break;
    case State::Apart: snprintf(out, size, "Exploring apart"); break;
    case State::CatchingUp: snprintf(out, size, "Catching up with %s", v.friendName[0] ? who : "your friend"); break;
    case State::Blocked: snprintf(out, size, "Can't reach %s yet", v.friendName[0] ? who : "your friend"); break;
    case State::MyBattle: snprintf(out, size, "You are in battle"); break;
    case State::FriendBattle: snprintf(out, size, "%s is in battle", who); break;
    case State::FriendAway: snprintf(out, size, "%s is in a menu", who); break;
    case State::Holding: snprintf(out, size, "Weak connection"); break;
    case State::Title: snprintf(out, size, v.join ? "%s is ready for you" : "%s is waiting for you", who); break;
    case State::Travelling: snprintf(out, size, "Going to %s", v.friendName[0] ? who : "your friend"); break;
    case State::Linked: snprintf(out, size, "Together with %s", v.friendName[0] ? who : "your friend"); break;
    case State::Fight: snprintf(out, size, v.fighting ? "Fighting together" : "Shared fight"); break;
    default: snprintf(out, size, "Play together");
    }
}

// waited: seconds in this state.
inline const char* advice(const View& v, int waited) {
    if (v.note[0]) return v.note;
    switch (v.state) {
    case State::Searching: return "Load a save with Noctis and Gladiolus in the party.";
    case State::NoScript: return "Turn on Lucis Together in Flagrum, then load a save with Gladiolus.";
    case State::Stopped: return "The game is loading or paused. This continues by itself.";
    case State::EndBattle: return "You switch to Gladiolus as soon as the battle is over.";
    case State::Switching: return "This takes a few seconds.";
    case State::Waiting:
        if (v.join) return waited < 20 ? "Your friend needs to have their session open." :
            "No answer. Ask the host to allow FFXV in Windows Firewall and check that you share a network.";
        return waited < 60 ? "Send them the invite. They copy it and choose Join." :
            "Still nobody. Allow FFXV in Windows Firewall and check that you share a network.";
    case State::Lost: return waited < 20 ? "Trying again by itself. You can keep playing." : "Still trying. Check that your friend's game and network are running.";
    case State::Left: return v.join ? "To play again, leave this session and join with a new invite." : "They can join again with the same invite.";
    case State::Checking: return "Lining up your characters.";
    case State::Apart: return v.canGo ? "Choose Go to your friend in the co-op menu, or meet on the way." : v.metres > 3000 ? "Very far apart. Check that you both loaded a save in the same place." : "Your companion rejoins your friend when you meet.";
    case State::CatchingUp: return "Your companion is on the way to your friend.";
    case State::Blocked: return "Something is in the way. Trying again soon.";
    case State::MyBattle: case State::FriendBattle: return "Moving together continues after the fight.";
    case State::FriendAway: return "Or their game is loading. You stay connected.";
    case State::Holding: return "Your companion waits until the connection is steady.";
    case State::Title:
        if (waited >= 90) return "Save loaded, but nothing happens? Turn on Lucis Together in Flagrum and restart FFXV.";
        return v.join ? "Load any save made in the open world. You are then taken to your friend." : "Load the save that you want to play together.";
    case State::Travelling: return "The land around your friend is loading. This can take a minute.";
    case State::Fight: return "You share one enemy. Hits from both of you count.";
    case State::Linked: return "You see each other move. Have fun out there.";
    default: return "One of you hosts and the other joins with an invite.";
    }
}

// Zero to four bars. The figure is the age of an answer, which includes about 200 ms of script updates.
inline int signalBars(const View& v) { return !v.live || v.ack < 0 ? 0 : v.ack <= 330 ? 4 : v.ack <= 450 ? 3 : v.ack <= 700 ? 2 : 1; }

// Names come from the other player. Keep valid UTF-8 and drop anything that could break the layout.
inline void cleanName(const char* in, size_t length, char out[48]) {
    wchar_t w[48], kept[17]; out[0] = 0; size_t n = 0;
    length = strnlen(in, length < 47 ? length : 47);
    const int count = length ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in, int(length), w, 47) : 0;
    for (int i = 0; i < count && n < 16; i++) {
        const wchar_t c = w[i]; const bool high = c >= 0xD800 && c < 0xDC00;
        if (c < 32 || (c >= 0x7F && c < 0xA0) || (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF) continue;
        if (c == L' ' && !n) continue;
        if (high) { if (n == 15 || i + 1 >= count) break; kept[n++] = c; kept[n++] = w[++i]; continue; }
        kept[n++] = c;
    }
    while (n && kept[n - 1] == L' ') n--;
    const int bytes = n ? WideCharToMultiByte(CP_UTF8, 0, kept, int(n), out, 47, nullptr, nullptr) : 0;
    out[bytes > 0 ? bytes : 0] = 0;
}

struct Status { // written by the bridge thread, read by the window thread
    SRWLOCK lock = SRWLOCK_INIT; View view;
    void set(const View& v) { AcquireSRWLockExclusive(&lock); view = v; ReleaseSRWLockExclusive(&lock); }
    View get() { AcquireSRWLockShared(&lock); const View v = view; ReleaseSRWLockShared(&lock); return v; }
};
inline Status status;
} // namespace lt
