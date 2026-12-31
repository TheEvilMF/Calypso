// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* write_file_safely (ps3_write_safely.c), Windows only:
 *   clang-cl /I include libs/system/tests/test_write_safely.c libs/system/ps3_write_safely.c
 *   test_write_safely.exe <empty folder> [<folder on another drive>]
 * A program that is killed in the middle of its writes always leaves a whole file, the old one or the new one, and a
 * whole copy of the state before; a file that is held for a moment is written all the same, one that stays held or a
 * folder that cannot be written gives the right error and leaves the old state alone. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ps3emu/ps3_write_safely.h"

#define N 32768u
static char s_dir[600]; static int s_bad;
static void check(int ok, const char* what) { printf("[%s] %s\n", ok ? "PASS" : "FAIL", what); if (!ok) s_bad++; }
static const char* in(const char* name) { static char b[4][700]; static int k; k = (k + 1) & 3; snprintf(b[k], sizeof b[k], "%s\\%s", s_dir, name); return b[k]; }
static void fill(unsigned char* d, unsigned v) { memcpy(d, &v, 4); for (unsigned i = 4; i < N; i++) d[i] = (unsigned char)(v * 31u + i); }
/* the number the file was made of, 0 = not whole */
static unsigned whole(const char* path)
{
    size_t n = 0; int e = 0; unsigned char* d = read_file_safely(path, &n, &e), w[N]; unsigned v = 0;
    if (d && n == N) { memcpy(&v, d, 4); fill(w, v); if (memcmp(d, w, N)) v = 0; }
    free(d); return v;
}
static int there(const char* path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

static int writer(const char* path, const char* old, unsigned from)
{
    static unsigned char d[N];
    for (unsigned v = from; ; v++) { fill(d, v); const int e = old[0] == '-' ? write_file_safely(path, d, N) : write_file_safely_to(path, d, N, old); if (e) { printf("writer: error %d\n", e); return e; } }
}

static DWORD WINAPI holder(LPVOID ms)
{
    HANDLE h = CreateFileA(in("held"), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    Sleep((DWORD)(uintptr_t)ms); CloseHandle(h); return 0;
}

int main(int argc, char** argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc == 5 && !strcmp(argv[1], "writer")) return writer(argv[2], argv[3], (unsigned)atoi(argv[4]));
    if (argc < 2) { puts("usage: test_write_safely <empty folder> [<folder on another drive>]"); return 2; }
    snprintf(s_dir, sizeof s_dir, "%s", argv[1]); CreateDirectoryA(s_dir, NULL);
    static unsigned char d[N]; char words[300];

    fill(d, 1); check(write_file_safely(in("a"), d, N) == 0 && whole(in("a")) == 1 && !there(in("a.bak")), "a new file, nothing to keep");
    fill(d, 2); check(write_file_safely(in("a"), d, N) == 0 && whole(in("a")) == 2 && whole(in("a.bak")) == 1, "written over: the state before is a.bak");
    check(write_file_safely(in("a"), d, N) == 0 && whole(in("a.bak")) == 1, "the same bytes again do not push the older state out");
    fill(d, 3); check(write_file_safely_to(in("a"), d, N, NULL) == 0 && whole(in("a")) == 3 && whole(in("a.bak")) == 1, "NULL keeps nothing");
    check(!there(in("a.new")) && !there(in("a.bak.tmp")), "nothing of ours is left over");
    { size_t n; int e = 0; check(!read_file_safely(in("nothing"), &n, &e) && read_file_missing(e), "a file that is not there is 'missing'"); }

    /* killed in the middle: 300 programs, some 700 writes */
    char self[600], cmd[2600]; GetModuleFileNameA(NULL, self, sizeof self); srand(7);
    unsigned torn = 0, back = 0, rounds = 0, last = 100, leftovers = 0; const char* old = argc > 2 ? argv[2] : NULL;
    for (int way = 0; way < (old ? 2 : 1); way++) {
        char keep[700]; if (way) snprintf(keep, sizeof keep, "%s\\k.old", old); else snprintf(keep, sizeof keep, "%s", in("k.old"));
        unsigned from = last;
        for (int i = 0; i < 150; i++) {
            snprintf(cmd, sizeof cmd, "\"%s\" writer \"%s\" \"%s\" %u", self, in("k"), keep, last + 1);
            STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi;
            if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { check(0, "cannot start the writer"); break; }
            Sleep(20 + rand() % 160); TerminateProcess(pi.hProcess, 9); WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
            const unsigned v = there(in("k")) ? whole(in("k")) : last, o = there(keep) ? whole(keep) : 1;
            if (!v || v < last) torn++; else last = v;
            if (!o || (v && o > v)) back++;
            leftovers += there(in("k.new")); rounds++;
        }
        printf("       %s: %u kills, %u writes, half a new file left %u times\n", way ? "copy on another drive" : "copy beside it", rounds, last - from, leftovers);
    }
    check(rounds && !torn, "killed at any moment: the file is whole and never older than before");
    check(rounds && !back, "... and so is the state before");

    /* held by another program */
    fill(d, 5); write_file_safely_to(in("held"), d, N, NULL); fill(d, 6);
    HANDLE t = CreateThread(NULL, 0, holder, (LPVOID)(uintptr_t)700, 0, NULL); Sleep(50);
    ULONGLONG t0 = GetTickCount64(); int e = write_file_safely_to(in("held"), d, N, NULL); ULONGLONG ms = GetTickCount64() - t0;
    WaitForSingleObject(t, 5000); check(e == 0 && whole(in("held")) == 6 && ms > 500 && ms < 1500, "held for 0.7 s: waits and writes");
    t = CreateThread(NULL, 0, holder, (LPVOID)(uintptr_t)4000, 0, NULL); Sleep(50); fill(d, 7);
    t0 = GetTickCount64(); e = write_file_safely_to(in("held"), d, N, NULL); ms = GetTickCount64() - t0;
    WaitForSingleObject(t, 6000); write_error_words(e, s_dir, words, sizeof words); printf("       error %d after %llu ms: %s\n", e, ms, words);
    check(e == ERROR_SHARING_VIOLATION && whole(in("held")) == 6 && !there(in("held.new")) && ms > 1500 && ms < 4000, "held for good: 'another program', the old state stays");

    /* a folder nobody may write into */
    CreateDirectoryA(in("ro"), NULL); fill(d, 8); write_file_safely_to(in("ro\\s"), d, N, NULL);
    snprintf(cmd, sizeof cmd, "icacls \"%s\" /deny \"%s:(OI)(CI)(WD,AD,DC,DE)\" >nul", in("ro"), getenv("USERNAME")); system(cmd); fill(d, 9);
    e = write_file_safely_to(in("ro\\s"), d, N, NULL); write_error_words(e, s_dir, words, sizeof words); printf("       error %d: %s\n", e, words);
    const int left = whole(in("ro\\s")) == 8;
    snprintf(cmd, sizeof cmd, "icacls \"%s\" /remove:d \"%s\" >nul", in("ro"), getenv("USERNAME")); system(cmd);
    check(e == ERROR_ACCESS_DENIED && left, "a folder that cannot be written: 'not allowed', the old state stays");
    write_error_words(ERROR_DISK_FULL, s_dir, words, sizeof words); printf("       full: %s\n", words);
    printf(s_bad ? "%d FAILED\n" : "all right\n", s_bad); return s_bad != 0;
}
