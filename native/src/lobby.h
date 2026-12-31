// The lobby, status strip and tray icon, on the DLL's own thread. They are
// ordinary Windows windows above the game, so exclusive fullscreen hides them.
// Nothing hooks the game's input or rendering.
#pragma once
#include "bridge.h"
#include <iphlpapi.h>
#include <shellapi.h>
#include <windowsx.h>
#include <string>
#include <vector>

namespace lt {
// Supplied by dllmain.cpp.
bool beginSession(bool join, const char* invite, char* error, int size);
void endSession();
void pressFight();   // starts the shared fight with the friend, or calls it off

class Lobby {
    static constexpr COLORREF Bg = RGB(12, 21, 38), Aqua = RGB(111, 230, 214), Pale = RGB(176, 198, 219), Dark = RGB(31, 52, 76),
                              White = RGB(255, 255, 255), Wheat = RGB(245, 222, 179), Salmon = RGB(250, 128, 114);
    enum { Edit = 10, Adapters = 11, Tick = 1, Hotkey = 1, FightKey = 2, Tray = WM_APP + 1, MenuOpen = 20, MenuEnd = 21 };
    enum Button { None = -1, HostB, JoinB, CopyB, BackB, HideB, EndB, Count };
    HINSTANCE module_{}; HWND window_{}, strip_{}, edit_{}, combo_{}, game_{};
    HFONT big_{}, normal_{}, small_{}, code_{}; HBRUSH back_{}, field_{};
    std::vector<std::string> addresses_;
    char message_[128] = "Use the same open area on both saves.", stage_[64]{}, details_[128]{}, fight_[96]{}, blocked_[128]{};
    float scale_ = 1; bool open_{}, started_{}, join_{}, gladio_{}, linked_{}, hotkey_{}, loopback_{}, copied_{}, seen_{};
    Button hot_ = None; NOTIFYICONDATAW tray_{}; UINT taskbar_{};

    int px(float v) const { return int(v * scale_ + 0.5f); }
    RECT rect(Button b) const {
        float x = 0, y = 250, w = 224, h = 44;
        switch (b) { case HostB: case CopyB: x = 28; break; case JoinB: case BackB: x = 268; break;
                     case HideB: x = 414; y = 29; w = 78; h = 36; break; default: x = 388; y = 344; w = 104; h = 28; }
        return {px(x), px(y), px(x + w), px(y + h)};
    }
    bool shown(Button b) const {
        switch (b) { case HostB: return !started_ && !gladio_; case JoinB: return !started_;
                     case CopyB: return started_ && !join_; case BackB: case EndB: return started_; default: return true; }
    }
    const char* label(Button b) const {
        switch (b) { case HostB: return "Host    /    Noctis"; case JoinB: return "Join    /    Gladio"; case CopyB: return copied_ ? "Copied" : "Copy invite";
                     case BackB: return "Return to game"; case HideB: return "Hide"; default: return "Disconnect"; }
    }
    Button hit(int x, int y) const {
        for (int i = 0; i < Count; i++) { const RECT r = rect(Button(i)); if (shown(Button(i)) && PtInRect(&r, {x, y})) return Button(i); }
        return None;
    }
    static void put(HDC dc, HFONT f, COLORREF c, RECT r, const char* s, UINT how = DT_LEFT | DT_SINGLELINE) {
        SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT);
        DrawTextA(dc, s, -1, &r, how | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    RECT line(float y, float h, float right = 492) const { return {px(28), px(y), px(right), px(y + h)}; }
    void paint(HWND w) {
        PAINTSTRUCT ps; HDC screen = BeginPaint(w, &ps); RECT all; GetClientRect(w, &all);
        HDC dc = CreateCompatibleDC(screen); HBITMAP bmp = CreateCompatibleBitmap(screen, all.right, all.bottom);
        const HGDIOBJ old = SelectObject(dc, bmp), font = GetCurrentObject(dc, OBJ_FONT);
        FillRect(dc, &all, back_);
        auto fill = [&](RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); };
        if (w == strip_) {
            char title[96]; snprintf(title, sizeof title, "%s    /    %s", join_ ? "JOIN" : "HOST", stage_);
            put(dc, normal_, linked_ ? Aqua : Wheat, {px(12), px(6), all.right - px(6), px(28)}, title);
            put(dc, small_, White, {px(12), px(30), all.right - px(6), px(52)}, fight_[0] ? fight_ : details_);
        } else {
            fill({0, 0, all.right, px(3)}, Aqua);
            put(dc, small_, Aqua, line(20, 20, 400), "L U C I S    T O G E T H E R      /      2.0 alpha");
            put(dc, big_, White, line(44, 42, 400), "Party session");
            put(dc, normal_, Pale, line(94, 24), !started_ ? (gladio_ ? "You are Gladio. Paste an invite to join again." : "Host on your LAN or paste an invite to join.")
                : join_ ? "Joining as Gladio. Return to the game to switch." : "Hosting as Noctis. Share the code privately.");
            put(dc, small_, Aqua, line(180, 20), "INVITE CODE");
            for (int i = 0; i < Count; i++) {
                const Button b = Button(i); if (!shown(b)) continue;
                const RECT r = rect(b); const bool primary = b == HostB || b == CopyB || (gladio_ && b == JoinB);
                fill(r, primary ? Aqua : hot_ == b ? RGB(50, 78, 108) : Dark);
                put(dc, b == EndB ? small_ : normal_, primary ? Bg : White, r, label(b), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            const bool bad = blocked_[0] != 0;
            put(dc, normal_, bad ? Salmon : linked_ ? Aqua : White, line(306, 24), bad ? blocked_ : started_ ? stage_ : message_);
            put(dc, small_, Pale, line(330, 18, 380), started_ ? details_ : "");
            put(dc, small_, Pale, line(354, 20, 380), "F8 opens and closes this lobby. F9 starts a shared fight.");
        }
        BitBlt(screen, 0, 0, all.right, all.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, font); SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc); EndPaint(w, &ps);
    }
    void setText(const char* s) { SetWindowTextA(edit_, s); }
    void press(Button b) {
        if (b == HostB || b == JoinB) {
            char invite[96]{};
            if (b == JoinB) {
                char raw[96]{}; GetWindowTextA(edit_, raw, sizeof raw);
                int n = 0; for (const char* c = raw; *c; c++) if (*c > ' ') invite[n++] = *c;
                uint32_t ip; uint8_t key[16];
                if (!decodeInvite(invite, ip, key)) { snprintf(message_, sizeof message_, "Paste the full LT9 invite from your host."); redraw(); return; }
            } else {
                const int i = int(SendMessageW(combo_, CB_GETCURSEL, 0, 0));
                uint8_t key[16]; char text[25];
                if (i < 0 || i >= int(addresses_.size())) { snprintf(message_, sizeof message_, "No active LAN adapter found."); redraw(); return; }
                if (BCryptGenRandom(nullptr, key, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return;
                encodeKey(key, text); snprintf(invite, sizeof invite, "LT9-%s-%s", addresses_[size_t(i)].c_str(), text);
            }
            if (!beginSession(b == JoinB, invite, message_, sizeof message_)) { redraw(); return; }
            started_ = true; join_ = b == JoinB; copied_ = false; setText(invite);
            SendMessageW(edit_, EM_SETREADONLY, TRUE, 0); EnableWindow(combo_, FALSE);
            if (join_) show(false);
        } else if (b == CopyB) copy();
        else if (b == BackB || b == HideB) show(false);
        else if (b == EndB) disconnect();
        redraw();
    }
    void disconnect() {
        if (!started_) return;
        endSession(); started_ = linked_ = false; setText("");
        SendMessageW(edit_, EM_SETREADONLY, FALSE, 0); EnableWindow(combo_, TRUE);
        snprintf(message_, sizeof message_, "Disconnected. A new session needs a new invite.");
        redraw();
    }
    void copy() {
        wchar_t text[96]; const int n = GetWindowTextW(edit_, text, 96);
        if (n <= 0 || !OpenClipboard(window_)) { snprintf(message_, sizeof message_, "Select the code and press Ctrl+C."); return; }
        EmptyClipboard();
        if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size_t(n + 1) * 2)) {
            memcpy(GlobalLock(h), text, size_t(n + 1) * 2); GlobalUnlock(h);
            if (SetClipboardData(CF_UNICODETEXT, h)) copied_ = true; else GlobalFree(h);
        }
        CloseClipboard();
    }
    void redraw() { InvalidateRect(window_, nullptr, FALSE); InvalidateRect(strip_, nullptr, FALSE); }
    void listAdapters() {
        ULONG size = 32768; std::vector<uint8_t> b(size);
        auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());
        ULONG e = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, a, &size);
        if (e == ERROR_BUFFER_OVERFLOW) { b.resize(size); a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data()); e = GetAdaptersAddresses(AF_INET, 0, nullptr, a, &size); }
        const int keep = int(SendMessageW(combo_, CB_GETCURSEL, 0, 0));
        SendMessageW(combo_, CB_RESETCONTENT, 0, 0); addresses_.clear();
        for (; !e && a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp) continue;
            for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
                const auto* s = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
                if (s->sin_family != AF_INET || !privateAddress(s->sin_addr.s_addr) || (ntohl(s->sin_addr.s_addr) >> 24) == 127) continue;
                char ip[16]; if (!inet_ntop(AF_INET, &s->sin_addr, ip, sizeof ip)) continue;
                wchar_t text[160]; _snwprintf(text, 159, L"%hs   /   %ls", ip, a->FriendlyName); text[159] = 0;
                SendMessageW(combo_, CB_ADDSTRING, 0, LPARAM(text)); addresses_.push_back(ip);
            }
        }
        if (loopback_) { SendMessageW(combo_, CB_ADDSTRING, 0, LPARAM(L"127.0.0.1   /   Second copy on this PC")); addresses_.push_back("127.0.0.1"); }
        SendMessageW(combo_, CB_SETCURSEL, WPARAM(keep >= 0 && keep < int(addresses_.size()) ? keep : 0), 0);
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
    void font(HFONT& f, int height, int weight, const wchar_t* face) {
        if (f) DeleteObject(f);
        f = CreateFontW(-px(float(height)), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    }
    void layout(float scale) {
        scale_ = scale;
        font(big_, 29, FW_NORMAL, L"Segoe UI"); font(normal_, 15, FW_SEMIBOLD, L"Segoe UI"); font(small_, 13, FW_NORMAL, L"Segoe UI"); font(code_, 15, FW_NORMAL, L"Consolas");
        SetWindowPos(combo_, nullptr, px(28), px(130), px(464), px(200), SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(edit_, nullptr, px(28), px(204), px(464), px(30), SWP_NOZORDER | SWP_NOACTIVATE);
        SendMessageW(combo_, WM_SETFONT, WPARAM(normal_), TRUE); SendMessageW(edit_, WM_SETFONT, WPARAM(code_), TRUE);
    }
    void show(bool open) {
        if (open == open_) return;
        open_ = open;
        if (open) {
            if (!started_) listAdapters();
            place(); ShowWindow(window_, SW_SHOW); ClipCursor(nullptr);
            // Allowed only while this process owns the foreground, which F8 and the tray both ensure.
            SetForegroundWindow(window_);
        } else { ShowWindow(window_, SW_HIDE); if (game_) SetForegroundWindow(game_); }
    }
    static void put(HWND w, int x, int y, int width, int height) {
        SetWindowPos(w, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
    }
    void place() {
        RECT r; if (!game_ || !GetWindowRect(game_, &r)) return;
        // Raising the lobby would cover its own open address list.
        if (!SendMessageW(combo_, CB_GETDROPPEDSTATE, 0, 0))
            put(window_, (r.left + r.right - px(520)) / 2, (r.top + r.bottom - px(388)) / 2, px(520), px(388));
        put(strip_, r.left + px(24), r.top + px(50), px(430), px(56));
    }
    void tick() {
        Find f{}; EnumWindows(consider, LPARAM(&f));
        if (f.area < 400 * 300) f.best = nullptr;     // splash screens and hidden helpers
        if (!f.best) { // loading or shutting down
            game_ = nullptr; if (IsWindowVisible(window_)) ShowWindow(window_, SW_HIDE); ShowWindow(strip_, SW_HIDE);
            if (tray_.hWnd) { Shell_NotifyIconW(NIM_DELETE, &tray_); tray_.hWnd = nullptr; }
            open_ = false; key(false); return;
        }
        const bool first = !game_; game_ = f.best;
        if (first) addTray();
        RECT r; GetClientRect(game_, &r);
        const float s = std::fmax(1.f, std::fmin(2.5f, float(r.bottom) / 1080));
        if (std::fabs(s - scale_) > 0.05f) { layout(s); redraw(); }
        const HWND front = GetForegroundWindow();
        DWORD owner = 0; if (front) GetWindowThreadProcessId(front, &owner);
        const bool focused = owner == GetCurrentProcessId(), minimized = IsIconic(game_) != 0;
        key(focused);
        char stage[64], details[128], fight[96]; bool linked, gladio;
        status.getFight(fight); if (strcmp(fight, fight_)) { strcpy(fight_, fight); redraw(); }
        status.get(stage, details, linked, gladio);
        if (gladio) gladio_ = true;                    // the script cannot switch back until a restart
        if (strcmp(stage, stage_) || strcmp(details, details_) || linked != linked_) { strcpy(stage_, stage); strcpy(details_, details); linked_ = linked && started_; redraw(); }
        if (!seen_ && focused) { seen_ = true; show(true); }     // first launch: offer the choice once
        const bool lobby = open_ && focused && !minimized, strip = started_ && !open_ && focused && !minimized;
        if (lobby || strip) place();
        if (lobby != (IsWindowVisible(window_) != 0)) ShowWindow(window_, lobby ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (strip != (IsWindowVisible(strip_) != 0)) ShowWindow(strip_, strip ? SW_SHOWNOACTIVATE : SW_HIDE);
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
        AppendMenuW(m, MF_STRING, MenuOpen, L"Open lobby"); AppendMenuW(m, started_ ? MF_STRING : MF_STRING | MF_GRAYED, MenuEnd, L"Disconnect");
        SetForegroundWindow(window_);
        const int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window_, nullptr); DestroyMenu(m);
        if (c == MenuOpen) fromTray(); else if (c == MenuEnd) disconnect();
    }
    void fromTray() { if (game_) { if (IsIconic(game_)) ShowWindowAsync(game_, SW_RESTORE); open_ = false; show(true); } }
    LRESULT handle(HWND w, UINT m, WPARAM a, LPARAM b) {
        if (m == taskbar_ && taskbar_ && w == window_ && game_) { addTray(); return 0; }
        switch (m) {
        case WM_PAINT: paint(w); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_TIMER: tick(); return 0;
        case WM_HOTKEY: if (a == Hotkey) show(!open_); else if (started_ && !open_) pressFight(); return 0;
        case WM_MOUSEMOVE: { const Button h = hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); if (h != hot_) { hot_ = h; redraw(); } return 0; }
        case WM_LBUTTONUP: if (w == window_) { const Button h = hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); if (h != None) press(h); } return 0;
        case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: case WM_CTLCOLORLISTBOX:
            SetTextColor(HDC(a), White); SetBkColor(HDC(a), Dark); return LRESULT(field_);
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
    void run(HINSTANCE module, const char* problem, bool loopback) {
        module_ = module; loopback_ = loopback; snprintf(blocked_, sizeof blocked_, "%s", problem);
        back_ = CreateSolidBrush(Bg); field_ = CreateSolidBrush(Dark);
        WNDCLASSEXW c{}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = module; c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); c.lpszClassName = L"LucisTogetherLobby";
        if (!RegisterClassExW(&c)) return;
        window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, c.lpszClassName, L"Lucis Together", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 520, 388, nullptr, nullptr, module, this);
        strip_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, 0, 0, 430, 56, nullptr, nullptr, module, this);
        if (!window_ || !strip_) { log("Lobby window failed (%lu)", GetLastError()); return; }
        SetLayeredWindowAttributes(strip_, 0, 235, LWA_ALPHA);
        combo_ = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 1, 1, window_, HMENU(INT_PTR(Adapters)), module, nullptr);
        edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, window_, HMENU(INT_PTR(Edit)), module, nullptr);
        SendMessageW(edit_, EM_SETLIMITTEXT, 80, 0);
        taskbar_ = RegisterWindowMessageW(L"TaskbarCreated");
        layout(1); SetTimer(window_, Tick, 100, nullptr); log("Lobby ready");
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) {
            if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { show(false); continue; }
            if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN && m.hwnd == edit_ && !started_) { press(JoinB); continue; }
            TranslateMessage(&m); DispatchMessageW(&m);
        }
    }
};
} // namespace lt
