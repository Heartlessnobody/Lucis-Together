// Lucis Together in-game bridge. Installed as dinput8.dll beside ffxv_s.exe; the
// game loads it by name and we forward the one real export to Windows' copy.
#include "bridge.h"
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

DWORD WINAPI work(void*) {
    using namespace lt;
    wchar_t path[MAX_PATH], ini[MAX_PATH];
    besidePath(L"LucisTogether.ini", ini);
    if (GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) return 0;   // no ini, stay a plain forwarder
    char mode[16], invite[96], address[32];
    iniText(ini, L"Mode", mode, sizeof mode); iniText(ini, L"Invite", invite, sizeof invite); iniText(ini, L"Address", address, sizeof address);
    if (!_stricmp(mode, "off") || !mode[0]) return 0;
    besidePath(L"LucisTogether.log", path);
    logFile = _wfopen(path, L"w");
    log("Lucis Together native 2.0-alpha, protocol LT19, mode %s", mode);
    if (GetPrivateProfileIntW(L"LucisTogether", L"CheckGame", 1, ini) && !supportedGame()) { log("STOP: unsupported game build"); return 0; }
    // The desktop overlay takes the same lock, so only one of them can drive the script.
    if (!GetPrivateProfileIntW(L"LucisTogether", L"SecondCopy", 0, ini)) {
        const HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\LucisTogetherPose09");
        const DWORD got = lock ? WaitForSingleObject(lock, 0) : WAIT_FAILED;
        if (got != WAIT_OBJECT_0 && got != WAIT_ABANDONED) { log("STOP: the desktop overlay or another copy is already connected"); return 0; }
    }
    AddVectoredExceptionHandler(1, onFault);

    Mode m; Link* wire = nullptr;
    if (!_stricmp(mode, "probe")) m = Mode::Probe;
    else if (!_stricmp(mode, "demo")) m = Mode::Demo;
    else if (!_stricmp(mode, "host") || !_stricmp(mode, "join")) {
        const bool join = !_stricmp(mode, "join");
        m = join ? Mode::Join : Mode::Host;
        uint32_t ip = 0; uint8_t key[16];
        if (!decodeInvite(invite, ip, key)) {
            in_addr a{};
            if (join || invite[0]) { log("STOP: Invite is not a valid LT9 code"); return 0; }
            if (inet_pton(AF_INET, address, &a) != 1 || !privateAddress(a.s_addr) ||
                BCryptGenRandom(nullptr, key, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) { log("STOP: set Address to this PC's private IPv4 address"); return 0; }
            ip = a.s_addr;
            char text[25]; encodeKey(key, text);
            besidePath(L"LucisTogether-invite.txt", path);
            if (FILE* f = _wfopen(path, L"w")) { fprintf(f, "LT9-%s-%s\n", address, text); fclose(f); }
            log("Invite saved to LucisTogether-invite.txt");       // never log the key
        }
        if (!link_.open(join, ip, key)) { log("STOP: could not open the network socket (%d)", WSAGetLastError()); return 0; }
        wire = &link_;
    } else { log("STOP: Mode must be probe, demo, host, join or off"); return 0; }
    timeBeginPeriod(1);
    bridge.start(m, wire);
    bridge.run();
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

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    self = module; DisableThreadLibraryCalls(module);
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* name = wcsrchr(exe, L'\\');
    if (!GetModuleFileNameW(self, folder, MAX_PATH) || !name || _wcsicmp(name + 1, L"ffxv_s.exe")) return TRUE;
    if (wchar_t* slash = wcsrchr(folder, L'\\')) slash[1] = 0;
    if (HANDLE t = CreateThread(nullptr, 0, work, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
