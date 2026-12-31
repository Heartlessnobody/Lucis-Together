// Stand-ins for the DLLs and the program that src/story.h looks for, all in one source:
// Steam's public functions, Flagrum's mod loader (only its name matters) and Flagrum itself.
#include <windows.h>
#include <cstdint>
#include <string>
#ifdef FLAGRUM
int wmain(int c, wchar_t** v) { // starts the game as Flagrum does: suspended, then resumed, with its own environment
    if (c < 2 || wcscmp(v[1], L"--launch")) return 2;
    wchar_t game[1024], args[1024]; if (!GetEnvironmentVariableW(L"LT_TEST_GAME", game, 1024) || !GetEnvironmentVariableW(L"LT_TEST_ARGS", args, 1024)) return 3;
    wchar_t home[1024], held[1024]; if (!GetEnvironmentVariableW(L"USERPROFILE", home, 1024) || wcsstr(home, L"LucisTogether")) return 5; // Flagrum keeps its own settings
    HANDLE busy = INVALID_HANDLE_VALUE; if (GetEnvironmentVariableW(L"LT_TEST_BUSY", held, 1024)) busy = CreateFileW(held, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    Sleep(700); STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION p; std::wstring line = L"\"" + std::wstring(game) + L"\\ffxv_s.exe\" " + args;
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = CreateFileW((std::wstring(game) + L"\\out2.txt").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    if (!CreateProcessW(nullptr, &line[0], nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, game, &si, &p)) return 4;
    ResumeThread(p.hThread); if (busy != INVALID_HANDLE_VALUE) Sleep(5000); return 0;
}
#else
#define API extern "C" __declspec(dllexport)
static int thing;
API void* SteamClient() { return &thing; }
API int32_t SteamAPI_GetHSteamUser() { return 1; }
API int32_t SteamAPI_GetHSteamPipe() { return 1; }
API void* SteamAPI_ISteamClient_GetISteamUser(void*, int32_t, int32_t, const char* v) { return strcmp(v, "SteamUser019") ? nullptr : &thing; }
API uint64_t SteamAPI_ISteamUser_GetSteamID(void*) { return 76561197960265729ull; }
API void* SteamAPI_ISteamClient_GetISteamRemoteStorage(void*, int32_t, int32_t, const char* v) { return strcmp(v, "STEAMREMOTESTORAGE_INTERFACE_VERSION014") ? nullptr : &thing; }
API bool SteamAPI_ISteamRemoteStorage_IsCloudEnabledForApp(void*) { return GetEnvironmentVariableW(L"LT_TEST_CLOUD", nullptr, 0) != 0; }
API bool SteamAPI_ISteamRemoteStorage_IsCloudEnabledForAccount(void*) { return true; }
#endif
