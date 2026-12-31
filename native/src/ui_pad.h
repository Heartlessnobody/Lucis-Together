// Controller input for the lobby through XInput, found at run time. Both sticks
// pressed in for half a second opens or closes the lobby. Nothing is hidden from
// the game, so the game may react to the same buttons.
#pragma once
#include <windows.h>
#include <xinput.h>
#include "ui_status.h"
#include <cstdint>
#include <cstdlib>
#include <initializer_list>

namespace lt {
enum Press : unsigned { PadUp = 1, PadDown = 2, PadLeft = 4, PadRight = 8, PadGo = 16, PadBack = 32, PadToggle = 64 };
class Pad {
    using Get = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    Get get_{}; int slot_ = -1; int64_t search_{}, chord_{}, repeat_{}; unsigned held_{}; bool fired_{};
public:
    bool present() const { return slot_ >= 0; }
    void load() {
        for (const wchar_t* name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"})
            if (HMODULE m = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
                if ((get_ = reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState"))))) return;
    }
    // Newly pressed buttons, with directions repeating while held.
    unsigned read(int64_t now) {
        if (!get_) return 0;
        XINPUT_STATE s{};
        if (slot_ < 0) { // asking about empty slots is slow
            if (now - search_ < 3000) return 0;
            search_ = now;
            for (DWORD i = 0; i < 4 && slot_ < 0; i++) if (!get_(i, &s)) slot_ = int(i);
            if (slot_ < 0) return 0;
        } else if (get_(DWORD(slot_), &s)) { slot_ = -1; stickHeld = false; held_ = 0; chord_ = 0; fired_ = false; return 0; }
        return decode(s.Gamepad, now);
    }
    unsigned decode(const XINPUT_GAMEPAD& g, int64_t now) {
        unsigned out = 0;
        const WORD b = g.wButtons, both = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
        if ((b & both) != both) { chord_ = 0; fired_ = false; }
        else if (!chord_) chord_ = now;
        else if (!fired_ && now - chord_ >= 500) { fired_ = true; out |= PadToggle; }
        const int x = g.sThumbLX, y = g.sThumbLY, most = 18000; stickHeld = std::abs(x) > most || std::abs(y) > most;
        unsigned now_ = (b & XINPUT_GAMEPAD_DPAD_UP || y > most ? PadUp : 0u) | (b & XINPUT_GAMEPAD_DPAD_DOWN || y < -most ? PadDown : 0u) |
                        (b & XINPUT_GAMEPAD_DPAD_LEFT || x < -most ? PadLeft : 0u) | (b & XINPUT_GAMEPAD_DPAD_RIGHT || x > most ? PadRight : 0u) |
                        (b & XINPUT_GAMEPAD_A ? PadGo : 0u) | (b & XINPUT_GAMEPAD_B ? PadBack : 0u);
        const unsigned fresh = now_ & ~held_, ways = now_ & 15;
        if (fresh) repeat_ = now + 400;
        else if (ways && now >= repeat_) { out |= ways; repeat_ = now + 150; }
        held_ = now_;
        return out | fresh;
    }
};
} // namespace lt
