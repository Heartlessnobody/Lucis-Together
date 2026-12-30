// Lucis Together LT19 peer link and movement rules.
// Wire format and movement decisions match src/PartyLink.cs and src/Pose.cs, so
// this DLL can play against the 1.9.1 desktop overlay.
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace lt {
struct Vec { float x, y, z, w; };
struct Pose {
    int64_t ms; int32_t seq; bool battle;
    float a[6];                       // x y z pitch yaw roll
};
constexpr float Face = 999997, Hold = 999998, JoinRequest = 999999;

// C# floats widen to double around Math.*; mirror that where it matters.
inline float wrap(float angle) { return std::fmod(std::fmod(angle, 360.f) + 540.f, 360.f) - 180.f; }
inline bool vertical(float id) { return id >= 1.5f && id <= 2.5f; }

// ---- movement -----------------------------------------------------------
struct Mover {
    float floorY{}, replicaFloor{}, lastYaw = NAN;
    int observed{}, grounded{}, still{};
    int64_t lastSample{}, takeoff = -1;
    bool tracking{};
    const char* gait = "Idle";
    void forget() { lastYaw = NAN; tracking = false; takeoff = -1; still = grounded = 0; gait = "Idle"; }

    // Returns false when the companion must be left to the game.
    bool move(const Pose& peer, bool live, const Pose& local, const Pose& replica, int seq,
              const float* prior, float out[3]) {
        if (!live || local.battle || peer.battle) { forget(); return false; }
        float x = peer.a[0] - replica.a[0], z = peer.a[2] - replica.a[2];
        const float dx = peer.a[0] - local.a[0], dz = peer.a[2] - local.a[2];
        if (dx * dx + dz * dz > 225 || x * x + z * z > 144 || std::fabs(peer.a[1] - local.a[1]) > 3 ||
            std::fabs(peer.a[1] - replica.a[1]) > 2.8f) { forget(); return false; }
        if (prior && prior[1] > 0 && prior[1] < Face) { x -= prior[0]; z -= prior[2]; }
        const float distance = std::sqrt(x * x + z * z);
        const float scale = distance < 0.085f ? 0.f : std::fmin(1.f, 0.9f / distance);
        const float y = peer.a[1];
        if (!tracking || peer.ms - lastSample > 400 || peer.ms < lastSample) {
            forget(); tracking = true; floorY = y; lastSample = peer.ms; observed = peer.seq;
        }
        if (observed != peer.seq) {
            if (takeoff < 0) {
                if (grounded >= 2 && y - floorY > 0.16f && y - floorY < 1.15f && peer.ms - lastSample <= 250) {
                    takeoff = peer.ms; replicaFloor = replica.a[1];
                } else { grounded = std::fabs(y - floorY) < 0.09f ? grounded + 1 : 0; floorY = y; }
            }
            observed = peer.seq; lastSample = peer.ms;
        }
        if (takeoff >= 0) {
            const int64_t elapsed = peer.ms - takeoff;
            const float rise = elapsed > 1300 ? 0.f : std::fmax(0.f, std::fmin(2.1f, y - floorY));
            float dy = replicaFloor + rise - replica.a[1];
            if (prior && vertical(prior[1])) dy -= prior[1] - 2;
            if (elapsed > 1900 || (rise < 0.07f && std::fabs(dy) < 0.07f)) {
                takeoff = -1; grounded = 0; floorY = y;
            } else if (std::fabs(dy) > 0.035f) {
                gait = "Air"; still = 0; lastYaw = NAN;
                out[0] = x * scale; out[1] = 2 + std::fmax(-0.5f, std::fmin(0.5f, dy)); out[2] = z * scale;
                return true;
            }
        }
        if (scale != 0) {
            still = 0; lastYaw = NAN; gait = distance > 0.55f ? "Fast" : "Moving";
            out[0] = x * scale; out[1] = float(10 + seq % 990000); out[2] = z * scale;
            return true;
        }
        gait = "Idle";
        const float yaw = wrap(peer.a[4]);
        if (++still >= 3 && (std::isnan(lastYaw) || std::fabs(wrap(yaw - lastYaw)) >= 6)) {
            lastYaw = yaw;
            const double angle = yaw * 3.14159265358979323846 / 180;
            out[0] = 0.5f * float(std::sin(angle)); out[1] = Face; out[2] = 0.5f * float(std::cos(angle));
            return true;
        }
        out[0] = 0; out[1] = Hold; out[2] = 0;
        return true;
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
// LT9-<private IPv4>-<base64 key>
inline bool decodeInvite(const char* text, uint32_t& address, uint8_t key[16]) {
    char ip[16]{};
    if (std::strncmp(text, "LT9-", 4)) return false;
    const char* dash = std::strchr(text + 4, '-');
    if (!dash || dash - text - 4 > 15) return false;
    std::memcpy(ip, text + 4, size_t(dash - text - 4));
    in_addr a{};
    if (inet_pton(AF_INET, ip, &a) != 1 || !privateAddress(a.s_addr)) return false;
    address = a.s_addr;
    return decodeKey(dash + 1, key);
}

// ---- authenticated UDP ----------------------------------------------------
class Link {
    static constexpr uint32_t Magic = 0x3931544c, PoseMagic = 0x31544c50;
    static constexpr int Size = 114, Signed = 82;
    static constexpr u_short Port = 41771;
    SOCKET socket_ = INVALID_SOCKET;
    sockaddr_in endpoint_{};
    bool haveEndpoint_{}, client_{};
    BCRYPT_ALG_HANDLE alg_{};
    uint8_t key_[16]{}, nonce_[16]{}, remote_[16]{};
    int32_t received_{}, sent_{};
    int64_t last_ = -10000, stamp_[16]{};
    static int64_t now() { return int64_t(GetTickCount64()); }

    bool sign(const uint8_t* data, uint8_t out[32]) {
        BCRYPT_HASH_HANDLE h{};
        if (BCryptCreateHash(alg_, &h, nullptr, 0, key_, 16, 0) < 0) return false;
        const bool ok = BCryptHashData(h, const_cast<uint8_t*>(data), Signed, 0) >= 0 &&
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
            std::memcpy(remote_, b + 30, 16); received_ = 0; valid = false; mover.forget();
        }
        if (q.seq <= received_) return false;
        received_ = q.seq;
        if (std::memcmp(b + 6, nonce_, 16) || ack < 1 || ack > sent_ || sent_ - ack > 4) return false;
        const int64_t t = now();
        if (!connected() && count > 0) { resumes++; mover.forget(); }
        ackMs = int(t - stamp_[ack % 16] > 9999 ? 9999 : t - stamp_[ack % 16]);
        other = q; valid = true; last_ = t; count++;
        return true;
    }
    void drop() { valid = false; mover.forget(); }
public:
    Pose other{}; bool valid{};
    Mover mover;
    int count{}, rejected{}, resumes{}, ackMs = -1;
    bool connected() const { return valid && now() - last_ < 400; }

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
        endpoint_.sin_family = AF_INET; endpoint_.sin_port = htons(Port); endpoint_.sin_addr.s_addr = address;
        const auto* to = reinterpret_cast<sockaddr*>(&endpoint_);
        const int bad = client ? connect(socket_, to, sizeof endpoint_) : bind(socket_, to, sizeof endpoint_);
        if (bad || ioctlsocket(socket_, FIONBIO, &async)) { closesocket(socket_); socket_ = INVALID_SOCKET; return false; }
        haveEndpoint_ = client;
        return true;
    }
    void reset() { valid = false; sent_ += 8; ackMs = -1; mover.forget(); }
    void exchange(Pose own) {
        uint8_t b[256];
        own.seq = ++sent_; stamp_[sent_ % 16] = now();
        if (haveEndpoint_ && pack(own, b)) {
            const int n = client_ ? send(socket_, reinterpret_cast<char*>(b), Size, 0)
                                  : sendto(socket_, reinterpret_cast<char*>(b), Size, 0,
                                           reinterpret_cast<sockaddr*>(&endpoint_), sizeof endpoint_);
            if (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK) drop();
        }
        for (int i = 0; i < 64; i++) {
            sockaddr_in from{}; int size = sizeof from;
            const int n = recvfrom(socket_, reinterpret_cast<char*>(b), sizeof b, 0, reinterpret_cast<sockaddr*>(&from), &size);
            if (n < 0) {
                const int e = WSAGetLastError();
                if (e == WSAEWOULDBLOCK) break;
                if (e == WSAEMSGSIZE) { rejected++; continue; }
                // Nobody is listening yet, or the network dropped. Retry next tick.
                drop(); break;
            }
            if (client_) from = endpoint_;
            const bool same = from.sin_addr.s_addr == endpoint_.sin_addr.s_addr && from.sin_port == endpoint_.sin_port;
            if (!privateAddress(from.sin_addr.s_addr) || (!client_ && connected() && !same)) { rejected++; continue; }
            const int32_t before = received_; uint8_t peer[16]; std::memcpy(peer, remote_, 16);
            if (!accept(b, n)) rejected++;
            if (!client_ && (received_ != before || std::memcmp(peer, remote_, 16))) { endpoint_ = from; haveEndpoint_ = true; }
        }
    }
};
} // namespace lt
