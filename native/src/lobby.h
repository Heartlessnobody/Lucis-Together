// The lobby, the in-game panel and the tray icon, on the DLL's own thread. They
// are ordinary Windows windows above the game, so exclusive fullscreen hides
// them. Nothing hooks the game's input or rendering. ui_status.h holds the
// words, ui_draw.h the drawing, ui_pad.h the controller and roster.h the party.
#pragma once
#include "bridge.h"
#include "menus.h"
#include "roster.h"
#include "story.h"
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
void goToFriend();
void pressFight();   // starts the shared fight with the friend, or calls it off
void startDebug();   // lets the debug page work without a session

class Lobby {
    // Positions are those of FFXV's menus on a 1280x720 screen. Everything scales with the game's height.
    static constexpr float RowX = 64, RowY = 142, RowW = 402, RowH = 27.5f, RowStep = 31.3f, PlateY = 540;
    enum { InviteId = 10, NameId = 12, Tick = 1, PadTick = 2, Hotkey = 1, FightKey = 2, Tray = WM_APP + 1, Draw = WM_APP + 2, MenuOpen = 20, MenuEnd = 21 };
    enum Target { None = -1, HostB, JoinB, InviteE, NameE, NetB, BackB, CopyB, GoB, StoryB, EndB, DebugB, KindB, SpawnB, BeatB, ClearB, CalmB, Pick0, Pick3 = Pick0 + 3, NetPrev, NetNext, Yes, No, Count };
    struct Address { std::string ip; std::wstring name; };
    HINSTANCE module_{}; HWND window_{}, panel_{}, entry_{}, invite_{}, name_{}, game_{};
    ui::Canvas ui_; ui::Sheet page_, strip_, line_; Pad pad_;
    std::vector<Address> addresses_; int address_{};
    const wchar_t* ini_ = L""; std::string saved_;
    enum Question { Told, Quit, Give, Restart };
    char blocked_[160]{}, box_[200]{}; int asking_{};          // box_: text of the open dialog. asking_: the Question it asks, 0 for a plain notice
    char tale_[120]{}; bool offered_{}, met_{}, resumed_{};    // tale_: news about the shared story. offered_: its question was shown. met_: the host was asked. resumed_: joined again after the restart
    View view_{}; int64_t since_{}, unsteady_{}, copiedAt_ = -9999, startedAt_{}, openedAt_{}, hintAt_{}; int taken_{};
    std::string drawn_, shown_, lined_;                                // what the panel and the menu last showed
    float scale_ = 1, wide_ = 1280; bool open_{}, debug_{}, started_{}, join_{}, gladio_{}, hotkey_{}, loopback_{}, seen_{}, dirty_{};
    int kind_{}; int focus_ = HostB; NOTIFYICONDATAW tray_{}; UINT taskbar_{};

    static int64_t now() { return int64_t(GetTickCount64()); }
    int px(float v) const { return int(v * scale_ + 0.5f); }
    int waited() const { return int((now() - since_) / 1000); }
    bool dialog() const { return box_[0] != 0; }
    HWND edit(int t) const { return t == NameE ? name_ : t == InviteE ? invite_ : nullptr; }
    bool writing() const { const HWND f = GetFocus(); return f && (f == name_ || f == invite_); }

    // ---- layout ---------------------------------------------------------
    std::vector<int> rows() const {
        if (debug_) return {BackB, KindB, SpawnB, BeatB, ClearB, CalmB};
        if (!started_) return {HostB, JoinB, InviteE, NameE, NetB, BackB, DebugB};
        if (join_) { std::vector<int> r{BackB}; if (view_.canGo) r.push_back(GoB); if (view_.live && (story.on() || (view_.state == State::Title && view_.fresh))) r.push_back(StoryB); r.push_back(EndB); r.push_back(DebugB); return r; }
        return {BackB, CopyB, EndB, DebugB};
    }
    int arrows() const { return debug_ ? int(KindB) : int(NetB); } // the row that < and > belong to
    float plateX(int i) const { return wide_ - 1280 + 541 + 199.f * float(i); }
    void place(int t, float& x, float& y, float& w, float& h) const {
        x = y = w = h = 0;
        if (t == Yes || t == No) { w = 150; h = RowH; x = wide_ / 2 + (t == Yes ? -w - 12 : 12); y = 388; if (!asking_) x = wide_ / 2 - w / 2; return; }
        if (t >= Pick0 && t <= Pick3) { if (debug_) return; x = plateX(t - Pick0) - 74; y = PlateY - 74; w = h = 148; return; }
        const auto list = rows(); const int row = t == NetPrev || t == NetNext ? arrows() : t;
        for (size_t i = 0; i < list.size(); i++) if (list[i] == row) { x = RowX; y = RowY + RowStep * float(i); w = RowW; h = RowH; }
        if (w > 0 && t == NetPrev) { x += 100; w = 24; } else if (w > 0 && t == NetNext) { x += RowW - 40; w = 24; }
    }
    RECT rect(int t) const { float x, y, w, h; place(t, x, y, w, h); return {px(x), px(y), px(x + w), px(y + h)}; }
    bool usable(int t) const {
        if (t < 0) return false;
        if (dialog()) return t == No || (t == Yes && asking_);
        if (t == Yes || t == No) return false;
        const RECT r = rect(t); if (r.right <= r.left) return false;
        if (t == BackB) return true;
        if (blocked_[0]) return false;
        if (t == SpawnB || t == BeatB || t == ClearB || t == CalmB) return !(started_ && join_) && lt::debug.get(now()).ready;
        if (debug_ && (t == NetPrev || t == NetNext)) return true;
        if (t == StoryB) { const auto g = share.guest(); return !story.closing() && g != Share::Guest::Asking && g != Share::Guest::Getting; }
        if (t == HostB) return !gladio_ && !addresses_.empty();
        if (t == NetB || t == NetPrev || t == NetNext) return !gladio_ && addresses_.size() > 1;
        if (t >= Pick0 && t <= Pick3) return started_;
        return true;
    }
    int hit(int x, int y) const {
        for (int i = Count - 1; i >= 0; i--) { const RECT r = rect(i); if (usable(i) && PtInRect(&r, {x, y})) return i; }
        return None;
    }

    // ---- painting -------------------------------------------------------
    const char* label(int t) const {
        switch (t) { case HostB: return "Host a session"; case JoinB: return "Join a friend"; case InviteE: return "Invite"; case NameE: return "Your name"; case NetB: return "Network";
                     case DebugB: return "Debug"; case KindB: return "Enemy"; case SpawnB: return "Spawn it"; case BeatB: return "Beat all enemies"; case ClearB: return "Remove all enemies"; case CalmB: return "End the battle";
                     case BackB: return debug_ ? "Back" : started_ ? "Resume" : "Return to game"; case CopyB: return "Copy invite"; case GoB: return "Go to your friend"; case StoryB: return story.on() ? "Newest save" : "Join their story"; case EndB: return "Leave session"; default: return ""; }
    }
    std::string help(int t) const {
        if (blocked_[0]) return blocked_;
        if (debug_ && (t == NetPrev || t == NetNext)) t = KindB;
        if (t == NetB || t == NetPrev || t == NetNext) return addresses_.empty() ? "No private network found." : "Host on " + narrow(addresses_[size_t(address_)].name.c_str()) + ", address " + addresses_[size_t(address_)].ip + ".";
        if (t >= Pick0 && t <= Pick3) {
            char why[96] = ""; if (t - Pick0 == myCharacter()) return std::string("You are playing ") + characterName(t - Pick0) + ".";
            return canPick(t - Pick0, why, sizeof why) ? std::string("Switch to ") + characterName(t - Pick0) + "." : std::string(why);
        }
        switch (t) {
        case HostB: return gladio_ ? "Restart FFXV to host. You are Gladiolus until then." : addresses_.empty() ? "No private network found. Connect to one first." : "Start a session and invite a friend. You begin as Noctis.";
        case JoinB: return "Copy the invite first. Join from the main menu to play in your friend's story.";
        case InviteE: return "Type or paste your friend's invite here, if you can't copy it.";
        case NameE: return "Choose the name your friend sees.";
        case DebugB: return "Tools for testing: spawn enemies, beat or remove them.";
        case KindB: { const int k = debugKinds[kind_].tried; return k == 2 ? "Works, but it is far too strong for a low level party." : k ? "Works. Change it with left and right." : "Nobody has tried this one yet. It may not appear, or may crash the game."; }
        case SpawnB: return "Make one where your character faces, which can be behind the camera. Up to eight at a time. Your friend's game makes the same one.";
        case BeatB: return "Every enemy in this battle and every spawned one loses all its health.";
        case ClearB: return "They vanish without being beaten, and the battle ends.";
        case CalmB: return "Leave battle mode, also when it got stuck.";
        case BackB: if (debug_) return "Back to the co-op menu."; return started_ ? "Continue playing. Your session stays open." : "Close this menu and play alone.";
        case CopyB: return "Copy the invite and send it to your friend privately.";
        case GoB: return "FFXV takes you to your friend, and stops saving on this PC.";
        case StoryB: return story.on() ? "Ask your friend for their newest save. Then load it at the main menu." : "Play from a copy of your friend's save. Your own saves stay as they are.";
        case EndB: return "End co-op and go back to playing alone.";
        }
        return "";
    }
    static std::string narrow(const wchar_t* w) { char u[384]{}; WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, nullptr, nullptr); u[383] = 0; return u; }
    void paintRow(int t) {
        float x, y, w, h; place(t, x, y, w, h); const float m = y + h / 2; const bool on = usable(t), here = !dialog() && (focus_ == t || (t == arrows() && (focus_ == NetPrev || focus_ == NetNext)));
        ui_.row(x, y, w, h); if (here) ui_.glow(x + 4, m, w - 8);
        const ui::ARGB c = on ? ui::White : ui::Off; ui_.text(label(t), x + 26, m, debug_ && t != KindB ? 200 : 130, ui::Menu, 14, c);
        const float vx = x + 128, vw = w - 152;
        if (HWND e = edit(t)) {
            std::string v = textOf(e); const bool typing = GetFocus() == e;
            if (typing) { DWORD from = 0, to = 0; SendMessageW(e, EM_GETSEL, WPARAM(&from), LPARAM(&to)); if (to > from) ui_.fill(ui_.box(vx + vw - std::fmin(vw, ui_.width(v.c_str(), ui::Menu, 13)), m - 9, std::fmin(vw, ui_.width(v.c_str(), ui::Menu, 13)), 18), 0xA02F66FF); else if (now() / 500 % 2) v += "|"; else v += " "; }
            // A long invite shows its end while it is being typed.
            while (typing && v.size() > 8 && ui_.width(v.c_str(), ui::Menu, 13) > vw) { v.erase(0, 1); while (!v.empty() && (v[0] & 0xC0) == 0x80) v.erase(0, 1); }
            ui_.text(v.empty() || v == " " ? (typing ? " " : t == NameE ? "Not set" : "Uses the copied one") : v.c_str(), vx, m, vw, ui::Menu, 13, v.empty() ? ui::Off : ui::White, ui::Right);
        } else if (t == NetB && !addresses_.empty()) {
            const Address& a = addresses_[size_t(address_)]; const float ip = ui_.width(a.ip.c_str(), ui::Menu, 13);
            ui_.text(narrow(a.name.c_str()).c_str(), vx, m, vw - ip - 26, ui::Menu, 13, on ? ui::Soft : ui::Off, ui::Right); ui_.text(a.ip.c_str(), vx + vw - ip - 16, m, ip + 2, ui::Menu, 13, on || !gladio_ ? ui::White : ui::Off);
            if (on) for (float d : {1.f, -1.f}) { const float e = d > 0 ? x + 108 : x + w - 24; ui_.line(e + 4 * d, m - 4, e, m, ui::White, 1.4f); ui_.line(e, m, e + 4 * d, m + 4, ui::White, 1.4f); }
        } else if (t == KindB) {
            ui_.text(debugKinds[kind_].name, vx, m, vw - 16, ui::Menu, 13, ui::White, ui::Right);
            for (float d : {1.f, -1.f}) { const float e = d > 0 ? x + 108 : x + w - 24; ui_.line(e + 4 * d, m - 4, e, m, ui::White, 1.4f); ui_.line(e, m, e + 4 * d, m + 4, ui::White, 1.4f); }
        } else if (t == CopyB && now() - copiedAt_ < 4000) ui_.text("Copied", vx, m, vw, ui::Menu, 13, ui::Teal, ui::Right);
        if (here) ui_.hand(x + 22, m);
    }
    void paintDebug(float y) {
        const DebugView v = lt::debug.get(now()); char t[120];
        const char* why = started_ && join_ ? "Only the host can use these. The host's game decides." : v.paused ? "The game is standing still. Close the tip or menu that is open in it." : !v.ready ? "Load a save with this version of the mod first. If you did, wait a few seconds." : v.note[0] ? v.note : "Ready.";
        ui_.text(why, RowX + 2, y, RowW, ui::Menu, 13, v.ready ? ui::Soft : ui::Amber, ui::Left, true, 40); y += 42;
        if (!v.ready) return;
        snprintf(t, sizeof t, "Enemies: %d, %s", v.count, v.battle ? "in battle" : "no battle"); ui_.panel(RowX, y, RowW, 42 + 17.f * float(v.count), t); y += 44;
        for (int i = 0; i < v.count; i++, y += 17) {
            const DebugFoe& f = v.foe[i]; const char* name = debugName(f.character); if (name) snprintf(t, sizeof t, "%s", name); else snprintf(t, sizeof t, "No. %.0f", f.character);
            ui_.text(t, RowX + 30, y, 160, ui::Menu, 12.5f, f.health > 0 ? ui::White : ui::Off);
            snprintf(t, sizeof t, "%.0f / %.0f", std::fmax(0.f, f.health), f.most); ui_.text(t, RowX + 180, y, 120, ui::Menu, 12.5f, ui::Soft, ui::Right);
            snprintf(t, sizeof t, "%.0f m", f.away); ui_.text(t, RowX + 310, y, 70, ui::Menu, 12.5f, ui::Soft, ui::Right);
        }
    }
    void paintSteps(float y) {
        const State s = view_.state; const bool script = s != State::Off && s != State::Searching && s != State::NoScript && s != State::Stopped && s != State::Title;
        const int mine = myCharacter(); char role[48]; snprintf(role, sizeof role, "Playing as %s", mine >= 0 ? characterName(mine) : "one of the party");
        const struct { const char* text; bool done, wrong; } steps[] = {
            {"Save loaded with the mod", script, s == State::NoScript}, {role, script && mine >= 0 && s != State::Switching && s != State::EndBattle, false},
            {"Friend connected", view_.live, s == State::Lost || s == State::Left}, {"Moving together", s == State::Linked || s == State::CatchingUp, false}};
        ui_.panel(RowX, y, RowW, 134, "Connection"); bool current = true; y += 46;
        for (const auto& p : steps) {
            const ui::ARGB c = p.done ? ui::Teal : p.wrong ? ui::Red : current ? ui::Amber : ui::Off;
            if (p.done) ui_.tick(RowX + 30, y, c); else if (current || p.wrong) ui_.disc(RowX + 30, y, 3.5f, c); else ui_.ring(RowX + 30, y, 3.5f, c, 1);
            ui_.text(p.text, RowX + 48, y, RowW - 60, ui::Menu, 13.5f, p.done || current || p.wrong ? ui::White : ui::Off);
            if (!p.done) current = false;
            y += 23;
        }
    }
    void paintFriend() { // like the map's compass with a place name below
        const float x = wide_ - 214, y = 190; char away[64]; distanceText(view_, away, sizeof away); const ui::ARGB c = ui::toneColour(tone(view_.state));
        ui_.dial(x, y, 66, view_.live && view_.placed, view_.bearing, view_.metres, c == ui::White ? ui::Teal : c);
        ui_.text(friendLabel(view_), x - 150, y + 86, 300, ui::Menu, 16, ui::White, ui::Centre); ui_.arrows(x - 110, y + 99, 220);
        ui_.text(view_.live ? view_.placed ? away : "Connecting" : "No signal", x - 150, y + 112, 300, ui::Menu, 13.5f, view_.live ? ui::White : ui::Red, ui::Centre);
    }
    void paintPlates() {
        const int mine = myCharacter(), theirs = friendCharacter();
        for (int i = 0; i < 4; i++) {
            char why[96]; const bool me = mine == i, them = !me && theirs == i, can = canPick(i, why, sizeof why), here = focus_ == Pick0 + i && !dialog(); const float x = plateX(i), y = PlateY - 32;
            ui_.plate(x, PlateY, me || them, me ? 1 : them ? float(signalBars(view_)) / 4 : 0, them ? ui::toneColour(signalBars(view_) > 2 ? Tone::Good : Tone::Busy) : 0xFF5F7FD8);
            if (here) ui_.glow(x - 104, y, 190);
            ui_.text(characterName(i), x - 106, y - 11, 100, ui::Menu, 14.5f, me || them || can ? ui::White : ui::Off, ui::Right); ui_.rule(x - 106, y, 100, me || them ? 0xFFFFFFFF : 0x80FFFFFF);
            const char* who = me ? "You" : them ? friendLabel(view_) : can ? "Free" : "Game";
            ui_.text(who, x - 56, PlateY - 6, 112, ui::Menu, 15, me ? ui::White : them ? ui::Teal : ui::Soft, ui::Centre);
            if (them) { const int b = signalBars(view_); ui_.text(!b ? "No signal" : b > 2 ? "Good signal" : b == 2 ? "Slow signal" : "Weak signal", x - 56, PlateY + 16, 112, ui::Menu, 12, ui::Soft, ui::Centre); }
            if (here) ui_.hand(x - 108, y);
        }
    }
    void paintDialog() {
        const float x = wide_ / 2 - 300, y = 278; ui_.dialog(x, y, 600, 154); ui_.text(box_, x + 62, y + 30, 476, ui::Menu, 15, ui::White, ui::Left, true, 70);
        for (int t : {Yes, No}) if (usable(t)) { float rx, ry, w, h; place(t, rx, ry, w, h); if (focus_ == t) ui_.glow(rx, ry + h / 2, w); ui_.text(t == Yes ? (asking_ == Give ? "Send a copy" : asking_ == Restart ? "Restart" : "Leave") : !asking_ ? "Close" : asking_ == Quit ? "Stay" : "Not now", rx, ry + h / 2, w, ui::Menu, 15, focus_ == t ? ui::White : ui::Soft, ui::Centre); if (focus_ == t) ui_.hand(rx + 36, ry + h / 2); }
    }
    // Everything the menu shows, to skip drawing when nothing changed.
    std::string content() const {
        char k[512]; snprintf(k, sizeof k, "%d|%d|%d|%s|%d|%d|%d|%d|%d|%d|%d|%d|%s|%d|%d|%d|%d|%d|", focus_, started_, address_, box_, int(view_.state), int(view_.metres), int(view_.climb), int(view_.bearing / 4), signalBars(view_), view_.live + 2 * view_.placed,
            now() - copiedAt_ < 4000, writing() ? int(now() / 500 % 2) : 2, view_.friendName, myCharacter(), friendCharacter(), pad_.present(), gladio_, started_ ? int((now() - startedAt_) / 1000) : 0);
        std::string more;
        if (debug_) { const DebugView v = lt::debug.get(now()); more = std::to_string(kind_) + (v.ready ? "r" : v.paused ? "p" : "-") + (v.battle ? "b" : "-") + v.note; for (int i = 0; i < v.count; i++) more += "|" + std::to_string(int(v.foe[i].character)) + "," + std::to_string(int(v.foe[i].health)) + "," + std::to_string(int(v.foe[i].away + .5f)); }
        return more + k + std::string(tale_) + std::to_string(int(share.guest())) + "|" + textOf(name_) + "|" + textOf(invite_) + advice(view_, waited());
    }
    void paint(Gdiplus::Graphics& g) {
        ui_.begin(g, scale_); char title[96] = "PLAY TOGETHER"; std::string below = help(focus_);
        if (blocked_[0]) snprintf(title, sizeof title, "CO-OP IS OFF"); else if (debug_) snprintf(title, sizeof title, "DEBUG"); else if (started_) headline(view_, title, sizeof title); else if (story.on()) snprintf(title, sizeof title, "CO-OP COPY OF YOUR FRIEND'S STORY");
        ui_.page(wide_, "CO-OP", nullptr, below.c_str());
        ui_.text(title, RowX, RowY - 18, RowW, ui::Menu, 14, blocked_[0] ? ui::Red : started_ && !debug_ && ui::toneColour(tone(view_.state)) != ui::White ? ui::toneColour(tone(view_.state)) : ui::Gold);
        const auto list = rows(); for (int t : list) paintRow(t);
        if (debug_) paintDebug(RowY + RowStep * float(list.size()) + 14);
        else if (started_) {
            const float y = RowY + RowStep * float(list.size()) + 14; ui_.text(advice(view_, waited()), RowX + 2, y, RowW, ui::Menu, 13, ui::Soft, ui::Left, true, 40); paintSteps(y + 42);
            if (view_.live || view_.state == State::Lost) paintFriend();
            paintPlates();
            char t[32]; const int q = int((now() - startedAt_) / 1000); snprintf(t, sizeof t, "%d:%02d:%02d", q / 3600, q / 60 % 60, q % 60);
            ui_.ring(73, 690, 6.5f, ui::White, 1); ui_.line(73, 690, 73, 686, ui::White); ui_.line(73, 690, 76, 690, ui::White); ui_.text(t, 86, 690, 100, ui::Menu, 12.5f, ui::White);
        }
        float x = wide_ - 64; const bool p = pad_.present(); ui_.keycap(x, 690, p ? "B" : menuKeyName(), writing() ? "Done" : "Close", p); ui_.keycap(x, 690, p ? "A" : "Enter", "Select", p);
        if (focus_ == arrows() && !dialog()) ui_.keycap(x, 690, "< >", "Change", false);
        if (started_ && !debug_ && view_.live && menuKey != 9 && !dialog()) ui_.keycap(x, 690, "F9", "Shared fight, once this menu is closed", false);
        if (dialog()) paintDialog();
    }
    void draw() {
        dirty_ = false; if (!open_ || !game_) return;
        RECT r; POINT o{0, 0}; if (!GetClientRect(game_, &r) || r.bottom < 1) return;
        ClientToScreen(game_, &o); scale_ = float(r.bottom) / 720; wide_ = float(r.right) / scale_;
        const std::string k = content() + "|" + std::to_string(o.x) + "," + std::to_string(o.y) + "," + std::to_string(r.right) + "," + std::to_string(r.bottom);
        if (k == shown_) return;
        if (page_.show(window_, o, int(r.right), int(r.bottom), [this](Gdiplus::Graphics& g) { paint(g); })) shown_ = k;
    }
    // In play: one more bar above the game's party bars, and a line above it when there is news.
    void paintPanel() {
        RECT r; POINT o{0, 0}; if (!GetClientRect(game_, &r) || r.bottom < 1) return;
        ClientToScreen(game_, &o); const float s = float(r.bottom) / 720, W = 520, H = 62, bar = 178, right = W - 4;
        const bool settled = view_.state == State::Linked && waited() >= 6;
        char title[96] = "", away[64]; View flat = view_; flat.climb = 0; distanceText(flat, away, sizeof away); if (!settled) headline(view_, title, sizeof title);
        std::string news = title; const Tone feel = tone(view_.state); if (!settled && feel != Tone::Good && waited() >= 4) news = advice(view_, waited());
        if (urgent()[0]) news = urgent();
        const int n = signalBars(view_); const char* who = view_.friendName[0] ? view_.friendName : view_.live ? "Friend" : "Co-op";
        char key[400]; snprintf(key, sizeof key, "%s|%s|%s|%d|%d|%d|%d|%ld,%ld,%ld,%ld", news.c_str(), who, away, n, view_.live, int(view_.bearing / 3), int(view_.metres * 2), o.x, o.y, r.right, r.bottom);
        if (drawn_ == key) return;
        const POINT at{o.x + r.right - int((W + 20) * s), o.y + int(490 * s)};
        if (strip_.show(panel_, at, int(W * s), int(H * s), [&](Gdiplus::Graphics& g) {
            ui_.begin(g, s); const ui::ARGB c = ui::toneColour(feel); const float y = 32, x = right - bar;
            if (!news.empty()) { const float w = std::fmin(W - 8, ui_.width(news.c_str(), ui::Menu, 13) + 40); ui_.shade(ui_.box(right - w, 3, w, 21), 0x00202E5C, 0xD0202E5C, true); ui_.text(news.c_str(), right - w, 13.5f, w - 8, ui::Menu, 13, c, ui::Right); }
            ui_.shade(ui_.box(x, y, bar, 25), 0xC04A66A8, 0x9080A0D8, true); ui_.rule(x, y, bar, 0x70FFFFFF);
            ui_.text(who, x + 9, y + 10, 100, ui::Menu, 13, ui::White); ui_.text(view_.live && view_.placed ? away : "--", x + 90, y + 10, bar - 98, ui::Menu, 14, ui::White, ui::Right);
            ui_.fill(ui_.box(x + 9, y + 19, bar - 17, 2.6f), 0xA0101830); ui_.fill(ui_.box(x + 9, y + 19, (bar - 17) * float(n) / 4, 2.6f), n > 2 ? ui::White : n ? ui::Amber : ui::Red);
            ui_.dial(x - 19, y + 12.5f, 14, view_.live && view_.placed, view_.bearing, view_.metres, c == ui::White ? ui::Teal : c);
        })) drawn_ = key;
    }

    // After the start: which key opens the menu.
    void paintHint() {
        RECT r; POINT o{0, 0}; if (!GetClientRect(game_, &r) || r.bottom < 1) return;
        ClientToScreen(game_, &o); const float s = float(r.bottom) / 720, W = 260, H = 34;
        char key[120]; snprintf(key, sizeof key, "hint|%ld,%ld,%ld,%ld", o.x, o.y, r.right, r.bottom);
        if (drawn_ == key) return;
        if (strip_.show(panel_, {o.x + r.right - int((W + 20) * s), o.y + int(24 * s)}, int(W * s), int(H * s), [&](Gdiplus::Graphics& g) {
            ui_.begin(g, s); ui_.shade(ui_.box(0, 4, W, 26), 0x00202E5C, 0xD0202E5C, true); float x = W - 8; ui_.keycap(x, 17, menuKeyName(), "Play together", false);
        })) drawn_ = key;
    }

    // One more entry in the game's own main menu or Esc menu, under its last one.
    void paintEntry(int menu) {
        RECT r; POINT o{0, 0}, p; if (!GetClientRect(game_, &r) || r.bottom < 1) return;
        ClientToScreen(game_, &o); const float s = float(r.bottom) / 720, W = 420, H = 34; const bool esc = menu == Menus::Esc;
        const POINT at{o.x + int(54 * s), o.y + int((esc ? 329 : 524) * s)}; const RECT box{at.x, at.y, at.x + int(W * s), at.y + int(H * s)};
        const bool here = GetCursorPos(&p) && PtInRect(&box, p); char note[80] = "";
        if (started_) { if (view_.live) snprintf(note, sizeof note, "With %s", friendLabel(view_)); else snprintf(note, sizeof note, "%s", join_ ? "Joining" : "Waiting for a friend"); }
        char key[200]; snprintf(key, sizeof key, "%d|%d|%s|%ld,%ld,%ld", menu, here, note, at.x, at.y, r.bottom);
        if (lined_ == key) return;
        if (line_.show(entry_, at, int(W * s), int(H * s), [&](Gdiplus::Graphics& g) {
            ui_.begin(g, s); ui_.fill(ui_.box(0, 0, W, H), 0x02000000); const float m = 17; // nearly clear pixels still take the mouse
            if (esc) ui_.row(10, m - RowH / 2, RowW, RowH);
            if (here) ui_.glow(esc ? 14 : 30, m, esc ? RowW - 8 : 300);
            ui_.text(esc ? "Co-op" : "CO-OP", esc ? 36 : 54, m, 90, ui::Menu, esc ? 14 : 15.5f, ui::White);
            float x = esc ? 412 : 310; ui_.keycap(x, m, menuKeyName(), "", false); ui_.text(note, esc ? 100 : 118, m, x - (esc ? 100 : 118), ui::Menu, 12.5f, view_.live ? ui::Teal : ui::Soft, ui::Right);
            if (here) ui_.hand(esc ? 32 : 34, m);
        })) lined_ = key;
    }

    // ---- actions --------------------------------------------------------
    void say(const char* text, int asking = Told) { snprintf(box_, sizeof box_, "%s", text); asking_ = asking; SetFocus(window_); focus_ = No; redraw(); }
    void closeBox() { const int was = asking_; if (was == Give) share.refuse(); box_[0] = 0; asking_ = Told; focus_ = was == Quit ? int(EndB) : started_ ? int(BackB) : gladio_ ? int(JoinB) : int(HostB); redraw(); }
    static std::string textOf(HWND w) {
        wchar_t t[96]{}; char u[288]{}; GetWindowTextW(w, t, 96); WideCharToMultiByte(CP_UTF8, 0, t, -1, u, sizeof u, nullptr, nullptr); return u;
    }
    static bool tidy(const std::string& raw, char out[96]) { // finds an invite inside pasted text
        const size_t at = raw.find("LTX-"); size_t n = 0;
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
        focus_ = t; if (t != NameE && t != InviteE) SetFocus(window_);
        if (t >= Pick0 && t <= Pick3) { char why[96]; if (canPick(t - Pick0, why, sizeof why)) pickCharacter(t - Pick0); }
        else switch (t) {
        case NameE: case InviteE: SetFocus(edit(t)); SendMessageW(edit(t), EM_SETSEL, 0, -1); break;
        case KindB: case NetB: case NetNext: change(1); break;
        case NetPrev: change(-1); break;
        case DebugB: debug_ = true; focus_ = KindB; if (!started_) startDebug(); break;
        case SpawnB: lt::debug.ask(DebugDo::Spawn, kind_); break;
        case BeatB: lt::debug.ask(DebugDo::Beat, 0); break;
        case ClearB: lt::debug.ask(DebugDo::Clear, 0); break;
        case CalmB: lt::debug.ask(DebugDo::Calm, 0); break;
        case HostB: host(); break;
        case JoinB: join(); break;
        case CopyB: copy(); break;
        case BackB: if (debug_) leaveDebug(); else show(false); break;
        case GoB: goToFriend(); show(false); break;
        case EndB: say(story.on() ? "Leave this session? To get back to your own saves, close FFXV and start it again as usual." : view_.moved ? "Leave this session? You were taken to your friend, so don't save now. Restart FFXV before you play alone." : "Leave this session? Your friend stops seeing you, and joining again needs a new invite.", Quit); break;
        case StoryB: askStory(); break;
        case Yes: { const int was = asking_; box_[0] = 0; asking_ = Told; focus_ = started_ ? BackB : HostB; if (was == Give) giveStory(); else if (was == Restart) playStory(); else disconnect(); break; }
        case No: closeBox(); break;
        }
        redraw();
    }
    void leaveDebug() { debug_ = false; focus_ = DebugB; redraw(); }
    void change(int way) { if (!debug_) { network(way); return; } kind_ = (kind_ + DebugKinds + way) % DebugKinds; focus_ = KindB; }
    // ---- the shared story, see share.h and story.h -----------------------
    void askStory() {
        const char* no = story.on() ? nullptr : Story::refusal();
        if (no) { say(no); return; }
        offered_ = false; if (!story.on() && share.guest() == Share::Guest::Ready) return; // already here: tell() asks again
        met_ = true; share.ask(GetTickCount() | 1); log("STORY: asked the host");
    }
    void giveStory() {
        std::vector<uint8_t> save; int age = 0, slot = 0; const bool found = story.newest(&save, age, slot);
        log(found ? "STORY: sending a copy of the newest save, %u bytes, %d min old, slot %d" : "STORY: no save found", unsigned(save.size()), age, slot);
        if (!found) save.clear();
        share.give(std::move(save), slot); if (!found) say("No save was found on this PC. Save your game, then let your friend ask again.");
    }
    void playStory() {
        const char* no = Story::refusal(); const std::vector<uint8_t> save = share.take();
        if (!no && (save.empty() || status.get().state != State::Title || !status.get().fresh)) no = "Restart FFXV and join from the main menu, so that nothing of your own game is lost.";
        if (!no && !story.backup()) no = "Your own saves could not be backed up, so nothing was changed. Is the disk full?";
        if (!no) no = story.install(save, share.slot());
        if (!no) no = story.restart(textOf(invite_).c_str());
        if (no) { log("STORY: %s", no); say(no); return; }
        if (HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD { story.end(); return 0; }, nullptr, 0, nullptr)) CloseHandle(t);
    }
    const char* urgent() const { // shown in play, while the menu is closed
        static char t[120]; if (!started_) return "";
        if (tale_[0] == '!') return tale_ + 1;
        if (!join_ && share.host() == Share::Host::Asked) { snprintf(t, sizeof t, "%s asks to play in your story. Press %s", friendLabel(view_), menuKeyName()); return t; }
        if (join_ && !story.on() && share.guest() == Share::Guest::Ready) { snprintf(t, sizeof t, "Your friend's story is here. Press %s", menuKeyName()); return t; }
        return "";
    }
    void tell() {
        tale_[0] = 0; const auto g = share.guest(); const char* who = friendLabel(view_); const bool title = view_.state == State::Title && (!join_ || view_.fresh);
        if (story.changed(now())) { snprintf(tale_, sizeof tale_, "!Your own save files changed. Close FFXV and check them"); return; }
        if (!started_) return;
        if (!join_) {
            const auto h = share.host();
            if (h == Share::Host::Asked && open_ && !dialog()) {
                char q[200]; int age = 0, slot = 0; const bool any = story.newest(nullptr, age, slot);
                snprintf(q, sizeof q, any ? "%s wants to play in your story. Send a copy of your newest save, made %d min ago? Yours stays as it is. To share this moment, save first." : "%s wants to play in your story, but no save was found on this PC.", who, age); say(q, Give);
            }
            if (h == Share::Host::Sending) snprintf(tale_, sizeof tale_, "Sending a copy of your save."); else if (h == Share::Host::Sent && title) snprintf(tale_, sizeof tale_, "%s has your save and joins again in a minute.", who);
            return;
        }
        if (title && view_.live && !met_ && !story.on()) { met_ = true; if (const char* no = Story::refusal()) { log("STORY: %s", no); say(no); } else askStory(); }
        if (g == Share::Guest::Ready && story.on()) { const char* no = story.install(share.take(), share.slot()); share.reset(); if (no) say(no); else say("The newest save is here. At the main menu, choose Load and pick the newest one."); }
        else if (g == Share::Guest::Ready && open_ && title && !offered_ && !dialog()) { offered_ = true; char q[200]; snprintf(q, sizeof q, "%s's story is here. FFXV closes and opens again with a separate co-op folder. Your own saves are not used.", who); say(q, Restart); }
        if (g == Share::Guest::Asking) snprintf(tale_, sizeof tale_, "Asked %s to share their story. They answer in their co-op menu.", who);
        else if (g == Share::Guest::Getting) snprintf(tale_, sizeof tale_, "Getting your friend's story: %d%%", share.percent());
        else if (g == Share::Guest::Refused) snprintf(tale_, sizeof tale_, "%s didn't share their story. You can load an open world save of your own.", who);
        else if (g == Share::Guest::NoSave) snprintf(tale_, sizeof tale_, "No save was found on your friend's PC. They need to save once.");
        else if (g == Share::Guest::Damaged) snprintf(tale_, sizeof tale_, "The save arrived damaged. Ask for it again.");
        else if (story.closing()) snprintf(tale_, sizeof tale_, "FFXV closes and opens again. This can take a minute.");
        else if (g == Share::Guest::Ready) snprintf(tale_, sizeof tale_, "%s's story is here. Choose Join their story to open it.", who);
        else if (story.on() && title) snprintf(tale_, sizeof tale_, "Choose Load and pick the newest save. It is your friend's.");
        if (tale_[0] && (title || g == Share::Guest::Asking || g == Share::Guest::Getting)) snprintf(view_.note, sizeof view_.note, "%s", tale_);
    }
    // After the restart: join the same session again without a word.
    void resume() {
        if (const char* t = story.trouble()) { log("STORY: %s", t); show(true); say(t); }
        if (resumed_ || !story.on()) return;
        const int c = Story::cloud(); if (c < 0) return;   // Steam is still starting
        resumed_ = true;
        if (c) { snprintf(blocked_, sizeof blocked_, "Steam Cloud is on for FFXV, so your own saves may be open. Close FFXV and turn Steam Cloud off."); log("STOP: %s", blocked_); show(true); return; }
        log("STORY: playing from the co-op folder"); char invite[96]; if (!started_ && tidy(story.invite(), invite)) begin(true, invite);
    }
    void network(int way) { const int n = int(addresses_.size()); if (n) address_ = (address_ + n + way) % n; focus_ = NetB; }
    void host() {
        uint8_t key[16]; char text[25], invite[96];
        if (BCryptGenRandom(nullptr, key, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return;
        encodeKey(key, text); snprintf(invite, sizeof invite, "LTX-%s-%s", addresses_[size_t(address_)].ip.c_str(), text);
        begin(false, invite);
    }
    void join() {
        char invite[96]; const std::string typed = textOf(invite_);
        const bool pasted = typed.empty();
        if (!tidy(pasted ? clipboard() : typed, invite)) {
            say(pasted ? "No invite found. Copy the whole code your friend sent, starting with LTX, then choose Join again." : "That isn't a complete invite. It starts with LTX and ends with ==."); return;
        }
        begin(true, invite);
    }
    void begin(bool join, const char* invite) {
        const std::string name = textOf(name_); keepName(name);
        char error[128] = "Could not start the session.";
        if (!beginSession(join, invite, name.c_str(), error, sizeof error)) { say(error); return; }
        menus.session(true); started_ = true; join_ = join; met_ = offered_ = false; copiedAt_ = -9999; view_ = status.get(); since_ = startedAt_ = now();
        SetWindowTextA(invite_, invite); SendMessageW(invite_, EM_SETREADONLY, TRUE, 0);
        SetFocus(window_); focus_ = join ? BackB : CopyB; redraw();
    }
    void disconnect() {
        if (!started_) return;
        endSession(); menus.session(false); started_ = false; view_ = View{}; view_.gladio = gladio_; SetWindowTextW(invite_, L""); SendMessageW(invite_, EM_SETREADONLY, FALSE, 0);
        focus_ = gladio_ ? JoinB : HostB; redraw();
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
        SetFocus(window_); std::vector<int> all;
        if (dialog()) { if (asking_) focus_ = focus_ == Yes ? No : Yes; redraw(); return; }
        const bool plates = focus_ >= Pick0 && focus_ <= Pick3;
        if (dx && focus_ == arrows()) { change(dx); redraw(); return; }
        if (dx && debug_) return;
        if (plates && dy) { focus_ = BackB; redraw(); return; }
        if (dx || plates) { for (int t = Pick0; t <= Pick3; t++) if (usable(t)) all.push_back(t); if (dx < 0 && !all.empty() && focus_ == all[0]) { focus_ = BackB; redraw(); return; } }
        else for (int t : rows()) if (usable(t)) all.push_back(t);
        if (all.empty()) return;
        const int way = dx + dy, n = int(all.size()); int at = -1; for (int i = 0; i < n; i++) if (all[size_t(i)] == focus_) at = i;
        focus_ = at < 0 ? all[way > 0 || dx ? 0 : size_t(n - 1)] : all[size_t((at + way + n) % n)]; redraw();
    }
    // True when the key was for the menu.
    bool typed(const MSG& m) {
        if (m.message != WM_KEYDOWN || !(m.hwnd == window_ || m.hwnd == invite_ || m.hwnd == name_)) return false;
        const bool text = m.hwnd != window_;
        switch (m.wParam) {
        case VK_ESCAPE: if (dialog()) closeBox(); else if (text) SetFocus(window_); else if (debug_) leaveDebug(); else show(false); return true;
        case VK_TAB: step(0, GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return true;
        case VK_UP: step(0, -1); return true;
        case VK_DOWN: step(0, 1); return true;
        case VK_LEFT: case VK_RIGHT: if (text) return false; step(m.wParam == VK_LEFT ? -1 : 1, 0); return true;
        case VK_RETURN: if (m.lParam & 1 << 30) return true; // held down
            if (m.hwnd == invite_ && GetWindowTextLengthW(invite_)) press(JoinB); else if (text) SetFocus(window_); else press(focus_); return true;
        }
        return false;
    }
    void controller() {
        const unsigned p = pad_.read(now());
        if (p & PadToggle) { show(!open_); return; }
        if (!open_ || !p) return;
        if (p & PadBack) { if (dialog()) closeBox(); else if (writing()) SetFocus(window_); else if (debug_) leaveDebug(); else show(false); return; }
        if (p & PadGo) { press(focus_); return; }
        if (p & PadUp) step(0, -1); else if (p & PadDown) step(0, 1); else if (p & PadLeft) step(-1, 0); else if (p & PadRight) step(1, 0);
    }
    void redraw() { if (!dirty_) { dirty_ = true; PostMessageW(window_, Draw, 0, 0); } }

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
    void show(bool open) {
        if (open == open_) return;
        open_ = open;
        if (open) {
            if (!started_) listAdapters();
            box_[0] = 0; asking_ = Told; debug_ = false; focus_ = started_ ? (join_ || view_.live ? int(BackB) : int(CopyB)) : usable(HostB) ? int(HostB) : int(JoinB); if (blocked_[0]) focus_ = BackB;
            hintAt_ = 0; taken_ = 0; openedAt_ = now(); SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW); ClipCursor(nullptr);
            // Allowed only while this process owns the foreground, which the key, the controller and the tray all ensure.
            SetForegroundWindow(window_); SetFocus(window_); SetTimer(window_, PadTick, 33, nullptr);
            const int64_t had = now(); shown_.clear(); draw(); // after taking the keyboard: keys pressed meanwhile wait here instead of reaching the game
            log("Menu open: keyboard after %d ms, drawn after %d ms", int(had - openedAt_), int(now() - openedAt_));
        } else { KillTimer(window_, PadTick); ShowWindow(window_, SW_HIDE); page_.free(); if (game_) SetForegroundWindow(game_); }
    }
    // A click on the game's title bar, a switch back from another app or the game itself gives the game the keyboard. Take it back.
    void hold() {
        if (!open_ || !game_ || IsIconic(game_) || GetForegroundWindow() != game_ || GetAsyncKeyState(VK_LBUTTON) & 0x8000) return;
        SetForegroundWindow(window_); SetFocus(window_);
        if (++taken_ <= 3) log("Menu took the keyboard back after %d ms", int(now() - openedAt_));
    }
    void follow() { // take over the bridge's news
        View v = status.get(); if (!started_) return;
        // The script renews itself every half minute, which looks like a short pause. And a friend who
        // sprints gets a few units ahead for up to 2 s, because the companion starts to run a little later.
        if ((v.state == State::Checking || v.state == State::CatchingUp) && view_.state == State::Linked) {
            if (!unsteady_) unsteady_ = now();
            if (now() - unsteady_ < (v.state == State::Checking ? 1000 : 2500)) v.state = State::Linked;
        }
        else unsteady_ = 0;
        if (v.state != view_.state) { since_ = now(); log("Status: %d", int(v.state)); }
        if (v.live && !view_.live && focus_ == CopyB) focus_ = BackB; // the invite has done its job
        view_ = v; if (focus_ == GoB && !v.canGo) focus_ = BackB;
    }
    void tick() {
        Find f{}; EnumWindows(consider, LPARAM(&f));
        if (f.area < 400 * 300) f.best = nullptr;     // splash screens and hidden helpers
        if (!f.best) { // loading or shutting down
            game_ = nullptr; if (IsWindowVisible(window_)) ShowWindow(window_, SW_HIDE); ShowWindow(panel_, SW_HIDE); ShowWindow(entry_, SW_HIDE);
            if (tray_.hWnd) { Shell_NotifyIconW(NIM_DELETE, &tray_); tray_.hWnd = nullptr; }
            open_ = false; key(false); return;
        }
        const bool first = !game_; game_ = f.best;
        if (first) addTray();
        const HWND front = GetForegroundWindow();
        DWORD owner = 0; if (front) GetWindowThreadProcessId(front, &owner);
        const bool focused = owner == GetCurrentProcessId(), minimized = IsIconic(game_) != 0;
        key(focused);
        if (status.get().gladio && !gladio_) { gladio_ = true; redraw(); } // the script cannot switch back until a restart
        follow(); tell(); resume();
        if (!seen_ && focused) { seen_ = true; if (blocked_[0]) show(true); else hintAt_ = now(); } // the title screen needs the keyboard itself, so only name the key
        if (focused && !open_) controller();                     // while open, its own timer reads faster
        const bool lobby = open_ && focused && !minimized, clear = !open_ && focused && !minimized, panel = started_ && clear && !menus.open() && !(view_.state == State::Stopped && view_.live && waited() < 60), entry = clear && menus.top() && !blocked_[0], hint = !started_ && clear && !entry && hintAt_ && now() - hintAt_ < 45000;
        if (lobby) redraw();
        if (lobby != (IsWindowVisible(window_) != 0)) ShowWindow(window_, lobby ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (panel || hint) { if (hint) paintHint(); else paintPanel(); SetWindowPos(panel_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE); }
        if ((panel || hint) != (IsWindowVisible(panel_) != 0)) ShowWindow(panel_, panel || hint ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (entry) { paintEntry(menus.top()); SetWindowPos(entry_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE); }
        if (entry != (IsWindowVisible(entry_) != 0)) ShowWindow(entry_, entry ? SW_SHOWNOACTIVATE : SW_HIDE);
    }
    void key(bool on) { // these keys belong to us only while the game is in front
        if (on == hotkey_) return;
        if (on) { hotkey_ = RegisterHotKey(window_, Hotkey, MOD_NOREPEAT, UINT(VK_F1 + menuKey - 1)) != 0; if (hotkey_ && menuKey != 9) RegisterHotKey(window_, FightKey, MOD_NOREPEAT, VK_F9); }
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
        if (w == entry_ && entry_) { if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE; if (m == WM_LBUTTONUP && !open_) { ShowWindow(entry_, SW_HIDE); show(true); return 0; } }
        if (w != window_) return DefWindowProcW(w, m, a, b);
        if (m == taskbar_ && taskbar_ && game_) { addTray(); return 0; }
        switch (m) {
        case Draw: draw(); return 0;
        case WM_TIMER: if (a == PadTick) { hold(); if (hotkey_) controller(); } else tick(); return 0; // hotkey_: the game or this menu is in front
        case WM_HOTKEY: if (a == Hotkey) show(!open_); else if (started_ && !open_) pressFight(); return 0;
        case WM_MOUSEMOVE: { const int h = hit(GET_X_LPARAM(b), GET_Y_LPARAM(b)); if (h != None && h != focus_ && !writing()) { focus_ = h; redraw(); } return 0; }
        case WM_LBUTTONDOWN: SetFocus(window_); redraw(); return 0;
        case WM_LBUTTONUP: press(hit(GET_X_LPARAM(b), GET_Y_LPARAM(b))); return 0;
        case WM_RBUTTONUP: if (dialog()) closeBox(); else show(false); return 0;
        case WM_COMMAND: redraw(); return 0;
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
        if (!ui_.start(module)) { log("GDI+ failed to start"); return; }
        if (GetPrivateProfileIntW(L"LucisTogether", L"Controller", 1, ini)) pad_.load();
        WNDCLASSEXW c{}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = module; c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); c.lpszClassName = L"LucisTogetherLobby";
        if (!RegisterClassExW(&c)) return;
        window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, c.lpszClassName, L"Lucis Together", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, module, this);
        panel_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, c.lpszClassName, L"Lucis Together status", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, module, this);
        entry_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE, c.lpszClassName, L"Lucis Together entry", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, module, this);
        if (!window_ || !panel_ || !entry_) { log("Lobby window failed (%lu)", GetLastError()); return; }
        // Windows does not draw children of such a window. These two keep the text and handle typing; paintRow shows it.
        for (HWND* e : {&name_, &invite_})
            *e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 1, 1, window_, HMENU(INT_PTR(e == &name_ ? NameId : InviteId)), module, nullptr);
        SendMessageW(name_, EM_SETLIMITTEXT, 16, 0); SendMessageW(invite_, EM_SETLIMITTEXT, 90, 0);
        wchar_t name[17]{}; GetPrivateProfileStringW(L"LucisTogether", L"Name", L"", name, 17, ini); SetWindowTextW(name_, name); saved_ = textOf(name_);
        taskbar_ = RegisterWindowMessageW(L"TaskbarCreated");
        SetTimer(window_, Tick, 100, nullptr); log("Lobby ready");
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) { if (typed(m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    }
};
} // namespace lt
