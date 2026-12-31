// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the title's own game data lies with the saves, nothing is written into the game's folder (ppu_fs.cpp, cellGame.c, edat.c)
 *
 * Goes through a title's start (cellGameDataCheck, cellGameContentPermit or cellGameCreateGameData, its picture written with cellFs, an
 * encrypted file read) with $PS3_GAMEDATA_ROOT and $PS3_EDAT_CACHE_DIR set, prints where each path of the guest goes, and compares the
 * game's folder before and after: not one file, size or time in it may have changed. Then what an open that fails answers (EACCES, EBUSY,
 * ENOENT), and that a file somebody holds for a moment is waited for.
 *
 *   test_fs_gamedata <an empty folder> [<an encrypted file of a game to read, .sdat>]
 *   Build with libs/system/cellGame.c, libs/filesystem/edat.c and runtime/platform/ps3_dev_flash.c.
 */
#include "../ppu_fs.cpp"
#include <filesystem>
#include <map>
#include <thread>
namespace fs = std::filesystem;

extern "C" {
uint8_t* vm_base = nullptr; uint32_t ppu_vm_size = 0; int g_resv_store_active; uint32_t g_ww_lo, g_ww_hi;
void vm_write32(uint64_t a, uint32_t v) { uint32_t be = __builtin_bswap32(v); memcpy(vm_base + a, &be, 4); }
void vm_write64(uint64_t a, uint64_t v) { uint64_t be = __builtin_bswap64(v); memcpy(vm_base + a, &be, 8); }
void ppu_guest_caller(char* out, size_t n) { if (n) out[0] = 0; }
void ps3_vfs_ps3game_fallback(char*, size_t) {}
void ydkj_host_bt(const char*) {}
void ps3_hle_register_ctx(uint32_t, const char*, void (*)(ppu_context*)) {}
void ppu_resv_break_store(uint64_t) {} void ps3_ww_report_inline(uint32_t, uint64_t, int) {} int spu_coh_is_reserved(uint32_t) { return 0; }
unsigned long long ps3_ms_now(void) { static unsigned long long t; return ++t; }
uint64_t vm_fread_trace_begin(void) { return 0; } void vm_fread_trace_end(uint64_t, size_t, size_t) {} void (*g_sys_fs_read_note)(const char*, int, uint64_t, uint32_t, uint64_t) = nullptr;
void spu_coh_notify_write(uint32_t) {} void spu_lockline_lock(void) {} void spu_lockline_unlock(void) {}
int32_t cellGameBootCheck(uint32_t, uint32_t, uint32_t, uint32_t); int32_t cellGameDataCheck(uint32_t, uint64_t, uint64_t);
int32_t cellGameContentPermit(uint64_t, uint64_t); int32_t cellGameCreateGameData(uint64_t, uint64_t, uint64_t);
void cellGame_set_title_id(const char*); ps3_guest_caller_fn g_ps3_guest_caller = nullptr;
}
static int s_bad;
#define CHECK(c, ...) do { const bool ok_ = (c); printf(ok_ ? "[PASS] " : "[FAIL] "); printf(__VA_ARGS__); printf("\n"); if (!ok_) s_bad++; } while (0)
enum : uint32_t { PATH = 0x100, FDP = 0x500, NP = 0x508, STATB = 0x600, DIRN = 0x700, OUT1 = 0x800, OUT2 = 0x900, SIZEP = 0xA00, BUF = 0x1000 };
static std::string s_root;

static uint32_t call(void (*fn)(ppu_context*), uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0)
{
    ppu_context ctx; memset(&ctx, 0, sizeof ctx); ctx.gpr[3] = a; ctx.gpr[4] = b; ctx.gpr[5] = c; ctx.gpr[6] = d; fn(&ctx); return (uint32_t)ctx.gpr[3];
}
static uint32_t open_guest(const char* guest, uint32_t flags, uint32_t* fd = nullptr)
{
    strcpy((char*)vm_base + PATH, guest); const uint32_t rc = call(cellFsOpen, PATH, flags, FDP);
    if (!rc && fd) { uint32_t v; memcpy(&v, vm_base + FDP, 4); *fd = __builtin_bswap32(v); } return rc;
}
static bool write_guest(const char* guest, const char* text)
{
    uint32_t fd = 0; if (open_guest(guest, CELL_FS_O_RDWR | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &fd)) return false;
    memcpy(vm_base + BUF, text, strlen(text)); const uint32_t w = call(cellFsWrite, fd, BUF, strlen(text), NP), c = call(cellFsClose, fd); return !w && !c;
}
static std::string read_guest(const char* guest)
{
    uint32_t fd = 0; if (open_guest(guest, 0, &fd)) return "(not there)";
    memset(vm_base + BUF, 0, 64); call(cellFsRead, fd, BUF, 32, NP); call(cellFsClose, fd); return (const char*)vm_base + BUF;
}
static void put(const fs::path& p, const char* text) { fs::create_directories(p.parent_path()); if (FILE* f = fopen(p.string().c_str(), "wb")) { fputs(text, f); fclose(f); } }
static std::string where(const char* guest, bool to_write)
{
    char h[1100]; host_path(h, sizeof h, guest, to_write); std::string s = h; for (char& c : s) if (c == '\\') c = '/';
    return s.compare(0, s_root.size() + 1, s_root + "/") ? s : s.substr(s_root.size() + 1);
}
static void path(const char* guest, bool to_write, const char* want)
{
    const std::string s = where(guest, to_write); CHECK(s == want, "%-5s %-52s -> %s", to_write ? "write" : "read", guest, s.c_str());
}
static std::map<std::string, std::string> listing(const fs::path& d)
{
    std::map<std::string, std::string> m;
    for (const auto& e : fs::recursive_directory_iterator(d)) m[e.path().generic_string()] = e.is_directory() ? "folder" : std::to_string(e.file_size()) + " " + std::to_string(e.last_write_time().time_since_epoch().count());
    return m;
}

int main(int argc, char** argv)
{
    setvbuf(stdout, NULL, _IONBF, 0); if (argc < 2) return 2;
    static uint8_t mem[0x40000]; vm_base = mem; ppu_vm_size = sizeof mem;
    s_root = fs::absolute(argv[1]).generic_string(); const fs::path root = s_root, disc = root / "game" / "disc";
    static std::string vfs = disc.string(); ppu_vfs_root = vfs.c_str();
    const std::string cache = (root / "cache" / "shaders" / ".." / "files").string();
    static const char ICON[] = "/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG", DIR[] = "/dev_hdd0/game/BCUS98106GAMEDATA";
    put(disc / "PS3_GAME" / "USRDIR" / "a.psarc", "disc"); put(disc / "game" / "BCUS98106" / "USRDIR" / "b.toc", "update");
    if (argc > 2) { fs::copy_file(argv[2], disc / "PS3_GAME" / "USRDIR" / "c.sdat"); fs::copy_file(argv[2], disc / "game" / "BCUS98106" / "USRDIR" / "c.sdat"); }

    printf("--- without PS3_GAMEDATA_ROOT: beside the saves, too\n");
    path(ICON, true, "./gamedata/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG");
    path("/dev_hdd0/game/BCUS98106/USRDIR/b.toc", false, "game/disc/game/BCUS98106/USRDIR/b.toc");
    printf("--- with PS3_GAMEDATA_ROOT\n");
    _putenv(("PS3_GAMEDATA_ROOT=" + (root / "saves").string()).c_str()); _putenv(("PS3_EDAT_CACHE_DIR=" + cache).c_str());
    const auto before = listing(disc);
    static const struct { const char* guest; const char* host; } k[] = {
        { ICON, "saves/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG" }, { DIR, "saves/dev_hdd0/game/BCUS98106GAMEDATA" },
        { "/dev_hdd0/game/BCUS98106GAMEDATA/USRDIR/x/y.bin", "saves/dev_hdd0/game/BCUS98106GAMEDATA/USRDIR/x/y.bin" },
        { "/dev_hdd0/game/BCUS98106/USRDIR/b.toc", "game/disc/game/BCUS98106/USRDIR/b.toc" }, { "/dev_hdd0/game/BCUS98106", "game/disc/game/BCUS98106" }, { "/dev_hdd0/game/BCUS98106/", "game/disc/game/BCUS98106/" },
        { "/dev_hdd0/game/", "game/disc/game/" }, { "/dev_hdd0/game/OTHER", "game/disc/game/OTHER" }, { "/dev_hdd0/home/00000001/x", "game/disc/home/00000001/x" },
        { "/dev_bdvd/PS3_GAME/USRDIR/a.psarc", "game/disc/PS3_GAME/USRDIR/a.psarc" }, { "/dev_hdd1/cache/T/f", "game/disc/cache/T/f" }, { "/app_home/BCUS98106GAMEDATA/z", "game/disc/BCUS98106GAMEDATA/z" } };
    for (const auto& r : k) { path(r.guest, false, r.host); path(r.guest, true, r.host); }

    printf("--- a title's start, first time\n");
    strcpy((char*)vm_base + DIRN, "BCUS98106GAMEDATA"); cellGame_set_title_id("BCUS98106");
    cellGameBootCheck(0, 0, 0, 0);
    CHECK(cellGameDataCheck(3, DIRN, SIZEP) == 2, "DataCheck: no game data yet");
    uint32_t kb; memcpy(&kb, vm_base + SIZEP, 4); kb = __builtin_bswap32(kb);
    CHECK(kb > 0, "free room: %u KB (of the drive the data goes to)", kb);
    CHECK(cellGameCreateGameData(0x300, OUT1, OUT2) == 0 && !strcmp((char*)vm_base + OUT1, DIR), "CreateGameData -> %s", (char*)vm_base + OUT1);
    CHECK(cellGameContentPermit(OUT1, OUT2) == 0 && !strcmp((char*)vm_base + OUT2, "/dev_hdd0/game/BCUS98106GAMEDATA/USRDIR"), "ContentPermit -> %s", (char*)vm_base + OUT2);
    CHECK(fs::is_directory(root / "saves/dev_hdd0/game/BCUS98106GAMEDATA/USRDIR"), "its folder is there, with the saves");
    CHECK(write_guest(ICON, "picture 1"), "the title writes its picture");
    CHECK(read_guest(ICON) == "picture 1", "and reads it again: %s", read_guest(ICON).c_str());
    strcpy((char*)vm_base + PATH, ICON); CHECK(call(cellFsStat, PATH, STATB) == 0, "stat");
    CHECK(cellGameDataCheck(3, DIRN, SIZEP) == 0 && cellGameContentPermit(OUT1, OUT2) == 0 && write_guest(ICON, "picture 2"), "the second start");
    if (argc > 2) {
        std::string a, b; for (int i = 0; i < 2; i++) { a = read_guest("/dev_bdvd/PS3_GAME/USRDIR/c.sdat"); b = read_guest("/dev_hdd0/game/BCUS98106/USRDIR/c.sdat"); }
        CHECK(a.size() && a == b && a.compare(0, 3, "NPD"), "the encrypted file is read decrypted, from both places: \"%.16s\"", a.c_str());
        size_t n = 0, odd = 0; for (const auto& e : fs::directory_iterator(root / "cache" / "files")) { n++; odd += e.path().extension() != ".dec"; printf("       %s\n", e.path().filename().string().c_str()); }
        CHECK(n == 2 && !odd, "two decrypted copies in the cache folder, nothing half written");
    }
    CHECK(listing(disc) == before, "the game's folder is exactly as before (%zu files and folders)", before.size());

    printf("--- the data of an older version lies with the game\n");
    fs::remove(root / "saves/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG"); fs::remove(root / "saves/dev_hdd0/game/BCUS98106GAMEDATA/USRDIR"); fs::remove(root / "saves/dev_hdd0/game/BCUS98106GAMEDATA");
    put(disc / "game" / "BCUS98106GAMEDATA" / "ICON0.PNG", "old picture"); const auto old = listing(disc);
    CHECK(read_guest(ICON) == "old picture", "read: %s", read_guest(ICON).c_str());
    CHECK(cellGameDataCheck(3, DIRN, SIZEP) == 0, "DataCheck: it is there");
    CHECK(cellGameContentPermit(OUT1, OUT2) == 0 && write_guest(ICON, "new picture") && read_guest(ICON) == "new picture", "written again: %s", read_guest(ICON).c_str());
    CHECK(listing(disc) == old, "the old one stays as it is");

    printf("--- opens that fail\n");
    uint32_t rc = open_guest("/dev_bdvd/nothing", 0); CHECK(rc == 0x80010006u, "not there: 0x%08X (ENOENT)", rc);
#ifdef _WIN32
    put(disc / "locked.bin", "held"); const std::string lp = (disc / "locked.bin").string();
    HANDLE h = CreateFileA(lp.c_str(), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL); ULONGLONG t0 = GetTickCount64();
    rc = open_guest("/dev_bdvd/locked.bin", 0); CHECK(rc == 0x8001000Au, "held by another program: 0x%08X (EBUSY) after %llu ms", rc, GetTickCount64() - t0);
    std::thread let([h] { Sleep(300); CloseHandle(h); }); t0 = GetTickCount64(); const std::string got = read_guest("/dev_bdvd/locked.bin"); let.join();
    CHECK(got == "held", "let go after 300 ms: \"%s\" after %llu ms", got.c_str(), GetTickCount64() - t0);
    char file[1100]; CHECK(ppu_fs_unwritten(file, sizeof file) == 0, "so far nothing the title could not write");
    SetFileAttributesA((root / "saves/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG").string().c_str(), FILE_ATTRIBUTE_READONLY);
    rc = open_guest(ICON, CELL_FS_O_RDWR | CELL_FS_O_CREAT | CELL_FS_O_TRUNC); CHECK(rc == 0x80010029u, "Windows gives no access: 0x%08X (EACCES)", rc);
    const int e = ppu_fs_unwritten(file, sizeof file); CHECK(e == 5 && strstr(file, "saves/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG"), "kept for the player: error %d, %s", e, file);
    SetFileAttributesA((root / "saves/dev_hdd0/game/BCUS98106GAMEDATA/ICON0.PNG").string().c_str(), FILE_ATTRIBUTE_NORMAL);
#endif
    printf(s_bad ? "%d FAILED\n" : "all right\n", s_bad); return s_bad != 0;
}
