// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See tm_files_sums.h. The table of the game's data, and which files belong to it: tools/file_table.py. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include "tm_files_sums.h"
#include "ps3emu/ps3_write_safely.h"
#pragma comment(lib, "bcrypt.lib")

namespace {
struct Sha {
    BCRYPT_HASH_HANDLE h = nullptr; bool ok = BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, nullptr, 0, nullptr, 0, 0) >= 0;
    void add(const void* d, size_t n) { ok = ok && BCryptHashData(h, (PUCHAR)d, (ULONG)n, 0) >= 0; }
    bool end(uint8_t sum[32]) { return ok && BCryptFinishHash(h, sum, 32, 0) >= 0; }
    ~Sha() { if (h) BCryptDestroyHash(h); }
};
struct Handle { HANDLE h; ~Handle() { if (*this) CloseHandle(h); } explicit operator bool() const { return h != INVALID_HANDLE_VALUE; } };
Handle opened(const std::wstring& p, DWORD access, DWORD more = 0) { return { CreateFileW(p.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, more, nullptr) }; }
bool gone(DWORD e) { return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND; }
std::string narrow(const std::wstring& w) { const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s((size_t)std::max(n, 0), 0); if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }
std::wstring wide(const std::string& s) { const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w((size_t)std::max(n, 0), 0); if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
std::wstring slashes(std::wstring w) { std::replace(w.begin(), w.end(), L'/', L'\\'); return w; }
constexpr uint32_t PIECE = 1u << 20;
bool sum_of(HANDLE h, TmSums::Breath breath, uint8_t sum[32])
{
    const auto b = std::make_unique<uint8_t[]>(PIECE); Sha s; DWORD got = 0;
    do { if (breath) breath(); if (!ReadFile(h, b.get(), PIECE, &got, nullptr)) return false; s.add(b.get(), got); } while (got);
    return s.end(sum);
}
/* A small file, whole. */
uint8_t whole(const std::wstring& p, std::string& s, uint64_t most)
{
    const Handle f = opened(p, GENERIC_READ); if (!f) return gone(GetLastError()) ? TM_FILE_NONE : TM_FILE_HELD;
    LARGE_INTEGER n; DWORD got = 0; if (!GetFileSizeEx(f.h, &n)) return TM_FILE_HELD; if ((uint64_t)n.QuadPart > most) return TM_FILE_CHANGED;
    s.resize((size_t)n.QuadPart); return ReadFile(f.h, s.data(), (DWORD)s.size(), &got, nullptr) && got == s.size() ? TM_FILE_SUM : TM_FILE_HELD;
}
}

bool tm_sha256(const void* d, size_t n, uint8_t sum[32]) { Sha s; s.add(d, n); return s.end(sum); }

/* ---- what is kept: size, written, changed, volume and number of the file, its sum, its name; a line each ---- */
bool TmSums::look(void* h, Seen& s)
{
    LARGE_INTEGER n; FILE_BASIC_INFO b; FILE_ID_INFO i; if (!GetFileSizeEx(h, &n) || !GetFileInformationByHandleEx(h, FileBasicInfo, &b, sizeof b)) return false;
    s = { (uint64_t)n.QuadPart, (uint64_t)b.LastWriteTime.QuadPart, (uint64_t)b.ChangeTime.QuadPart, {} };
    if (GetFileInformationByHandleEx(h, FileIdInfo, &i, sizeof i)) { s.id[0] = i.VolumeSerialNumber; memcpy(s.id + 1, &i.FileId, 16); }      /* Wine may not know it: then without */
    return true;
}
static const char SUMS[] = "CALYPSO SUMS 1\n";
void TmSums::open(const std::wstring& file)
{
    at = file; std::string s; if (whole(file, s, 4 << 20) != TM_FILE_SUM || s.compare(0, sizeof SUMS - 1, SUMS)) return;
    std::map<std::string, Line> n; size_t p = sizeof SUMS - 1, lines = 0;
    for (size_t e; (e = s.find('\n', p)) != s.npos; p = e + 1) {
        const std::string t = s.substr(p, e - p); if (!t.compare(0, 4, "END ")) { if (t == "END " + std::to_string(lines)) l.swap(n); return; }
        Line x; unsigned long long v[6]; int key = 0; if (sscanf(t.c_str(), "%llx %llx %llx %llx %llx %llx %n", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &key) != 6 || t.size() < (size_t)key + 66 || t[(size_t)key + 64] != ' ') return;
        for (int i = 0; i < 32; i++) { unsigned b; if (sscanf(t.c_str() + key + 2 * i, "%2x", &b) != 1) return; x.sum[i] = (uint8_t)b; }
        x.seen = { v[0], v[1], v[2], { v[3], v[4], v[5] } }; n[t.substr((size_t)key + 65)] = x; lines++; }
}
void TmSums::keep()
{
    if (!dirty) return; std::string s = SUMS; char b[128];
    for (const auto& [key, x] : l) {
        s.append(b, (size_t)snprintf(b, sizeof b, "%llx %llx %llx %llx %llx %llx ", (unsigned long long)x.seen.size, (unsigned long long)x.seen.written, (unsigned long long)x.seen.changed, (unsigned long long)x.seen.id[0], (unsigned long long)x.seen.id[1], (unsigned long long)x.seen.id[2]));
        for (const uint8_t c : x.sum) s.append(b, (size_t)snprintf(b, sizeof b, "%02x", c)); s += ' '; s += key; s += '\n'; }
    s += "END " + std::to_string(l.size()) + "\n"; CreateDirectoryW(at.substr(0, at.find_last_of(L'\\')).c_str(), nullptr);
    write_file_safely_to(narrow(at).c_str(), s.data(), s.size(), nullptr); dirty = false;      /* not kept: measured again the next time */
}
TmSums::Got TmSums::of(const std::wstring& path, const std::string& key, uint8_t sum[32])
{
    Seen now, after;
    {   const Handle f = opened(path, FILE_READ_ATTRIBUTES); if (!f) return gone(GetLastError()) ? GONE : HELD; if (!look(f.h, now)) return HELD; }
    if (const auto it = l.find(key); it != l.end() && it->second.seen == now) { memcpy(sum, it->second.sum, 32); return DONE; }
    const Handle f = opened(path, GENERIC_READ, FILE_FLAG_SEQUENTIAL_SCAN); if (!f) return gone(GetLastError()) ? GONE : HELD;
    if (!look(f.h, now) || !sum_of(f.h, breath, sum) || !look(f.h, after)) return HELD; read++;
    if (now == after) { Line& x = l[key]; x.seen = now; memcpy(x.sum, sum, 32); dirty = true; }      /* else somebody wrote into it meanwhile */
    return DONE;
}

/* ---- the kinds ---- */
uint8_t tm_sum_file(const std::wstring& path, uint8_t sum[32])
{
    const Handle f = opened(path, GENERIC_READ, FILE_FLAG_SEQUENTIAL_SCAN); return f && sum_of(f.h, nullptr, sum) ? TM_FILE_SUM : TM_FILE_HELD;
}
uint8_t tm_sum_program(const std::wstring& path, uint8_t sum[32])
{
    std::string d; if (const uint8_t s = whole(path, d, 256u << 20); s != TM_FILE_SUM) return s == TM_FILE_NONE ? TM_FILE_HELD : s;
    const auto be = [&](size_t at, int n) { uint64_t v = 0; while (n--) v = v << 8 | (uint8_t)d[at++]; return v; };
    if (d.size() < 0x40) return TM_FILE_CHANGED;
    const uint64_t at = be(0x20, 8), size = be(0x36, 2), n = be(0x38, 2); Sha s; s.add(d.data(), 0x40); if (size < 56 || at > d.size() || n * size > d.size() - at) return TM_FILE_CHANGED;
    for (uint64_t i = 0; i < n; i++) { const size_t ph = (size_t)(at + i * size); const uint64_t off = be(ph + 8, 8), len = be(ph + 32, 8); if (off > d.size() || len > d.size() - off) return TM_FILE_CHANGED; s.add(&d[ph], 56); s.add(d.data() + off, (size_t)len); }
    return s.end(sum) ? TM_FILE_SUM : TM_FILE_HELD;
}
uint8_t tm_sum_cars(TmSums& s, const std::wstring& folder, uint32_t set, uint8_t sum[32], int* files)
{
    *files = 0; if (folder.empty()) return TM_FILE_NONE; std::string t; if (const uint8_t r = whole(folder + L"\\newcars.stamp", t, 1 << 20); r != TM_FILE_SUM) return r == TM_FILE_HELD ? r : TM_FILE_NONE;
    int form = 0, lines = 0, end = -1; unsigned of = 0; const char* p = t.c_str(); if (sscanf(p, "CALYPSO NEW CARS %d %X", &form, &of) != 2 || form != 1 || of != set) return TM_FILE_NONE;      /* as tm_newcars.cpp: then the cars are in no menu */
    std::vector<std::string> l; char car[16], path[96]; unsigned a, b, c;
    while ((p = strchr(p, '\n')) && *++p && sscanf(p, "END %d", &end) != 1) { if (sscanf(p, "%15s %u %u %u %95s", car, &a, &b, &c, path) != 5 || strstr(path, "..") || strchr(path, ':')) return TM_FILE_NONE; l.push_back(std::string(car) + '/' + path); lines++; }
    if (end != lines) return TM_FILE_NONE;
    Sha h; bool held = false, lost = false; for (const auto& f : l) { uint8_t x[32]; const auto g = s.of(slashes(folder + L'\\' + wide(f)), "newcars/" + f, x); held = held || g == TmSums::HELD; lost = lost || g == TmSums::GONE; if (g == TmSums::DONE) { h.add(x, 32); ++*files; } }
    return lost ? TM_FILE_CHANGED : held || !h.end(sum) ? TM_FILE_HELD : TM_FILE_SUM;
}

/* tools/file_table.py, wanted(). Without regard to capitals: the game would open CARS/X.PSARC as well. */
static bool wanted(std::string p)
{
    for (char& c : p) if (c >= 'A' && c <= 'Z') c |= 32;
    const std::string top = p.substr(0, p.find('/')); const auto in = [&](const char* set) { return (" " + std::string(set) + " ").find(" " + top + " ") != std::string::npos; }; const auto ends = [&](const char* e) { return p.size() > strlen(e) && !p.compare(p.size() - strlen(e), strlen(e), e); };
    return in("pts tea") || (in("cars rcars mplevels chars globals ui") && ends(".psarc")) || (in("levels mplevels ui") && ends(".ltn")) || p == "globals/texshare.stt";
}
/* The names below <usr>\<at>, with /, those of `wanted`. false: a folder cannot be looked into now. */
static bool names(const std::wstring& usr, const std::wstring& at, std::vector<std::string>& out, int deep = 0)
{
    WIN32_FIND_DATAW d; const HANDLE h = FindFirstFileExW((usr + L'\\' + slashes(at) + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, 0); if (h == INVALID_HANDLE_VALUE) return gone(GetLastError()); bool ok = deep < 16;
    do { const std::wstring n = d.cFileName; if (n == L"." || n == L".." || !ok) continue; const std::wstring p = at + L'/' + n;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = names(usr, p, out, deep + 1); else if (std::string s = narrow(p); wanted(s)) out.push_back(std::move(s)); } while (FindNextFileW(h, &d));
    ok = ok && GetLastError() == ERROR_NO_MORE_FILES; FindClose(h); return ok;
}
static uint64_t number(const std::string& path) { uint8_t s[32] = {}; tm_sha256(path.data(), path.size(), s); uint64_t v; memcpy(&v, s, 8); return v; }
uint8_t tm_sum_data(TmSums& s, const std::wstring& root, const std::wstring& odd_list, uint8_t sum[32], int* files, std::vector<std::string>* changed)
{
    constexpr unsigned ALL = TM_FILES_DISC + TM_FILES_UPDATE; std::vector<uint8_t> have(16 * ALL); std::vector<bool> there(ALL); bool held = false, other = false /* a file too many or one that is gone */, differs = false, only_odd = true; changed->clear(); *files = 0;
    std::set<std::string> odd; { std::string t; if (whole(odd_list, t, 1 << 20) == TM_FILE_SUM) for (size_t p = 0; p < t.size();) { const size_t e = std::min(t.find('\n', p), t.size()); std::string n = t.substr(p, e - p); if (!n.empty() && n.back() == '\r') n.pop_back(); if (!n.empty()) odd.insert(n); p = e + 1; } }
    for (int half = 0; half < 2; half++) {
        const std::wstring usr = root + (half ? L"\\game\\BCUS98106\\USRDIR" : L"\\PS3_GAME\\USRDIR"); const std::string before = half ? "USRDIR/" : "PS3_GAME/USRDIR/", below = half ? "game/BCUS98106/" : ""; std::vector<std::string> l;
        for (const wchar_t* top : { L"cars", L"rcars", L"mplevels", L"chars", L"globals", L"ui", L"pts", L"tea", L"levels" }) held = !names(usr, top, l) || held;
        const TmFileRow *lo = TM_FILES_TABLE + (half ? TM_FILES_DISC : 0), *hi = half ? TM_FILES_TABLE + ALL : TM_FILES_TABLE + TM_FILES_DISC;
        for (const std::string& n : l) {
            const uint64_t no = number(before + n); const TmFileRow* r = std::lower_bound(lo, hi, no, [](const TmFileRow& x, uint64_t v) { return x.name < v; });
            if (r == hi || r->name != no) { if (half) { other = true; changed->push_back(below + before + n); } continue; }      /* the game looks into the update's folder first: a file laid there wins. On the disc's side nobody asks for one it does not know */
            uint8_t x[32]; const auto g = s.of(slashes(usr + L'\\' + wide(n)), before + n, x); if (g != TmSums::DONE) { held = held || g == TmSums::HELD; if (g == TmSums::HELD) there[r - TM_FILES_TABLE] = true; continue; }
            const size_t k = (size_t)(r - TM_FILES_TABLE); there[k] = true; memcpy(&have[16 * k], x, 16); ++*files;
            if (memcmp(x, r->sum, 16)) { differs = true; changed->push_back(below + before + n); only_odd = only_odd && !half && odd.count(before + n); } } }
    if (!held) for (unsigned k = 0; k < ALL; k++) if (!there[k]) { other = true; if (changed->size() < 50) { char b[40]; snprintf(b, sizeof b, "missing %016llx", (unsigned long long)TM_FILES_TABLE[k].name); changed->push_back(b); } }
    if (other) return TM_FILE_CHANGED;
    if (held || !tm_sha256(have.data(), have.size(), sum)) return TM_FILE_HELD;
    return differs && only_odd ? TM_FILE_ODD : TM_FILE_SUM;
}
#endif
