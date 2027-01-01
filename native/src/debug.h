// The co-op menu's debug page: makes enemies, beats or removes them, and ends a battle.
// The window thread asks, the bridge thread does it. Included by bridge.h after world.h.
#pragma once
#include <atomic>

namespace lt {
// Numbers from src/enemies.csv. `away`: how far from the player it is made, more for the big ones.
// tried: 0 never, 1 works in the real game, 2 works and is far too strong for a new party.
struct DebugKind { const char* name; float character, away; int tried = 0; };
constexpr DebugKind debugKinds[] = {
    {"Sabertusk", 50925, 8, 1}, {"Small Garula", 50474, 8, 1}, {"Garula", 45865, 10}, {"Magitek Swordsman", 149417, 8, 1}, {"Rifle trooper", 255796, 10}, {"Magitek armour", 153144, 15},
    {"Anak Stag", 130655, 10, 2}, {"Dualhorn", 50602, 14}, {"Mesmenir", 60512, 10}, {"Killer bee", 62779, 8}, {"Cockatrice", 154884, 10}, {"Sahagin", 62777, 10}, {"Gigantoad", 154883, 10},
    {"Griffon", 62781, 16}, {"Malboro", 85351, 16}, {"Behemoth", 59967, 18, 2}, {"Gigantuar", 316266, 12, 2}, {"Goblin", 45965, 8, 1}, {"Hobgoblin", 152689, 8}, {"Imp", 152690, 8}, {"Skeleton", 101126, 8},
    {"Flan", 153233, 8, 2}, {"Reaper", 99445, 9}, {"Necromancer", 99227, 9}, {"Arachne", 310898, 12}, {"Iron Giant", 62789, 14, 2}};
constexpr int DebugKinds = int(sizeof debugKinds / sizeof *debugKinds);
inline const char* debugName(float character) { for (const DebugKind& k : debugKinds) if (k.character == character) return k.name; return nullptr; }

enum class DebugDo { None, Spawn, Beat, Clear, Calm };
struct DebugFoe { float character, health, most, away; };
struct DebugView { bool ready, paused, battle; int count; DebugFoe foe[Places]; char note[96]; };

class Debug {
    SRWLOCK lock_ = SRWLOCK_INIT; DebugView view_{}; int64_t seen_ = 0;
    std::atomic<int> want_{0}, kind_{0}, queue_{0};
    int place_ = -1, making_ = 0, turn_ = 0; int64_t madeAt_ = 0, until_ = 0, gaveAt_ = 0; bool remove_ = false;
    void note(const char* f, const char* a = "") { char b[96]; snprintf(b, sizeof b, f, a); log("Debug: %s", b); AcquireSRWLockExclusive(&lock_); std::memcpy(view_.note, b, sizeof b); ReleaseSRWLockExclusive(&lock_); }
public:
    bool quiet = false; int calm = 0; int64_t calmAt = 0; // quiet: no new battle area until the next enemy. calm: orders left to end the battle
    void reset() { AcquireSRWLockExclusive(&lock_); view_ = DebugView{}; seen_ = 0; ReleaseSRWLockExclusive(&lock_); want_ = queue_ = 0; place_ = -1; turn_ = 0; until_ = gaveAt_ = 0; quiet = false; calm = 0; }
    // From the window thread.
    void ask(DebugDo d, int kind) { if (d == DebugDo::Spawn) { if (queue_ && kind != kind_) return; kind_ = kind; if (queue_ < Places) queue_++; } else { queue_ = 0; want_ = int(d); } }
    DebugView get(int64_t t) { AcquireSRWLockShared(&lock_); DebugView v = view_; v.ready = seen_ && t - seen_ < 1500; v.paused = seen_ && !v.ready; ReleaseSRWLockShared(&lock_); return v; }
    void refuse(const char* why) { if (want_.exchange(0) | queue_.exchange(0)) note("%s", why); }
    // One script update. Fills in orders for the places, and returns true when an enemy has to be made.
    bool tick(const HerdView v[], const Pose& me, int answer, int64_t t, HerdOrder out[], HerdMake& m) {
        DebugView now{}; now.battle = me.battle;
        for (int k = 0; k < Places; k++) if (v[k].there()) now.foe[now.count++] = {v[k].character, v[k].health, v[k].most, std::hypot(v[k].spot[0] - me.a[0], v[k].spot[2] - me.a[2])};
        AcquireSRWLockExclusive(&lock_); std::memcpy(now.note, view_.note, sizeof now.note); view_ = now; seen_ = t; ReleaseSRWLockExclusive(&lock_);
        switch (DebugDo(want_.exchange(0))) {
        case DebugDo::Beat: remove_ = false; until_ = t + 3000; gaveAt_ = 0; note("Beating every enemy the game lists"); break;
        case DebugDo::Clear: remove_ = true; until_ = t + 3000; gaveAt_ = 0; calm = 6; calmAt = t + 1000; note("Removing every enemy the game lists"); break;
        case DebugDo::Calm: quiet = true; calm = 6; calmAt = 0; note(me.battle ? "Ending the battle" : "There is no battle"); break;
        default: break;
        }
        if (until_ && t >= until_) until_ = 0;
        if (until_ && t - gaveAt_ >= 700) {  // again for any that missed its update
            gaveAt_ = t;
            for (int k = 0; k < Places; k++) if (v[k].there() && (remove_ || v[k].health > 0)) { out[k] = HerdOrder{}; if (remove_) out[k].remove = true; else out[k].total = v[k].taken + v[k].most * 2; }
        }
        if (place_ >= 0) {
            const DebugKind& k = debugKinds[making_];
            if (v[place_].there()) { note("Made: %s", k.name); place_ = -1; }
            else if ((answer == 3 && t - madeAt_ > 300) || t - madeAt_ > 12000) { note("The game could not make: %s", k.name); place_ = -1; }
            return false;
        }
        if (!queue_ || until_ || answer == 1) return false;
        int place = -1; for (int k = 0; k < Places; k++) if (!v[k].there()) place = k;
        if (place < 0) { queue_ = 0; note("All places are taken. Beat or remove some enemies first"); return false; }
        making_ = kind_; const DebugKind& k = debugKinds[making_];
        const float yaw = (me.a[4] + float(turn_ % 5 - 2) * 25) * 0.0174532925f; // in front of the player, side by side
        m = HerdMake{true, k.character, {me.a[0] + k.away * std::sin(yaw), me.a[1], me.a[2] + k.away * std::cos(yaw)}, place};
        return true;
    }
    void made(const HerdMake& m, int64_t t) { place_ = m.place; madeAt_ = t; queue_--; turn_++; quiet = false; note("Making: %s", debugKinds[making_].name); }
};
inline Debug debug;
} // namespace lt
