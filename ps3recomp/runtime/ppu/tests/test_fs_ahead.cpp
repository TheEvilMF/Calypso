// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - files that are heard while they are read (fs_ahead.h, in ppu_fs.cpp)
 *
 * Checks, with files of its own in DIR:
 *   - every byte of such a file comes as it is on the disk, in all three ways to read (cellFsRead, cellFsReadWithOffset,
 *     cellFsAioRead), at the end of it and past it too, and the descriptor's own place moves as it always did;
 *   - other files are left alone;
 *   - what is kept in memory stays under the limit, and a file that was let go comes back;
 *   - many threads that open, read and close at once get the right bytes;
 *   - a file that the disk does not give is read as without all this, and nobody hangs;
 *   - PS3_FS_SLOW: with a disk that takes 50 to 500 ms for every read, four streams of 80 KB a second never wait (mode "slow");
 *   - the beginnings of all files in ppu_fs_ahead_dirs are read once when the first of these files is opened (mode "warm", with a disk
 *     that is slow the first time only: PS3_FS_SLOW=50,500,0,1).
 *
 *   tools/test_ppu_fs_ahead.py
 *   test_fs_ahead DIR [slow [streams [seconds]] | warm]
 */
#include "ppu_fs.cpp"
#include <vector>
#include <random>
#ifdef _WIN32
#  include <windows.h>
#endif

/* ---- link stubs: nothing on the paths this test drives calls them ---- */
extern "C" {
uint8_t* vm_base = nullptr;
uint32_t ppu_vm_size = 0;
void vm_write32(uint64_t a, uint32_t v) { uint32_t be = __builtin_bswap32(v); memcpy(vm_base + a, &be, 4); }
void vm_write64(uint64_t a, uint64_t v) { uint64_t be = __builtin_bswap64(v); memcpy(vm_base + a, &be, 8); }
void ppu_guest_caller(char* out, size_t n) { if (n) out[0] = 0; }
void ps3_vfs_ps3game_fallback(char* path, size_t cap) { (void)path; (void)cap; }
void ydkj_host_bt(const char* tag) { (void)tag; }
void ps3_hle_register_ctx(uint32_t, const char*, void (*)(ppu_context*)) { }
void (*g_sys_fs_read_note)(const char*, int, uint64_t, uint32_t, uint64_t) = nullptr;
unsigned short ps3_backtrace(unsigned long, unsigned long, void**, unsigned long*) { return 0; }
unsigned long long ps3_ms_now(void) { return (unsigned long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
uint64_t vm_fread_trace_begin(void) { return 0; }
void vm_fread_trace_end(uint64_t, size_t, size_t) { }
}
#include "../../platform/ps3_dev_flash.c"
ps3_guest_caller_fn g_ps3_guest_caller = nullptr;
const char* edat_resolve(const char* host_path, char* buf, size_t cap) { (void)buf; (void)cap; return host_path; }

static uint32_t rd32(uint32_t a) { uint32_t v; memcpy(&v, vm_base + a, 4); return __builtin_bswap32(v); }
static uint64_t rd64(uint32_t a) { uint64_t v; memcpy(&v, vm_base + a, 8); return __builtin_bswap64(v); }
static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); printf(ok_ ? "[PASS] " : "[FAIL] "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static std::string dir;
/* the bytes of file k: any place can be computed, so nobody has to keep a copy */
static uint8_t byte_of(int k, int64_t at) { uint64_t x = (uint64_t)at * 0x9E3779B97F4A7C15ull + (uint64_t)k * 0xD1342543DE82EF95ull; x ^= x >> 29; return (uint8_t)(x * 0xBF58476D1CE4E5B9ull >> 56); }
static void make(const char* name, int k, int64_t size)
{
    std::vector<uint8_t> b((size_t)size); for (int64_t i = 0; i < size; i++) b[(size_t)i] = byte_of(k, i);
    FILE* f = fopen((dir + "/" + name).c_str(), "wb"); if (!f || fwrite(b.data(), 1, b.size(), f) != b.size()) { printf("cannot write %s\n", name); exit(2); } fclose(f);
}
static bool same(uint32_t buf, int k, int64_t at, size_t n) { for (size_t i = 0; i < n; i++) if (vm_base[buf + i] != byte_of(k, at + (int64_t)i)) return false; return true; }

/* each thread has 256 KB of guest memory of its own: 4 KB for names and numbers, the rest for data */
enum : uint32_t { AREA = 256 * 1024 };
static int f_open(uint32_t m, const char* name)
{
    ppu_context c; memset(&c, 0, sizeof c); snprintf((char*)vm_base + m + 0x100, 256, "/dev_hdd1/%s", name);
    c.gpr[3] = m + 0x100; c.gpr[4] = 0; c.gpr[5] = m + 0x10; cellFsOpen(&c); return (uint32_t)c.gpr[3] ? -1 : (int)rd32(m + 0x10);
}
static void f_close(int fd) { ppu_context c; memset(&c, 0, sizeof c); c.gpr[3] = (uint32_t)fd; cellFsClose(&c); }
static size_t f_read(uint32_t m, int fd, size_t n) { ppu_context c; memset(&c, 0, sizeof c); c.gpr[3] = (uint32_t)fd; c.gpr[4] = m + 0x1000; c.gpr[5] = n; c.gpr[6] = m + 0x18; cellFsRead(&c); return (uint32_t)c.gpr[3] ? (size_t)-1 : (size_t)rd64(m + 0x18); }
static size_t f_read_at(uint32_t m, int fd, int64_t at, size_t n) { ppu_context c; memset(&c, 0, sizeof c); c.gpr[3] = (uint32_t)fd; c.gpr[4] = (uint64_t)at; c.gpr[5] = m + 0x1000; c.gpr[6] = n; c.gpr[7] = m + 0x18; fs_io_with_offset(&c, 0); return (uint32_t)c.gpr[3] ? (size_t)-1 : (size_t)rd64(m + 0x18); }
static void f_aio(uint32_t m, int fd, int64_t at, size_t n) { ppu_context c; memset(&c, 0, sizeof c); vm_write32(m + 0x20, (uint32_t)fd); vm_write64(m + 0x28, (uint64_t)at); vm_write32(m + 0x30, m + 0x1000); vm_write64(m + 0x38, n); c.gpr[3] = m + 0x20; c.gpr[4] = m + 0x40; cellFsAioRead(&c); }
static int64_t f_seek(uint32_t m, int fd, int64_t at) { ppu_context c; memset(&c, 0, sizeof c); c.gpr[3] = (uint32_t)fd; c.gpr[4] = (uint64_t)at; c.gpr[5] = 0; c.gpr[6] = m + 0x18; cellFsLseek(&c); return (int64_t)rd64(m + 0x18); }
static double now_ms(void) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static int64_t in_memory(void) { std::lock_guard<std::mutex> l(fs_ahead::mx); int64_t n = 0; for (fs_ahead::File* e : fs_ahead::files) if (e->mem) n += e->size; return n == fs_ahead::held ? n : -1; }

static int slow(int streams, int seconds)
{
    /* what a title does: 0x1E00 bytes of each stream when it has played as much, at 80 KB a second */
    for (int k = 0; k < streams; k++) { char n[32]; snprintf(n, sizeof n, "stream_%d.xvag", k); make(n, k, 6 * 1024 * 1024 + 777 * k); }
    std::vector<std::thread> t; std::vector<double> first((size_t)streams), worst((size_t)streams); std::atomic<int> wrong{ 0 }, late{ 0 };
    for (int k = 0; k < streams; k++) t.emplace_back([&, k] {
#ifdef _WIN32
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);      /* the test is about the disk: on a PC that is full these would wait for a processor */
#endif
        const uint32_t m = AREA * (uint32_t)k; char n[32]; snprintf(n, sizeof n, "stream_%d.xvag", k);
        double t0 = now_ms(); const int fd = f_open(m, n); if (k & 1) { while (!ppu_fs_ahead_there(n)) std::this_thread::sleep_for(std::chrono::milliseconds(1)); const double t1 = now_ms(); f_read_at(m, fd, 0, 0x800); if (now_ms() - t1 > 40) wrong++; }      /* in memory when it says so */
        if (fd < 0 || f_read(m, fd, 0x800) != 0x800 || !same(m + 0x1000, k, 0, 0x800)) wrong++;
        first[(size_t)k] = now_ms() - t0; int64_t at = 0x800; const double begin = now_ms(); double hand = 580;      /* so much is played before the first piece is missed */
        for (int i = 0; now_ms() - begin < seconds * 1000.0; i++) {
            const double due = begin + i * (0x1E00 / 80.0); while (now_ms() < due) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            t0 = now_ms(); const size_t r = f_read(m, fd, 0x1E00); const double ms = now_ms() - t0; worst[(size_t)k] = (std::max)(worst[(size_t)k], ms);
            if (now_ms() - due > hand) late++;
            if (r != 0x1E00 || !same(m + 0x1000, k, at, r)) wrong++;
            at += (int64_t)r;
        }
        f_close(fd); });
    for (auto& x : t) x.join();
    double w = 0, f = 0; for (int k = 0; k < streams; k++) { w = (std::max)(w, worst[(size_t)k]); f = (std::max)(f, first[(size_t)k]); }
    printf("%d streams for %d s: open and first read %.0f ms at the most, every later read %.1f ms at the most, too late for the ear %d times, wrong bytes %d times\n", streams, seconds, f, w, late.load(), wrong.load());
    CHECK(!wrong, "every byte is right"); CHECK(!late, "no stream runs dry");
    for (int k = 0; k < streams; k++) { char n[32]; snprintf(n, sizeof n, "/stream_%d.xvag", k); remove((dir + n).c_str()); }
    printf("%s\n", fails ? "FAIL" : "PASS"); return fails ? 1 : 0;
}

#ifdef _WIN32
static int warm(void)
{
    CreateDirectoryA((dir + "/voices").c_str(), NULL); static const char* const dirs[] = { "/dev_hdd1/nothing_here", "/dev_hdd1/voices", nullptr }; ppu_fs_ahead_dirs = dirs;
    for (int k = 0; k < 8; k++) { char n[32]; snprintf(n, sizeof n, "voices/v_%d.xvag", k); make(n, 40 + k, 60000 + k); } make("voices/other.bin", 60, 1000); make("song.xvag", 50, 3 * 1024 * 1024);
    double t0 = now_ms(); const int song = f_open(0, "song.xvag"); f_read(0, song, 0x800); CHECK(now_ms() - t0 < 700, "the first file of all does not wait for the others (%.0f ms)", now_ms() - t0);
    while (fs_ahead::warmed < 2 && now_ms() - t0 < 60000) Sleep(20);      /* eight files at 500 ms and less, and it stands behind all others */
    double worst = 0; bool ok = true;
    for (int k = 0; k < 8; k++) { char n[32]; snprintf(n, sizeof n, "voices//v_%d.xvag", k); t0 = now_ms(); const int fd = f_open(0, n); ok = ok && f_read(0, fd, 0x800) == 0x800 && same(0x1000, 40 + k, 0, 0x800); worst = (std::max)(worst, now_ms() - t0); f_close(fd); }
    CHECK(ok && worst < 40, "eight files that were never opened before, one after the other: %.1f ms at the most", worst); f_close(song);
    for (int k = 0; k < 8; k++) { char n[32]; snprintf(n, sizeof n, "/voices/v_%d.xvag", k); remove((dir + n).c_str()); } remove((dir + "/voices/other.bin").c_str()); RemoveDirectoryA((dir + "/voices").c_str()); remove((dir + "/song.xvag").c_str());
    printf("%s\n", fails ? "FAIL" : "PASS"); return fails ? 1 : 0;
}
#endif

int main(int argc, char** argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("test_fs_ahead DIR [slow [streams [seconds]] | warm]\n"); return 2; }
    dir = argv[1]; ppu_vfs_root = argv[1]; ppu_vm_size = AREA * 32; vm_base = (uint8_t*)calloc(1, ppu_vm_size);
    ppu_fs_ahead_hook = [](const char* p) -> int { const size_t n = strlen(p); return n > 5 && !strcmp(p + n - 5, ".xvag"); };
#ifdef _WIN32
    if (argc > 2 && !strcmp(argv[2], "warm")) return warm();
#endif
    if (argc > 2 && !strcmp(argv[2], "slow")) return slow(argc > 3 ? atoi(argv[3]) : 4, argc > 4 ? atoi(argv[4]) : 12);

    const int64_t size = 3 * 1024 * 1024 + 4321; make("a.xvag", 1, size); make("b.bin", 2, 100000);
    std::mt19937 rng(7); const uint32_t m = 0;
    {
        const int fd = f_open(m, "a.xvag"), other = f_open(m, "b.bin"); bool ok = fd >= 0, places = true; int64_t at = 0;
        CHECK(g_fd_ahead[fd] != nullptr && g_fd_ahead[other] == nullptr, "a file of the title's choice has a copy, another has none");
        for (int i = 0; i < 6000 && ok; i++) {
            const size_t n = 1 + rng() % (i & 1 ? 0x1E00 : 0x30000); const int64_t p = (int64_t)(rng() % (uint32_t)(size + 5000)); const size_t want = p >= size ? 0 : (size_t)(std::min)((int64_t)n, size - p);
            switch (rng() % 4) {
            case 0: ok = f_read_at(m, fd, p, n) == want && same(m + 0x1000, 1, p, want); break;
            case 1: vm_base[m + 0x1000] ^= 0xFF; f_aio(m, fd, p, n); ok = same(m + 0x1000, 1, p, want); break;
            case 2: at = p; places = places && f_seek(m, fd, p) == p; break;
            default: { const size_t w2 = at >= size ? 0 : (size_t)(std::min)((int64_t)n, size - at); ok = f_read(m, fd, n) == w2 && same(m + 0x1000, 1, at, w2); at += (int64_t)w2; }
            }
            if (!ok) printf("   step %d: place %lld, %zu bytes\n", i, (long long)p, n);
        }
        CHECK(ok, "6000 reads of all three kinds, at any place, past the end too: the bytes of the file"); CHECK(places, "cellFsLseek answers the place it was given");
        CHECK(f_read(m, other, 5000) == 5000 && same(m + 0x1000, 2, 0, 5000), "a file that is none of these is read as ever");
        f_close(fd); f_close(other);
    }
    {
        for (int k = 0; k < 24; k++) { char n[32]; snprintf(n, sizeof n, "l_%d.xvag", k); make(n, 10 + k, 1024 * 1024 + k); }
        const int64_t limit = fs_ahead::most(); int64_t most = 0; bool ok = true;
        for (int round = 0; round < 3; round++) for (int k = 0; k < 24; k++) {
            char n[32]; snprintf(n, sizeof n, "l_%d.xvag", k); const int fd = f_open(m, n);
            for (int64_t at = 0; at < 1024 * 1024 && ok; at += 0x20000) ok = f_read(m, fd, 0x20000) == 0x20000 && same(m + 0x1000, 10 + k, at, 0x20000);
            f_close(fd); const int64_t b = in_memory(); ok = ok && b >= 0; most = (std::max)(most, b);
        }
        CHECK(ok, "24 files, one after the other, three times: right each time"); CHECK(most <= limit, "at the most %.1f MB in memory, the limit is %.1f", most / 1048576.0, limit / 1048576.0);
    }
    {
        std::atomic<int> wrong{ 0 }, reads{ 0 }; std::vector<std::thread> t; const double end = now_ms() + 4000;
        for (int w = 0; w < 12; w++) t.emplace_back([&, w] {
            std::mt19937 r((unsigned)w + 1); const uint32_t a = AREA * (uint32_t)(w + 1);
            while (now_ms() < end) {
                const int k = (int)(r() % 24); char n[32]; snprintf(n, sizeof n, "l_%d.xvag", k); const int fd = f_open(a, n); if (fd < 0) { wrong++; continue; }
                for (int i = (int)(r() % 12); i >= 0; i--) { const int64_t p = (int64_t)(r() % (1024 * 1024)); const size_t c = 1 + r() % 0x8000, want = (size_t)(std::min)((int64_t)c, 1024 * 1024 + k - p);
                    if (f_read_at(a, fd, p, c) != want || !same(a + 0x1000, 10 + k, p, want)) wrong++; reads++; }
                f_close(fd);
            } });
        for (auto& x : t) x.join();
        CHECK(!wrong, "12 threads that open, read and close 24 files for 4 s: %d reads, %d wrong", reads.load(), wrong.load()); CHECK(in_memory() >= 0, "the bytes in memory are counted right");
        int users = 0, pins = 0; { std::lock_guard<std::mutex> l(fs_ahead::mx); for (fs_ahead::File* e : fs_ahead::files) { users += e->users; pins += e->pins; } }
        CHECK(!users && !pins, "nobody is left on a file (%d users, %d at work)", users, pins);
        CHECK(ppu_fs_ahead_there("nobody/knows.xvag") && ppu_fs_ahead_there("l_3.xvag") && ppu_fs_ahead_there("b.bin"), "nobody has to wait for a file that is not open or not one of these");
    }
#ifdef _WIN32
    {      /* the disk stops giving: a part of the file is locked by another program */
        make("locked.xvag", 5, size); const HANDLE h = CreateFileA((dir + "/locked.xvag").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        const bool got = LockFile(h, 1024 * 1024, 0, 4096, 0) != 0; const double t0 = now_ms(); const int fd = f_open(m, "locked.xvag");
        const size_t a = f_read_at(m, fd, 0, 0x1000); const bool right = same(m + 0x1000, 5, 0, 0x1000); const size_t b = f_read_at(m, fd, 1024 * 1024, 0x1000), c = f_read_at(m, fd, 2 * 1024 * 1024, 0x1000);
        CHECK(got && a == 0x1000 && right && b != 0x1000, "a place the disk does not give: the title is told so, as ever (%zu bytes)", b == (size_t)-1 ? 0 : b);
        CHECK(c == 0x1000 && same(m + 0x1000, 5, 2 * 1024 * 1024, 0x1000), "and the rest of that file still comes"); CHECK(now_ms() - t0 < 4000, "nobody waited for long (%.0f ms)", now_ms() - t0);
        f_close(fd); UnlockFile(h, 1024 * 1024, 0, 4096, 0); CloseHandle(h); remove((dir + "/locked.xvag").c_str());
    }
#endif
    for (int k = 0; k < 24; k++) { char n[32]; snprintf(n, sizeof n, "/l_%d.xvag", k); remove((dir + n).c_str()); }
    remove((dir + "/a.xvag").c_str()); remove((dir + "/b.bin").c_str());
    printf("%s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
