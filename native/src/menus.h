// Talks to the co-op menu mod (LT-CoopMenus). While the game's main menu, map or
// Esc menu is open, its script writes a tagged vector ten times a second: x is 1 on
// the first page, y is 1 while the game is paused, and z counts the writes. The mod
// also keeps a vector that says whether a session runs: the menus pause the game
// only while its x is 0. Without the mod nothing is found and nothing is written.
#pragma once
#include "bridge.h"

namespace lt {
class Menus {
public:
    enum Kind { Nothing, Main, Esc, Map };
private:
    static constexpr float TagMain = 7643517, TagEsc = 7643617, TagMap = 7643717, TagSession = 7743629;
    static constexpr int MaxSpots = 256, Stale = 500, MaxScans = 6;
    static constexpr size_t Chunk = 256 * 1024;
    struct Spot { uint8_t* at; float tag; float w; int64_t changed; int flips; };
    // In the image's data section, which the scan leaves out. See Bridge.
    alignas(16) uint8_t buffer_[Chunk + 16]; Spot spots_[MaxSpots]; int count_;
    std::atomic<bool> stop_, session_, asked_; std::atomic<int> open_, top_; bool halted_;
    static int64_t now() { return int64_t(GetTickCount64()); }

    static float tagOf(const Vec& v) {
        if ((v.x != 0 && v.x != 1) || (v.y != 0 && v.y != 1) || !(v.z >= 0 && v.z < 16777216)) return 0;
        for (float t : {TagMain, TagEsc, TagMap}) if (v.w == t || v.w == t + 1) return t;
        return v.w == TagSession && v.y == 0 && v.z == 0 ? TagSession : 0;
    }
    void scan() {
        const int64_t begin = now(); static Spot old[MaxSpots]; const int had = count_; std::memcpy(old, spots_, sizeof old); count_ = 0;
        walkMemory(buffer_, Chunk, stop_, [this](uint8_t* from, size_t size) {
            const float low = TagMain - 1, high = TagSession + 1; int lo, hi; std::memcpy(&lo, &low, 4); std::memcpy(&hi, &high, 4);
            const __m128i l = _mm_set1_epi32(lo), h = _mm_set1_epi32(hi);
            for (size_t i = 0; i + 16 <= size; i += 16) {
                const __m128i v = _mm_load_si128(reinterpret_cast<__m128i*>(buffer_ + i));
                int mask = _mm_movemask_ps(_mm_castsi128_ps(_mm_and_si128(_mm_cmpgt_epi32(v, l), _mm_cmplt_epi32(v, h))));
                for (size_t w = i; mask; w += 4, mask >>= 1) {
                    if (!(mask & 1) || w < 12 || count_ >= MaxSpots) continue;
                    Vec q; std::memcpy(&q, buffer_ + w - 12, 16); const float t = tagOf(q); uint8_t* at = from + w - 12;
                    if (t && !(count_ && spots_[count_ - 1].at == at)) spots_[count_++] = {at, t, q.w, 0, 0};
                }
            }
        });
        std::memset(buffer_, 0, sizeof buffer_);
        for (int i = 0; i < count_; i++) for (int j = 0; j < had; j++) if (old[j].at == spots_[i].at && old[j].tag == spots_[i].tag) spots_[i] = old[j]; // it has proved itself
        int n[4]{}; for (int i = 0; i < count_; i++) n[spots_[i].tag == TagMain ? 0 : spots_[i].tag == TagEsc ? 1 : spots_[i].tag == TagMap ? 2 : 3]++;
        log("Menu scan in %lld ms: main=%d esc=%d map=%d session=%d", static_cast<long long>(now() - begin), n[0], n[1], n[2], n[3]);
    }
    // Changes only a vector that is still exactly the mod's, and only its x.
    static bool put(uint8_t* at, float x) {
        alignas(16) Vec was{1 - x, 0, 0, TagSession}, want{x, 0, 0, TagSession}, seen;
        if (!(reinterpret_cast<uintptr_t>(at) & 15)) return lt_swap(at, &was, &want) == 1;
        return lt_copy(&seen, at, 16) && !std::memcmp(&seen, &was, 16) && lt_store12(at, &want) == 1;
    }
    bool sample() { // false when a menu that worked is gone, as after loading a save
        const float x = session_ ? 1.f : 0.f; int64_t t = now(); int kept = 0, open = Nothing, top = Nothing; bool lost = false, wrote = false, halted = false;
        for (int i = 0; i < count_; i++) {
            Spot s = spots_[i]; Vec v;
            if (!lt_copy(&v, s.at, 16) || tagOf(v) != s.tag) { lost |= s.flips > 0; continue; }
            if (s.tag == TagSession) { if (v.x != x) wrote |= put(s.at, x); }
            else {
                if (v.w != s.w) { s.w = v.w; s.changed = t; s.flips++; }
                if (s.flips > 1 && t - s.changed < Stale) { open = s.tag == TagMain ? Main : s.tag == TagEsc ? Esc : Map; halted |= v.y == 1; if (v.x == 1 && open != Map) top = open; } // a stopped loop is a closed menu
            }
            spots_[kept++] = s;
        }
        count_ = kept; if (open != open_ || halted != halted_) log("Game menu: %s%s", open == Main ? "main" : open == Esc ? "Esc" : open == Map ? "map" : "closed", !open ? "" : halted ? ", game paused" : ", game running");
        halted_ = halted;
        open_ = open; top_ = top; if (wrote) log("Menus keep the game running: %s", x > 0 ? "yes" : "no");
        return !lost;
    }
    bool alive() const { for (int i = 0; i < count_; i++) if (spots_[i].flips > 1) return true; return false; }
public:
    void run() {
        int64_t next = now() + 8000, gap = 10000; int scans = 0; bool known = false;
        while (!stop_) {
            Sleep(50);
            if (asked_.exchange(false) && !alive()) { next = now(); gap = 10000; scans = 0; }
            if (!sample()) { known = false; next = now() + 5000; gap = 10000; scans = 0; }
            // The first opening may create more of the mod's vectors, so look once more after it.
            if (!known && alive()) { known = true; next = now() + 3000; scans = 0; }
            if (next && now() >= next) { scan(); scans++; next = known || scans >= MaxScans ? 0 : now() + gap; gap = std::fmin(gap * 2, 120000); }
        }
    }
    int open() const { return open_; }   // the game menu that is open, whatever page it shows
    int top() const { return top_; }     // the same, only while its first page shows
    void session(bool on) { if (session_.exchange(on) != on && on) asked_ = true; }
    void pretend(int kind) { open_ = top_ = kind; } // for preview.exe
};
inline Menus menus;
} // namespace lt
