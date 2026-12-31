// In-process version of the 1.9.1 desktop bridge (src/Party.cs).
// It finds the mod graph's tagged vectors in this process, reads them once per
// graph tick and answers through the one-shot inbox. Nothing else is written.
#pragma once
#include "fight.h"
#include "memory.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>

namespace lt {
constexpr float TagReplica = 6317421, TagHost = 6517421, TagJoin = 6617421, TagEcho = 7423721,
                TagInbox = 7543381, TagRotation = 8439513, Idle = -4567123, Combat = 10000,
                TagFight = 7121521, TagEnemy = 7221637, TagSpot = 7321843, TagOrder = 7331957; // src/Combat.ps1
enum class Mode { Probe, Demo, Moves, Fight, Host, Join };
inline bool fightTag(float t) { return t == TagFight || t == TagEnemy || t == TagSpot || t == TagOrder; }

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
    char fight[96] = "";               // the shared fight, empty when there is nothing to say
    void set(const char* s, const char* d, bool ok, bool g) {
        AcquireSRWLockExclusive(&lock);
        snprintf(stage, sizeof stage, "%s", s); snprintf(details, sizeof details, "%s", d); linked = ok; gladio = g;
        ReleaseSRWLockExclusive(&lock);
    }
    void setFight(const char* t) { AcquireSRWLockExclusive(&lock); snprintf(fight, sizeof fight, "%s", t); ReleaseSRWLockExclusive(&lock); }
    void getFight(char t[96]) { AcquireSRWLockShared(&lock); memcpy(t, fight, 96); ReleaseSRWLockShared(&lock); }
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
        const float limit = tag == TagInbox || tag == TagEcho ? 5000000.f : fightTag(tag) ? 1e9f : tag == TagReplica || own() ? 1000000.f : 3600.f;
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
    float anchor_[3], target_[3]; bool trace_; Tracer tracer_;
    int step_, stepAt_; float want_, topUp_; int topAt_, upAt_, downAt_; bool turnsOk_, jumpsOk_;
    static int64_t now() { return int64_t(GetTickCount64()); }

    float tagOf(float w) const {
        for (float t : {TagReplica, TagEcho, TagInbox, TagRotation, TagFight, TagEnemy, TagSpot, TagOrder}) if (w == t || w == t + 1) return t;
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
            if (fightTag(s.tag)) continue;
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

    // ---- the shared fight. The script runs it in a loop of its own.
    Slot foe_[4]; bool haveFight_; int fightPhase_, fightPeers_; int64_t fightAt_, fightSeen_;
    Fight fight_; std::atomic<bool> fightKey_; Pose me_, replica_; bool posed_;
    int trial_, trialKills_; int64_t trialAt_, trialNext_; FightMsg partner_; float trialFloor_, trialFrom_, pullFrom_[3]; bool trialOk_;

    void bindFight() {              // keeps looking until all four vectors have been seen changing
        const Slot* found[4]{};
        for (int i = 0; i < slotCount_; i++) {
            Slot& s = slots_[i];
            if (!fightTag(s.tag) || !s.sample() || s.flips < 3) continue;
            const int k = s.tag == TagFight ? 0 : s.tag == TagEnemy ? 1 : s.tag == TagSpot ? 2 : 3;
            if (found[k]) return;   // never guess between two
            found[k] = &s;
        }
        if (!found[0] || !found[1] || !found[2] || !found[3]) return;
        for (int k = 0; k < 4; k++) foe_[k] = *found[k];
        haveFight_ = true; fightPhase_ = -1; fightSeen_ = now();
        log("Shared fight ready");
    }
    static bool put(Slot& s, int phase, float x, float y, float z) {
        alignas(16) Vec expected{0, Idle, 0, s.tag + float(phase)}, value{x, y, z, s.tag + float(phase)};
        if (!(reinterpret_cast<uintptr_t>(s.at) & 15)) return lt_swap(s.at, &expected, &value) == 1;
        return s.sample() && s.phase == phase && s.idle() && lt_store12(s.at, &value) == 1;
    }
    void fightPoll() {
        const int64_t t = now();
        if (!haveFight_) { if (t - fightAt_ > 20) { fightAt_ = t; bindFight(); } if (!haveFight_) { if (fightKey_.exchange(false)) status.setFight("This mod version has no shared fight. Update the Flagrum mod"); return; } }
        if (!foe_[0].sample()) { haveFight_ = t - fightSeen_ < 1000; return; }
        if (foe_[0].phase == fightPhase_) return;
        Sleep(3);                   // the script writes all four within one update
        const int phase = foe_[0].phase;
        for (Slot& s : foe_) if (!s.sample() || s.phase != phase) return;
        fightPhase_ = phase; fightSeen_ = t;
        const FightView v{foe_[0].v.x, foe_[0].v.y, foe_[0].v.z, {foe_[1].v.x, foe_[1].v.y, foe_[1].v.z}};
        if (!posed_) return;
        FightOrder o; bool go;
        if (mode_ == Mode::Fight) go = trial(v, t, o);
        else {
            if (mode_ != Mode::Host && mode_ != Mode::Join) return;
            const bool live = link_->connected();
            if (link_->peers != fightPeers_) { fightPeers_ = link_->peers; fight_.lostPeer(); }
            if (link_->fightNew) { link_->fightNew = false; fight_.receive(link_->fight, t); }
            const Pose* mate = live ? &link_->motion.other : nullptr;
            const bool asked = fight_.asked();
            if (fightKey_.exchange(false) || asked) {
                const char* no = !live ? "Link with a friend first" : fight_.start(me_, mate);
                if (no) { log("Fight refused: %s", no); status.setFight(no); }
            }
            // The friend plays the companion this game follows: Gladio for a host, Noctis for a guest.
            go = fight_.tick(v, live ? &replica_ : nullptr, ownTag_ == TagJoin ? 0 : 1, mate, t, o);
            link_->sendFight(fight_.message());
            if (fight_.message().stage != stageSeen_ || fight_.active()) { stageSeen_ = fight_.message().stage; status.setFight(fight_.text()); }
        }
        if (go && now() - t < 75) give(o, phase);
        reportFight(v, t);
    }
    uint8_t stageSeen_; int64_t fightReport_;
    void give(const FightOrder& o, int phase) {
        // If the second write misses its update, the script drops the lone position.
        const bool ok = (!o.spotted || put(foe_[2], phase, o.spot[0], o.spot[1], o.spot[2])) && put(foe_[3], phase, o.value, float(o.number), 0);
        if (o.number < 4 || !ok) log("Fight order %d value %.0f %s", o.number, o.value, ok ? "sent" : "missed");
    }
    void reportFight(const FightView& v, int64_t t) {
        if (t - fightReport_ < 1000 || (!v.present() && !fight_.active())) return;
        fightReport_ = t; const FightMsg& m = fight_.message();
        log("fight stage=%d health=%.0f/%.0f taken=%.0f mine=%.0f enemy=%.2f,%.2f,%.2f companion=%.2f,%.2f,%.2f%s %s", m.stage, v.health, v.most, v.taken, m.dealt,
            v.enemy[0], v.enemy[1], v.enemy[2], replica_.a[0], replica_.a[1], replica_.a[2], me_.battle ? " BATTLE" : "", fight_.text());
    }
    // One-PC check: a real enemy with a made-up friend. Each step ends with one result line.
    void result(const char* name, bool ok, const char* detail) { trialOk_ &= ok; log("TRIAL %s %s: %s", name, ok ? "PASS" : "FAIL", detail); }
    bool trial(const FightView& v, int64_t t, FightOrder& o) {
        char s[160]; const FightMsg& m = fight_.message();
        const auto next = [&](int step) { trial_ = step; trialAt_ = t; };
        const auto fail = [&](const char* name, const char* why) { result(name, false, why); log("FIGHT DONE: FAIL"); trial_ = 99; return false; };
        if (trial_ == 99) return false;
        if (trial_ == 0) {
            if (!trialAt_) { trialAt_ = t; trialOk_ = true; log("Trial: waiting 5 s, then an enemy appears in front of you"); }
            if (t - trialAt_ < 5000 || me_.battle) return false;
            if (v.present()) return fail("start", "an enemy was already there");
            fight_.start(me_, nullptr); next(1);
        }
        partner_.round = m.round; partner_.stage = m.stage == FightMsg::Dead ? FightMsg::Dead : FightMsg::Alive; partner_.most = m.most;
        fight_.receive(partner_, t);
        const bool go = fight_.tick(v, nullptr, -1, nullptr, t, o);
        switch (trial_) {
        case 1: // creation
            if (m.stage == FightMsg::Ended) return fail("create", "the game could not create the enemy");
            if (m.stage != FightMsg::Alive) return go;
            snprintf(s, sizeof s, "after %.1f s, health %.0f of %.0f, asked for %.1f,%.1f,%.1f, appeared at %.1f,%.1f,%.1f", double(t - trialAt_) / 1000, v.health, v.most, m.place[0], m.place[1], m.place[2], v.enemy[0], v.enemy[1], v.enemy[2]);
            result("create", true, s); log("SHOT fight-1-enemy"); next(2); return go;
        case 2: // a friend's hit, a quarter of its health
            if (t - trialAt_ < 2000) return go;
            trialFrom_ = v.health + v.taken; partner_.dealt = std::ceil(v.most / 4); next(3); return go;
        case 3:
            if (v.taken < partner_.dealt && t - trialAt_ < 3000) return go;
            snprintf(s, sizeof s, "asked for %.0f, script took %.0f, health %.0f, was %.0f", partner_.dealt, v.taken, v.health, trialFrom_);
            result("friend-damage", v.taken >= partner_.dealt && v.health > 0 && v.health <= trialFrom_ - partner_.dealt + 1, s);
            log("SHOT fight-2-hurt"); log("Trial: fight it now, for up to 60 s"); next(4); trialFloor_ = 0; return go;
        case 4: // the player and the companions fight. Their damage has to show up as ours
            if (m.stage == FightMsg::Dead) { result("own-damage", m.dealt > 0, fight_.text()); log("Trial: it fell before the companion test"); next(7); return go; }
            if ((m.dealt < v.most * 0.1f && t - trialAt_ < 60000) || t - trialAt_ < 8000) return go;
            snprintf(s, sizeof s, "%.0f in %.0f s, battle mode %s", m.dealt, double(t - trialAt_) / 1000, me_.battle ? "on" : "off");
            result("own-damage", m.dealt > 0, s); log("SHOT fight-3-battle"); std::memcpy(pullFrom_, replica_.a, 12); trialKills_ = 0; next(5); return go;
        case 5: { // hold the companion six units to one side of the player for 6 s
            const float to[3]{me_.a[0] + 6, me_.a[1], me_.a[2]};
            const float x = to[0] - replica_.a[0], z = to[2] - replica_.a[2], far_ = std::sqrt(x * x + z * z);
            if (far_ < 3) trialKills_++;
            if (m.stage == FightMsg::Dead) { result("companion", false, "it fell during this test"); next(7); return go; }
            if (t - trialAt_ > 6000) {
                snprintf(s, sizeof s, "from %.1f,%.1f to %.1f,%.1f, near the target in %d of about 60 updates", pullFrom_[0], pullFrom_[2], replica_.a[0], replica_.a[2], trialKills_);
                result("companion", trialKills_ > 10, s); log("SHOT fight-4-companion"); trialFrom_ = m.dealt; next(6); return go;
            }
            if (go || t < trialNext_ || far_ < 1) return go;
            trialNext_ = t + 190; const float k = far_ > 1.4f ? 1.4f / far_ : 1;
            o = FightOrder{}; o.number = 5; o.spotted = true; o.spot[0] = replica_.a[0] + x * k; o.spot[1] = to[1]; o.spot[2] = replica_.a[2] + z * k; return true; }
        case 6: // let go for 8 s, then the friend lands the last hit
            if (m.stage == FightMsg::Dead) { const bool friends = partner_.dealt >= m.most; result("last-hit", friends, friends ? "it fell to the friend's hit" : "it fell to the player first"); log("SHOT fight-5-down"); next(7); return go; }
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
        report(me, replica); me_ = me; me_.ms = started; replica_ = replica; posed_ = true;
        if (mode_ == Mode::Fight) { havePending_ = false; return; }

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
        const char* stage = live && fight_.message().stage == FightMsg::Alive ? "Fighting together" : me.battle ? "Local battle - sync paused" : live && m.other.battle ? "Peer battle - sync paused" :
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
        haveFight_ = posed_ = false;
        while (!stop_ && now() - changed < 2500) {
            fightPoll();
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
        trace_ = trace || mode == Mode::Moves; tracer_.done = false; step_ = -1; stepAt_ = 0; want_ = NAN; topUp_ = 0; turnsOk_ = jumpsOk_ = true;
        mode_ = mode; link_ = link; demo_ = Motion{}; previous_ = -1000; lastReport_ = 0; ownTag_ = TagHost;
        ready_ = havePending_ = wasLinked_ = wasBattle_ = false;
        seq_ = refresh_ = verified_ = commands_ = misses_ = demoStart_ = 0; stop_ = false;
        haveFight_ = posed_ = false; fightKey_ = false; fightPeers_ = 0; fightAt_ = fightReport_ = 0; stageSeen_ = 0;
        fight_.reset(mode != Mode::Join); trial_ = 0; trialAt_ = trialNext_ = 0; partner_ = FightMsg{};
        status.setFight(""); wait("Searching for game script");
    }
    // The fight key or button. Starts a shared fight, or calls off the current one.
    void fightPressed() { fightKey_ = true; }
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
