// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The screen's rate while the game covers it, and which screen that is (tm_display.h).
 *
 * One thread does all of it: it alone calls ChangeDisplaySettingsExW, which sends messages to our own window and may take a second. It never waits
 * for the pages, the renderer or the game: a screen that shows nothing at the new rate goes back after ten seconds even when all three hang.
 * How a changed rate goes away again, whatever ends the game: tm_display_back (the end, a crash, abort, a full stack); the guard, a process of its own that waits
 * for our end (Task Manager); the launcher, which looks for our note at its start and after every game.
 */
#include "tm_display.h"
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include "tm_page.h"

extern "C" {
int  rsx_live_draw_overlay_shown(void);      /* the number of the program's own picture in the frame shown last; -1 = there will be none */
void rsx_live_draw_screen_changed(void);     /* the frame cap and V-Sync read the rate anew */
}
int  tm_screen_full(void);                   /* tm_mouse.cpp */
void tm_screen_move(HMONITOR m);

namespace {
using Lock = std::lock_guard<std::mutex>;
std::mutex mx;                               /* what the pages, the window and the thread share; never held while a screen changes or a page is drawn */
std::vector<TmScreen> s_screens; bool s_look = true;                      /* ask Windows again */
HWND s_window; HANDLE s_wake;
int s_kept; std::string s_kept_at;                                        /* the rate somebody has said yes to, and where: "<screen> 2560x1440" */
int s_try = -1; ULONGLONG s_try_at;                                       /* a rate to try, and when */
int s_wish;                                                               /* the rate the file asks for at the start, until it is known whether somebody has said yes to it here */
std::string s_screen, s_go; bool s_going, s_numbered; ULONGLONG s_go_at;  /* the chosen screen; one to go to; the start gave a number instead of a name */
volatile LONG s_reports;                                                  /* the game has read the pads this often: a question can be drawn and answered */
struct { bool up, rate, wished; int hz, old, serial, answer; ULONGLONG opened, seen; std::string to, from; std::wstring now, back; } s_ask;
constexpr ULONGLONG ANSWER_MS = 10000, SEE_MS = 20000, SETTLE_MS = 1000;

/* what tm_display_back needs */
wchar_t s_dev[40]; int s_on; volatile LONG s_ours, s_busy, s_end;          /* the screen with a rate of ours, the rate (0 = none); it is there; the thread is changing it now; the program ends */

std::string place(const TmScreen& s) { return s.id + " " + std::to_string(s.w) + "x" + std::to_string(s.h); }
std::string quoted(const std::string& s) { return "\"" + s + "\""; }
std::string bare(const std::string& s) { return s.size() > 1 && s[0] == '"' ? s.substr(1, s.size() - 2) : s; }
std::wstring upper(const std::string& s) { std::wstring w = tm_wide_text(s.c_str()); CharUpperW(&w[0]); return w; }
void say(const char* what, const wchar_t* dev, int hz) { fprintf(stderr, "[display] %s: %ls %d Hz (Windows %d Hz)\n", what, dev, hz, tm_screen_hz(dev, true)); fflush(stderr); }

/* ---- the guard ---- */

std::wstring tool(void)      /* calypso_pc.exe: where the launcher says, beside the game, or in the program's folder */
{
    static std::wstring found; static bool looked; if (looked) return found; looked = true;
    wchar_t b[MAX_PATH] = {}; std::vector<std::wstring> at; if (GetEnvironmentVariableW(L"TM_PC_TOOL", b, MAX_PATH)) at.push_back(b);
    GetModuleFileNameW(nullptr, b, MAX_PATH); if (wchar_t* e = wcsrchr(b, L'\\')) { *e = 0; at.push_back(std::wstring(b) + L"\\calypso_pc.exe"); } at.push_back(tm_wide_text((tm_root() + "calypso_pc.exe").c_str()));
    for (auto& p : at) if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) { found = p; break; }
    return found;
}
bool guarded(void)      /* it is on duty: it has said so */
{
    static bool on; if (on || getenv("TM_TEST_NOGUARD")) return true;
    const std::wstring t = tool(); if (t.empty()) return false;
    std::wstring line = L"\"" + t + L"\" guard " + std::to_wstring(GetCurrentProcessId()); STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(t.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    DWORD code = 1; if (WaitForSingleObject(pi.hProcess, 5000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); if (code) fprintf(stderr, "[display] the guard did not start (%lu)\n", code); return on = !code;
}
/* Every end of the program this side of Task Manager. Set up with the first change: whoever plays at Windows' rate has none of it. */
extern "C" void ps3_at_leave(void (*fn)(void));      /* ps3recomp ps3_stdio.c: what is done at the end */
LPTOP_LEVEL_EXCEPTION_FILTER s_crash; void (*s_abort)(int);
void every_way_out(void)
{
    static bool done; if (done) return; done = true;
    ps3_at_leave(tm_display_back);
    s_crash = SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* e) -> LONG { tm_display_back(); return s_crash ? s_crash(e) : EXCEPTION_CONTINUE_SEARCH; });
    s_abort = signal(SIGABRT, [](int n) { tm_display_back(); if (s_abort && s_abort != SIG_DFL && s_abort != SIG_IGN) s_abort(n); });
    AddVectoredExceptionHandler(1, [](EXCEPTION_POINTERS* e) -> LONG { if (e->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW) tm_display_back(); return EXCEPTION_CONTINUE_SEARCH; });
}

/* ---- the thread ---- */

bool change(const std::wstring& dev, int hz)      /* 0 = back to Windows' rate. false: it stays as it was before any change of ours */
{
    const DWORD pid = GetCurrentProcessId(); bool ok = true;
    if (hz) {
        every_way_out(); wcsncpy(s_dev, dev.c_str(), 39); tm_note_write(pid, s_dev, hz);
        ok = tm_screen_can(s_dev, hz) && guarded(); if (ok && !s_end) { s_on = hz; InterlockedExchange(&s_busy, 1); InterlockedExchange(&s_ours, 1); ok = tm_screen_change(s_dev, hz); InterlockedExchange(&s_busy, 0); say(ok ? "changed" : "the screen did not take it", s_dev, hz); }
        if (s_end) { tm_screen_change(s_dev, 0); return false; } }      /* the program has ended meanwhile */
    if (!hz || !ok) { if (InterlockedExchange(&s_ours, 0) && (!ok || tm_screen_at(s_dev, s_on))) { tm_screen_change(s_dev, 0); if (!hz) say("as in Windows again", s_dev, tm_screen_hz(s_dev, false)); } tm_note_remove(pid); s_on = 0; }      /* not when another program's rate runs there by now */
    { Lock lk(mx); s_look = true; } tm_display_screens(); rsx_live_draw_screen_changed(); return ok;
}
HMONITOR monitor_of(const std::string& id)      /* "" = the main one, also for one that is not there */
{
    std::wstring dev; for (auto& s : tm_display_screens()) if (s.id == id) dev = s.device;
    struct F { const std::wstring& d; HMONITOR m; } f = { dev, nullptr };
    if (!dev.empty()) EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL { MONITORINFOEXW i; i.cbSize = sizeof i; if (GetMonitorInfoW(m, &i) && ((F*)p)->d == i.szDevice) ((F*)p)->m = m; return TRUE; }, (LPARAM)&f);
    return f.m ? f.m : MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
}
void ask(bool rate, const TmScreen& s, int hz, int old, bool wished, const std::string& to, const std::string& from)
{
    Lock lk(mx); s_ask = {}; s_ask.up = true; s_ask.rate = rate; s_ask.wished = wished; s_ask.hz = hz; s_ask.old = old; s_ask.answer = -1; s_ask.opened = GetTickCount64(); s_ask.to = to; s_ask.from = from;
    s_ask.now = rate ? L"YOUR SCREEN NOW RUNS AT " + std::to_wstring(hz) + L" HZ" : L"THE GAME IS NOW ON " + upper(s.name);
    s_ask.back = rate ? L"Without an answer it goes back to " + std::to_wstring(old ? old : s.windows_hz) + L" HZ in " : L"Without an answer it goes back in ";
}
void keep(int hz, const std::string& at) { { Lock lk(mx); s_kept = hz; s_kept_at = hz ? at : ""; } tm_setting_set("refresh", std::to_string(hz)); tm_setting_set("refreshKept", quoted(hz ? at + " " + std::to_string(hz) : "")); }
void keep_screen(const std::string& id) { { Lock lk(mx); s_screen = id; } tm_setting_set("monitorName", quoted(id)); if (!tm_setting("monitor").empty()) tm_setting_set("monitor", "0"); }      /* the number of older files says nothing after a screen was unplugged */
void finish(bool yes)
{
    decltype(s_ask) q; { Lock lk(mx); q = s_ask; s_ask.up = false; }
    fprintf(stderr, "[display] %s\n", yes ? "kept" : q.answer == 0 ? "not kept" : !q.seen ? "the question could not be seen: back" : "no answer: back"); fflush(stderr);
    if (q.rate) { if (yes) keep(q.hz, q.to); else { change(s_dev, q.old); if (q.wished) keep(0, ""); } return; }      /* the file's wish is answered: the next start does not ask again */
    if (!yes) { tm_screen_move(monitor_of(q.from)); return; }
    keep_screen(q.to); if (s_kept) keep(0, "");      /* a rate belongs to the screen it was tried on */
}
void step(void)
{
    decltype(s_ask) q; int hz = -1; bool wished = false; std::string go; bool going = false; const ULONGLONG now = GetTickCount64(); TmScreen here; const bool known = tm_display_here(here), full = known && tm_screen_full() == 1 && !IsIconic(s_window);
    static std::wstring on; if (known && on != here.device) { on = here.device; rsx_live_draw_screen_changed(); }
    { Lock lk(mx); if (s_ask.up && !s_ask.seen && s_ask.serial && rsx_live_draw_overlay_shown() >= s_ask.serial) s_ask.seen = now; q = s_ask;
      if (!q.up && s_try >= 0 && now >= s_try_at) { hz = s_try; s_try = -1; } if (!q.up && s_going && now >= s_go_at) { going = true; go = s_go; s_going = false; } }
    if (q.up) {
        if (q.answer >= 0) finish(q.answer == 1);
        else if ((q.rate && !full) || rsx_live_draw_overlay_shown() < 0 || now - (q.seen ? q.seen : q.opened) >= (q.seen ? ANSWER_MS : SEE_MS)) finish(false);
        return; }
    if (going && known) { const std::string from = here.id; const HMONITOR m = monitor_of(go);
        if (m == MonitorFromWindow(s_window, MONITOR_DEFAULTTONEAREST)) keep_screen(go);      /* it is there already */
        else { if (s_on) change(s_dev, 0); tm_screen_move(m); for (int i = 0; i < 40 && MonitorFromWindow(s_window, MONITOR_DEFAULTTONEAREST) != m; i++) Sleep(25);      /* the window's own thread does it */
            if (tm_display_here(here) && here.id != from) ask(false, here, 0, 0, false, go, from); else { fprintf(stderr, "[display] the window did not go there\n"); fflush(stderr); } }
        return; }
    { Lock lk(mx);
      if (known && s_numbered) { s_numbered = false; s_screen = here.id; }
      if (s_wish && full) { if (s_wish == s_kept && s_kept_at == place(here)) s_wish = 0; else if (s_reports > 120) { hz = s_wish; s_wish = 0; wished = true; } } }      /* chosen in the launcher, or for another screen: asks like one chosen here */
    if (hz >= 0 && full) {
        const int old = s_on;
        if (hz == 0) { if (old) change(s_dev, 0); keep(0, ""); }
        else if (hz == here.hz) { if (hz != here.windows_hz && !old) change(here.device, hz); keep(hz, place(here)); }      /* it runs already: it can be seen */
        else if (change(here.device, hz)) ask(true, here, hz, old, wished, place(here), "");
        else if (old) change(here.device, old);
        return; }
    static int others; int want; { Lock lk(mx); want = full && s_kept && s_kept_at == place(here) ? s_kept : 0; }
    if (s_on && (!want || here.device != s_dev)) change(s_dev, 0);
    if (want && s_on != want && others < 2) { if (!change(here.device, want)) others = 2; }
    else if (s_on && !tm_screen_at(s_dev, s_on)) {      /* another program has changed it: ours once more, then it is theirs */
        fprintf(stderr, "[display] something else has changed the screen's rate\n"); fflush(stderr);
        if (++others < 2) change(here.device, want); else { InterlockedExchange(&s_ours, 0); tm_note_remove(GetCurrentProcessId()); s_on = 0; } }
}
DWORD WINAPI run(void*)
{
    for (;;) {
        bool soon, wish; { Lock lk(mx); soon = s_ask.up || s_try >= 0 || s_going; wish = s_wish != 0; }
        WaitForSingleObject(s_wake, soon ? 50 : wish ? 250 : INFINITE); if (s_end) return 0; step(); }
}
void wake(void)
{
    static std::once_flag once; std::call_once(once, [] {
        const char* r = getenv("PS3_REFRESH"), *k = getenv("PS3_REFRESH_KEPT"), *m = getenv("PS3_MONITOR"); const int hz = r ? atoi(r) : 0; const std::string kept = k ? k : ""; const size_t e = kept.rfind(' ');
        if (m && strchr(m, '#')) s_screen = m; else s_numbered = m && atoi(m) > 0;
        s_wish = std::max(0, hz);
        if (hz > 0 && e != std::string::npos && atoi(kept.c_str() + e) == hz) { s_kept = hz; s_kept_at = kept.substr(0, e); }
        s_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); if (const HANDLE t = CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) { SetThreadPriority(t, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(t); } });
    SetEvent(s_wake);
}
/* TM_TEST_END=crash|abort|stack|hang, for tests only: what happens to the game three seconds after its screen has got a rate of ours. */
int deep(volatile char* p) { volatile char b[4096]; b[0] = p[0]; return deep(b) + b[0]; }
void test_end(void)
{
    static const char* e = getenv("TM_TEST_END"); static ULONGLONG at; if (!e) return;
    if (!s_ours) at = 0; else if (!at) at = GetTickCount64(); else if (GetTickCount64() - at > 3000) {
        fprintf(stderr, "[display] test: %s\n", e); fflush(stderr); if (*e == 'c') *(volatile int*)0 = 0; if (*e == 'a') abort(); if (*e == 's') { char c = 0; deep(&c); } Sleep(INFINITE); }
}
}   // namespace

std::vector<TmScreen> tm_display_screens(void)
{
    { Lock lk(mx); if (!s_look) return s_screens; s_look = false; }
    std::vector<TmScreen> v = tm_screens(); Lock lk(mx); s_screens = v; return v;
}
bool tm_display_here(TmScreen& s)
{
    MONITORINFOEXW i; i.cbSize = sizeof i; if (!s_window || !IsWindow(s_window) || !GetMonitorInfoW(MonitorFromWindow(s_window, MONITOR_DEFAULTTONEAREST), &i)) return false;
    for (auto& o : tm_display_screens()) if (o.device == i.szDevice) { s = o; return true; }
    return false;
}
int tm_display_rate(void)
{
    TmScreen s; const bool here = tm_display_here(s); Lock lk(mx);
    return s_try >= 0 ? s_try : s_ask.up && s_ask.rate ? s_ask.hz : s_wish ? s_wish : here && s_kept_at == place(s) ? s_kept : 0;
}
void tm_display_want(int hz) { { Lock lk(mx); s_try = hz; s_try_at = GetTickCount64() + SETTLE_MS; s_wish = 0; } wake(); }
std::string tm_display_rate_off(void)
{
    TmScreen s; if (tm_screen_full() == 0) return "Only in full screen.";
    if (tm_display_here(s) && s.rates.size() < 2) return "Your screen has only this rate.";
    return !getenv("TM_TEST_NOGUARD") && tool().empty() ? "A file of Calypso is missing: calypso_pc.exe." : "";      /* nobody would put the screen right after a crash */
}
std::string tm_display_screen(void) { Lock lk(mx); return s_going ? s_go : s_ask.up && !s_ask.rate ? s_ask.to : s_screen; }
void tm_display_go(const std::string& id) { { Lock lk(mx); s_going = true; s_go = id; s_go_at = GetTickCount64() + SETTLE_MS; } wake(); }

void tm_display_pulled(int w, int h) { tm_setting_set("windowSize", quoted(std::to_string(w) + "x" + std::to_string(h))); tm_page_redraw(); }

bool tm_display_asks(int& seconds, float& left, std::wstring& now_line, std::wstring& back_line)
{
    InterlockedIncrement(&s_reports); test_end();
    Lock lk(mx); if (!s_ask.up) return false;
    const ULONGLONG gone = s_ask.seen ? std::min(ANSWER_MS, GetTickCount64() - s_ask.seen) : 0; left = 1 - gone / (float)ANSWER_MS; seconds = (int)((ANSWER_MS - gone + 999) / 1000); now_line = s_ask.now; back_line = s_ask.back; return true;
}
void tm_display_shown(int overlay) { Lock lk(mx); if (!s_ask.serial) s_ask.serial = overlay; }
void tm_display_answer(bool yes) { { Lock lk(mx); if (!s_ask.up || s_ask.answer >= 0) return; s_ask.answer = yes; } SetEvent(s_wake); }

void tm_display_msg(HWND w, UINT msg, WPARAM)
{
    if (msg == WM_DISPLAYCHANGE) { { Lock lk(mx); s_look = true; } rsx_live_draw_screen_changed(); }
    if (s_window != w || msg == WM_DISPLAYCHANGE || msg == WM_WINDOWPOSCHANGED || msg == WM_SIZE || msg == WM_DESTROY) { s_window = w; wake(); }
}
void tm_display_back(void)
{
    InterlockedExchange(&s_end, 1);
    if (InterlockedExchange(&s_ours, 0)) { if (s_busy || tm_screen_at(s_dev, s_on)) tm_screen_change(s_dev, 0); if (!s_busy) tm_note_remove(GetCurrentProcessId()); }      /* busy: our thread may still have its way; the note stays, and the guard looks after us */
}
