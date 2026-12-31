// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - files that are heard while they are read (music, speech, the sound of a place)
 *
 * A title plays such a file while it reads it, a quarter of a second at a time, and has little in hand: Twisted Metal 0.58 s of
 * a song. A slow disk, or one that another program keeps busy, makes it wait longer than that, and the music stops until the
 * next piece has come ("File I/O traffic causing underflow. Rebuffering..."). Here such a file is brought to memory whole, by
 * threads of its own, from the moment it is opened; the title's reads are answered from memory and never wait for the disk again.
 *
 *   ppu_fs_ahead_hook(path)     which files (the guest's path); set by the title's own layer, none without it
 *   ppu_fs_ahead_dirs           the directories they are in (the guest's paths, the last one NULL), see warm() below; none without it
 *   ppu_fs_ahead_there(path)    is the beginning of this open file in memory? For a title whose own layer can put off its first read
 *                               until then, so that its one thread never waits for the disk; the end of the path is enough
 *   PS3_FS_AHEAD=0              off: every read goes to the disk
 *   PS3_FS_AHEAD_MB=<n>         how much is kept at most (96). A file nobody has read for a while is let go first
 *   PS3_FS_WARM=0               the directories are not read when the first of these files is opened
 *   PS3_FS_SLOW=<a>,<b>[,<n>[,1]]   to test: each read of such a file from the disk is held up for a to b ms; with n every n-th read of all the
 *                               others too (1: each one, 0: none. A match loads some 6500 pieces of 32 KB: 1 to 16 is a very bad disk already);
 *                               with ,1 at the end only the first read of each piece, as when Windows keeps in memory what was read once;
 *                               with ,2 so too, and the first opening of each file is held up as well
 *
 * A thread always takes the file that needs it most, that is the one with the fewest bytes in memory after the place the
 * title last read, 256 KB at a time: a line of speech does not wait behind a song of 22 MB. There are six, each at a file of its
 * own: a title reads all its files on one thread, and while that one waits for the first piece of a file that has just been
 * opened, the song that plays gets nothing either. Five files at once, one after the other from a disk that takes 0.3 s for each
 * read, would be 1.5 s of it. Once every file has 2 MB in hand (half a minute) only the first thread goes on, and goes easy on
 * the disk. It also looks at the next megabyte of every file that plays, twice a second: when memory is short Windows writes
 * what nobody touches to the page file, and that is the disk again.
 *
 * Included by ppu_fs.cpp only.
 */
#ifndef PS3RECOMP_FS_AHEAD_H
#define PS3RECOMP_FS_AHEAD_H
#include <condition_variable>

extern "C" { int (*ppu_fs_ahead_hook)(const char* guest); const char* const* ppu_fs_ahead_dirs; }

namespace fs_ahead {
using clk = std::chrono::steady_clock;
enum : int64_t { PIECE = 256 * 1024, IN_HAND = 2 * 1024 * 1024, WARM = 1024 * 1024, LARGEST = 64 * 1024 * 1024 };
enum { THREADS = 6 };

/* The thread takes no lock of the C library's and none of the heap's: a thread that has lost its processor may hold one, and
 * this one would wait with it. Hence the system's own calls for memory and reads. */
#ifdef _WIN32
typedef HANDLE disk_file; static const disk_file NO_FILE = INVALID_HANDLE_VALUE;
static uint8_t* mem_get(int64_t n) { return (uint8_t*)VirtualAlloc(NULL, (SIZE_T)n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); }
static void mem_drop(void* p, int64_t) { VirtualFree(p, 0, MEM_RELEASE); }
static disk_file disk_open(FILE* f, const char*) { return ReOpenFile((HANDLE)_get_osfhandle(_fileno(f)), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_FLAG_SEQUENTIAL_SCAN); }
static void disk_close(disk_file h) { CloseHandle(h); }
static int64_t disk_read(disk_file h, int64_t at, void* to, int64_t n) { OVERLAPPED o; DWORD r = 0; memset(&o, 0, sizeof o); o.Offset = (DWORD)at; o.OffsetHigh = (DWORD)(at >> 32); return ReadFile(h, to, (DWORD)n, &r, &o) ? (int64_t)r : -1; }
#else
typedef int disk_file; static const disk_file NO_FILE = -1;
static uint8_t* mem_get(int64_t n) { return (uint8_t*)malloc((size_t)n); }
static void mem_drop(void* p, int64_t) { free(p); }
static disk_file disk_open(FILE*, const char* path) { return open(path, O_RDONLY); }
static void disk_close(disk_file h) { close(h); }
static int64_t disk_read(disk_file h, int64_t at, void* to, int64_t n) { return (int64_t)pread(h, to, (size_t)n, (off_t)at); }
#endif

struct File {
    std::string path; int64_t size = 0, stamp = 0; disk_file disk = NO_FILE;
    uint8_t* mem = nullptr; std::vector<uint8_t> has; int64_t missing = 0;      /* pieces */
    int64_t at = 0; clk::time_point used, since;                                /* where the title last read, and when; since when it is open */
    int users = 0, pins = 0; bool at_work = false;                              /* open descriptors; calls that work with it now; one of our threads is reading it */
    bool want = true, bad = false;                                              /* want: not after it was let go, until the title reads it again; bad: the disk did not give it, as without all this */
};
/* never taken down: the thread still runs when the program ends */
static std::mutex& mx = *new std::mutex;
static std::condition_variable& work = *new std::condition_variable; static std::condition_variable& got = *new std::condition_variable;
static std::vector<File*>& files = *new std::vector<File*>;
static int64_t held;
static bool started, broken;      /* broken: there is no thread to read ahead, so everything is read as without all this */

static double ms_since(clk::time_point t) { return std::chrono::duration<double, std::milli>(clk::now() - t).count(); }
static bool on(void) { static const bool v = [] { const char* e = getenv("PS3_FS_AHEAD"); return !(e && e[0] == '0'); }(); return v; }
static int64_t most(void) { static const int64_t v = [] { const char* e = getenv("PS3_FS_AHEAD_MB"); const int n = e ? atoi(e) : 96; return (int64_t)(n > 0 ? n : 96) << 20; }(); return v; }

/* PS3_FS_SLOW: before a read from the disk. heard: of a file this part looks after; path, piece: which part of it. */
static void slow_disk(bool heard, const char* path = nullptr, int64_t piece = 0)
{
    struct Slow { int a = 0, b = 0, all = 0, once = 0; };
    static const Slow s = [] { Slow v; const char* e = getenv("PS3_FS_SLOW");
        if (e && sscanf(e, "%d,%d,%d,%d", &v.a, &v.b, &v.all, &v.once) >= 2 && v.a >= 0 && v.b >= v.a && v.b)
            fprintf(stderr, "[fs-ahead] PS3_FS_SLOW: each read of a file that is heard is held up for %d to %d ms%s, and one in %d of the others (0: none)\n", v.a, v.b, v.once ? ", the first time" : "", v.all);
        else v = Slow();
        return v; }();
    static std::atomic<uint32_t> others{ 0 };
    if (!s.b || (!heard && (s.all <= 0 || others.fetch_add(1) % (uint32_t)s.all)) || (piece < 0 && s.once < 2)) return;
    if (s.once && path) {
        uint64_t k = 14695981039346656037ull + (uint64_t)piece * 0x9E3779B97F4A7C15ull;
        for (const char* c = path; *c; c++) { if (c[0] == '/' && c[1] == '/') continue; k = (k ^ (uint64_t)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c)) * 1099511628211ull; }
        static std::mutex& m = *new std::mutex; static std::vector<uint64_t>& was = *new std::vector<uint64_t>; std::lock_guard<std::mutex> lk(m);
        const auto at = std::lower_bound(was.begin(), was.end(), k); if (at != was.end() && *at == k) return;
        was.insert(at, k);
    }
    static std::atomic<uint32_t> seed{ 2463534242u };
    uint32_t x = seed.fetch_add(0x9E3779B9u); x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    std::this_thread::sleep_for(std::chrono::milliseconds(s.a + (int)(x % (uint32_t)(s.b - s.a + 1))));
}

/* Lets go what nobody needs until the rest and `more` fit (mx held; it is off for the moment the memory goes back): files that
 * are closed, the longest unused first; then open ones that nobody has read for 20 s: a title may keep the files of its streams
 * open for good. Such a one is read again when it is needed. */
static void make_room(std::unique_lock<std::mutex>& lk, int64_t more)
{
    while (held + more > most()) {
        File* w = nullptr;
        for (File* e : files) {
            if (!e->mem || e->pins || (e->users && ms_since(e->used) < 20000)) continue;
            if (!w || (e->users == 0) > (w->users == 0) || ((e->users == 0) == (w->users == 0) && e->used < w->used)) w = e;
        }
        if (!w) return;
        void* const m = w->mem; const int64_t n = w->size; const bool gone = !w->users; w->mem = nullptr; w->want = false; held -= n;
        if (gone) files.erase(std::find(files.begin(), files.end(), w));
        lk.unlock(); mem_drop(m, n); if (gone) { disk_close(w->disk); delete w; } lk.lock();
    }
}
/* How many bytes from the title's place on are there, and the first piece that is not (-1: all are). Past the end it goes on
 * at the start: a file that repeats. */
static int64_t in_hand(const File* e, int64_t* piece)
{
    const int64_t n = (int64_t)e->has.size(), p0 = n ? (std::min)(e->at / PIECE, n - 1) : 0; *piece = -1;
    if (!e->mem) { *piece = p0; return 0; }
    for (int64_t k = 0; k < n; k++) { const int64_t p = (p0 + k) % n; if (!e->has[(size_t)p]) { *piece = p; return k ? k * PIECE - e->at % PIECE : 0; } }
    return e->size;
}
static void run(int me)
{
#ifdef _WIN32
    SetThreadDescription(GetCurrentThread(), L"fs-ahead");
#endif
    std::unique_lock<std::mutex> lk(mx); clk::time_point warmed = clk::now(); bool gentle = false;
    for (;;) {
        if (!me && ms_since(warmed) >= 500) {
            warmed = clk::now();
            for (size_t i = 0; i < files.size(); i++) {
                File* const e = files[i]; if (!e->mem || !e->users || ms_since(e->used) > 3000) continue;
                const int64_t a = e->at, b = (std::min)(e->size, a + WARM); e->pins++; lk.unlock();
                for (int64_t o = a; o < b; o += 4096) (void)*(volatile uint8_t*)(e->mem + o);
                lk.lock(); e->pins--; i = (size_t)(std::find(files.begin(), files.end(), e) - files.begin());
            }
        }
        File* e = nullptr; int64_t least = 0, piece = -1;
        for (File* f : files) {
            if (f->bad || !f->want || !f->users || f->at_work || (f->mem && !f->missing)) continue;
            int64_t p; const int64_t h = in_hand(f, &p);
            if (p >= 0 && (!e || h < least)) { e = f; least = h; piece = p; }
        }
        if (!e || (me && least >= IN_HAND)) { work.wait_for(lk, std::chrono::milliseconds(500)); continue; }
        if (least >= IN_HAND && !gentle) { gentle = work.wait_for(lk, std::chrono::milliseconds(40)) == std::cv_status::timeout; continue; }      /* and look again who needs it most */
        gentle = false;
        e->pins++; e->at_work = true;                 /* it stays while this is at it; its path, place and handle do not change */
        if (!e->mem) {
            make_room(lk, e->size);
            uint8_t* const m = mem_get(e->size); if (!m) { e->pins--; e->at_work = false; e->bad = true; got.notify_all(); continue; }
            e->mem = m; held += e->size; std::fill(e->has.begin(), e->has.end(), (uint8_t)0); e->missing = (int64_t)e->has.size();
        }
        const int64_t off = piece * PIECE, len = (std::min)((int64_t)PIECE, e->size - off); uint8_t* const to = e->mem + off; int64_t n = 0;
        lk.unlock();
        slow_disk(true, e->path.c_str(), piece);
        while (n < len) { const int64_t r = disk_read(e->disk, off + n, to + n, len - n); if (r <= 0) break; n += r; }
        if (n != len) fprintf(stderr, "[fs-ahead] '%s' did not come (%lld of %lld bytes at %lld): it is read from the disk as the title asks\n", e->path.c_str(), (long long)n, (long long)len, (long long)off);
        lk.lock(); e->pins--; e->at_work = false;
        if (n == len) { e->has[(size_t)piece] = 1; e->missing--; } else e->bad = true;
        got.notify_all();
    }
}

/* Before all others: they hardly compute, and when one is late the music is. Asleep until that is set: made at normal priority they
 * would first have to get a processor to raise themselves, which takes seconds on a PC that is full. */
static bool start(void)
{
    for (int i = 0; i < THREADS; i++) {
#ifdef _WIN32
        const HANDLE t = CreateThread(NULL, 256 * 1024, [](void* me) -> DWORD { run((int)(intptr_t)me); return 0; }, (void*)(intptr_t)i, CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
        if (!t) return i > 0;      /* the first one is enough, only slower */
        SetThreadPriority(t, THREAD_PRIORITY_TIME_CRITICAL); ResumeThread(t); CloseHandle(t);
#else
        std::thread(run, i).detach();
#endif
    }
    return true;
}

/* What is heard for the first time (a voice, a place) has to come from the disk all the same, and a title that opens five of them within a
 * third of a second, one after the other on its one thread, waits five times; the song that plays gets nothing meanwhile. So once, when
 * the first of all these files is opened, a thread behind all others opens every file in ppu_fs_ahead_dirs, and then reads the first
 * piece of each: Windows keeps that for as long as nobody else needs the memory, and a virus scanner has seen the file by then. */
static std::atomic<int> warmed{ 0 };      /* 1: all were opened once, 2: read */
#ifdef _WIN32
static DWORD WINAPI warm(void*)
{
    SetThreadDescription(GetCurrentThread(), L"fs-warm");
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms; if (!GlobalMemoryStatusEx(&ms) || ms.ullAvailPhys < (2ull << 30)) return 0;      /* it would only push out what is needed more */
    static uint8_t to[64 * 1024]; int files_n = 0; int64_t bytes = 0; double opened_ms = 0; const clk::time_point t0 = clk::now();
    for (int pass = 0; pass < 2; pass++) {
        for (const char* const* d = ppu_fs_ahead_dirs; *d; d++) {
            char at[1024]; host_path_of(at, sizeof at, *d); WIN32_FIND_DATAA f;
            const HANDLE all = FindFirstFileExA((std::string(at) + "/*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
            if (all == INVALID_HANDLE_VALUE) continue;
            do {
                if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !ppu_fs_ahead_hook((std::string(*d) + "/" + f.cFileName).c_str())) continue;
                const std::string name = std::string(at) + "/" + f.cFileName;
                slow_disk(true, name.c_str(), -1);
                const HANDLE h = CreateFileA(name.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) continue;
                if (pass) {
                    FILE_IO_PRIORITY_HINT_INFO low; low.PriorityHint = IoPriorityHintVeryLow; SetFileInformationByHandle(h, FileIoPriorityHintInfo, &low, sizeof low);
                    slow_disk(true, name.c_str(), 0);
                    DWORD r = 0; for (int64_t n = 0; n < PIECE && ReadFile(h, to, sizeof to, &r, NULL) && r; n += r) bytes += r;
                    files_n++;
                }
                CloseHandle(h);
            } while (FindNextFileA(all, &f));
            FindClose(all);
        }
        if (!pass) opened_ms = ms_since(t0);
        warmed = pass + 1;
    }
    fprintf(stderr, "[fs-ahead] the %d files that may be heard were opened once, in %.1f s, and their beginnings (%.0f MB) read, in %.1f s (PS3_FS_WARM=0: not)\n", files_n, opened_ms / 1000, bytes / 1048576.0, (ms_since(t0) - opened_ms) / 1000);
    return 0;
}
static void warm_start(void)
{
    const char* const e = getenv("PS3_FS_WARM"); if (!ppu_fs_ahead_dirs || (e && e[0] == '0')) return;
    const HANDLE t = CreateThread(NULL, 256 * 1024, warm, NULL, CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (t) { SetThreadPriority(t, THREAD_PRIORITY_LOWEST); ResumeThread(t); CloseHandle(t); }
}
#else
static void warm_start(void) { }
#endif

/* A file was opened for reading. NULL: not one of these. */
static File* opened(const char* guest, const char* host, FILE* f)
{
    if (!on() || broken || !ppu_fs_ahead_hook || !ppu_fs_ahead_hook(guest)) return nullptr;
    slow_disk(true, host, -1);
    fs_stat64_t st; memset(&st, 0, sizeof st);
#ifdef _WIN32
    if (_fstat64(_fileno(f), &st)) return nullptr;
#else
    if (fstat(fileno(f), &st)) return nullptr;
#endif
    if (st.st_size <= 0 || (int64_t)st.st_size > LARGEST) return nullptr;
    File* const o = new File; o->path = host; o->size = (int64_t)st.st_size; o->stamp = (int64_t)st.st_mtime; o->has.assign((size_t)((o->size + PIECE - 1) / PIECE), (uint8_t)0); o->missing = (int64_t)o->has.size();
    o->disk = disk_open(f, host); if (o->disk == NO_FILE) { delete o; return nullptr; }
    File* e = nullptr; bool first;
    {
        std::lock_guard<std::mutex> lk(mx);
        for (File* k : files) if (!k->bad && k->size == o->size && k->stamp == o->stamp && k->path == o->path) { e = k; break; }      /* it was open before, or is */
        if (!e) { e = o; files.push_back(e); }
        if (!e->users++) { e->at = 0; e->since = clk::now(); }
        e->used = clk::now(); e->want = true;
        first = !started; started = true;
    }
    if (e != o) { disk_close(o->disk); delete o; }
    if (first) {
        warm_start();
        if (!start()) { std::lock_guard<std::mutex> lk(mx); broken = true; for (File* k : files) k->bad = true; }      /* and those who wait look again when their time is up */
        fprintf(stderr, "[fs-ahead] a file that is heard is brought to memory when it is opened (%lld MB kept at most; PS3_FS_AHEAD=0: read from the disk piece by piece)\n", (long long)(most() >> 20)); }
    work.notify_all();
    return e;
}
static void closed(File* e)
{
    if (!e) return;
    {
        std::lock_guard<std::mutex> lk(mx); if (e->users > 0) e->users--; e->used = clk::now();
        if (e->users || e->mem || e->pins) return;      /* what is in memory stays: it may be played again */
        files.erase(std::find(files.begin(), files.end(), e));
    }
    disk_close(e->disk); delete e;
}

/* The title reads n bytes at off. True: they came from memory (*done of them, fewer at the end of the file); false: ask the disk. */
static bool read_at(File* e, int64_t off, void* to, size_t n, size_t* done)
{
    if (!e || off < 0) return false;
    std::unique_lock<std::mutex> lk(mx);
    if (e->bad) return false;
    e->used = clk::now(); e->at = (std::min)(off, e->size - 1); e->want = true;
    if (off >= e->size || !n) { *done = 0; return true; }
    const int64_t end = (std::min)(e->size, off + (int64_t)n);
    auto there = [&] { if (!e->mem) return false; for (int64_t p = off / PIECE; p * PIECE < end; p++) if (!e->has[(size_t)p]) return false; return true; };
    e->pins++;                                       /* it is not let go while this call is at it */
    if (!there()) {
        const clk::time_point t0 = clk::now(); work.notify_all();
        const bool came = got.wait_for(lk, std::chrono::seconds(3), [&] { return e->bad || there(); }) && !e->bad; const double ms = ms_since(t0);
        static int said; if (ms > 100 && off > 0 && said < 40) { said++; lk.unlock();
            const char* nm = strrchr(e->path.c_str(), '/'); fprintf(stderr, "[fs-ahead] the title waited %.0f ms for '%s' at byte %lld%s\n", ms, nm ? nm + 1 : e->path.c_str(), (long long)off, came ? "" : ", in vain"); lk.lock(); }
        if (!came) { e->pins--; return false; }
    }
    const uint8_t* const from = e->mem + off; lk.unlock();
    memcpy(to, from, (size_t)(end - off));           /* into guest memory: may be the first touch of a page */
    lk.lock(); e->pins--; *done = (size_t)(end - off);
    return true;
}
}   /* namespace fs_ahead */

/* 1 as well when there is nothing to wait for: not one of these files, not open, the disk did not give it, or it has had three seconds. */
extern "C" int ppu_fs_ahead_there(const char* guest)
{
    using namespace fs_ahead;
    if (!on() || !ppu_fs_ahead_hook) return 1;
    const char* const slash = strrchr(guest, '/'); const char* const nm = slash ? slash + 1 : guest; const size_t n = strlen(nm);
    std::lock_guard<std::mutex> lk(mx);
    if (!broken) for (const File* e : files)
        if (e->users && !e->bad && e->path.size() > n && e->path[e->path.size() - n - 1] == '/' && !e->path.compare(e->path.size() - n, n, nm))
            return (e->mem && e->has[0]) || ms_since(e->since) > 3000;
    return 1;
}
#endif
