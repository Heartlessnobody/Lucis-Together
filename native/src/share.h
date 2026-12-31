// The host's save, sent over the session's own connection when the host agrees. The joiner asks for
// pieces and the host answers, so a lost packet is simply asked for again. No files and no windows
// here: story.h keeps the files apart and lobby.h asks the players. Time is passed in for the tests.
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace lt {
inline bool sha256(const uint8_t* data, size_t size, uint8_t out[32]) {
    BCRYPT_ALG_HANDLE a{}; BCRYPT_HASH_HANDLE h{};
    bool ok = BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 && BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) >= 0;
    ok = ok && BCryptHashData(h, const_cast<uint8_t*>(data), ULONG(size), 0) >= 0 && BCryptFinishHash(h, out, 32, 0) >= 0;
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    return ok;
}

struct Note { // one small message. Ask, Need and Done come from the joiner
    enum Kind : uint8_t { None, Ask, Need, Done, Offer, Refused, NoSave } kind = None;
    uint32_t id = 0, size = 0, base = 0; uint8_t bits[32]{}; // bits: the pieces wanted from base on, or the save's SHA-256. base: in an offer, the save's slot
};

class Share {
public:
    static constexpr uint32_t Piece = 1024, Least = 16 * 1024, Most = 16 * 1024 * 1024;
    static constexpr uint32_t Slots = 100;                 // FFXV has fewer
    static constexpr int AtOnce = 64, Span = 256;          // pieces per update, about 600 KB a second
    enum class Guest { Off, Asking, Getting, Ready, Refused, NoSave, Damaged };
    enum class Host { Quiet, Asked, Sending, Sent, Refused, NoSave };
private:
    SRWLOCK lock_ = SRWLOCK_INIT;                          // the bridge thread sends, the lobby thread decides
    struct Hold { SRWLOCK& l; explicit Hold(SRWLOCK& l) : l(l) { AcquireSRWLockExclusive(&l); } ~Hold() { ReleaseSRWLockExclusive(&l); } };
    Guest guest_ = Guest::Off; Host host_ = Host::Quiet; uint32_t id_{}, size_{}, got_{}, first_{}, slot_{}; uint8_t hash_[32]{};
    std::vector<uint8_t> data_; std::vector<int64_t> asked_; // asked_: when each piece was asked for. -1: it is here
    uint32_t pieces() const { return (size_ + Piece - 1) / Piece; }
public:
    void reset() { Hold h(lock_); guest_ = Guest::Off; host_ = Host::Quiet; id_ = size_ = got_ = first_ = 0; data_.clear(); data_.shrink_to_fit(); asked_.clear(); }
    Guest guest() { Hold h(lock_); return guest_; }
    Host host() { Hold h(lock_); return host_; }
    int percent() { Hold h(lock_); return size_ ? int(uint64_t(got_) * 100 / pieces()) : 0; }

    // ---- joiner ----
    void ask(uint32_t id) { Hold h(lock_); guest_ = Guest::Asking; id_ = id ? id : 1; size_ = got_ = first_ = 0; data_.clear(); asked_.clear(); }
    int slot() { Hold h(lock_); return int(slot_); }        // where the host's FFXV keeps it. It loads from no other
    std::vector<uint8_t> take() { Hold h(lock_); return guest_ == Guest::Ready ? data_ : std::vector<uint8_t>(); }

    // ---- host ----
    // An empty save means there is none to share.
    void give(std::vector<uint8_t> save, int slot) {
        Hold h(lock_); if (host_ != Host::Asked) return;
        if (slot < 0 || uint32_t(slot) >= Slots || save.size() < Least || save.size() > Most || !sha256(save.data(), save.size(), hash_)) { host_ = Host::NoSave; return; }
        slot_ = uint32_t(slot); data_ = std::move(save); size_ = uint32_t(data_.size()); host_ = Host::Sending;
    }
    void refuse() { Hold h(lock_); if (host_ == Host::Asked) host_ = Host::Refused; }

    // ---- wire ----
    // What to say now, if anything. Called once per update.
    bool next(bool joiner, int64_t now, Note& n) {
        Hold h(lock_); n = Note{}; n.id = id_; if (!id_) return false;
        if (!joiner) {
            n.kind = host_ == Host::Sending ? Note::Offer : host_ == Host::Refused ? Note::Refused : host_ == Host::NoSave ? Note::NoSave : Note::None;
            n.size = size_; n.base = slot_; std::memcpy(n.bits, hash_, 32); return n.kind != Note::None;
        }
        if (guest_ == Guest::Asking) { n.kind = Note::Ask; return true; }
        if (guest_ == Guest::Ready || guest_ == Guest::Damaged) { n.kind = Note::Done; return true; }
        if (guest_ != Guest::Getting) return false;
        while (first_ < pieces() && asked_[first_] < 0) first_++;
        n.kind = Note::Need; n.base = first_; int count = 0;
        for (uint32_t i = 0; i < Span && first_ + i < pieces() && count < AtOnce; i++) {
            int64_t& at = asked_[first_ + i];
            if (at < 0 || (at && now - at < 400)) continue; // here, or still on its way
            at = now; n.bits[i / 8] |= uint8_t(1 << i % 8); count++;
        }
        return true;
    }
    void heard(bool joiner, const Note& n) {
        Hold h(lock_);
        if (!joiner) {
            if (n.kind == Note::Ask && n.id && n.id != id_) { id_ = n.id; host_ = Host::Asked; data_.clear(); size_ = 0; }
            else if (n.kind == Note::Done && n.id == id_ && host_ == Host::Sending) { host_ = Host::Sent; data_.clear(); data_.shrink_to_fit(); }
            return;
        }
        if (!id_ || n.id != id_ || guest_ != Guest::Asking) return;
        if (n.kind == Note::Refused) guest_ = Guest::Refused;
        else if (n.kind == Note::NoSave) guest_ = Guest::NoSave;
        else if (n.kind == Note::Offer && n.size >= Least && n.size <= Most && n.base < Slots) {
            size_ = n.size; slot_ = n.base; std::memcpy(hash_, n.bits, 32); data_.assign(size_, 0); asked_.assign(pieces(), 0); got_ = first_ = 0; guest_ = Guest::Getting;
        }
    }
    // Host: copies one wanted piece. False when there is no such piece.
    bool piece(uint32_t id, uint32_t index, uint8_t out[Piece]) {
        Hold h(lock_); if (host_ != Host::Sending || id != id_ || index >= pieces()) return false;
        const uint32_t at = index * Piece, n = size_ - at < Piece ? size_ - at : Piece;
        std::memset(out, 0, Piece); std::memcpy(out, data_.data() + at, n); return true;
    }
    void arrived(uint32_t id, uint32_t index, const uint8_t in[Piece]) {
        Hold h(lock_); if (guest_ != Guest::Getting || id != id_ || index >= pieces() || asked_[index] < 0) return;
        const uint32_t at = index * Piece, n = size_ - at < Piece ? size_ - at : Piece;
        std::memcpy(data_.data() + at, in, n); asked_[index] = -1;
        if (++got_ < pieces()) return;
        uint8_t sum[32]; guest_ = sha256(data_.data(), size_, sum) && !std::memcmp(sum, hash_, 32) ? Guest::Ready : Guest::Damaged;
    }
};
inline Share share;
} // namespace lt
