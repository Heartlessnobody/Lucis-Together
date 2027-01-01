// Lucis Together in-game bridge. Installed as dinput8.dll beside ffxv_s.exe; the
// game loads it by name and we forward the one real export to Windows' copy.
#include "lobby.h"
#include <mmsystem.h>
#include <unknwn.h>
#include <cstdlib>
#include <cwchar>

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID*, IUnknown*);

namespace {
HMODULE self;
wchar_t folder[MAX_PATH];
lt::Bridge bridge;   // static on purpose, see Bridge
lt::Link link_;
lt::Lobby lobby;
bool allowed, jumps = true, turns = true, trace, keepParty, solo; // solo: send the others away first, for tests.  trace: write every update to the log
int only = -1; // Way= in the ini, for tests
int prefer = lt::Roster::Unknown; // Character= in the ini: whom to play when a session starts
HANDLE session;      // the bridge thread while a session runs
bool debugging;      // the bridge runs for the debug page, without a session

bool besidePath(const wchar_t* name, wchar_t* out) { return swprintf(out, MAX_PATH, L"%ls%ls", folder, name) > 0; }

void iniText(const wchar_t* ini, const wchar_t* key, char* out, int size) {
    wchar_t text[128];
    GetPrivateProfileStringW(L"LucisTogether", key, L"", text, 128, ini);
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out, size, nullptr, nullptr);
    out[size - 1] = 0;
}
// The graph is only known to match this one base archive (Steam build 6575095).
bool supportedGame() {
    static const uint8_t want[32] = {0x53,0xC6,0x34,0xA6,0xF6,0x9B,0x5C,0x14,0x89,0x99,0x30,0x3D,0x56,0x64,0xE4,0x47,
                                     0x91,0x5D,0xE0,0x5E,0x4D,0x02,0xC4,0x15,0xEF,0x04,0xAF,0x7C,0x89,0x1B,0x12,0x76};
    wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return false;
    const wchar_t* tail = L"datas\\level\\world\\worldshare\\worldshare_buddy.earc";
    if (slash + 1 + wcslen(tail) >= path + MAX_PATH) return false;
    wcscpy(slash + 1, tail);
    FILE* f = _wfopen(path, L"rb");
    if (!f) return false;
    BCRYPT_ALG_HANDLE a{}; BCRYPT_HASH_HANDLE h{}; uint8_t got[32]{}; static uint8_t b[65536];
    bool ok = BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 && BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) >= 0;
    for (size_t n; ok && (n = fread(b, 1, sizeof b, f)) > 0;) ok = BCryptHashData(h, b, ULONG(n), 0) >= 0;
    ok = ok && BCryptFinishHash(h, got, 32, 0) >= 0 && !memcmp(got, want, 32);
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    fclose(f);
    return ok;
}

void startLink(bool join) {
    bridge.prefer = prefer; bridge.way = only; bridge.keepParty = keepParty; bridge.solo = solo; link_.motion.jumps = jumps; link_.motion.turns = turns;
    bridge.start(join ? lt::Mode::Join : lt::Mode::Host, &link_, trace);
}
DWORD WINAPI bridgeThread(void*) { bridge.run(); return 0; }
DWORD WINAPI menuThread(void*) { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); lt::menus.run(); return 0; }

// Mode=story, one PC: the player's own newest save stands in for the host's. Shows whether FFXV really
// keeps to the co-op folder, and leaves the player's own saves alone.
void storyTest(int what) {
    using namespace lt;
    if (const char* t = story.trouble()) { log("STOP: %s", t); return; }
    if (!story.on()) {
        // One restart for each install, whatever happens. LiveTest.ps1 removes this file.
        wchar_t once[MAX_PATH]; besidePath(L"LucisTogether-story-once.txt", once); const HANDLE h = CreateFileW(once, GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) { log("STOP: FFXV was restarted once already, and this start is an ordinary one. Install the check again to repeat it"); return; }
        CloseHandle(h);
        for (int i = 0; i < 120 && Story::cloud() < 0; i++) Sleep(1000);
        Sleep(20000);                                      // let the main menu come up
        std::vector<uint8_t> save; int age = 0, slot = 0; const char* no = Story::refusal();
        if (!no && !story.newest(&save, age, slot)) no = "No save was found on this PC.";
        if (!no && !story.backup()) no = "The backup failed.";
        if (!no) no = story.install(save, slot, what);
        if (!no) no = story.restart("");
        if (!no) story.end();
        log("STOP: %s", no); return;
    }
    log("STORY: playing from the co-op folder, try %d. Choose Load: %s", what, what == Story::Whole ? "copies of all your own saves should be there. Load the newest" : "only one save should be there. Load it");
    if (Story::cloud() == 1) { log("STOP: Steam Cloud is on"); return; }
    bridge.start(Mode::Probe, nullptr, trace); if (HANDLE t = CreateThread(nullptr, 0, bridgeThread, nullptr, 0, nullptr)) CloseHandle(t);
    uint64_t since = 0; bool told = false;
    for (int i = 0; ; i++) {
        Sleep(1000); const bool bad = story.changed(int64_t(GetTickCount64()));
        if (i % 10 == 9) log("STORY: %d files in the co-op folder were written since the start", story.touched());
        if (bad) { log("STORY DONE: FAIL, your own files changed"); return; }
        // A save that only loads writes nothing, so the verdict waits for the tester to save.
        const bool loaded = bridge.passed() && story.same() >= 0, wrote = story.touched() > 0;
        if (loaded && !since) { since = GetTickCount64(); if (!wrote) { bridge.save(); log("STORY: the save loaded. The mod now asks FFXV to save by itself. Wait"); } }
        if (loaded && !wrote && !told && GetTickCount64() - since > 60000) { told = true; log("STORY: FFXV did not save by itself. Save the game in an empty row, which writes to the co-op folder only"); }
        if (loaded && (wrote || GetTickCount64() - since > 600000)) { Sleep(15000); const bool late = story.changed(int64_t(GetTickCount64())); log("STORY DONE: %s, a save loaded (%s) and FFXV wrote %d files in the co-op folder. %d own files, here and in Steam's copy, were locked. Own saves by content against just before the restart: %s", late ? "FAIL" : !story.touched() ? "UNCLEAR" : "PASS", told ? "saved by hand" : "saved by the mod", story.touched(), story.held(), late ? "CHANGED" : "no difference. No file added"); return; }
    }
}

DWORD WINAPI work(void*) {
    using namespace lt;
    wchar_t path[MAX_PATH], old[MAX_PATH], ini[MAX_PATH];
    besidePath(L"LucisTogether.ini", ini);
    char mode[16], invite[96], address[32];
    iniText(ini, L"Mode", mode, sizeof mode); iniText(ini, L"Invite", invite, sizeof invite); iniText(ini, L"Address", address, sizeof address);
    if (!mode[0]) strcpy(mode, "lobby");                       // no ini needed for normal play
    if (!_stricmp(mode, "off")) return 0;
    besidePath(L"LucisTogether.log", path); besidePath(L"LucisTogether-previous.log", old);
    MoveFileExW(path, old, MOVEFILE_REPLACE_EXISTING);
    logFile = _wfopen(path, L"w");
    log("Lucis Together native 2.0-experimental1, protocol LT19, mode %s", mode);
    if (story.on()) { log("STORY: %d own files are locked", story.held()); if (HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD { story.compare(); return 0; }, nullptr, 0, nullptr)) CloseHandle(t); }
    const char* problem = "";
    char who[16]; iniText(ini, L"Character", who, sizeof who);
    for (int c = 0; c < 4; c++) if (!_stricmp(who, Roster::name(c))) prefer = c;
    iniText(ini, L"Way", who, sizeof who); only = bridge.way = Roster::wayNamed(who); if (only >= 0) log("Way=%s: characters change only that way", who);
    jumps = GetPrivateProfileIntW(L"LucisTogether", L"Jumps", 1, ini) != 0; turns = GetPrivateProfileIntW(L"LucisTogether", L"Turns", 1, ini) != 0;
    trace = GetPrivateProfileIntW(L"LucisTogether", L"Trace", 0, ini) != 0;
    solo = GetPrivateProfileIntW(L"LucisTogether", L"TestSolo", 0, ini) != 0;
    keepParty = GetPrivateProfileIntW(L"LucisTogether", L"KeepParty", 0, ini) != 0; // not proven in the real game yet
    heldKey = GetPrivateProfileIntW(L"LucisTogether", L"HeldKey", 0, ini) != 0; // tests: a direction is held all the time
    char opener[8]; iniText(ini, L"Key", opener, sizeof opener); if ((opener[0] | 32) == 'f' && atoi(opener + 1) >= 1 && atoi(opener + 1) <= 12) menuKey = atoi(opener + 1);
    const bool second = GetPrivateProfileIntW(L"LucisTogether", L"SecondCopy", 0, ini) != 0;
    if (GetPrivateProfileIntW(L"LucisTogether", L"CheckGame", 1, ini) && !supportedGame()) problem = "This version of FFXV isn't supported, so co-op is off.";
    // The desktop overlay takes the same lock, so only one of them can drive the script.
    else if (!second) {
        const HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\LucisTogetherPose09");
        const DWORD got = lock ? WaitForSingleObject(lock, story.on() ? 15000 : 0) : WAIT_FAILED;
        if (got != WAIT_OBJECT_0 && got != WAIT_ABANDONED) problem = "The old overlay is running. Close it and restart FFXV.";
    }
    const bool window = !_stricmp(mode, "lobby");
    if (problem[0]) { log("STOP: %s", problem); if (!window) return 0; }
    else { AddVectoredExceptionHandler(1, onFault); timeBeginPeriod(1); }
    if (window) {
        allowed = !problem[0];
        if (allowed && GetPrivateProfileIntW(L"LucisTogether", L"Menus", 1, ini)) if (HANDLE t = CreateThread(nullptr, 0, menuThread, nullptr, 0, nullptr)) CloseHandle(t);
        lobby.run(self, problem, second, ini); return 0;
    }

    if (!_stricmp(mode, "story")) { char w[8]; iniText(ini, L"Try", w, sizeof w); const int n = atoi(w); storyTest(n >= Story::Shared && n <= Story::Bare ? n : int(Story::Shared)); return 0; }
    if (!_stricmp(mode, "all")) { bridge.startAll(); bridge.run(); return 0; }
    if (!_stricmp(mode, "short")) { bridge.startShort(); bridge.run(); return 0; }
    if (!_stricmp(mode, "ground") || !_stricmp(mode, "far")) { besidePath(L"LucisTogether-points.txt", path); if (!GroundTest::load(path)) { log("STOP: LucisTogether-points.txt is missing or has no points"); return 0; } }
    bridge.prefer = prefer; bridge.fightDelay = int(GetPrivateProfileIntW(L"LucisTogether", L"FightDelay", 0, ini));
    const struct { const char* name; Mode mode; } alone[] = {{"probe", Mode::Probe}, {"demo", Mode::Demo}, {"moves", Mode::Moves}, {"roam", Mode::Roam}, {"swap", Mode::Swap}, {"fight", Mode::Fight}, {"world", Mode::World}, {"clock", Mode::Clock}, {"smooth", Mode::Smooth}, {"leave", Mode::Leave}, {"go", Mode::Go}, {"ground", Mode::Ground}, {"far", Mode::Far}, {"party", Mode::Party}};
    for (const auto& a : alone) if (!_stricmp(mode, a.name)) { bridge.start(a.mode, nullptr, trace); bridge.run(); return 0; }
    const bool join = !_stricmp(mode, "join");
    if (!join && _stricmp(mode, "host")) { log("STOP: Mode must be lobby, probe, demo, moves, roam, ground, far, swap, fight, world, clock, leave, go, story, party, smooth, all, short, host, join or off"); return 0; }
    uint32_t ip = 0; uint8_t key[16];
    if (!decodeInvite(invite, ip, key)) {
        in_addr a{};
        if (join || invite[0]) { log("STOP: Invite is not a valid LTX code"); return 0; }
        if (inet_pton(AF_INET, address, &a) != 1 || !privateAddress(a.s_addr) ||
            BCryptGenRandom(nullptr, key, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) { log("STOP: set Address to this PC's private IPv4 address"); return 0; }
        ip = a.s_addr;
        char text[25]; encodeKey(key, text);
        besidePath(L"LucisTogether-invite.txt", path);
        if (FILE* f = _wfopen(path, L"w")) { fprintf(f, "LTX-%s-%s\n", address, text); fclose(f); }
        log("Invite saved to LucisTogether-invite.txt");       // never log the key
    }
    if (!link_.open(join, ip, key)) { log("STOP: could not open the network socket (%d)", WSAGetLastError()); return 0; }
    startLink(join);
    if (const int after = GetPrivateProfileIntW(L"LucisTogether", L"EndAfter", 0, ini)) { // tests: leave the session this many seconds after a save has loaded, as the menu does
        session = CreateThread(nullptr, 0, bridgeThread, nullptr, 0, nullptr); while (roster.me() < 0) Sleep(200); Sleep(DWORD(after) * 1000); endSession(); return 0;
    }
    bridge.run();
    return 0;
}

decltype(&DirectInput8Create) realCreate;
BOOL CALLBACK loadReal(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t p[MAX_PATH];
    const UINT n = GetSystemDirectoryW(p, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return TRUE;
    wcscat(p, L"\\dinput8.dll");
    if (HMODULE real = LoadLibraryW(p))
        realCreate = reinterpret_cast<decltype(realCreate)>(reinterpret_cast<void*>(GetProcAddress(real, "DirectInput8Create")));
    return TRUE;
}
} // namespace

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version, REFIID id, LPVOID* out, IUnknown* outer) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, loadReal, nullptr, nullptr);
    return realCreate ? realCreate(instance, version, id, out, outer) : E_FAIL;
}

void lt::pressFight() { if (session && !debugging) bridge.fightPressed(); }
// These run on the lobby's thread.
static void stopDebug() {
    if (!debugging) return;
    bridge.stop(); WaitForSingleObject(session, INFINITE); CloseHandle(session); session = nullptr; debugging = false; lt::status.set({});
}
void lt::startDebug() {
    if (debugging) { if (bridge.stay()) return; stopDebug(); } // it was only cleaning up after a session
    if (!allowed || session) return;
    log("Debug page opened without a session"); bridge.prefer = prefer; bridge.start(Mode::Debug, nullptr, trace);
    session = CreateThread(nullptr, 0, bridgeThread, nullptr, 0, nullptr); debugging = session != nullptr;
}
bool lt::beginSession(bool join, const char* invite, const char* name, char* error, int size) {
    uint32_t ip; uint8_t key[16];
    stopDebug();
    if (!allowed || session || !decodeInvite(invite, ip, key)) return false;
    if (!link_.open(join, ip, key)) {
        const int e = WSAGetLastError(); log("Socket failed (%d)", e);
        snprintf(error, size_t(size), e == WSAEADDRINUSE || e == WSAEACCES ? "Another host is already running on this PC. Close it first." : "Windows would not open the network (%d). Try another network.", e);
        return false;
    }
    share.reset(); cleanName(name, 48, link_.me.name);
    log(join ? "Joining" : "Hosting");
    bridge.title = lt::menus.open() != lt::Menus::Esc;
    startLink(join);
    session = CreateThread(nullptr, 0, bridgeThread, nullptr, 0, nullptr);
    if (session) return true;
    link_.close(); snprintf(error, size_t(size), "Could not start the session.");
    return false;
}
void lt::goToFriend() { if (session) bridge.go(); }
void lt::endSession() {
    if (!session || debugging) return;
    const bool owes = bridge.owes();                            // copies of the host's enemies are still here, and go after the party
    if (bridge.leave(owes)) for (int i = 0; i < 80 && bridge.leaving(); i++) Sleep(50); // puts the story's party back, unless a menu or battle is in the way
    if (owes) { bridge.part(); lt::roster.end(); debugging = true; link_.bye(); link_.close(); share.reset(); log("Disconnected"); return; }
    bridge.stop(); lt::roster.end();
    WaitForSingleObject(session, INFINITE);                     // every bridge loop checks stop within a scan
    CloseHandle(session); session = nullptr;
    link_.bye(); link_.close(); share.reset(); log("Disconnected");
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_DETACH) lt::story.leaving();
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    self = module; DisableThreadLibraryCalls(module);
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* name = wcsrchr(exe, L'\\');
    if (!GetModuleFileNameW(self, folder, MAX_PATH) || !name || _wcsicmp(name + 1, L"ffxv_s.exe")) return TRUE;
    if (wchar_t* slash = wcsrchr(folder, L'\\')) slash[1] = 0;
    lt::story.begin();                                         // before the game asks where its saves are
    if (HANDLE t = CreateThread(nullptr, 0, work, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
