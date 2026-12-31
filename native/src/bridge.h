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
enum class Mode { Probe, Demo, Moves, Host, Join };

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
namespace lt {
// What the lobby shows. Written by the bridge thread, read by the window thread.
struct Status {
    SRWLOCK lock = SRWLOCK_INIT;
    char stage[64] = "", details[128] = "";
    bool linked = false, gladio = false;
    void set(const char* s, const char* d, bool ok, bool g) {
        AcquireSRWLockExclusive(&lock);
        snprintf(stage, sizeof stage, "%s", s); snprintf(details, sizeof details, "%s", d); linked = ok; gladio = g;
        ReleaseSRWLockExclusive(&lock);
    }
    void get(char s[64], char d[128], bool& ok, bool& g) {
        AcquireSRWLockShared(&lock);
        memcpy(s, stage, 64); memcpy(d, details, 128); ok = linked; g = gladio;
        ReleaseSRWLockShared(&lock);
    }
};
inline Status status;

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
    float anchor_[3]; bool trace_; Tracer tracer_;
    int step_, stepAt_; float want_, peakUp_; bool turnsOk_, jumpsOk_;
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
            const int before = slotCount_;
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
            Sleep(10);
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
            if (own_.battle) { havePending_ = false; wait("End battle to join"); return; }
            if (ready_) {
                if (send(phase, 0, JoinRequest, 0)) { log("Requested the switch to Gladio"); ownTag_ = TagJoin; wait("Switching to Gladio"); }
                havePending_ = ready_ = false;
            } else send(phase, 0, -float(1 + seq_ % 990000), 0);
            return;
        }
        float d[3]; bool go;
        const float* prior = ready_ && havePending_ ? pending_ : nullptr;
        if (mode_ == Mode::Demo) go = demoMove(me, replica, prior, d);
        else if (mode_ == Mode::Moves) go = moves(me, replica, prior, d);
        else {
            link_->exchange(me); go = link_->move(me, replica, seq_, prior, d); show(me, go);
            if (link_->motion.valid) want_ = wrap(link_->motion.other.a[4]);
        }
        if (trace_) traceTick(me, replica, go ? d : nullptr);
        havePending_ = false;
        if (!go || now() - started > 75) { ready_ = false; return; }
        if (refresh_ >= 300 && ready_) { ready_ = false; refresh_ = 0; return; } // renew the script's 42 s AI hold
        if (ready_) send(phase, d[0], d[1], d[2]);
        else send(phase, 0, -float(1 + seq_ % 990000), 0);
    }
    void wait(const char* why) { status.set(why, "", false, ownTag_ == TagJoin); }
    void show(const Pose& me, bool go) {
        const Motion& m = link_->motion;
        const bool live = link_->connected(), join = mode_ == Mode::Join;
        const bool linked = live && go && ready_ && commands_ > 0;
        const char* stage = me.battle ? "Local battle - sync paused" : live && m.other.battle ? "Peer battle - sync paused" :
            link_->holding() && go ? "Connection unstable - holding" : !live ? (join ? "Waiting for host packets" : "Waiting for player packets") :
            !go ? "Peer online - move closer" : !linked ? "Peer online - checking commands" : "Movement linked";
        char text[128], ack[16] = "--";
        if (live) snprintf(ack, sizeof ack, "%dms", link_->ackMs);
        if (m.away[0]) snprintf(text, sizeof text, "%s", m.away);
        else snprintf(text, sizeof text, "RX %d   OK %d   ACK %s   %s", link_->count, commands_, ack, m.gait);
        status.set(stage, text, linked, ownTag_ == TagJoin);
        if (live != wasLinked_) { wasLinked_ = live; if (live) log("Peer live, reconnects=%d", link_->resumes); else log("Peer quiet for 400 ms"); }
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
    // One-PC check with no second player: the companion turns in place and jumps
    // under the shipped rules, then turns two other ways for comparison.
    // Each step ends with one line and a SHOT mark, where LiveTest.ps1 takes a picture.
    bool moves(const Pose& me, const Pose& replica, const float* prior, float d[3]) {
        struct Step { const char* name; int ticks; float yaw; };
        static constexpr Step steps[] = {{"shipped", 30, 0}, {"shipped", 30, 90}, {"shipped", 30, 180}, {"shipped", 30, -90}, {"shipped", 30, 90},
            {"jump", 30, 90}, {"jump", 30, 90}, {"jump", 30, 90},
            {"single", 25, 0}, {"single", 25, 90}, {"single", 25, 180}, {"nudge", 25, 0}, {"nudge", 25, 90}, {"nudge", 25, 180}};
        constexpr int Steps = int(sizeof steps / sizeof *steps);
        if (step_ >= Steps) return false;
        if (step_ < 0) { // stand still while the facing reader looks for the companion
            if (stepAt_ == 0) { stepAt_ = seq_; std::memcpy(anchor_, replica.a, 12); log("Moves: looking for the companion's facing"); }
            if (seq_ - stepAt_ < 20 || (!tracer_.done && seq_ - stepAt_ < 300)) { want_ = NAN; return give(d, 0, Hold, 0); }
            log("Moves: start"); step_ = 0; stepAt_ = seq_; std::memcpy(anchor_, replica.a, 12);
        }
        const Step* s = &steps[step_]; int n = seq_ - stepAt_;
        if (n >= s->ticks) {
            int agree, live; const float yaw = tracer_.facing(replica.a, agree, live), off = std::fabs(wrap(yaw - s->yaw));
            if (*s->name == 'j') {
                const bool ok = peakUp_ > 0.8f && peakUp_ < 1.3f && std::fabs(replica.a[1] - anchor_[1]) < 0.1f;
                jumpsOk_ &= ok; log("JUMP peak=%.2f of 1.05 rest=%.2f %s", peakUp_, replica.a[1] - anchor_[1], ok ? "ok" : "OFF");
            } else {
                const bool ok = off <= 15; if (!std::strcmp(s->name, "shipped")) turnsOk_ &= ok;
                log("TURN %s want=%.0f got=%.1f %s", s->name, s->yaw, yaw, std::isnan(yaw) ? "UNKNOWN" : ok ? "ok" : "OFF");
            }
            if (++step_ == Steps) { log("MOVES DONE: turns %s, jumps %s, %d missed", turnsOk_ ? "PASS" : "NOT PROVEN", jumpsOk_ ? "PASS" : "OFF", misses_); return false; }
            s = &steps[step_]; stepAt_ = seq_; n = 0; peakUp_ = 0;
        }
        // At the top of a jump, otherwise shortly before the step ends.
        if (n == (*s->name == 'j' ? 9 : s->ticks - 6)) log("SHOT %02d-%s-%.0f", step_ + 1, s->name, s->yaw);
        want_ = s->yaw; peakUp_ = std::fmax(peakUp_, replica.a[1] - anchor_[1]);
        const float x = float(std::sin(s->yaw * 0.0174532925)), z = float(std::cos(s->yaw * 0.0174532925));
        if (*s->name == 's' && s->name[1] == 'i') return n == 0 ? give(d, 0.5f * x, Face, 0.5f * z) : give(d, 0, Hold, 0);
        if (*s->name == 'n') return n < 10 ? give(d, 0.02f * x, float(10 + seq_ % 990000), 0.02f * z) : give(d, 0, Hold, 0);
        Pose peer = replica; std::memcpy(peer.a, anchor_, 12); peer.a[4] = s->yaw;
        if (*s->name == 'j' && n >= 5 && n < 13) peer.a[1] += 1.05f * float(std::sin((n - 5) / 8.0 * 3.14159265));
        demo_.receive(peer, me.ms, step_ == 0 && n == 0);
        return demo_.move(me, replica, seq_, prior, me.ms, d);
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
            Sleep(2);
        }
        ready_ = havePending_ = false;
        if (stop_) return;
        if (ownTag_ == tag) wait("Game updates stopped");
        log("Script vectors stopped updating. Searching again.");
    }
public:
    // Everything here lives in zeroed static storage, so a session starts by clearing it.
    void start(Mode mode, Link* link, bool trace = false) {
        trace_ = trace || mode == Mode::Moves; tracer_.done = false; step_ = -1; stepAt_ = 0; want_ = NAN; peakUp_ = 0; turnsOk_ = jumpsOk_ = true;
        mode_ = mode; link_ = link; demo_ = Motion{}; previous_ = -1000; lastReport_ = 0; ownTag_ = TagHost;
        ready_ = havePending_ = wasLinked_ = wasBattle_ = false;
        seq_ = refresh_ = verified_ = commands_ = misses_ = demoStart_ = 0; stop_ = false;
        wait("Searching for game script");
    }
    void stop() { stop_ = true; }
    void run() {
        const int64_t began = now(); bool found = false;
        while (!stop_) {
            if (scan() && confirm()) {
                if (stop_) break;
                found = true; log("Live script found (%s)", own_.tag == TagHost ? "Noctis" : "Gladio"); follow(); pause(500);
            } else { if (!found && now() - began > 30000) wait("No script data - check the mod and load a save"); pause(3000); }
        }
        tracer_.stop();
    }
private:
    void pause(int ms) { for (; ms > 0 && !stop_; ms -= 50) Sleep(50); }
};
} // namespace lt
