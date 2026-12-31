// Test aid, off unless Trace=1 or Mode=moves. The mod reports the companion's
// position but not its facing. This looks in our own memory, read only, for
// copies of the actors' transforms: a layout counts only if it gives the
// player's own yaw, which the mod does report. Nothing here steers anything.
#pragma once
#include "memory.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <emmintrin.h>

namespace lt {
// Visits every private read/write region except thread stacks, in chunks that
// overlap by 16 bytes. buffer must be 16-byte aligned and hold chunk + 16 bytes.
template <class Visit> uint64_t walkMemory(uint8_t* buffer, size_t chunk, const std::atomic<bool>& stop, Visit visit) {
    MEMORY_BASIC_INFORMATION m{}, mine{};
    VirtualQuery(&m, &mine, sizeof mine);
    // Stacks hold short-lived copies of the same vectors. Windows puts a guard
    // page right below the committed part of every stack.
    void* stack = mine.AllocationBase;
    uint64_t total = 0;
    for (uint8_t* at = nullptr; !stop && VirtualQuery(at, &m, sizeof m); ) {
        auto* start = static_cast<uint8_t*>(m.BaseAddress);
        uint8_t* end = start + m.RegionSize;
        if (end <= at) break;
        at = end;
        if (m.State == MEM_COMMIT && (m.Protect & PAGE_GUARD)) stack = m.AllocationBase;
        if (m.State != MEM_COMMIT || m.Protect != PAGE_READWRITE || m.Type != MEM_PRIVATE ||
            m.AllocationBase == stack || m.AllocationBase == mine.AllocationBase) continue;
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
    static constexpr int MaxHits = 4096, MaxStreams = 64, Layouts = 5, Variants = 4;
    static constexpr size_t Chunk = 256 * 1024;
    struct Stream { uint8_t* at; int layout, variant; };
    alignas(16) uint8_t buffer_[Chunk + 16];
    uint8_t* hits_[2][MaxHits]; int hitCount_[2];
    Stream streams_[MaxStreams]; std::atomic<int> streamCount_;
    SRWLOCK lock_; float own_[3], ownYaw_, companion_[3]; bool fed_;
    std::atomic<bool> stop_; HANDLE thread_;
    static float turn(float a) { return std::fmod(std::fmod(a, 360.f) + 540.f, 360.f) - 180.f; }
    static float apart(float a, float b) { return std::fabs(turn(a - b)); }
    // Layouts: a 4x4 matrix with the position in its last row, or a quaternion
    // 16 or 32 bytes before or after the position.
    static bool heading(const uint8_t* at, int layout, float& yaw) {
        float x, z;
        if (layout == 0) {
            float r[12]; if (!lt_copy(r, at - 48, sizeof r)) return false;
            for (int i = 0; i < 3; i++) if (!(std::fabs(r[i * 4] * r[i * 4] + r[i * 4 + 1] * r[i * 4 + 1] + r[i * 4 + 2] * r[i * 4 + 2] - 1) < 0.01f)) return false;
            if (!(std::fabs(r[0] * r[8] + r[1] * r[9] + r[2] * r[10]) < 0.01f)) return false;
            x = r[8]; z = r[10];
        } else {
            static constexpr int offset[] = {0, 16, -16, 32, -32};
            float q[4]; if (!lt_copy(q, at + offset[layout], sizeof q)) return false;
            if (!(std::fabs(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] - 1) < 0.002f)) return false;
            x = 2 * (q[0] * q[2] + q[3] * q[1]); z = 1 - 2 * (q[0] * q[0] + q[1] * q[1]);
        }
        if (x * x + z * z < 0.25f) return false;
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
                const __m128 near_ = _mm_set1_ps(0.004f), sign = _mm_set1_ps(-0.f), a = _mm_set1_ps(at[0][0]), b = _mm_set1_ps(at[1][0]);
                for (size_t i = 0; i + 16 <= size; i += 16) {
                    const __m128 v = _mm_load_ps(reinterpret_cast<float*>(buffer_ + i));
                    int mask = _mm_movemask_ps(_mm_or_ps(_mm_cmplt_ps(_mm_andnot_ps(sign, _mm_sub_ps(v, a)), near_), _mm_cmplt_ps(_mm_andnot_ps(sign, _mm_sub_ps(v, b)), near_)));
                    for (size_t p = i; mask; p += 4, mask >>= 1) {
                        if (!(mask & 1) || p + 12 > size) continue;
                        float f[3]; std::memcpy(f, buffer_ + p, 12);
                        for (int w = 0; w < 2; w++)
                            if (std::fabs(f[0] - at[w][0]) < 0.004f && std::fabs(f[1] - at[w][1]) < 0.3f && std::fabs(f[2] - at[w][2]) < 0.004f && hitCount_[w] < MaxHits) hits_[w][hitCount_[w]++] = from + p;
                    }
                }
            });
            std::memset(buffer_, 0, sizeof buffer_);
            if (stop_ || !snapshot(after, unused)) return;
            bool moved = apart(yaw, unused) > 1;
            for (int w = 0; w < 2; w++) for (int i = 0; i < 3; i++) moved |= std::fabs(at[w][i] - after[w][i]) > 0.01f;
            if (moved) continue; // both must stand still during the scan
            int score[Layouts][Variants]{}, total[Layouts]{};
            for (int i = 0; i < hitCount_[0]; i++) for (int l = 0; l < Layouts; l++) {
                float y; if (!heading(hits_[0][i], l, y)) continue;
                total[l]++;
                for (int v = 0; v < Variants; v++) if (apart(apply(y, v), yaw) < 1.5f) score[l][v]++;
            }
            int n = 0;
            for (int l = 0; l < Layouts; l++) {
                int best = 0; for (int v = 1; v < Variants; v++) if (score[l][v] > score[l][best]) best = v;
                if (score[l][best]) for (int i = 0; i < hitCount_[1] && n < MaxStreams; i++) { float y; if (heading(hits_[1][i], l, y)) streams_[n++] = {hits_[1][i], l, best}; }
                log("Facing reader: layout %d, player transforms %d, match %d as variant %d", l, total[l], score[l][best], best);
            }
            log("Facing reader: %llu MB, own yaw %.1f, position copies %d and %d, companion transforms %d", static_cast<unsigned long long>(bytes >> 20), yaw, hitCount_[0], hitCount_[1], n);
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
    void stop() { if (!thread_) return; stop_ = true; WaitForSingleObject(thread_, INFINITE); CloseHandle(thread_); thread_ = nullptr; }
    void feed(const float own[3], float yaw, const float companion[3]) {
        AcquireSRWLockExclusive(&lock_); std::memcpy(own_, own, 12); std::memcpy(companion_, companion, 12); ownYaw_ = yaw; fed_ = true; ReleaseSRWLockExclusive(&lock_);
    }
    // The heading most copies agree on, or NaN. `spread` counts how many agree and how many are live.
    float facing(const float companion[3], int& agree, int& live) const {
        float yaws[MaxStreams]; live = agree = 0; float best = NAN;
        for (int i = 0, n = streamCount_; i < n; i++) {
            const Stream& s = streams_[i]; float p[3], y;
            if (!lt_copy(p, s.at, 12) || !(std::fabs(p[0] - companion[0]) < 1.5f && std::fabs(p[1] - companion[1]) < 3 && std::fabs(p[2] - companion[2]) < 1.5f) || !heading(s.at, s.layout, y)) continue;
            yaws[live++] = apply(y, s.variant);
        }
        for (int i = 0; i < live; i++) { int n = 0; for (int j = 0; j < live; j++) n += apart(yaws[i], yaws[j]) < 4; if (n > agree) { agree = n; best = yaws[i]; } }
        return best;
    }
};
} // namespace lt
