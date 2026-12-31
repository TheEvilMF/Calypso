// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The screens, their rates and our note (tm_screens.h).
 */
#include "tm_screens.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#pragma comment(lib, "user32.lib")

/* TM_TEST_SCREENS=<file>, for tests only: made-up screens, and no real one ever changes its rate. A line for each, the first is the main one:
 * device|id|name|x|y|w|h|rate in Windows|rate now|rates with commas. A change writes the rate into the file and a line into <file>.log. */
static const wchar_t* made_up(void) { static wchar_t p[MAX_PATH]; static int n = -1; if (n < 0) { n = (int)GetEnvironmentVariableW(L"TM_TEST_SCREENS", p, MAX_PATH); if (n >= MAX_PATH) n = 0; } return n ? p : nullptr; }
static size_t slurp(const wchar_t* path, char* b, size_t n)
{
    DWORD got = 0; const HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) { if (!ReadFile(f, b, (DWORD)n - 1, &got, nullptr)) got = 0; CloseHandle(f); }
    b[got] = 0; return got;
}
static bool spill(const wchar_t* path, const char* b, size_t n, bool add)
{
    DWORD put = 0; const HANDLE f = CreateFileW(path, add ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, nullptr, add ? OPEN_ALWAYS : CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    const bool ok = WriteFile(f, b, (DWORD)n, &put, nullptr) && put == n; FlushFileBuffers(f); CloseHandle(f); return ok;
}
static int made_up_field(const char* text, const wchar_t* device, int field, const char** at)      /* a number of a device's line */
{
    char d[64]; int n = 0; for (; device[n] && n < 62; n++) d[n] = (char)device[n]; d[n++] = '|'; d[n] = 0;
    const char* l = text; while (l && strncmp(l, d, (size_t)n)) { l = strchr(l, '\n'); if (l) l++; }
    for (int i = 0; l && i < field; i++) { l = strchr(l, '|'); if (l) l++; }
    if (at) *at = l; return l ? atoi(l) : 0;
}
static bool made_up_change(const wchar_t* device, int hz)
{
    static char b[8192], o[8192]; const wchar_t* p = made_up(); slurp(p, b, sizeof b); const char* at = nullptr;
    const int own = made_up_field(b, device, 7, nullptr), was = made_up_field(b, device, 8, &at); if (!at) return false;
    const char* rest = strchr(at, '|'); if (!rest) return false; if (!hz) hz = own;
    const int n = snprintf(o, sizeof o, "%.*s%d%s", (int)(at - b), b, hz, rest); if (n <= 0 || n >= (int)sizeof o || !spill(p, o, (size_t)n, false)) return false;
    static wchar_t lp[MAX_PATH + 8]; swprintf(lp, MAX_PATH + 8, L"%ls.log", p); SYSTEMTIME t; GetLocalTime(&t);
    const int k = snprintf(o, sizeof o, "%02d:%02d:%02d.%03d pid %lu: %ls %d -> %d\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentProcessId(), device, was, hz); spill(lp, o, (size_t)k, true); return true;
}

int tm_screen_hz(const wchar_t* device, bool in_windows)
{
    if (made_up()) { static char b[8192]; slurp(made_up(), b, sizeof b); return made_up_field(b, device, in_windows ? 7 : 8, nullptr); }
    DEVMODEW m = {}; m.dmSize = sizeof m;
    return EnumDisplaySettingsExW(device, in_windows ? ENUM_REGISTRY_SETTINGS : ENUM_CURRENT_SETTINGS, &m, 0) ? (int)m.dmDisplayFrequency : 0;
}
bool tm_screen_at(const wchar_t* device, int hz) { return std::abs(tm_screen_hz(device, false) - hz) <= 1; }
static bool mode_at(const wchar_t* device, int hz, DEVMODEW& m)      /* what runs now, at another rate */
{
    m = {}; m.dmSize = sizeof m; if (!EnumDisplaySettingsExW(device, ENUM_CURRENT_SETTINGS, &m, 0)) return false;
    m.dmDisplayFrequency = (DWORD)hz; m.dmDisplayFlags = 0; m.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY | DM_DISPLAYFLAGS | DM_DISPLAYORIENTATION; return true;
}
bool tm_screen_can(const wchar_t* device, int hz)
{
    if (made_up()) return tm_screen_hz(device, true) != 0;
    DEVMODEW m; return mode_at(device, hz, m) && ChangeDisplaySettingsExW(device, &m, nullptr, CDS_TEST, nullptr) == DISP_CHANGE_SUCCESSFUL;
}
bool tm_screen_change(const wchar_t* device, int hz)
{
    if (made_up()) return made_up_change(device, hz);
    DEVMODEW m; if (hz && !mode_at(device, hz, m)) return false;
    if (ChangeDisplaySettingsExW(device, hz ? &m : nullptr, nullptr, hz ? CDS_FULLSCREEN : 0, nullptr) != DISP_CHANGE_SUCCESSFUL) return false;
    return !hz || tm_screen_at(device, hz);
}

/* ---- the screens ---- */

static std::string utf8(const wchar_t* w) { char b[256]; const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr); return n > 1 ? std::string(b, (size_t)n - 1) : std::string(); }
static void named(std::vector<TmScreen>& v)      /* two of the same name are told apart by their place */
{
    std::vector<TmScreen*> by_place; for (auto& s : v) by_place.push_back(&s);
    std::sort(by_place.begin(), by_place.end(), [](auto a, auto b) { return a->x != b->x ? a->x < b->x : a->y < b->y; });
    std::vector<std::string> bare; for (auto s : by_place) bare.push_back(s->name);
    for (size_t i = 0; i < bare.size(); i++) if (std::count(bare.begin(), bare.end(), bare[i]) > 1) by_place[i]->name += " (" + std::to_string(std::count(bare.begin(), bare.begin() + i, bare[i]) + 1) + ")";
}
static void tidy(std::vector<int>& r, int now)      /* highest first; 59 beside 60 is the same to the eye, and under 48 nobody plays */
{
    std::sort(r.begin(), r.end(), [](int a, int b) { return a > b; }); r.erase(std::unique(r.begin(), r.end()), r.end()); const std::vector<int> all = r;
    r.erase(std::remove_if(r.begin(), r.end(), [&](int a) { return a != now && (a < 48 || std::find(all.begin(), all.end(), a + 1) != all.end()); }), r.end());
}
std::vector<TmScreen> tm_screens(void)
{
    std::vector<TmScreen> v;
    if (made_up()) {
        static char b[8192]; slurp(made_up(), b, sizeof b);
        for (char* l = strtok(b, "\r\n"); l; l = strtok(nullptr, "\r\n")) {
            std::vector<std::string> f; for (const char* p = l;;) { const char* e = strchr(p, '|'); f.push_back(e ? std::string(p, e) : std::string(p)); if (!e) break; p = e + 1; }
            if (f.size() < 10) continue;
            TmScreen s; s.device.assign(f[0].begin(), f[0].end()); s.id = f[1]; s.name = f[2]; s.x = atoi(f[3].c_str()); s.y = atoi(f[4].c_str()); s.w = atoi(f[5].c_str()); s.h = atoi(f[6].c_str());
            s.windows_hz = atoi(f[7].c_str()); s.hz = atoi(f[8].c_str()); s.primary = v.empty(); for (const char* p = f[9].c_str(); p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : nullptr) s.rates.push_back(atoi(p));
            tidy(s.rates, s.hz); v.push_back(s); }
        named(v); return v; }
    UINT32 np = 0, nm = 0; std::vector<DISPLAYCONFIG_PATH_INFO> paths; std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    for (int i = 0; i < 3; i++) {      /* a screen may come or go between the two questions */
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return v;
        paths.resize(np); modes.resize(nm); const LONG e = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr);
        if (e == ERROR_INSUFFICIENT_BUFFER) continue; if (e) return v; break; }
    for (UINT32 i = 0; i < np && i < paths.size(); i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src = {}; src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; src.header.size = sizeof src; src.header.adapterId = paths[i].sourceInfo.adapterId; src.header.id = paths[i].sourceInfo.id;
        DISPLAYCONFIG_TARGET_DEVICE_NAME dst = {}; dst.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME; dst.header.size = sizeof dst; dst.header.adapterId = paths[i].targetInfo.adapterId; dst.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&src.header) || DisplayConfigGetDeviceInfo(&dst.header)) continue;
        TmScreen s; s.device = src.viewGdiDeviceName; if (std::any_of(v.begin(), v.end(), [&](auto& o) { return o.device == s.device; })) continue;      /* the same picture on two monitors: one screen */
        const std::string path = utf8(dst.monitorDevicePath); const size_t a = path.find('#'), z = path.rfind('#'); s.id = a != std::string::npos && z > a ? path.substr(a + 1, z - a - 1) : path;
        s.name = utf8(dst.monitorFriendlyDeviceName); const auto t = dst.outputTechnology;
        if (s.name.empty()) s.name = t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL || t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED || t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED ? "Built-in screen" : "Screen";
        DEVMODEW m = {}; m.dmSize = sizeof m; if (!EnumDisplaySettingsExW(s.device.c_str(), ENUM_CURRENT_SETTINGS, &m, 0)) continue;
        s.x = m.dmPosition.x; s.y = m.dmPosition.y; s.w = (int)m.dmPelsWidth; s.h = (int)m.dmPelsHeight; s.hz = (int)m.dmDisplayFrequency; s.primary = !s.x && !s.y; const DWORD bits = m.dmBitsPerPel;
        s.windows_hz = tm_screen_hz(s.device.c_str(), true); if (!s.windows_hz) s.windows_hz = s.hz;
        for (DWORD k = 0; m = {}, m.dmSize = sizeof m, EnumDisplaySettingsExW(s.device.c_str(), k, &m, 0); k++)
            if ((int)m.dmPelsWidth == s.w && (int)m.dmPelsHeight == s.h && m.dmBitsPerPel == bits && !(m.dmDisplayFlags & DM_INTERLACED) && m.dmDisplayFrequency > 1) s.rates.push_back((int)m.dmDisplayFrequency);
        tidy(s.rates, s.windows_hz); v.push_back(s); }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.primary && !b.primary; });
    named(v); return v;
}

/* ---- the note ---- */

static const wchar_t* note_folder(void) { static wchar_t p[MAX_PATH]; static DWORD n; if (!n) { n = GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH - 40); if (!n || n >= MAX_PATH - 40) { n = 0; return nullptr; } wcscat(p, L"\\Calypso"); } return p; }
static bool note_path(DWORD pid, wchar_t (&p)[MAX_PATH]) { const wchar_t* f = note_folder(); if (!f) return false; swprintf(p, MAX_PATH, L"%ls\\screen_%lu.txt", f, pid); return true; }
bool tm_note_write(DWORD pid, const wchar_t* device, int hz)
{
    wchar_t p[MAX_PATH]; char b[80]; if (!note_path(pid, p)) return false; CreateDirectoryW(note_folder(), nullptr);
    return spill(p, b, (size_t)snprintf(b, sizeof b, "%ls %d\n", device, hz), false);
}
void tm_note_remove(DWORD pid) { wchar_t p[MAX_PATH]; if (note_path(pid, p)) DeleteFileW(p); }
void tm_note_settle(DWORD pid)
{
    wchar_t p[MAX_PATH], d[64] = {}; char b[80]; int hz = 0; if (!note_path(pid, p) || !slurp(p, b, sizeof b)) return;
    if (const char* s = strchr(b, ' ')) { for (int i = 0; i < 63 && b + i < s; i++) d[i] = (wchar_t)b[i]; hz = atoi(s); }
    if (hz && tm_screen_at(d, hz) && tm_screen_hz(d, false) != tm_screen_hz(d, true)) tm_screen_change(d, 0);      /* another rate runs: somebody else's, not ours to touch */
    DeleteFileW(p);
}
int tm_notes_settle(void)
{
    wchar_t p[MAX_PATH]; const wchar_t* f = note_folder(); if (!f) return 0; swprintf(p, MAX_PATH, L"%ls\\screen_*.txt", f); int n = 0;
    WIN32_FIND_DATAW e; const HANDLE h = FindFirstFileW(p, &e); if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        const DWORD pid = wcstoul(e.cFileName + 7, nullptr, 10); wchar_t name[MAX_PATH] = {}; DWORD k = MAX_PATH; const HANDLE g = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
        const bool alive = g ? WaitForSingleObject(g, 0) == WAIT_TIMEOUT && QueryFullProcessImageNameW(g, 0, name, &k) && wcsrchr(name, L'\\') && !_wcsicmp(wcsrchr(name, L'\\') + 1, L"twistedmetal.exe") : GetLastError() == ERROR_ACCESS_DENIED;      /* its number may be another program's by now */
        if (g) CloseHandle(g); if (!alive) { tm_note_settle(pid); n++; }
    } while (FindNextFileW(h, &e));
    FindClose(h); return n;
}
