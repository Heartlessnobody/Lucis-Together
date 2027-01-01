// Lucis Together LT19 peer link and movement rules.
// Wire format and movement decisions match src/PartyLink.cs and src/Pose.cs, so
// this DLL can play against the desktop overlay, 1.9.1 or newer.
#pragma once
#include "travel.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "share.h"
#include "trail.h"
#include "ui_status.h"

namespace lt {
struct Vec { float x, y, z, w; };
struct Pose {
    int64_t ms; int32_t seq; bool battle;
    float a[6];                       // x y z pitch yaw roll
};
constexpr float Face = 999997, Hold = 999998, JoinRequest = 999999;
// Above PlaceLow a command puts the companion at an absolute x and z, at height y - PlaceBase.
constexpr float PlaceLow = 1000000, PlaceBase = 1020000;

// C# floats widen to double around Math.*; mirror that where it matters.
inline float wrap(float angle) { return std::fmod(std::fmod(angle, 360.f) + 540.f, 360.f) - 180.f; }
inline bool vertical(float id) { return id >= 1.5f && id <= 2.5f; }

// ---- peer motion ----------------------------------------------------------
// The freshest peer pose and what to do about it. Port of PartyLink.Track and
// PartyLink.Move. Time is passed in so tests can replay it exactly.
class Motion {
    // The script ends each turn after 0.098 s, which moves the companion only part
    // of the way. Repeat it for Turn updates after the peer's yaw changes.
    static constexpr int Turn = 20;
    float lastYaw = NAN; int still{}, turning{};
    Trail path; int64_t offset = INT64_MAX;
    // Jumps. Slopes rise in proportion to ground covered. A jump rises faster.
    // In the game a vertical command sets an upward speed and normal gravity then
    // acts, so a jump is one push, sized for the peak the peer is heading for.
    // Steering the height on every update overshoots badly.
    static constexpr float Gravity = 25, Highest = 1.7f;
    // Recorded: the player rises about 1.5 and is down again within 0.7 s. With
    // Earth's 9.8 every jump looked like it was heading for more than two units.
    float floorY{}, leap{}; int grounded{}; bool rising{}, airborne{}, measure{}; int64_t airborneAt{}; // leap: peak to reach, 0 for none
    int64_t flight = -1; float ground{}, top{}, goal{}; int lowered{};                       // the companion's own jump
    bool paired{}; // only a companion already following the peer is held through a gap
    float trend = NAN; int64_t trendAt{}; const char* way = "";

    void track(const Pose& q, int64_t now) {
        const int64_t gap = valid ? q.ms - other.ms : 0;
        path.add(q.ms, q.a[0], q.a[2]);
        // Smallest receive minus send time seen lately, rising slowly with clock drift.
        const int64_t seen = now - q.ms;
        offset = offset == INT64_MAX || seen - offset > 2000 ? seen : offset + 1 < seen ? offset + 1 : seen;
        watchHeight(q, gap);
    }
    void watchHeight(const Pose& q, int64_t gap) {
        const float y = q.a[1];
        if (gap <= 0 || gap > 400 || q.battle) { floorY = y; grounded = 0; rising = airborne = false; return; }
        if (airborne) {
            if (measure) {
                // The first rising sample may include time on the ground. This one
                // is all flight, so its speed tells how high the jump will go.
                measure = false;
                const float speed = std::fmax(0.f, (y - other.a[1]) * 1000 / float(gap) - Gravity * float(gap) / 2000);
                leap = std::fmax(0.3f, std::fmin(Highest, std::fmax(y, other.a[1]) - floorY + speed * speed / (2 * Gravity)));
            }
            if (y - floorY > 0.07f && q.ms - airborneAt < 1300) return;
            airborne = rising = false; grounded = 0;
        }
        const float dx = q.a[0] - other.a[0], dz = q.a[2] - other.a[2], dy = y - other.a[1], run = std::sqrt(dx * dx + dz * dz);
        if (!(dy > 0.03f * float(gap) / 100 && dy > 0.5f * run)) { grounded++; rising = false; return; }
        if (!rising) floorY = other.a[1];
        rising = true;
        if (grounded >= 2 && y - floorY > 0.16f && y - floorY < 1.6f) {
            airborne = measure = true; airborneAt = q.ms;
        }
    }
    void fly(const Pose& replica, int64_t now) {
        if (flight < 0) return;
        const float up = replica.a[1] - ground;
        top = std::fmax(top, up);
        if (now - flight < 350 || (up > 0.1f && now - flight < 2500)) return;
        // The push needed depends on frame rate. Learn it from the height reached, but not
        // from a small hop or a blocked jump: those made the next real jump far too high.
        if (goal >= 0.6f && top > 0.4f * goal) kick = std::fmax(0.1f, std::fmin(0.35f, kick * std::fmax(0.6f, std::fmin(1.6f, std::sqrt(goal / top)))));
        flight = -1;
    }
    // Far apart. The companion follows the peer anywhere the game keeps loaded, and
    // is a normal party member beyond that. One that is stuck or a long way behind is
    // placed beside the peer. After three failures the game's AI has it for a while.
    int64_t checkAt = -1, nearAt = -1, placedAt = -1, retryAt = -1, strayAt = -1;
    float markX{}, markZ{}; int stuck{}, tries{}; bool placing{}, strayed{};
    void release() {
        if (paired) { strayed = true; strayAt = -1; }
        forget(); paired = placing = false; flight = -1; stuck = 0; checkAt = nearAt = placedAt = -1;
    }
    static bool placed(const float* prior) { return prior && prior[1] > PlaceLow; }
    // Leaves the companion to the game. If the game has not brought a far one back
    // after a while, place it behind the player once.
    bool leave(const Pose& local, const Pose& replica, const float* prior, int64_t now, float out[3]) {
        release();
        const float x = replica.a[0] - local.a[0], z = replica.a[2] - local.a[2];
        if (!strayed) return false;
        if (x * x + z * z <= 625 || placed(prior)) { strayed = false; return false; }
        if (strayAt < 0) strayAt = now;
        if (!canPlace || local.battle || now - strayAt < 8000) return false;
        const double yaw = local.a[4] * Pi / 180;
        return give(out, local.a[0] - 1.5f * float(std::sin(yaw)), PlaceBase + local.a[1], local.a[2] - 1.5f * float(std::cos(yaw)));
    }
    static bool give(float out[3], float x, float y, float z) { out[0] = x; out[1] = y; out[2] = z; return true; }
    static bool lift(float out[3], float x, float dy, float z) { return give(out, x, 2 + std::fmax(-0.5f, std::fmin(0.5f, dy)), z); }
    // Left and right are not named: the game's axis handedness is unchecked.
    void directions(const Pose& local, int64_t now) {
        const float dx = other.a[0] - local.a[0], dz = other.a[2] - local.a[2], up = other.a[1] - local.a[1];
        const float far_ = std::sqrt(dx * dx + dz * dz);
        if (std::isnan(trend)) { trend = far_; trendAt = now; way = ""; }
        else if (now - trendAt >= 1000) {
            way = far_ < trend - 0.5f ? ", closer" : far_ > trend + 0.5f ? ", farther" : "";
            trend = far_; trendAt = now;
        }
        const char* side = "";
        if (far_ > 3) {
            const double yaw = local.a[4] * Pi / 180, facing = (dx * std::sin(yaw) + dz * std::cos(yaw)) / far_;
            side = facing > 0.85 ? " ahead" : facing > 0.3 ? " ahead, to one side" : facing > -0.3 ? " to one side"
                 : facing > -0.85 ? " behind, to one side" : " behind you";
        }
        char height[32] = "";
        if (std::fabs(up) > 3) snprintf(height, sizeof height, ", %.0f %s", std::round(std::fabs(up)), up > 0 ? "up" : "down");
        snprintf(away, sizeof away, "Friend %.0f units%s%s%s", std::round(far_), side, height, way);
    }
    static constexpr double Pi = 3.14159265358979323846;
    int64_t last = -10000;
public:
    static constexpr int Fresh = 400, Keep = 1200; // release the companion only after Keep
    Pose other{}; bool valid{};
    const char* gait = "Idle"; char away[96]{};
    bool jumps = true, turns = true;           // Jumps=0 and Turns=0 in the ini switch these off
    enum class State { Following, CatchingUp, Apart, Blocked } follow = State::Following;
    bool fresh{};                              // someone just changed character: put the companion in place at once
    bool canPlace{};                           // the installed script has the place command
    bool holds{}, farFight{};                  // holds: the script keeps hold of him in a battle. farFight: it does so now
    float reach = 1900;                        // tested to 1980: how far from the player the companion may go
    float limit = 1e9f; int64_t limitAt{};     // where the ground ran out. Forgotten after two minutes
    float kick = 0.25f;                        // upward command for a one-unit jump
    enum Air { Follow, Coast, Straight } air = Follow; // horizontal control in flight; the others are for Mode=moves
    bool connected(int64_t now) const { return valid && now - last < Fresh; }
    bool holding(int64_t now) const { return !connected(now) && valid && now - last < Keep; }
    void forget() {
        lastYaw = NAN; still = 0; gait = "Idle"; path.clear(); leap = 0; grounded = 0; rising = false;
    }
    void drop() { valid = false; forget(); }
    void newCompanion() { release(); strayed = false; tries = 0; retryAt = -1; limit = 1e9f; fresh = true; }         // another character now stands in for the peer
    // Returns true when this pose ends an interruption.
    bool receive(const Pose& q, int64_t now, bool first) {
        const bool resumed = !connected(now) && !first;
        if (resumed && !holding(now)) forget();
        track(q, now); other = q; valid = true; last = now;
        return resumed;
    }
    // Returns false when the companion must be left to the game.
    bool move(const Pose& local, const Pose& replica, int seq, const float* prior, int64_t now, float out[3]) {
        away[0] = 0;
        fly(replica, now);
        // In this game's own battle his AI fights beside the player, unless the friend is far off. Then the
        // game would call him over from any distance, so keep hold of him. src/PartyLink.cs never does.
        const float gapX = other.a[0] - local.a[0], gapZ = other.a[2] - local.a[2], gap = gapX * gapX + gapZ * gapZ;
        farFight = local.battle && holds && valid && gap > (farFight ? 25.f * 25 : 40.f * 40);
        if (local.battle && !farFight) return leave(local, replica, prior, now, out);
        if (holding(now) && paired) {
            gait = "Holding"; still = 0; lastYaw = NAN; leap = 0;
            return give(out, 0, Hold, 0);
        }
        // The friend's battle is in their game, not in this one. Let go of the companion here
        // and the game pulls him back to this player, hundreds of units away.
        if (!connected(now)) return leave(local, replica, prior, now, out);
        float x = other.a[0] - replica.a[0], z = other.a[2] - replica.a[2];
        const float dx = other.a[0] - local.a[0], dz = other.a[2] - local.a[2];
        if (now - limitAt > 120000) limit = 1e9f;
        const float edgeAt = std::fmin(reach, limit), edge = follow == State::Apart ? edgeAt * 0.85f : edgeAt;
        if (dx * dx + dz * dz > edge * edge) {
            follow = State::Apart; retryAt = -1; tries = 0; directions(local, now);
            return leave(local, replica, prior, now, out);
        }
        const float lag = x * x + z * z, drop = std::fabs(other.a[1] - replica.a[1]), most = canPlace ? 12.f : 40.f;
        if (placing && placed(prior)) { placing = false; placedAt = now; tries++; }
        if (lag < 25 && drop <= 2.8f) { if (nearAt < 0) nearAt = now; else if (now - nearAt > 3000) tries = 0; } else nearAt = -1;
        const bool behind = lag > 2.25f || drop > 2.8f, settling = placedAt >= 0 && now - placedAt < 600;
        if (!behind) { stuck = 0; checkAt = -1; }
        else if (checkAt < 0) { checkAt = now; markX = replica.a[0]; markZ = replica.a[2]; }
        else if (now - checkAt >= 1000) {
            const float mx = replica.a[0] - markX, mz = replica.a[2] - markZ;
            stuck = mx * mx + mz * mz < 1 || drop > 12 ? stuck + 1 : 0; // or falling: no ground under him
            checkAt = now; markX = replica.a[0]; markZ = replica.a[2];
        }
        if (settling || (lag <= 9 && drop <= 2.8f)) fresh = false; // a few steps off: he walks, as a jump would show
        const bool lost = !settling && (placing || (fresh && canPlace) || lag > most * most || (tries > 0 && drop > 12) || stuck >= (canPlace ? 2 : 10));
        if (now < retryAt || (lost && (!canPlace || tries >= 3))) {
            if (now >= retryAt) {
                retryAt = now + 10000;
                const float d = std::sqrt(dx * dx + dz * dz);
                if (d > 100) { limit = d * 0.9f; limitAt = now; } // probably not loaded that far out
            }
            tries = 0; follow = State::Blocked; snprintf(away, sizeof away, "Companion can't reach your friend yet");
            return leave(local, replica, prior, now, out);
        }
        trend = NAN; paired = true; strayed = false;
        if (settling || (lost && !airborne)) {
            follow = State::CatchingUp; gait = "Placing"; still = 0; lastYaw = NAN; leap = 0; flight = -1; stuck = 0; checkAt = -1;
            if (settling) return give(out, 0, Hold, 0);
            placing = true;
            return give(out, other.a[0], PlaceBase + other.a[1], other.a[2]);
        }
        follow = lag > 9 || drop > 2.8f ? State::CatchingUp : State::Following;
        const bool under = prior && prior[1] > 0 && prior[1] < Face; // a move is still under way
        const bool go = path.step(now, offset, double(replica.a[0]) + (under ? prior[0] : 0), double(replica.a[2]) + (under ? prior[2] : 0), x, z);
        if (leap > 0 && flight < 0 && jumps) {
            goal = leap; leap = top = 0; lowered = 0; flight = now; ground = replica.a[1];
            gait = "Air"; still = 0; lastYaw = NAN;
            const float side = air == Straight ? 0 : 1;
            return lift(out, x * side, kick * std::sqrt(goal), z * side);
        }
        leap = 0;
        // Gravity lands the companion. Help only if it is still up long after.
        if (flight >= 0 && now - flight > 1500 && lowered < 4 && !(prior && vertical(prior[1]))) {
            lowered++; gait = "Air";
            return lift(out, x, -0.3f, z);
        }
        if (flight >= 0 && (!go || air != Follow)) { gait = "Air"; still = 0; return give(out, 0, Hold, 0); }
        if (go) {
            still = 0; lastYaw = NAN; gait = x * x + z * z > 0.3f ? "Fast" : "Moving";
            return give(out, x, float(10 + seq % 990000), z);
        }
        gait = "Idle";
        const float yaw = wrap(other.a[4]);
        if (++still >= 3 && (std::isnan(lastYaw) || std::fabs(wrap(yaw - lastYaw)) >= 6)) { lastYaw = yaw; turning = Turn; }
        if (still >= 3 && turning > 0 && turns) {
            turning--;
            const double angle = yaw * Pi / 180;
            return give(out, 0.5f * float(std::sin(angle)), Face, 0.5f * float(std::cos(angle)));
        }
        return give(out, 0, Hold, 0);
    }
};

// ---- invites ------------------------------------------------------------
inline bool privateAddress(uint32_t networkOrder) {
    const uint32_t ip = ntohl(networkOrder);
    const uint8_t a = uint8_t(ip >> 24), b = uint8_t(ip >> 16);
    return ip == 0x7F000001 || a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31) ||
           (a == 100 && b >= 64 && b <= 127);
}
inline void encodeKey(const uint8_t key[16], char out[25]) {
    static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int n = 0;
    for (int i = 0; i < 16; i += 3) {
        const int left = 16 - i;
        const uint32_t v = key[i] << 16 | (left > 1 ? key[i + 1] << 8 : 0) | (left > 2 ? key[i + 2] : 0);
        out[n++] = set[v >> 18]; out[n++] = set[v >> 12 & 63];
        out[n++] = left > 1 ? set[v >> 6 & 63] : '='; out[n++] = left > 2 ? set[v & 63] : '=';
    }
    out[n] = 0;
}
inline bool decodeKey(const char* s, uint8_t key[16]) {
    if (std::strlen(s) != 24 || s[22] != '=' || s[23] != '=') return false;
    uint32_t bits = 0; int have = 0, n = 0;
    for (int i = 0; i < 22; i++) {
        const char c = s[i];
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 :
                      c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) return false;
        bits = bits << 6 | uint32_t(v); have += 6;
        if (have >= 8) { have -= 8; if (n < 16) key[n++] = uint8_t(bits >> have); }
    }
    return n == 16;
}
// LTX-<private IPv4>-<base64 key>
inline bool decodeInvite(const char* text, uint32_t& address, uint8_t key[16]) {
    char ip[16]{};
    if (std::strncmp(text, "LTX-", 4)) return false;
    const char* dash = std::strchr(text + 4, '-');
    if (!dash || dash - text - 4 > 15) return false;
    std::memcpy(ip, text + 4, size_t(dash - text - 4));
    in_addr a{};
    if (inet_pton(AF_INET, ip, &a) != 1 || !privateAddress(a.s_addr)) return false;
    address = a.s_addr;
    return decodeKey(dash + 1, key);
}

// The shared fight's state, see fight.h. Sent beside the pose in its own signed
// message, which players without it reject and ignore.
struct FightMsg {
    enum Stage : uint8_t { None, Loading, Alive, Dead, Ended }; // Ended: called off, not beaten
    uint32_t round; uint8_t stage, asks;
    float dealt, most;
    float place[3], enemy[3];          // where it appears (host), where it is now
    float yaw, motion;                 // where it faces, and the number of its last motion
    uint8_t target;                    // the party member it goes for, 1 to 4, or 0
};

// The game's own enemies, see herd.h. The same kind of message as the fight's.
struct HerdFoe {
    enum Stage : uint8_t { None, Alive, Dead, Gone };   // Gone: the game took it away, nobody beat it
    uint16_t key; uint8_t stage; float character, spot[3], dealt, most;
};
struct HerdMsg { static constexpr int Count = 8; HerdFoe foe[Count]; };
// The host's clock, see clock.h. Only the host sends it, in a signed message of its own.
struct ClockMsg { float hour, day; };
// Where the host's four party members stand, by the game's player numbers. The guest's game
// keeps the ones nobody plays at the same places. Players without this reject and ignore it.
struct GroupMsg { int32_t seq; int64_t ms; uint8_t here; bool battle; float at[4][4]; }; // here: one bit for each who is present. at: x, y, z, facing

// ---- authenticated UDP ----------------------------------------------------
// Who a player is. Sent beside the pose about once a second and at each change, in a message of its
// own size, which 1.9.1 and older DLLs drop. Nothing depends on it arriving.
// character: the one this player controls now, 0 to 3 as in characterName().
// wants: the one they asked for, equal to character when not switching. 255: unknown.
// While this player's game stands still, as in a menu or while loading, wants is Away.
// Bye: this player left on purpose. It is the last message of a session.
// Versions that do not know Away or Bye read them as unknown.
// Where a player is, in one more small message. Older versions drop it by its size.
struct Info { char name[48] = ""; uint8_t character = 255, wants = 255; bool away = false, left = false; static constexpr uint8_t Away = 254, Bye = 253; };

class Link {
    static constexpr uint32_t InfoMagic = 0x3149544c;           // "LTI1"
    static constexpr int InfoSize = 123, InfoSigned = 91;
    static constexpr uint32_t WhereMagic = 0x3157544c;          // "LTW1"
    static constexpr int WhereSize = 74, WhereSigned = 42;
    static constexpr uint32_t NoteMagic = 0x3153544c, PieceMagic = 0x3143544c; // "LTS1" and "LTC1", see share.h
    static constexpr int NoteSize = 118, NoteSigned = 86, PieceSize = 1103, PieceSigned = 1071;
    static constexpr uint32_t Magic = 0x3931544c, PoseMagic = 0x31544c50;
    static constexpr int Size = 114, Signed = 82;
    static constexpr uint32_t FightMagic = 0x3243544c; // LTC2
    static constexpr int FightSize = 124, FightSigned = 92;
    static constexpr uint32_t HerdMagic = 0x3343544c; // LTC3
    static constexpr int HerdFoeSize = 27, HerdSigned = 44 + HerdMsg::Count * HerdFoeSize, HerdSize = HerdSigned + 32;
    int32_t herdSent_{}, herdReceived_{};
    static constexpr uint32_t ClockMagic = 0x3157544c; // LTW1
    static constexpr int ClockSize = 84, ClockSigned = 52;
    static constexpr uint32_t GroupMagic = 0x3150544c; // LTP1
    static constexpr int GroupSize = 148, GroupSigned = 116;
    static constexpr u_short Port = 41771;
    SOCKET socket_ = INVALID_SOCKET;
    sockaddr_in endpoint_{};
    bool haveEndpoint_{}, client_{};
    BCRYPT_ALG_HANDLE alg_{};
    uint8_t key_[16]{}, nonce_[16]{}, remote_[16]{};
    int32_t received_{}, sent_{}, infoReceived_{}, whereReceived_{}, noteReceived_{}, fightReceived_{}, fightSent_{}, groupReceived_{}, groupSent_{}, clockReceived_{}, clockSent_{}; uint8_t said_[2]{255, 255};
    int64_t stamp_[16]{};
    // How many updates old an acknowledgement may be. Must stay below 16.
    static constexpr int Window = 12;
    static int64_t now() { return int64_t(GetTickCount64()); }

    bool sign(const uint8_t* data, uint8_t out[32], int length = Signed) {
        BCRYPT_HASH_HANDLE h{};
        if (BCryptCreateHash(alg_, &h, nullptr, 0, key_, 16, 0) < 0) return false;
        const bool ok = BCryptHashData(h, const_cast<uint8_t*>(data), ULONG(length), 0) >= 0 &&
                        BCryptFinishHash(h, out, 32, 0) >= 0;
        BCryptDestroyHash(h);
        return ok;
    }
    bool pack(const Pose& p, uint8_t b[Size]) {
        std::memset(b, 0, Size);
        std::memcpy(b, &Magic, 4); b[4] = client_; b[5] = p.battle;
        std::memcpy(b + 6, remote_, 16); std::memcpy(b + 22, &received_, 4);
        std::memcpy(b + 26, &PoseMagic, 4); std::memcpy(b + 30, nonce_, 16);
        std::memcpy(b + 46, &p.seq, 4); std::memcpy(b + 50, &p.ms, 8); std::memcpy(b + 58, p.a, 24);
        return sign(b, b + Signed);
    }
    // Tied to both sides' session numbers, so an old recording is refused.
    bool packInfo(uint8_t b[InfoSize]) {
        const uint8_t zero[16]{};
        if (!std::memcmp(remote_, zero, 16)) return false;
        std::memset(b, 0, InfoSize);
        std::memcpy(b, &InfoMagic, 4); b[4] = client_; std::memcpy(b + 5, remote_, 16); std::memcpy(b + 21, nonce_, 16);
        std::memcpy(b + 37, &sent_, 4); b[41] = me.character; b[42] = me.wants; std::memcpy(b + 43, me.name, 48);
        return sign(b, b + InfoSigned, InfoSigned);
    }
    bool acceptInfo(const uint8_t* b) {
        uint8_t mac[32]; uint32_t magic; int32_t seq;
        if (!sign(b, mac, InfoSigned)) return false;
        int bad = 0;
        for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[InfoSigned + i];
        std::memcpy(&magic, b, 4); std::memcpy(&seq, b + 37, 4);
        if (bad || magic != InfoMagic || (b[4] != 0) == client_ || std::memcmp(b + 5, nonce_, 16) || std::memcmp(b + 21, remote_, 16) || seq <= infoReceived_) return false;
        infoReceived_ = seq; friendKnown = true; other.character = b[41] < 4 ? b[41] : 255; other.wants = b[42] < 4 ? b[42] : 255; other.away = b[42] == Info::Away;
        if (b[42] == Info::Bye) { other.left = true; if (seq > received_) received_ = seq; motion.drop(); } // and refuse their late packets
        cleanName(reinterpret_cast<const char*>(b + 43), 48, other.name);
        return true;
    }
    bool packWhere(uint8_t b[WhereSize]) {
        const uint8_t zero[16]{};
        if (!std::memcmp(remote_, zero, 16)) return false;
        std::memset(b, 0, WhereSize);
        std::memcpy(b, &WhereMagic, 4); b[4] = client_; std::memcpy(b + 5, remote_, 16); std::memcpy(b + 21, nonce_, 16);
        std::memcpy(b + 37, &sent_, 4); b[41] = uint8_t(where);
        return sign(b, b + WhereSigned, WhereSigned);
    }
    bool acceptWhere(const uint8_t* b) {
        uint8_t mac[32]; uint32_t magic; int32_t seq;
        if (!sign(b, mac, WhereSigned)) return false;
        int bad = 0;
        for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[WhereSigned + i];
        std::memcpy(&magic, b, 4); std::memcpy(&seq, b + 37, 4);
        if (bad || magic != WhereMagic || (b[4] != 0) == client_ || std::memcmp(b + 5, nonce_, 16) || std::memcmp(b + 21, remote_, 16) || seq <= whereReceived_) return false;
        whereReceived_ = seq; friendWhere = b[41] <= uint8_t(Where::Title) ? Where(b[41]) : Where::Unknown;
        return true;
    }
    // Every message besides the pose starts alike and is tied to both sides' session numbers.
    void head(uint8_t* b, uint32_t magic) { std::memcpy(b, &magic, 4); b[4] = client_; std::memcpy(b + 5, remote_, 16); std::memcpy(b + 21, nonce_, 16); }
    bool ours(const uint8_t* b, uint32_t magic, int length) {
        uint8_t mac[32]; uint32_t m; std::memcpy(&m, b, 4);
        if (m != magic || !sign(b, mac, length)) return false;
        int bad = 0;
        for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[length + i];
        return !bad && (b[4] != 0) != client_ && !std::memcmp(b + 5, nonce_, 16) && !std::memcmp(b + 21, remote_, 16);
    }
    void post(const uint8_t* b, int size) {
        if (client_) send(socket_, reinterpret_cast<const char*>(b), size, 0);
        else sendto(socket_, reinterpret_cast<const char*>(b), size, 0, reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
    }
    // Asks, answers and progress of a shared save. Older versions drop these by their size.
    void talk() {
        const uint8_t zero[16]{}; Note n; uint8_t b[NoteSize]{};
        if (!std::memcmp(remote_, zero, 16) || !connected() || !share.next(client_, now(), n) || (n.kind != Note::Need && sent_ % 3)) return;
        head(b, NoteMagic); std::memcpy(b + 37, &sent_, 4); b[41] = n.kind; std::memcpy(b + 42, &n.id, 4); std::memcpy(b + 46, &n.size, 4); std::memcpy(b + 50, &n.base, 4); std::memcpy(b + 54, n.bits, 32);
        if (sign(b, b + NoteSigned, NoteSigned)) post(b, NoteSize);
    }
    bool acceptNote(const uint8_t* b) {
        int32_t seq; std::memcpy(&seq, b + 37, 4);
        if (!ours(b, NoteMagic, NoteSigned) || seq <= noteReceived_ || b[41] > Note::NoSave) return false;
        noteReceived_ = seq; Note n; n.kind = Note::Kind(b[41]); std::memcpy(&n.id, b + 42, 4); std::memcpy(&n.size, b + 46, 4); std::memcpy(&n.base, b + 50, 4); std::memcpy(n.bits, b + 54, 32);
        share.heard(client_, n);
        if (client_ || n.kind != Note::Need || n.base > Share::Most / Share::Piece) return true;
        uint8_t c[PieceSize]; int count = 0;
        for (uint32_t i = 0; i < uint32_t(Share::Span) && count < Share::AtOnce; i++) {
            const uint32_t at = n.base + i;
            if (!(n.bits[i / 8] >> i % 8 & 1) || !share.piece(n.id, at, c + 47)) continue;
            head(c, PieceMagic); std::memcpy(c + 37, &n.id, 4); std::memcpy(c + 41, &at, 4); c[45] = c[46] = 0; count++;
            if (sign(c, c + PieceSigned, PieceSigned)) post(c, PieceSize);
        }
        return true;
    }
    bool acceptPiece(const uint8_t* b) {
        uint32_t id, at; std::memcpy(&id, b + 37, 4); std::memcpy(&at, b + 41, 4);
        if (!client_ || !ours(b, PieceMagic, PieceSigned)) return false;
        share.arrived(id, at, b + 47); return true;
    }
    bool accept(const uint8_t* b, int size) {
        uint8_t mac[32];
        if (size != Size || !sign(b, mac)) return false;
        int bad = 0;
        for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[Signed + i];
        uint32_t magic, inner; int32_t ack; Pose q{};
        std::memcpy(&magic, b, 4); std::memcpy(&inner, b + 26, 4); std::memcpy(&ack, b + 22, 4);
        if (bad || magic != Magic || inner != PoseMagic || (b[4] != 0) == client_) return false;
        std::memcpy(&q.seq, b + 46, 4); std::memcpy(&q.ms, b + 50, 8); std::memcpy(q.a, b + 58, 24);
        q.battle = b[5] != 0;
        if (q.seq < 1 || q.ms < 0 || q.ms > 31536000000LL) return false;
        for (int i = 0; i < 6; i++) if (!(std::fabs(q.a[i]) < (i < 3 ? 1000000.f : 3600.f))) return false;
        const uint8_t zero[16]{};
        if (!std::memcmp(b + 30, zero, 16)) return false;
        if (std::memcmp(b + 30, remote_, 16)) {
            if (connected()) return false;
            std::memcpy(remote_, b + 30, 16); received_ = infoReceived_ = whereReceived_ = noteReceived_ = fightReceived_ = groupReceived_ = clockReceived_ = herdReceived_ = 0; herdNew = false; clockAt = 0; groupNew = false; friendKnown = false; other = Info{}; friendWhere = Where::Unknown; fight = {}; fightNew = false; peers++; motion.drop();
        }
        if (q.seq <= received_) return false;
        received_ = q.seq;
        if (std::memcmp(b + 6, nonce_, 16) || ack < 1 || ack > sent_ || sent_ - ack > Window) return false;
        const int64_t t = now();
        ackMs = int(t - stamp_[ack % 16] > 9999 ? 9999 : t - stamp_[ack % 16]);
        if (motion.receive(q, t, count == 0)) resumes++;
        count++;
        return true;
    }
    bool acceptFight(const uint8_t* b) {
        uint8_t mac[32];
        if (!sign(b, mac, FightSigned)) return false;
        int bad = 0; for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[FightSigned + i];
        // Only from the player we already share poses with, and written for this session.
        if (bad || (b[4] != 0) == client_ || !connected() || std::memcmp(b + 8, nonce_, 16) || std::memcmp(b + 24, remote_, 16)) return false;
        int32_t seq; std::memcpy(&seq, b + 40, 4);
        if (seq <= fightReceived_) return false;
        FightMsg m{}; m.stage = b[5]; m.asks = b[6];
        std::memcpy(&m.round, b + 44, 4); std::memcpy(&m.dealt, b + 48, 4); std::memcpy(&m.most, b + 52, 4);
        std::memcpy(m.place, b + 56, 12); std::memcpy(m.enemy, b + 68, 12);
        std::memcpy(&m.yaw, b + 80, 4); std::memcpy(&m.motion, b + 84, 4); m.target = b[88];
        if (!(std::fabs(m.yaw) <= 1000) || !(std::fabs(m.motion) < 1e10f) || m.target > 4) return false;
        if (m.stage > FightMsg::Ended || !(m.dealt >= 0 && m.dealt < 1e9f && m.most >= 0 && m.most < 1e9f)) return false;
        for (int i = 0; i < 3; i++) if (!(std::fabs(m.place[i]) < 1000000.f && std::fabs(m.enemy[i]) < 1000000.f)) return false;
        fightReceived_ = seq; fight = m; fightNew = true;
        return true;
    }
    bool acceptHerd(const uint8_t* b) {
        uint8_t mac[32];
        if (!sign(b, mac, HerdSigned)) return false;
        int bad = 0; for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[HerdSigned + i];
        if (bad || (b[4] != 0) == client_ || !connected() || std::memcmp(b + 8, nonce_, 16) || std::memcmp(b + 24, remote_, 16)) return false;
        int32_t seq; std::memcpy(&seq, b + 40, 4);
        if (seq <= herdReceived_) return false;
        HerdMsg m{};
        for (int i = 0; i < HerdMsg::Count; i++) {
            HerdFoe& f = m.foe[i]; const uint8_t* p = b + 44 + i * HerdFoeSize;
            std::memcpy(&f.key, p, 2); f.stage = p[2]; std::memcpy(&f.character, p + 3, 4); std::memcpy(f.spot, p + 7, 12); std::memcpy(&f.dealt, p + 19, 4); std::memcpy(&f.most, p + 23, 4);
            if (f.stage > HerdFoe::Gone || !(std::fabs(f.character) < 1e9f && f.dealt >= 0 && f.dealt < 1e9f && f.most >= 0 && f.most < 1e9f)) return false;
            for (float x : f.spot) if (!(std::fabs(x) < 1000000.f)) return false;
        }
        herdReceived_ = seq; herd = m; herdNew = true;
        return true;
    }
    bool acceptClock(const uint8_t* b) {
        uint8_t mac[32];
        if (!sign(b, mac, ClockSigned)) return false;
        int bad = 0; for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[ClockSigned + i];
        if (bad || b[4] || !client_ || !connected() || std::memcmp(b + 8, nonce_, 16) || std::memcmp(b + 24, remote_, 16)) return false;
        int32_t seq; ClockMsg m; std::memcpy(&seq, b + 40, 4); std::memcpy(&m.hour, b + 44, 4); std::memcpy(&m.day, b + 48, 4);
        if (seq <= clockReceived_ || !(m.hour >= 0 && m.hour < 24 && m.day >= 0 && m.day < 1e6f)) return false;
        clockReceived_ = seq; clock = m; clockAt = now();
        return true;
    }
    bool acceptGroup(const uint8_t* b) {
        uint8_t mac[32];
        if (!sign(b, mac, GroupSigned)) return false;
        int bad = 0; for (int i = 0; i < 32; i++) bad |= mac[i] ^ b[GroupSigned + i];
        if (bad || !client_ || b[4] || !connected() || std::memcmp(b + 8, nonce_, 16) || std::memcmp(b + 24, remote_, 16)) return false; // only the host decides
        GroupMsg m{}; m.here = b[5]; m.battle = b[6] != 0;
        std::memcpy(&m.seq, b + 40, 4); std::memcpy(&m.ms, b + 44, 8); std::memcpy(m.at, b + 52, 64);
        if (m.seq <= groupReceived_ || m.here > 15 || m.ms < 0 || m.ms > 31536000000LL) return false;
        for (auto& who : m.at) for (int i = 0; i < 4; i++) if (!(std::fabs(who[i]) < (i < 3 ? 1000000.f : 3600.f))) return false;
        groupReceived_ = m.seq; group = m; groupNew = true;
        return true;
    }
public:
    HerdMsg herd{}; bool herdNew{};            // the friend's latest list of enemies
    ClockMsg clock{}; int64_t clockAt{};       // the host's clock and when it came, 0 for never
    GroupMsg group{}; bool groupNew{};         // the host's latest party places, taken by the bridge
    FightMsg fight{}; bool fightNew{};         // the friend's latest fight state, taken by the bridge
    Motion motion;
    int count{}, rejected{}, resumes{}, peers{}, ackMs = -1; // peers: sessions seen from the other side
    Info me{}, other{}; bool friendKnown{}; // other: only when friendKnown
    Where where = Where::Unknown, friendWhere = Where::Unknown;     // Unknown: alpha 5 and older never say
    bool connected() const { return motion.connected(now()); }
    bool holding() const { return motion.holding(now()); }
    bool move(const Pose& local, const Pose& replica, int seq, const float* prior, float out[3]) { return motion.move(local, replica, seq, prior, now(), out); }

    bool open(bool client, uint32_t address, const uint8_t key[16]) {
        WSADATA w;
        if (!privateAddress(address) || WSAStartup(0x202, &w)) return false;
        client_ = client; std::memcpy(key_, key, 16);
        if (BCryptGenRandom(nullptr, nonce_, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 ||
            BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
            return false;
        socket_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket_ == INVALID_SOCKET) return false;
        BOOL on = TRUE; u_long async = 1;
        setsockopt(socket_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&on), sizeof on);
        const int room = 1 << 20; setsockopt(socket_, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&room), sizeof room); // a shared save arrives in bursts
        endpoint_.sin_family = AF_INET; endpoint_.sin_port = htons(Port); endpoint_.sin_addr.s_addr = address;
        const auto* to = reinterpret_cast<sockaddr*>(&endpoint_);
        const int bad = client ? connect(socket_, to, sizeof endpoint_) : bind(socket_, to, sizeof endpoint_);
        if (bad || ioctlsocket(socket_, FIONBIO, &async)) { const int e = WSAGetLastError(); close(); WSASetLastError(e); return false; }
        haveEndpoint_ = client;
        return true;
    }
    // After a local pause. Skips enough numbers to void every earlier acknowledgement.
    void restart() { motion.drop(); sent_ += 16; ackMs = -1; }
    void close() {
        if (socket_ != INVALID_SOCKET) { closesocket(socket_); WSACleanup(); }
        if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
        *this = Link{};
    }
    // Before close(). The network may drop one, so say it three times.
    void bye() {
        me.wants = Info::Bye; uint8_t b[InfoSize];
        for (int i = 0; i < 3 && haveEndpoint_; i++) {
            if (i) Sleep(20);
            ++sent_; if (packInfo(b)) post(b, InfoSize);
        }
    }
    void sendGroup(const GroupMsg& m) {
        if (client_ || !haveEndpoint_ || !connected()) return;
        uint8_t b[GroupSize]{}; const int32_t seq = ++groupSent_;
        std::memcpy(b, &GroupMagic, 4); b[5] = m.here; b[6] = m.battle;
        std::memcpy(b + 8, remote_, 16); std::memcpy(b + 24, nonce_, 16); std::memcpy(b + 40, &seq, 4);
        std::memcpy(b + 44, &m.ms, 8); std::memcpy(b + 52, m.at, 64);
        if (sign(b, b + GroupSigned, GroupSigned)) sendto(socket_, reinterpret_cast<char*>(b), GroupSize, 0, reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
    }
    void sendFight(const FightMsg& m) {
        if (!haveEndpoint_ || !connected()) return;
        uint8_t b[FightSize]{}; const int32_t seq = ++fightSent_;
        std::memcpy(b, &FightMagic, 4); b[4] = client_; b[5] = m.stage; b[6] = m.asks;
        std::memcpy(b + 8, remote_, 16); std::memcpy(b + 24, nonce_, 16); std::memcpy(b + 40, &seq, 4);
        std::memcpy(b + 44, &m.round, 4); std::memcpy(b + 48, &m.dealt, 4); std::memcpy(b + 52, &m.most, 4);
        std::memcpy(b + 56, m.place, 12); std::memcpy(b + 68, m.enemy, 12);
        std::memcpy(b + 80, &m.yaw, 4); std::memcpy(b + 84, &m.motion, 4); b[88] = m.target;
        if (!sign(b, b + FightSigned, FightSigned)) return;
        if (client_) send(socket_, reinterpret_cast<char*>(b), FightSize, 0);   // a lost one is replaced by the next
        else sendto(socket_, reinterpret_cast<char*>(b), FightSize, 0, reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
    }
    void sendHerd(const HerdMsg& m) {
        if (!haveEndpoint_ || !connected()) return;
        uint8_t b[HerdSize]{}; const int32_t seq = ++herdSent_;
        std::memcpy(b, &HerdMagic, 4); b[4] = client_; std::memcpy(b + 8, remote_, 16); std::memcpy(b + 24, nonce_, 16); std::memcpy(b + 40, &seq, 4);
        for (int i = 0; i < HerdMsg::Count; i++) {
            const HerdFoe& f = m.foe[i]; uint8_t* p = b + 44 + i * HerdFoeSize;
            std::memcpy(p, &f.key, 2); p[2] = f.stage; std::memcpy(p + 3, &f.character, 4); std::memcpy(p + 7, f.spot, 12); std::memcpy(p + 19, &f.dealt, 4); std::memcpy(p + 23, &f.most, 4);
        }
        if (!sign(b, b + HerdSigned, HerdSigned)) return;
        if (client_) send(socket_, reinterpret_cast<char*>(b), HerdSize, 0);
        else sendto(socket_, reinterpret_cast<char*>(b), HerdSize, 0, reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
    }
    void sendClock(const ClockMsg& m) {
        if (client_ || !haveEndpoint_ || !connected()) return;
        uint8_t b[ClockSize]{}; const int32_t seq = ++clockSent_;
        std::memcpy(b, &ClockMagic, 4); std::memcpy(b + 8, remote_, 16); std::memcpy(b + 24, nonce_, 16);
        std::memcpy(b + 40, &seq, 4); std::memcpy(b + 44, &m.hour, 4); std::memcpy(b + 48, &m.day, 4);
        if (sign(b, b + ClockSigned, ClockSigned)) sendto(socket_, reinterpret_cast<char*>(b), ClockSize, 0, reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
    }
    void exchange(Pose own) {
        uint8_t b[1200];
        own.seq = ++sent_; stamp_[sent_ % 16] = now();
        if (haveEndpoint_ && pack(own, b)) {
            const int n = client_ ? send(socket_, reinterpret_cast<char*>(b), Size, 0)
                                  : sendto(socket_, reinterpret_cast<char*>(b), Size, 0,
                                           reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
            if (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK) motion.drop();
            const bool news = me.character != said_[0] || me.wants != said_[1];
            if ((news || sent_ % 10 == 0) && packInfo(b)) {
                said_[0] = me.character; said_[1] = me.wants;
                post(b, InfoSize);
            }
        }
        if (haveEndpoint_ && sent_ % 10 == 5 && packWhere(b)) {
            if (client_) send(socket_, reinterpret_cast<char*>(b), WhereSize, 0);
            else sendto(socket_, reinterpret_cast<char*>(b), WhereSize, 0, reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
        }
        if (haveEndpoint_) talk();
        for (int i = 0; i < 256; i++) {
            sockaddr_in from{}; int size = sizeof from;
            const int n = recvfrom(socket_, reinterpret_cast<char*>(b), sizeof b, 0, reinterpret_cast<sockaddr*>(&from), &size);
            if (n < 0) {
                const int e = WSAGetLastError();
                if (e == WSAEWOULDBLOCK) break;
                if (e == WSAEMSGSIZE) { rejected++; continue; }
                // Nobody is listening yet, or the network dropped. Read on: a goodbye may be waiting behind this.
                motion.drop(); continue;
            }
            if (client_) from = endpoint_;
            const bool same = from.sin_addr.s_addr == endpoint_.sin_addr.s_addr && from.sin_port == endpoint_.sin_port;
            if (!privateAddress(from.sin_addr.s_addr) || (!client_ && connected() && !same)) { rejected++; continue; }
            uint32_t kind = 0; if (n >= 4) std::memcpy(&kind, b, 4);
            if (n == FightSize && kind == FightMagic) { if (!same || !acceptFight(b)) rejected++; continue; }
            if (n == HerdSize && kind == HerdMagic) { if (!same || !acceptHerd(b)) rejected++; continue; }
            if (n == ClockSize && kind == ClockMagic) { if (!same || !acceptClock(b)) rejected++; continue; }
            if (n == GroupSize && kind == GroupMagic) { if (!same || !acceptGroup(b)) rejected++; continue; }
            if (n == InfoSize) { if (!acceptInfo(b)) rejected++; continue; }
            if (n == WhereSize) { if (!acceptWhere(b)) rejected++; continue; }
            if (n == NoteSize) { if (!acceptNote(b)) rejected++; continue; }
            if (n == PieceSize) { if (!acceptPiece(b)) rejected++; continue; }
            const int32_t before = received_; uint8_t peer[16]; std::memcpy(peer, remote_, 16);
            if (!accept(b, n)) rejected++;
            if (!client_ && (received_ != before || std::memcmp(peer, remote_, 16))) { endpoint_ = from; haveEndpoint_ = true; }
        }
    }
};
} // namespace lt
