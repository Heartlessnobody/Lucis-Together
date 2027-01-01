// In-process version of the 1.9.1 desktop bridge (src/Party.cs).
// It finds the mod graph's tagged vectors in this process, reads them once per
// graph tick and answers through the one-shot inbox. Nothing else is written.
#pragma once
#include "link.h"
#include "roster.h"
#include "leave.h"
#include "party.h"
#include "memory.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>

namespace lt {
constexpr float TagReplica = 6317421, TagHost = 6517421, TagJoin = 6617421, TagEcho = 7423721,
                TagInbox = 7543381, TagRotation = 8439513, TagStatus = 6817421, TagFacing = 6917421, Idle = -4567123, Combat = 10000;
enum class Mode { Probe, Demo, Moves, Roam, Smooth, Swap, Leave, Go, Party, Host, Join };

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
namespace lt {
struct Slot {
    uint8_t* at; float tag; Vec v; int phase, flips; bool battle;
    bool own() const { return tag == TagHost || tag == TagJoin; }
    bool decode() {
        float w = v.w;
        battle = own() && (w == tag + Combat || w == tag + Combat + 1);
        if (battle) w -= Combat;
        if (w != tag && w != tag + 1) return false;
        const float limit = tag == TagInbox || tag == TagEcho ? 5000000.f : tag == TagReplica || own() ? 1000000.f : 3600.f;
        if (!(std::fabs(v.x) < limit && std::fabs(v.y) < limit && std::fabs(v.z) < limit)) return false;
        const int next = int(w - tag);
        if (phase >= 0 && next != phase) flips++;
        phase = next;
        return true;
    }
    bool sample() { return lt_copy(&v, at, 16) && decode(); }
    bool idle() const { return v.x == 0 && v.y == Idle && v.z == 0; }
};

class Bridge {
    // Kept in the image's data section: the scan covers private memory only, so
    // our own copies of tagged vectors can never be mistaken for the graph's.
    static constexpr int MaxSlots = 2048;
    static constexpr size_t Chunk = 256 * 1024;
    Slot slots_[MaxSlots]; int slotCount_;
    alignas(16) uint8_t buffer_[Chunk + 16];
    Slot pos_, rot_, own_, inbox_, echo_, state_, face_; bool modded_; // modded_: mod 2.0, which reports its state
    Mode mode_; Link* link_; Motion demo_; std::atomic<bool> stop_;
    float ownTag_ = TagHost;
    bool ready_, havePending_, canPlace_, canGo_, facing_, chain_, short_, events_, parties_, join_; int heldFor_; float held_[6], stood_[3]; float pending_[3];
    Roam roam_;
    int seq_, refresh_, verified_, commands_, misses_, demoStart_;
    int64_t previous_, lastReport_; bool wasLinked_, wasBattle_;
    Pose last_; int64_t beatAt_, stalledAt_; bool placed_, wasAway_; // last_: what the friend was told last. placed_: the friend has sent a real position
    Travel travel_; std::atomic<bool> asked_; Where where_; bool early_, fresh_; int goLeg_, goAt_; Party party_; bool canParty_; std::atomic<bool> ending_; PartyTest test_; SoloTest solo_; int partyAt_, partyRuns_; unsigned list_, here_; int listAt_; // list_: the game's party, here_: who stands in the world. early_: joined before a save was loaded
    float anchor_[3], target_[3]; bool trace_; Smooth smooth_;
    int step_, stepAt_; float want_, topUp_; int topAt_, upAt_, downAt_; bool turnsOk_, jumpsOk_;
    int swapStep_, swapAt_, gone_, swaps_, pairs_, spots_, tried_, toward_; int swapShot_, taken_, goShown_; LeaveTest leave_; float away_[2];
    static int64_t now() { return int64_t(GetTickCount64()); }

    float tagOf(float w) const {
        for (float t : {TagReplica, TagEcho, TagInbox, TagRotation, TagStatus, TagFacing}) if (w == t || w == t + 1) return t;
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
        const uint64_t total = walkMemory(buffer_, Chunk, stop_, [this](uint8_t* from, size_t size) {
            beat(); const int before = slotCount_;
            candidates(size, from);
            // A vector on a chunk seam is seen twice. Keep one.
            if (before && slotCount_ > before && slots_[before].at == slots_[before - 1].at)
                std::memmove(&slots_[before], &slots_[before + 1], sizeof(Slot) * size_t(--slotCount_ - before));
        });
        std::memset(buffer_, 0, sizeof buffer_);
        int kinds[6]{};
        for (int i = 0; i < slotCount_; i++) {
            const Slot& s = slots_[i];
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
            Sleep(10); beat();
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
                const int features = s ? int(s->v.x) & ~256 : 0; // older scripts have none, and would walk to a place command
                const Slot* f = live(TagFacing, phase, false);
                if ((features & 8) && !f) continue;
                modded_ = s != nullptr; if (s) state_ = *s;
                facing_ = f && (features & 8); if (facing_) face_ = *f;
                pos_ = *p; rot_ = *r; own_ = *o; echo_ = *e; inbox_ = *c; ownTag_ = own_.tag;
                events_ = features & 32; parties_ = features & 128; canPlace_ = features & 1; canGo_ = features & 2048; canParty_ = features & 512; where_ = Where::Unknown; demo_.canPlace = canPlace_; if (link_) link_->motion.canPlace = canPlace_;
                log("Script features: %d", features);
                if (way == Roster::Party && !(features & 128)) { log("This mod has no party change. Using the usual ways"); way = -1; roster.only(-1); }
                return true;
            }
        }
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
            if (ok) { verified_++; if (pending_[1] > 0 && !Roster::control(pending_[1])) { commands_++; refresh_++; } } else misses_++;
            if (ok && verified_ == 1) log("ROUND TRIP OK: the game's script echoed a value written by this DLL");
            if (!ok) log("Missing echo for %g, got %g", pending_[1], echo_.v.y);
            ready_ = ok;
        }
        Pose me{started, seq_, own_.battle, {own_.v.x, own_.v.y, own_.v.z, rot_.v.x, rot_.v.y, rot_.v.z}};
        const Pose replica{started, seq_, false, {pos_.v.x, pos_.v.y, pos_.v.z, 0, 0, 0}};
        report(me, replica);

        if (mode_ == Mode::Probe) {
            if (verified_ >= 100) { if (havePending_) log("PROBE PASS: 100 no-motion round trips, %d missed", misses_); havePending_ = false; return; }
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
            if (roster.me() != before) log("Playing %s, companion %s, here %u, party %u", Roster::name(roster.me()), Roster::name(lane), here_, list_);
            roster.check(started); if (!travel_.pending()) unstick(started);
            if (canGo_) where_ = int(state_.v.x) & 256 ? Where::Map : Where::Elsewhere;
        } else roster.fixed(ownTag_ == TagJoin ? Roster::Gladio : Roster::Noctis);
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
        else if (mode_ == Mode::Roam) { go = roam_.tick(demo_, me, replica, seq_, prior, d, misses_); if (roam_.done()) advance(); }
        else if (mode_ == Mode::Swap) go = swapTest(me, replica, prior, d);
        else if (mode_ == Mode::Party) go = partyTest(me, replica, prior, d, set);
        else if (mode_ == Mode::Leave || mode_ == Mode::Go) go = false;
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
        const float order = mode_ >= Mode::Swap && !solo && !away && !travel_.holding() && !party_.settling() ? roster.command(started) : 0;
        if (away) { go = true; std::memcpy(d, trip, sizeof d); }
        if (solo) { set = solo_.tick(list_, here_, roster.me(), own_.battle, seq_); go = false; } else if (mode_ >= Mode::Host && !away) set = keep(started);
        if (order != 0) { go = true; d[0] = d[2] = 0; d[1] = order; set = 0; }
        if (set != 0) { go = true; d[0] = d[2] = 0; d[1] = set; }
        havePending_ = false;
        if (!go || now() - started > 75) { ready_ = false; return; }
        // Skip one command to renew the script's 42 s AI hold. The party AI has the
        // companion for a moment then, so wait for it to stand still if possible.
        const char* gait = mode_ == Mode::Smooth ? smooth_.gait() : link_ ? link_->motion.gait : demo_.gait;
        if (ready_ && (refresh_ >= 380 || (refresh_ >= 250 && !std::strcmp(gait, "Idle")))) { ready_ = false; refresh_ = 0; return; }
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
    // player stands, or the connection would look lost. Called from every loop that waits for the script.
    void beat() {
        const int64_t t = now(); if (!link_) return;
        if (!last_.ms) { hello(t); return; }
        if (last_.seq) { if (t - previous_ < 350) return; last_.seq = 0; stalledAt_ = t; } // seq is unused on the way out, so it marks the start
        else if (t - beatAt_ < 100) return;
        previous_ = beatAt_ = last_.ms = t; // the next update continues instead of restarting the link
        ready_ = havePending_ = false; link_->me.wants = Info::Away; link_->exchange(last_);
        if (t - stalledAt_ < 1200) return;
        View v = status.get(); v.state = travel_.going() ? State::Travelling : State::Stopped; v.live = link_->connected(); status.set(v);
    }
    // No save is loaded yet, or the mod was not found. The friend already sees that this player is there.
    void hello(int64_t t) {
        if (t - beatAt_ < 100) return;
        beatAt_ = previous_ = t; Pose p{}; p.ms = t; link_->me.wants = Info::Away; link_->where = Where::Title; link_->exchange(p);
        View v = status.get(); const bool live = link_->connected(); v.fresh = fresh_;
        if (link_->friendKnown) std::memcpy(v.friendName, link_->other.name, sizeof v.friendName);
        if (v.live == live && (v.state == State::Title) == live) { if (live) status.set(v); return; }
        if (live) { log("Friend found before a save is loaded"); v.state = State::Title; } else if (v.state == State::Title) v.state = State::Searching;
        v.live = live; v.placed = false; status.set(v);
    }
    Travel::Seen seen(const Pose& me) const {
        const Pose& q = link_->motion.other; const bool away = link_->friendKnown && link_->other.away;
        return {me.a, q.a, link_->connected() && placed_ && !away, canGo_ && modded_, me.battle, q.battle, where_, link_->friendWhere};
    }
    // The trip to the friend. True: out holds the command to send now.
    bool journey(const Pose& me, float out[3]) {
        if (asked_.exchange(false)) travel_.ask();
        const int trips = travel_.trips();
        Travel::Seen s = mode_ == Mode::Go ? Travel::Seen{me.a, target_, true, canGo_, me.battle, false, where_, Where::Map} : seen(me);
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
        const float y = party_.tick({list_, here_, roster.me(), own_.battle, modded_ && canParty_, live && (want == roster.me() || gone) && !travel_.holding()}, t); // a trip that cannot start does not hold it up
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
        if (travel_.pending()) return true;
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
            link_->holding() && go ? State::Holding : !live ? (placed_ ? State::Lost : State::Waiting) : !placed_ || !roster.steady() ? State::Checking :
            m.follow == Motion::State::Blocked ? State::Blocked : !go || m.follow == Motion::State::Apart ? State::Apart : m.follow == Motion::State::CatchingUp ? State::CatchingUp :
            ready_ && commands_ > 0 ? State::Linked : State::Checking;
        if (live && placed_) {
            const float dx = q.a[0] - me.a[0], dz = q.a[2] - me.a[2];
            v.metres = std::sqrt(dx * dx + dz * dz); v.climb = q.a[1] - me.a[1]; v.bearing = bearingTo(dx, dz, me.a[4]);
        }
        if (link_->count) v.friendCharacter = friendCharacter();
        if (link_->friendKnown) std::memcpy(v.friendName, link_->other.name, sizeof v.friendName);
        status.set(v);
        if (live != wasLinked_) { wasLinked_ = live; if (live) log("Peer live, reconnects=%d", link_->resumes); else log("Peer quiet for 400 ms"); }
        if (away != wasAway_) { wasAway_ = away; log(away ? "Friend is in a menu or loading" : "Friend is back"); }
        if (me.battle != wasBattle_) { wasBattle_ = me.battle; log(me.battle ? "Native battle started" : "Native battle ended"); }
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
        log("T %d cmd=%.3f,%.3f,%.3f companion=%.3f,%.3f,%.3f yaw=%.1f want=%.1f", seq_, d ? d[0] : 0.f, d ? d[1] : 0.f, d ? d[2] : 0.f,
            replica.a[0], replica.a[1], replica.a[2], facing(), want_);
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
        if (s->kind == 'j' || s->kind == 'r') { const float t = float(n - 5) / 10; if (t > 0) peer.a[1] += std::fmax(0.f, 4.54f * t - 4.9f * t * t); } // 1.05 units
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
            const bool ok = topUp_ > 0.7f && topUp_ < 1.45f && std::fabs(replica.a[1] - anchor_[1]) < 0.1f && miss < 0.3f;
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
    void follow() {
        int last = -1; int64_t changed = now();
        const float tag = own_.tag;
        while (!stop_ && now() - changed < 2500) {
            if (!pos_.sample() || !rot_.sample()) break;
            if (pos_.phase == rot_.phase && pos_.phase != last) {
                last = pos_.phase; changed = now(); seq_++;
                tick(last, changed);
                if (ownTag_ != tag) break;
                if (ending_ && !party_.finish()) { stop_ = true; break; }
            }
            beat(); Sleep(2);
        }
        ready_ = havePending_ = false;
        if (stop_) return;
        if (ownTag_ == tag) { if (last_.ms) beat(); else wait(State::Stopped); }
        log("Script vectors stopped updating. Searching again.");
    }
public:
    int prefer = Roster::Unknown, way = -1; // way: the only way to change character, for tests
    bool title = true; // Join was not chosen from the game's Esc menu, so there may be no save loaded yet
    bool solo = false;                                     // TestSolo= in the ini
    bool keepParty = false;                                // KeepParty= in the ini
    void go() { asked_ = true; }                           // the player asks to be taken to the friend
    // Everything here lives in zeroed static storage, so a session starts by clearing it.
    void start(Mode mode, Link* link, bool trace = false) {
        trace_ = trace || mode == Mode::Moves; step_ = -1; stepAt_ = 0; want_ = NAN; topUp_ = 0; turnsOk_ = jumpsOk_ = true;
        swapStep_ = swapAt_ = gone_ = swaps_ = pairs_ = spots_ = tried_ = toward_ = 0; swapShot_ = -1; modded_ = events_ = parties_ = join_ = false; heldFor_ = 0; leave_.begin();
        if (mode >= Mode::Swap) { roster.begin(mode != Mode::Join, prefer); roster.only(way); }
        mode_ = mode; link_ = link; demo_ = Motion{}; roam_ = Roam{}; canPlace_ = facing_ = false; chain_ = short_ = false; previous_ = -1000; lastReport_ = 0; ownTag_ = TagHost;
        ready_ = havePending_ = wasLinked_ = wasBattle_ = placed_ = wasAway_ = false; last_ = Pose{}; beatAt_ = stalledAt_ = 0;
        seq_ = refresh_ = verified_ = commands_ = misses_ = demoStart_ = 0; stop_ = false;
        travel_ = Travel{}; asked_ = false; where_ = Where::Unknown; canGo_ = false; early_ = mode == Mode::Join && title; fresh_ = false; goLeg_ = goAt_ = goShown_ = 0; taken_ = Roster::Unknown;
        party_ = Party{}; canParty_ = false; ending_ = false; test_ = PartyTest{}; solo_ = SoloTest{}; if (solo) solo_.begin(); partyAt_ = partyRuns_ = 0; list_ = here_ = 0; listAt_ = 0;
        if (prefer >= 0) { if (mode == Mode::Join) party_.players(Roster::Noctis, prefer); else party_.players(prefer, prefer == Roster::Gladio ? int(Roster::Noctis) : int(Roster::Gladio)); }
        wait(State::Searching);
    }
    void startAll() { start(Mode::Swap, nullptr, true); chain_ = true; }
    void startShort() { start(Mode::Swap, nullptr, true); short_ = true; } // two changes with Noctis following, then the player walks out as Gladio
    // Ends the session. If the party was changed, the script gets a few seconds to put it back first.
    bool leave() { ending_ = true; return party_.pending(); }
    void stop() { stop_ = true; }
    bool passed() const { return mode_ == Mode::Probe && verified_ >= 100; }
    void run() {
        const int64_t began = now(); bool found = false;
        while (!stop_) {
            if (scan() && confirm()) {
                if (stop_) break;
                found = true; fresh_ = false; travel_.found(); if (modded_) { party_.found(); list_ = 0; listAt_ = seq_; } log("Live script found (%s)", modded_ ? "mod 2.0" : own_.tag == TagHost ? "Noctis" : "Gladio"); if (modded_ || own_.tag == TagHost) leave_.loaded(seq_); else leave_.joined(seq_); follow(); pause(500);
            } else {
                if (early_) { early_ = false; fresh_ = true; log("Joined before a save was loaded"); travel_.ask(); }
                if (!found && now() - began > 30000 && !(link_ && link_->connected())) wait(State::NoScript);
                pause(3000);
            }
        }
        smooth_.stop();
    }
private:
    void pause(int ms) { for (; ms > 0 && !stop_; ms -= 50) { Sleep(50); beat(); } }
};
} // namespace lt
