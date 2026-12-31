// The lobby, the in-game panel and the tray icon, on the DLL's own thread. They
// are ordinary Windows windows above the game, so exclusive fullscreen hides
// them. Nothing hooks the game's input or rendering. ui_status.h holds the
// words, ui_draw.h the drawing, ui_pad.h the controller and roster.h the party.
#pragma once
#include "bridge.h"
#include "roster.h"
#include "ui_draw.h"
#include "ui_pad.h"
#include <iphlpapi.h>
#include <shellapi.h>
#include <windowsx.h>
#include <string>
#include <vector>

namespace lt {
// Supplied by dllmain.cpp.
bool beginSession(bool join, const char* invite, const char* name, char* error, int size);
void endSession();
void pressFight();   // starts the shared fight with the friend, or calls it off

class Lobby {
    static constexpr int W = 680, H = 462, Left = 32, Right = 348, Half = 300;
    enum { InviteId = 10, NameId = 12, Tick = 1, PadTick = 2, Hotkey = 1, FightKey = 2, Tray = WM_APP + 1, MenuOpen = 20, MenuEnd = 21 };
    enum Target { None = -1, NameE, InviteE, NetPrev, NetNext, HostB, JoinB, CopyB, BackB, EndB, CloseB, Pick0, Pick3 = Pick0 + 3, Count };
    struct Address { std::string ip; std::wstring name; };
    HINSTANCE module_{}; HWND window_{}, panel_{}, invite_{}, name_{}, game_{};
    HFONT code_{}, plain_{}; HBRUSH field_{}; ui::Canvas ui_; Pad pad_;
    std::vector<Address> addresses_; int address_{};
    const wchar_t* ini_ = L""; std::string saved_;
    char message_[128]{}, blocked_[128]{}; bool bad_{};
    View view_{}; int64_t since_{}, unsteady_{}, copiedAt_ = -9999, leaveAt_ = -9999;
    std::string drawn_;                                        // what the panel last showed
    float scale_ = 1; bool open_{}, started_{}, join_{}, gladio_{}, hotkey_{}, loopback_{}, seen_{}, keys_{};
    int hot_ = None, focus_ = None; NOTIFYICONDATAW tray_{}; UINT taskbar_{};

    static int64_t now() { return int64_t(GetTickCount64()); }
    int px(float v) const { return int(v * scale_ + 0.5f); }
    bool inviting() const { return started_ && !join_ && !view_.live; }
    int waited() const { return int((now() - since_) / 1000); }
    bool leaving() const { return now() - leaveAt_ < 4000; }

    // ---- layout ---------------------------------------------------------
    RECT rect(int t) const {
        float x, y, w, h;
        switch (t) {
        case NameE: x = Left; y = 156; w = Half; h = 32; break;
        case InviteE: if (started_) { x = Left + 16; y = 176; w = Half - 32; h = 34; } else { x = Right + 16; y = 290; w = Half - 32; h = 30; } break;
        case NetPrev: x = Left + 16; y = 290; w = 28; h = 30; break;
        case NetNext: x = Left + Half - 44; y = 290; w = 28; h = 30; break;
        case HostB: x = Left + 16; y = 330; w = Half - 32; h = 36; break;
        case JoinB: x = Right + 16; y = 330; w = Half - 32; h = 36; break;
        case CopyB: x = Left + 16; y = 222; w = Half - 32; h = 36; break;
        case BackB: x = Left; y = 392; w = Half; h = 36; break;
        case EndB: x = Right; y = 392; w = Half; h = 36; break;
        case CloseB: x = W - 56; y = 18; w = 28; h = 28; break;
        default: x = Left + 158.f * float(t - Pick0); y = 320; w = 142; h = 54;
        }
        return {px(x), px(y), px(x + w), px(y + h)};
    }
    bool shown(int t) const {
        switch (t) {
        case NameE: case NetPrev: case NetNext: case HostB: case JoinB: return !started_;
        case InviteE: return !started_ || inviting();
        case CopyB: return inviting();
        case BackB: case EndB: case Pick0: case Pick0 + 1: case Pick0 + 2: case Pick3: return started_;
        default: return true;
        }
    }
    bool usable(int t) const {
        if (!shown(t)) return false;
        if (blocked_[0] && t != CloseB) return false;
        if (t == HostB) return !gladio_ && !addresses_.empty();
        if (t == NetPrev || t == NetNext) return !gladio_ && addresses_.size() > 1;
        if (t >= Pick0 && t <= Pick3) { char why[96]; return canPick(t - Pick0, why, sizeof why); }
        return true;
    }
    int hit(int x, int y) const {
        for (int i = 0; i < Count; i++) { const RECT r = rect(i); if (usable(i) && PtInRect(&r, {x, y})) return i; }
        return None;
    }

    // ---- painting -------------------------------------------------------
    void button(int t, const char* label, bool primary) {
        const auto r = ui::Canvas::rf(rect(t)); const bool on = usable(t), hot = hot_ == t || (keys_ && focus_ == t);
        if (primary && on) ui_.fill(r, hot ? 0xFFFFFFFF : ui::Accent);
        else { ui_.fill(r, hot ? 0x60587AA8 : 0x40587AA8); ui_.frame(r, on ? 0x80C8DAF0 : 0x30C8DAF0); }
        ui_.text(label, r, ui::Strong, 14, !on ? ui::Faint : primary ? 0xFF14213A : ui::White, ui::Centre);
        ring(t);
    }
    void ring(int t) {
        if (!keys_ || focus_ != t) return;
        auto r = ui::Canvas::rf(rect(t)); const float d = 3 * scale_; r.Inflate(d, d); ui_.frame(r, ui::White, 1.5f);
    }
    void field(int t) { const auto r = ui::Canvas::rf(rect(t)); ui_.fill(r, ui::Field); ui_.frame(r, GetFocus() == edit(t) ? 0xC0DCE9FA : 0x50C8DAF0); ring(t); }
    HWND edit(int t) const { return t == NameE ? name_ : t == InviteE ? invite_ : nullptr; }
    void caption(const char* s, float x, float y, float w = Half - 32) { ui_.text(s, ui_.box(x, y, w, 16), ui::Strong, 11, ui::Soft); }
    void card(float x, float y, float h, const char* title, const char* detail, bool on = true) {
        ui_.fill(ui_.box(x, y, Half, h), 0x5A3A5279); ui_.frame(ui_.box(x, y, Half, h), 0x38C8DAF0);
        if (title) ui_.text(title, ui_.box(x + 16, y + 10, Half - 32, 28), ui::Light, 21, on ? ui::White : ui::Faint);
        if (detail) ui_.text(detail, ui_.box(x + 16, y + 38, Half - 32, 18), ui::Normal, 13, on ? ui::Soft : ui::Faint);
    }
    void paintStart() {
        caption("YOUR NAME", Left, 136); field(NameE);
        ui_.text("Your friend sees this in their game.", ui_.box(Right, 156, Half, 32), ui::Normal, 13, ui::Faint);
        card(Left, 204, 174, "Host", gladio_ ? "Restart FFXV to host. You are Gladiolus now." : "You play Noctis and send an invite.", !gladio_);
        card(Right, 204, 174, "Join", "You play Gladiolus. Copy the invite first.");
        caption("NETWORK", Left + 16, 270); caption("INVITE FROM YOUR FRIEND", Right + 16, 270);
        const auto a = rect(NetPrev), b = rect(NetNext); const RECT row{a.left, a.top, b.right, b.bottom};
        ui_.fill(ui::Canvas::rf(row), ui::Field); ui_.frame(ui::Canvas::rf(row), 0x50C8DAF0);
        wchar_t net[128] = L"No private network found";
        if (!addresses_.empty()) _snwprintf(net, 127, L"%ls   %hs", addresses_[size_t(address_)].name.c_str(), addresses_[size_t(address_)].ip.c_str());
        const bool many = addresses_.size() > 1;
        ui_.text(net, ui_.box(Left + (many ? 46 : 28), 290, Half - (many ? 92 : 56), 30), ui::Normal, 13, gladio_ ? ui::Faint : ui::White, many ? ui::Centre : ui::Left);
        if (many) for (int t : {NetPrev, NetNext}) { ui_.text(t == NetPrev ? L"\x2039" : L"\x203A", ui::Canvas::rf(rect(t)), ui::Normal, 20, hot_ == t ? ui::White : ui::Soft, ui::Centre); ring(t); }
        field(InviteE);
        button(HostB, "Host a session", !gladio_);
        button(JoinB, GetWindowTextLengthW(invite_) ? "Join" : "Paste invite and join", gladio_ || GetWindowTextLengthW(invite_) > 0);
        if (message_[0]) ui_.text(message_, ui_.box(Left, 388, W - 64, 22), ui::Strong, 13.5f, bad_ ? ui::Problem : ui::Soft);
    }
    void paintFriend() {
        const ui::ARGB c = ui::toneColour(tone(view_.state));
        ui_.dial(Left + 66, 220, 46, view_.live, view_.bearing, view_.metres, view_.state == State::Linked ? ui::Good : c);
        const float x = Left + 130, w = Half - 146; char text[96];
        ui_.text(friendLabel(view_), ui_.box(x, 158, w, 28), ui::Light, 21, ui::White);
        ui_.text(characterName(friendCharacter()), ui_.box(x, 186, w, 18), ui::Normal, 13, ui::Soft);
        distanceText(view_, text, sizeof text);
        ui_.text(view_.live ? text : "No signal", ui_.box(x, 212, w, 20), ui::Strong, 14, view_.live ? ui::White : ui::Problem);
        const int bars = signalBars(view_); ui_.bars(x, 258, bars, bars > 2 ? ui::Good : bars ? ui::Busy : ui::Problem);
        ui_.text(!bars ? "Not connected" : bars > 2 ? "Good connection" : bars == 2 ? "Slow connection" : "Poor connection", ui_.box(x + 28, 244, w - 28, 16), ui::Normal, 12, ui::Soft);
    }
    void paintSession() {
        card(Left, 136, 168, nullptr, nullptr); card(Right, 136, 168, nullptr, nullptr);
        if (inviting()) {
            caption("YOUR INVITE", Left + 16, 152); field(InviteE);
            button(CopyB, now() - copiedAt_ < 4000 ? "Copied" : "Copy invite", true);
            ui_.text("Send it privately. It works until you leave this session.", ui_.box(Left + 16, 264, Half - 32, 32), ui::Normal, 12, ui::Soft, ui::Left, true);
        } else paintFriend();
        const State s = view_.state; const bool script = s != State::Off && s != State::Searching && s != State::NoScript && s != State::Stopped;
        const struct { const char* text; bool done, wrong; } steps[] = {
            {"Save loaded with the mod", script, s == State::NoScript},
            {join_ ? "Playing as Gladiolus" : "Playing as Noctis", script && (!join_ || view_.gladio), false},
            {"Friend connected", view_.live, s == State::Lost},
            {"Moving together", s == State::Linked || s == State::CatchingUp, false}};
        bool current = true; float y = 160;
        for (const auto& p : steps) {
            const ui::ARGB c = p.done ? ui::Good : p.wrong ? ui::Problem : current ? ui::Busy : ui::Faint;
            if (p.done) ui_.tick(Right + 26, y, c); else if (current || p.wrong) ui_.disc(Right + 26, y, 4, c); else ui_.ring(Right + 26, y, 4, c, 1.2f);
            ui_.text(p.text, ui_.box(Right + 46, y - 11, Half - 62, 22), ui::Normal, 14.5f, p.done || current || p.wrong ? ui::White : ui::Faint);
            if (!p.done) current = false;
            y += 40;
        }
        for (int i = 0; i < 4; i++) tile(i);
        button(BackB, "Return to game", !inviting()); button(EndB, leaving() ? "Press again to leave" : "Leave session", false);
    }
    void tile(int i) {
        const int t = Pick0 + i; const auto r = ui::Canvas::rf(rect(t)); const float x = Left + 158.f * float(i);
        const bool mine = myCharacter() == i, theirs = !mine && friendCharacter() == i, can = usable(t);
        ui_.fill(r, mine ? 0x80587AA8 : hot_ == t ? 0x60587AA8 : 0x303A5279); ui_.frame(r, mine ? 0xB0DCE9FA : 0x30C8DAF0);
        if (mine || theirs) ui_.fill(ui_.box(x, 371, 142, 3), mine ? ui::Accent : ui::Good);
        ui_.text(characterName(i), ui_.box(x + 12, 326, 120, 22), ui::Normal, 15, mine || theirs || can ? ui::White : ui::Faint);
        ui_.text(mine ? "You" : theirs ? friendLabel(view_) : can ? "Switch to" : "Game", ui_.box(x + 12, 347, 120, 18), ui::Normal, 12, theirs ? ui::Good : mine || can ? ui::Soft : ui::Faint);
        ring(t);
    }
    void paint() {
        PAINTSTRUCT ps; HDC screen = BeginPaint(window_, &ps); RECT all; GetClientRect(window_, &all);
        HDC dc = CreateCompatibleDC(screen); HBITMAP bmp = CreateCompatibleBitmap(screen, all.right, all.bottom); const HGDIOBJ old = SelectObject(dc, bmp);
        {
            Gdiplus::Graphics g(dc); ui_.begin(g, scale_);
            ui_.shade(ui::Canvas::rf(all), ui::Deep2, ui::Deep); ui_.frame(ui::Canvas::rf(all), 0x70C8DAF0);
            ui_.text("L U C I S   T O G E T H E R", ui_.box(Left, 22, 400, 18), ui::Normal, 11, ui::Soft);
            char title[96] = "Co-op is off"; const char* below = blocked_;
            if (!blocked_[0]) { View v = view_; if (!started_) v.state = State::Off; headline(v, title, sizeof title); below = advice(v, waited()); }
            ui_.text(title, ui_.box(Left, 42, W - 64, 44), ui::Light, 31, blocked_[0] ? ui::Problem : started_ ? ui::toneColour(tone(view_.state)) : ui::White);
            ui_.text(below, ui_.box(Left, 88, W - 64, 22), ui::Normal, 14, ui::Soft);
            ui_.rule(Left, 120, W - 64, ui::Line);
            ui_.cross(W - 42, 32, hot_ == CloseB ? ui::White : ui::Soft); ring(CloseB);
            if (started_) paintSession(); else paintStart();
            ui_.text(started_ && view_.live ? "F8: open and close      F9 in the game: start or call off a shared fight" : pad_.present() ? "F8 or both sticks: open and close      A: choose      B: back" : "F8: open and close      Tab: next      Enter: choose",
                ui_.box(Left, 434, W - 64, 18), ui::Normal, 12, ui::Faint);
        }
        BitBlt(screen, 0, 0, all.right, all.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc); EndPaint(window_, &ps);
    }
    // The in-game panel. Small while all is well and the friend is near.
    void paintPanel(POINT at) {
        const bool settled = view_.state == State::Linked && view_.metres < 15 && waited() >= 6;
        char title[96], detail[128], away[64]; distanceText(view_, away, sizeof away);
        const State s = view_.state;
        if (settled) { snprintf(title, sizeof title, "%s", friendLabel(view_)); detail[0] = 0; }
        else {
            headline(view_, title, sizeof title);
            const bool simple = s == State::Linked || s == State::Apart || s == State::CatchingUp || s == State::Checking || s == State::FriendBattle || s == State::MyBattle;
            if (view_.live && simple) snprintf(detail, sizeof detail, "%s   %s", s == State::Apart ? friendLabel(view_) : characterName(friendCharacter()), away);
            else snprintf(detail, sizeof detail, "%s", advice(view_, waited()));
        }
        const int bars = signalBars(view_);
        char key[320]; snprintf(key, sizeof key, "%s|%s|%d|%d|%d|%d|%d|%ld,%ld|%.2f", title, detail, bars, view_.live, int(view_.bearing / 3), int(view_.metres * 2), int(s), at.x, at.y, double(scale_));
        if (drawn_ == key) return;
        const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        float w = 0; const float h = settled ? 36 : 62, x = settled ? 44 : 72;
        {
            Gdiplus::Graphics g(dc); ui_.begin(g, scale_); wchar_t a[128];
            MultiByteToWideChar(CP_UTF8, 0, title, -1, a, 128); w = ui_.width(a, settled ? ui::Normal : ui::Strong, settled ? 14 : 16);
            MultiByteToWideChar(CP_UTF8, 0, detail, -1, a, 128); w = std::fmax(w, ui_.width(a, ui::Normal, 13));
        }
        w = std::fmin(620, x + w + 48);
        BITMAPINFO info{}; info.bmiHeader = {sizeof(BITMAPINFOHEADER), px(w), -px(h), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits{}; const HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp) {
            const HGDIOBJ old = SelectObject(dc, bmp);
            {
                Gdiplus::Bitmap image(px(w), px(h), px(w) * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
                Gdiplus::Graphics g(&image); g.Clear(Gdiplus::Color(0)); ui_.begin(g, scale_);
                const ui::ARGB c = ui::toneColour(tone(s));
                ui_.shade(ui_.box(0, 0, w, h), 0xDC1B2942, 0xA0304468, true); ui_.rule(0, h - 1, w, ui::Line); ui_.fill(ui_.box(0, 0, 3, h), c);
                ui_.dial(settled ? 25 : 38, h / 2, settled ? 12 : 23, view_.live, view_.bearing, view_.metres, s == State::Linked || s == State::Apart ? ui::Good : c);
                if (settled) ui_.text(title, ui_.box(x, 0, w - x - 36, h), ui::Normal, 14, ui::White);
                else { ui_.text(title, ui_.box(x, 9, w - x - 34, 22), ui::Strong, 16, c); ui_.text(detail, ui_.box(x, 32, w - x - 10, 18), ui::Normal, 13, 0xFFDDE6F2); }
                ui_.bars(w - 28, settled ? 25 : 26, bars, bars > 2 ? ui::Good : bars ? ui::Busy : ui::Problem);
                g.Flush(Gdiplus::FlushIntentionSync);
            }
            GdiFlush();
            SIZE size{px(w), px(h)}; POINT from{0, 0}; BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            if (UpdateLayeredWindow(panel_, screen, &at, &size, dc, &from, 0, &blend, ULW_ALPHA)) drawn_ = key;
            SelectObject(dc, old); DeleteObject(bmp);
        }
        DeleteDC(dc); ReleaseDC(nullptr, screen);
    }

    // ---- actions --------------------------------------------------------
    void say(const char* s, bool bad) { snprintf(message_, sizeof message_, "%s", s); bad_ = bad; redraw(); }
    static std::string textOf(HWND w) {
        wchar_t t[96]{}; char u[288]{}; GetWindowTextW(w, t, 96); WideCharToMultiByte(CP_UTF8, 0, t, -1, u, sizeof u, nullptr, nullptr); return u;
    }
    static bool tidy(const std::string& raw, char out[96]) { // finds an invite inside pasted text
        const size_t at = raw.find("LT9-"); size_t n = 0;
        for (size_t i = at; at != std::string::npos && i < raw.size() && n < 95; i++) if (raw[i] > ' ') out[n++] = raw[i];
        out[n] = 0;
        // A valid code always ends with the key's "==".
        if (char* end = std::strstr(out, "==")) end[2] = 0;
        uint32_t ip; uint8_t key[16]; return decodeInvite(out, ip, key);
    }
    std::string clipboard() {
        std::string s; if (!OpenClipboard(window_)) return s;
        if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* t = static_cast<const wchar_t*>(GlobalLock(h))) {
            char u[1024]; const int n = WideCharToMultiByte(CP_UTF8, 0, t, int(wcsnlen(t, 300)), u, sizeof u, nullptr, nullptr); if (n > 0) s.assign(u, size_t(n)); GlobalUnlock(h);
        }
        CloseClipboard(); return s;
    }
    void press(int t) {
        if (!usable(t)) return;
        if (t >= Pick0 && t <= Pick3) pickCharacter(t - Pick0);
        else switch (t) {
        case NameE: case InviteE: SetFocus(edit(t)); SendMessageW(edit(t), EM_SETSEL, 0, -1); break;
        case NetPrev: case NetNext: { const int n = int(addresses_.size()); address_ = (address_ + (t == NetNext ? 1 : n - 1)) % n; break; }
        case HostB: host(); break;
        case JoinB: join(); break;
        case CopyB: copy(); break;
        case BackB: case CloseB: show(false); break;
        case EndB: if (leaving()) disconnect(); else leaveAt_ = now(); break;
        }
        redraw();
    }
    void host() {
        uint8_t key[16]; char text[25], invite[96];
        if (BCryptGenRandom(nullptr, key, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return;
        encodeKey(key, text); snprintf(invite, sizeof invite, "LT9-%s-%s", addresses_[size_t(address_)].ip.c_str(), text);
        begin(false, invite);
    }
    void join() {
        char invite[96]; const std::string typed = textOf(invite_);
        const bool pasted = typed.empty();
        if (!tidy(pasted ? clipboard() : typed, invite)) {
            say(pasted ? "No invite copied yet. Copy the whole code your friend sent, starting with LT9." : "That isn't a complete invite. It starts with LT9 and ends with ==.", true); return;
        }
        begin(true, invite);
    }
    void begin(bool join, const char* invite) {
        const std::string name = textOf(name_); keepName(name);
        char error[128] = "Could not start the session.";
        if (!beginSession(join, invite, name.c_str(), error, sizeof error)) { say(error, true); return; }
        started_ = true; join_ = join; message_[0] = 0; leaveAt_ = copiedAt_ = -9999; hot_ = None; view_ = status.get(); since_ = now();
        SetWindowTextA(invite_, invite); SendMessageW(invite_, EM_SETREADONLY, TRUE, 0);
        SetFocus(window_); focus_ = join ? BackB : CopyB; layout(scale_);
    }
    void disconnect() {
        if (!started_) return;
        endSession(); started_ = false; view_ = View{}; view_.gladio = gladio_; SetWindowTextW(invite_, L""); SendMessageW(invite_, EM_SETREADONLY, FALSE, 0);
        focus_ = gladio_ ? JoinB : HostB; hot_ = None; layout(scale_); say("You left the session. The next one needs a new invite.", false);
    }
    void copy() {
        const std::string s = textOf(invite_); if (s.empty() || !OpenClipboard(window_)) return;
        EmptyClipboard();
        if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2)) {
            auto* w = static_cast<wchar_t*>(GlobalLock(h)); for (size_t i = 0; i <= s.size(); i++) w[i] = wchar_t(s.c_str()[i]);
            GlobalUnlock(h); if (SetClipboardData(CF_UNICODETEXT, h)) copiedAt_ = now(); else GlobalFree(h);
        }
        CloseClipboard();
    }
    void keepName(const std::string& name) {
        if (name == saved_) return;
        saved_ = name;
        if (GetFileAttributesW(ini_) == INVALID_FILE_ATTRIBUTES) // UTF-16, or Windows would lose letters outside the system's code page
            if (FILE* f = _wfopen(ini_, L"wb")) { const wchar_t head[] = L"\xFEFF[LucisTogether]\r\n"; fwrite(head, 2, wcslen(head), f); fclose(f); }
        wchar_t w[96]{}; MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, w, 96); WritePrivateProfileStringW(L"LucisTogether", L"Name", w, ini_);
    }
    void step(int dx, int dy) {
        RECT r[Count]; bool on[Count]; for (int i = 0; i < Count; i++) { r[i] = rect(i); on[i] = usable(i); }
        const bool from = keys_ || GetFocus() == name_ || GetFocus() == invite_;
        const int next = from ? nextTarget(r, on, Count, focus_, dx, dy) : focus_ >= 0 && usable(focus_) ? focus_ : started_ ? int(BackB) : int(JoinB);
        keys_ = true; if (next >= 0) aim(next);
    }
    void aim(int t) { focus_ = t; if (HWND e = edit(t)) { SetFocus(e); SendMessageW(e, EM_SETSEL, 0, -1); } else SetFocus(window_); redraw(); }
    void cycle(int way) {
        int t = keys_ || GetFocus() != window_ ? focus_ : way > 0 ? -1 : int(Count); keys_ = true;
        for (int i = 0; i < Count; i++) { t = (t + way + Count) % Count; if (usable(t)) { aim(t); return; } }
    }
    // True when the key was for the lobby.
    bool typed(const MSG& m) {
        if (m.message != WM_KEYDOWN || !(m.hwnd == window_ || m.hwnd == invite_ || m.hwnd == name_)) return false;
        const bool writing = m.hwnd != window_;
        switch (m.wParam) {
        case VK_ESCAPE: show(false); return true;
        case VK_TAB: cycle(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return true;
        case VK_UP: step(0, -1); return true;
        case VK_DOWN: step(0, 1); return true;
        case VK_LEFT: case VK_RIGHT: if (writing) return false; step(m.wParam == VK_LEFT ? -1 : 1, 0); return true;
        case VK_RETURN: if (m.lParam & 1 << 30) return true; // held down
            if (m.hwnd == invite_ && !started_) press(JoinB); else if (writing) cycle(1); else if (keys_) press(focus_); return true;
        }
        return false;
    }
    void controller() {
        const unsigned p = pad_.read(now());
        if (p & PadToggle) { show(!open_); return; }
        if (!open_ || !p) return;
        if (p & PadBack) { show(false); return; }
        if (p & PadGo) { if (!keys_) step(0, 0); else if (focus_ != NameE && focus_ != InviteE) press(focus_); return; }
        if (p & PadUp) step(0, -1); else if (p & PadDown) step(0, 1); else if (p & PadLeft) step(-1, 0); else if (p & PadRight) step(1, 0);
    }
    void redraw() { InvalidateRect(window_, nullptr, FALSE); }

    // ---- windows --------------------------------------------------------
    void listAdapters() {
        ULONG size = 32768; std::vector<uint8_t> b(size);
        auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());
        ULONG e = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, a, &size);
        if (e == ERROR_BUFFER_OVERFLOW) { b.resize(size); a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data()); e = GetAdaptersAddresses(AF_INET, 0, nullptr, a, &size); }
        const std::string keep = addresses_.empty() ? "" : addresses_[size_t(address_)].ip;
        addresses_.clear(); address_ = 0;
        for (; !e && a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp) continue;
            for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
                const auto* s = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr); char ip[16];
                if (s->sin_family != AF_INET || !privateAddress(s->sin_addr.s_addr) || (ntohl(s->sin_addr.s_addr) >> 24) == 127 || !inet_ntop(AF_INET, &s->sin_addr, ip, sizeof ip)) continue;
                addresses_.push_back({ip, a->FriendlyName});
            }
        }
        if (loopback_) addresses_.push_back({"127.0.0.1", L"This PC only"});
        for (size_t i = 0; i < addresses_.size(); i++) if (addresses_[i].ip == keep) address_ = int(i);
    }
    struct Find { HWND best; LONG area; };
    static BOOL CALLBACK consider(HWND w, LPARAM p) {
        DWORD pid; GetWindowThreadProcessId(w, &pid); wchar_t name[64]{}; GetClassNameW(w, name, 64);
        RECT r;
        if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) || !wcsncmp(name, L"LucisTogether", 13) || !GetClientRect(w, &r)) return TRUE;
        auto* f = reinterpret_cast<Find*>(p); const LONG area = r.right * r.bottom;
        if (area > f->area) *f = {w, area};
        return TRUE;
    }
    void font(HFONT& f, float height, const wchar_t* face, HWND user) {
        const HFONT old = f; f = CreateFontW(-px(height), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
        SendMessageW(user, WM_SETFONT, WPARAM(f), TRUE); if (old) DeleteObject(old);
    }
    void layout(float scale) {
        if (scale != scale_ || !code_) { scale_ = scale; font(plain_, 15, L"Segoe UI", name_); font(code_, 13, L"Consolas", invite_); }
        for (int t : {NameE, InviteE}) {
            const RECT r = rect(t); const int line = px(t == NameE ? 21 : 17), pad = px(8);
            if (shown(t)) SetWindowPos(edit(t), nullptr, r.left + pad, (r.top + r.bottom - line) / 2, r.right - r.left - 2 * pad, line, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            else ShowWindow(edit(t), SW_HIDE);
        }
        redraw();
    }
    void show(bool open) {
        if (open == open_) return;
        open_ = open; keys_ = false; leaveAt_ = -9999;
        if (open) {
            if (!started_) { listAdapters(); message_[0] = 0; }
            place(); ShowWindow(window_, SW_SHOW); ClipCursor(nullptr); redraw();
            // Allowed only while this process owns the foreground, which F8, the controller and the tray all ensure.
            SetForegroundWindow(window_); SetFocus(window_); SetTimer(window_, PadTick, 33, nullptr);
        } else { KillTimer(window_, PadTick); ShowWindow(window_, SW_HIDE); if (game_) SetForegroundWindow(game_); }
    }
    void place() {
        RECT r; if (!game_ || !GetWindowRect(game_, &r)) return;
        SetWindowPos(window_, HWND_TOPMOST, (r.left + r.right - px(W)) / 2, (r.top + r.bottom - px(H)) / 2, px(W), px(H), SWP_NOACTIVATE);
    }
    void follow() { // take over the bridge's news
        View v = status.get(); if (!started_) return;
        // The script renews itself every half minute, which looks like a short pause.
        if (v.state == State::Checking && view_.state == State::Linked) { if (!unsteady_) unsteady_ = now(); if (now() - unsteady_ < 1000) v.state = State::Linked; }
        else unsteady_ = 0;
        const bool invited = inviting();
        if (v.state != view_.state) { since_ = now(); log("Status: %d", int(v.state)); }
        view_ = v;
        if (invited != inviting()) { if (focus_ == CopyB || focus_ == InviteE) focus_ = BackB; if (GetFocus() == invite_) SetFocus(window_); layout(scale_); }
        if (open_) redraw();
    }
    void tick() {
        Find f{}; EnumWindows(consider, LPARAM(&f));
        if (f.area < 400 * 300) f.best = nullptr;     // splash screens and hidden helpers
        if (!f.best) { // loading or shutting down
            game_ = nullptr; if (IsWindowVisible(window_)) ShowWindow(window_, SW_HIDE); ShowWindow(panel_, SW_HIDE);
            if (tray_.hWnd) { Shell_NotifyIconW(NIM_DELETE, &tray_); tray_.hWnd = nullptr; }
            open_ = false; key(false); return;
        }
        const bool first = !game_; game_ = f.best;
        if (first) addTray();
        RECT r; GetClientRect(game_, &r);
        // As large as a 1080p screen would show it, and never larger than the game.
        const float s = std::fmax(1.f, std::fmin(std::fmin(2.5f, float(r.bottom) / 1080), float(r.right) / W));
        if (std::fabs(s - scale_) > 0.05f) layout(s);
        const HWND front = GetForegroundWindow();
        DWORD owner = 0; if (front) GetWindowThreadProcessId(front, &owner);
        const bool focused = owner == GetCurrentProcessId(), minimized = IsIconic(game_) != 0;
        key(focused);
        if (status.get().gladio && !gladio_) { gladio_ = true; redraw(); } // the script cannot switch back until a restart
        follow();
        if (!seen_ && focused) { seen_ = true; show(true); }     // first launch: offer the choice once
        if (focused && !open_) controller();                     // while open, its own timer reads faster
        const bool lobby = open_ && focused && !minimized, panel = started_ && !open_ && focused && !minimized;
        if (lobby) place();
        if (lobby != (IsWindowVisible(window_) != 0)) ShowWindow(window_, lobby ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (panel) { POINT at{px(20), px(20)}; ClientToScreen(game_, &at); paintPanel(at); SetWindowPos(panel_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE); }
        if (panel != (IsWindowVisible(panel_) != 0)) ShowWindow(panel_, panel ? SW_SHOWNOACTIVATE : SW_HIDE);
    }
    void key(bool on) { // F8 and F9 belong to us only while the game is in front
        if (on == hotkey_) return;
        if (on) { hotkey_ = RegisterHotKey(window_, Hotkey, MOD_NOREPEAT, VK_F8) != 0; if (hotkey_) RegisterHotKey(window_, FightKey, MOD_NOREPEAT, VK_F9); }
        else { UnregisterHotKey(window_, Hotkey); UnregisterHotKey(window_, FightKey); hotkey_ = false; }
    }
    void addTray() {
        tray_ = {}; tray_.cbSize = sizeof tray_; tray_.hWnd = window_; tray_.uID = 1; tray_.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
        tray_.uCallbackMessage = Tray; tray_.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512)); wcscpy(tray_.szTip, L"Lucis Together - click to open lobby");
        Shell_NotifyIconW(NIM_ADD, &tray_);
    }
    void menu() {
        POINT p; GetCursorPos(&p); HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, MenuOpen, L"Open lobby"); AppendMenuW(m, started_ ? MF_STRING : MF_STRING | MF_GRAYED, MenuEnd, L"Leave session");
        SetForegroundWindow(window_);
        const int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window_, nullptr); DestroyMenu(m);
        if (c == MenuOpen) fromTray(); else if (c == MenuEnd) disconnect();
    }
    void fromTray() { if (game_) { if (IsIconic(game_)) ShowWindowAsync(game_, SW_RESTORE); open_ = false; show(true); } }
    LRESULT handle(HWND w, UINT m, WPARAM a, LPARAM b) {
        if (w != window_) return DefWindowProcW(w, m, a, b);
        if (m == taskbar_ && taskbar_ && game_) { addTray(); return 0; }
        switch (m) {
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_TIMER: if (a == PadTick) { if (hotkey_) controller(); } else tick(); return 0; // hotkey_: the game or lobby is in front
        case WM_HOTKEY: if (a == Hotkey) show(!open_); else if (started_ && !open_) pressFight(); return 0;
        case WM_MOUSEMOVE: { const int h = hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); if (h != hot_) { hot_ = h; redraw(); } return 0; }
        case WM_LBUTTONDOWN: keys_ = false; SetFocus(window_); redraw(); return 0;
        case WM_LBUTTONUP: press(hit(GET_X_LPARAM(b), GET_Y_LPARAM(b))); return 0;
        case WM_COMMAND: {
            const int what = HIWORD(a);
            if (what == EN_SETFOCUS) focus_ = LOWORD(a) == NameId ? NameE : InviteE;
            if (what == EN_CHANGE || what == EN_SETFOCUS || what == EN_KILLFOCUS) redraw();
            return 0;
        }
        case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC:
            SetTextColor(HDC(a), ui::TextRef); SetBkColor(HDC(a), ui::FieldRef); return LRESULT(field_);
        case WM_CLOSE: show(false); return 0;
        case Tray: if (LOWORD(b) == WM_LBUTTONUP) fromTray(); else if (LOWORD(b) == WM_RBUTTONUP) menu(); return 0;
        }
        return DefWindowProcW(w, m, a, b);
    }
    static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
        if (m == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams));
        auto* self = reinterpret_cast<Lobby*>(GetWindowLongPtrW(w, GWLP_USERDATA));
        return self ? self->handle(w, m, a, b) : DefWindowProcW(w, m, a, b);
    }
public:
    // problem: shown in red when the game build is not supported.
    void run(HINSTANCE module, const char* problem, bool loopback, const wchar_t* ini) {
        module_ = module; loopback_ = loopback; ini_ = ini; snprintf(blocked_, sizeof blocked_, "%s", problem);
        if (!ui_.start()) { log("GDI+ failed to start"); return; }
        if (GetPrivateProfileIntW(L"LucisTogether", L"Controller", 1, ini)) pad_.load();
        field_ = CreateSolidBrush(ui::FieldRef);
        WNDCLASSEXW c{}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = module; c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); c.lpszClassName = L"LucisTogetherLobby";
        if (!RegisterClassExW(&c)) return;
        window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, c.lpszClassName, L"Lucis Together", WS_POPUP | WS_CLIPCHILDREN, 0, 0, W, H, nullptr, nullptr, module, this);
        panel_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, c.lpszClassName, L"Lucis Together status", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, module, this);
        if (!window_ || !panel_) { log("Lobby window failed (%lu)", GetLastError()); return; }
        SetLayeredWindowAttributes(window_, 0, 246, LWA_ALPHA);
        for (HWND* e : {&name_, &invite_})
            *e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 1, 1, window_, HMENU(INT_PTR(e == &name_ ? NameId : InviteId)), module, nullptr);
        SendMessageW(name_, EM_SETLIMITTEXT, 16, 0); SendMessageW(invite_, EM_SETLIMITTEXT, 90, 0);
        wchar_t name[17]{}; GetPrivateProfileStringW(L"LucisTogether", L"Name", L"", name, 17, ini); SetWindowTextW(name_, name); saved_ = textOf(name_);
        taskbar_ = RegisterWindowMessageW(L"TaskbarCreated");
        layout(1); SetTimer(window_, Tick, 100, nullptr); log("Lobby ready");
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) { if (typed(m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    }
};
} // namespace lt
