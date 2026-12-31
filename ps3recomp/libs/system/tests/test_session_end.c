// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Windows: clang-cl /I include libs/system/tests/test_session_end.c libs/system/ps3_session_end.c libs/system/cellSysutil.c
 *
 * ps3_session_end.c: Windows ends the session while the game runs. The test starts itself once more as "the game" (a window,
 * the watcher, a save that takes a while) and lets Windows' own Restart Manager end that one program: it sends the
 * messages of a shutdown, WM_QUERYENDSESSION and WM_ENDSESSION, with the same rules for a program that takes long. */
#include "../cellSysutil.h"
#include <windows.h>
#include <restartmanager.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma comment(lib, "rstrtmgr.lib")
#pragma comment(lib, "user32.lib")

uint8_t* vm_base; uint32_t ppu_vm_size;                 /* what cellSysutil.c wants from the runtime */
void np_psnr_pump(void) {}
void cellMsgDialog_tick(void) {}
void ps3_np_eula_tick(void) {}
static volatile int s_busy;
int ps3_savedata_busy(void) { return s_busy; }
static char s_file[MAX_PATH];
static int s_save_ms;

static DWORD WINAPI save_thread(LPVOID p)
{
    (void)p;
    s_busy = 1; Sleep((DWORD)s_save_ms);
    FILE* f = fopen(s_file, "wb"); if (f) { fputs("whole", f); fclose(f); }
    s_busy = 0;
    return 0;
}
static void at_end(void) { FILE* f = fopen(s_file, "ab"); if (f) { fputs(" end", f); fclose(f); } }

static int the_game(int save_ms, const char* file, const char* ready)
{
    s_save_ms = save_ms; strcpy(s_file, file); setvbuf(stdout, NULL, _IONBF, 0);
    WNDCLASSW c = {0}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(NULL); c.lpszClassName = L"test_game";
    RegisterClassW(&c);
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"test_game", L"test game", WS_POPUP, -4000, -4000, 50, 50, NULL, NULL, c.hInstance, NULL);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    atexit(at_end);
    ps3_session_end_watch("Twisted Metal");
    for (int i = 0; i < 100 && !FindWindowExW(NULL, NULL, L"ps3_session_end", NULL); i++) Sleep(10);
    if (save_ms) { CreateThread(NULL, 0, save_thread, NULL, 0, NULL); while (!s_busy) Sleep(1); }
    HANDLE e = OpenEventA(EVENT_MODIFY_STATE, FALSE, ready); SetEvent(e);
    for (MSG m; GetMessageW(&m, NULL, 0, 0) > 0; ) DispatchMessageW(&m);
    return 5;                                   /* never: the watcher ends the program */
}

static int s_bad;
static void check(int ok, const char* what) { printf("[%s] %s\n", ok ? "PASS" : "FAIL", what); if (!ok) s_bad++; }

static PROCESS_INFORMATION start_game(int save_ms, const char* file)
{
    char exe[MAX_PATH], cmd[1200], ev[64];
    static int n;
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    snprintf(ev, sizeof ev, "Local\\test_session_end_%lu_%d", GetCurrentProcessId(), n++);
    HANDLE e = CreateEventA(NULL, TRUE, FALSE, ev);
    snprintf(cmd, sizeof cmd, "\"%s\" game %d \"%s\" %s", exe, save_ms, file, ev);
    DeleteFileA(file);
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi = {0};
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { printf("start: error %lu\n", GetLastError()); exit(1); }
    if (WaitForSingleObject(e, 10000) != WAIT_OBJECT_0) { puts("[FAIL] the game does not start"); TerminateProcess(pi.hProcess, 9); exit(1); }
    CloseHandle(e);
    return pi;
}
static HWND window_of(DWORD pid)
{
    for (HWND w = NULL; (w = FindWindowExW(NULL, w, L"ps3_session_end", NULL)) != NULL; ) { DWORD p; GetWindowThreadProcessId(w, &p); if (p == pid) return w; }
    return NULL;
}
static void end_game(int save_ms, const char* file)
{
    char t[300], got[32] = {0};
    PROCESS_INFORMATION pi = start_game(save_ms, file);
    DWORD s; WCHAR key[CCH_RM_SESSION_KEY + 1] = {0};
    RM_UNIQUE_PROCESS up = { pi.dwProcessId, {0} }; FILETIME a, b, c;
    GetProcessTimes(pi.hProcess, &up.ProcessStartTime, &a, &b, &c);
    if (RmStartSession(&s, 0, key) != ERROR_SUCCESS || RmRegisterResources(s, 0, NULL, 1, &up, 0, NULL) != ERROR_SUCCESS) { puts("[FAIL] Restart Manager"); exit(1); }
    const ULONGLONG t0 = GetTickCount64();
    const DWORD r = RmShutdown(s, 0, NULL);     /* 0: nobody is killed */
    const int ms = (int)(GetTickCount64() - t0);
    RmEndSession(s);
    DWORD code = 99; WaitForSingleObject(pi.hProcess, 1000); GetExitCodeProcess(pi.hProcess, &code);
    FILE* f = fopen(file, "rb"); if (f) { got[fread(got, 1, sizeof got - 1, f)] = 0; fclose(f); }
    snprintf(t, sizeof t, "a save of %d ms: Windows' answer %lu after %d ms, exit code %lu, file \"%s\"", save_ms, r, ms, code, got);
    check(r == ERROR_SUCCESS && code == 0 && !strcmp(got, save_ms ? "whole end" : " end"), t);
    if (code == STILL_ACTIVE) TerminateProcess(pi.hProcess, 9);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
}

int main(int argc, char** argv)
{
    if (argc == 5 && !strcmp(argv[1], "game")) return the_game(atoi(argv[2]), argv[3], argv[4]);
    setvbuf(stdout, NULL, _IONBF, 0);
    char dir[MAX_PATH], file[MAX_PATH + 32]; GetTempPathA(sizeof dir, dir); snprintf(file, sizeof file, "%stest_session_end.txt", dir);
    end_game(0, file);
    end_game(1500, file);
    end_game(8000, file);                       /* longer than the five seconds of Windows */
    /* the player calls it off: asked, then "no" */
    PROCESS_INFORMATION pi = start_game(0, file);
    HWND w = window_of(pi.dwProcessId); DWORD_PTR r = 0;
    const int asked = SendMessageTimeoutW(w, WM_QUERYENDSESSION, 0, 0, SMTO_NORMAL, 2000, &r) && r == TRUE;
    const int off = SendMessageTimeoutW(w, WM_ENDSESSION, FALSE, 0, SMTO_NORMAL, 2000, &r) != 0;
    check(asked && off && WaitForSingleObject(pi.hProcess, 4500) == WAIT_TIMEOUT, "called off: asked, answered, the game goes on");
    PostMessageW(w, WM_CLOSE, 0, 0); Sleep(200);
    check(IsWindow(w), "a program that closes all windows does not take the watcher away");
    TerminateProcess(pi.hProcess, 9); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    DeleteFileA(file);
    puts(s_bad ? "BAD" : "all right");
    return s_bad != 0;
}
