// Talks to the co-op menu mod (LT-CoopMenus). While the game's main menu, map or
// Esc menu is open, its script writes a tagged vector ten times a second: x is 1 on
// the first page, y is 1 while the game is paused, and z counts the writes. The mod
// also keeps a vector that says whether a session runs: the menus pause the game
// only while its x is 0. Without the mod nothing is found and nothing is written.
// Small tip boxes are drawn by the program alone, and no script hears them open. So
// during a session this file looks for one that holds the pause, takes that pause over
// and asks the co-op script to let go of it. See tip(). A dialog window has a script
// that says when it opens, and its pause is ended in the same way. See dialog().
#pragma once
#include "bridge.h"

namespace lt {
class Menus {
public:
    enum Kind { Nothing, Main, Esc, Map };
private:
    static constexpr float TagMain = 7643517, TagEsc = 7643617, TagMap = 7643717, TagBeat = 7643817, TagAsk = 7643917, TagDialog = 7644017, TagSession = 7743629;
    static constexpr int MaxSpots = 256, Stale = 500, MaxScans = 6;
    static constexpr size_t Chunk = 256 * 1024;
    struct Spot { uint8_t* at; float tag; float w; int64_t changed; int flips; float x; };
    // Offsets in ffxv_s.exe (Steam build 6575095): the pointer to the pause manager, and the first
    // function of a tip box that is checked. In the manager: the counter and the tip box. In the tip
    // box: a number for the open tip, -1 when none is open, and a byte that is 1 while it holds the pause.
    // At closing the program sets the number to -1, reads the byte, lowers the counter if it is 1, and clears it.
    static constexpr size_t Manager = 0x45E0090, TipMethod = 0x12B89C0, Counter = 0xF4, Tip = 0x1E8, Method = 0x58, Handle = 0x220, Holds = 0x258;
    // In the image's data section, which the scan leaves out. See Bridge.
    alignas(16) uint8_t buffer_[Chunk + 16]; Spot spots_[MaxSpots]; int count_;
    std::atomic<bool> stop_, session_, asked_; std::atomic<int> open_, top_; bool halted_, heard_; float asking_; int looks_, handle_; bool dialogOpen_, dialogNew_, forDialog_; int64_t dialogAt_, ranAt_;
    static int64_t now() { return int64_t(GetTickCount64()); }

    static bool count(float x) { return x >= 0 && x < 1048576 && x == float(int(x)); }
    static float tagOf(const Vec& v) {
        if (v.w == TagAsk) return count(v.x) && v.y == 0 && v.z == 0 ? TagAsk : 0;
        if (v.w == TagBeat || v.w == TagBeat + 1) return count(v.x) && (v.y == 0 || v.y == 1) && v.z >= 0 && v.z < 16777216 ? TagBeat : 0;
        if ((v.x != 0 && v.x != 1) || (v.y != 0 && v.y != 1) || !(v.z >= 0 && v.z < 16777216)) return 0;
        for (float t : {TagMain, TagEsc, TagMap, TagDialog}) if (v.w == t || v.w == t + 1) return t;
        return v.w == TagSession && v.y == 0 && v.z == 0 ? TagSession : 0;
    }
    // Looks at the known vectors, then deals with tips and dialogs. False when a menu that worked is gone.
    bool step() { const bool kept = sample(); tip(); return kept; }
    // A scan of the real game can take ten seconds, so the known vectors are still watched meanwhile. False as for step().
    bool scan() {
        const int64_t begin = now(); int64_t last = begin; static Spot found[MaxSpots]; int n = 0; bool kept = true;
        walkMemory(buffer_, Chunk, stop_, [&](uint8_t* from, size_t size) {
            if (now() - last >= 50) { last = now(); kept &= step(); }
            const float low = TagMain - 1, high = TagSession + 1; int lo, hi; std::memcpy(&lo, &low, 4); std::memcpy(&hi, &high, 4);
            const __m128i l = _mm_set1_epi32(lo), h = _mm_set1_epi32(hi);
            for (size_t i = 0; i + 16 <= size; i += 16) {
                const __m128i v = _mm_load_si128(reinterpret_cast<__m128i*>(buffer_ + i));
                int mask = _mm_movemask_ps(_mm_castsi128_ps(_mm_and_si128(_mm_cmpgt_epi32(v, l), _mm_cmplt_epi32(v, h))));
                for (size_t w = i; mask; w += 4, mask >>= 1) {
                    if (!(mask & 1) || w < 12 || n >= MaxSpots) continue;
                    Vec q; std::memcpy(&q, buffer_ + w - 12, 16); const float t = tagOf(q); uint8_t* at = from + w - 12;
                    if (t && !(n && found[n - 1].at == at)) found[n++] = {at, t, q.w, 0, 0, q.x};
                }
            }
        });
        std::memset(buffer_, 0, sizeof buffer_);
        for (int i = 0; i < n; i++) for (int j = 0; j < count_; j++) if (spots_[j].at == found[i].at && spots_[j].tag == found[i].tag) found[i] = spots_[j]; // it has proved itself
        std::memcpy(spots_, found, sizeof spots_); count_ = n;
        int c[7]{}; for (int i = 0; i < count_; i++) { const float t = spots_[i].tag; c[t == TagMain ? 0 : t == TagEsc ? 1 : t == TagMap ? 2 : t == TagSession ? 3 : t == TagBeat ? 4 : t == TagAsk ? 5 : 6]++; }
        log("Menu scan in %lld ms: main=%d esc=%d map=%d session=%d beat=%d ask=%d dialog=%d", static_cast<long long>(now() - begin), c[0], c[1], c[2], c[3], c[4], c[5], c[6]);
        return kept;
    }
    // Changes only a vector that is still exactly the mod's, and only its x.
    static bool put(uint8_t* at, float tag, float from, float x) {
        alignas(16) Vec was{from, 0, 0, tag}, want{x, 0, 0, tag}, seen;
        if (!(reinterpret_cast<uintptr_t>(at) & 15)) return lt_swap(at, &was, &want) == 1;
        return lt_copy(&seen, at, 16) && !std::memcmp(&seen, &was, 16) && lt_store12(at, &want) == 1;
    }
    template <class T> static bool read(const uint8_t* at, T& to) { return lt_copy(&to, at, sizeof to) != 0; }
    struct Look { uint8_t *manager, *tip; int counter, handle; };
    // The tip box that holds the pause now. Everything is checked, so another build of the game finds nothing. The counter is read first, see tip().
    static bool heldTip(Look& l) {
        const auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); uint8_t **methods = nullptr, *method = nullptr, holds = 0;
        return read(base + Manager, l.manager) && l.manager && read(l.manager + Counter, l.counter) && l.counter > 0 && read(l.manager + Tip, l.tip) && l.tip && !(reinterpret_cast<uintptr_t>(l.tip) & 7) &&
            read(l.tip + Handle, l.handle) && l.handle != -1 && read(l.tip + Holds, holds) && holds == 1 && read(l.tip, methods) && methods && read(reinterpret_cast<uint8_t*>(methods) + Method, method) && method == base + TipMethod;
    }
    // Changes the one byte from 1 to 0, and only if nothing around it changes at the same time.
    static bool takeOver(uint8_t* tip) {
        uint8_t* const at = tip + Holds; uint8_t* const line = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(at) & ~uintptr_t(15));
        alignas(16) uint8_t was[16], want[16]; if (!lt_copy(was, line, 16) || was[at - line] != 1) return false;
        std::memcpy(want, was, 16); want[at - line] = 0; return lt_swap(line, was, want) == 1;
    }
    // The permanent script's beat, if exactly one is going.
    const Spot* beating() const { const Spot* one = nullptr; for (int i = 0; i < count_; i++) if (spots_[i].tag == TagBeat && spots_[i].flips > 1 && now() - spots_[i].changed < Stale) { if (one) return nullptr; one = &spots_[i]; } return one; }
    // A tip box stops the game, and the co-op script with it. The program raised the pause counter and will lower it at
    // closing only if the tip's byte is still 1. Clear the byte, so lowering is ours to do, and ask the script to do it once.
    // Requests are numbered: the script lowers once when x is one more than the number in its beat, which then goes up. The
    // script never writes the request, because a value it kept for that would look like the request itself to the scan.
    // Once asked it is never taken back: with the byte cleared, nobody else would lower the counter.
    void ask(float x) { for (int i = 0; i < count_; i++) if (Vec v; spots_[i].tag == TagAsk && lt_copy(&v, spots_[i].at, 16) && tagOf(v) == TagAsk && v.x != x) put(spots_[i].at, TagAsk, v.x, x); }
    // A dialog window raised the counter when it opened, a moment before its script could tell. The world ran until then, so
    // the pause is the dialog's. At closing the program lowers the counter again, which does nothing at 0.
    void dialog(float number) {
        uint8_t* m = nullptr; int c = 0;
        if (read(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + Manager, m) && m && read(m + Counter, c) && c > 0) { dialogNew_ = false; forDialog_ = true; asking_ = number; ask(number); }
        else if (now() - dialogAt_ > 150) dialogNew_ = false; // one that doesn't pause
    }
    void tip() {
        int asks = 0; for (int i = 0; i < count_; i++) asks += spots_[i].tag == TagAsk;
        const Spot* const beat = beating(); Vec b; const bool heard = beat && lt_copy(&b, beat->at, 16) && tagOf(b) == TagBeat;
        if (heard != heard_) { heard_ = heard; log("Tip and dialog script: %s", heard ? "running" : "not running"); }
        if (heard && b.y == 0) ranAt_ = now();
        if (dialogNew_ && (!dialogOpen_ || !session_ || !heard || dialogAt_ - ranAt_ > 400)) dialogNew_ = false; // the world was not running, so the pause is not the dialog's
        if (asking_ > 0) {
            if (asks && !(heard && b.x == asking_) && !(heard && b.x + 1 < asking_)) return; // not answered yet, and not a new script either
            log(asks && b.x == asking_ ? "%s: the game runs on behind it" : "%s: the script went away before it answered", forDialog_ ? "Dialog" : "Tip"); asking_ = 0;
        }
        ask(0); // also the copies that no script reads
        Look l{};
        if (!session_ || !asks || !heard || !heldTip(l)) { looks_ = 0; if (dialogNew_ && asks) dialog(b.x + 1); return; }
        if (!looks_ || l.handle != handle_) { looks_ = 1; handle_ = l.handle; return; } // the same tip on two looks in a row
        if (!takeOver(l.tip)) return;
        looks_ = 0;
        // The tip may have begun to close just before that. Then the program has read a 1 and lowers the counter itself.
        if (int h = -1; !read(l.tip + Handle, h) || h == -1)
            for (const int64_t end = now() + 20; now() < end; Sleep(1)) if (int c = 0; !read(l.manager + Counter, c) || c < l.counter) { log("Tip: it closed by itself"); return; }
        asking_ = b.x + 1; forDialog_ = false; ask(asking_);
    }
    bool sample() { // false when a menu that worked is gone, as after loading a save
        const float x = session_ ? 1.f : 0.f; int64_t t = now(); int kept = 0, open = Nothing, top = Nothing; bool lost = false, wrote = false, halted = false, dialog = false;
        for (int i = 0; i < count_; i++) {
            Spot s = spots_[i]; Vec v;
            if (!lt_copy(&v, s.at, 16) || tagOf(v) != s.tag) { lost |= s.flips > 0; continue; }
            if (s.tag == TagSession) { if (v.x != x) wrote |= put(s.at, TagSession, v.x, x); }
            else if (s.tag == TagDialog) { if (v.w != s.w || v.x != s.x) { s.w = v.w; s.x = v.x; s.changed = t; } dialog |= v.x == 1 && t - s.changed < Stale; }
            else if (s.tag != TagAsk) {
                if (v.w != s.w) { s.w = v.w; s.changed = t; s.flips++; }
                if (s.tag != TagBeat && s.flips > 1 && t - s.changed < Stale) { open = s.tag == TagMain ? Main : s.tag == TagEsc ? Esc : Map; halted |= v.y == 1; if (v.x == 1 && open != Map) top = open; } // a stopped loop is a closed menu
            }
            spots_[kept++] = s;
        }
        if (dialog && !dialogOpen_) { dialogNew_ = true; dialogAt_ = t; }
        dialogOpen_ = dialog; count_ = kept; if (open != open_ || halted != halted_) log("Game menu: %s%s", open == Main ? "main" : open == Esc ? "Esc" : open == Map ? "map" : "closed", !open ? "" : halted ? ", game paused" : ", game running");
        halted_ = halted;
        open_ = open; top_ = top; if (wrote) log("Menus keep the game running: %s", x > 0 ? "yes" : "no");
        return !lost;
    }
    bool alive() const { for (int i = 0; i < count_; i++) if (spots_[i].tag != TagBeat && spots_[i].flips > 1) return true; return false; } // a menu has been open
public:
    void run() {
        int64_t next = now() + 8000, gap = 10000; int scans = 0; bool known = false;
        while (!stop_) {
            Sleep(50);
            if (asked_.exchange(false) && !(alive() && beating())) { next = now(); gap = 10000; scans = 0; }
            if (!step()) { known = false; next = now() + 5000; gap = 10000; scans = 0; }
            // The first opening may create more of the mod's vectors, so look once more after it.
            if (!known && alive()) { known = true; next = now() + 3000; scans = 0; }
            if (next && now() >= next) {
                const bool kept = scan(); scans++; next = known || scans >= MaxScans ? 0 : now() + gap; gap = std::fmin(gap * 2, 120000);
                if (!kept) { known = false; next = now() + 5000; gap = 10000; scans = 0; }
            }
        }
    }
    int open() const { return open_; }   // the game menu that is open, whatever page it shows
    int top() const { return top_; }     // the same, only while its first page shows
    void session(bool on) { if (session_.exchange(on) != on && on) asked_ = true; }
    void pretend(int kind) { open_ = top_ = kind; } // for preview.exe
};
inline Menus menus;
} // namespace lt
