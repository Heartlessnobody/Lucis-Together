// Playing in the host's story. The joiner's FFXV starts again with a separate folder for its saves,
// which holds a copy of the host's. FFXV looks for its saves below the folder that the environment
// variable USERPROFILE names, so a new value for that one start is all it takes: no hook, no changed
// code. A start in the usual way knows nothing of it and opens the player's own saves.
//
// Steam Cloud must be off for FFXV on this PC. With it on, FFXV can take the player's own saves from
// Steam instead. The mod only reads that setting. It never changes it.
#pragma once
#include "share.h"
#include <windows.h>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace lt {
inline void log(const char* format, ...);
class Story {
    using Path = std::wstring;
    struct File { Path name; uint64_t size, time; bool operator==(const File& f) const { return name == f.name && size == f.size && time == f.time; } };
    bool on_ = false, changed_ = false; Path home_; std::vector<File> before_; int64_t looked_ = 0; char invite_[96]{};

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
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (name != L"snapshot") ok &= list(at + L"\\" + name, each); } // photos are not progress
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
    std::vector<File> own(uint64_t id) const { // the player's own progress, wherever FFXV keeps it
        std::vector<File> f; const auto add = [&](const File& x) { f.push_back(x); };
        list(saves(home_, id) + L"\\gameplay", add); list(cloudFolder(id), add); return f;
    }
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
    Path root() const { return home_ + L"\\LucisTogether"; }
    static Path flagrum() { // the mod loader is part of Flagrum, so its place tells where Flagrum is
        const HMODULE m = GetModuleHandleW(L"Drautos.dll"); wchar_t b[MAX_PATH]; if (!m || !GetModuleFileNameW(m, b, MAX_PATH)) return Path();
        Path p = b;
        for (int i = 0; i < 5; i++) { const size_t s = p.find_last_of(L'\\'); if (s == Path::npos) break; p.resize(s); const Path exe = p + L"\\Flagrum.exe"; if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) return exe; }
        return Path();
    }
public:
    // Before anything else in the process asks. The invite is for one use.
    void begin() {
        home_ = variable(L"LUCIS_TOGETHER_HOME"); on_ = !home_.empty(); if (!on_) { home_ = variable(L"USERPROFILE"); return; }
        const Path v = variable(L"LUCIS_TOGETHER_INVITE"); for (size_t i = 0; i < v.size() && i < 95; i++) invite_[i] = char(v[i]);
        SetEnvironmentVariableW(L"LUCIS_TOGETHER_INVITE", nullptr);
        if (_wcsicmp(variable(L"USERPROFILE").c_str(), root().c_str())) { log("STORY: the co-op folder is not in use"); on_ = false; }
    }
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
    // Host: the newest save on this PC. age: minutes since it was made. Only read.
    bool newest(std::vector<uint8_t>* out, int& age) const {
        const uint64_t id = steamId(); if (!id) return false;
        File best{Path(), 0, 0}; const auto pick = [&](const File& f) { const Path tail = L"\\gameplay0.save"; if (f.name.size() > tail.size() && !f.name.compare(f.name.size() - tail.size(), tail.size(), tail) && f.time > best.time) best = f; };
        list(saves(on_ ? root() : home_, id) + L"\\gameplay", pick); if (!on_) list(cloudFolder(id), pick);
        if (best.name.empty()) return false;
        FILETIME t; GetSystemTimeAsFileTime(&t); const uint64_t now = uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime; age = now > best.time ? int((now - best.time) / 600000000) : 0;
        if (!out) return true;
        for (int i = 0; i < 3; i++) { // FFXV may be writing it
            std::vector<File> a, b; const Path at = best.name.substr(0, best.name.find_last_of(L'\\'));
            list(at, [&](const File& f) { if (f.name == best.name) a.push_back(f); }); const bool ok = read(best.name, *out); Sleep(200);
            list(at, [&](const File& f) { if (f.name == best.name) b.push_back(f); }); if (ok && !a.empty() && a == b) return true;
        }
        return false;
    }
    // Joiner: puts the host's save in the first slot of the co-op folder. Nothing else there or in the player's own folder changes.
    const char* install(const std::vector<uint8_t>& save) {
        const uint64_t id = steamId(); if (!id || home_.empty()) return "Steam doesn't answer. Start Steam and try again.";
        const Path mine = saves(home_, id), to = saves(root(), id); const char* const full = "Windows would not write the co-op folder. Is the disk full?";
        if (!make(to + L"\\gameplay\\slot0") || !make(to + L"\\system")) return full;
        for (const wchar_t* f : {L"\\GraphicsConfig.ini", L"\\KeyConfig.ini", L"\\system\\system_data.save", L"\\system\\live_config_data.save"}) CopyFileW((mine + f).c_str(), (to + f).c_str(), TRUE); // the player's own settings, once
        if (!write(to + L"\\gameplay\\slot0\\gameplay0.save", save)) return full;
        log("STORY: the host's save is in the co-op folder, %u bytes", unsigned(save.size())); return nullptr;
    }
    // A copy of the player's own saves, one for each day. Not needed if all goes well.
    bool backup() const {
        const uint64_t id = steamId(); SYSTEMTIME t; GetLocalTime(&t); wchar_t day[40]; swprintf(day, 40, L"\\your-saves-%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
        const Path to = root() + day; if (!id) return false; if (folder(to)) return true;
        const Path part = to + L"-part"; bool ok = make(part); int n = 0;
        const Path from[] = {saves(home_, id), cloudFolder(id)}; const wchar_t* const name[] = {L"\\savestorage", L"\\steam-cloud"};
        for (int i = 0; i < 2; i++) if (!from[i].empty()) list(from[i], [&](const File& f) {
            const Path at = part + name[i] + f.name.substr(from[i].size()); ok = ok && make(at.substr(0, at.find_last_of(L'\\'))) && CopyFileW(f.name.c_str(), at.c_str(), FALSE); n++; });
        ok = ok && MoveFileExW(part.c_str(), to.c_str(), 0); log("STORY: %s of %d own files", ok ? "backup" : "NO backup", n); return ok;
    }
    // Starts Flagrum with the co-op folder and closes this FFXV. Returns only when that fails.
    const char* restart(const char* invite) const {
        const Path exe = flagrum(); if (exe.empty()) return "Start FFXV with Flagrum, so that it can open again with the mod.";
        const std::pair<const wchar_t*, Path> set[] = {{L"USERPROFILE", root()}, {L"LUCIS_TOGETHER_HOME", home_}, {L"LUCIS_TOGETHER_INVITE", Path(invite, invite + strlen(invite))}};
        const Path was = variable(L"USERPROFILE"); for (const auto& s : set) SetEnvironmentVariableW(s.first, s.second.c_str());
        STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION p{}; Path line = L"\"" + exe + L"\" --launch"; const Path at = exe.substr(0, exe.find_last_of(L'\\'));
        const BOOL ok = CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, at.c_str(), &si, &p);
        if (!ok) { const DWORD e = GetLastError(); log("STORY: Flagrum did not start (%lu)", e); SetEnvironmentVariableW(L"USERPROFILE", was.c_str()); for (int i = 1; i < 3; i++) SetEnvironmentVariableW(set[i].first, nullptr); return "Flagrum did not start. Close FFXV and try again."; }
        log("STORY: FFXV closes and starts again from the co-op folder");
        ResumeThread(p.hThread); TerminateProcess(GetCurrentProcess(), 0); // Flagrum refuses while a game runs, so end at once. The main menu has nothing unsaved
        return nullptr;
    }
    // How many files the game has written in the co-op folder since it started.
    int touched() const {
        FILETIME made, x; GetProcessTimes(GetCurrentProcess(), &made, &x, &x, &x); const uint64_t from = uint64_t(made.dwHighDateTime) << 32 | made.dwLowDateTime; int n = 0;
        list(saves(root(), steamId()), [&](const File& f) { n += f.time > from; }); return n;
    }
    // While playing from the co-op folder: have the player's own saves changed? They must not.
    bool changed(int64_t now) {
        if (!on_ || changed_ || (looked_ && now - looked_ < 10000)) return changed_;
        const uint64_t id = steamId(); if (!id) return false;
        auto f = own(id); if (!looked_) { before_ = std::move(f); log("STORY: watching %d of the player's own files", int(before_.size())); }
        else if (!(f == before_)) { changed_ = true; log("STORY: ONE OF THE PLAYER'S OWN SAVES CHANGED"); }
        looked_ = now; return changed_;
    }
};
inline Story story;
} // namespace lt
