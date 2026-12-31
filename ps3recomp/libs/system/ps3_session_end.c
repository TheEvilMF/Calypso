// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - Windows shuts down, restarts or logs the player off while the game runs
 *
 * Windows asks the windows of a program and ends the program some seconds later. The game's own window can be busy for
 * longer than that (it loads, it makes pipelines), and a save on its way to the disk would be cut short. So a window
 * nobody sees, in a small thread of its own, answers: the game gets the console's "Quit Game" (cellSysutil.c
 * ps3_host_quit), and Windows waits, with the reason on its screen, while a save is being written. It happens at
 * WM_ENDSESSION, not at the question before it: when the player calls the shutdown off, the game goes on.
 */
#include "cellSysutil.h"
#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  include <stdio.h>
#  pragma comment(lib, "user32.lib")

extern int ps3_savedata_busy(void);             /* cellSaveData.c */

/* What Windows shows when a program needs longer than five seconds; only while it is true. */
static void say_why(HWND w)
{
    static int said;
    const int busy = ps3_savedata_busy() != 0;
    if (busy && !said) said = ShutdownBlockReasonCreate(w, L"Your progress is being saved.") != 0;
    else if (!busy && said) { ShutdownBlockReasonDestroy(w); said = 0; }
}

static LRESULT CALLBACK session_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_QUERYENDSESSION:
        printf("[quit] Windows wants to shut down, restart or log off\n");
        say_why(w);
        return TRUE;
    case WM_ENDSESSION:
        if (!wp) { ShutdownBlockReasonDestroy(w); return 0; }       /* called off */
        ps3_host_quit("Windows ends the session");
        for (;;) { say_why(w); Sleep(20); }     /* no answer until the program has ended: with one Windows would end it */
    case WM_CLOSE: return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static DWORD WINAPI session_thread(LPVOID name)
{
    wchar_t title[128];
    if (!MultiByteToWideChar(CP_UTF8, 0, (const char*)name, -1, title, 128)) title[0] = 0;
    WNDCLASSW c = {0};
    c.lpfnWndProc = session_proc; c.hInstance = GetModuleHandleW(NULL); c.lpszClassName = L"ps3_session_end";
    RegisterClassW(&c);
    /* a real top-level window: one for messages only is not asked */
    if (!CreateWindowExW(0, c.lpszClassName, title, WS_OVERLAPPED, 0, 0, 0, 0, NULL, NULL, c.hInstance, NULL)) return 1;
    for (MSG m; GetMessageW(&m, NULL, 0, 0) > 0; ) DispatchMessageW(&m);
    return 0;
}

void ps3_session_end_watch(const char* name)
{
    HANDLE t = CreateThread(NULL, 64 * 1024, session_thread, (LPVOID)name, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (t) CloseHandle(t);
}
#else
void ps3_session_end_watch(const char* name) { (void)name; }
#endif
