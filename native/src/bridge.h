// In-process version of the 1.9.1 desktop bridge (src/Party.cs).
// It finds the mod graph's tagged vectors in this process, reads them once per
// graph tick and answers through the one-shot inbox. Nothing else is written.
#pragma once
#include "fight.h"
#include "clock.h"
#include "roster.h"
#include "leave.h"
#include "party.h"
#include "memory.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <utility>
#include <initializer_list>

namespace lt {
constexpr float TagReplica = 6317421, TagHost = 6517421, TagJoin = 6617421, TagEcho = 7423721,
                TagInbox = 7543381, TagRotation = 8439513, TagStatus = 6817421, TagFacing = 6917421, Idle = -4567123, Combat = 10000,
                TagFight = 7121521, TagEnemy = 7221637, TagSpot = 7321843, TagOrder = 7331957, TagTeam = 7441871, TagAim = 7551233, // src/Combat.ps1
                TagClock = 7823117, TagClockOrder = 7923119; // src/Clock.ps1
enum class Mode { Probe, Demo, Moves, Roam, Smooth, Debug, Clock, Fight, World, Swap, Leave, Go, Ground, Far, Party, Host, Join }; // from Fight on, characters can change
// The party loop: place, facing and order of each member k, plus 10 * k. Every one also takes the phase.
constexpr float TagPlace = 8011101, TagHeading = 8023101, TagTell = 8035101;
inline bool groupTag(float t) { return t >= TagPlace && t < TagTell + 40; }
inline float groupOf(float w) {
    for (float t : {TagPlace, TagHeading, TagTell}) for (int k = 0; k < 4; k++) if (w == t + 10 * k || w == t + 10 * k + 1) return t + 10 * k;
    return 0;
}
inline bool fightTag(float t) { return t == TagFight || t == TagEnemy || t == TagSpot || t == TagOrder || t == TagTeam || t == TagAim; }

inline bool clockTag(float t) { return t == TagClock || t == TagClockOrder; }

inline FILE* logFile;
inline void log(const char* format, ...) {
    if (!logFile) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(logFile, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, format); vfprintf(logFile, format, a); va_end(a);
    fputc('\n', logFile); fflush(logFile);
}

} // namespace lt
#include "roam.h"
#include "smooth.h"
#include "ground.h"
#include "far.h"
namespace lt {
struct Slot {
    uint8_t* at; float tag; Vec v; int phase, flips; bool battle;
    bool own() const { return tag == TagHost || tag == TagJoin; }
    bool decode() {
        float w = v.w;
        battle = own() && (w == tag + Combat || w == tag + Combat + 1);
        if (battle) w -= Combat;
        if (w != tag && w != tag + 1) return false;
        const float limit = tag == TagInbox || tag == TagEcho || groupTag(tag) ? 5000000.f : fightTag(tag) || clockTag(tag) || (tag >= 7611001 && tag < 7690000) ? 1e9f : tag == TagReplica || tag == TagStatus || own() ? 1000000.f : 3600.f; // the feature bits go past 3600
        if (!(std::fabs(v.x) < limit && std::fabs(v.y) < limit && std::fabs(v.z) < limit)) return false;
        const int next = int(w - tag);
        if (phase >= 0 && next != phase) flips++;
        phase = next;
        return true;
    }
    bool sample() { return lt_copy(&v, at, 16) && decode(); }
    bool idle() const { return v.x == 0 && v.y == Idle && v.z == 0; }
};

// Leaves an order in an empty inbox. The script empties it in the same update as it takes it.
inline bool put(Slot& s, int phase, float x, float y, float z) {
    alignas(16) Vec expected{0, Idle, 0, s.tag + float(phase)}, value{x, y, z, s.tag + float(phase)};
    if (!(reinterpret_cast<uintptr_t>(s.at) & 15)) return lt_swap(s.at, &expected, &value) == 1;
    return s.sample() && s.phase == phase && s.idle() && lt_store12(s.at, &value) == 1;
}
} // namespace lt
#include "herd.h"
#include "world.h"
#include "debug.h"
namespace lt {
class Bridge {
    // Kept in the image's data section: the scan covers private memory only, so
    // our own copies of tagged vectors can never be mistaken for the graph's.
    static constexpr int MaxSlots = 2048;
    static constexpr size_t Chunk = 256 * 1024;
    Slot slots_[MaxSlots]; int slotCount_;
    alignas(16) uint8_t buffer_[Chunk + 16];
    Slot pos_, rot_, own_, inbox_, echo_, state_, face_; bool modded_; // modded_: mod 2.0, which reports its state
    Mode mode_; Link* link_; Motion demo_; std::atomic<bool> stop_, done_; // done_: end the keeper
    SRWLOCK busy_ = SRWLOCK_INIT; // held by whoever uses the link: an update or the keeper
    float ownTag_ = TagHost;
    bool ready_, havePending_, canPlace_, canGo_, canSave_, scenes_, scene_, facing_, chain_, short_, events_, parties_, join_; int heldFor_; float held_[6], stood_[3]; float pending_[3];
    Roam roam_; GroundTest ground_; FarTest far_;
    int seq_, verified_, commands_, misses_, demoStart_;
    int64_t previous_, lastReport_; bool wasLinked_, wasBattle_;
    Pose last_; int64_t beatAt_, stalledAt_; bool placed_, wasAway_; // last_: what the friend was told last. placed_: the friend has sent a real position
    Travel travel_; std::atomic<bool> asked_, saving_; Where where_; int64_t openAt_; bool early_, fresh_; int goLeg_, goAt_; Party party_; bool canParty_; std::atomic<bool> ending_, after_; PartyTest test_; SoloTest solo_; int partyAt_, partyRuns_; unsigned list_, here_; int listAt_; // list_: the game's party, here_: who stands in the world. early_: joined before a save was loaded
    float anchor_[3], target_[3]; bool trace_; Smooth smooth_;
    int step_, stepAt_; float want_, topUp_; int topAt_, upAt_, downAt_; bool turnsOk_, jumpsOk_;
    int swapStep_, swapAt_, gone_, swaps_, pairs_, spots_, tried_, toward_; int swapShot_, taken_, goShown_; LeaveTest leave_; float away_[2];
    static int64_t now() { return int64_t(GetTickCount64()); }

    float tagOf(float w) const {
        for (float t : {TagReplica, TagEcho, TagInbox, TagRotation, TagStatus, TagFacing, TagFight, TagEnemy, TagSpot, TagOrder, TagTeam, TagAim, TagClock, TagClockOrder}) if (w == t || w == t + 1) return t;
        if (const float t = worldTag(w)) return t;
        if (w >= TagPlace && w < TagTell + 40) return groupOf(w);
        for (float t : {TagHost, TagJoin})
            if ((t == ownTag_ || mode_ == Mode::Join) && (w == t || w == t + 1 || w == t + Combat || w == t + Combat + 1)) return t;
        return 0;
    }
    void candidates(size_t bytes, uint8_t* source) {
        // Every tag sits in one narrow range of positive floats, whose bit
        // patterns order like integers. Reject four lanes at a time.
        const float low = TagReplica - 1, high = TagRotation + 2;
        int lo, hi; std::memcpy(&lo, &low, 4); std::memcpy(&hi, &high, 4);
        const __m128i l = _mm_set1_epi32(lo), h = _mm_set1_epi32(hi);
        for (size_t i = 0; i + 16 <= bytes; i += 16) {
            const __m128i v = _mm_load_si128(reinterpret_cast<__m128i*>(buffer_ + i));
            int mask = _mm_movemask_ps(_mm_castsi128_ps(_mm_and_si128(_mm_cmpgt_epi32(v, l), _mm_cmplt_epi32(v, h))));
            for (int lane = 0; mask; lane++, mask >>= 1) {
                const size_t w = i + size_t(lane) * 4;
                if (!(mask & 1) || w < 12 || slotCount_ >= MaxSlots) continue;
                Slot& s = slots_[slotCount_];
                std::memcpy(&s.v, buffer_ + w - 12, 16);
                s.tag = tagOf(s.v.w); s.at = source + w - 12; s.phase = -1; s.flips = 0;
                if (s.tag && s.decode()) slotCount_++;
            }
        }
    }
    bool scan() {
        slotCount_ = 0;
        const int64_t begin = now();
        halt_ = false;
        const uint64_t total = walkMemory(buffer_, Chunk, halt_, [this](uint8_t* from, size_t size) {
            if (stop_ || woke()) halt_ = true;
            const int before = slotCount_;
            candidates(size, from);
            // A vector on a chunk seam is seen twice. Keep one.
            if (before && slotCount_ > before && slots_[before].at == slots_[before - 1].at)
                std::memmove(&slots_[before], &slots_[before + 1], sizeof(Slot) * size_t(--slotCount_ - before));
        });
        std::memset(buffer_, 0, sizeof buffer_);
        int kinds[6]{};
        for (int i = 0; i < slotCount_; i++) {
            const Slot& s = slots_[i];
            if (fightTag(s.tag) || groupTag(s.tag) || clockTag(s.tag) || worldTag(s.tag)) continue;
            kinds[s.own() ? 0 : s.tag == TagReplica ? 1 : s.tag == TagRotation ? 2 : s.tag == TagEcho ? 3 : s.tag == TagInbox ? 4 : 5]++;
        }
        log("Scan %llu MB in %lld ms: own=%d replica=%d rotation=%d echo=%d inbox=%d status=%d", static_cast<unsigned long long>(total >> 20),
            static_cast<long long>(now() - begin), kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5]);
        return kinds[0] && kinds[1] && kinds[2] && kinds[3] && kinds[4];
    }
    const Slot* live(float tag, int phase, bool idle, int* count = nullptr) const {
        const Slot* found = nullptr; int n = 0;
        for (int i = 0; i < slotCount_; i++) {
            const Slot& s = slots_[i];
            if ((tag ? s.tag == tag : s.own()) && s.flips >= 3 && s.phase == phase && (!idle || s.idle())) { if (!found) found = &s; n++; }
        }
        if (count) *count = n;
        return found;
    }
    // Compiled templates carry the same tags but never change phase.
    bool confirm() {
        for (int i = 0; i < 200 && !stop_; i++) {
            Sleep(10); if (woke()) return false;
            int kept = 0;
            for (int j = 0; j < slotCount_; j++) if (slots_[j].sample()) { if (kept != j) slots_[kept] = slots_[j]; kept++; }
            slotCount_ = kept;
            for (int phase = 0; phase < 2; phase++) {
                int inboxes = 0;
                const Slot *p = live(TagReplica, phase, false), *r = live(TagRotation, phase, false), *o = live(0, phase, false),
                           *e = live(TagEcho, phase, true), *c = live(TagInbox, phase, true, &inboxes);
                if (!p || !r || !o || !e || !c || inboxes != 1) continue;
                // Mod 2.0 adds a sixth vector. If one is changing, wait until it is certain.
                const Slot* s = live(TagStatus, phase, false);
                bool coming = false;
                for (int j = 0; j < slotCount_; j++) coming |= slots_[j].tag == TagStatus && slots_[j].flips > 0;
                if (!s && coming) continue;
                const int features = s ? int(s->v.x) & ~(256 | 1024) : 0; // older scripts have none, and would walk to a place command
                const Slot* f = live(TagFacing, phase, false);
                if ((features & 8) && !f) continue;
                modded_ = s != nullptr; if (s) state_ = *s;
                facing_ = f && (features & 8); if (facing_) face_ = *f;
                pos_ = *p; rot_ = *r; own_ = *o; echo_ = *e; inbox_ = *c; ownTag_ = own_.tag;
                events_ = features & 32; parties_ = features & 128; canPlace_ = features & 1; canGo_ = features & 2048; canSave_ = features & 16384; canParty_ = features & 512; scenes_ = features & 8192; openAt_ = now(); where_ = Where::Unknown; demo_.canPlace = canPlace_; if (link_) link_->motion.canPlace = canPlace_;
                groups_ = features & 4096; holds_ = features & 32768; demo_.holds = holds_; if (link_) link_->motion.holds = holds_;
                log("Script features: %d", features);
                if (way == Roster::Party && !(features & 128)) { log("This mod has no party change. Using the usual ways"); way = -1; roster.only(-1); }
                return true;
            }
        }
        int alive[8]{}; // which values changed, to tell a stopped script from one that hides a value
        const float tags[8]{TagHost, TagReplica, TagRotation, TagFacing, TagEcho, TagInbox, TagStatus, TagFight};
        for (int j = 0; j < slotCount_; j++) for (int k = 0; k < 8; k++) alive[k] += slots_[j].flips >= 3 && (k ? slots_[j].tag == tags[k] : slots_[j].own());
        log("Not linked. Changing values: own=%d replica=%d rotation=%d facing=%d echo=%d inbox=%d status=%d fight=%d", alive[0], alive[1], alive[2], alive[3], alive[4], alive[5], alive[6], alive[7]);
        return false;
    }
    bool submit(int phase, const float d[3]) {
        const bool go = canGo_ && d[1] > Travel::Go && d[1] < Travel::GoEnd && Travel::onMap(d[0], d[2]);
        const bool put = canPlace_ && d[1] > PlaceLow && d[1] <= PlaceLow + 40000 && std::fabs(d[0]) < PlaceLow && std::fabs(d[2]) < PlaceLow;
        if (!put && !go && !(d[0] * d[0] + d[2] * d[2] <= 0.811f && std::fabs(d[1]) <= JoinRequest && d[1] != 0)) return false;
        alignas(16) Vec expected{0, Idle, 0, TagInbox + float(phase)}, value{d[0], d[1], d[2], TagInbox + float(phase)};
        if (!(reinterpret_cast<uintptr_t>(inbox_.at) & 15)) return lt_swap(inbox_.at, &expected, &value) == 1;
        // An unaligned slot cannot be swapped atomically. Check, then write xyz, as 1.9.1 did.
        return inbox_.sample() && inbox_.phase == phase && inbox_.idle() && lt_store12(inbox_.at, &value) == 1;
    }
    bool send(int phase, float x, float y, float z) {
        const float d[3]{x, y, z};
        havePending_ = submit(phase, d);
        if (havePending_) std::memcpy(pending_, d, 12); else ready_ = false;
        return havePending_;
    }
    bool echoed() const { return havePending_ && echo_.v.x == pending_[0] && echo_.v.y == pending_[1] && echo_.v.z == pending_[2]; }

    // ---- the party members nobody plays. The script runs them in a loop of its own, and the host's
    // game decides where they stand. The guest's copies follow by the same rules as the companion.
    Slot mate_[4], heading_[4], tell_[4]; bool groups_, haveGroup_; int groupPhase_, groupSeq_; int64_t groupAt_, groupSeen_, groupSaid_;
    Motion walk_[4]; bool led_[4]; struct Span { int64_t since, idle; } ledAt_[4]; float gave_[4][3]; bool given_[4]; float off_[4];
    void bindGroup() {
        const Slot* found[12]{};
        for (int i = 0; i < slotCount_; i++) {
            Slot& s = slots_[i];
            if (!groupTag(s.tag) || !s.sample() || s.flips < 3) continue;
            const int kind = s.tag >= TagTell ? 2 : s.tag >= TagHeading ? 1 : 0, n = kind * 4 + int(s.tag - (kind == 2 ? TagTell : kind == 1 ? TagHeading : TagPlace)) / 10;
            if (found[n]) return;   // never guess between two
            found[n] = &s;
        }
        for (const Slot* s : found) if (!s) return;
        for (int k = 0; k < 4; k++) { mate_[k] = *found[k]; heading_[k] = *found[4 + k]; tell_[k] = *found[8 + k]; }
        haveGroup_ = true; groupPhase_ = -1; groupSeen_ = now(); log("Party members ready");
    }
    void letGo(int k) { if (led_[k]) { walk_[k] = Motion{}; led_[k] = given_[k] = false; ledAt_[k] = {}; } }
    bool farFrom(const Pose& p) const { return std::hypot(p.a[0] - me_.a[0], p.a[2] - me_.a[2]) > 20; }
    // The script's hold on a companion's AI ends by itself: after 42 s, or 600 s in the newer script. Leaving out
    // one order renews it. In that moment the AI is free, and the game pulls a companion who is far from the
    // player and walking back to them, by 388 units on two PCs. One who stands still stays. So renew while he
    // stands, and stop a far one first. Counted in time: 380 updates took 44 s on the slower PC, too late.
    // `since` is when the hold began and `idle` when he came to a stand, or 0. Returns true when this order should be left out.
    bool renew(Span& h, int64_t t, bool far_, const char* gait, float d[3]) const {
        if (!h.since) h.since = t;
        if (std::strcmp(gait, "Idle")) h.idle = 0; else if (!h.idle) h.idle = t;
        const int64_t held = t - h.since, span = holds_ ? 600000 : 42000;
        if (held > span - 3000 || (held > span * 2 / 3 && !me_.battle && h.idle && t - h.idle > 1500)) { h = {}; return true; }
        if (held > span - 4500 && far_ && d[1] < PlaceLow) { d[0] = d[2] = 0; d[1] = Hold; }
        return false;
    }
    Span hold_; bool holds_; // hold_: for the main companion. holds_: the script keeps its hold in a battle
    void groupPoll() {
        const int64_t t = now();
        if (!groups_ || !link_) return;
        if (!haveGroup_) { if (t - groupAt_ > 20) { groupAt_ = t; bindGroup(); } if (!haveGroup_) return; }
        if (!mate_[0].sample()) { haveGroup_ = t - groupSeen_ < 1000; return; }
        if (mate_[0].phase == groupPhase_) return;
        Sleep(3);                   // the script writes them all within one update
        const int phase = mate_[0].phase;
        for (int k = 0; k < 4; k++) for (Slot* s : {&mate_[k], &heading_[k], &tell_[k]}) if (!s->sample() || s->phase != phase) return;
        groupPhase_ = phase; groupSeen_ = t;
        if (!posed_) return;
        const auto here = [&](int k) { return mate_[k].v.y != Idle; };
        if (mode_ == Mode::Host) {
            GroupMsg m{}; m.ms = t; m.battle = me_.battle;
            for (int k = 0; k < 4; k++) if (here(k)) { m.here |= uint8_t(1 << k); m.at[k][0] = mate_[k].v.x; m.at[k][1] = mate_[k].v.y; m.at[k][2] = mate_[k].v.z; m.at[k][3] = wrap(heading_[k].v.y); }
            link_->sendGroup(m); return;
        }
        if (mode_ != Mode::Join) return;
        const bool news = link_->groupNew; link_->groupNew = false; const GroupMsg& g = link_->group;
        // From the moment the new player is known. The wait that roster.steady() adds is for the friend's character only.
        const bool steady = link_->connected() && !travel_.pending() && roster.me() >= 0 && roster.want() == roster.me() && !roster.refreshing() && roster.lane() != roster.me(); groupSeq_++;
        for (int k = 0; k < 4; k++) {
            // Never the player, and never the friend's character: that one is the companion of the main loop.
            // Nor someone the story has sent away but who still stands here.
            if (!steady || !here(k) || (canParty_ && list_ && !(list_ >> k & 1)) || !(g.here >> k & 1) || k == roster.me() || k == roster.lane() || k == roster.standIn()) { letGo(k); continue; }
            if (!led_[k]) { if (!news) continue; led_[k] = true; walk_[k].canPlace = true; walk_[k].holds = holds_; walk_[k].jumps = link_->motion.jumps; walk_[k].turns = link_->motion.turns; walk_[k].newCompanion(); }
            if (news) walk_[k].receive(Pose{g.ms, g.seq, g.battle, {g.at[k][0], g.at[k][1], g.at[k][2], 0, g.at[k][3], 0}}, t, !walk_[k].valid);
            const Pose stands{t, groupSeq_, false, {mate_[k].v.x, mate_[k].v.y, mate_[k].v.z, 0, 0, 0}};
            off_[k] = std::hypot(stands.a[0] - g.at[k][0], stands.a[2] - g.at[k][2]);
            float d[3]; const bool go = walk_[k].move(me_, stands, groupSeq_, given_[k] ? gave_[k] : nullptr, t, d);
            given_[k] = false;
            if (!go || now() - t > 75) { ledAt_[k] = {}; continue; }
            if (renew(ledAt_[k], t, farFrom(stands), walk_[k].gait, d)) continue;
            if (put(tell_[k], phase, d[0], d[1], d[2])) { given_[k] = true; std::memcpy(gave_[k], d, 12); }
        }
        if (t - groupSaid_ >= 2000) { groupSaid_ = t; for (int k = 0; k < 4; k++) if (led_[k]) log("Party: %s %.2f off, %s", Roster::name(k), double(off_[k]), walk_[k].gait); }
    }

    // ---- the shared fight. The script runs it in a loop of its own.
    Slot foe_[6]; bool haveFight_, extras_; int fightPhase_, fightPeers_; int64_t fightAt_, fightSeen_;
    World world_; Rehearsal rehearsal_; int herdNear_, areaTries_; bool borrowed_, joined_[Places]; int holder_; int64_t lostAt_, parting_, partedAt_, areaAt_, areaDue_, aloneAt_, goneAt_; Herd herd_; int64_t herdReport_; int herdSeen_; bool calmed_, copies_; std::atomic<bool> stay_; Fight fight_; std::atomic<bool> fightKey_; Pose me_, replica_; bool posed_;
    int64_t engageAt_; int engages_; bool wasBattling_, begun_; float areaSeen_[2]; int calms_; int64_t calmAt_;
    float hurt_, teamSeen_, mineSeen_, mineHurt_; int hurts_; int64_t battleAt_, hurtAt_; bool forced_, hurtTold_; float motion_, hitMotion_; int motions_; uint8_t aim_; // what the enemy did to this game's party
    int trial_, trialNear_; int64_t trialAt_, trialNext_, trialSeen_, trialGap_; FightMsg partner_; float trialFrom_, pullFrom_[3], pullTo_[3]; bool trialOk_;

    void bindFight() {              // keeps looking until its vectors have been seen changing
        const Slot* found[6]{};
        for (int i = 0; i < slotCount_; i++) {
            Slot& s = slots_[i];
            if (!fightTag(s.tag) || !s.sample() || s.flips < 3) continue;
            const int k = s.tag == TagFight ? 0 : s.tag == TagEnemy ? 1 : s.tag == TagSpot ? 2 : s.tag == TagOrder ? 3 : s.tag == TagTeam ? 4 : 5;
            if (found[k]) return;   // never guess between two
            found[k] = &s;
        }
        if (!found[0] || !found[1] || !found[2] || !found[3]) return;
        // The last two, party health and the enemy's target, are left out of the plain script.
        // If one is changing, wait until both are certain.
        extras_ = found[4] && found[5];
        for (int i = 0; i < slotCount_ && !extras_; i++) if ((slots_[i].tag == TagTeam || slots_[i].tag == TagAim) && slots_[i].flips > 0) return;
        for (int k = 0; k < 6; k++) foe_[k] = found[k] ? *found[k] : Slot{};
        haveFight_ = true; fightPhase_ = -1; fightSeen_ = now();
        log("Shared fight ready%s", extras_ ? "" : ", without party health and targets");
    }
    // Takes the copies of the host's enemies away. True while there are any.
    bool sweep(const HerdView v[], int64_t t) {
        bool any = false; for (int k = 0; k < Places; k++) any |= v[k].there() && v[k].origin > 1;
        if (!any || t - goneAt_ < 1000) return any;
        goneAt_ = t; HerdOrder gone{}; gone.remove = true; for (int k = 0; k < Places; k++) if (v[k].there() && v[k].origin > 1) world_.give(k, gone);
        return true;
    }
    // The game's own enemies, see herd.h.
    void worldPoll() {
        const int64_t t = now(); const bool sharing = mode_ == Mode::Host || mode_ == Mode::Join;
        if ((!sharing && mode_ != Mode::World && mode_ != Mode::Debug) || !world_.poll(slots_, slotCount_, t) || !posed_) return;
        HerdView v[Places]; HerdOrder o[Places]; HerdMake m; world_.view(v);
        if (mode_ == Mode::World) { rehearsal_.tick(v, herd_, me_, haveFight_ && extras_ ? foe_[4].v.y : 0, t); herd_.receive(rehearsal_.message(), t); }
        else if (sharing && link_->herdNew) { link_->herdNew = false; herd_.receive(link_->herd, t); }
        // The enemy made with F9 has its own rules, and the battle around it would list it here too.
        if (sharing && fight_.active()) { debug.refuse("Finish the shared enemy from F9 first"); aloneAt_ = t; herdNear_ = 0; return; }
        if (mode_ == Mode::Join && !link_->connected()) {     // without the host, its copies go
            herdNear_ = 0; const bool was = copies_; copies_ = (link_->other.left || t - aloneAt_ > 5000) && sweep(v, t); // at once if it said goodbye
            if (was && !copies_) log("Copies of the host's enemies are gone");
            return;
        }
        if (mode_ == Mode::Host && !link_->connected()) { if (t - aloneAt_ > 3000) herd_.parted(); } else aloneAt_ = t;
        if (parting_) {                           // the guest left: first its copies go, then the battle around them, then the bridge
            herdNear_ = 0; const bool left = sweep(v, t); if (left) partedAt_ = t;
            if (!left && !debug.calm && !std::exchange(calmed_, true)) { debug.calm = 6; debug.calmAt = t + 500; }
            if (!--parting_ || (t - partedAt_ > 2000 && !debug.calm)) { log(left ? "Copies of the host's enemies could not be removed" : "Copies of the host's enemies are gone"); parting_ = 0; if (!stay_) stop_ = true; }
            return;
        }
        herd_.tick(v, me_.a, me_.battle, world_.answer(), t, o, m);
        const bool decides = mode_ == Mode::Host || mode_ == Mode::Debug; // then only the debug page makes enemies
        if (decides && debug.tick(v, me_, world_.answer(), t, o, m) && now() - t < 75 && world_.make(m)) debug.made(m, t);
        if (now() - t < 75) {
            for (int k = 0; k < Places; k++) world_.give(k, o[k]);
            if (m.go && !decides) { log("Making the host's enemy of kind %.0f at %.1f,%.1f,%.1f", m.character, m.spot[0], m.spot[1], m.spot[2]); world_.make(m); }
            // A copy does not start a battle by itself. Put a battle area around one that is close.
            herdNear_ = 0; int copy = -1;
            for (int k = 0; k < Places; k++) if (v[k].there() && v[k].health > 0 && std::hypot(v[k].spot[0] - me_.a[0], v[k].spot[2] - me_.a[2]) < 25) { herdNear_++; if (v[k].origin > 1) copy = k; }
            // The area belongs to one enemy and ends with it, so the next one gets it then. In a battle we began, the others join it.
            for (int k = 0; k < Places; k++) if (!v[k].there() || v[k].health <= 0) { joined_[k] = false; if (holder_ == k) { holder_ = -1; lostAt_ = t; std::memset(joined_, 0, sizeof joined_); } }
            if (me_.battle) { areaTries_ = 0; copy = -1; if (begun_) for (int k = 0; k < Places; k++) if (v[k].there() && v[k].health > 0 && v[k].origin > 1 && !joined_[k] && std::hypot(v[k].spot[0] - me_.a[0], v[k].spot[2] - me_.a[2]) < 25) copy = k; }
            if (copy >= 0 && !m.go && !areaDue_ && !debug.quiet && areaTries_ < 4 && t - areaAt_ > (me_.battle || t - lostAt_ < 5000 ? 600 : 3000)) {
                areaAt_ = t; areaTries_++; world_.focus(copy); if (!me_.battle) std::memset(joined_, 0, sizeof joined_);
                borrowed_ = joined_[copy] = true; if (holder_ < 0 || !me_.battle) holder_ = copy; areaDue_ = t + 300;
            }
            if (me_.battle || (sharing ? link_->motion.other.battle : mode_ == Mode::World && rehearsal_.looking())) world_.look(t);
        }
        if (sharing) link_->sendHerd(herd_.message());
        const int n = ((herd_.shared() * 10 + herd_.alone()) * 100 + herd_.made()) * 100 + herd_.cleared();
        if (n != herdSeen_) { log("Enemies shared with the friend: %d, only here: %d, made here so far: %d, refused: %d, taken away: %d", herd_.shared(), herd_.alone(), herd_.made(), herd_.refused(), herd_.cleared()); herdSeen_ = n; }
        if (t - herdReport_ < 1000) return;
        herdReport_ = t;
        for (int k = 0; k < Places; k++) if (v[k].there()) log("enemy %d: kind %.0f health %.0f/%.0f taken off %.0f left %.0f%% at %.1f,%.1f,%.1f apart %.1f", k, v[k].character, v[k].health, v[k].most, v[k].taken, herd_.left(k) * 100, v[k].spot[0], v[k].spot[1], v[k].spot[2], herd_.apart(k));
    }
    void fightPoll() {
        const int64_t t = now();
        if (!haveFight_) { if (t - fightAt_ > 20) { fightAt_ = t; bindFight(); } if (!haveFight_) { if (fightKey_.exchange(false)) tell("This mod version has no shared fight. Update the Flagrum mod"); return; } }
        if (!foe_[0].sample()) { haveFight_ = t - fightSeen_ < 1000; return; }
        if (foe_[0].phase == fightPhase_) return;
        Sleep(3);                   // the script writes them all within one update
        const int phase = foe_[0].phase;
        for (int k = 0; k < (extras_ ? 6 : 4); k++) if (!foe_[k].sample() || foe_[k].phase != phase) return;
        fightPhase_ = phase; fightSeen_ = t;
        if (!foe_[0].v.y && (foe_[1].v.x != areaSeen_[0] || foe_[1].v.y != areaSeen_[1])) { // no enemy: how the last battle area went
            areaSeen_[0] = foe_[1].v.x; areaSeen_[1] = foe_[1].v.y;
            log("Battle area %s, enemy %s", areaSeen_[0] == 1 ? "made" : areaSeen_[0] == 2 ? "NOT made" : "not tried", areaSeen_[1] == 1 ? "joined it with the game's test battle id" : areaSeen_[1] == 2 ? "joined it with the road battle id" : areaSeen_[1] == 3 ? "could NOT join it" : "never tried to join");
        }
        const FightView v{foe_[0].v.x, foe_[0].v.y, foe_[0].v.z, {foe_[1].v.x, foe_[1].v.y, foe_[1].v.z}, foe_[5].v.y, foe_[5].v.z, uint8_t(foe_[0].v.y > 0 && foe_[5].v.x >= 1 && foe_[5].v.x <= 4 ? foe_[5].v.x : 0)};
        if (!posed_) return;
        FightOrder o; bool go;
        if (mode_ == Mode::World || mode_ == Mode::Debug) go = false;
        else if (mode_ == Mode::Fight) go = trial(v, t, o);
        else if (mode_ == Mode::Far) { // an enemy beside the player while the check wants a battle
            if (far_.over() && !v.present() && !me_.battle) return;
            if (far_.wantsFight() != fight_.active() && t - trialAt_ > 3000) { trialAt_ = t; fight_.start(me_, nullptr); }
            go = fight_.tick(v, nullptr, -1, nullptr, t, o);
        }
        else {
            if (mode_ != Mode::Host && mode_ != Mode::Join) return;
            const bool live = link_->connected();
            if (link_->peers != fightPeers_) { fightPeers_ = link_->peers; fight_.lostPeer(); }
            if (link_->fightNew) { link_->fightNew = false; fight_.receive(link_->fight, t); }
            const Pose* mate = live ? &link_->motion.other : nullptr;
            const bool asked = fight_.asked();
            if (fightKey_.exchange(false) || asked) {
                const char* no = !live ? "Link with a friend first" : fight_.start(me_, mate);
                if (no) { log("Fight refused: %s", no); tell(no); }
            }
            // Outside battle the companion keeps copying the friend, so only pull it during one.
            // Only the friend's own character is ever moved, never one the game's AI plays for nobody.
            if (fight_.active()) borrowed_ = false;      // a copy lent to the battle area is not a leftover of the last fight
            go = fight_.tick(borrowed_ ? FightView{} : v, live && roster.steady() && me_.battle && !link_->motion.farFight ? &replica_ : nullptr, roster.lane(), mate, t, o);
            link_->sendFight(fight_.message());
            if (fight_.message().stage != stageSeen_ || fight_.active()) { stageSeen_ = fight_.message().stage; tell(fight_.text()); }
        }
        watch(v, t);
        // The enemy should pick a target by itself. If it hurts nobody for 15 s, or battle mode does not
        // come on at first, point it at the player with order 12.
        // Hits land without battle mode, but the party's AI does not fight. Ask for it a few times.
        if (fight_.message().stage != FightMsg::Alive) engages_ = 0, engageAt_ = t;
        else if (!go && !me_.battle && v.health > 0 && engages_ < 6 && t - engageAt_ > 1500) { engageAt_ = t; engages_++; begun_ = true; calms_ = 0; o = FightOrder{}; o.number = engages_ == 3 ? 12 : 9; go = true; }
        if (!go && me_.battle && v.health > 0 && !hurts_ && !forced_ && fight_.host && t - battleAt_ > 15000) { forced_ = true; o = FightOrder{}; o.number = 12; go = true; }
        // The game never ends a battle the script started, so end it once the enemy is gone.
        if (debug.calm) areaDue_ = 0;
        if (!go && areaDue_ && t > areaDue_) { areaDue_ = 0; if (!fight_.active()) { begun_ = true; calms_ = 0; o = FightOrder{}; o.number = 9; go = true; } }
        if (!go && debug.calm && t > debug.calmAt) { // asked for on the debug page
            debug.calmAt = t + 1500; if (!me_.battle) debug.calm = 0; else { o = FightOrder{}; o.number = debug.calm-- % 3 ? 10 : 11; go = true; }
        }
        // A beaten enemy's body can lie there for half a minute, and does not count.
        if (fight_.active() || (v.present() && v.health > 0) || herdNear_ || !begun_) calmAt_ = t;
        else if (!me_.battle) { if (t - calmAt_ > 3000) begun_ = false; }
        else if (!go && calms_ < 8 && t - calmAt_ > 1500) { calmAt_ = t; calms_++; o = FightOrder{}; o.number = calms_ % 3 ? 10 : 11; go = true; }
        if (go && now() - t < 75) give(o, phase);
        reportFight(v, t);
    }
    // Counts health the party loses in battle, in steps. That is how we know that the enemy attacks.
    void watch(const FightView& v, int64_t t) {
        const float mine = foe_[4].v.x, team = foe_[4].v.y;
        if (fight_.message().stage != FightMsg::Alive || !v.present() || !team) { hurt_ = mineHurt_ = teamSeen_ = 0; hurts_ = 0; hurtAt_ = 0; battleAt_ = t; forced_ = false; motions_ = 0; return; }
        if ((v.motion != motion_ || v.target != aim_) && motions_++ < 150) log("Enemy motion %.0f, target %s", v.motion, v.target ? Roster::name(v.target - 1) : "none");
        motion_ = v.motion; aim_ = v.target;
        if (!teamSeen_) log("Enemy made %s, party health %.0f, player %.0f", foe_[4].v.z == 1 ? "the way the game makes its own" : "the plain way", team, mine);
        else if (!me_.battle) { if (!hurts_) battleAt_ = t; }
        else if (team < teamSeen_) {
            if (!hurts_++) hurtAt_ = t;
            hitMotion_ = v.motion;
            hurt_ += teamSeen_ - team; if (mine < mineSeen_) mineHurt_ += mineSeen_ - mine;
            if (hurts_ < 20) log("Party lost %.0f health, %.0f of it the player's", teamSeen_ - team, std::fmax(0.f, mineSeen_ - mine));
        }
        teamSeen_ = team; mineSeen_ = mine;
    }
    uint8_t stageSeen_; int64_t fightReport_, toldAt_; char told_[96]; // told_: the latest fight news for the player
    void tell(const char* s) { snprintf(told_, sizeof told_, "%s", s); toldAt_ = now(); }
    void give(const FightOrder& o, int phase) {
        // If the second write misses its update, the script drops the lone position.
        const bool ok = (!o.spotted || put(foe_[2], phase, o.spot[0], o.spot[1], o.spot[2])) && put(foe_[3], phase, o.value, float(o.number), 0);
        if (o.number == 9) log("Fight order 9, start the battle, try %d %s", engages_, ok ? "sent" : "missed");
        else if (o.number == 12) log("Fight order 12, make the enemy target %s, %s", o.value ? Roster::name(int(o.value) - 1) : "the player", ok ? "sent" : "missed");
        else if (o.number == 13) log("Fight order 13, play motion %.0f, %s", o.value, ok ? "sent" : "missed");
        else if (o.number == 14) return;
        else if (o.number > 9) log("Fight order %d, end the battle, try %d %s", o.number, calms_, ok ? "sent" : "missed");
        else if (o.number < 4 || !ok) log("Fight order %d value %.0f %s", o.number, o.value, ok ? "sent" : "missed");
    }
    void reportFight(const FightView& v, int64_t t) {
        if (t - fightReport_ < 1000 || (!v.present() && !fight_.active())) return;
        fightReport_ = t; const FightMsg& m = fight_.message();
        log("fight stage=%d health=%.0f/%.0f taken=%.0f mine=%.0f enemy=%.2f,%.2f,%.2f companion=%.2f,%.2f,%.2f%s target=%d copies apart=%.1f %s", m.stage, v.health, v.most, v.taken, m.dealt,
            v.enemy[0], v.enemy[1], v.enemy[2], replica_.a[0], replica_.a[1], replica_.a[2], me_.battle ? " BATTLE" : "", v.target, fight_.apart(), fight_.text());
    }
    // One-PC check: a real enemy with a made-up friend. Each step ends with one result line.
    void result(const char* name, bool ok, const char* detail) { trialOk_ &= ok; log("TRIAL %s %s: %s", name, ok ? "PASS" : "FAIL", detail); }
    // Lists the enemies of an ordinary battle, one per order. It only reads.
    float surveyed_[8]; int surveyNext_, surveySize_; int64_t surveyAt_;
    bool survey(int64_t t, FightOrder& o) {
        const int z = int(foe_[5].v.z);
        if (z > 0 && z <= 8 && surveyed_[z - 1] != foe_[5].v.x) { surveyed_[z - 1] = foe_[5].v.x; log("Ordinary enemy %d: character %.0f, health %.0f", z, foe_[5].v.x, foe_[5].v.y); }
        if (z < 0 && -z - 1 != surveySize_) { surveySize_ = -z - 1; log("Ordinary enemies listed: %d", surveySize_); }
        if (t - surveyAt_ < 300) return false;
        surveyAt_ = t; if (z < 0 && surveyNext_ >= -z) surveyNext_ = 0;
        o = FightOrder{}; o.number = 14; o.value = float(surveyNext_); surveyNext_ = (surveyNext_ + 1) % 8; return true;
    }
    float steerFrom_[3], steerTo_[3], steerBest_; int hurtsThen_;
    bool trial(const FightView& v, int64_t t, FightOrder& o) {
        char s[160]; const FightMsg& m = fight_.message();
        const auto next = [&](int step) { trial_ = step; trialAt_ = t; };
        const auto fail = [&](const char* name, const char* why) { result(name, false, why); log("FIGHT DONE: FAIL"); trial_ = 99; return false; };
        if (trial_ == 99) return false;
        if (trialSeen_ && t - trialSeen_ > 500) { trialAt_ += t - trialSeen_; trialNext_ += t - trialSeen_; trialGap_ += t - trialSeen_; log("Trial: the script was paused for %.1f s", double(t - trialSeen_) / 1000); } // a menu or quest screen
        trialSeen_ = t;
        if (me_.battle) wasBattling_ = true;
        if (trial_ == 0) {
            if (!trialAt_) { trialAt_ = t; trialOk_ = true; log("Trial: %s", fightDelay ? "starts by itself" : "walk to open ground where weapons are allowed, then press F9"); }
            const bool key = fightDelay ? t - trialAt_ >= fightDelay * 1000 : (GetAsyncKeyState(VK_F9) & 0x8000) != 0; // this test mode has no hotkeys
            if (me_.battle && !v.present()) return extras_ && survey(t, o);
            if (!key || me_.battle) return false;
            if (!roster.steady()) { if (t - trialNext_ > 2000) { trialNext_ = t; log("Trial: not ready, playing %s and asked for %s", Roster::name(roster.me()), Roster::name(roster.want())); } return false; }
            wasBattling_ = false;
            log("Trial: playing %s, companion %s", Roster::name(roster.me()), Roster::name(roster.lane()));
            if (v.present()) return fail("start", "an enemy was already there");
            fight_.start(me_, nullptr); next(1);
        }
        partner_.round = m.round; partner_.stage = m.stage == FightMsg::Dead ? FightMsg::Dead : FightMsg::Alive; partner_.most = m.most;
        fight_.receive(partner_, t);
        const bool go = fight_.tick(v, nullptr, -1, nullptr, t, o);
        const auto attacked = [&](const char* missing) { // reports once whether the enemy ever hurt anyone
            if (hurtTold_) return;
            hurtTold_ = true;
            if (!extras_) { log("Trial: this mod does not measure attacks. The screen shows whether it attacks"); return; }
            if (hurts_) snprintf(s, sizeof s, "the party lost %.0f health in %d hits, %.0f of it the player's, first after %.1f s of battle, %s", hurt_, hurts_, mineHurt_, double(hurtAt_ - battleAt_) / 1000, forced_ ? "but only after we chose its target" : "by itself");
            result("attack", hurts_ > 0, hurts_ ? s : missing);
        };
        switch (trial_) {
        case 1: // creation
            if (m.stage == FightMsg::Ended) return fail("create", "the game could not create the enemy");
            if (m.stage != FightMsg::Alive) return go;
            snprintf(s, sizeof s, "after %.1f s, health %.0f of %.0f, asked for %.1f,%.1f,%.1f, appeared at %.1f,%.1f,%.1f", double(t - trialAt_) / 1000, v.health, v.most, m.place[0], m.place[1], m.place[2], v.enemy[0], v.enemy[1], v.enemy[2]);
            result("create", true, s); log("SHOT fight-1-enemy"); next(2); return go;
        case 2: // a friend's hit, a quarter of its health
            if (t - trialAt_ < 2000) return go;
            trialFrom_ = v.health + v.taken; partner_.dealt = std::ceil(v.most / 4); trialGap_ = 0; next(3); return go;
        case 3:
            if (v.taken < partner_.dealt && t - trialAt_ < 3000) return go;
            snprintf(s, sizeof s, "asked for %.0f, script took %.0f, health %.0f, was %.0f", partner_.dealt, v.taken, v.health, trialFrom_);
            result("friend-damage", v.taken >= partner_.dealt && v.health > 0 && v.health <= trialFrom_ - partner_.dealt + v.most * (0.02f + 0.01f * trialGap_ / 1000), s); // it recovers a little between updates, and while a tip screen is open
            log("SHOT fight-2-hurt"); log("Trial: fight it now, for up to 60 s"); next(4); return go;
        case 4: // the player and the companions fight. Their damage has to show up as ours
            if (m.stage == FightMsg::Dead) { result("own-damage", m.dealt > 0, fight_.text()); log("Trial: it fell before the companion test"); attacked("it fell before it ever hurt anyone"); next(7); return go; }
            if ((m.dealt < v.most * 0.1f && t - trialAt_ < 60000) || t - trialAt_ < 8000) return go;
            snprintf(s, sizeof s, "%.0f in %.0f s, battle mode %s", m.dealt, double(t - trialAt_) / 1000, me_.battle ? "on" : "off");
            result("own-damage", m.dealt > 0, s); result("battle", wasBattling_, wasBattling_ ? "battle mode came on" : "battle mode never came on"); log("SHOT fight-3-battle");
            // Six units from the player, on the side farthest from where the companion is now.
            std::memcpy(pullFrom_, replica_.a, 12); trialNear_ = 0; trialNext_ = 0;
            { float best = -1; for (int k = 0; k < 4; k++) {
                const float p[3]{me_.a[0] + (k == 0 ? 6.f : k == 1 ? -6.f : 0.f), me_.a[1], me_.a[2] + (k == 2 ? 6.f : k == 3 ? -6.f : 0.f)}, x = p[0] - pullFrom_[0], z = p[2] - pullFrom_[2], r = x * x + z * z;
                if (r > best) { best = r; std::memcpy(pullTo_, p, 12); } } }
            next(5); return go;
        case 5: { // bring the companion to that spot and keep it there, for 6 s
            const float* to = pullTo_;
            const float x = to[0] - replica_.a[0], z = to[2] - replica_.a[2], far_ = std::sqrt(x * x + z * z);
            if (far_ < 3) trialNear_++;
            if (m.stage == FightMsg::Dead) { result("companion", false, "it fell during this test"); attacked("it fell before it ever hurt anyone"); next(7); return go; }
            if (t - trialAt_ > 6000) {
                const float mx = replica_.a[0] - pullFrom_[0], mz = replica_.a[2] - pullFrom_[2], moved = std::sqrt(mx * mx + mz * mz);
                snprintf(s, sizeof s, "moved %.1f, from %.1f,%.1f to %.1f,%.1f, asked for %.1f,%.1f, near it in %d of about 60 updates", moved, pullFrom_[0], pullFrom_[2], replica_.a[0], replica_.a[2], to[0], to[2], trialNear_);
                result("companion", trialNear_ > 10 && moved > 3, s); log("SHOT fight-4-companion"); if (!hurts_) log("Trial: nobody was hurt yet. Stand still beside the enemy, for up to %d s", extras_ ? 40 : 20); next(10); return go;
            }
            if (go || t < trialNext_ || far_ < 3) return go;
            trialNext_ = t + 1000; o = FightOrder{}; o.number = 4 + roster.lane(); o.spotted = true; std::memcpy(o.spot, to, 12); return true; }
        case 10: // the enemy has to fight back
            if (!hurts_ && m.stage != FightMsg::Dead && t - trialAt_ < (extras_ ? 40000 : 20000)) return go;
            attacked(m.stage == FightMsg::Dead ? "it fell before it ever hurt anyone" : "it never hurt anyone in the party"); log("SHOT fight-5-attack");
            if (m.stage == FightMsg::Dead) { next(7); return go; }
            std::memcpy(steerFrom_, v.enemy, 12); std::memcpy(steerTo_, v.enemy, 12); steerTo_[0] += v.enemy[0] < me_.a[0] ? -3.f : 3.f; steerBest_ = 99; trialNext_ = 0; next(11); return go;
        case 11: { // small steps, as the guest's copy gets them
            if (m.stage == FightMsg::Dead) { result("steer", false, "it fell during this test"); next(7); return go; }
            const float x = steerTo_[0] - v.enemy[0], z = steerTo_[2] - v.enemy[2], far_ = std::sqrt(x * x + z * z); steerBest_ = std::fmin(steerBest_, far_);
            if (steerBest_ < .6f || t - trialAt_ > 5000) {
                snprintf(s, sizeof s, "came within %.1f of a spot 3.0 away, after %.1f s", steerBest_, double(t - trialAt_) / 1000); result("steer", steerBest_ < .6f, s); trialNext_ = 0; trialFrom_ = m.dealt; next(extras_ ? 12 : 6); return go;
            }
            if (go || t < trialNext_) return go;
            const float k = std::fmin(1.2f / far_, .5f); trialNext_ = t + 190; o = FightOrder{}; o.number = 8; o.spotted = true;
            o.spot[0] = v.enemy[0] + x * k; o.spot[1] = v.enemy[1]; o.spot[2] = v.enemy[2] + z * k; return true; }
        case 12: { // the enemy has to go for the companion, then for the player
            const int who[2]{roster.lane() + 1, roster.me() + 1}, want = who[trialNear_ = trialNext_ > 0];
            if (m.stage == FightMsg::Dead) { result("aim", false, "it fell during this test"); next(7); return go; }
            if (v.target == want && t - trialAt_ > 300) {
                if (!trialNear_) { trialNext_ = 1; trialAt_ = t; engageAt_ = 0; return go; }
                snprintf(s, sizeof s, "it went for %s and then for %s", Roster::name(who[0] - 1), Roster::name(who[1] - 1)); result("aim", true, s); next(13); hurtsThen_ = hurts_; trialNext_ = 0; return go;
            }
            if (t - trialAt_ > 5000) { snprintf(s, sizeof s, "asked for %s, but its target reads as %s", Roster::name(want - 1), v.target ? Roster::name(v.target - 1) : "nobody"); result("aim", false, s); next(13); hurtsThen_ = hurts_; trialNext_ = 0; return go; }
            if (go || t - engageAt_ < 2000) return go;
            engageAt_ = t; o = FightOrder{}; o.number = 12; o.value = float(want); return true; }
        case 13: // only a measurement: play the motion that last hurt someone
            if (m.stage == FightMsg::Dead) { log("Trial: it fell before the motion test"); next(7); return go; }
            if (!hitMotion_) { log("Trial: no attack motion known"); trialFrom_ = m.dealt; next(6); return go; }
            if (!trialNext_) { if (go) return go; trialNext_ = trialAt_ = t; log("SHOT fight-6-motion"); o = FightOrder{}; o.number = 13; o.value = hitMotion_; return true; }
            if (t - trialAt_ < 4000) return go;
            log("Trial: 4 s after asking for motion %.0f its motion is %.0f, and the party was hurt %d more times", hitMotion_, v.motion, hurts_ - hurtsThen_); trialFrom_ = m.dealt; next(6); return go;
        case 6: // let go for 8 s, then the friend lands the last hit
            if (m.stage == FightMsg::Dead) { const bool friends = partner_.dealt >= m.most; result("last-hit", friends, friends ? "it fell to the friend's hit" : "it fell to the player first"); log("SHOT fight-7-down"); next(7); return go; }
            if (t - trialAt_ < 8000) return go;
            if (partner_.dealt < v.most) { snprintf(s, sizeof s, "party dealt %.0f in the 8 s after letting the companion go", m.dealt - trialFrom_); log("Trial: %s", s); partner_.dealt = v.most; trialNext_ = t; return go; }
            if (t - trialNext_ < 6000) return go;
            result("last-hit", false, "it survived the friend's hit"); next(7); return go;
        case 7: // the body should go and the battle should end
            if ((v.present() || me_.battle) && t - trialAt_ < 20000) return go;
            snprintf(s, sizeof s, "after %.1f s, enemy %s, battle mode %s", double(t - trialAt_) / 1000, v.present() ? "still there" : "gone", me_.battle ? "on" : "off");
            result("end", !me_.battle, s); if (me_.battle) { next(9); return go; }
            partner_.dealt = 0; me_.ms = t; fight_.start(me_, nullptr); next(8); return go;
        case 8: // a second enemy, called off
            if (m.stage == FightMsg::Loading) return go;
            if (m.stage == FightMsg::Alive) { if (t - trialAt_ > 3000) fight_.start(me_, nullptr); return go; }
            if (v.present() && t - trialAt_ < 25000) return go;
            result("second", !v.present() && v.taken == 0, v.present() ? "it did not go away" : "created and removed"); next(9); return go;
        default: log("FIGHT DONE: %s", trialOk_ ? "PASS" : "FAIL"); trial_ = 99; return go;
        }
    }

    // ---- the time of day. Also a loop of its own.
    Slot sky_[2]; bool haveClock_; int clockPhase_; int64_t clockSeen_, clockTried_, clockReport_, clockHeld_; Clock clock_; bool deafTold_;
    int hourStep_; int64_t hourAt_, hourSeen_; float hourFrom_, hourHome_, dayFrom_, hourRate_; bool hourSent_, hourShot_; // the one-PC check

    void bindClock() {
        const Slot* found[2]{};
        for (int i = 0; i < slotCount_; i++) {
            Slot& s = slots_[i];
            if (!clockTag(s.tag) || !s.sample() || s.flips < 3) continue;
            const int k = s.tag == TagClockOrder;
            if (found[k]) return;   // never guess between two
            found[k] = &s;
        }
        if (!found[0] || !found[1]) return;
        sky_[0] = *found[0]; sky_[1] = *found[1]; haveClock_ = true; clockPhase_ = -1; clockSeen_ = now();
        char s[16]; log("Clock ready: %s, day %.0f", hhmm(sky_[0].v.x, s), sky_[0].v.y);
    }
    static const char* hhmm(float hour, char s[16]) { const int t = int(std::fmin(std::fmax(hour, 0.f), 24.f) * 3600); snprintf(s, 16, "%02d:%02d:%02d", t / 3600, t / 60 % 60, t % 60); return s; }
    // True once for each update of the script, with both values from that update.
    bool clockNews(int64_t t) {
        if (!sky_[0].sample()) { haveClock_ = t - clockSeen_ < 1000; return false; }
        if (sky_[0].phase == clockPhase_) return false;
        Sleep(1);
        if (!sky_[0].sample() || !sky_[1].sample() || sky_[1].phase != sky_[0].phase) return false;
        clockPhase_ = sky_[0].phase; clockSeen_ = t; return true;
    }
    void clockPoll() {
        const int64_t t = now();
        if (!haveClock_) {
            if (t - clockTried_ > 20) { clockTried_ = t; bindClock(); }
            if (mode_ == Mode::Clock && !haveClock_ && !hourStep_ && seq_ > 100) { hourStep_ = 99; log("STOP: this mod has no clock. Update the Flagrum mod"); }
            return;
        }
        if (!clockNews(t)) return;
        const ClockView v{sky_[0].v.x, sky_[0].v.y}; ClockOrder o{}; char a[16], b[16];
        if (!(v.hour >= 0 && v.hour <= 24)) return;
        if (mode_ == Mode::Clock) { clockTrial(v, t); return; }
        if (mode_ == Mode::Debug) { if (clock_.changed() && order({4, 0})) { log("Clock back at normal speed"); clock_ = Clock{}; } return; }
        if (mode_ == Mode::Host) {
            if (v.hour < 24) link_->sendClock({v.hour, v.day});
            if (link_->connected() && t - clockReport_ > 10000) { clockReport_ = t; log("Clock %s, day %.0f", hhmm(v.hour, a), v.day); }
            return;
        }
        if (mode_ != Mode::Join) return;
        // While the host's game stands still it sends no clock, and the last one stays right.
        // It also stays right for a moment after the host is back, until the next one comes. Without that,
        // the guest's clock was let go while still a minute ahead.
        if (link_->friendKnown && link_->other.away) clockHeld_ = t;
        const bool known = link_->connected() && link_->clockAt && (t - link_->clockAt < 3000 || (clockHeld_ && t - clockHeld_ < 3000));
        if (travel_.going()) return;                       // the area is loading: no new time until the friend is there
        const Clock before = clock_;
        if (clock_.tick(v, known ? &link_->clock : nullptr, t, o)) {
            const bool ok = order(o); if (!ok) clock_ = before; // ask again at the next update
            if (ok && o.number < 3) log("Clock set from %s to the host's %s", hhmm(v.hour, a), hhmm(o.value * 24, b));
            else if (ok) log("Clock %s, %.0f game seconds from the host's", o.number == 4 ? "at normal speed" : o.value ? "rushed" : "stopped", known ? Clock::ahead(v.hour, link_->clock.hour) * 3600 : 0.f);
        }
        if (clock_.deaf() != deafTold_) { deafTold_ = clock_.deaf(); log(deafTold_ ? "Clock NOT following: the game ignores the new time" : "Clock follows again"); }
        if (known && t - clockReport_ > 10000) { clockReport_ = t; log("Clock %s, day %.0f, host %s, day %.0f, %.0f game seconds ahead", hhmm(v.hour, a), v.day, hhmm(link_->clock.hour, b), link_->clock.day, Clock::ahead(v.hour, link_->clock.hour) * 3600); }
    }
    bool order(const ClockOrder& o) { return put(sky_[1], clockPhase_, o.value, float(o.number), 0); }
    // Never leave a clock of ours stopped or rushing when the session ends.
    void freeClock() {
        if (!clock_.changed() && !(mode_ == Mode::Clock && hourStep_ && hourStep_ < 99)) return;
        bool ok = false;
        for (const int64_t from = now(); haveClock_ && !ok && now() - from < 600; Sleep(2)) if (clockNews(now())) ok = order({4, 0});
        log(ok ? "Clock back at normal speed" : "Clock could NOT be put back at normal speed. Load the save again");
        clock_ = Clock{};
    }
    // One-PC check: sets, stops and rushes the clock, and puts it back. Each step ends with one line.
    void clockTrial(const ClockView& v, int64_t t) {
        struct Step { const char* name; int number; float value; int ms; }; // value: hours for 1 and 2, speed for 3
        static constexpr Step steps[] = {{"clock-runs", 0, 0, 6000}, {"clock-noon", 1, 12, 4000}, {"clock-night", 1, 22.5f, 5000}, {"clock-next-day", 2, 6, 4000}, {"clock-back", 1, 3, 4000},
            {"clock-stop", 3, 0, 5000}, {"clock-rush", 3, 128, 5000}, {"clock-normal", 4, 0, 6000}, {"clock-home", 1, 0, 3000}};
        constexpr int Steps = int(sizeof steps / sizeof *steps);
        if (hourStep_ >= 99) return;
        if (!hourStep_) { hourStep_ = 1; hourAt_ = hourSeen_ = t; hourHome_ = hourFrom_ = v.hour; dayFrom_ = v.day; hourSent_ = true; trialOk_ = true; hourShot_ = false; }
        if (t - hourSeen_ > 500) { hourAt_ += t - hourSeen_; log("Clock check: the script was paused for %.1f s", double(t - hourSeen_) / 1000); }
        hourSeen_ = t;
        const Step& s = steps[hourStep_ - 1]; const float want = hourStep_ == Steps ? hourHome_ : s.value; const bool sets = s.number == 1 || s.number == 2;
        if (!hourSent_) { // the order goes out with this update. If it misses, the next one tries again
            hourFrom_ = v.hour; dayFrom_ = v.day; hourAt_ = t; hourShot_ = false;
            hourSent_ = order({s.number, sets ? want / 24 : want}); return;
        }
        const int64_t gone = t - hourAt_;
        if (!sets && gone < 1000) { hourFrom_ = v.hour; return; }  // give the new speed a second to take hold
        if (sets && !hourShot_ && gone > s.ms - 1500 && hourStep_ != Steps) { hourShot_ = true; log("SHOT %s", s.name); }
        if (gone < s.ms) return;
        char d[160], a[16], b[16]; bool ok;
        if (sets) {
            const float off = Clock::ahead(v.hour, want) * 3600, days = v.day - dayFrom_, should = s.number == 2 && want < hourFrom_;
            ok = off > -60 && off < 400 && days == should;
            snprintf(d, sizeof d, "from %s to %s, asked for %02d:%02d, the day changed by %.0f", hhmm(hourFrom_, a), hhmm(v.hour, b), int(want), int(want * 60) % 60, days);
        } else {
            const float rate = Clock::ahead(v.hour, hourFrom_) * 3600 / (float(gone - 1000) / 1000); if (hourStep_ == 1) hourRate_ = rate;
            ok = hourStep_ == 1 ? rate > 5 && rate < 200 : s.number == 4 ? std::fabs(rate - hourRate_) < hourRate_ * .3f : want ? rate > hourRate_ * 2 : std::fabs(rate) < 2;
            snprintf(d, sizeof d, "%.1f game seconds a second, now %s, day %.0f", rate, hhmm(v.hour, a), v.day);
        }
        result(s.name, ok, d); hourSent_ = false;
        if (++hourStep_ > Steps) { hourStep_ = 99; log("CLOCK DONE: %s", trialOk_ ? "PASS" : "FAIL"); }
    }

    void tick(int phase, int64_t started) {
        Sleep(3); // the graph writes all five vectors within one update
        if (!own_.sample() || own_.phase != phase || !echo_.sample() || echo_.phase != phase || !inbox_.sample() || inbox_.phase != phase ||
            (modded_ && (!state_.sample() || state_.phase != phase)) || (facing_ && (!face_.sample() || face_.phase != phase))) {
            ready_ = havePending_ = false; return;
        }
        if (started - previous_ > 400) { if (link_) link_->restart(); demo_.drop(); havePending_ = ready_ = false; }
        previous_ = started;
        if (havePending_) {
            const bool ok = echoed();
            if (ok) { verified_++; if (pending_[1] > 0 && !Roster::control(pending_[1])) { commands_++; } } else misses_++;
            if (ok && verified_ == 1) log("ROUND TRIP OK: the game's script echoed a value written by this DLL");
            if (!ok) log("Missing echo for %g, got %g", pending_[1], echo_.v.y);
            ready_ = ok;
        }
        Pose me{started, seq_, own_.battle, {own_.v.x, own_.v.y, own_.v.z, rot_.v.x, rot_.v.y, rot_.v.z}};
        const Pose replica{started, seq_, false, {pos_.v.x, pos_.v.y, pos_.v.z, 0, 0, 0}};
        report(me, replica); me_ = me; me_.ms = started; replica_ = replica; posed_ = true;
        if (me.battle != wasBattle_) { wasBattle_ = me.battle; log(me.battle ? "Native battle started" : "Native battle ended"); }

        if (mode_ == Mode::Probe) {
            if (verified_ >= 100) { if (havePending_) log("PROBE PASS: 100 no-motion round trips, %d missed", misses_); havePending_ = false;
                if (saving_ && canSave_ && !own_.battle && send(phase, 0, 999928, 0)) { saving_ = false; log("SAVE: asked FFXV to save"); }
                return;
            }
            send(phase, 0, -float(1 + seq_ % 990000), 0);
            return;
        }
        if (modded_) {
            const int bits = int(state_.v.z), lane = (bits >> 4) - 1; int me = Roster::Unknown;
            for (int k = 0; k < 4; k++) if (bits >> k & 1) me = k;
            const unsigned y = unsigned(state_.v.y); here_ = y & 15;
            if (y >> 4) { list_ = y >> 4; listAt_ = seq_; } else if (seq_ - listAt_ > 20) list_ = 0; // an answer that comes late may miss a report
            const int before = roster.me(); roster.events(events_); roster.parties(parties_);
            if (roster.script(me, lane, ready(me), own_.battle, started, list_)) { if (link_) link_->motion.newCompanion(); demo_.newCompanion(); }
            if (roster.me() != before && link_) link_->motion.fresh = true;
            if (roster.me() != before) log("Playing %s, companion %s, here %u, party %u", Roster::name(roster.me()), Roster::name(lane), here_, list_);
            roster.check(started); if (!travel_.pending()) unstick(started);
            if (canGo_) where_ = int(state_.v.x) & 256 ? Where::Map : Where::Elsewhere;
            if (int(state_.v.x) & 1024) openAt_ = started;
            if (const bool scene = scenes_ && started - openAt_ > 700; scene != scene_) { scene_ = scene; log(scene ? "FFXV hides its displays (event mode)" : "FFXV shows its displays again"); }
        } else roster.fixed(ownTag_ == TagJoin ? Roster::Gladio : Roster::Noctis);
        if (mode_ == Mode::Fight || mode_ == Mode::World) { const int c = prefer == Roster::Gladio ? Roster::Noctis : Roster::Gladio; roster.peer(true, true, c, c, started); } // the made-up friend
        if (mode_ == Mode::Leave && leave_.tick(me.a, roster.me(), modded_, own_.battle, seq_, started)) join_ = true;
        if ((mode_ == Mode::Join || join_) && !modded_ && ownTag_ == TagHost) {
            if (own_.battle) { havePending_ = false; wait(State::EndBattle); return; }
            if (ready_) {
                if (send(phase, 0, JoinRequest, 0)) { log("Requested the switch to Gladio"); ownTag_ = TagJoin; join_ = false; wait(State::Switching); }
                havePending_ = ready_ = false;
            } else send(phase, 0, -float(1 + seq_ % 990000), 0);
            return;
        }
        float d[3]; bool go; float set = 0;
        if (mode_ == Mode::Go && !goTest(me)) return;
        const float* prior = ready_ && havePending_ ? pending_ : nullptr;
        if (mode_ == Mode::Demo) go = demoMove(me, replica, prior, d);
        else if (mode_ == Mode::Moves) go = moves(me, replica, prior, d);
        else if (mode_ == Mode::Clock) go = false; // clockPoll() runs the check
        else if (mode_ == Mode::Fight || mode_ == Mode::World) go = false; // fightPoll() runs the check, this only changes character
        else if (mode_ == Mode::Roam) { go = roam_.tick(demo_, me, replica, seq_, prior, d, misses_); if (roam_.done()) advance(); }
        else if (mode_ == Mode::Swap) go = swapTest(me, replica, prior, d);
        else if (mode_ == Mode::Party) go = partyTest(me, replica, prior, d, set);
        else if (mode_ == Mode::Leave || mode_ == Mode::Go || mode_ == Mode::Debug) go = false;
        else if (mode_ == Mode::Ground) go = ground_.tick(demo_, me, replica, seq_, prior, d, misses_, modded_) && roster.steady();
        else if (mode_ == Mode::Far) go = far_.tick(demo_, me, replica, seq_, prior, d, modded_) && roster.steady();
        else if (mode_ == Mode::Smooth) { go = smooth_.run(me, replica, prior, seq_, d); if (smooth_.over()) advance(); }
        else {
            const int mine = character(roster.refreshing() ? roster.want() : roster.me()), wants = character(roster.want());
            link_->me.character = mine < 0 ? 255 : uint8_t(mine); link_->me.wants = wants < 0 ? 255 : uint8_t(wants);
            // While the same character is taken again, the friend keeps seeing where he stood.
            Pose out = me; if (roster.refreshing()) std::memcpy(out.a, held_, sizeof held_); else std::memcpy(held_, me.a, sizeof held_);
            link_->where = where_; link_->exchange(out); last_ = out; beatAt_ = started;
            const Info& f = link_->other; // 255 means unknown, and is -1 here
            if (roster.peer(link_->connected(), link_->friendKnown, f.character < 4 ? character(f.character) : -1, f.wants < 4 ? character(f.wants) : -1, started)) {
                link_->motion.forget(); log("Friend plays %s", Roster::name(roster.standIn()));
            }
            go = link_->move(me, replica, seq_, prior, d) && roster.steady() && !travel_.pending(); show(me, go);
            if (link_->motion.valid) want_ = wrap(link_->motion.other.a[4]);
        }
        if (trace_) traceTick(me, replica, go ? d : nullptr);
        float trip[3]; const bool solo = mode_ >= Mode::Host && solo_.pending() && modded_ && canParty_, away = !solo && (mode_ == Mode::Join || mode_ == Mode::Go) && journey(me, trip);
        const float order = mode_ >= Mode::Fight && !solo && !away && !travel_.holding() && !party_.settling() ? roster.command(started) : 0;
        if (away) { go = true; std::memcpy(d, trip, sizeof d); }
        if (solo) { set = solo_.tick(list_, here_, roster.me(), own_.battle, seq_); go = false; } else if (mode_ >= Mode::Host && !away) set = keep(started);
        if (order != 0) { go = true; d[0] = d[2] = 0; d[1] = order; set = 0; }
        if (set != 0) { go = true; d[0] = d[2] = 0; d[1] = set; }
        havePending_ = false;
        if (!go || now() - started > 75) { ready_ = false; return; }
        const char* gait = mode_ == Mode::Smooth ? smooth_.gait() : link_ ? link_->motion.gait : demo_.gait;
        if (order != 0 || !ready_) hold_ = {}; // both let him go
        else if (renew(hold_, started, farFrom(replica), gait, d)) { ready_ = false; return; }
        if (ready_) {
            if (!send(phase, d[0], d[1], d[2])) return;
            if (away) travel_.sent(d[1], started);
            if (set != 0) { if (solo) solo_.sent(set, seq_); else if (mode_ >= Mode::Host) party_.sent(set, started); else test_.sent(set, seq_); }
            if (order != 0) {
                roster.sent(order, started);
                const int code = int(order - Roster::Ask); // groups of five
                log("Asked for %s: %s", code >= 30 ? "the party change to" : code >= 20 ? "the full change to" : code >= 15 ? "the game's own switch to" : code >= 10 ? "companion" : code >= 5 ? "direct change to" : "change to", Roster::name(code % 5));
            }
        }
        else send(phase, 0, -float(1 + seq_ % 990000), 0);
    }
    // A character taken directly inside an outpost stops answering outside it. If the player has held
    // a direction for 1.5 s and has not moved, take him again. A wall looks the same, and costs little.
    void unstick(int64_t t) {
        const float x = own_.v.x - stood_[0], z = own_.v.z - stood_[2];
        if (!moveHeld() || x * x + z * z > 0.04f || own_.battle || roster.refreshing()) { heldFor_ = 0; stood_[0] = own_.v.x; stood_[2] = own_.v.z; return; }
        if (++heldFor_ >= 15) { heldFor_ = 0; if (roster.refresh(t)) log("%s does not answer. Taking him again", Roster::name(roster.want())); }
    }
    static bool moveHeld() {
        if (heldKey) return true;
        DWORD who = 0; GetWindowThreadProcessId(GetForegroundWindow(), &who); if (who != GetCurrentProcessId()) return false;
        for (int k : {'W', 'A', 'S', 'D'}) if (GetAsyncKeyState(k) & 0x8000) return true;
        return stickHeld;
    }
    void wait(State s) { View v; v.state = s; v.join = mode_ == Mode::Join; v.gladio = !modded_ && ownTag_ == TagJoin; status.set(v); }
    // The game's own menus and loading screens stop the script. Keep telling the friend where this
    // player stands, or the connection would look lost. The keeper calls this from its own thread: a scan
    // of a busy game can wait more than a second for Windows. Shorter pauses than 1.2 s are not a menu.
    void beat() {
        const int64_t t = now(); if (!link_) return;
        if (!last_.ms) { hello(t); return; }
        if (last_.seq) { if (t - previous_ < 350) return; last_.seq = 0; stalledAt_ = t; } // seq is unused on the way out, so it marks the start
        else if (t - beatAt_ < 100) return;
        previous_ = beatAt_ = last_.ms = t; // the next update continues instead of restarting the link
        const bool away = t - stalledAt_ >= 850; // it began 350 ms late
        ready_ = havePending_ = false; if (away) link_->me.wants = Info::Away; link_->exchange(last_);
        if (!away) return;
        View v = status.get(); v.state = travel_.going() ? State::Travelling : State::Stopped; v.live = link_->connected();
        if (travel_.lost(t)) snprintf(v.note, sizeof v.note, "FFXV does not finish loading. Close it and start again");
        status.set(v);
    }
    // No save is loaded yet, or the mod was not found. The friend already sees that this player is there.
    void hello(int64_t t) {
        if (t - beatAt_ < 100) return;
        beatAt_ = previous_ = t; Pose p{}; p.ms = t; link_->me.wants = Info::Away; link_->where = Where::Title; link_->exchange(p);
        View v = status.get(); const bool live = link_->connected(); v.fresh = fresh_;
        if (link_->friendKnown) std::memcpy(v.friendName, link_->other.name, sizeof v.friendName);
        if (v.live == live && (v.state == State::Title) == live) { if (live) status.set(v); return; }
        if (live) { log("Friend found before a save is loaded"); v.state = State::Title; } else if (v.state == State::Title) { v.state = link_->other.left ? State::Left : State::Searching; if (link_->other.left) log("Friend left"); }
        v.live = live; v.placed = false; status.set(v);
    }
    Travel::Seen seen(const Pose& me) const {
        const Pose& q = link_->motion.other; const bool away = link_->friendKnown && link_->other.away;
        return {me.a, q.a, link_->connected() && placed_ && !away, canGo_ && modded_, me.battle, q.battle, where_, link_->friendWhere, scene_};
    }
    // The trip to the friend. True: out holds the command to send now.
    bool journey(const Pose& me, float out[3]) {
        if (asked_.exchange(false)) travel_.ask();
        const int trips = travel_.trips();
        Travel::Seen s = mode_ == Mode::Go ? Travel::Seen{me.a, target_, true, canGo_, me.battle, false, where_, Where::Map, scene_} : seen(me);
        const bool go = travel_.tick(s, me.ms, out);
        if (travel_.trips() != trips) { heldFor_ = 0; if (link_) link_->motion.newCompanion(); if (mode_ == Mode::Join && roster.want() == roster.me() && taken_ >= 0) roster.again(taken_, me.ms); }
        if (!travel_.pending()) taken_ = roster.want();
        return go;
    }
    // Who can be played or moved. While the mod may bring people back, somebody who stands here outside the party is not: chapter 13 has tied him to a spot.
    unsigned ready(int me) const { return keepParty && canParty_ && list_ && !party_.stopped() ? here_ & (list_ | (me >= 0 ? 1u << me : 0)) : here_; }
    // Both players' characters stay in the party. Returns the command to send now, or 0.
    float keep(int64_t t) {
        if (!keepParty) return 0;
        const bool live = link_->connected() && placed_ && !(link_->friendKnown && link_->other.away);
        const int theirs = roster.standIn(), mine = roster.me() == theirs ? Roster::Unknown : roster.me();
        party_.players(mode_ == Mode::Join ? theirs : mine, mode_ == Mode::Join ? mine : theirs);
        const int want = roster.want(); const bool gone = want >= 0 && !(ready(roster.me()) >> want & 1); // a change to somebody who is not ready waits for him, so he must not wait for it
        const float y = party_.tick({list_, here_, roster.me(), own_.battle, modded_ && canParty_ && !scene_, live && (want == roster.me() || gone) && !travel_.holding()}, t); // a trip that cannot start does not hold it up
        const int c = party_.returned(t); if (c >= 0 && mode_ == Mode::Join) roster.again(c, t);
        return y;
    }
    // Mode=party, one PC. PartyTest decides, this only sends.
    bool partyTest(const Pose& me, const Pose& replica, const float* prior, float d[3], float& set) {
        if (!modded_ || !canParty_) { if (!test_.over()) { log("STOP: this mod cannot change the party. Enable the new one in Flagrum."); test_.stop(); } return false; }
        const float x = replica.a[0] - me.a[0], z = replica.a[2] - me.a[2];
        const PartyTest::Kind k = test_.tick(list_, here_, roster.lane() == Roster::Gladio ? std::sqrt(x * x + z * z) : 0, own_.battle, seq_, set);
        return k == PartyTest::Walk ? walkTest(me, replica, prior, d) : k == PartyTest::Play && playTest(me);
    }
    // Can the player take Gladiolus after he came back, and then Noctis again?
    bool playTest(const Pose& me) {
        const int goal = partyRuns_ < 2 ? Roster::Gladio : Roster::Noctis; if (!partyAt_) partyAt_ = seq_;
        const int n = seq_ - partyAt_, other = goal == Roster::Noctis ? Roster::Gladio : Roster::Noctis; const bool failed = n > 700;
        if (!(partyRuns_ & 1)) { roster.peer(true, true, other, other, me.ms); if (n < 5) return false; roster.pick(goal, me.ms); if (roster.want() == goal) { partyRuns_++; partyAt_ = seq_; } }
        else if (roster.me() != goal || !roster.steady()) toward_ = seq_;
        else if (seq_ - toward_ >= 50) {                   // he stays
            log("PARTY play: %s after %.1f s, %s", Roster::name(goal), double(n - 50) / 10, roster.way()); if (goal == Roster::Gladio) log("SHOT party-play");
            partyRuns_++; partyAt_ = seq_; if (partyRuns_ == 4) { partyRuns_ = partyAt_ = 0; log("PARTY play: ok"); test_.did(true, seq_); } return false;
        }
        if (failed) { log("PARTY play: %s was not taken, FAILED", Roster::name(goal)); partyRuns_ = partyAt_ = 0; test_.did(false, seq_); }
        return false;
    }
    // Gladiolus follows commands again after he came back.
    bool walkTest(const Pose& me, const Pose& replica, const float* prior, float d[3]) {
        const int n = seq_ - partyAt_;
        if (!partyAt_) { partyAt_ = seq_; std::memcpy(anchor_, replica.a, 12); }
        roster.peer(true, true, Roster::Gladio, Roster::Gladio, me.ms);
        if (!partyRuns_) { if (roster.lane() == Roster::Gladio && partyAt_ && n >= 20) { partyRuns_ = 1; partyAt_ = seq_; std::memcpy(anchor_, replica.a, 12); demo_.newCompanion(); } else if (partyAt_ && n > 100) { log("PARTY walk: Gladiolus was not taken, FAILED"); partyRuns_ = partyAt_ = 0; test_.did(false, seq_); } return false; }
        const float x = anchor_[0] - me.a[0], z = anchor_[2] - me.a[2], r = std::sqrt(x * x + z * z), far_ = std::fmin(1.2f, 0.12f * float(n)), ux = r > .1f ? x / r : 1, uz = r > .1f ? z / r : 0;
        if (n >= 25) {
            const float gone = (replica.a[0] - anchor_[0]) * ux + (replica.a[2] - anchor_[2]) * uz; const bool ok = gone > .8f && gone < 1.8f;
            log("PARTY walk: Gladiolus went %.2f of 1.20, %s", gone, ok ? "ok" : "FAILED"); partyRuns_ = partyAt_ = 0; test_.did(ok, seq_); return false;
        }
        Pose peer = replica; std::memcpy(peer.a, anchor_, 12); peer.a[0] += ux * far_; peer.a[2] += uz * far_;
        demo_.receive(peer, me.ms, n == 0);
        return demo_.move(me, replica, seq_, prior, me.ms, d) && roster.steady();
    }
    // Mode=go, one PC: three trips to places the game itself uses, near and far, then a change of character.
    bool goTest(const Pose& me) {
        static constexpr struct { float at[3]; const char* name; } stops[] = {{{20118.16f, 79.43f, 13925.51f}, "first"}, {{12209.76f, 289.77f, 14666.67f}, "other-area"}, {{23293.57f, 30.59f, 14301.44f}, "leide"}};
        constexpr int Stops = int(sizeof stops / sizeof *stops);
        if (goLeg_ < 0) return true;
        if (!canGo_) { goLeg_ = -1; log("STOP: this mod has no way to go to a friend. Enable the new one in Flagrum."); return true; }
        if (goLeg_ > Stops) { // became Gladio, or not
            const int n = seq_ - goAt_;
            if (n == 20) roster.pick(Roster::Gladio, me.ms);
            if (n > 20 && roster.me() == Roster::Gladio) { log("GO: playing Gladiolus after %.1f s, %s", double(n - 20) / 10, roster.way()); log("SHOT go-gladiolus"); log("GO DONE"); goLeg_ = -1; }
            else if (n > 700) { log("GO: NO CHANGE to Gladiolus"); log("GO DONE"); goLeg_ = -1; }
            return true;
        }
        if (travel_.pending() || travel_.watching()) { if (goLeg_ == 1 && seq_ - goAt_ == 80) log("SHOT go-0"); return true; } // before the first trip
        if (goLeg_) {
            const float x = me.a[0] - target_[0], z = me.a[2] - target_[2], off = std::sqrt(x * x + z * z); const int n = seq_ - goAt_;
            if (goShown_ != goLeg_) { goShown_ = goLeg_; goAt_ = seq_; return true; }
            if (n < 50) return true;                       // let the world appear for the picture
            log("GO %d %s: %.1f from the target, %.1f higher, party %d, %s", goLeg_, stops[goLeg_ - 1].name, off, me.a[1] - target_[1], int(here_), off < Travel::Far && travel_.landed() ? "ok" : "FAILED"); log("SHOT go-%d", goLeg_);
        }
        if (goLeg_ && !travel_.landed()) { log("STOP: trip %d found no ground. The other trips are left out", goLeg_); goLeg_ = -1; return true; }
        goAt_ = seq_;
        if (goLeg_ == Stops) { goLeg_++; return true; }
        std::memcpy(target_, stops[goLeg_].at, sizeof target_); log("GO %d %s", goLeg_ + 1, stops[goLeg_].name); goLeg_++; travel_.ask();
        return true;
    }
    struct Hold_ { SRWLOCK& l; explicit Hold_(SRWLOCK& x) : l(x) { AcquireSRWLockExclusive(&l); } ~Hold_() { ReleaseSRWLockExclusive(&l); } };
    static DWORD WINAPI keeper(void* p) {
        auto& b = *static_cast<Bridge*>(p); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        while (!b.done_) { { Hold_ h(b.busy_); b.beat(); } Sleep(20); }
        return 0;
    }
    void show(const Pose& me, bool go) {
        const Motion& m = link_->motion; const Pose& q = m.other;
        const bool live = link_->connected(), away = live && link_->friendKnown && link_->other.away;
        if (live && (std::fabs(q.a[0]) > .01f || std::fabs(q.a[1]) > .01f || std::fabs(q.a[2]) > .01f)) placed_ = true; // a client that is still loading sends zeros
        View v; v.join = mode_ == Mode::Join; v.gladio = !modded_ && ownTag_ == TagJoin; v.live = live; v.placed = placed_; v.ack = link_->ackMs;
        roster.explain(v.note, sizeof v.note, now());
        v.moved = travel_.moved(); v.canGo = v.join && travel_.offered(seen(me));
        if (const char* n = travel_.note(now())) snprintf(v.note, sizeof v.note, "%s", n);
        if (const char* n = party_.note(now())) snprintf(v.note, sizeof v.note, "%s", n);
        v.state = travel_.going() ? State::Travelling : me.battle ? State::MyBattle : live && q.battle ? State::FriendBattle : roster.want() != roster.me() ? State::Switching : away ? State::FriendAway :
            !live && link_->other.left ? State::Left : link_->holding() && go ? State::Holding : !live ? (placed_ ? State::Lost : State::Waiting) : !placed_ || !roster.steady() ? State::Checking :
            m.follow == Motion::State::Blocked ? State::Blocked : !go || m.follow == Motion::State::Apart ? State::Apart : m.follow == Motion::State::CatchingUp ? State::CatchingUp :
            ready_ && commands_ > 0 ? State::Linked : State::Checking;
        v.fighting = live && fight_.message().stage == FightMsg::Alive;
        if (live && (fight_.active() || (toldAt_ && now() - toldAt_ < 6000))) { v.state = State::Fight; snprintf(v.note, sizeof v.note, "%s", told_); }
        if (live && placed_) {
            const float dx = q.a[0] - me.a[0], dz = q.a[2] - me.a[2];
            v.metres = std::sqrt(dx * dx + dz * dz); v.climb = q.a[1] - me.a[1]; v.bearing = bearingTo(dx, dz, me.a[4]);
        }
        if (link_->count) v.friendCharacter = friendCharacter();
        if (link_->friendKnown) std::memcpy(v.friendName, link_->other.name, sizeof v.friendName);
        status.set(v);
        if (live != wasLinked_) { wasLinked_ = live; if (live) log("Peer live, reconnects=%d", link_->resumes); else log(link_->other.left ? "Friend left" : "Peer quiet for 400 ms"); }
        if (away != wasAway_) { wasAway_ = away; log(away ? "Friend is in a menu or loading" : "Friend is back"); }
    }
    // One-PC check: walk the companion around a 1.5 unit circle beside its starting point.
    bool demoMove(const Pose& me, const Pose& replica, const float* prior, float d[3]) {
        if (!demoStart_) { demoStart_ = seq_; std::memcpy(anchor_, replica.a, 12); log("Demo: companion will walk a small circle"); }
        const int n = seq_ - demoStart_;
        if (n > 600) { if (n == 601) log("DEMO DONE: %d commands confirmed, %d missed", commands_, misses_); return false; }
        const double angle = n * 0.06;
        Pose target = replica;
        target.a[0] = anchor_[0] + 1.5f * float(std::sin(angle));
        target.a[2] = anchor_[2] + 1.5f * float(1 - std::cos(angle));
        demo_.receive(target, me.ms, n == 0);
        return demo_.move(me, replica, seq_, prior, me.ms, d);
    }
    // One-PC check with no second player. Plays each party member in turn. With each,
    // the other three take a few steps on command, away from the player.
    bool swapTest(const Pose& me, const Pose& replica, const float* prior, float d[3]) {
        static constexpr int all[] = {Roster::Gladio, Roster::Ignis, Roster::Prompto, Roster::Noctis}, few[] = {Roster::Ignis, Roster::Noctis, Roster::Gladio};
        const int* order = short_ ? few : all;
        constexpr int Walk = 25;
        if (!modded_) { if (!swapStep_) { swapStep_ = -1; log("STOP: the 2.0 mod is not loaded. Enable it in Flagrum."); } return false; }
        if (swapStep_ < 0) return false;
        if (!swapStep_) { swapStep_ = 1; swapAt_ = seq_; tried_ = -1; toward_ = 0; log("Swap test: party %d, playing %s", int(here_), Roster::name(roster.me())); }
        const int n = seq_ - swapAt_, stage = swapStep_ - 1, goal = order[stage];
        const auto friendIs = [&](int c) { roster.peer(true, true, c, c, me.ms); };
        if (tried_ < 0) {                                  // change character
            if (n < 5) { int c = 0; while (c < 3 && (c == goal || c == roster.me() || !(int(here_) >> c & 1))) c++; friendIs(c); return false; }
            if (n == 5) { roster.pick(goal, me.ms); if (roster.want() != goal) { char why[96]; roster.can(goal, why, sizeof why, me.ms); log("SWAP %s refused: %s", Roster::name(goal), why); return next(false); } return false; }
            if (roster.want() != goal) { log("SWAP %s FAILED: the game did not change character", Roster::name(goal)); return next(false); }
            if (roster.me() != goal) return false;
            swaps_++;
            log("SWAP %s ok after %.1f s, %s", Roster::name(goal), double(n - 5) / 10, roster.way());
            tried_ = 0; toward_ = 0; swapAt_ = seq_; return false;
        }
        if (roster.me() != goal && !roster.refreshing()) { // the game undid it. The mod may still get there another way
            if (!gone_++) log("SWAP %s UNDONE: the game put %s back", Roster::name(goal), Roster::name(roster.me()));
            if (roster.want() == goal && gone_ < 200) { toward_ = 0; swapAt_ = seq_; return false; }
            log("SWAP %s FAILED: the game did not keep the character", Roster::name(goal)); swaps_--; return next(false);
        }
        if (gone_) { gone_ = 0; log("SWAP %s is back, %s", Roster::name(goal), roster.way()); }
        while (tried_ < 4 && (tried_ == goal || !(int(here_) >> tried_ & 1))) tried_++;
        if (tried_ >= (short_ ? 1 : 4)) { if (short_ && stage == 2) std::memcpy(anchor_, me.a, 12); return next(true); } // short: only Noctis follows
        if (toward_ == 0) {                                // let the change settle, then take the next companion
            if (n < (swapShot_ == stage ? 5 : 20)) return false;
            if (swapShot_ != stage) log("SHOT swap-%d-%s", stage + 1, Roster::name(goal));
            swapShot_ = stage;
            friendIs(tried_);
            if (roster.lane() != tried_) { if (n < 60) return false; log("COMPANION %s with %s FAILED: not taken", Roster::name(tried_), Roster::name(goal)); tried_++; swapAt_ = seq_; return false; }
            float x = replica.a[0] - me.a[0], z = replica.a[2] - me.a[2]; const float r = std::sqrt(x * x + z * z);
            if (r > 0.1f) { x /= r; z /= r; } else { x = 1; z = 0; }
            away_[0] = x; away_[1] = z; std::memcpy(anchor_, replica.a, 12); toward_ = 1; swapAt_ = seq_; demo_.drop(); return false;
        }
        Pose peer = replica; std::memcpy(peer.a, anchor_, 12);
        const float far_ = std::fmin(1.2f, 0.12f * float(n)); peer.a[0] += away_[0] * far_; peer.a[2] += away_[1] * far_;
        demo_.receive(peer, me.ms, n == 1);
        if (n >= Walk) {
            const float gone = (replica.a[0] - anchor_[0]) * away_[0] + (replica.a[2] - anchor_[2]) * away_[1]; const bool ok = gone > 0.8f && gone < 1.8f;
            const float ahead = std::atan2(away_[0], away_[1]) * 57.2957795f, spot = wrap(ahead + 90);
            if (n == Walk) { log("COMPANION %s with %s walked %.2f of 1.20, facing off by %.0f %s", Roster::name(tried_), Roster::name(goal), gone, wrap(facing() - ahead), ok ? "ok" : "OFF"); pairs_ += ok; }
            peer.a[4] = want_ = spot; demo_.receive(peer, me.ms, false); // then a quarter turn on the spot
            if (n < Walk + 25) return demo_.move(me, replica, seq_, prior, me.ms, d) && roster.steady();
            const float off = wrap(facing() - spot); const bool faces = std::fabs(off) <= 15; spots_ += faces;
            log("TURN %s with %s want=%.0f got=%.0f %s", Roster::name(tried_), Roster::name(goal), spot, facing(), std::isnan(off) ? "UNKNOWN" : faces ? "ok" : "OFF");
            tried_++; toward_ = 0; swapAt_ = seq_; return false;
        }
        return demo_.move(me, replica, seq_, prior, me.ms, d) && roster.steady();
    }
    bool next(bool) {
        swapAt_ = seq_; tried_ = -1; toward_ = gone_ = 0;
        const int changes = short_ ? 3 : 4, pairs = short_ ? 2 : 12;
        if (++swapStep_ > changes) {
            swapStep_ = -1; log("SWAPS DONE: %d of %d changes, %d of %d companions, %d of %d turns, %d missed, %s", swaps_, changes, pairs_, pairs, spots_, pairs, misses_, swaps_ == changes && pairs_ == pairs && spots_ == pairs ? "PASS" : "NOT ALL");
            if (!short_) advance();
            else if (roster.me() == Roster::Gladio) { mode_ = Mode::Leave; leave_.watch(anchor_, seq_); }
            else log("SHORT DONE: NOT ALL, Gladiolus is not played");
        }
        return false;
    }
    float facing() const { return facing_ ? wrap(face_.v.y) : NAN; } // the companion's, which only mod 2.0 reports
    // Mode=all: the four checks in one launch.
    void advance() {
        if (!chain_) return;
        if (mode_ == Mode::Roam) { chain_ = false; log("ALL DONE"); return; }
        mode_ = mode_ == Mode::Swap ? Mode::Smooth : mode_ == Mode::Smooth ? Mode::Moves : Mode::Roam;
        demo_ = Motion{}; demo_.canPlace = canPlace_; step_ = -1; stepAt_ = 0; misses_ = 0;
    }
    void traceTick(const Pose&, const Pose& replica, const float* d) {
        log("T %d cmd=%.3f,%.3f,%.3f companion=%.3f,%.3f,%.3f yaw=%.1f want=%.1f friend=%.3f,%.3f,%.3f", seq_, d ? d[0] : 0.f, d ? d[1] : 0.f, d ? d[2] : 0.f,
            replica.a[0], replica.a[1], replica.a[2], facing(), want_, link_ ? link_->motion.other.a[0] : 0.f, link_ ? link_->motion.other.a[1] : 0.f, link_ ? link_->motion.other.a[2] : 0.f);
    }
    // One-PC check with no second player. The companion turns in place, walks, gets
    // three raw pushes to measure the game's response, then jumps standing and
    // running. Every update is logged, and each step ends with one result line.
    // LiveTest.ps1 takes a picture at each SHOT mark.
    struct Step { char kind; int ticks; float yaw, value; const char* name; };
    bool moves(const Pose& me, const Pose& replica, const float* prior, float d[3]) {
        static constexpr Step steps[] = {
            {'t', 30, 0, 0, "turn-0"}, {'t', 30, 90, 0, "turn-90"}, {'t', 30, 180, 0, "turn-180"}, {'t', 30, -90, 0, "turn-270"},
            {'w', 30, -90, 0, "walk-270"}, {'w', 30, 90, 0, "walk-90"}, {'w', 30, 0, 0, "walk-0"}, {'w', 30, 180, 0, "walk-180"},
            {'p', 20, 0, .15f, "push-15"}, {'p', 20, 0, .25f, "push-25"}, {'p', 20, 0, .35f, "push-35"},
            {'j', 28, 0, 0, "jump-1"}, {'j', 28, 0, 0, "jump-2"}, {'j', 28, 0, 0, "jump-3"},
            {'r', 35, 90, Motion::Follow, "run-follow-1"}, {'r', 35, -90, Motion::Coast, "run-coast"},
            {'r', 35, 90, Motion::Straight, "run-straight"}, {'r', 35, -90, Motion::Follow, "run-follow-2"}};
        constexpr int Steps = int(sizeof steps / sizeof *steps);
        if (step_ >= Steps) return false;
        if (step_ < 0) { // stand still first
            if (stepAt_ == 0) { stepAt_ = seq_; if (!facing_) log("Moves: this mod does not report the companion's facing. Judge turns from pictures"); }
            if (seq_ - stepAt_ < 20) { want_ = NAN; return give(d, 0, Hold, 0); }
            log("Moves: start"); step_ = 0; stepAt_ = seq_; std::memcpy(anchor_, replica.a, 12); topUp_ = 0; upAt_ = downAt_ = 0;
        }
        const Step* s = &steps[step_]; int n = seq_ - stepAt_;
        if (n >= s->ticks) {
            finish(*s, replica);
            if (++step_ == Steps) {
                log("MOVES DONE: turns %s, jumps %s, push %.3f, %d missed", turnsOk_ ? "PASS" : "NOT PROVEN", jumpsOk_ ? "PASS" : "OFF", demo_.kick, misses_);
                advance(); return false;
            }
            s = &steps[step_]; stepAt_ = seq_; n = 0; topUp_ = 0; upAt_ = downAt_ = 0;
        }
        const float up = replica.a[1] - anchor_[1];
        if (up > topUp_) { topUp_ = up; topAt_ = n; }
        if (up > 0.05f) { if (!upAt_) upAt_ = n; downAt_ = n + 1; }
        want_ = s->yaw;
        // Jumps at the top, walks on the move, turns when they should be complete.
        if (n == (s->kind == 'p' ? 5 : s->kind == 'j' || s->kind == 'r' ? 13 : s->kind == 'w' ? 8 : s->ticks - 4)) log("SHOT %02d-%s", step_ + 1, s->name);
        if (s->kind == 'p') return n == 0 ? give(d, 0, 2 + s->value, 0) : give(d, 0, Hold, 0);
        Pose peer = replica; std::memcpy(peer.a, anchor_, 12); peer.a[4] = s->yaw;
        const float far_ = s->kind == 'w' ? std::fmin(1.5f, 0.15f * float(n)) : s->kind == 'r' ? std::fmin(4.f, 0.35f * float(n)) : 0;
        peer.a[0] += far_ * float(std::sin(s->yaw * 0.0174532925)); peer.a[2] += far_ * float(std::cos(s->yaw * 0.0174532925));
        if (s->kind == 'j' || s->kind == 'r') { const float t = float(n - 5) / 10; if (t > 0) peer.a[1] += std::fmax(0.f, 8.66f * t - 12.5f * t * t); } // 1.5 units, as the player jumps
        std::memcpy(target_, peer.a, 12);
        demo_.air = s->kind == 'r' ? Motion::Air(int(s->value)) : Motion::Follow;
        demo_.receive(peer, me.ms, step_ == 0 && n == 0);
        return demo_.move(me, replica, seq_, prior, me.ms, d);
    }
    void finish(const Step& s, const Pose& replica) {
        const float yaw = facing();
        const float x = replica.a[0] - target_[0], z = replica.a[2] - target_[2], miss = std::sqrt(x * x + z * z);
        if (s.kind == 't' || s.kind == 'w') {
            const bool ok = std::fabs(wrap(yaw - s.yaw)) <= 15; turnsOk_ &= ok;
            log("TURN %s want=%.0f got=%.1f, off target %.2f %s", s.name, s.yaw, yaw, miss, std::isnan(yaw) ? "UNKNOWN" : ok ? "ok" : "OFF");
        } else {
            const bool ok = topUp_ > 1.0f && topUp_ < 1.95f && std::fabs(replica.a[1] - anchor_[1]) < 0.1f && miss < 0.3f;
            if (s.name[0] == 'j' ? s.name[5] != '1' : s.kind == 'r' && s.value == float(Motion::Follow)) jumpsOk_ &= ok;
            log("JUMP %s peak=%.2f at %d, up %d to %d, rest=%.2f, off target %.2f, next push %.3f %s", s.name, topUp_, topAt_, upAt_, downAt_, replica.a[1] - anchor_[1], miss, demo_.kick, s.kind == 'p' ? "" : ok ? "ok" : "OFF");
        }
        if (s.kind == 'w' || s.kind == 'r') std::memcpy(anchor_, target_, 12); // the next leg starts here
    }
    static bool give(float d[3], float x, float y, float z) { d[0] = x; d[1] = y; d[2] = z; return true; }
    void report(const Pose& me, const Pose& replica) {
        if (me.ms - lastReport_ < 2000) return;
        lastReport_ = me.ms;
        if (link_) log("tick=%d own=%.3f,%.3f,%.3f companion=%.3f,%.3f,%.3f%s verified=%d moves=%d missed=%d peer=%s rx=%d rejected=%d ack=%dms %s",
            seq_, me.a[0], me.a[1], me.a[2], replica.a[0], replica.a[1], replica.a[2], me.battle ? " BATTLE" : "", verified_, commands_, misses_,
            link_->connected() ? "live" : "waiting", link_->count, link_->rejected, link_->ackMs, link_->motion.gait);
        else log("tick=%d own=%.3f,%.3f,%.3f companion=%.3f,%.3f,%.3f%s verified=%d moves=%d missed=%d", seq_, me.a[0], me.a[1], me.a[2],
            replica.a[0], replica.a[1], replica.a[2], me.battle ? " BATTLE" : "", verified_, commands_, misses_);
    }
    // A tip or a menu stops the script and leaves its values in place. A scan of the whole game
    // takes about ten seconds, so watch the known ones and go on as soon as they change again.
    std::atomic<bool> halt_; bool asleep_, awake_; int sleptPhase_, stirs_;
    bool woke() {
        if (!asleep_ || awake_) return awake_;
        if (!pos_.sample() || !rot_.sample() || !own_.sample() || !inbox_.sample() || (haveFight_ && !foe_[0].sample())) { asleep_ = false; return false; }
        if (pos_.phase != sleptPhase_) { sleptPhase_ = pos_.phase; stirs_++; }
        return awake_ = stirs_ > 1;
    }
    void follow(bool resumed = false) {
        int last = -1; int64_t changed = now();
        const float tag = own_.tag;
        posed_ = false; if (!resumed) { haveFight_ = haveGroup_ = haveClock_ = false; world_.drop(); } else fightSeen_ = groupSeen_ = clockSeen_ = changed;
        for (int k = 0; k < 4; k++) letGo(k);
        asleep_ = awake_ = false;
        while (!stop_ && now() - changed < 2500) {
            { Hold_ h(busy_); fightPoll(); worldPoll(); groupPoll(); clockPoll(); }
            if (!pos_.sample() || !rot_.sample()) break;
            if (pos_.phase == rot_.phase && pos_.phase != last) {
                last = pos_.phase; changed = now(); seq_++;
                Hold_ h(busy_); tick(last, changed);
                if (ownTag_ != tag) break;
                if (ending_ && !party_.finish()) { ending_ = false; if (!after_) { stop_ = true; break; } }
            }
            Sleep(2);
        }
        { Hold_ h(busy_); ready_ = havePending_ = false; }
        if (stop_) return;
        if (ownTag_ == tag && !last_.ms) wait(State::Stopped);
        asleep_ = ownTag_ == tag; sleptPhase_ = last; stirs_ = 0;
        log("Script vectors stopped updating. Searching again.");
    }
public:
    int prefer = Roster::Unknown, way = -1, fightDelay = 0; // way: the only way to change character, for tests
    // fightDelay: seconds until the fight check starts by itself, 0 waits for F9
    bool title = true; // Join was not chosen from the game's Esc menu, so there may be no save loaded yet
    bool solo = false;                                     // TestSolo= in the ini
    bool keepParty = false;                                // KeepParty= in the ini
    void go() { asked_ = true; }                           // the player asks to be taken to the friend
    // Everything here lives in zeroed static storage, so a session starts by clearing it.
    void start(Mode mode, Link* link, bool trace = false) {
        trace_ = trace || mode == Mode::Moves; step_ = -1; stepAt_ = 0; want_ = NAN; topUp_ = 0; turnsOk_ = jumpsOk_ = true;
        swapStep_ = swapAt_ = gone_ = swaps_ = pairs_ = spots_ = tried_ = toward_ = 0; swapShot_ = -1; modded_ = events_ = parties_ = join_ = false; heldFor_ = 0; leave_.begin();
        if (mode >= Mode::Fight) { roster.begin(mode != Mode::Join, prefer); roster.only(way); }
        mode_ = mode; link_ = link; demo_ = Motion{}; roam_ = Roam{}; ground_ = GroundTest{}; far_ = FarTest{}; canPlace_ = facing_ = false; chain_ = short_ = false; previous_ = -1000; lastReport_ = 0; ownTag_ = TagHost;
        ready_ = havePending_ = wasLinked_ = wasBattle_ = placed_ = wasAway_ = false; last_ = Pose{}; beatAt_ = stalledAt_ = 0;
        seq_ = verified_ = commands_ = misses_ = demoStart_ = 0; stop_ = done_ = false;
        travel_ = Travel{}; asked_ = false; where_ = Where::Unknown; canGo_ = canSave_ = saving_ = scenes_ = scene_ = false; openAt_ = 0; early_ = mode == Mode::Join && title; fresh_ = false; goLeg_ = goAt_ = goShown_ = 0; taken_ = Roster::Unknown;
        party_ = Party{}; canParty_ = false; ending_ = false; test_ = PartyTest{}; solo_ = SoloTest{}; if (solo) solo_.begin(); partyAt_ = partyRuns_ = 0; list_ = here_ = 0; listAt_ = 0;
        if (prefer >= 0) { if (mode == Mode::Join) party_.players(Roster::Noctis, prefer); else party_.players(prefer, prefer == Roster::Gladio ? int(Roster::Noctis) : int(Roster::Gladio)); }
        asleep_ = awake_ = false; haveClock_ = deafTold_ = false; clock_ = Clock{}; clockTried_ = clockReport_ = clockHeld_ = 0; hourStep_ = 0; haveFight_ = haveGroup_ = groups_ = posed_ = false; groupAt_ = groupSaid_ = 0; groupSeq_ = 0; for (int k = 0; k < 4; k++) { led_[k] = true; letGo(k); } fightKey_ = false; fightPeers_ = 0; fightAt_ = fightReport_ = toldAt_ = 0; stageSeen_ = 0;
        fight_.reset(mode != Mode::Join); trial_ = 0; trialAt_ = trialNext_ = trialSeen_ = engageAt_ = battleAt_ = hurtAt_ = 0; hurt_ = teamSeen_ = mineSeen_ = mineHurt_ = 0; hurts_ = 0; forced_ = hurtTold_ = false; motion_ = hitMotion_ = 0; motions_ = 0; aim_ = 0; surveyNext_ = 0; surveySize_ = -1; surveyAt_ = 0; std::memset(surveyed_, 0, sizeof surveyed_); engages_ = calms_ = 0; calmAt_ = 0; wasBattling_ = begun_ = false; partner_ = FightMsg{}; told_[0] = 0;
        debug.reset(); world_.reset(); herd_.reset(mode != Mode::Join && mode != Mode::World, now()); rehearsal_.reset(); herdNear_ = areaTries_ = 0; borrowed_ = copies_ = false; holder_ = -1; lostAt_ = parting_ = partedAt_ = 0; std::memset(joined_, 0, sizeof joined_); areaAt_ = areaDue_ = aloneAt_ = goneAt_ = 0; herdReport_ = 0; herdSeen_ = 0; wait(State::Searching);
    }
    // The fight key or button. Starts a shared fight, or calls off the current one.
    void fightPressed() { fightKey_ = true; }
    void startAll() { start(Mode::Swap, nullptr, true); chain_ = true; }
    void startShort() { start(Mode::Swap, nullptr, true); short_ = true; } // two changes with Noctis following, then the player walks out as Gladio
    // Ends the session. If the party was changed, the script gets a few seconds to put it back first.
    bool leave(bool after) { after_ = after; ending_ = true; return party_.pending(); } // after: there is more to do here, so the bridge goes on
    bool leaving() const { return ending_ && !stop_; }
    void save() { saving_ = true; } // FFXV makes a save as things are now
    void stop() { stop_ = true; }
    // The guest leaves, but its game still has copies of the host's enemies. The bridge goes on without
    // the link until they are gone, also after a pause, and then ends by itself.
    void part() {
        Hold_ h(busy_); for (int k = 0; k < 4; k++) letGo(k);
        mode_ = Mode::Debug; link_ = nullptr; ending_ = false; havePending_ = ready_ = false; debug.reset(); fight_.reset(false); areaDue_ = 0; stay_ = calmed_ = false; partedAt_ = now();
        parting_ = 600;                         // script updates, about a minute. A paused game has none
        log("Left the session. Taking the copies of the host's enemies away");
    }
    bool owes() { Hold_ h(busy_); return mode_ == Mode::Join && (herd_.made() || begun_); }
    bool stay() { Hold_ h(busy_); stay_ = true; return !stop_; } // the debug page is open, so go on afterwards
    bool passed() const { return mode_ == Mode::Probe && verified_ >= 100; }
    void run() {
        const int64_t began = now(); bool found = false;
        HANDLE beats = link_ ? CreateThread(nullptr, 0, keeper, this, 0, nullptr) : nullptr;
        while (!stop_) {
            if (woke()) { log("The script goes on"); follow(true); pause(100); }
            else if (scan() && !woke() && confirm()) {
                if (stop_) break;
                found = true; fresh_ = false; travel_.found(); if (modded_) { party_.found(); list_ = 0; listAt_ = seq_; } log("Live script found (%s)", modded_ ? "mod 2.0" : own_.tag == TagHost ? "Noctis" : "Gladio"); if (modded_ || own_.tag == TagHost) leave_.loaded(seq_); else leave_.joined(seq_); follow(); pause(500);
            } else {
                if (early_) { early_ = false; fresh_ = true; log("Joined before a save was loaded"); travel_.ask(); }
                if (!found && now() - began > 30000 && !(link_ && link_->connected())) wait(State::NoScript);
                travel_.lost(now()); if (!awake_) pause(3000);
            }
        }
        freeClock(); smooth_.stop(); done_ = true;
        if (beats) { WaitForSingleObject(beats, INFINITE); CloseHandle(beats); }
    }
private:
    void pause(int ms) { for (; ms > 0 && !stop_ && !woke(); ms -= 50) { Sleep(50); } }
};
} // namespace lt
