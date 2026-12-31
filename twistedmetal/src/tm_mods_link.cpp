/* The page MODS: the game's side of the two files (tm_mods_link.h). The form of both stands in the launcher's ModsHand.cs. */
#define NOMINMAX
#include "tm_mods_link.h"
#include <windows.h>
#include <wincodec.h>
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include "tm_page.h"
extern "C" void ps3_host_quit(const char* why);      /* cellSysutil.c */
void tm_notice(const char* text);                    /* tm_notice.cpp */

namespace {
constexpr size_t MOST = 2u << 20, PICTURE = 8u << 20, KEEP = 20;      /* bytes of now.txt and of a picture; how many of the last presses stay in do.txt */
constexpr ULONGLONG GONE = 4000, FIRST = 2200, STARTS = 12000;                      /* the beat comes once a second; a program that was started needs a moment to say its first word */

std::mutex s_mx; std::condition_variable s_cv; bool s_open, s_watch /* closed, and something is still being loaded */, s_owed, s_draw, s_thread; unsigned s_quit /* the number of "again": the game ends when it was taken */; std::deque<std::pair<unsigned, std::string>> s_last; unsigned s_no;
std::shared_ptr<const TmModsNow> s_now = std::make_shared<TmModsNow>();

std::string dir() { static const std::string d = [] { const std::string m = tm_root() + "mods"; CreateDirectoryA(m.c_str(), nullptr); const std::string h = m + "\\_hand"; CreateDirectoryA(h.c_str(), nullptr); return h + "\\"; }(); return d; }
const std::string& run() { static const std::string r = [] { FILETIME f; GetSystemTimeAsFileTime(&f); char t[40]; snprintf(t, sizeof t, "%08lx%08lx", f.dwLowDateTime ^ GetCurrentProcessId() * 2654435761ul, f.dwHighDateTime); return std::string(t); }(); return r; }

bool write()      /* put beside it and into its place, so that nobody reads half of it */
{
    std::string s = "calypso 1\nrun " + run() + "\non "; { std::lock_guard<std::mutex> lk(s_mx); s += s_open || s_watch || s_quit ? "1\n" : "0\n"; for (auto& l : s_last) if (l.first > s_now->done) s += std::to_string(l.first) + " " + l.second + "\n"; }      /* what was taken does not stand there any more: a launcher that comes anew must not do it once more */
    const std::string to = dir() + "do.txt", by = to + ".new"; const HANDLE h = CreateFileA(by.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0; const bool ok = WriteFile(h, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size(); CloseHandle(h); return ok && MoveFileExA(by.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}
bool read(const std::string& p, size_t most, std::string& s)
{
    const HANDLE h = CreateFileA(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER z = {}; bool ok = GetFileSizeEx(h, &z) && z.QuadPart > 0 && z.QuadPart < (LONGLONG)most; if (ok) { s.resize((size_t)z.QuadPart); DWORD n = 0; ok = ReadFile(h, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size(); } CloseHandle(h); return ok;
}

/* ---- now.txt ---- */

struct Fields {      /* one line, tabs between them */
    const std::string& l; size_t at = 0;
    std::string next() { if (at > l.size()) return ""; size_t e = l.find('\t', at); if (e == l.npos) e = l.size(); std::string s = l.substr(at, e - at); at = e + 1; return s; }
    int64_t num() { return strtoll(next().c_str(), nullptr, 10); }
    int whole() { return (int)std::clamp<int64_t>(num(), 0, 2000000000); }
    std::wstring text() { std::wstring w = tm_wide_text(next().c_str()); for (wchar_t& c : w) if (c < 32 || c == 127) c = L' '; return w; }
};
/* false: it is not for this game, or nothing whole. beat: a number that goes up. */
bool parse(const std::string& s, TmModsNow& o, std::string& beat)
{
    size_t line = 0; bool mine = false;
    for (size_t i = 0; i < s.size(); line++) {
        const size_t e = s.find('\n', i); if (e == s.npos) return false; const std::string l = s.substr(i, e - i); i = e + 1;
        if (!line) { if (l != "calypso 1") return false; continue; }
        const size_t t = l.find_first_of(" \t"); const std::string w = l.substr(0, t), v = t == l.npos ? "" : l.substr(t + 1); Fields f{ v };
        if (w == "run") { if (v != run()) return false; mine = true; }
        else if (w == "beat") beat = v; else if (w == "done") o.done = (unsigned)strtoul(v.c_str(), nullptr, 10);
        else if (w == "view") { char k[16] = {}; int b = 0, m = 0; if (sscanf(v.c_str(), "%15s %d %d", k, &b, &m) == 3) { o.view = k; o.busy = b == 1; o.more = m == 1; } }
        else if (w == "words") o.words = f.text(); else if (w == "say") o.say = v; else if (w == "back") o.back = f.whole();
        else if (w == "job" && o.jobs.size() < 100) { TmModJob j; j.n = f.whole(); j.step = f.next(); j.why = f.next(); j.done = f.num(); j.total = f.num(); j.need = f.num(); j.name = f.text(); j.speed = f.num(); o.jobs.push_back(std::move(j)); }
        else if (w == "gb" && o.rows.size() < 400) {
            TmModRow r; r.n = f.whole(); r.can = f.whole(); r.why = f.next(); r.have = f.whole(); r.likes = f.whole(); r.size = f.num(); r.flashing = f.whole() == 1; r.picture = f.whole() == 1; r.files = f.whole(); r.textures = f.whole(); r.balance = f.whole() == 1;
            r.name = f.text(); r.author = f.text(); r.version = f.text(); r.licence = f.text(); r.same = f.text(); r.text = f.text(); o.rows.push_back(std::move(r)); }
        else if ((w == "prog" && !o.rows.empty()) || (w == "house" && !o.mine.empty())) { TmModProgram p; const int n = f.whole(); p.kind = f.next(); p.made = f.text(); if (w == "prog") p.load = f.num(); p.own = f.whole();
            if (w == "prog") { p.file = f.whole(); p.no = f.whole(); p.hand = f.whole() == 1; } else { p.file = f.whole(); p.first = f.text(); std::wstring l = f.text(); for (size_t q; !l.empty() && p.buttons.size() < 6; l = q == std::wstring::npos ? L"" : l.substr(q + 1)) { q = l.find(L'|'); p.buttons.push_back(l.substr(0, q)); } p.needs = f.whole() == 1; } p.how = f.text(); if (w == "prog" && o.rows.back().n == n) o.rows.back().program = std::move(p); else if (w == "house" && o.mine.back().n == n) o.mine.back().program = std::move(p); }
        else if (w == "way" && !o.rows.empty()) { TmModWay y; const int n = f.whole(); y.file = f.whole(); y.no = f.whole(); y.size = f.num(); y.name = f.text(); y.version = f.text(); y.text = f.text(); if (o.rows.back().n == n && o.rows.back().ways.size() < 12) o.rows.back().ways.push_back(std::move(y)); }
        else if (w == "my" && o.mine.size() < 400) {
            TmModMine m; m.n = f.whole(); m.on = f.whole() == 1; m.up = f.whole() == 1; m.up_size = f.num(); m.ours = f.whole() == 1; m.taken = f.num(); m.gone = f.whole() == 1; m.picture = f.whole() == 1; m.files = f.whole(); m.textures = f.whole(); m.balance = f.whole() == 1;
            m.folder = f.text(); m.name = f.text(); m.author = f.text(); m.version = f.text(); m.licence = f.text(); m.same = f.text(); m.text = f.text(); o.mine.push_back(std::move(m)); }
    }
    o.known = mine && !beat.empty(); return o.known;
}

/* ---- the program that does it when the launcher is closed ---- */

bool start_hand()
{
    const wchar_t* const e = _wgetenv(L"TM_LAUNCHER"); if (!e || !*e || GetFileAttributesW(e) == INVALID_FILE_ATTRIBUTES) return false;
    std::wstring line = L"\"" + std::wstring(e) + L"\" --mods-hand", at(e); at.resize(std::max<size_t>(at.find_last_of(L"\\/") == at.npos ? 0 : at.find_last_of(L"\\/"), 1)); STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
    /* what the game was started with is not for it: a mod's folders, the frame rate */
    const bool ok = CreateProcessW(e, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, nullptr, at.c_str(), &si, &pi); if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    fprintf(stderr, "[mods] the launcher is closed: its hand %s\n", ok ? "is started" : "could not be started"); fflush(stderr); return ok;
}

/* ---- pictures ---- */

struct Kept { int n, w, h; bool whole, asked; std::shared_ptr<const TmModPicture> p; ULONGLONG used, tried; }; std::vector<Kept> s_pics;      /* under s_mx */
/* What a stranger has put on a website goes through Windows' own reader, a JPEG or a PNG of a sane size only. */
std::shared_ptr<const TmModPicture> picture(int n, int w, int h, bool whole)
{
    std::string f; if (!read(dir() + "pic_" + std::to_string(n), PICTURE, f) || f.size() < 32) return nullptr; const uint8_t* const b = (const uint8_t*)f.data(); const bool jpg = b[0] == 0xFF && b[1] == 0xD8, png = !memcmp(b, "\x89PNG\r\n\x1a\n", 8); if (!jpg && !png) return nullptr;
    auto o = std::make_shared<TmModPicture>(); UINT W = 0, H = 0; IWICImagingFactory* k = nullptr; IWICStream* s = nullptr; IWICBitmapDecoder* d = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICBitmapScaler* z = nullptr; IWICFormatConverter* c = nullptr; IWICBitmapClipper* cut = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&k))) && SUCCEEDED(k->CreateDecoder(jpg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, &d)) && SUCCEEDED(k->CreateStream(&s)) &&
        SUCCEEDED(s->InitializeFromMemory((BYTE*)f.data(), (DWORD)f.size())) && SUCCEEDED(d->Initialize(s, WICDecodeMetadataCacheOnDemand)) && SUCCEEDED(d->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&W, &H)) && W && H && W <= 4000 && H <= 4000) {
        WICRect r = { 0, 0, (INT)W, (INT)H }; o->w = w; o->h = h;
        if (whole) { if ((int64_t)W * h > (int64_t)w * H) o->h = std::max(1, (int)((int64_t)w * H / W)); else o->w = std::max(1, (int)((int64_t)h * W / H)); }
        else if ((int64_t)W * h > (int64_t)w * H) { r.Width = std::max(1, (INT)((int64_t)H * w / h)); r.X = ((INT)W - r.Width) / 2; } else { r.Height = std::max(1, (INT)((int64_t)W * h / w)); r.Y = ((INT)H - r.Height) / 2; }
        if (SUCCEEDED(k->CreateBitmapClipper(&cut)) && SUCCEEDED(cut->Initialize(fr, &r)) && SUCCEEDED(k->CreateFormatConverter(&c)) && SUCCEEDED(c->Initialize(cut, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(k->CreateBitmapScaler(&z)) && SUCCEEDED(z->Initialize(c, o->w, o->h, WICBitmapInterpolationModeFant))) { o->px.resize((size_t)o->w * o->h * 4); if (FAILED(z->CopyPixels(nullptr, o->w * 4, (UINT)o->px.size(), o->px.data()))) o->px.clear(); } }
    for (IUnknown* u : { (IUnknown*)z, (IUnknown*)c, (IUnknown*)cut, (IUnknown*)fr, (IUnknown*)d, (IUnknown*)s, (IUnknown*)k }) if (u) u->Release();
    if (o->px.empty()) { fprintf(stderr, "[mods] the picture of %d cannot be shown\n", n); fflush(stderr); return nullptr; } return o;
}
bool pictures(ULONGLONG until)      /* those the page asked for, one after the other; true: one more is there */
{
    bool any = false;
    while (GetTickCount64() < until) {
        Kept k{}; { std::lock_guard<std::mutex> lk(s_mx); const auto i = std::find_if(s_pics.begin(), s_pics.end(), [](const Kept& p) { return p.asked; }); if (i == s_pics.end()) break; i->asked = false; i->tried = GetTickCount64(); k = *i; }
        const auto p = picture(k.n, k.w, k.h, k.whole); std::lock_guard<std::mutex> lk(s_mx);
        for (Kept& q : s_pics) if (q.n == k.n && q.w == k.w && q.h == k.h && q.whole == k.whole) { q.p = p ? p : std::make_shared<TmModPicture>(); any |= p != nullptr; }
    }
    return any;
}

/* ---- the thread ---- */

/* Something was being loaded when the page was closed: a notice when it is there, or why not. true: nothing is being loaded any more. */
bool loaded(const TmModsNow& n)
{
    static std::vector<std::pair<int, std::string>> told; bool busy = false; const auto utf8 = [](const std::wstring& w) { std::string s(w.size() * 3, 0); s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr)); return s; };
    for (const TmModJob& j : n.jobs) {
        if (j.step != "done" && j.step != "failed") { busy = true; std::erase_if(told, [&](auto& t) { return t.first == j.n; }); told.emplace_back(j.n, ""); continue; }
        const auto i = std::find_if(told.begin(), told.end(), [&](auto& t) { return t.first == j.n && t.second.empty(); }); if (i == told.end()) continue; i->second = j.step;
        const auto it = std::find_if(n.mine.begin(), n.mine.end(), [&](const TmModMine& m) { return m.n == j.n && m.program.alone(); }); const bool plays = it != n.mine.end();
        tm_notice((j.step == "done" && plays ? "The mod " + utf8(j.name) + " is installed.\n\nMODS starts it. " + utf8(it->program.how) : j.step == "done" ? "The mod " + utf8(j.name) + " is installed.\n\nIt is there after a restart of the game." : "The mod " + utf8(j.name) + " could not be installed.\n\nThe page MODS says why.").c_str()); }
    return !busy;
}

void work()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); std::string beat, was; ULONGLONG heard = 0, since = 0, started = 0, wrote = 0, drawn = 0; bool on = false, cannot = false; FILETIME seen = {};
    for (;;) {
        bool draw, owed, open, watch; unsigned quit;
        { std::unique_lock<std::mutex> lk(s_mx); s_cv.wait_for(lk, std::chrono::milliseconds(s_open || s_quit ? 40 : 250), [] { return s_draw || s_owed; }); draw = s_draw; owed = s_owed; open = s_open; watch = s_watch; quit = s_quit; s_draw = s_owed = false; }
        const ULONGLONG t = GetTickCount64(); const bool now = open || watch || quit; if (now && !on) { since = t; heard = started = 0; cannot = false; beat.clear(); was.clear(); seen = {}; } on = now;
        if (owed && !write()) { std::lock_guard<std::mutex> lk(s_mx); s_owed = true; Sleep(20); }      /* somebody reads it just now: once more */
        else if (owed) wrote = t;
        if (!on) continue;
        /* what there is */
        WIN32_FILE_ATTRIBUTE_DATA a; std::string s, b; auto o = std::make_shared<TmModsNow>();
        if (GetFileAttributesExA((dir() + "now.txt").c_str(), GetFileExInfoStandard, &a) && CompareFileTime(&a.ftLastWriteTime, &seen) && read(dir() + "now.txt", MOST, s)) {
            seen = a.ftLastWriteTime;
            if (parse(s, *o, b)) {
                if (b != beat) { beat = b; heard = t; } o->side = TmModsNow::HERE;
                const size_t from = s.find("\ndone "); std::string body = s.substr(from == s.npos ? 0 : from); { std::lock_guard<std::mutex> lk(s_mx); s_now = o; } if (body != was) { was = std::move(body); draw = true; }
                if (watch && loaded(*o)) { std::lock_guard<std::mutex> lk(s_mx); s_watch = false; s_owed = true; } } }
        /* nobody there: a moment for an open launcher, then its hand is started, once */
        const bool alone = heard ? t - heard > GONE : t - since > FIRST; int side = -1;
        if (alone) {
            if (!started) { started = t; cannot = !start_hand(); std::lock_guard<std::mutex> lk(s_mx); s_owed = true; }
            side = cannot || t - started > STARTS ? TmModsNow::NOBODY : TmModsNow::WAITS;
            if (t - wrote > 2500) { std::lock_guard<std::mutex> lk(s_mx); s_owed = true; } }      /* one that has just begun tidies up first */
        else if (heard && started && t - heard < 1000) started = 0;
        if (side >= 0) { std::lock_guard<std::mutex> lk(s_mx); if (s_now->side != side) { auto q = std::make_shared<TmModsNow>(*s_now); q->side = decltype(q->side)(side); s_now = q; draw = true; } if (side == TmModsNow::NOBODY && s_watch) { s_watch = false; s_owed = true; } }
        if (quit) {
            const auto n = tm_mods_now(); if (n->side == TmModsNow::HERE && heard && n->done >= quit) { fprintf(stderr, "[mods] the launcher starts what he wants\n"); fflush(stderr); ps3_host_quit("mods"); Sleep(3000); continue; }
            if (n->side == TmModsNow::NOBODY) { { std::lock_guard<std::mutex> lk(s_mx); s_quit = 0; s_owed = true; s_last.clear(); } tm_notice("Calypso's launcher does not answer.\n\nOpen Calypso and look at its page MODS."); draw = true; } }
        if (!open) continue;
        if (pictures(t + 60)) draw = true;
        if (draw) { if (GetTickCount64() - drawn < 12) Sleep(12); tm_page_redraw(); drawn = GetTickCount64(); }
    }
}

/* ---- what this game began with ---- */

const std::vector<std::wstring>& began()
{
    static const std::vector<std::wstring> v = [] { std::vector<std::wstring> l; const wchar_t* const e = _wgetenv(L"TM_MODS"); std::wstring s = e ? e : L"";
        while (!s.empty()) { const size_t q = s.find(L'|'); std::wstring d = s.substr(0, q); s = q == s.npos ? L"" : s.substr(q + 1); while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back(); const size_t c = d.find_last_of(L"\\/"); if (c != d.npos) d = d.substr(c + 1); if (!d.empty()) l.push_back(d); }
        return l; }();
    return v;
}
int64_t born()      /* when this game began, seconds since 1970 */
{
    static const int64_t t = [] { FILETIME c = {}, x, k, u; GetProcessTimes(GetCurrentProcess(), &c, &x, &k, &u); return (int64_t)(((uint64_t)c.dwHighDateTime << 32 | c.dwLowDateTime) / 10000000u) - 11644473600ll; }(); return t;
}
}   // namespace

static void thread_there() { if (!s_thread) { s_thread = true; std::thread(work).detach(); } s_cv.notify_all(); }      /* s_mx held */
void tm_mods_link(bool open)
{
    std::lock_guard<std::mutex> lk(s_mx); if (s_open == open) return; s_open = open; s_owed = true;
    if (open) { if (!s_watch) { auto q = std::make_shared<TmModsNow>(*s_now); q->side = TmModsNow::WAITS; q->busy = true; s_now = q; } s_watch = false; }
    else { s_pics.clear(); s_watch = std::any_of(s_now->jobs.begin(), s_now->jobs.end(), [](const TmModJob& j) { return j.step != "done" && j.step != "failed"; }); if (s_watch) loaded(*s_now); }
    thread_there();
}
std::shared_ptr<const TmModsNow> tm_mods_now(void) { std::lock_guard<std::mutex> lk(s_mx); return s_now; }
static unsigned give(const std::string& what) { s_last.emplace_back(++s_no, what); while (s_last.size() > KEEP) s_last.pop_front(); s_owed = true; fprintf(stderr, "[mods] %u %s\n", s_no, what.compare(0, 4, "find") ? what.c_str() : "find"); fflush(stderr); return s_no; }      /* s_mx held */
unsigned tm_mods_do(const std::string& what) { std::lock_guard<std::mutex> lk(s_mx); const unsigned n = give(what); thread_there(); return n; }
void tm_mods_restart(bool all_off) { std::lock_guard<std::mutex> lk(s_mx); if (s_quit) return; if (all_off) give("alloff"); s_quit = give("again"); thread_there(); }
void tm_mods_play(int n, const std::string& what) { std::lock_guard<std::mutex> lk(s_mx); if (s_quit) return; s_quit = give("play " + std::to_string(n) + (what.empty() ? "" : " " + what)); thread_there(); }
bool tm_mods_restarting(void) { std::lock_guard<std::mutex> lk(s_mx); return s_quit != 0; }
void tm_mods_draw_soon(void) { std::lock_guard<std::mutex> lk(s_mx); s_draw = true; s_cv.notify_all(); }
bool tm_mods_began_with(const std::wstring& folder) { return std::any_of(began().begin(), began().end(), [&](const std::wstring& b) { return !_wcsicmp(b.c_str(), folder.c_str()); }); }
bool tm_mods_newer(const TmModMine& m) { return m.taken > born(); }
bool tm_mods_changed(void)
{
    const auto n = tm_mods_now(); if (!n->known) return false;
    std::vector<const TmModMine*> on; for (const TmModMine& m : n->mine) if (m.on) on.push_back(&m);
    if (on.size() != began().size()) return true; for (size_t i = 0; i < on.size(); i++) if (_wcsicmp(on[i]->folder.c_str(), began()[i].c_str()) || tm_mods_newer(*on[i])) return true; return false;
}
std::shared_ptr<const TmModPicture> tm_mods_picture(int n, int w, int h, bool whole)
{
    static const auto none = std::make_shared<const TmModPicture>(); if (w < 1 || h < 1 || w > 4000 || h > 4000) return none; const ULONGLONG t = GetTickCount64(); std::lock_guard<std::mutex> lk(s_mx);
    for (Kept& k : s_pics) if (k.n == n && k.w == w && k.h == h && k.whole == whole) { k.used = t; if (k.p && k.p->px.empty() && !k.asked && t - k.tried > 5000) k.asked = true; return k.p ? k.p : none; }
    size_t large = 0; for (const Kept& k : s_pics) large += k.whole; while (s_pics.size() > 120 || (whole && large > 8)) { const auto i = std::min_element(s_pics.begin(), s_pics.end(), [&](const Kept& a, const Kept& b) { return (a.whole == whole ? a.used : ~0ull) < (b.whole == whole ? b.used : ~0ull); }); large -= i->whole; s_pics.erase(i); }
    s_pics.push_back({ n, w, h, whole, true, nullptr, t, 0 }); s_cv.notify_all(); return none;
}
