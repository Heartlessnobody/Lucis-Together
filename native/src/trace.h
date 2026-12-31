// Test aid, off unless Trace=1 or Mode=moves. The mod reports the companion's
// position but not its facing. This looks in our own memory, read only, for
// copies of both actors' positions and learns where a facing sits near them: a
// place counts only if it gives the player's own yaw, which the mod does report.
// In Mode=moves it also logs the raw bytes there. Nothing here steers anything.
#pragma once
#include "memory.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <emmintrin.h>

namespace lt {
// Visits every private read/write region except thread stacks, in chunks that
// overlap by 16 bytes. buffer must be 16-byte aligned and hold chunk + 16 bytes.
// wide also visits mapped files and the data of loaded modules.
template <class Visit> uint64_t walkMemory(uint8_t* buffer, size_t chunk, const std::atomic<bool>& stop, Visit visit, bool wide = false) {
    MEMORY_BASIC_INFORMATION m{}, mine{};
    VirtualQuery(&m, &mine, sizeof mine);
    // Stacks hold short-lived copies of the same vectors. Windows puts a guard
    // page right below the committed part of every stack.
    void* stack = mine.AllocationBase;
    MEMORY_BASIC_INFORMATION self{};
    VirtualQuery(buffer, &self, sizeof self);
    uint64_t total = 0;
    for (uint8_t* at = nullptr; !stop && VirtualQuery(at, &m, sizeof m); ) {
        auto* start = static_cast<uint8_t*>(m.BaseAddress);
        uint8_t* end = start + m.RegionSize;
        if (end <= at) break;
        at = end;
        if (m.State == MEM_COMMIT && (m.Protect & PAGE_GUARD)) stack = m.AllocationBase;
        if (m.State != MEM_COMMIT || (m.Protect != PAGE_READWRITE && !(wide && m.Protect == PAGE_WRITECOPY)) ||
            (m.Type != MEM_PRIVATE && !wide) || m.AllocationBase == self.AllocationBase || m.AllocationBase == stack || m.AllocationBase == mine.AllocationBase) continue;
        for (uint8_t* a = start; a < end && !stop; a += chunk) {
            uint8_t* from = a == start ? a : a - 16;
            const size_t size = size_t((size_t(end - a) < chunk ? size_t(end - a) : chunk) + (a - from));
            if (!lt_copy(buffer, from, size)) continue;
            visit(from, size);
            total += size;
            if (total % (64ull << 20) < size) Sleep(1);
        }
    }
    return total;
}

class Tracer {
    static constexpr int MaxHits = 256, MaxPlaces = 64, MaxStreams = 256, Reach = 768; // bytes searched on each side of a position
    enum Kind { Degrees, Radians, Pair, Quaternion, Kinds };
    static constexpr int Variants = 4;
    static constexpr size_t Chunk = 256 * 1024;
    struct Place { int offset, kind, variant, votes; };
    struct Stream { uint8_t* at; Place place; };
    alignas(16) uint8_t buffer_[Chunk + 16];
    uint8_t* hits_[2][MaxHits]; int hitCount_[2];
    Stream streams_[MaxStreams]; std::atomic<int> streamCount_;
    SRWLOCK lock_; float own_[3], ownYaw_, companion_[3]; bool fed_;
    std::atomic<bool> stop_; HANDLE thread_;
    static float turn(float a) { return std::fmod(std::fmod(a, 360.f) + 540.f, 360.f) - 180.f; }
    static float apart(float a, float b) { return std::fabs(turn(a - b)); }
    // An angle, the sine and cosine in a matrix row, or a quaternion.
    static bool heading(const float* f, int kind, float& yaw) {
        if (kind == Degrees) { yaw = f[0]; return std::fabs(yaw) <= 360 && std::fabs(yaw) > 0.001f; }
        if (kind == Radians) { yaw = f[0] * 57.2957795f; return std::fabs(f[0]) <= 6.3f && std::fabs(f[0]) > 0.0001f; }
        float x = f[0], z = f[2];
        if (kind == Pair) { if (!(std::fabs(f[1]) < 0.1f && std::fabs(x * x + z * z + f[1] * f[1] - 1) < 0.003f)) return false; }
        else {
            if (!(std::fabs(f[0] * f[0] + f[1] * f[1] + f[2] * f[2] + f[3] * f[3] - 1) < 0.003f && std::fabs(f[0]) < 0.1f && std::fabs(f[2]) < 0.1f)) return false;
            x = 2 * (f[0] * f[2] + f[3] * f[1]); z = 1 - 2 * (f[0] * f[0] + f[1] * f[1]);
        }
        yaw = std::atan2(x, z) * 57.2957795f;
        return true;
    }
    static float apply(float yaw, int variant) { return turn((variant & 1 ? -yaw : yaw) + (variant & 2 ? 180.f : 0.f)); }
    void find() {
        for (int attempt = 0; attempt < 10 && !stop_; attempt++) {
            float at[2][3]{}, yaw = 0, after[2][3]{}, unused = 0;
            while (!stop_ && !snapshot(at, yaw)) Sleep(50);
            hitCount_[0] = hitCount_[1] = 0;
            const uint64_t bytes = walkMemory(buffer_, Chunk, stop_, [&](uint8_t* from, size_t size) {
                const __m128 near_ = _mm_set1_ps(0.03f), sign = _mm_set1_ps(-0.f), a = _mm_set1_ps(at[0][0]), b = _mm_set1_ps(at[1][0]);
                for (size_t i = 0; i + 16 <= size; i += 16) {
                    const __m128 v = _mm_load_ps(reinterpret_cast<float*>(buffer_ + i));
                    int mask = _mm_movemask_ps(_mm_or_ps(_mm_cmplt_ps(_mm_andnot_ps(sign, _mm_sub_ps(v, a)), near_), _mm_cmplt_ps(_mm_andnot_ps(sign, _mm_sub_ps(v, b)), near_)));
                    for (size_t p = i; mask; p += 4, mask >>= 1) {
                        if (!(mask & 1) || p + 12 > size) continue;
                        float f[3]; std::memcpy(f, buffer_ + p, 12);
                        for (int w = 0; w < 2; w++)
                            if (std::fabs(f[0] - at[w][0]) < 0.03f && std::fabs(f[1] - at[w][1]) < 2.f && std::fabs(f[2] - at[w][2]) < 0.03f && hitCount_[w] < MaxHits) hits_[w][hitCount_[w]++] = from + p;
                    }
                }
            }, true);
            std::memset(buffer_, 0, sizeof buffer_);
            if (stop_ || !snapshot(after, unused)) return;
            bool moved = apart(yaw, unused) > 1;
            for (int w = 0; w < 2; w++) for (int i = 0; i < 3; i++) moved |= std::fabs(at[w][i] - after[w][i]) > 0.01f;
            if (moved) continue; // both must stand still during the scan
            // Where, near the player's position, does the player's yaw sit?
            int places = 0, n = 0; static Place found[MaxPlaces];
            for (int i = 0; i < hitCount_[0]; i++) {
                for (int o = -Reach; o < Reach; o += 4) {
                    float f[4], y; if (!lt_copy(f, hits_[0][i] + o, 16)) continue;
                    for (int k = 0; k < Kinds; k++) if (heading(f, k, y)) for (int v = 0; v < Variants; v++) {
                        if (apart(apply(y, v), yaw) > 0.6f) continue;
                        int p = 0; while (p < places && !(found[p].offset == o && found[p].kind == k && found[p].variant == v)) p++;
                        if (p == places) { if (places == MaxPlaces) continue; found[places++] = {o, k, v, 0}; }
                        found[p].votes++;
                    }
                }
            }
            for (int p = 0; p < places; p++) {
                int fits = 0; float y = NAN;
                for (int i = 0; i < hitCount_[1]; i++) {
                    float f[4], got; if (!lt_copy(f, hits_[1][i] + found[p].offset, 16) || !heading(f, found[p].kind, got)) continue;
                    fits++; y = apply(got, found[p].variant); if (n < MaxStreams) streams_[n++] = {hits_[1][i], found[p]};
                }
                log("Facing reader: offset %d kind %d variant %d, player %d, companion %d reading %.1f", found[p].offset, found[p].kind, found[p].variant, found[p].votes, fits, y);
            }
            log("Facing reader: %llu MB, own yaw %.1f, position copies %d and %d, %d places, %d to read", static_cast<unsigned long long>(bytes >> 20), yaw, hitCount_[0], hitCount_[1], places, n);
            streamCount_ = n; break;
        }
        if (!streamCount_ && !stop_) log("Facing reader: nothing usable found. Judge turns from pictures");
    }
    bool snapshot(float at[2][3], float& yaw) {
        AcquireSRWLockShared(&lock_); const bool ok = fed_;
        std::memcpy(at[0], own_, 12); std::memcpy(at[1], companion_, 12); yaw = ownYaw_;
        ReleaseSRWLockShared(&lock_); return ok;
    }
    static DWORD WINAPI main(void* self) { auto* t = static_cast<Tracer*>(self); t->find(); t->done = true; return 0; }
public:
    std::atomic<bool> done;
    bool running() const { return thread_ != nullptr; }
    // Lives in zeroed static storage, like Bridge.
    void start() {
        stop_ = done = fed_ = false; streamCount_ = 0; InitializeSRWLock(&lock_);
        thread_ = CreateThread(nullptr, 0, main, this, 0, nullptr);
        if (thread_) SetThreadPriority(thread_, THREAD_PRIORITY_BELOW_NORMAL); else done = true;
    }
    // Raw bytes around each position copy, to look for the facing offline.
    void dump(const char* when) const {
        if (!done) return;
        for (int w = 0; w < 2; w++) for (int i = 0; i < hitCount_[w] && i < 8; i++) {
            float f[Reach / 2]; static char text[Reach / 2 * 9 + 1]; int n = 0;
            if (!lt_copy(f, hits_[w][i] - Reach, sizeof f)) continue;
            for (float v : f) { uint32_t u; std::memcpy(&u, &v, 4); n += snprintf(text + n, sizeof text - size_t(n), u ? "%x " : "0 ", u); }
            log("D %s %s %p %s", when, w ? "companion" : "player", static_cast<void*>(hits_[w][i]), text);
        }
    }
    void stop() { if (!thread_) return; stop_ = true; WaitForSingleObject(thread_, INFINITE); CloseHandle(thread_); thread_ = nullptr; }
    void feed(const float own[3], float yaw, const float companion[3]) {
        AcquireSRWLockExclusive(&lock_); std::memcpy(own_, own, 12); std::memcpy(companion_, companion, 12); ownYaw_ = yaw; fed_ = true; ReleaseSRWLockExclusive(&lock_);
    }
    // The heading most copies agree on, or NaN. `spread` counts how many agree and how many are live.
    float facing(const float companion[3], int& agree, int& live) const {
        float yaws[MaxStreams]; live = agree = 0; float best = NAN;
        for (int i = 0, n = streamCount_; i < n; i++) {
            const Stream& s = streams_[i]; float p[3], f[4], y;
            if (!lt_copy(p, s.at, 12) || !(std::fabs(p[0] - companion[0]) < 1.5f && std::fabs(p[1] - companion[1]) < 3 && std::fabs(p[2] - companion[2]) < 1.5f)
                || !lt_copy(f, s.at + s.place.offset, 16) || !heading(f, s.place.kind, y)) continue;
            yaws[live++] = apply(y, s.place.variant);
        }
        for (int i = 0; i < live; i++) { int n = 0; for (int j = 0; j < live; j++) n += apart(yaws[i], yaws[j]) < 4; if (n > agree) { agree = n; best = yaws[i]; } }
        return best;
    }
};
} // namespace lt
