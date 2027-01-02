// Shows every lobby and panel state over a picture and saves each as a PNG:
//   preview.exe <picture or -> <output folder> [height]
// The words and drawing are the DLL's own. The states are made up.
#include "lobby.h"
using namespace lt;
bool lt::beginSession(bool, const char*, const char*, char*, int) { return true; }
void lt::endSession() {}
void lt::startDebug() {}
void lt::goToFriend() {}
void lt::pressFight() {}
static Lobby lobby; static HWND game; static Gdiplus::Bitmap* back; static std::wstring out;
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m != WM_PAINT) return DefWindowProcW(w, m, a, b);
    PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT r; GetClientRect(w, &r);
    { Gdiplus::Graphics g(dc); if (back && back->GetLastStatus() == Gdiplus::Ok) g.DrawImage(back, 0, 0, r.right, r.bottom); else g.Clear(Gdiplus::Color(0xFF6D7F8C)); }
    EndPaint(w, &ps); return 0;
}
static void pump(int ms) { for (const DWORD end = GetTickCount() + DWORD(ms); GetTickCount() < end; Sleep(5)) for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) { TranslateMessage(&m); DispatchMessageW(&m); } }
static void shot(const wchar_t* name) {
    pump(450); RECT r; GetClientRect(game, &r); POINT o{0, 0}; ClientToScreen(game, &o);
    HDC s = GetDC(nullptr), dc = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, r.right, r.bottom); const HGDIOBJ old = SelectObject(dc, b);
    BitBlt(dc, 0, 0, r.right, r.bottom, s, o.x, o.y, SRCCOPY | CAPTUREBLT); SelectObject(dc, old);
    { Gdiplus::Bitmap image(b, nullptr); const CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}}; image.Save((out + L"/" + name + L".png").c_str(), &png, nullptr); }
    DeleteObject(b); DeleteDC(dc); ReleaseDC(nullptr, s); wprintf(L"%ls\n", name);
}
static HWND window() { return FindWindowW(L"LucisTogetherLobby", L"Lucis Together"); }
static HWND hint() { return FindWindowW(L"LucisTogetherLobby", L"Lucis Together status"); }
static void click(int x, int y) {
    const HWND w = window(); RECT r; GetClientRect(w, &r); const float s = float(r.right) / float(r.right) * float(r.bottom) / 720; // menu units
    SendMessageW(w, WM_LBUTTONUP, 0, MAKELPARAM(int(float(x) * s), int(float(y) * s)));
}
static void toggle() { PostMessageW(window(), WM_HOTKEY, 1, 0); }
int wmain(int c, wchar_t** v) {
    if (c < 3) return 2;
    SetProcessDPIAware(); const int h = c > 3 ? _wtoi(v[3]) : 720; out = v[2];
    ULONG_PTR token; Gdiplus::GdiplusStartupInput in; Gdiplus::GdiplusStartup(&token, &in, nullptr);
    back = new Gdiplus::Bitmap(v[1]);
    WNDCLASSW k{}; k.lpfnWndProc = proc; k.lpszClassName = L"Preview"; RegisterClassW(&k);
    game = CreateWindowExW(0, L"Preview", L"FFXV", WS_POPUP | WS_VISIBLE, 0, 0, h * 16 / 9, h, nullptr, nullptr, nullptr, nullptr);
    SetForegroundWindow(game); pump(300);
    CreateThread(nullptr, 0, [](void*) -> DWORD { lobby.run(GetModuleHandleW(nullptr), "", true, L"C:\\none\\none.ini"); return 0; }, nullptr, 0, nullptr);
    for (int i = 0; i < 50 && !(hint() && IsWindowVisible(hint())); i++) { SetForegroundWindow(game); if (i % 5 == 4) { SetCursorPos(30, h - 30); mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0); mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0); } pump(200); }
    if (!hint() || !IsWindowVisible(hint())) { puts("the hint did not show"); return 1; }
    shot(L"0-hint"); toggle(); pump(300);
    if (!IsWindowVisible(window())) { puts("lobby did not open"); return 1; }
    SetWindowTextW(GetDlgItem(window(), 12), L"Nyx"); shot(L"1-start");
    SetWindowTextW(GetDlgItem(window(), 10), L"LTX-192.168"); click(200, 187); shot(L"2-bad-invite"); click(640, 402);
    View a; a.state = State::Waiting; status.set(a); click(200, 156); shot(L"3-host-waiting");
    a.live = true; a.state = State::Linked; a.metres = 6; a.bearing = -50; a.ack = 215; a.friendCharacter = 1; strcpy(a.friendName, "Crowe"); status.set(a); shot(L"4-host-together");
    a.state = State::Apart; a.metres = 134; a.bearing = 65; a.climb = 9; status.set(a); shot(L"5-lobby-apart");
    toggle(); shot(L"6-panel-apart");
    a.state = State::Linked; a.metres = 6; a.climb = 0; a.bearing = -50; status.set(a); shot(L"7-panel-together"); pump(6500); shot(L"8-panel-settled");
    a.state = State::Holding; a.ack = 800; status.set(a); shot(L"9-panel-weak");
    a.state = State::FriendAway; a.ack = 215; status.set(a); shot(L"14-friend-in-menu");
    a.state = State::Lost; a.live = false; status.set(a); shot(L"10-panel-lost");
    a.state = State::Left; status.set(a); shot(L"15-friend-left");
    a.state = State::NoScript; status.set(a); toggle(); shot(L"11-no-mod");
    toggle(); a.state = State::Off; status.set(a); menus.pretend(Menus::Main); shot(L"12-main-menu-entry");
    a.state = State::Linked; a.live = true; status.set(a); SetCursorPos(h * 200 / 720, h * 346 / 720); menus.pretend(Menus::Esc); shot(L"13-esc-menu-entry");
    // The second player: at the main menu, then far away, then on the way.
    menus.pretend(Menus::Nothing); toggle(); pump(300); click(200, 218); click(550, 402); SetWindowTextW(GetDlgItem(window(), 10), L"LTX-192.168.1.20-AAECAwQFBgcICQoLDA0ODw=="); click(200, 187);
    View j; j.join = true; j.state = State::Title; j.fresh = true; j.live = true; j.placed = false; j.ack = 215; strcpy(j.friendName, "Nyx"); status.set(j); pump(400); click(640, 402); shot(L"15-join-main-menu"); // the click closes a notice: there is no Steam here
    { std::vector<uint8_t> save(20000); uint8_t p[Share::Piece]{}; Note n; n.kind = Note::Offer; n.id = 5; n.size = 20000; sha256(save.data(), save.size(), n.bits); share.ask(5); share.heard(true, n); for (uint32_t i = 0; i < 20; i++) share.arrived(5, i, p); }
    shot(L"18-story-ready"); click(730, 402); share.reset();
    j.state = State::Apart; j.placed = j.canGo = true; j.metres = 5200; j.bearing = 40; j.friendCharacter = 0; status.set(j); pump(300); SetCursorPos(h * 200 / 720, h * 187 / 720); shot(L"16-go-to-friend");
    j.state = State::Travelling; j.canGo = false; status.set(j); shot(L"17-going");
    return 0;
}
