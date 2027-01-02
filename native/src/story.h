// Playing in the host's story. The joiner's FFXV starts again with a separate folder for its saves,
// which holds a copy of the host's. FFXV looks for its saves below the folder that the environment
// variable USERPROFILE names. It loads this DLL before its own code runs, so a new value set here, in
// this process alone, is all it takes: no hook, no changed code, and Flagrum notices nothing.
//
// A file named next-start asks for this once. It is deleted as it is read and is void after five
// minutes, so any later start opens the player's own saves.
//
// Steam also keeps copies of the saves, outside that folder. So before the game's code runs, every
// save file of the player is opened here in a way that makes Windows refuse all changes to it, by any
// program, until this FFXV ends. If one can't be held, this start is an ordinary one. Steam Cloud
// must be off as well. The mod only reads that setting. It never changes it.
#pragma once
#include "share.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace lt {
inline void log(const char* format, ...);
class Story {
    using Path = std::wstring;
    struct File { Path name; uint64_t size, time; bool operator==(const File& f) const { return name == f.name && size == f.size && time == f.time; } };
    bool on_ = false, changed_ = false; Path home_, cloud_; uint64_t id_ = 0; std::vector<File> before_; std::vector<HANDLE> held_; int64_t looked_ = 0; char invite_[96]{}; const char* trouble_ = nullptr; std::atomic<int> same_{-1};
    HANDLE job_{}, next_{}; std::atomic<bool> closing_{}; // Flagrum, waiting for this FFXV to end

    static Path variable(const wchar_t* name) { wchar_t b[1024]; const DWORD n = GetEnvironmentVariableW(name, b, 1024); return n && n < 1024 ? Path(b, n) : Path(); }
    static bool folder(const Path& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
    static bool make(const Path& p) {
        if (folder(p)) return true;
        const size_t s = p.find_last_of(L'\\'); if (s == Path::npos || s < 3 || !make(p.substr(0, s))) return false;
        return CreateDirectoryW(p.c_str(), nullptr) || folder(p);
    }
    template <class F> static bool list(const Path& at, F each) { // files below a folder, not through links
        if (at.empty()) return false; // never the root of the drive
        WIN32_FIND_DATAW d; const HANDLE h = FindFirstFileW((at + L"\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return false;
        bool ok = true;
        do {
            const Path name = d.cFileName; if (name == L"." || name == L".." || (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT && d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok &= list(at + L"\\" + name, each);
            else each(File{at + L"\\" + name, uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow, uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime});
        } while (FindNextFileW(h, &d));
        FindClose(h); return ok;
    }
    template <class T> static T steam(const char* name) { const HMODULE m = GetModuleHandleW(L"steam_api64.dll"); return m ? reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr; }
    struct Steam { void *client{}; int32_t user{}, pipe{}; };
    static bool client(Steam& s) { // Steam's public interface, as the game set it up
        const auto a = steam<void* (*)()>("SteamClient"); const auto u = steam<int32_t (*)()>("SteamAPI_GetHSteamUser"), p = steam<int32_t (*)()>("SteamAPI_GetHSteamPipe");
        if (!a || !u || !p) return false;
        s = {a(), u(), p()}; return s.client && s.user && s.pipe;
    }
    static uint64_t steamId() {
        Steam s; const auto get = steam<void* (*)(void*, int32_t, int32_t, const char*)>("SteamAPI_ISteamClient_GetISteamUser"); const auto id = steam<uint64_t (*)(void*)>("SteamAPI_ISteamUser_GetSteamID");
        if (!get || !id || !client(s)) return 0;
        void* const u = get(s.client, s.user, s.pipe, "SteamUser019"); return u ? id(u) : 0;
    }
    static Path saves(const Path& home, uint64_t id) { return home + L"\\Documents\\My Games\\FINAL FANTASY XV\\Steam\\" + std::to_wstring(id) + L"\\savestorage"; }
    static Path cloudFolder(uint64_t id) {
        wchar_t b[512]; DWORD n = sizeof b; if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, b, &n)) return Path();
        Path p = b; for (auto& c : p) if (c == L'/') c = L'\\';
        return p + L"\\userdata\\" + std::to_wstring(uint32_t(id)) + L"\\637650\\remote";
    }
    std::vector<File> own(bool* whole = nullptr) const { // all that FFXV keeps for this player: saves, settings and photos, here and in Steam's copy
        std::vector<File> f; const auto add = [&](const File& x) { f.push_back(x); };
        const bool a = list(saves(home_, id_), add), b = !folder(cloud_) || list(cloud_, add); if (whole) *whole = a && b;
        std::sort(f.begin(), f.end(), [](const File& x, const File& y) { return x.name < y.name; }); return f;
    }
    static std::string sum(const Path& p) { std::vector<uint8_t> b; uint8_t h[32]; char t[65]{}; if (!read(p, b) || !sha256(b.data(), b.size(), h)) return "?"; for (int i = 0; i < 32; i++) snprintf(t + i * 2, 3, "%02x", h[i]); return t; }
    static std::string utf8(const Path& p) { std::string t(p.size() * 3 + 1, 0); t.resize(size_t(WideCharToMultiByte(CP_UTF8, 0, p.c_str(), int(p.size()), &t[0], int(t.size()), nullptr, nullptr))); return t; }
    static Path wide(const std::string& t) { Path p(t.size() + 1, 0); p.resize(size_t(MultiByteToWideChar(CP_UTF8, 0, t.c_str(), int(t.size()), &p[0], int(p.size())))); return p; }
    std::string manifest() const { std::string t; for (const auto& f : own()) t += sum(f.name) + " " + utf8(f.name) + "\n"; return t; }
    bool find() { if (!id_) id_ = steamId(); if (id_) cloud_ = cloudFolder(id_); return id_ != 0; }
    static bool read(const Path& p, std::vector<uint8_t>& b) {
        FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return false;
        _fseeki64(f, 0, SEEK_END); const int64_t n = _ftelli64(f); rewind(f); bool ok = n >= 0 && n <= int64_t(Share::Most);
        if (ok) { b.resize(size_t(n)); ok = fread(b.data(), 1, b.size(), f) == b.size(); }
        fclose(f); return ok;
    }
    static bool write(const Path& p, const std::vector<uint8_t>& b) { // whole or not at all
        const Path part = p + L".part"; FILE* f = _wfopen(part.c_str(), L"wb"); if (!f) return false;
        const bool ok = fwrite(b.data(), 1, b.size(), f) == b.size(); if (fclose(f) || !ok) { DeleteFileW(part.c_str()); return false; }
        return MoveFileExW(part.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
    void release() { for (HANDLE h : held_) CloseHandle(h); held_.clear(); }
    // Others may still read these files. Nobody can write, replace, rename or delete them.
    bool hold() {
        bool whole; before_ = own(&whole); if (!whole) return false;
        for (const auto& f : before_) { const HANDLE h = CreateFileW(f.name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) { release(); return false; } held_.push_back(h); }
        if (!(own() == before_)) { release(); return false; }
        return true;
    }
    void limit(DWORD flags) { JOBOBJECT_EXTENDED_LIMIT_INFORMATION j{}; j.BasicLimitInformation.LimitFlags = flags; if (job_) SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &j, sizeof j); }
    static BOOL CALLBACK window(HWND w, LPARAM out) { // the game's: the largest of this process that isn't ours
        DWORD pid; GetWindowThreadProcessId(w, &pid); wchar_t name[64]{}; GetClassNameW(w, name, 64); RECT r, b{}; HWND& best = *reinterpret_cast<HWND*>(out); if (best) GetClientRect(best, &b);
        if (pid == GetCurrentProcessId() && IsWindowVisible(w) && !GetWindow(w, GW_OWNER) && wcsncmp(name, L"LucisTogether", 13) && GetClientRect(w, &r) && r.right * r.bottom > b.right * b.bottom) best = w;
        return TRUE;
    }
    Path root() const { return home_ + L"\\LucisTogether"; }
    static Path flagrum() { // the mod loader is part of Flagrum, so its place tells where Flagrum is
        const HMODULE m = GetModuleHandleW(L"Drautos.dll"); wchar_t b[MAX_PATH]; if (!m || !GetModuleFileNameW(m, b, MAX_PATH)) return Path();
        Path p = b;
        for (int i = 0; i < 5; i++) { const size_t s = p.find_last_of(L'\\'); if (s == Path::npos) break; p.resize(s); const Path exe = p + L"\\Flagrum.exe"; if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) return exe; }
        return Path();
    }
public:
    // From DllMain, before the game's own code. Uses kernel32 and the C runtime only.
    void begin() {
        home_ = variable(L"USERPROFILE"); if (home_.empty()) return;
        const Path at = root() + L"\\next-start"; WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExW(at.c_str(), GetFileExInfoStandard, &d)) return;
        std::vector<uint8_t> b; const bool ok = read(at, b); if (!DeleteFileW(at.c_str()) || !ok) { trouble_ = "The co-op folder could not be opened, so these are your own saves."; return; } // for one start only
        FILETIME t; GetSystemTimeAsFileTime(&t); const uint64_t now = uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime, made = uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime;
        if (now > made + 3000000000ull) { trouble_ = "FFXV took too long to open again, so these are your own saves. Join again."; return; } // or left over from a restart that never came
        std::string part[3]; int n = 0; for (uint8_t c : b) if (c == '\n') { if (++n == 3) break; } else part[n] += char(c);
        id_ = strtoull(part[0].c_str(), nullptr, 10); cloud_ = wide(part[1]); snprintf(invite_, sizeof invite_, "%s", part[2].c_str());
        if (n < 3 || !id_ || !hold()) { trouble_ = "Your own saves could not be protected, so FFXV opened as usual. Close FFXV and join again."; return; }
        SetEnvironmentVariableW(L"USERPROFILE", root().c_str());
        if (const HMODULE c = GetModuleHandleW(L"ucrtbase.dll")) if (const auto put = reinterpret_cast<int (*)(const wchar_t*, const wchar_t*)>(reinterpret_cast<void*>(GetProcAddress(c, "_wputenv_s")))) put(L"USERPROFILE", root().c_str()); // the C runtime keeps its own copy
        on_ = _wcsicmp(variable(L"USERPROFILE").c_str(), root().c_str()) == 0; if (!on_) { release(); trouble_ = "The co-op folder is not in use, so these are your own saves."; }
    }
    const char* trouble() { const char* t = trouble_; trouble_ = nullptr; return t; }
    bool closing() const { return closing_; }
    int held() const { return int(held_.size()); }
    bool on() const { return on_; }                         // this FFXV runs from the co-op folder
    const char* invite() const { return invite_; }
    // 1: on. 0: off. -1: not known.
    static int cloud() {
        Steam s; const auto get = steam<void* (*)(void*, int32_t, int32_t, const char*)>("SteamAPI_ISteamClient_GetISteamRemoteStorage");
        const auto app = steam<bool (*)(void*)>("SteamAPI_ISteamRemoteStorage_IsCloudEnabledForApp"), account = steam<bool (*)(void*)>("SteamAPI_ISteamRemoteStorage_IsCloudEnabledForAccount");
        if (!get || !app || !account || !client(s)) return -1;
        void* const r = get(s.client, s.user, s.pipe, "STEAMREMOTESTORAGE_INTERFACE_VERSION014"); return r ? app(r) && account(r) : -1;
    }
    // Why this PC can't, or null. Checked before the host is asked, and again before the restart.
    static const char* refusal() {
        if (!steamId()) return "Steam doesn't answer. Start Steam, then FFXV, and join again.";
        const int c = cloud(); if (c < 0) return "Can't read the Steam Cloud setting, so your own saves might not be safe.";
        if (c) return "Turn off Steam Cloud for FFXV first: in Steam, right-click the game, Properties, General. Then restart FFXV.";
        if (flagrum().empty()) return "Start FFXV with Flagrum, so that it can open again with the mod.";
        return nullptr;
    }
    // The number in ...\slot2\gameplay0.save, or -1.
    static int slotOf(const Path& p) {
        const Path tail = L"\\gameplay0.save"; if (p.size() <= tail.size() || p.compare(p.size() - tail.size(), tail.size(), tail)) return -1;
        const Path at = p.substr(0, p.size() - tail.size()); const size_t s = at.find_last_not_of(L"0123456789"); // the folder's number
        return s != Path::npos && s >= 4 && s + 1 < at.size() && at.size() - s < 4 && !at.compare(s - 4, 5, L"\\slot") ? int(wcstol(at.c_str() + s + 1, nullptr, 10)) : -1;
    }
    // Host: the newest save on this PC, and its slot. age: minutes since it was made. Only read.
    bool newest(std::vector<uint8_t>* out, int& age, int& slot) const {
        const uint64_t id = steamId(); if (!id) return false;
        File best{Path(), 0, 0}; const auto pick = [&](const File& f) { if (slotOf(f.name) >= 0 && f.time > best.time) best = f; };
        list(saves(on_ ? root() : home_, id) + L"\\gameplay", pick); if (!on_) list(cloudFolder(id), pick);
        slot = slotOf(best.name); if (best.name.empty()) return false;
        FILETIME t; GetSystemTimeAsFileTime(&t); const uint64_t now = uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime; age = now > best.time ? int((now - best.time) / 600000000) : 0;
        if (!out) return true;
        for (int i = 0; i < 3; i++) { // FFXV may be writing it
            std::vector<File> a, b; const Path at = best.name.substr(0, best.name.find_last_of(L'\\'));
            list(at, [&](const File& f) { if (f.name == best.name) a.push_back(f); }); const bool ok = read(best.name, *out); Sleep(200);
            list(at, [&](const File& f) { if (f.name == best.name) b.push_back(f); }); if (ok && !a.empty() && a == b) return true;
        }
        return false;
    }
    // Joiner: puts the host's save in the co-op folder, in the slot it came from. The save knows its slot, and
    // FFXV looks for it there and nowhere else. Older co-op saves are put aside. The player's own folder stays as it is.
    // what: for the one-PC check. Whole: a copy of all the player's own files. Bare: without universal_data.
    enum What { Shared = 1, Whole = 2, Bare = 3 };
    const char* install(const std::vector<uint8_t>& save, int slot, int what = Shared) {
        if (!find() || home_.empty()) return "Steam doesn't answer. Start Steam and try again.";
        const Path mine = saves(home_, id_), to = saves(root(), id_); const char* const full = "Windows would not write the co-op folder. Is the disk full?";
        if (slot < 0 || save.empty()) return "The save can't be used. Ask for it again.";
        const Path games = to + L"\\gameplay", there = games + L"\\slot" + std::to_wstring(slot);
        if (!on_ && folder(games)) {
            SYSTEMTIME t; GetLocalTime(&t); wchar_t day[48]; swprintf(day, 48, L"\\%04d-%02d-%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
            const Path old = root() + L"\\earlier-co-op-saves"; if (!make(old) || !MoveFileExW(games.c_str(), (old + day).c_str(), 0)) return "The earlier co-op saves are in use. Restart your PC and try again.";
        }
        if (!make(there) || !make(to + L"\\system")) return full;
        for (const wchar_t* f : {L"\\AppData\\Local", L"\\AppData\\LocalLow", L"\\AppData\\Roaming"}) if (!make(root() + f)) return full; // Windows can't find these for the game unless they exist
        if (what == Whole) {
            bool ok = true; ok &= list(mine, [&](const File& f) { const Path at = to + f.name.substr(mine.size()); ok = ok && make(at.substr(0, at.find_last_of(L'\\'))) && CopyFileW(f.name.c_str(), at.c_str(), FALSE); });
            log("STORY: a copy of all own files is in the co-op folder%s", ok ? "" : ", NOT COMPLETE"); return ok ? nullptr : full;
        }
        if (what != Bare) CopyFileW((mine + L"\\gameplay\\universal_data.save").c_str(), (games + L"\\universal_data.save").c_str(), TRUE);
        for (const wchar_t* f : {L"\\GraphicsConfig.ini", L"\\KeyConfig.ini", L"\\system\\system_data.save", L"\\system\\live_config_data.save"}) CopyFileW((mine + f).c_str(), (to + f).c_str(), TRUE); // the player's own settings, once
        if (!write(there + L"\\gameplay0.save", save)) return full;
        log("STORY: the host's save is in the co-op folder, slot %d, %u bytes%s", slot, unsigned(save.size()), what == Bare ? ", without universal_data" : ""); return nullptr;
    }
    // A copy of the player's own saves, one for each restart. Not needed if all goes well.
    bool backup() {
        const bool known = find(); SYSTEMTIME t; GetLocalTime(&t); wchar_t day[48]; swprintf(day, 48, L"\\your-saves-%04d-%02d-%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        const Path to = root() + day; if (!known) return false; if (folder(to)) return true;
        const Path part = to + L"-part"; bool ok = make(part); int n = 0;
        const Path from[] = {saves(home_, id_), cloud_}; const wchar_t* const name[] = {L"\\savestorage", L"\\steam-cloud"};
        for (int i = 0; i < 2; i++) if (!from[i].empty()) list(from[i], [&](const File& f) {
            const Path at = part + name[i] + f.name.substr(from[i].size()); ok = ok && make(at.substr(0, at.find_last_of(L'\\'))) && CopyFileW(f.name.c_str(), at.c_str(), FALSE); n++; });
        ok = ok && MoveFileExW(part.c_str(), to.c_str(), 0); log("STORY: %s of %d own files", ok ? "backup" : "NO backup", n); return ok;
    }
    // Asks for the co-op folder at the next start, and has Flagrum ready. Then call end().
    const char* restart(const char* invite) {
        const Path exe = flagrum(), next = root() + L"\\next-start"; if (exe.empty()) return "Start FFXV with Flagrum, so that it can open again with the mod.";
        const auto bytes = [](const std::string& t) { return std::vector<uint8_t>(t.begin(), t.end()); };
        const std::string all = find() ? manifest() : ""; if (all.empty() || all.find("? ") != std::string::npos) return "Your own saves could not be read, so nothing was changed.";
        if (!make(root()) || !write(root() + L"\\own-files.txt", bytes(all)) || !write(next, bytes(std::to_string(id_) + "\n" + utf8(cloud_) + "\n" + invite + "\n"))) return "Windows would not write the co-op folder. Is the disk full?";
        STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION p{}; Path line = L"\"" + exe + L"\" --launch"; const Path at = exe.substr(0, exe.find_last_of(L'\\'));
        if (!CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, at.c_str(), &si, &p)) { log("STORY: Flagrum did not start (%lu)", GetLastError()); DeleteFileW(next.c_str()); return "Flagrum did not start. Close FFXV and try again."; }
        // Flagrum refuses while a game runs, so it waits until this one has ended. Should FFXV end in a way that skips leaving(), Flagrum ends with it.
        next_ = p.hThread; job_ = CreateJobObjectW(nullptr, nullptr); limit(JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE); if (job_) AssignProcessToJobObject(job_, p.hProcess);
        closing_ = true; return nullptr;
    }
    // Closes this FFXV. Takes up to 45 seconds, and the menu's windows must keep answering, so not on their thread.
    void end() {
        HWND game{}; EnumWindows(window, LPARAM(&game)); log("STORY: asking FFXV to close. It starts again from the co-op folder");
        if (game) { PostMessageW(game, WM_CLOSE, 0, 0); Sleep(12000); } // as with the X of its window. This thread ends here if FFXV does
        auto last = own(); for (int quiet = 0, i = 0; quiet < 6 && i < 60; i++) { Sleep(500); auto f = own(); quiet = f == last ? quiet + 1 : 0; last = std::move(f); } // never in the middle of a write
        log("STORY: FFXV did not close by itself, and its files have been still for 3 s. Ending it");
        leaving(); TerminateProcess(GetCurrentProcess(), 0);
    }
    // From DllMain as FFXV ends: now Flagrum may start.
    void leaving() { if (closing_.exchange(false)) { limit(0); ResumeThread(next_); } }
    // Compares every file of the player with its content just before the restart. Takes a few seconds, so on a thread of its own.
    void compare() {
        std::vector<uint8_t> b; std::map<std::string, std::string> was; int saves = 0, other = 0; if (!read(root() + L"\\own-files.txt", b)) saves = -1;
        const auto parse = [](const std::string& t, auto each) { for (size_t i = 0, e; (e = t.find('\n', i)) != std::string::npos; i = e + 1) if (e - i > 65) each(t.substr(i + 65, e - i - 65), t.substr(i, 64)); };
        const auto count = [&](const std::string& f, const char* how) { const bool save = f.find("\\gameplay\\") != std::string::npos; (save ? saves : other)++; log("STORY: %s %s since just before the restart: %s", save ? "OWN SAVE" : "own settings or photo list", how, f.substr(f.find_last_of('\\') + 1).c_str()); };
        parse(std::string(b.begin(), b.end()), [&](const std::string& f, const std::string& h) { was[f] = h; });
        parse(manifest(), [&](const std::string& f, const std::string& h) { const auto w = was.find(f); if (w == was.end()) count(f, "new"); else { if (w->second != h) count(f, "changed"); was.erase(w); } });
        for (const auto& w : was) count(w.first, "gone");
        same_ = saves == 0; log("STORY: compared the content of all %d own files, here and in Steam's copy, with just before the restart. Saves that differ: %d. Others, which FFXV may write as it closes: %d. All are locked from now on", held(), saves, other);
    }
    int same() const { return same_; }                     // 1: equal. 0: not. -1: not compared yet
    // How many files the game has written in the co-op folder since it started.
    int touched() const {
        FILETIME made, x; GetProcessTimes(GetCurrentProcess(), &made, &x, &x, &x); const uint64_t from = uint64_t(made.dwHighDateTime) << 32 | made.dwLowDateTime; int n = 0;
        list(saves(root(), id_), [&](const File& f) { n += f.time > from; }); return n;
    }
    // While playing from the co-op folder: is there a new file among the player's own, or any other difference? The locks should prevent all but the first.
    bool changed(int64_t now) {
        if (!on_ || changed_ || (looked_ && now - looked_ < 10000)) return changed_;
        looked_ = now; changed_ = same_ == 0 || !(own() == before_);
        if (changed_) log("STORY: SOMETHING CHANGED OR WAS ADDED AMONG THE PLAYER'S OWN FILES");
        return changed_;
    }
};
inline Story story;
} // namespace lt
