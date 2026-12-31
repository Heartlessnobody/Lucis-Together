// In-process version of the 1.9.1 desktop bridge (src/Party.cs).
// It finds the mod graph's tagged vectors in this process, reads them once per
// graph tick and answers through the one-shot inbox. Nothing else is written.
#pragma once
#include "link.h"
#include "memory.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>

namespace lt {
constexpr float TagReplica = 6317421, TagHost = 6517421, TagJoin = 6617421, TagEcho = 7423721,
                TagInbox = 7543381, TagRotation = 8439513, Idle = -4567123, Combat = 10000;
enum class Mode { Probe, Demo, Moves, Smooth, Host, Join };

inline FILE* logFile;
inline void log(const char* format, ...) {
    if (!logFile) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(logFile, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, format); vfprintf(logFile, format, a); va_end(a);
    fputc('\n', logFile); fflush(logFile);
}

} // namespace lt
#include "trace.h"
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
    Slot pos_, rot_, own_, inbox_, echo_;
    Mode mode_; Link* link_; Motion demo_; std::atomic<bool> stop_;
    float ownTag_ = TagHost;
    bool ready_, havePending_; float pending_[3];
    int seq_, refresh_, verified_, commands_, misses_, demoStart_;
    int64_t previous_, lastReport_; bool wasLinked_, wasBattle_;
    Pose last_; int64_t beatAt_, stalledAt_; bool placed_, wasAway_; // last_: what the friend was told last. placed_: the friend has sent a real position
    float anchor_[3], target_[3]; bool trace_; Tracer tracer_; Smooth smooth_;
    int step_, stepAt_; float want_, topUp_; int topAt_, upAt_, downAt_; bool turnsOk_, jumpsOk_;
    static int64_t now() { return int64_t(GetTickCount64()); }

    float tagOf(float w) const {
        for (float t : {TagReplica, TagEcho, TagInbox, TagRotation}) if (w == t || w == t + 1) return t;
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
        int kinds[5]{};
        for (int i = 0; i < slotCount_; i++) {
            const Slot& s = slots_[i];
            kinds[s.own() ? 0 : s.tag == TagReplica ? 1 : s.tag == TagRotation ? 2 : s.tag == TagEcho ? 3 : 4]++;
        }
        log("Scan %llu MB in %lld ms: own=%d replica=%d rotation=%d echo=%d inbox=%d", static_cast<unsigned long long>(total >> 20),
            static_cast<long long>(now() - begin), kinds[0], kinds[1], kinds[2], kinds[3], kinds[4]);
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
                pos_ = *p; rot_ = *r; own_ = *o; echo_ = *e; inbox_ = *c; ownTag_ = own_.tag;
                return true;
            }
        }
        return false;
    }
    bool submit(int phase, const float d[3]) {
        if (!(d[0] * d[0] + d[2] * d[2] <= 0.811f && std::fabs(d[1]) <= JoinRequest && d[1] != 0)) return false;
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
        if (!own_.sample() || own_.phase != phase || !echo_.sample() || echo_.phase != phase || !inbox_.sample() || inbox_.phase != phase) {
            ready_ = havePending_ = false; return;
        }
        if (started - previous_ > 400) { if (link_) link_->restart(); demo_.drop(); havePending_ = ready_ = false; }
        previous_ = started;
        if (havePending_) {
            const bool ok = echoed();
            if (ok) { verified_++; if (pending_[1] > 0) { commands_++; refresh_++; } } else misses_++;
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
        if (mode_ == Mode::Join && ownTag_ == TagHost) {
            if (own_.battle) { havePending_ = false; wait(State::EndBattle); return; }
            if (ready_) {
                if (send(phase, 0, JoinRequest, 0)) { log("Requested the switch to Gladio"); ownTag_ = TagJoin; wait(State::Switching); }
                havePending_ = ready_ = false;
            } else send(phase, 0, -float(1 + seq_ % 990000), 0);
            return;
        }
        float d[3]; bool go;
        const float* prior = ready_ && havePending_ ? pending_ : nullptr;
        if (mode_ == Mode::Demo) go = demoMove(me, replica, prior, d);
        else if (mode_ == Mode::Moves) go = moves(me, replica, prior, d);
        else if (mode_ == Mode::Smooth) go = smooth_.run(me, replica, prior, seq_, d);
        else {
            link_->me.character = link_->me.wants = ownTag_ == TagJoin; link_->exchange(me); last_ = me; beatAt_ = started; go = link_->move(me, replica, seq_, prior, d); show(me, go);
            if (link_->motion.valid) want_ = wrap(link_->motion.other.a[4]);
        }
        if (trace_) traceTick(me, replica, go ? d : nullptr);
        havePending_ = false;
        if (!go || now() - started > 75) { ready_ = false; return; }
        // Skip one command to renew the script's 42 s AI hold. The party AI has the
        // companion for a moment then, so wait for it to stand still if possible.
        const char* gait = mode_ == Mode::Smooth ? smooth_.gait() : link_ ? link_->motion.gait : demo_.gait;
        if (ready_ && (refresh_ >= 380 || (refresh_ >= 250 && !std::strcmp(gait, "Idle")))) { ready_ = false; refresh_ = 0; return; }
        if (ready_) send(phase, d[0], d[1], d[2]);
        else send(phase, 0, -float(1 + seq_ % 990000), 0);
    }
    void wait(State s) { View v; v.state = s; v.join = mode_ == Mode::Join; v.gladio = ownTag_ == TagJoin; status.set(v); }
    // The game's own menus and loading screens stop the script. Keep telling the friend where this
    // player stands, or the connection would look lost. Called from every loop that waits for the script.
    void beat() {
        const int64_t t = now(); if (!link_ || !last_.ms) return;
        if (last_.seq) { if (t - previous_ < 350) return; last_.seq = 0; stalledAt_ = t; } // seq is unused on the way out, so it marks the start
        else if (t - beatAt_ < 100) return;
        previous_ = beatAt_ = last_.ms = t; // the next update continues instead of restarting the link
        ready_ = havePending_ = false; link_->me.wants = Info::Away; link_->exchange(last_);
        if (t - stalledAt_ < 1200) return;
        View v = status.get(); v.state = State::Stopped; v.live = link_->connected(); status.set(v);
    }
    void show(const Pose& me, bool go) {
        const Motion& m = link_->motion; const Pose& q = m.other;
        const bool live = link_->connected(), away = live && link_->friendKnown && link_->other.away;
        if (live && (std::fabs(q.a[0]) > .01f || std::fabs(q.a[1]) > .01f || std::fabs(q.a[2]) > .01f)) placed_ = true; // a client that is still loading sends zeros
        View v; v.join = mode_ == Mode::Join; v.gladio = ownTag_ == TagJoin; v.live = live; v.placed = placed_; v.ack = link_->ackMs;
        v.state = me.battle ? State::MyBattle : live && q.battle ? State::FriendBattle : away ? State::FriendAway : link_->holding() && go ? State::Holding :
            !live ? (placed_ ? State::Lost : State::Waiting) : !placed_ ? State::Checking : !go ? State::Apart :
            ready_ && commands_ > 0 ? State::Linked : State::Checking;
        if (live && placed_) {
            const float dx = q.a[0] - me.a[0], dz = q.a[2] - me.a[2];
            v.metres = std::sqrt(dx * dx + dz * dz); v.climb = q.a[1] - me.a[1]; v.bearing = bearingTo(dx, dz, me.a[4]);
        }
        if (link_->count) v.friendCharacter = link_->friendKnown && link_->other.character < 4 ? link_->other.character : !v.join;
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
    void traceTick(const Pose& me, const Pose& replica, const float* d) {
        if (!tracer_.running()) { if (tracer_.done) return; tracer_.start(); }
        tracer_.feed(me.a, me.a[4], replica.a);
        int agree, live; const float yaw = tracer_.facing(replica.a, agree, live);
        log("T %d cmd=%.3f,%.3f,%.3f companion=%.3f,%.3f,%.3f yaw=%.1f (%d/%d) want=%.1f", seq_, d ? d[0] : 0.f, d ? d[1] : 0.f, d ? d[2] : 0.f,
            replica.a[0], replica.a[1], replica.a[2], yaw, agree, live, want_);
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
        if (step_ < 0) { // stand still while the facing reader looks for the companion
            if (stepAt_ == 0) { stepAt_ = seq_; log("Moves: looking for the companion's facing"); }
            if (seq_ - stepAt_ < 20 || (!tracer_.done && seq_ - stepAt_ < 300)) { want_ = NAN; return give(d, 0, Hold, 0); }
            log("Moves: start"); tracer_.dump("start"); step_ = 0; stepAt_ = seq_; std::memcpy(anchor_, replica.a, 12); topUp_ = 0; upAt_ = downAt_ = 0;
        }
        const Step* s = &steps[step_]; int n = seq_ - stepAt_;
        if (n >= s->ticks) {
            finish(*s, replica);
            if (++step_ == Steps) {
                log("MOVES DONE: turns %s, jumps %s, push %.3f, %d missed", turnsOk_ ? "PASS" : "NOT PROVEN", jumpsOk_ ? "PASS" : "OFF", demo_.kick, misses_);
                return false;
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
        int agree, live; const float yaw = tracer_.facing(replica.a, agree, live);
        const float x = replica.a[0] - target_[0], z = replica.a[2] - target_[2], miss = std::sqrt(x * x + z * z);
        if (s.kind == 't' || s.kind == 'w') {
            const bool ok = std::fabs(wrap(yaw - s.yaw)) <= 15; turnsOk_ &= ok;
            log("TURN %s want=%.0f got=%.1f from %d of %d, off target %.2f %s", s.name, s.yaw, yaw, agree, live, miss, std::isnan(yaw) ? "UNKNOWN" : ok ? "ok" : "OFF");
            tracer_.dump(s.name);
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
            }
            beat(); Sleep(2);
        }
        ready_ = havePending_ = false;
        if (stop_) return;
        if (ownTag_ == tag) { if (last_.ms) beat(); else wait(State::Stopped); }
        log("Script vectors stopped updating. Searching again.");
    }
public:
    // Everything here lives in zeroed static storage, so a session starts by clearing it.
    void start(Mode mode, Link* link, bool trace = false) {
        trace_ = trace || mode == Mode::Moves; tracer_.done = false; step_ = -1; stepAt_ = 0; want_ = NAN; topUp_ = 0; turnsOk_ = jumpsOk_ = true;
        mode_ = mode; link_ = link; demo_ = Motion{}; previous_ = -1000; lastReport_ = 0; ownTag_ = TagHost;
        ready_ = havePending_ = wasLinked_ = wasBattle_ = placed_ = wasAway_ = false; last_ = Pose{}; beatAt_ = stalledAt_ = 0;
        seq_ = refresh_ = verified_ = commands_ = misses_ = demoStart_ = 0; stop_ = false;
        wait(State::Searching);
    }
    void stop() { stop_ = true; }
    void run() {
        const int64_t began = now(); bool found = false;
        while (!stop_) {
            if (scan() && confirm()) {
                if (stop_) break;
                found = true; log("Live script found (%s)", own_.tag == TagHost ? "Noctis" : "Gladio"); follow(); pause(500);
            } else { if (!found && now() - began > 30000) wait(State::NoScript); pause(3000); }
        }
        tracer_.stop(); smooth_.stop();
    }
private:
    void pause(int ms) { for (; ms > 0 && !stop_; ms -= 50) { Sleep(50); beat(); } }
};
} // namespace lt
