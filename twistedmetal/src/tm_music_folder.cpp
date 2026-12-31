// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The player's own songs from a folder (tm_music_folder.h).
 *
 * One thread does everything that can take time: it goes through the folder, opens the songs with Windows' own decoders (Media
 * Foundation's source reader), reads what they are called and fills a ring with eleven seconds of sound. The mixing thread of
 * cellAudio.c takes its blocks from there (blend) and never waits: no lock, no memory, no file. So the songs come out of the same
 * device as the game, are in AUDIO_WAV and silent with PS3_MUTE, and nobody else hears them.
 *
 * The files are strangers' files: what cannot be read is left out, a song that brought the game down is not tried again (music\folder.txt
 * says which one it was), samples are held to their range. Media Foundation is looked up when it is used; Windows N has none.
 *
 * Testing: TM_MUSIC_HOME=<folder>: in place of Windows' own music folder; TM_MUSIC_PICK=<folder>: what the folder window answers, and
 * none is opened; TM_MUSIC_NO_MF=1: a Windows without Media Foundation; TM_MUSIC_LOG=1: more lines.
 */
#define NOMINMAX
#include "tm_music_folder.h"
#include "tm_music_files.h"
#include <windows.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <propkey.h>
#include <knownfolders.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <random>
#include <vector>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
using Microsoft::WRL::ComPtr;

extern "C" void cellAudio_beside(void (*mix)(float* stereo, float* front, unsigned frames));
extern "C" volatile int cellPad_keys_off;         /* cellPad.c: the keyboard is no controller for now */
HWND tm_screen_window(void);                      /* tm_mouse.cpp */
std::string tm_root(void);                        /* tm_page.h, as the next three */
std::string tm_setting(const char* key);
bool tm_setting_set(const char* key, const std::string& val);
std::wstring tm_wide_text(const char* t);

namespace {
constexpr unsigned RATE = 48000, RING = 1u << 19;      /* frames: 11 s. While a level loads, opening a song took 4.5 s once */
constexpr size_t MOST_SONGS = 50000, MOST_PICTURE = 8u << 20;
constexpr float FULL = 0.4f;      /* 100%: a song of today is 8 to 12 dB louder than the title's own music, and the game's sound needs its place too */
constexpr unsigned long long BACK_TO_START = 3000;      /* ms: from here on "back" is the song's own beginning, as in every player */

bool talks() { static const bool on = getenv("TM_MUSIC_LOG") != nullptr; return on; }
template <class... A> void say(const char* f, A... a) { fprintf(stderr, "[music] "); fprintf(stderr, f, a...); fputc('\n', stderr); fflush(stderr); }
std::string utf8(const std::wstring& w) { std::string s; const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr); if (n > 0) { s.resize(n); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); } return s; }
bool same_text(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), TRUE) == CSTR_EQUAL; }

/* ---- the ring, and what the mixing thread does with it ------------------------------------------------------------------------ */

/* Places count frames since the beginning and never go back. s_cut: everything before it is not wanted any more (another song was asked for). */
float* volatile s_ring; std::atomic<unsigned long long> s_put{ 0 }, s_got{ 0 }, s_cut{ 0 };
std::atomic<bool> s_run{ true }, s_off{ true }, s_heard{ false }; std::atomic<float> s_loud{ 1.0f };

void blend(float* out, float* front, unsigned n)      /* the mixing thread, once a block of 5.3 ms */
{
    const float* const ring = s_ring; if (!ring) return;
    static float run, jump = 1, loud = 1, wet = 0, room = 1, was; static bool dry = true;
    const float block = (float)n / RATE; unsigned long long got = s_got.load(std::memory_order_relaxed); const unsigned long long cut = s_cut.load(std::memory_order_acquire);
    if (cut > got && (jump <= 0 || run <= 0)) { got = cut; dry = true; wet = 0; s_got.store(got, std::memory_order_release); }
    const auto go = [](float& v, float to, float by) { v = v < to ? std::min(to, v + by) : std::max(to, v - by); };
    const bool wanted = s_run.load(std::memory_order_relaxed) && !s_off.load(std::memory_order_relaxed);
    if (!wanted && run <= 0) { was = 0; jump = 1; return; }
    go(run, wanted ? 1.0f : 0.0f, block / 0.25f); go(jump, cut > got ? 0.0f : 1.0f, 0.25f); go(loud, s_loud.load(std::memory_order_relaxed), block / 0.5f);
    const unsigned long long there = s_put.load(std::memory_order_acquire) - got; const unsigned take = (unsigned)std::min<unsigned long long>(there, n);
    if (there < 2ull * n) dry = true; else if (dry && there >= RATE / 5) dry = false;      /* it runs out: this block fades, and it begins again when there is something in reserve */
    if (dry && wet <= 0) { was = 0; return; }
    go(wet, dry ? 0.0f : 1.0f, dry ? 1.0f : 0.25f);
    const float to = run * run * jump * loud * wet * FULL; const unsigned at = (unsigned)(got & (RING - 1));
    const auto sample = [&](unsigned i, unsigned ch) { return ring[((size_t)((at + i) & (RING - 1))) * 2 + ch]; };
    /* Where the sum would be more than the device can take the songs make room, and the game stays as it is. */
    float need = 1; for (unsigned i = 0; i < take; i++) { const float g = std::max(was, to); for (unsigned ch = 0; ch < 2; ch++) { const float s = std::fabs(sample(i, ch)) * g, left = 1.0f - std::fabs(out[i * 2 + ch]); if (s > left) need = std::min(need, std::max(left, 0.0f) / s); } }
    need = std::max(need, 0.25f); const float room_to = need < room ? need : std::min(need, room + block / 0.4f), down = room;
    for (unsigned i = 0; i < take; i++) {
        const float t = (float)(i + 1) / n, r = room_to < down ? (i < 48 ? down + (room_to - down) * (i + 1) / 48 : room_to) : down + (room_to - down) * t, g = (was + (to - was) * t) * r;
        for (unsigned ch = 0; ch < 2; ch++) { const float v = sample(i, ch) * g; out[i * 2 + ch] += v; if (front) front[i * 2 + ch] += v; } }
    room = room_to; was = to; s_got.store(got + take, std::memory_order_release); if (take) s_heard.store(true, std::memory_order_relaxed);
}

/* ---- Media Foundation ----------------------------------------------------------------------------------------------------------- */

struct Mf {
    decltype(&::MFStartup) startup = nullptr; decltype(&::MFCreateFile) file = nullptr; decltype(&::MFCreateMediaType) type = nullptr; decltype(&::MFCreateSourceReaderFromByteStream) reader = nullptr; bool ok = false;
    Mf()
    {
        if (getenv("TM_MUSIC_NO_MF")) return;
        const HMODULE a = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), b = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!a || !b) return;
        startup = (decltype(startup))GetProcAddress(a, "MFStartup"); file = (decltype(file))GetProcAddress(a, "MFCreateFile"); type = (decltype(type))GetProcAddress(a, "MFCreateMediaType"); reader = (decltype(reader))GetProcAddress(b, "MFCreateSourceReaderFromByteStream");
        ok = startup && file && type && reader && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE));
    }
};
const Mf& mf() { static const Mf m; return m; }

std::wstring as_long(const std::wstring& p)      /* for paths of any length */
{
    if (p.compare(0, 4, L"\\\\?\\") == 0 || p.compare(0, 4, L"\\\\.\\") == 0) return p;
    return p.compare(0, 2, L"\\\\") == 0 ? L"\\\\?\\UNC\\" + p.substr(2) : L"\\\\?\\" + p;
}
bool whole_path(const std::wstring& p) { return p.size() < 32000 && ((p.size() >= 3 && iswalpha(p[0]) && p[1] == L':' && p[2] == L'\\') || (p.size() > 4 && p[0] == L'\\' && p[1] == L'\\')); }

struct Song { std::wstring title, artist; TmMusicFile picture; };

struct Open {      /* the song that is being read */
    ComPtr<IMFByteStream> bytes; ComPtr<IMFSourceReader> r; std::vector<float> rest; size_t at = 0; int empty = 0; bool ends = false;
    void shut() { r.Reset(); if (bytes) bytes->Close(); bytes.Reset(); rest.clear(); at = 0; empty = 0; ends = false; }

    static std::wstring text(IPropertyStore* s, const PROPERTYKEY& k)
    {
        PROPVARIANT v; PropVariantInit(&v); std::wstring o; const auto add = [&](const wchar_t* w) { if (w && *w && o.size() < 400) { if (!o.empty()) o += L", "; o.append(w, wcsnlen(w, 400)); } };
        if (SUCCEEDED(s->GetValue(k, &v))) { if (v.vt == VT_LPWSTR || v.vt == VT_BSTR) add(v.pwszVal); else if (v.vt == (VT_VECTOR | VT_LPWSTR)) for (ULONG i = 0; i < v.calpwstr.cElems && i < 4; i++) add(v.calpwstr.pElems[i]); }
        PropVariantClear(&v); return o;
    }
    static TmMusicFile picture(IPropertyStore* s)
    {
        PROPVARIANT v; PropVariantInit(&v); TmMusicFile o;
        if (SUCCEEDED(s->GetValue(PKEY_ThumbnailStream, &v)) && v.vt == VT_STREAM && v.pStream) {
            STATSTG st = {}; if (SUCCEEDED(v.pStream->Stat(&st, STATFLAG_NONAME)) && st.cbSize.QuadPart > 0 && st.cbSize.QuadPart <= MOST_PICTURE) {
                std::vector<uint8_t> b((size_t)st.cbSize.QuadPart); ULONG got = 0; LARGE_INTEGER zero = {}; v.pStream->Seek(zero, STREAM_SEEK_SET, nullptr);
                if (SUCCEEDED(v.pStream->Read(b.data(), (ULONG)b.size(), &got)) && got == b.size()) o = std::make_shared<const std::vector<uint8_t>>(std::move(b)); } }
        PropVariantClear(&v); return o;
    }

    static void left_out(const char* what, HRESULT hr, const std::wstring& path) { static int n; if (n < 20 || talks()) say("a song was left out: %s cannot be read (0x%08lX)%s%s", what, (unsigned long)hr, talks() ? (": " + utf8(path)).c_str() : "", ++n == 20 && !talks() ? "; no more lines about others" : ""); }

    bool open(const std::wstring& path, unsigned long long& ms, Song& song)      /* ms: from where; 0 when the song is shorter */
    {
        shut(); const std::wstring p = as_long(path);
        HRESULT hr = mf().file(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, (MF_FILE_FLAGS)(MF_FILEFLAGS_NONE | 0x10 /* others may write to it: MF_FILEFLAGS_ALLOW_WRITE_SHARING */), p.c_str(), &bytes);
        if (FAILED(hr)) hr = mf().file(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, p.c_str(), &bytes);
        ComPtr<IMFMediaType> t, is; const char* what = "the file";
        if (SUCCEEDED(hr)) { what = "its kind"; hr = mf().reader(bytes.Get(), nullptr, &r); }
        constexpr DWORD ALL = (DWORD)MF_SOURCE_READER_ALL_STREAMS, SOUND = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, SOURCE = (DWORD)MF_SOURCE_READER_MEDIASOURCE;
        if (SUCCEEDED(hr)) { what = "its sound"; r->SetStreamSelection(ALL, FALSE); hr = r->SetStreamSelection(SOUND, TRUE); }
        if (SUCCEEDED(hr)) hr = mf().type(&t);
        if (SUCCEEDED(hr)) {      /* the reader brings every song to the mixer's form */
            t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float); t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2); t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, RATE);
            t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32); t->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 8); t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, RATE * 8); hr = r->SetCurrentMediaType(SOUND, nullptr, t.Get()); }
        if (SUCCEEDED(hr) && !right_form()) hr = MF_E_INVALIDMEDIATYPE;
        if (FAILED(hr)) { left_out(what, hr, path); shut(); return false; }
        PROPVARIANT v; PropVariantInit(&v); unsigned long long all = 0; if (SUCCEEDED(r->GetPresentationAttribute(SOURCE, MF_PD_DURATION, &v)) && v.vt == VT_UI8) all = v.uhVal.QuadPart / 10000; PropVariantClear(&v);
        if (ms && ms + 5000 < all) { v.vt = VT_I8; v.hVal.QuadPart = (LONGLONG)ms * 10000; if (FAILED(r->SetCurrentPosition(GUID_NULL, v))) ms = 0; } else ms = 0;
        song = {}; ComPtr<IPropertyStore> s;
        if (SUCCEEDED(r->GetServiceForStream(SOURCE, MF_PROPERTY_HANDLER_SERVICE, IID_PPV_ARGS(&s))) && s) { song.title = text(s.Get(), PKEY_Title); song.artist = text(s.Get(), PKEY_Music_Artist); if (song.artist.empty()) song.artist = text(s.Get(), PKEY_Music_AlbumArtist); song.picture = picture(s.Get()); }
        if (std::all_of(song.title.begin(), song.title.end(), [](wchar_t c) { return iswspace(c); })) { const size_t a = path.rfind(L'\\') + 1, e = path.rfind(L'.'); song.title = path.substr(a, e == path.npos || e <= a ? path.npos : e - a); }
        return true;
    }
    bool right_form()
    {
        ComPtr<IMFMediaType> is; GUID g = {}; return SUCCEEDED(r->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &is)) && SUCCEEDED(is->GetGUID(MF_MT_SUBTYPE, &g)) && g == MFAudioFormat_Float &&
            MFGetAttributeUINT32(is.Get(), MF_MT_AUDIO_NUM_CHANNELS, 0) == 2 && MFGetAttributeUINT32(is.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND, 0) == RATE && MFGetAttributeUINT32(is.Get(), MF_MT_AUDIO_BITS_PER_SAMPLE, 0) == 32;
    }
    bool begin(const std::wstring& path)      /* half a second of it. What has less is no song, and would come again and again if it were alone */
    {
        std::vector<float> all; while (all.size() < RATE) { if (!more()) { left_out("half a second of it", S_OK, path); shut(); return false; } if (all.empty()) all.swap(rest); else all.insert(all.end(), rest.begin(), rest.end()); }
        rest.swap(all); at = 0; return true;
    }
    bool more()      /* the next piece into rest. false: the song is over (or broken from here on) */
    {
        rest.clear(); at = 0; if (!r || ends) return false;
        DWORD flags = 0; ComPtr<IMFSample> s; ComPtr<IMFMediaBuffer> b; const HRESULT hr = r->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &s);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR)) { say("a song broke off (0x%08lX)", (unsigned long)hr); return false; }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) ends = true;
        if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !right_form()) return false;
        BYTE* p = nullptr; DWORD n = 0;
        if (s && SUCCEEDED(s->ConvertToContiguousBuffer(&b)) && SUCCEEDED(b->Lock(&p, nullptr, &n))) {
            if (n <= 64u << 20) { rest.resize(n / 8 * 2); if (n >= 8) memcpy(rest.data(), p, n / 8 * 8); } b->Unlock();
            for (float& f : rest) f = f > -4.0f && f < 4.0f ? f : 0.0f; }      /* a number that is none is not more than -4 either */
        if (!rest.empty()) empty = 0; else if (++empty > 5000) return false;      /* a file that gives nothing, for ever */
        return !ends || !rest.empty();
    }
};

/* ---- the thread -------------------------------------------------------------------------------------------------------------------- */

struct Wish { std::wstring folder; bool shuffle = true, on = false, again = false /* the folder is gone through anew */; int steps = 0, backs = 0; };
struct Mark { unsigned long long at = 0, from_ms = 0; unsigned no = 0, round = 0; size_t place = 0; uint32_t file = 0; std::shared_ptr<const Song> song; };      /* from this place of the ring on it is that song */
std::mutex s_mx; Wish s_wish; std::deque<Mark> s_marks; TmFolderSide s_side = TM_FOLDER_OFF; bool s_runs; HANDLE s_ev;      /* s_mx: this line and the next one */
std::wstring s_root; std::vector<std::wstring> s_files;      /* the folder as it was gone through, and its songs, without the folder's own name */

bool heard(Mark& m)      /* the song at the loudspeaker. s_mx held */
{
    const unsigned long long got = s_got.load(std::memory_order_acquire); while (s_marks.size() > 1 && s_marks[1].at <= got) s_marks.pop_front();
    if (s_marks.empty() || s_marks.front().at > got) return false; m = s_marks.front(); return true;
}
unsigned long long place_ms(const Mark& m) { return m.from_ms + (s_got.load(std::memory_order_acquire) - m.at) * 1000 / RATE; }

/* What stays for the next start: music\folder.txt, "folder", "song", "ms" and, while a song is being opened, "tries". */
struct Kept { std::wstring folder, song, tries; unsigned long long ms = 0; };
std::string kept_file() { return tm_root() + "music\\folder.txt"; }
void keep(const Kept& k)
{
    const std::string to = kept_file(), by = to + ".new", s = "folder " + utf8(k.folder) + "\nsong " + utf8(k.song) + "\nms " + std::to_string(k.ms) + "\n" + (k.tries.empty() ? "" : "tries " + utf8(k.tries) + "\n");
    CreateDirectoryA((tm_root() + "music").c_str(), nullptr); FILE* const f = fopen(by.c_str(), "wb"); if (!f) return; const bool ok = fwrite(s.data(), 1, s.size(), f) == s.size(); if (fclose(f) == 0 && ok) MoveFileExA(by.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}
Kept kept()
{
    Kept k; const TmMusicFile f = tm_music_file(kept_file(), 256 * 1024); if (!f) return k; const std::string s(f->begin(), f->end());
    for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == s.npos) e = s.size(); const std::string l = s.substr(i, e - i); i = e + 1; const size_t b = l.find(' '); if (b == l.npos) continue;
        const std::string w = l.substr(0, b), v = l.substr(b + 1); if (w == "folder") k.folder = tm_wide_text(v.c_str()); else if (w == "song") k.song = tm_wide_text(v.c_str()); else if (w == "tries") k.tries = tm_wide_text(v.c_str()); else if (w == "ms") k.ms = strtoull(v.c_str(), nullptr, 10); }
    return k;
}
bool now_kept(Kept& k)      /* s_mx held */
{
    Mark m; if (!heard(m) || m.file >= s_files.size()) return false; k = { s_root, s_files[m.file], {}, place_ms(m) }; return true;
}

bool a_song(const wchar_t* name)
{
    const wchar_t* const e = wcsrchr(name, L'.'); if (!e || e == name) return false; for (const wchar_t* k : { L".mp3", L".m4a", L".aac", L".wma", L".flac", L".wav" }) if (!_wcsicmp(e, k)) return true; return false;
}
bool folder_there(const std::wstring& f) { const DWORD a = GetFileAttributesW(as_long(f).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
template <class Stop> bool go_through(const std::wstring& root, std::vector<std::wstring>& files, Stop stop)      /* false: something else is wanted meanwhile */
{
    std::vector<std::pair<std::wstring, int>> dirs{ { L"", 0 } }; const std::wstring base = as_long(root) + (root.back() == L'\\' ? L"" : L"\\");
    while (!dirs.empty() && files.size() < MOST_SONGS) {
        if (stop()) return false; const auto d = std::move(dirs.back()); dirs.pop_back(); WIN32_FIND_DATAW f; const HANDLE h = FindFirstFileExW((base + d.first + L"*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {      /* a link to another folder may lead round in a circle; one of OneDrive's is a folder like any other */
                const bool link = (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(f.dwReserved0);
                if (!link && wcscmp(f.cFileName, L".") && wcscmp(f.cFileName, L"..") && _wcsicmp(f.cFileName, L"$RECYCLE.BIN") && d.second < 40 && dirs.size() < 100000) dirs.push_back({ d.first + f.cFileName + L"\\", d.second + 1 }); }
            else if (a_song(f.cFileName) && f.cFileName[0] != L'.' && (f.nFileSizeLow || f.nFileSizeHigh)) files.push_back(d.first + f.cFileName);      /* "._song.mp3" is what a Mac leaves beside a song */
        } while (files.size() < MOST_SONGS && FindNextFileW(h, &f));
        FindClose(h); }
    if (stop()) return false; std::sort(files.begin(), files.end(), [](const std::wstring& a, const std::wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; }); return true;
}

struct Player {      /* the thread's own */
    std::vector<uint32_t> order; std::vector<bool> bad; size_t at = 0; unsigned round = 0, songs = 0, failed = 0, row = 0 /* that failed, one after the other */; bool shuffle = true; std::mt19937 chance{ std::random_device{}() }; Open now; unsigned long long from = 0; std::wstring tried;

    void deal(uint32_t first, bool there)      /* a new order; first (when there): that song is its first one, or with the order of the folder the place it goes on from */
    {
        order.resize(s_files.size()); for (size_t i = 0; i < order.size(); i++) order[i] = (uint32_t)i; at = 0; round++;
        if (!shuffle) { if (there) at = first; return; } std::shuffle(order.begin(), order.end(), chance); if (there) std::swap(order[0], *std::find(order.begin(), order.end(), first));
    }
    void on()      /* the next place; the round is over: another order, which does not begin with the song that was just played */
    {
        if (++at < order.size()) return; const uint32_t last = order.back(); if (!shuffle) { at = 0; round++; return; }
        deal(0, false); if (order.size() > 1 && order[0] == last) std::swap(order[0], order[1 + chance() % (order.size() - 1)]);
    }
    void back() { if (at) at--; else at = order.size() - 1; }
};

void side(TmFolderSide s) { { std::lock_guard<std::mutex> lk(s_mx); if (s_side == s) return; s_side = s; } if (talks()) say("folder: %s", s == TM_FOLDER_READY ? "plays" : s == TM_FOLDER_GONE ? "is not there" : s == TM_FOLDER_EMPTY ? "no songs in it" : s == TM_FOLDER_BROKEN ? "no song that can be played" : s == TM_FOLDER_CANNOT ? "no Media Foundation" : "is gone through"); }

DWORD WINAPI work(void*)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, nullptr);      /* no window of Windows' about an empty drive */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);      /* it hardly does anything, but not too late while the game keeps every core busy */
    Player p; Wish w; unsigned seen = 0; ULONGLONG scan_at = 0, keep_at = 0, open_at = 0; bool scanned = false; unsigned kept_song = 0; DWORD wait = 0;
    const auto other = [&] { std::lock_guard<std::mutex> lk(s_mx); return !s_wish.on || !same_text(s_wish.folder, w.folder); };
    const auto cut = [&] { p.now.shut(); s_cut.store(s_put.load(std::memory_order_relaxed), std::memory_order_release); };
    for (;;) {
        if (wait) WaitForSingleObject(s_ev, wait); wait = 0; const ULONGLONG t = GetTickCount64();
        int steps = 0, backs = 0; Kept k; bool save = false, fresh = false, dealt = false;
        { std::lock_guard<std::mutex> lk(s_mx);
          fresh = !same_text(s_wish.folder, w.folder) || !seen || s_wish.again; s_wish.again = false; dealt = s_wish.shuffle != w.shuffle; seen = 1; w = s_wish; steps = s_wish.steps; backs = s_wish.backs; s_wish.steps = s_wish.backs = 0;
          if (!w.on) { if (now_kept(k)) save = true; s_side = TM_FOLDER_OFF; s_marks.clear(); s_cut.store(s_put.load()); s_runs = false; } }      /* from here on another thread may be the one that fills the ring */
        if (!w.on) { if (save) keep(k); p.now.shut(); CoUninitialize(); return 0; }
        if (!mf().ok) { side(TM_FOLDER_CANNOT); wait = 60000; continue; }
        if (fresh) { cut(); scanned = false; scan_at = open_at = 0; p.row = 0; }

        /* the folder */
        if (!scanned) {
            if (t < scan_at) { wait = (DWORD)(scan_at - t); continue; }
            bool looks; { std::lock_guard<std::mutex> lk(s_mx); looks = s_side != TM_FOLDER_GONE && s_side != TM_FOLDER_EMPTY; } if (fresh || looks) side(TM_FOLDER_LOOKING);
            if (!whole_path(w.folder) || !folder_there(w.folder)) { side(TM_FOLDER_GONE); scan_at = t + 2000; continue; }
            std::vector<std::wstring> files; if (!go_through(w.folder, files, other)) continue;
            say("the folder has %zu songs (%llu ms)", files.size(), GetTickCount64() - t); if (files.empty()) { side(TM_FOLDER_EMPTY); scan_at = GetTickCount64() + 10000; continue; }
            { std::lock_guard<std::mutex> lk(s_mx); s_files = std::move(files); s_root = w.folder; s_marks.clear(); }
            const Kept was = kept(); const bool ours = same_text(was.folder, w.folder); p.bad.assign(s_files.size(), false); p.failed = 0; p.shuffle = w.shuffle; p.from = 0;
            const auto place = [&](const std::wstring& n) { size_t i = 0; if (!n.empty()) for (; i < s_files.size() && !same_text(s_files[i], n); i++) {} else i = s_files.size(); return i; };
            const size_t song = ours ? place(was.song) : s_files.size(), hurt = ours ? place(was.tries) : s_files.size();
            if (hurt < s_files.size()) { p.bad[hurt] = true; p.failed++; say("the song that was being opened when the game ended is left out"); }
            p.deal((uint32_t)song, song < s_files.size() && song != hurt); if (song < s_files.size() && song != hurt) p.from = was.ms;
            scanned = true; }
        else if (dealt) {      /* the song that is read at the moment stays, the others come in the new order */
            p.shuffle = w.shuffle; std::lock_guard<std::mutex> lk(s_mx); p.deal(s_marks.empty() ? 0 : s_marks.back().file, !s_marks.empty());
            for (Mark& m : s_marks) { m.round = p.round; m.place = (size_t)(std::find(p.order.begin(), p.order.end(), m.file) - p.order.begin()); }
            if (!p.now.r && !s_marks.empty()) p.on(); }

        /* another song is wanted */
        if (steps || backs) {
            Mark m; bool is; { std::lock_guard<std::mutex> lk(s_mx); is = heard(m); }
            if (is && m.round == p.round) p.at = m.place; else if (is && backs) { const auto i = std::find(p.order.begin(), p.order.end(), m.file); if (i != p.order.end()) p.at = (size_t)(i - p.order.begin()); } else if (is) p.at = p.order.size() - 1;
            if (backs && is && place_ms(m) > BACK_TO_START) backs--;
            for (; backs > 0; backs--) p.back(); for (; steps > 0; steps--) p.on();
            p.from = 0; cut(); s_run = true; open_at = 0; }

        /* the next song */
        if (!p.now.r) {
            if (t < open_at) { if (s_put.load() - s_got.load() < RATE / 10) side(TM_FOLDER_BROKEN); wait = (DWORD)std::min<ULONGLONG>(open_at - t, 500); continue; }
            for (size_t i = 0; i < p.order.size() && p.bad[p.order[p.at]] && p.failed < p.order.size(); i++) p.on();
            const uint32_t file = p.order[p.at]; const std::wstring name = s_files[file]; auto song = std::make_shared<Song>(); { std::lock_guard<std::mutex> lk(s_mx); if (!now_kept(k)) k = { w.folder, name, {}, p.from }; } k.tries = name; keep(k);
            const ULONGLONG from = GetTickCount64(); const std::wstring path = w.folder + (w.folder.back() == L'\\' ? L"" : L"\\") + name; const bool ok = p.now.open(path, p.from, *song) && p.now.begin(path);
            if (talks() && !ok) say("folder: that took %llu ms", GetTickCount64() - from);
            k.tries.clear(); keep(k); keep_at = t + 20000;
            if (!ok) {
                p.now.shut(); p.from = 0; if (!folder_there(w.folder)) { cut(); side(TM_FOLDER_GONE); scanned = false; scan_at = GetTickCount64() + 2000; continue; }
                if (!p.bad[file]) { p.bad[file] = true; p.failed++; } p.on(); const bool all = p.failed >= p.order.size(); if ((all || ++p.row >= 50) && s_put.load() - s_got.load() < RATE / 2) side(TM_FOLDER_BROKEN);
                if (all) { p.bad.assign(p.order.size(), false); p.failed = 0; open_at = GetTickCount64() + 15000; }      /* all of them: once more in a while */
                continue; }
            p.row = 0;
            { std::lock_guard<std::mutex> lk(s_mx); s_marks.push_back({ s_put.load(), p.from, ++p.songs, p.round, p.at, file, song }); s_side = TM_FOLDER_READY; }
            if (talks()) say("folder: \"%s\" by \"%s\", from %llu ms, opened in %llu ms, picture %zu bytes", utf8(song->title).c_str(), utf8(song->artist).c_str(), p.from, GetTickCount64() - from, song->picture ? song->picture->size() : 0);
            if (p.bad[file]) { p.bad[file] = false; p.failed--; } p.from = 0; }

        /* its sound */
        const unsigned long long put = s_put.load(std::memory_order_relaxed), full = put - s_got.load(std::memory_order_acquire); size_t space = full < RING ? RING - (size_t)full : 0;
        if (space < RATE / 2) wait = 150;
        else {
            const size_t n = std::min(space, (p.now.rest.size() - p.now.at) / 2); const size_t to = (size_t)(put & (RING - 1)), one = std::min(n, RING - to); float* const ring = s_ring; const float* const src = p.now.rest.data() + p.now.at;
            if (n) { memcpy(ring + to * 2, src, one * 8); memcpy(ring, src + one * 2, (n - one) * 8); s_put.store(put + n, std::memory_order_release); p.now.at += n * 2; }
            if (p.now.at >= p.now.rest.size() && !p.now.more()) { p.now.shut(); p.on(); } }

        /* what stays */
        { std::lock_guard<std::mutex> lk(s_mx); Mark m; const bool is = heard(m); static bool ran = true; const bool run = s_run; if (is && (m.no != kept_song || t >= keep_at || (ran && !run))) { save = now_kept(k); kept_song = m.no; keep_at = t + 20000; } ran = run; }
        if (save) keep(k);
    }
}
void wake() { if (s_ev) SetEvent(s_ev); }

/* ---- the setting ---------------------------------------------------------------------------------------------------------------------- */

std::wstring chosen()      /* ownMusicFolder in Calypso.json: a text in quotes, "\\" and "\u00e9" as JSON has them */
{
    const std::string v = tm_setting("ownMusicFolder"); if (v.size() < 2 || v[0] != '"' || v.back() != '"') return {};
    std::wstring o; std::string plain; const auto flush = [&] { o += tm_wide_text(plain.c_str()); plain.clear(); };
    for (size_t i = 1; i + 1 < v.size(); i++) {
        if (v[i] != '\\') { plain += v[i]; continue; } const char c = v[++i];
        if (c == 'u' && i + 5 < v.size()) { flush(); o += (wchar_t)strtoul(v.substr(i + 1, 4).c_str(), nullptr, 16); i += 4; } else plain += c == 'n' || c == 'r' || c == 't' || c == 'b' || c == 'f' ? ' ' : c; }
    flush(); return o;
}
std::wstring variable(const char* n) { wchar_t w[2048]; const DWORD k = GetEnvironmentVariableW(std::wstring(n, n + strlen(n)).c_str(), w, 2048); return k && k < 2048 ? std::wstring(w, k) : std::wstring(); }

struct Choice2 { void (*done)(const std::wstring&); HWND game; };
std::atomic<bool> s_choosing{ false };
DWORD WINAPI choose(void* arg)
{
    const std::unique_ptr<Choice2> a((Choice2*)arg); std::wstring got = variable("TM_MUSIC_PICK");
    if (got.empty()) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE); cellPad_keys_off = 1;      /* what he types there does not steer the game */
        { ComPtr<IFileOpenDialog> d; ComPtr<IShellItem> i; LPWSTR n = nullptr;
          if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) {
              d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR); d->SetTitle(L"The folder with your songs"); const std::wstring is = tm_folder_path(); if (!is.empty() && SUCCEEDED(SHCreateItemFromParsingName(is.c_str(), nullptr, IID_PPV_ARGS(&i)))) d->SetFolder(i.Get());
              i.Reset(); const HRESULT hr = d->Show(a->game); if (SUCCEEDED(hr) && SUCCEEDED(d->GetResult(&i)) && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &n)) && n) { got = n; CoTaskMemFree(n); } else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) say("the folder window did not open (0x%08lX)", (unsigned long)hr); } }
        if (a->game && GetForegroundWindow() != a->game && !IsIconic(a->game)) { DWORD pid = 0; const HWND f = GetForegroundWindow(); if (f) GetWindowThreadProcessId(f, &pid); if (!f || pid == GetCurrentProcessId()) SetForegroundWindow(a->game); }
        CoUninitialize(); Sleep(300); cellPad_keys_off = 0; }      /* the Enter that closed it is up again */
    a->done(got); s_choosing = false; return 0;
}
}   // namespace

bool tm_folder_offered(void) { return !tm_music_by_files(); }
bool tm_folder_can(void) { return mf().ok; }
bool tm_folder_chosen(void) { return !chosen().empty(); }
bool tm_folder_keep(const std::wstring& folder)
{
    std::string o = "\""; for (char c : utf8(folder)) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char)c >= 32) o += c; } return tm_setting_set("ownMusicFolder", o + "\"");
}
std::wstring tm_folder_path(void)
{
    std::wstring w = chosen(); if (!w.empty()) return w; w = variable("TM_MUSIC_HOME"); if (!w.empty()) return w;
    PWSTR p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Music, KF_FLAG_DONT_VERIFY, nullptr, &p)) && p) w = p; CoTaskMemFree(p); return w;
}
void tm_folder_play(const std::wstring& folder, bool shuffle)
{
    std::lock_guard<std::mutex> lk(s_mx); if (!s_ring) { float* const r = (float*)calloc(RING, 8); if (!r) return; s_ring = r; cellAudio_beside(blend); }
    if (!s_ev) s_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); if (!s_wish.on || !same_text(folder, s_wish.folder)) s_run = true;
    s_wish.folder = folder; s_wish.shuffle = shuffle; s_wish.on = true; s_off = false;
    if (!s_runs) { s_side = TM_FOLDER_LOOKING; s_runs = true; if (const HANDLE h = CreateThread(nullptr, 0, work, nullptr, 0, nullptr)) CloseHandle(h); else { s_runs = false; s_wish.on = false; s_side = TM_FOLDER_OFF; } }
    wake();
}
void tm_folder_stop(void) { std::lock_guard<std::mutex> lk(s_mx); s_off = true; s_wish.on = false; wake(); }
void tm_folder_again(void) { std::lock_guard<std::mutex> lk(s_mx); s_wish.again = true; s_run = true; wake(); }
void tm_folder_leave(void) { Kept k; bool is; { std::lock_guard<std::mutex> lk(s_mx); is = s_runs && now_kept(k); } if (is) keep(k); }
TmFolderNow tm_folder_now(void)
{
    std::lock_guard<std::mutex> lk(s_mx); TmFolderNow n; n.side = s_wish.on ? s_side : TM_FOLDER_OFF; Mark m; if (n.side != TM_FOLDER_READY || !heard(m)) return n;
    if (s_run && !s_heard) { n.side = TM_FOLDER_LOOKING; return n; }      /* the title has not opened its sound yet */
    n.plays = s_run; n.song = m.no; n.title = m.song->title; n.artist = m.song->artist; n.picture = m.song->picture; return n;
}
void tm_folder_run(bool on) { s_run = on; wake(); }
void tm_folder_step(TmMusicDo what) { std::lock_guard<std::mutex> lk(s_mx); if (what == TM_MUSIC_NEXT) s_wish.steps = std::min(s_wish.steps + 1, 50); else if (what == TM_MUSIC_BACK) s_wish.backs = std::min(s_wish.backs + 1, 50); wake(); }
void tm_folder_loud(float share) { s_loud = std::clamp(share, 0.0f, 1.0f); }
bool tm_folder_choose(void (*done)(const std::wstring& folder))
{
    if (s_choosing.exchange(true)) return false; auto* const a = new Choice2{ done, tm_screen_window() };
    if (const HANDLE h = CreateThread(nullptr, 0, choose, a, 0, nullptr)) { CloseHandle(h); return true; } delete a; s_choosing = false; return false;
}
