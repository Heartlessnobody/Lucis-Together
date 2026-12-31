// Turns the peer's recent positions into even steps for the companion.
//
// Chasing the newest position gives uneven steps, because the two games' updates
// do not line up, and a dead zone turns a slow walk into step, stop, step, stop.
// FFXV then never settles into a walk cycle, and the feet slide. This plays the
// peer's path back a little late instead, so each step equals the peer's own.
// Port of the Trail class in src/PartyLink.cs. Change both together.
#pragma once
#include <cmath>
#include <cstdint>

namespace lt {
class Trail {
    static constexpr int Size = 8;
    static constexpr double MaxStep = 0.9, Rest = 0.6, Behind = 0.2;
    struct Point { int64_t ms; double x, z; } path[Size]; int count{};
    double render{}, delay = 60, period = 100, last{}; int64_t tickAt = -1; bool playing{}, moving{};

    static double length(double x, double z) { return std::sqrt(x * x + z * z); }
    void at(double ms, double& x, double& z) const {
        const Point& n = path[count - 1];
        x = n.x; z = n.z;
        if (count < 2) return;
        if (ms >= double(n.ms)) { // the next pose is late. Carry on briefly
            const Point& p = path[count - 2]; const double t = std::fmin(100, ms - double(n.ms)) / double(n.ms - p.ms);
            x += (n.x - p.x) * t; z += (n.z - p.z) * t; return;
        }
        int i = count - 2; while (i > 0 && double(path[i].ms) > ms) i--;
        const Point &p = path[i], &q = path[i + 1]; const double t = std::fmax(0, (ms - double(p.ms)) / double(q.ms - p.ms));
        x = p.x + (q.x - p.x) * t; z = p.z + (q.z - p.z) * t;
    }
public:
    void clear() { count = 0; playing = moving = false; last = 0; tickAt = -1; }
    void add(int64_t ms, float x, float z) {
        if (count) {
            const Point& n = path[count - 1]; const double gap = double(ms - n.ms);
            // A pause or a jump across the map is not a path to walk along.
            if (gap <= 0 || gap > 400 || length(x - n.x, z - n.z) > 0.012 * gap) { count = 0; playing = false; }
        }
        if (count == Size) { for (int i = 1; i < Size; i++) path[i - 1] = path[i]; count--; }
        path[count++] = {ms, x, z};
    }
    // offset: the smallest receive minus send time. x, z: where the companion will be
    // once the command already under way has finished. Returns false to stand still.
    bool step(int64_t now, int64_t offset, double x, double z, float& outX, float& outZ) {
        outX = outZ = 0;
        if (!count) return false;
        const double since = tickAt < 0 ? 100 : double(now - tickAt); tickAt = now;
        if (since > 0 && since <= 400) period += (since - period) * 0.1;
        // Stay just far enough behind that the next pose has usually arrived.
        const double due = double(now - offset), age = due - double(path[count - 1].ms);
        delay = std::fmax(30, std::fmin(160, std::fmax(delay - 1.5, age)));
        const double ideal = due - delay; double fromX, fromZ, toX, toZ;
        if (!playing || std::fabs(ideal - render) > 400) { render = ideal - period; playing = true; }
        at(render, fromX, fromZ);
        const double drift = ideal - render - period;
        render += period + std::fmax(-10, std::fmin(10, drift * 0.2));
        at(render, toX, toZ);

        const Point& n = path[count - 1];
        const double walkX = toX - fromX, walkZ = toZ - fromZ, walk = length(walkX, walkZ), errorX = toX - x, errorZ = toZ - z, error = length(errorX, errorZ);
        const double left = length(n.x - x, n.z - z);
        const bool quiet = count < 2 || length(n.x - path[count - 2].x, n.z - path[count - 2].z) < 0.0003 * double(n.ms - path[count - 2].ms);
        // FFXV ends every move with a stopping animation, which carries the companion
        // on by 0.41 (slow walk) to 0.58 units (run). Stop that far short. Correcting
        // a smaller error at rest would overshoot again, and he would walk to and fro.
        if (quiet && left <= (moving ? 0.4 + 0.35 * last : Rest)) { moving = false; last = 0; return false; }
        if (!quiet && !moving && walk < 0.02 && error < Rest) return false;
        double sx, sz;
        if (quiet && walk < 0.02) { // the peer stands. Close the gap without a long tail
            const double size = std::fmin(left, std::fmax(0.1, 0.4 * left));
            sx = (n.x - x) * size / left; sz = (n.z - z) * size / left;
        } else {
            // Walk a little behind the peer, so the glide at the end lands on the spot
            // instead of past it: a stop is only known one or two updates late.
            const double back = walk < 0.02 ? 0 : Behind / walk;
            sx = walkX + 0.4 * (errorX - walkX * (1 + back)); sz = walkZ + 0.4 * (errorZ - walkZ * (1 + back));
            if (sx * walkX + sz * walkZ < 0 && error < 0.6) sx = sz = 0; // ahead of the peer: wait, do not turn back
        }
        double size = length(sx, sz);
        if (!quiet && !moving && size < 0.5 * walk) return false; // still ahead: start late, but at a walk
        if (size > MaxStep) { sx *= MaxStep / size; sz *= MaxStep / size; size = MaxStep; }
        moving = true; last = size;
        if (size < 0.012) return false; // below the script's smallest move
        outX = float(sx); outZ = float(sz);
        return true;
    }
};
} // namespace lt
