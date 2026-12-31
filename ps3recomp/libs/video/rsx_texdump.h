// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - LD_TEX_DUMP: the title's textures as files, written behind the drawing (rsx_live_draw.c)
 *
 * The files are what an HD texture pack is made from (tools/evilhd_*). Up to 2026-12-24 the drawing thread wrote each one itself, between two draws: on a slow
 * drive the picture stood still for 20 to 130 ms whenever a new texture came up, for as long as the pack was not complete (a player's report). Now it only
 * copies the pixels; a thread in Windows' background mode (its disk work comes after everybody else's) writes them. A file gets its name when it is
 * whole, so nobody ever finds half a one, and one that is there already is left alone. What is still waiting when the game ends comes again next time.
 *   LD_TEX_DUMP_THREAD=0   as before, by the drawing thread      LD_TEX_DUMP_SLOW=<ms>   a file takes that much longer (to try a slow drive)
 */
typedef struct td_item { struct td_item* next; u32 bytes; char path[LD_DIR + 48]; u8 head[128]; u8 px[]; } td_item;
static struct { SRWLOCK lock; CONDITION_VARIABLE wake; td_item* first; td_item** last; LONG64 waiting; int thread, slow; u32 written, there, failed; } g_td;
enum { TD_ROOM = 256 << 20 };                     /* bytes that may wait; more than that is not taken and is asked for again */

static void td_write(const td_item* i)
{
    WIN32_FILE_ATTRIBUTE_DATA a; char part[LD_DIR + 56];
    if (g_td.slow) Sleep((DWORD)g_td.slow);
    if (GetFileAttributesExA(i->path, GetFileExInfoStandard, &a) && !a.nFileSizeHigh && a.nFileSizeLow == sizeof i->head + i->bytes) { g_td.there++; return; }
    snprintf(part, sizeof part, "%s.part", i->path);
    FILE* f = fopen(part, "wb"); int good = f != NULL;
    if (f) { good = fwrite(i->head, sizeof i->head, 1, f) == 1 && fwrite(i->px, i->bytes, 1, f) == 1; good = !fclose(f) && good; }
    if (good && MoveFileExA(part, i->path, MOVEFILE_REPLACE_EXISTING)) { g_td.written++; return; }
    if (f) remove(part);
    if (!g_td.failed++) fprintf(stderr, "[tex-dump] a texture could not be written: %s\n", i->path);
}
static DWORD WINAPI td_work(LPVOID unused)
{
    (void)unused; SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    for (;;) {
        AcquireSRWLockExclusive(&g_td.lock);
        while (!g_td.first) SleepConditionVariableSRW(&g_td.wake, &g_td.lock, INFINITE, 0);
        td_item* i = g_td.first; g_td.first = i->next; if (!g_td.first) g_td.last = &g_td.first;
        ReleaseSRWLockExclusive(&g_td.lock);
        td_write(i); InterlockedAdd64(&g_td.waiting, -(LONG64)i->bytes); free(i);
        const u32 n = g_td.written + g_td.there; if (n && !(n & (n - 1u))) fprintf(stderr, "[tex-dump] %u textures written for the HD pack, %u were there\n", g_td.written, g_td.there);
    }
}
/* 1: taken (or written). `head` is the whole file's first 128 bytes. */
static int td_give(const char* dir, u64 hash, u32 w, u32 h, const u32 head[32], const u8* px, u32 bytes)
{
    if (!g_td.last) {
        const char* e = getenv("LD_TEX_DUMP_SLOW"); g_td.slow = e ? atoi(e) : 0; g_td.last = &g_td.first;
        e = getenv("LD_TEX_DUMP_THREAD"); HANDLE th = e && !atoi(e) ? NULL : CreateThread(NULL, 0, td_work, NULL, 0, NULL); g_td.thread = th != NULL; if (th) CloseHandle(th);
    }
    if (g_td.thread && g_td.waiting > (LONG64)TD_ROOM) return 0;
    td_item* i = (td_item*)malloc(sizeof *i + bytes); if (!i) return 0;
    i->next = NULL; i->bytes = bytes; snprintf(i->path, sizeof i->path, "%s\\%016llX_%ux%u.dds", dir, (unsigned long long)hash, w, h);
    memcpy(i->head, head, sizeof i->head); memcpy(i->px, px, bytes);
    if (!g_td.thread) { td_write(i); free(i); return 1; }
    InterlockedAdd64(&g_td.waiting, bytes);
    AcquireSRWLockExclusive(&g_td.lock); *g_td.last = i; g_td.last = &i->next; ReleaseSRWLockExclusive(&g_td.lock);
    WakeConditionVariable(&g_td.wake); return 1;
}
