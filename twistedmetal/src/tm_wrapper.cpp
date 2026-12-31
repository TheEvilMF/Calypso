// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * DLSS 5 (tm_wrapper.h): loads ReShade out of Calypso's folder wrapper\ when the player has switched it on.
 */
#include "tm_wrapper.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_files_sums.h"
#include "tm_gamefile.h"
#include "tm_start_screen.h"
std::string tm_root(void);                         /* Calypso's folder, with \ at the end */
std::wstring tm_wide_text(const char* s);          /* tm_display.cpp */

namespace {
bool s_on; const wchar_t* s_why = L"";
constexpr wchar_t THEIRS[] = L"nvngx_dlssnr.dll", RESHADE[] = L"ReShade64.dll";

std::wstring full(std::wstring p) { wchar_t b[2048]; const DWORD n = GetFullPathNameW(p.c_str(), 2048, b, nullptr); return n && n < 2048 ? std::wstring(b, n) : p; }
std::wstring root() { return full(tm_wide_text(tm_root().c_str())); }                /* ends with \ */
std::wstring program() { wchar_t b[2048]; const DWORD n = GetModuleFileNameW(nullptr, b, 2048); std::wstring d(b, n < 2048 ? n : 0); d.resize(d.find_last_of(L'\\') + 1); return d; }
bool file(const std::wstring& p) { WIN32_FILE_ATTRIBUTE_DATA a; return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) && !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (a.nFileSizeLow || a.nFileSizeHigh); }
bool wine() { const HMODULE n = GetModuleHandleA("ntdll.dll"); return n && GetProcAddress(n, "wine_get_version"); }
std::string release() { std::string s; if (FILE* f = _wfopen((program() + L"release.json").c_str(), L"rb")) { char t[4096]; for (size_t k; (k = fread(t, 1, sizeof t, f)) > 0;) s.append(t, k); fclose(f); } return s; }
/* 1: the file of engine\release.json, 0: another one, -1: there is no list, or it is not in it */
int right(const std::wstring& p)
{
    const std::string l = release(); const size_t at = l.find("\"engine/wrapper/ReShade64.dll\""), sum_at = at == l.npos ? at : l.find('"', l.find('[', at)); if (sum_at == l.npos) return -1;
    uint8_t sum[32]; char hex[65]; if (tm_sum_file(p, sum) != TM_FILE_SUM) return 0; for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", sum[i]); return !l.compare(sum_at + 1, 64, hex);
}
void no(const wchar_t* why, const char* log, DWORD error = 0)
{
    s_why = why; if (error) fprintf(stderr, "[wrapper] DLSS 5 is not loaded: %s (Windows error %lu). The game goes on without it\n", log, error); else fprintf(stderr, "[wrapper] DLSS 5 is not loaded: %s. The game goes on without it\n", log);
}
}

bool tm_wrapper_on(void) { return s_on; }
const wchar_t* tm_wrapper_why(void) { return s_why; }
bool tm_wrapper_offered(void)
{
    static const bool is = !wine() && (file(program() + L"wrapper\\" + RESHADE) || (!g_tm_gameface && file(root() + L"wrapper\\" + RESHADE)) || release().find("\"engine/wrapper/ReShade64.dll\"") != std::string::npos); return is;
}
TmWrapperFile tm_wrapper_file(std::wstring* where)
{
    const std::wstring r = root(); if (file(r + L"wrapper\\" + THEIRS)) return TM_WRAPPER_FOUND;
    const std::pair<std::wstring, const wchar_t*> other[] = { { program(), L"engine" }, { program() + L"wrapper\\", L"engine\\wrapper" }, { r, L"" } };
    for (const auto& [dir, name] : other) if (file(dir + THEIRS)) { if (where) *where = name; return TM_WRAPPER_ELSEWHERE; }
    return TM_WRAPPER_MISSING;
}
void tm_wrapper_load(void)
{
    const char* e = getenv("TM_DLSS5"); if (!e || !atoi(e)) return; const ULONGLONG t0 = GetTickCount64();
    if (wine()) return no(L"DLSS 5 is only for Windows.", "not under Wine");
    const std::wstring dir = root() + L"wrapper\\", dll = dir + RESHADE;
    if (tm_wrapper_file() != TM_WRAPPER_FOUND) return no(L"nvngx_dlssnr.dll is not in the folder wrapper.", "nvngx_dlssnr.dll is not in the folder wrapper");
    if (!file(dll)) return no(L"A file of DLSS 5 is missing. Start the game from Calypso.", "wrapper\\ReShade64.dll is missing");
    if (!file(dir + L"ReShade.ini")) return no(L"A file of DLSS 5 is missing. Start the game from Calypso.", "wrapper\\ReShade.ini is missing");
    /* held open from here on: nobody can put another file in its place between the look and the loading */
    const HANDLE held = CreateFileW(dll.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (held == INVALID_HANDLE_VALUE) return no(L"A file of DLSS 5 cannot be opened.", "wrapper\\ReShade64.dll cannot be opened", GetLastError());
    const int is = right(dll);
    if (is == 0 || (is < 0 && g_tm_gameface)) { CloseHandle(held); return no(L"A file of DLSS 5 is not the one Calypso came with.", is ? "ReShade64.dll is not in engine\\release.json" : "ReShade64.dll is not the one of engine\\release.json"); }
    const std::wstring ini = dir + L"ReShade.ini";      /* the add-on has an on and off of its own in its menu and keeps it: the switch in Calypso is the one that counts */
    if (!GetPrivateProfileIntW(L"RenoDX.DLSS5", L"NeuralUplift", 1, ini.c_str()) && WritePrivateProfileStringW(L"RenoDX.DLSS5", L"NeuralUplift", L"1", ini.c_str())) fprintf(stderr, "[wrapper] DLSS 5 was off in its own menu: on again\n");
    tm_start_device_wait(3000);      /* the start picture has a small Direct3D 11 device of its own: made before ReShade is there, it stays out of it */
    SetEnvironmentVariableW(L"RESHADE_BASE_PATH_OVERRIDE", dir.c_str());      /* its settings, its log and its add-ons: all in wrapper\, not beside the program */
    const HMODULE m = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); const DWORD error = GetLastError(); SetEnvironmentVariableW(L"RESHADE_BASE_PATH_OVERRIDE", nullptr); CloseHandle(held);
    if (!m) return no(L"Windows did not load DLSS 5. A virus scanner may be in the way.", "Windows did not load wrapper\\ReShade64.dll", error);
    s_on = true; fprintf(stderr, "[wrapper] DLSS 5 is on: wrapper\\ReShade64.dll loaded%s, %llu ms\n", is < 0 ? " (own build: not compared)" : "", GetTickCount64() - t0);
}
#else
void tm_wrapper_load(void) {}
bool tm_wrapper_on(void) { return false; }
const wchar_t* tm_wrapper_why(void) { return L""; }
bool tm_wrapper_offered(void) { return false; }
TmWrapperFile tm_wrapper_file(std::wstring*) { return TM_WRAPPER_MISSING; }
#endif
