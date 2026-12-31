// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* cellSaveData.c with Twisted Metal's own rules, Windows only:
 *   clang-cl /I include libs/system/tests/test_savedata_safe.c libs/system/ps3_write_safely.c
 *   test_savedata_safe.exe <empty folder> [<SYS-DATA of a real save>]
 * The callbacks answer as the title's do (0x183910, 0x183F44, 0x1841F8, 0x184528): at most two files, SYS-DATA with 32,768
 * bytes, else BROKEN. A save from before loads byte for byte; a file that is cut, full of zeros or lost gives the one
 * before; one that is held is never written over; a full drive and a folder without permission leave the save as it is. */
#ifndef SAVEDATA_C
#define SAVEDATA_C "../cellSaveData.c"
#endif
#include SAVEDATA_C
#include <assert.h>
uint8_t* vm_base; uint32_t ppu_vm_size; int g_resv_store_active; uint32_t g_ww_lo, g_ww_hi;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
int spu_coh_is_reserved(uint32_t a) { (void)a; return 0; }
void spu_coh_notify_write(uint32_t a) { (void)a; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
void ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*)) { (void)nid; (void)name; (void)fn; }
ps3_guest_caller_fn g_ps3_guest_caller;
static int s_said; static char s_text[500];
void ps3_notice(const char* text) { s_said++; snprintf(s_text, sizeof s_text, "%s", text); for (char* p = s_text; *p; p++) if (*p == '\n') *p = '|'; }

#define SAVE "BCUS98106-FIXED-"
enum { SETBUF = 0x200, NAME = 0x300, DATA = 0x340, ICON = 0x10000, BUF = 0x40000, ICONSIZE = 78869 };
static int s_step, s_saving, s_files; static u32 s_free;
static int s_bad; static char s_root[600];
static void check(int ok, const char* what) { printf("[%s] %s%s%s\n", ok ? "PASS" : "FAIL", what, s_said ? "   said: " : "", s_said ? s_text : ""); if (!ok) s_bad++; }

/* the title */
static void callback(u32 opd, u64 cb, u64 get, u64 set, u64 a, u64 b, u64 c, u64 d, u64 e)
{
    (void)a; (void)b; (void)c; (void)d; (void)e;
    if (opd == 0x900) {                                     /* funcStat */
        s_free = vm_read32(get); s_step = 0;
        const int fresh = vm_read32(get + 4); const u32 n = vm_read32(get + 1632), list = vm_read32(get + 1636); int there = 0;
        s_files = fresh ? 0 : (int)vm_read32(get + 1628);
        for (u32 i = 0; i < n; i++) if (!strcmp((char*)vm_base + list + i * 56 + 40, "SYS-DATA") && vm_read64(list + i * 56 + 8) == 0x8000) there = 1;
        if (s_saving) { sprintf((char*)vm_base + get + 64, "Twisted Metal %u", vm_read32(BUF + 12)); vm_write32(set, (u32)get + 64); return; }
        if (fresh) vm_write32(cb, (u32)-4); else if (n < vm_read32(get + 1628) || !there) vm_write32(cb, (u32)-3);
        return;
    }
    if (s_saving && !s_step) { vm_write32(set, 1); vm_write32(set + 8, 2); vm_write32(set + 36, ICONSIZE); vm_write32(set + 40, ICONSIZE); vm_write32(set + 44, ICON); }
    else if (s_step == s_saving) { vm_write32(set, (u32)s_saving); vm_write32(set + 28, DATA); vm_write32(set + 36, 0x8000); vm_write32(set + 40, 0x8000); vm_write32(set + 44, BUF); }
    else vm_write32(cb, 1);
    s_step++;
}
static s32 run(int saving)
{
    s_saving = saving; s_said = 0; s_files = -1; s_step = 0;
    void* const n = (void*)(uintptr_t)NAME; CellSaveDataSetBuf* const b = (CellSaveDataSetBuf*)(uintptr_t)SETBUF;
    return saving ? cellSaveDataAutoSave2(0, n, 0, b, (void*)0x900, (void*)0xA00, 0, NULL) : cellSaveDataAutoLoad2(0, n, 0, b, (void*)0x900, (void*)0xA00, 0, NULL);
}
/* a progress file of the title's form, made of the number v */
static void progress(uint8_t* d, u32 v)
{
    memset(d, 0, 0x8000); memcpy(d, "TwkBin", 6);
    size_t at = 8; for (int i = 0; i < 16; i++) { const u32 n = 200 + (v * 7 + (u32)i * 131) % 900; d[at] = (uint8_t)(i + 1); d[at + 2] = (uint8_t)n; d[at + 3] = (uint8_t)(n >> 8); for (u32 k = 0; k < n; k++) d[at + 4 + k] = (uint8_t)(v * 31 + k); at += 4 + n; }
    d[at] = d[at + 1] = 0xFF; memcpy(d + 12, &v, 4);
}
static const char* at(const char* name) { static char b[4][900]; static int k; k = (k + 1) & 3; snprintf(b[k], 900, "%s\\%s", s_root, name); return b[k]; }
#define SAVES "dev_hdd0\\home\\00000001\\savedata\\" SAVE "\\"
static void put(const char* name, const void* d, size_t n) { FILE* f = fopen(at(name), "wb"); assert(f); fwrite(d, 1, n, f); fclose(f); }
static int same(const char* name, const void* d, size_t n) { size_t k = 0; int e = 0; void* t = read_file_safely(at(name), &k, &e); const int r = t && k == n && !memcmp(t, d, n); free(t); return r; }
static int there(const char* name) { return GetFileAttributesA(at(name)) != INVALID_FILE_ATTRIBUTES; }
/* is the progress v in the title's buffer after a load? */
static int loaded(u32 v) { uint8_t w[0x8000]; progress(w, v); return !memcmp(vm_base + BUF, w, sizeof w); }

static void start(const char* root)
{
    char env[700]; snprintf(s_root, sizeof s_root, "%s", root); snprintf(env, sizeof env, "PS3_GAMEDATA_ROOT=%s", s_root); _putenv(env);
    vm_base = (uint8_t*)calloc(1, 0x200000); assert(cellSaveData_set_scratch_region(0x100000, 0x20000) == CELL_OK);
    strcpy((char*)vm_base + NAME, SAVE); strcpy((char*)vm_base + DATA, "SYS-DATA"); vm_write32(SETBUF + 4, 2);
    memset(vm_base + ICON, 0x5A, ICONSIZE); g_ps3_guest_caller = callback;
}

/* a second copy of this program saves without a pause and is killed at any moment, 150 times */
static void killed(void)
{
    char self[600], cmd[1400]; u32 last = 1000, from = last, torn = 0, said = 0; GetModuleFileNameA(NULL, self, sizeof self); srand(11);
    progress(vm_base + BUF, last); assert(run(1) == CELL_OK);
    HANDLE go = CreateEventA(NULL, FALSE, FALSE, "test_savedata_safe");
    for (int i = 0; i < 150; i++) {
        STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; snprintf(cmd, sizeof cmd, "\"%s\" writer \"%s\" %u", self, s_root, last + 1);
        assert(CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi));
        WaitForSingleObject(go, 10000); Sleep((DWORD)(rand() % 220)); TerminateProcess(pi.hProcess, 9); WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        memset(vm_base + BUF, 0, 0x8000); const s32 r = run(0); u32 v; memcpy(&v, vm_base + BUF + 12, 4); said += (u32)s_said;
        if (r != CELL_OK || !loaded(v) || v < last) { torn++; printf("       round %d: answer %08X, save %u after %u, %s\n", i, (u32)r, v, last, loaded(v) ? "whole" : "NOT WHOLE"); } else last = v;
    }
    s_said = 0; printf("       150 kills in %u saves\n", last - from); check(!torn && !said && last > from + 100, "killed while it saves: the next start always loads a whole save");
}

int main(int argc, char** argv)
{
    static uint8_t p[8][0x8000]; char cmd[2000]; int e; size_t n;
    if (argc == 4 && !strcmp(argv[1], "writer")) { start(argv[2]); SetEvent(OpenEventA(EVENT_MODIFY_STATE, FALSE, "test_savedata_safe")); for (u32 v = (u32)atoi(argv[3]); ; v++) { progress(vm_base + BUF, v); if (run(1) != CELL_OK) return 1; } }
    if (argc == 3 && !strcmp(argv[1], "full")) {
        start(argv[2]); progress(vm_base + BUF, 6); int ok = run(1) == CELL_SAVEDATA_ERROR_ACCESS_ERROR && s_said == 1; printf("       said: %s\n", s_text);
        return !(ok && run(1) == CELL_SAVEDATA_ERROR_ACCESS_ERROR && !s_said);
    }
    if (argc == 3 && !strcmp(argv[2], "kill")) { start(argv[1]); killed(); return s_bad != 0; }
    if (argc < 2) { puts("usage: test_savedata_safe <empty folder> [<SYS-DATA of a real save>]"); return 2; }
    setvbuf(stdout, NULL, _IONBF, 0);
    start(argv[1]);
    for (u32 v = 0; v < 8; v++) progress(p[v], v);

    check(run(0) == CELL_OK && s_files == 0 && !s_said, "no save yet: new, nothing said");
    ULARGE_INTEGER room; GetDiskFreeSpaceExA(s_root, &room, NULL, NULL);
    check(s_free == (room.QuadPart >> 10 > 1024 * 1025 ? 1024 * 1024 : (u32)(room.QuadPart >> 10) - 1024) || s_free < 1024 * 1024, "the free room is the drive's");
    memcpy(vm_base + BUF, p[1], 0x8000); check(run(1) == CELL_OK && same(SAVES "SYS-DATA", p[1], 0x8000) && there(SAVES "ICON0.PNG") && there(SAVES "PARAM.SFO") && !s_said, "first save");
    memcpy(vm_base + BUF, p[2], 0x8000); check(run(1) == CELL_OK && s_files == 2 && same(SAVES "SYS-DATA", p[2], 0x8000) && same("backup\\" SAVE "\\SYS-DATA", p[1], 0x8000), "second save: the one before is in backup, the title counts two files");
    memset(vm_base + BUF, 0, 0x8000); check(run(0) == CELL_OK && loaded(2) && s_files == 2 && !s_said, "loads it");

    put(SAVES "SYS-DATA", p[2], 20000); check(run(0) == CELL_OK && loaded(1) && s_said == 1, "cut to 20,000 bytes: the one before");
    check(run(0) == CELL_OK && loaded(1) && !s_said && same("backup\\" SAVE "\\SYS-DATA", p[1], 0x8000), "... for good, and it is still in backup, too");
    memcpy(vm_base + BUF, p[3], 0x8000); check(run(1) == CELL_OK && same("backup\\" SAVE "\\SYS-DATA", p[1], 0x8000), "played on and saved");
    { static uint8_t zero[0x8000]; put(SAVES "SYS-DATA", zero, sizeof zero); } check(run(0) == CELL_OK && loaded(1) && s_said == 1, "32,768 zeros (the power went off): the one before");
    put(SAVES "SYS-DATA", "", 0); check(run(0) == CELL_OK && loaded(1), "an empty file: the one before");
    DeleteFileA(at(SAVES "SYS-DATA")); check(run(0) == CELL_OK && loaded(1) && s_files == 2, "the file is gone (a virus scanner took it): the one before");
    memcpy(p[7], p[4], 0x8000); p[7][8 + 2] = 0xFF; p[7][8 + 3] = 0x7F; put(SAVES "SYS-DATA", p[7], 0x8000);
    memcpy(vm_base + BUF, p[4], 0x8000); check(run(1) == CELL_OK && same("backup\\" SAVE "\\SYS-DATA", p[1], 0x8000) && same("backup\\" SAVE "\\damaged\\SYS-DATA", p[7], 0x8000), "damaged while the title runs: its save does not push the whole one out of backup");

    /* held by another program */
    HANDLE h = CreateFileA(at(SAVES "SYS-DATA"), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL); assert(h != INVALID_HANDLE_VALUE);
    ULONGLONG t0 = GetTickCount64(); s32 r = run(0); check(r == CELL_SAVEDATA_ERROR_ACCESS_ERROR && s_said == 1 && s_step == 0 && GetTickCount64() - t0 > 1500, "another program holds it at the start: waits 2 s, says so");
    CloseHandle(h); memset(vm_base + BUF, 0, 0x8000); memcpy(vm_base + BUF, p[0], 0x8000);
    check(run(1) == CELL_SAVEDATA_ERROR_ACCESS_ERROR && run(1) == CELL_SAVEDATA_ERROR_ACCESS_ERROR && same(SAVES "SYS-DATA", p[4], 0x8000) && !s_said, "the empty progress of this session is not written over it");
    check(run(0) == CELL_OK && loaded(4), "the next start loads it");
    h = CreateFileA(at(SAVES "SYS-DATA"), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); memcpy(vm_base + BUF, p[5], 0x8000);
    r = run(1); check(r == CELL_SAVEDATA_ERROR_ACCESS_ERROR && s_said == 1 && same(SAVES "SYS-DATA", p[4], 0x8000), "held while it saves: said once");
    r = run(1); check(r == CELL_SAVEDATA_ERROR_ACCESS_ERROR && !s_said, "... and not again for the same reason"); CloseHandle(h);
    check(run(1) == CELL_OK && same(SAVES "SYS-DATA", p[5], 0x8000) && !s_said, "free again: saved");

    /* no permission */
    snprintf(cmd, sizeof cmd, "icacls \"%s\" /deny \"%s:(OI)(CI)(WD,AD,DC,DE)\" >nul", at("dev_hdd0\\home\\00000001\\savedata\\" SAVE), getenv("USERNAME")); system(cmd); memcpy(vm_base + BUF, p[6], 0x8000);
    r = run(1); check(r == CELL_SAVEDATA_ERROR_ACCESS_ERROR && s_said == 1 && same(SAVES "SYS-DATA", p[5], 0x8000), "a folder without permission: said once, the save stays");
    snprintf(cmd, sizeof cmd, "icacls \"%s\" /remove:d \"%s\" >nul", at("dev_hdd0\\home\\00000001\\savedata\\" SAVE), getenv("USERNAME")); system(cmd);

    /* a full drive: the switch of ps3_write_safely.c, in a second copy of this program */
    { char self[600]; GetModuleFileNameA(NULL, self, sizeof self); _putenv("PS3_WRITE_FAILS=112"); snprintf(cmd, sizeof cmd, "\"\"%s\" full \"%s\"\"", self, s_root); e = system(cmd); _putenv("PS3_WRITE_FAILS="); }
    check(e == 0 && same(SAVES "SYS-DATA", p[5], 0x8000), "a full drive: said once, the save stays");

    /* nothing whole is left */
    put(SAVES "SYS-DATA", p[5], 500); DeleteFileA(at("backup\\" SAVE "\\SYS-DATA"));
    check(run(0) == CELL_SAVEDATA_ERROR_BROKEN && !s_said, "damaged and none before it: the title asks its own question");
    check(cellSaveDataDelete2(0xFFFFFFFF) == CELL_OK && !there("dev_hdd0\\home\\00000001\\savedata\\" SAVE) && same("backup\\" SAVE "\\damaged\\SYS-DATA", p[5], 500), "'Yes': it goes to backup\\...\\damaged");
    check(run(0) == CELL_OK && s_files == 0, "and the title starts a new one"); memcpy(vm_base + BUF, p[6], 0x8000); check(run(1) == CELL_OK, "saved");
    check(cellSaveDataDelete2(0xFFFFFFFF) == CELL_OK && same(SAVES "SYS-DATA", p[6], 0x8000), "'Yes' to the question about room on the drive touches no save");
    DeleteFileA(at(SAVES "SYS-DATA")); DeleteFileA(at("backup\\" SAVE "\\SYS-DATA")); check(run(0) == CELL_OK && s_files == 0, "a first save that was cut short before the progress was in it: new, not corrupt");

    put(SAVES "SYS-DATA", p[6], 0x8000); put(SAVES "SYS-DATA.new", p[6], 99); put(SAVES "Thumbs.db", "x", 1); put(SAVES "SYS-DATA (2)", "x", 1); put(SAVES "desktop.ini", "x", 1);
    check(run(0) == CELL_OK && s_files == 2 && loaded(6), "files that are not the title's own do not count");
    if (argc > 2) {   /* the save of an earlier version, with the files it has */
        put(SAVES "SYS-DATA", "x", 1); uint8_t* d = (uint8_t*)read_file_safely(argv[2], &n, &e); assert(d); put(SAVES "SYS-DATA", d, n); put(SAVES "PARAM.PFD", "SYS-DATA\n", 9);
        memset(vm_base + BUF, 0, 0x8000); check(run(0) == CELL_OK && n == 0x8000 && !memcmp(vm_base + BUF, d, n) && !s_said && same(SAVES "SYS-DATA", d, n), "a save from before today loads byte for byte"); free(d);
    }
    killed();
    printf(s_bad ? "%d FAILED\n" : "all right\n", s_bad); return s_bad != 0;
}
