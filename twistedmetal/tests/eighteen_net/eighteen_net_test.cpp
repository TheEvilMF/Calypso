// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* 18 drivers: every message that got a new form is written by the title's own code (lifted, with the changes of tools/eighteen.txt) and src/tm_eighteen_net.cpp and read again by the reader, over all places.
 * First the lengths: what each writer adds to the packet and each reader goes on by has to be what the title's table of lengths says (0x0156F100), else the rest of a packet is read as something else.
 * What the bodies call is a stand-in that is written down. eighteen_net_test.py cuts the bodies out of the lift and runs this. */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <vector>
#include <windows.h>
#include "recomp/ppu_recomp.h"
extern "C" { typedef void (*tm_ppu_fn)(void*); }
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); fflush(stdout); throw 1; }
/* the title reads through empty pointers here and there: the first page is zeros */
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x80000000u, ppu_hle_inject_base = 0xD0000000u;
uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { if (a < 0x10000u) return 0; stray("read", a); }
uint16_t (vm_read16)(uint64_t a) { if (a < 0x10000u) return 0; stray("read", a); }
uint32_t (vm_read32)(uint64_t a) { if (a < 0x10000u) return 0; stray("read", a); }
uint64_t (vm_read64)(uint64_t a) { if (a < 0x10000u) return 0; stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { if (a < 0x10000u) return; stray("write", a); }
void (vm_write16)(uint64_t a, uint16_t) { if (a < 0x10000u) return; stray("write", a); }
void (vm_write32)(uint64_t a, uint32_t) { if (a < 0x10000u) return; stray("write", a); }
void (vm_write64)(uint64_t a, uint64_t) { if (a < 0x10000u) return; stray("write", a); }
tm_ppu_fn ppu_lookup_function(uint32_t a);
void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void ps3_indirect_call(ppu_context* c);
}
#include "lifted.inc"
#undef vm_read8
#undef vm_read16
#undef vm_read32
#undef vm_read64
#undef vm_write8
#undef vm_write16
#undef vm_write32
#undef vm_write64
#define vm_read8(a) vm_read8_inl(a)
#define vm_write8(a, v) vm_write8_inl(a, v)
#define vm_read16(a) vm_read16_inl(a)
#define vm_write16(a, v) vm_write16_inl(a, v)
#define vm_read32(a) vm_read32_inl(a)
#define vm_write32(a, v) vm_write32_inl(a, v)
#define vm_read64(a) vm_read64_inl(a)
#define vm_write64(a, v) vm_write64_inl(a, v)
#include "tm_eighteen_net.cpp"

static constexpr uint32_t ME = 0x0156CF30u, STACK = 0x01DF0000u, PACK = 0x01E00000u, PACK2 = 0x01E10000u, CAME = 0x01E20000u, CARS = 0x01E80000u, CAR = 0xA000u, SAFE = 0x01E40000u;
struct Call { uint32_t a; uint32_t r[6]; }; static std::vector<Call> calls; static std::map<uint32_t, uint32_t> answers; static bool cars_there; static uint32_t there; static int bad; static uint32_t looked;
static std::map<uint32_t, void (*)(ppu_context*)> fns; static std::mt19937 dice(18); static uint32_t roll(uint32_t n) { return dice() % n; }
static void stub(uint32_t a, ppu_context* c)
{
    if (a == 0x007230B0u) { const uint32_t m = (uint32_t)c->gpr[3]; calls.push_back({ a, { vm_read32(m), vm_read8(m + 4), vm_read32(m + 0xC), vm_read32(m + 0x38), vm_read32(m + 0x48), vm_read32(vm_read32(m + 0x48)) } }); c->gpr[3] = 0; return; }      /* a packet: whose connection, how, to whom, how long, from where; its head */
    if (calls.size() < 4096) calls.push_back({ a, { (uint32_t)c->gpr[3], (uint32_t)c->gpr[4], (uint32_t)c->gpr[5], (uint32_t)c->gpr[6], (uint32_t)c->gpr[7], (uint32_t)c->gpr[8] } });
    const uint32_t r3 = (uint32_t)c->gpr[3];
    if (a == 0x00962F4Cu) { memcpy(vm_base + r3, vm_base + (uint32_t)c->gpr[4], (uint32_t)c->gpr[5]); return; }      /* memcpy */
    if (a == 0x009A0A24u) { memcpy(vm_base + r3, vm_base + (uint32_t)c->gpr[4], P_ROW); return; }      /* a player copied */
    if ((a == 0x002B8784u || a == 0x002B8E6Cu) && cars_there) { const uint32_t p = (r3 - PLAYERS) / P_ROW; c->gpr[3] = p < DRIVERS ? CARS + CAR * p : 0; return; }
    if (there && (a == 0x002B8140u || a == 0x002B8DE8u)) { const uint32_t p = (r3 - PLAYERS) / P_ROW; const bool in = p < 18 && (there >> p & 1u); c->gpr[3] = a == 0x002B8140u ? (in ? p : ~0ull) : in; return; }
    const auto i = answers.find(a); c->gpr[3] = i == answers.end() ? 0 : i->second;
}
tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = fns.find(a); if (i != fns.end()) return (tm_ppu_fn)i->second; looked = a; return (tm_ppu_fn)+[](ppu_context* c) { stub(looked, c); }; }
void ps3_indirect_call(ppu_context* c) { const uint32_t a = (uint32_t)c->ctr; const auto i = fns.find(a); if (i != fns.end()) i->second(c); else stub(a, c); }
void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { fns[(uint32_t)a] = fn; }
static ppu_context ctx; static uint32_t ran;
static uint32_t run(uint32_t fn, std::initializer_list<uint64_t> args)
{
    ctx = {}; ctx.gpr[1] = STACK; ctx.gpr[2] = 0x00F31AC0u; int i = 3; for (uint64_t x : args) { if (i <= 10) ctx.gpr[i] = x; else vm_write64(STACK + 0x70u + 8u * (i - 11), x); i++; }
    calls.clear(); ran = fn; ctx.ctr = fn; fns.at(fn)(&ctx); drain(&ctx); if ((uint32_t)ctx.gpr[1] != STACK) stray("the stack is not where it was", ctx.gpr[1]); return (uint32_t)ctx.gpr[3];
}
static void say(bool ok, const char* what, long long n = 0) { printf("%s %s", ok ? "ok  " : "BAD ", what); if (n) printf(": %lld", n); printf("\n"); fflush(stdout); bad += !ok; }

static std::vector<uint8_t> image; static constexpr uint32_t LOW = 0x02000000u, HIGH = 0x7F400000u, HIGHS = 0x00400000u;
static std::map<uint32_t, uint32_t> stales;      /* function -> where: it wrote to a table that has moved */
static void stale(uint32_t p) { for (const auto& m : MOVED) if (m[0] < p + 4096 && m[1] > p) { const uint32_t a = std::max(m[0], p), b = std::min(m[1], p + 4096); if (memcmp(vm_base + a, image.data() + a, b - a)) for (uint32_t i = a; i < b; i++) if (vm_base[i] != image[i]) { stales.emplace(ran, i); break; } } }
static void fresh()      /* the title as its file has it, nothing in the moved tables */
{
    static std::vector<void*> page(1 << 14); for (int high = 0; high < 2; high++) for (;;) {      /* only the pages somebody wrote to */
        ULONG_PTR n = page.size(); ULONG size; if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, vm_base + (high ? HIGH : 0), high ? HIGHS : LOW, page.data(), &n, &size)) stray("GetWriteWatch", GetLastError());
        if (!high) for (ULONG_PTR i = 0; i < n; i++) stale((uint32_t)((uint8_t*)page[i] - vm_base));
        for (ULONG_PTR i = 0; i < n; i++) if (high) memset(page[i], 0, 4096); else memcpy(page[i], image.data() + ((uint8_t*)page[i] - vm_base), 4096);
        if (!n) break; if (n < page.size()) { n = page.size(); GetWriteWatch(WRITE_WATCH_FLAG_RESET, vm_base + (high ? HIGH : 0), high ? HIGHS : LOW, page.data(), &n, &size); break; } }
    answers.clear(); cars_there = false;
    vm_write32(NET + UDP, PACK); vm_write32(NET + 0x64060u, PACK); vm_write32(NET + RELIABLE, PACK2); vm_write32(NET + 0x64064u, PACK2); vm_write32(NET + READ, CAME);
    for (uint32_t p = 0; p < PLACES; p++) { vm_write32(player(p), SAFE); vm_write32(player(p) + P_TEAM, p % 2); vm_write32(player(p) + P_STATE, p); }
    for (uint32_t i = 0; i < 64; i++) vm_write32(SAFE + 4 * i, SAFE + 0x400u); for (uint32_t i = 0; i < 64; i++) vm_write32(SAFE + 0x400u + 4 * i, 0xF00D0000u + 4 * i);
    for (uint32_t i = 0; i < PLACES; i++) { vm_write32(CLIENTS + C_ROW * i, i); vm_write8(OWNER + i, i); vm_write8(TM_AT_PLACES_OF + 4 * i, i); for (uint32_t k = 1; k < 4; k++) vm_write8(TM_AT_PLACES_OF + 4 * i + k, 0xFF); }
    vm_write32(ME, 1); vm_write32(0x0156CF24u, 6); vm_write32(0x0156CEDCu, 18); vm_write8(MODE, 1);
}
static uint32_t length(uint32_t at)
{
    const uint32_t c = vm_read8(at); return c == 4 ? ((vm_read8(at + 1) & 7u) * 5 + 0x25u) & ~3u : c == 0x3D ? (vm_read8(at + 2) * 5u + 0x25u) & ~3u : c == 0x5F ? (uint32_t)((int16_t)vm_read16(at + 2) + 8) & ~3u : vm_read32(0x0156F100u + 4 * c);
}
/* what the writer has put into the packet goes to the other PC; false: nothing, or not this message alone */
static bool sent(uint32_t code, bool reliable, uint32_t& n)
{
    const uint32_t from = reliable ? PACK2 : PACK, to = vm_read32(NET + (reliable ? RELIABLE : UDP)); n = to - from; if (!n || vm_read8(from) != code) return false; memcpy(vm_base + CAME, vm_base + from, n); return true;
}
static bool reads(uint32_t code, uint32_t n) { vm_write32(NET + READ, CAME); run(READERS[code], { NET }); return vm_read32(NET + READ) == CAME + n; }
static bool empty(uint32_t c) { return c == 0 || c == 0x56 || c == 0x71 || c == 0x86 || c == 0x91; }
#define TRY(what, ...) try { __VA_ARGS__ } catch (...) { say(false, what " broke off"); }

static void lengths()
{
    int n = 0, wrong = 0; for (uint32_t c = 1; c < 0xA0; c++) for (int k = 0; k < 6; k++) { if (empty(c)) continue; fresh(); run(0x00258DD4u, { NET });
        vm_write32(NET + 0x64068u, 1 + roll(17)); if (k & 1) cars_there = true; if (k & 2) answers[0x0025773Cu] = answers[0x002543E8u] = 1; if (k & 4) vm_write8(REPLAY, 1);
        for (uint32_t i = 0; i < 0x600; i++) vm_write8(CAME + i, k ? dice() : 0); vm_write8(CAME, c); if (c == 0x3D) vm_write8(CAME + 2, roll(8)); if (c == 0x5F) vm_write16(CAME + 2, roll(200)); if (c == 4) vm_write8(CAME + 1, roll(18) << 3 | roll(8)); if (c == 0x26 || c == 0x43) vm_write8(CAME + 1, roll(18) << 1 | roll(2)); if (c == 0x68) vm_write8(CAME + 2, roll(18));
        const uint32_t want = length(CAME); vm_write32(NET + READ, CAME);
        try { run(READERS[c], { NET }); } catch (...) { printf("     (message %02X, round %d)\n", c, k); wrong++; continue; }
        n++; if (vm_read32(NET + READ) != CAME + want) { if (wrong++ < 20) printf("     message %02X: the reader goes on by %X, its length is %X\n", c, vm_read32(NET + READ) - CAME, want); } }
    say(!wrong, "each reader goes on by the message's length", n);
    n = wrong = 0; int none = 0; std::map<uint32_t, int> wrote; for (const auto& w : WRITERS) for (int k = 0; k < 24; k++) { if (w.a == 0x00261700u || w.a == 0x0026187Cu || w.a == 0x00262410u || w.a == 0x002627A8u || w.a == 0x002622F0u || w.a == 0x0026268Cu || w.a == 0x0026E8C0u || w.a == 0x0026CDCCu || w.a == 0x00262BA4u || w.a == 0x0026CF3Cu || (w.a == 0x0026EF28u && k > 11)) break; /* they take a record or a number of another kind: above */ fresh(); run(0x00258DD4u, { NET }); if (k & 1) cars_there = true; if (k & 2) answers[0x0025773Cu] = answers[0x002543E8u] = 1; vm_write8(MODE, k % 9);
        answers[0x00218118u] = SAFE + 0x800u; const uint32_t p = roll(DRIVERS); vm_write32(player(p) + 0x104u, CARS + CAR * p);
        /* r3 the session, then a place or a number; pointers would be another matter: a page of zeros */
        try { run(w.a, { NET, k < 12 ? p : SAFE + 0x1000u, k < 12 ? roll(18) : p, roll(18), roll(18), roll(18), roll(4), roll(4), 0, 0 }); } catch (...) { wrong++; printf("     (writer %06X)\n", w.a); continue; }
        for (int r = 0; r < 2; r++) { const uint32_t from = r ? PACK2 : PACK, to = vm_read32(NET + (r ? RELIABLE : UDP)); uint32_t at = from; while (at < to) { const uint32_t l = length(at); wrote[vm_read8(at)]++; n++; if (!l) break; at += l; }
            if (at != to) { if (wrong++ < 20) printf("     writer %06X, message %02X: %X bytes, the walk by the lengths ends at %X\n", w.a, vm_read8(from), to - from, at - from); } } }
    say(!wrong, "each writer's messages have their length", n); printf("     messages that were written: %zu of", wrote.size()); std::map<uint32_t, int> all; for (const auto& w : WRITERS) all[w.code]++; printf(" %zu; not:", all.size()); for (const auto& [c, _] : all) if (!wrote[c]) printf(" %02X", c); printf("\n");
}

static void asked()      /* 62: a guest asks the host for a captive; the host takes it from 7F608218 (002682E0) */
{
    int wrong = 0, n = 0; for (uint32_t it = 0; it < 8; it++) for (uint32_t who = 0; who < DRIVERS; who++) for (int state = 0; state < 6; state++) {
        fresh(); run(0x00258DD4u, { NET }); uint32_t l; run(0x0026E6B8u, { NET, it, 0, who }); if (!sent(0x62, false, l) || l != 4) { wrong++; continue; }
        vm_write32(NET + 0x64068u, who); vm_write32(player(who) + 0x104u, SAFE); vm_write32(player(who) + 0x170u, 0xC); vm_write32(player(0) + 0x170u, 0xC); vm_write8(SAFE + 0x834u, state);
        answers[0x0025773Cu] = answers[0x000D2BF4u] = 1; answers[0x00218118u] = SAFE + 0x800u; if (!reads(0x62, l)) wrong++; n++;
        for (uint32_t i = 0; i < 16; i++) { const bool his = i == it && (state == 1 || state == 2); wrong += vm_read8(0x7F608218u + 2 * i) != his || (his && vm_read8(0x7F608219u + 2 * i) != who) || vm_read16(NET + 0x62FE8u + 2 * i); } }
    say(!wrong, "62: a guest's captive is where the host looks for him, for each captive and each place", n);
}

static void seats()      /* 05 */
{
    int wrong = 0, n = 0; for (int k = 0; k < 400; k++) { fresh(); int8_t o[19], s[19]; for (uint32_t p = 0; p < PLACES; p++) { o[p] = k < 19 ? (int8_t)((p + k) % 19) : (int8_t)((int)roll(20) - 1); s[p] = o[p] < 0 ? (roll(3) ? -1 : 1) : (int8_t)roll(2); vm_write8(OWNER + p, o[p]); vm_write8(SEAT + p, s[p]); }
        uint32_t l; run(0x0025F4D4u, { NET }); if (!sent(5, false, l) || l != 0x14) { wrong++; continue; }
        for (uint32_t p = 0; p < PLACES; p++) { vm_write8(OWNER + p, 0xFF); vm_write8(SEAT + p, 0xFF); vm_write8(READY + p, 1); }
        if (!reads(5, l)) wrong++; size_t taken = 0; for (uint32_t p = 0; p < PLACES; p++) { n++; wrong += (int8_t)vm_read8(OWNER + p) != o[p] || (int8_t)vm_read8(SEAT + p) != s[p]; if (o[p] >= 0) { bool there = false; for (const Call& c : calls) there |= c.a == 0x002AFB24u && c.r[1] == (uint32_t)o[p] && c.r[2] == p && c.r[3] == (uint32_t)s[p]; wrong += !there; taken++; } }
        for (const Call& c : calls) taken -= c.a == 0x002AFB24u; wrong += taken != 0;
        for (uint32_t p = 0; p < PLACES; p++) vm_write32(player(p) + P_STATE, 0); if (!reads(5, l)) wrong++; for (const Call& c : calls) wrong += c.a == 0x002AFB24u || c.a == 0x002AB654u;      /* the same again: nothing happens */
        answers[0x002543E8u] = 1; vm_write8(OWNER, 0x55); reads(5, l); wrong += vm_read8(OWNER) != 0x55; }
    say(!wrong, "05: 19 places, every PC, one or two players at each; again: nobody moves; a host does not listen", n);
}
#if __has_include("tm_who_sits.h")
#include "tm_who_sits.h"
static void late_word()      /* 14 with seat FF from the PC that drives the bots, then the host's 05 */
{
    int wrong = 0, n = 0; for (uint32_t p = 0; p < DRIVERS; p++) for (uint32_t who = 0; who < 3; who++) for (int person = 0; person < 2; person++) {      /* the place is a bot's or already a person's: me (1), or another one */
        fresh(); for (uint32_t i = 0; i < PLACES; i++) { vm_write8(OWNER + i, 0xFF); vm_write8(SEAT + i, 0xFF); } if (person) { vm_write8(OWNER + p, who); vm_write8(SEAT + p, 0); }
        uint32_t l; run(0x0025F4D4u, { NET }); if (!sent(5, false, l)) { wrong++; continue; } std::vector<uint8_t> five(vm_base + CAME, vm_base + CAME + l);
        for (uint32_t i = 0; i < 0x34; i++) vm_write8(CAME + i, dice()); vm_write8(CAME, 0x14); vm_write8(CAME + 1, 0xFF); vm_write8(CAME + 2, p << 3); vm_write32(NET + READ, CAME); vm_write32(NET + 0x64068u, 5);
        calls.clear(); ctx = {}; ctx.gpr[1] = STACK; ctx.gpr[2] = 0x00F31AC0u; ctx.gpr[3] = NET; tm_who_sits(&ctx, fns.at(READERS[0x14])); drain(&ctx); n++;
        wrong += vm_read32(NET + READ) != CAME + 0x34u; wrong += (int8_t)vm_read8(OWNER + p) != (person ? (int)who : -1); if (person) wrong += (int8_t)vm_read8(SEAT + p) != 0 || !calls.empty();      /* his record is as it was */
        memcpy(vm_base + CAME, five.data(), l); if (!reads(5, l)) wrong++; for (const Call& c : calls) wrong += c.a == 0x002AFB24u || c.a == 0x002AB654u; }      /* and he is not hooked up again */
    say(!wrong, "14: a late word about a bot changes nothing where a person sits, a bot's place has no player", n);
}
#endif
static void masks()      /* 0A */
{
    int wrong = 0, n = 0; for (uint32_t me = 0; me < PLACES; me++) for (uint32_t p = 0; p < DRIVERS; p++) { fresh(); vm_write32(ME, me); vm_write32(player(p) + 0x104u, CARS + CAR * p); const uint32_t a = roll(1 << 19) | 1u << 18, b = roll(1 << 19) | 1u << 16; vm_write32(TM_AT_HEARS + 4 * me, a); vm_write32(TM_AT_HEARS + 0x80u + 4 * me, b);
        uint32_t l; run(0x00265318u, { NET, p }); if (!sent(0x0A, false, l) || l != 0x20) { wrong++; continue; }
        for (uint32_t i = 0; i < PLACES; i++) { vm_write32(TM_AT_HEARS + 4 * i, 0); vm_write32(TM_AT_HEARS + 0x80u + 4 * i, 0); } vm_write32(NET + 0x64068u, me); vm_write32(ME, (me + 1) % 19); vm_write8(TM_AT_PLACES_OF + 4 * me, p); if (!reads(0x0A, l)) wrong++; n++;
        for (uint32_t i = 0; i < PLACES; i++) wrong += vm_read32(TM_AT_HEARS + 4 * i) != (i == me ? a : 0) || vm_read32(TM_AT_HEARS + 0x80u + 4 * i) != (i == me ? b : 0); if (wrong && wrong < 9) printf("     0A: PC %u: %X %X, not %X %X; read %X of %X\n", me, vm_read32(TM_AT_HEARS + 4 * me), vm_read32(TM_AT_HEARS + 0x80u + 4 * me), a, b, vm_read32(NET + READ) - CAME, l); }
    say(!wrong, "0A: whom he hears and whose pictures he takes, 19 PCs", n);
}
static uint8_t s_sky, s_sky_heard; uint8_t tm_sky_record() { return s_sky; } void tm_sky_record(uint8_t b) { s_sky_heard = b; }      /* tm_sky.cpp: time of day and weather, the byte behind the last bot */
static uint8_t s_lock, s_lock_heard; uint8_t tm_lock_record() { return s_lock; } void tm_lock_record(uint8_t b) { s_lock_heard = b & 8u; }      /* tm_lock.cpp: a bit in the same byte */
static void rules()      /* 0B */
{
    int wrong = 0, n = 0; for (int k = 0; k < 200; k++) { fresh(); uint8_t t[18]; for (uint32_t p = 0; p < DRIVERS; p++) { t[p] = roll(5); vm_write32(player(p) + P_TEAM, t[p]); vm_write8(TEAMS + p, 9); } const uint8_t bot = 16 + roll(2); vm_write8(TM_AT_LAST_BOT, bot); s_sky = (uint8_t)roll(256) & 0xF3u; s_sky_heard = (uint8_t)~s_sky; s_lock = (uint8_t)(roll(2) * 8u); s_lock_heard = (uint8_t)(s_lock ^ 8u);
        uint32_t l; run(0x0025C99Cu, { NET, roll(19) }); if (!sent(0x0B, true, l) || l != 0x78) { if (wrong++ < 3) printf("     0B: %X bytes\n", l); continue; } for (uint32_t p = 0; p < DRIVERS; p++) { wrong += vm_read8(TEAMS + p) != t[p]; vm_write8(TEAMS + p, 7); vm_write32(player(p) + P_TEAM, 6); } vm_write8(TM_AT_LAST_BOT, 0);
        if (!reads(0x0B, l) && wrong++ < 3) printf("     0B: read %X\n", vm_read32(NET + READ) - CAME); n++; for (uint32_t p = 0; p < DRIVERS; p++) if (vm_read8(TEAMS + p) != t[p] && wrong++ < 6) printf("     0B: place %u team %u, not %u\n", p, vm_read8(TEAMS + p), t[p]); wrong += vm_read8(TM_AT_LAST_BOT) != bot;
        if (s_lock_heard != s_lock && wrong++ < 6) printf("     0B: vehicle and sidearm locked %u, not %u\n", s_lock_heard, s_lock);
#if __has_include("tm_sky.h")
        if (s_sky_heard != s_sky && wrong++ < 6) printf("     0B: weather %02X, not %02X\n", s_sky_heard, s_sky);
#endif
       
        if (vm_read8(CAME + 1) & 0x10u) { int told = 0; for (const Call& c : calls) if (c.a >= 0xF00D0000u && c.r[0] >= PLAYERS && c.r[0] < player(DRIVERS)) { const uint32_t p = (c.r[0] - PLAYERS) / P_ROW; told++; wrong += c.r[1] != t[p]; } if (told != 18 && wrong++ < 6) printf("     0B: %d places were told\n", told); } }
    say(!wrong, "0B: the teams of 18 and the last bot", n);
}
static void evens()      /* 2D, and the two even teams of 17 and 18 people */
{
    int wrong = 0, n = 0; for (int k = 0; k < 300; k++) { fresh(); uint8_t t[18]; for (uint32_t p = 0; p < DRIVERS; p++) { t[p] = roll(3); if (p < 16) vm_write32(0x01652030u + 4 * p, t[p]); vm_write32(player(p) + P_TEAM, t[p]); } if (k & 1) { vm_write32(player(17) + P_STATE, 0xFFFFFFFFu); t[17] = 2; }
        uint32_t l; run(0x0026D150u, { NET }); if (!sent(0x2D, false, l) || l != 8) { wrong++; continue; } for (uint32_t p = 0; p < 16; p++) vm_write32(0x01652030u + 4 * p, 7); if (!reads(0x2D, l)) wrong++; uint32_t told = 0; n++;
        for (const Call& c : calls) if (c.a >= 0xF00D0000u) { const uint32_t p = (c.r[0] - PLAYERS) / P_ROW; if (p < 18 && c.r[1] == t[p]) told |= 1u << p; else wrong++; } if (told != 0x3FFFF && wrong++ < 4) printf("     2D: told %X\n", told); for (uint32_t p = 0; p < 16; p++) wrong += vm_read32(0x01652030u + 4 * p) != t[p]; }
    say(!wrong, "2D: the teams the host has made, 18 places", n); wrong = n = 0;
    for (int k = 0; k < 400; k++) { fresh(); const uint32_t people = 2 + roll(17); vm_write8(MODE, 3 + roll(6)); vm_write8(0x016519EDu, 2); answers[0x002543E8u] = answers[0x002B8DE8u] = 1; answers[0x002B8140u] = 1; std::vector<uint32_t> at; for (uint32_t p = 0; p < DRIVERS; p++) at.push_back(p); std::shuffle(at.begin(), at.end(), dice); there = 0; for (uint32_t i = 0; i < people; i++) there |= 1u << at[i];
        float total = 0; for (uint32_t p = 0; p < DRIVERS; p++) { vm_write32(player(p) + 8, p < 4 && k % 3 == 0 ? 100 + p / 2 : 200 + p); const float s = (float)roll(100); real(player(p) + 0x10Cu, s); } run(0x002B72E0u, { WORLD }); uint32_t in[2] = {}, told = 0; float sum[2] = {}; uint32_t of[18];
        for (const Call& c : calls) if (c.a >= 0xF00D0000u) { const uint32_t p = (c.r[0] - PLAYERS) / P_ROW; if (p > 17 || c.r[1] > 1) { wrong++; continue; } told |= 1u << p; of[p] = c.r[1]; in[c.r[1]]++; sum[c.r[1]] += real(player(p) + 0x10Cu); } n++; (void)total;
        if (told != there && wrong++ < 6) printf("     even teams: %u people, %X were told, %X are there\n", people, told, there); if ((in[0] > in[1] ? in[0] - in[1] : in[1] - in[0]) > (k % 3 ? 1u : 2u) && wrong++ < 6) printf("     even teams: %u people, %u and %u\n", people, in[0], in[1]);
        if (!(k % 3)) for (uint32_t p = 0; p < 4; p += 2) if ((there >> p & 3u) == 3u && of[p] != of[p + 1]) wrong++; uint32_t l; if (!sent(0x2D, false, l)) wrong++; there = 0; }
    say(!wrong, "two even teams from 2 to 18 people, who came together stays together", n);
}
static void kicks()      /* 13, 14 */
{
    int wrong = 0, n = 0; for (uint32_t pc = 0; pc < PLACES; pc++) for (uint32_t p = 0; p < DRIVERS; p++) { fresh(); vm_write32(0x01220AD0u, 1u << pc); vm_write32(0x01220AD4u, 1u << p); uint32_t l; run(0x0025CF90u, { NET }); if (!sent(0x13, true, l) || l != 0x10) { wrong++; continue; }
        for (uint32_t me = 0; me < PLACES; me++) { vm_write32(ME, me); vm_write8(0x0156CF0Eu, 0); if (!reads(0x13, l)) wrong++; n++; uint32_t out = 0; for (const Call& c : calls) if (c.a == 0x002B7BE4u) out |= 1u << (c.r[1] & 31u); wrong += out != 1u << p || vm_read8(0x0156CF0Eu) != (me == pc); } }
    say(!wrong, "13: thrown out: every place of every PC, and only he goes", n); wrong = n = 0;
    for (uint32_t pc = 0; pc < PLACES; pc++) for (uint32_t p = 0; p < DRIVERS; p++) for (uint32_t seat = 0; seat < 2; seat++) { fresh(); vm_write32(player(p) + 0x104u, CARS + CAR * p); vm_write8(player(p) + 0x175u, seat); answers[0x002B8E24u] = answers[0x002B8DE8u] = 1; uint32_t l; run(0x0025CD30u, { NET, p }); if (!sent(0x14, true, l) || l != 0x34) { if (wrong++ < 3) printf("     14: %X bytes\n", l); continue; }
        vm_write8(OWNER + p, 0xFF); vm_write8(SEAT + p, 0xFF); vm_write32(player(p) + P_STATE, 0xFFFFFFFFu); vm_write32(NET + 0x64068u, pc); if (!reads(0x14, l)) wrong++; n++; bool there = false; for (const Call& c : calls) there |= c.a == 0x002AFB24u && c.r[1] == pc && c.r[2] == p && c.r[3] == seat;
        if ((!there || vm_read8(OWNER + p) != pc || vm_read8(SEAT + p) != seat || vm_read8(TM_AT_PLACES_OF + 4 * pc + seat) != p) && wrong++ < 5) printf("     14: PC %u place %u seat %u: %d %d %d, there %d\n", pc, p, seat, (int8_t)vm_read8(OWNER + p), (int8_t)vm_read8(SEAT + p), (int8_t)vm_read8(TM_AT_PLACES_OF + 4 * pc + seat), there); }
    say(!wrong, "14: who somebody is: 19 PCs, 18 places, two at a PC", n);
}
static void hurt()      /* 29, 74 */
{
    int wrong = 0, n = 0; for (uint32_t who = 0; who < DRIVERS; who++) for (int k = 0; k < 20; k++) { fresh(); uint8_t v[18]; for (uint32_t q = 0; q < DRIVERS; q++) vm_write8(HURT + H_ROW * who + q, v[q] = roll(16)); uint32_t l; run(0x0026CDCCu, { NET, who }); if (!sent(0x29, true, l) || l != 0x10) { wrong++; continue; }
        for (uint32_t i = 0; i < 0x280; i++) vm_write8(HURT + i, 0xEE); if (!reads(0x29, l)) wrong++; for (uint32_t i = 0; i < 0x280; i++) wrong += vm_read8(HURT + i) != (i / H_ROW == who && i % H_ROW < 18 ? v[i % H_ROW] : 0xEE); n++; wrong += calls.empty() || calls.back().a != 0x002A2584u || calls.back().r[1] != who; }
    say(!wrong, "29: who hurt whom, 18 x 18", n); wrong = n = 0;
    for (uint32_t a = 0; a < DRIVERS; a++) for (uint32_t b = 0; b < DRIVERS; b++) { fresh(); cars_there = true; float f[3]; for (int i = 0; i < 3; i++) real(SAFE + 0x1000u + 4 * i, f[i] = ((int)roll(60000) - 30000) * 0.25f); uint32_t l; if (!run(0x0026E8C0u, { NET, a, b, SAFE + 0x1000u })) wrong++; if (!sent(0x74, false, l) || l != 0xC) { wrong++; continue; }
        if (run(0x0026E8C0u, { NET, a, b, SAFE + 0x1000u })) wrong++; if (!reads(0x74, l)) wrong++; n++; const uint32_t row = PAIRS + 0x20u * b; wrong += vm_read32(row) != CARS + CAR * b || vm_read32(row + 4) != CARS + CAR * a; for (int i = 0; i < 3; i++) wrong += real(row + 0x10u + 4 * i) != f[i]; }
    say(!wrong, "74: every place with every place", n);
}
/* points: a row of 18 entries, by what is carried: f32, 3 x u8, 8 x u8 */
struct Entry { float f; uint8_t a[3], b[8]; };
static Entry put(uint32_t e, bool whole = false) { Entry x; x.f = whole ? (float)roll(60000) : roll(1 << 20) / 16.0f; real(e, x.f); for (int i = 0; i < 3; i++) vm_write8(e + 8 + i, x.a[i] = dice()); for (int i = 0; i < 8; i++) vm_write8(e + 0xC + i, x.b[i] = dice()); return x; }
static void clear(uint32_t e) { for (uint32_t i = 0; i < 0x14; i++) vm_write8(e + i, 0); }
static int differs(uint32_t e, const Entry& x, bool first) { int w = 0; if (first) { w += real(e) != x.f; for (int i = 0; i < 3; i++) w += vm_read8(e + 8 + i) != x.a[i]; } else for (int i = 0; i < 8; i++) w += vm_read8(e + 0xC + i) != x.b[i]; return w; }
static void in_turn(uint32_t code, uint32_t writer, uint32_t size, bool first)      /* 26, 43 */
{
    int wrong = 0, n = 0; for (uint32_t turn = 0; turn < DRIVERS; turn++) for (int teams = 0; teams < 2; teams++) { fresh(); vm_write32(TURN, turn); Entry x[2][18]; const auto at = [&](uint32_t set, uint32_t k, uint32_t q) { return teams ? by_team(set, k, q) : by_player(set, (turn + k) % DRIVERS, q); };
        for (uint32_t k = 0; k < 2; k++) for (uint32_t q = 0; q < DRIVERS; q++) x[k][q] = put(at(1, k, q)); uint32_t l; run(writer, { NET, !teams }); if (!sent(code, false, l) || l != size) { wrong++; continue; }
        memset(vm_base + HIGH + 0x30000u, 0, 0x30000u); for (int s = 0; s < 2; s++) for (uint32_t i = 0; i < SET; i++) vm_write8(SCORES + SET * s + i, 0); if (!reads(code, l)) wrong++;
        for (uint32_t set = 0; set < 2; set++) for (uint32_t k = 0; k < 2; k++) for (uint32_t q = 0; q < DRIVERS; q++) { n++; const int w = differs(at(set, k, q), x[k][q], first); if (w && wrong < 6) printf("     %02X turn %u teams %d set %u row %u opponent %u\n", code, turn, teams, set, k, q); wrong += w; } }
    char t[80]; snprintf(t, sizeof t, "%02X: points by opponent, players in turn and teams, both sets", code); say(!wrong, t, n);
}
static void by_owner(uint32_t code, uint32_t writer, uint32_t size, bool first)      /* 0D, 35 */
{
    int wrong = 0, n = 0; for (uint32_t p = 0; p < DRIVERS; p++) for (int kept = 0; kept < 2; kept++) for (int k = 0; k < 4; k++) { fresh(); if (kept) { vm_write8(MODE, 4); answers[0x0025773Cu] = 1; } Entry x[18], old[18]; for (uint32_t i = 0; i < PLACES; i++) vm_write32(player(i) + P_TEAM, roll(2));
        for (uint32_t q = 0; q < DRIVERS; q++) x[q] = put(by_player(0, p, q)); uint32_t l; run(writer, { NET, p, SCORES + S_ROW * p }); if (!sent(code, false, l) || l != size) { wrong++; if (wrong < 4) printf("     %02X place %u: nothing written (%X)\n", code, p, l); continue; }
        for (uint32_t q = 0; q < DRIVERS; q++) { clear(by_player(0, p, q)); old[q] = put(by_player(0, p, q)); } if (!reads(code, l)) wrong++;
        float f[2] = {}; uint8_t s[2][11] = {}; const uint32_t mine = vm_read32(player(p) + P_TEAM);
        for (uint32_t q = 0; q < DRIVERS; q++) { n++; const int w = differs(by_player(0, p, q), x[q], first); if (w && wrong < 6) printf("     %02X place %u opponent %u kept %d\n", code, p, q, kept); wrong += w; const uint32_t t = vm_read32(player(q) + P_TEAM); f[t] += x[q].f - old[q].f; for (int i = 0; i < 3; i++) s[t][i] += x[q].a[i] - old[q].a[i]; for (int i = 0; i < 8; i++) s[t][3 + i] += x[q].b[i] - old[q].b[i]; }
        for (uint32_t t = 0; t < 2; t++) { const uint32_t e = SUMS + 0x48u * mine + BY_ROW * t; int w = 0; if (first) { w += real(e) != (kept ? f[t] : 0); for (int i = 0; i < 3; i++) w += vm_read8(e + 8 + i) != (kept ? s[t][i] : 0); } else for (int i = 0; i < 8; i++) w += vm_read8(e + 0xC + i) != (kept ? s[t][3 + i] : 0);
            if (w && wrong < 6) printf("     %02X place %u kept %d: the team's sum against %u is %g, not %g\n", code, p, kept, t, real(e), f[t]); wrong += w; } }
    char t[90]; snprintf(t, sizeof t, "%02X: a player's points by opponent, and what is added to the teams' sums", code); say(!wrong, t, n);
}
static void of_teams(uint32_t code, uint32_t writer, uint32_t size, bool first, uint32_t team)
{
    int wrong = 0, n = 0; for (int k = 0; k < 40; k++) { fresh(); Entry x[18]; const uint32_t record = TEAM + S_ROW * (WAS + team); for (uint32_t q = 0; q < DRIVERS; q++) x[q] = put(by_team(0, team, q), true); uint32_t l; run(writer, { NET, record }); if (!sent(code, false, l) || l != size) { wrong++; continue; }
        for (uint32_t q = 0; q < DRIVERS; q++) clear(by_team(0, team, q)); if (!reads(code, l)) wrong++; for (uint32_t q = 0; q < DRIVERS; q++) { n++; const int w = differs(by_team(0, team, q), x[q], first); if (w && wrong < 6) printf("     %02X opponent %u: %g, not %g\n", code, q, real(by_team(0, team, q)), x[q].f); wrong += w; } }
    char t[80]; snprintf(t, sizeof t, "%02X: a team's points by opponent", code); say(!wrong, t, n);
}
static void captives()      /* 63 */
{
    int wrong = 0, n = 0; for (uint32_t c = 0; c < 8; c++) for (int k = 0; k < 40; k++) { fresh(); cars_there = true; answers[0x00218118u] = SAFE + 0x800u; int v[18]; for (uint32_t p = 0; p < DRIVERS; p++) vm_write32(CARS + CAR * p + 0x4204u, v[p] = (int)roll(100) - 1); const uint32_t r = 0x0160A864u + 0x1Cu * c; const int a = (int)roll(20) - 1, b = (int)roll(20) - 1; vm_write8(r, a); vm_write8(r + 1, b); const int h = (int)roll(20) - 1; vm_write8(SAFE + 0x838u, h);
        uint32_t l; run(0x00262BA4u, { NET, c }); if (!sent(0x63, false, l) || l != 0x1C) { wrong++; continue; } for (uint32_t p = 0; p < DRIVERS; p++) vm_write32(CARS + CAR * p + 0x4204u, 0x77); vm_write8(r, 0x66); vm_write8(r + 1, 0x66); if (!reads(0x63, l)) wrong++; n++;
        const uint32_t kept = NET + 0x63008u + 0x13u * c; for (uint32_t p = 0; p < DRIVERS; p++) wrong += (p < 16 ? (int8_t)vm_read8(kept + p) : (int)vm_read32(CARS + CAR * p + 0x4204u)) != v[p]; wrong += (int8_t)vm_read8(r) != a || (int8_t)vm_read8(r + 1) != b || (int8_t)vm_read8(r + 2) != h;
        if (wrong && wrong < 6) printf("     63: captive %u: %d %d %d, not %d %d %d\n", c, (int8_t)vm_read8(r), (int8_t)vm_read8(r + 1), (int8_t)vm_read8(r + 2), a, b, h); }
    say(!wrong, "63: a captive: who has him (-1 to 18), what 18 cars did to him", n);
}
static void lists()      /* 7C, 7E, 79, 7A, 7B, 6A, 6F */
{
    constexpr uint32_t AWARD = 0x01656C9Cu; int wrong = 0, n = 0; for (int k = 0; k < 60; k++) { fresh(); vm_write8(MODE, 5); uint8_t v[18]; for (uint32_t p = 0; p < DRIVERS; p++) vm_write8(AWARD + 0x13u + 0x20u * p, v[p] = dice()); uint32_t l; run(0x00262218u, { NET }); if (!sent(0x7C, false, l) || l != 0x18) { wrong++; continue; } for (uint32_t p = 0; p < DRIVERS; p++) vm_write8(AWARD + 0x13u + 0x20u * p, 0); if (!reads(0x7C, l)) wrong++; for (uint32_t p = 0; p < DRIVERS; p++) { n++; wrong += vm_read8(AWARD + 0x13u + 0x20u * p) != v[p]; } }
    say(!wrong, "7C: 18 places", n); wrong = n = 0;
    for (uint32_t killer = 0; killer < DRIVERS; killer++) for (int k = 0; k < 20; k++) { fresh(); cars_there = true; for (uint32_t p = 0; p < PLACES; p++) vm_write32(player(p) + P_TEAM, 1); const uint32_t m = roll(1 << 18); vm_write32(NET + 0x22A0u, m); uint32_t l; run(0x0026ECB0u, { NET, killer }); if (!sent(0x7E, true, l) || l != 8) { wrong++; continue; } for (uint32_t p = 0; p < PLACES; p++) vm_write8(AWARD + 0xEu + 0x20u * p, 10); if (!reads(0x7E, l)) wrong++;
        for (uint32_t p = 0; p < DRIVERS; p++) { n++; const int want = 10 + ((m >> p & 1u) && p != killer); if (vm_read8(AWARD + 0xEu + 0x20u * p) != want && wrong++ < 4) printf("     7E: killer %u, mask %X, place %u: %d\n", killer, m, p, vm_read8(AWARD + 0xEu + 0x20u * p)); } wrong += vm_read8(AWARD + 0xDu + 0x20u * killer) != 1; }
    say(!wrong, "7E: who helped, a mask of 18", n); wrong = n = 0;
    const struct { uint32_t code, mode, size; std::vector<uint32_t> bytes; } M[] = { { 0x79, 1, 8, { 0, 1, 2, 3, 8, 9 } }, { 0x7A, 6, 0xC, { 4, 5, 6, 7, 10, 11, 12, 13, 14 } }, { 0x7B, 5, 0x10, { 4, 5, 6, 7, 15, 16, 17, 18, 20, 21, 22, 23 } } };
    for (const auto& m : M) for (uint32_t p = 0; p < DRIVERS; p++) for (int k = 0; k < 6; k++) { fresh(); vm_write8(MODE, m.mode); uint8_t v[32]; for (uint32_t i = 0; i < 32; i++) vm_write8(AWARD + 0x20u * p + i, v[i] = dice()); vm_write8(SCORES + S_ROW * p + 0x2A2u, 0x5A); run(0x0025E3F4u, { NET, p }); uint32_t l; if (!sent(m.mode == 1 ? 0x79 : m.code, false, l) || vm_read8(CAME) != m.code) { wrong++; continue; }
        for (uint32_t i = 0; i < 0x20u * 19; i++) vm_write8(AWARD + i, 0); if (!reads(m.code, m.size)) wrong++; n++; for (uint32_t b : m.bytes) if (vm_read8(AWARD + 0x20u * p + b) != v[b] && wrong++ < 6) printf("     %02X place %u byte %u\n", m.code, p, b); for (uint32_t q = 0; q < 19; q++) if (q != p) for (uint32_t i = 0; i < 32; i++) wrong += vm_read8(AWARD + 0x20u * q + i) != 0; }
    say(!wrong, "79 7A 7B: the numbers of the modes, 18 places", n); wrong = n = 0;
    for (uint32_t p = 0; p < DRIVERS; p++) for (int k = 0; k < 6; k++) for (int six = 0; six < 2; six++) { fresh(); vm_write8(MODE, six ? 6 : 1); const uint32_t rec = SCORES + S_ROW * p; const uint8_t a = dice(), b = roll(64); vm_write8(rec + 0x212u, a); vm_write8(rec + 0x213u, b); vm_write8(rec + 0x211u, a); run(0x002619C8u, { NET, p }); uint32_t l; const uint32_t code = six ? 0x6F : 0x6A; if (!sent(code, false, l)) { wrong++; continue; } vm_write8(rec + 0x212u, 0); vm_write8(rec + 0x213u, 0); vm_write8(rec + 0x211u, 0); if (!reads(code, six ? 4 : 8)) wrong++; n++;
        bool good = six ? vm_read8(rec + 0x212u) == a && (vm_read8(rec + 0x213u) & 63u) == b : vm_read8(rec + 0x211u) == a; if (!good && wrong++ < 6) printf("     %02X place %u: %02X %02X, not %02X %02X\n", code, p, vm_read8(rec + (six ? 0x212u : 0x211u)), vm_read8(rec + 0x213u), a, b); }
    say(!wrong, "6A 6F: a player's own numbers, 18 places", n);
}
static void kills()      /* 46 */
{
    int wrong = 0, n = 0; for (uint32_t a = 0; a < DRIVERS; a++) for (uint32_t b = 0; b < DRIVERS; b++) for (uint32_t kind = 0; kind < 32; kind++) { fresh(); const uint32_t v = roll(256), w = roll(256), x = roll(256), y = roll(32), z = roll(256);
        run(0x0026D980u, { NET, a, b, v, kind, w, y, x, kind, z }); uint32_t l; if (!sent(0x46, false, l) || l != 0xC) { wrong++; if (wrong < 4) printf("     46: %X bytes\n", l); continue; } if (kind) { if (!reads(0x46, l)) wrong++; n++; bool foreign = false; for (const Call& c : calls) if (c.a == 0x0099A370u && c.r[1] != a && c.r[1] != b) foreign = true; if (foreign && wrong++ < 6) printf("     46 kind %u: %u and %u, another place is asked for\n", kind, a, b); continue; }
        if (!reads(0x46, l)) wrong++; n++; if (vm_read8(by_player(0, a, b) + 8) != v && wrong++ < 6) printf("     46: %u by %u: %u, not %u\n", a, b, vm_read8(by_player(0, a, b) + 8), v); }
    say(!wrong, "46: 18 x 18 x 32 kinds", n);
}

static void full()      /* 0025D2CC: a list that is full goes out to everybody who gets something, whole, and a new one begins; and what must not do that */
{
    int wrong = 0, n = 0; for (int k = 0; k < 3000; k++) {
        fresh(); const uint32_t to = roll(1u << 19) | (k % 7 ? 1u << roll(19) : 0u), add = 4u * (1 + roll(0x40)), what = k % 5 == 4 ? 0x64u : k % 5 == 3 ? 0x5Fu : 4u, used = 8u + 4u * roll((0x558u - 8u) / 4u); vm_write32(0x0156CF34u, 0x77u); const uint32_t mark = k & 1; vm_write8(0x7F40200Cu, (uint8_t)mark);      /* as the title leaves it after a picture */
        for (uint32_t i = 0; i < PLACES; i++) { vm_write8(0x7F605930u + i, to >> i & 1u); vm_write16(0x7F605960u + 2 * i, i == 3 ? 0x3FFF : 100 + i); }
        for (uint32_t i = 8; i < used; i++) vm_write8(PACK + i, dice()); std::vector<uint8_t> body(vm_base + PACK + 8, vm_base + PACK + used); vm_write32(NET + UDP, PACK + used);
        const bool out = used + add >= 0x558u && used > 8u && what == 4u, fits = out || used + add < 0x558u; const uint32_t r = run(0x0025D2CCu, { NET, add, what }), at = PACK + (out ? 8u : used); n++;
        uint32_t got = 0; for (const Call& c : calls) if (c.a == 0x007230B0u) { got |= 1u << (c.r[2] & 31u); wrong += c.r[0] != 0x77u || c.r[1] != 0x80 || c.r[3] != used + 4u || c.r[4] != PACK; }
        if (got != (out ? to : 0u) || (r != 0) != fits || vm_read32(NET + UDP) != at || (fits && vm_read32(at) != what << 24) || (out && to && (memcmp(vm_base + PACK + (used > 12 ? 12 : 8), body.data() + (used > 12 ? 4 : 0), used > 12 ? used - 12 : 0) || (vm_read32(PACK) >> 14 & 0x1FFu) != (used + 4u) / 4u))) { if (wrong++ < 5) printf("     full: used %X add %X kind %X to %05X: got %05X, answer %u, cursor %X\n", used, add, what, to, got, r, vm_read32(NET + UDP) - PACK); }
        for (uint32_t i = 0; i < PLACES; i++) wrong += vm_read16(0x7F605960u + 2 * i) != (out && to >> i & 1u ? i == 3 ? 0u : 101 + i : i == 3 ? 0x3FFFu : 100 + i); wrong += vm_read8(0x7F40200Cu) != (out ? 0u : mark); }
    say(!wrong, "a full list goes out in two packets", n);
}
static void kept()      /* 0029C4D4: what the host keeps at the end of a match */
{
    int wrong = 0, n = 0; for (uint32_t host = 0; host < 2; host++) { fresh(); answers[0x0025773Cu] = host; Entry x[20][18]; const auto row = [](uint32_t set, uint32_t k, uint32_t q) { return k < DRIVERS ? by_player(set, k, q) : by_team(set, k - DRIVERS, q); };
        for (uint32_t k = 0; k < 20; k++) for (uint32_t q = 0; q < DRIVERS; q++) x[k][q] = put(row(0, k, q)); for (uint32_t k = 0; k < DRIVERS; k++) vm_write32(SCORES + S_ROW * k + 4, 1000 + k); run(0x0029C4D4u, { SCORES });
        for (uint32_t k = 0; k < 20; k++) for (uint32_t q = 0; q < DRIVERS; q++) { n++; if (host) wrong += differs(row(1, k, q), x[k][q], true) + differs(row(1, k, q), x[k][q], false); else wrong += vm_read32(row(1, k, q)) != 0; wrong += differs(row(0, k, q), x[k][q], true); }
        for (uint32_t k = 0; k < DRIVERS; k++) wrong += vm_read32(SCORES + SET + S_ROW * k + 4) != (host ? 1000 + k : 0u); }
    say(!wrong, "the end of a match: the points of 18 against 18 and of the teams are kept", n);
}

static void frozen()      /* 82: a car freezes or comes free, told by the PC it belongs to. NOBODY_SAID: what the title's own callers hand over for "nobody" (cut out of the lift) */
{
    int wrong = 0, n = 0; for (uint32_t no : NOBODY_SAID) for (uint32_t p = 0; p < DRIVERS; p++) for (uint32_t ice = 0; ice < 2; ice++) for (uint32_t blow = 0; blow < 2; blow++) { fresh(); cars_there = true; const uint32_t car = CARS + CAR * p, said = 0x7F606F8Cu + p, flag = 0x7F606F4Cu + p;
        vm_write8(said, DRIVERS); vm_write32(car + 0x4CE0u, 0x40000000u); vm_write32(car + 0x8Cu, 4); vm_write8(car + 0x3D04u, ice ? 0x80 : 0); run(0x00269568u, { NET, p, 2, 5, 0xF, blow, no, no });
        uint32_t l; run(0x00263758u, { NET, p, vm_read8(flag), vm_read8(said) }); if (!sent(0x82, false, l) || l != 8) { wrong++; continue; } vm_write8(car + 0x3D04u, ice ? 0 : 0x80); if (!reads(0x82, l)) wrong++; n++;
        bool ok = false; for (const Call& c : calls) ok |= c.a == 0x001BB40Cu && c.r[0] == car && c.r[1] == ice; if (!ok && wrong++ < 6) printf("     82: place %u %s, nobody = %X: the other PC does not do it\n", p, ice ? "freezes" : "comes free", no); }
    say(!wrong && !NOBODY_SAID.empty(), "82: frozen and free, 18 places, with every word the callers use for nobody", n); wrong = n = 0;
    for (uint32_t p = 0; p < DRIVERS; p++) for (uint32_t by = 0; by < DRIVERS; by++) { fresh(); cars_there = true; const uint32_t car = CARS + CAR * p; vm_write8(0x7F606F8Cu + p, DRIVERS); vm_write32(car + 0x4CE0u, 0x40000000u); vm_write32(car + 0x8Cu, 4); run(0x00269568u, { NET, p, 2, 5, 0xF, 0, by, DRIVERS });
        uint32_t l; run(0x00263758u, { NET, p, vm_read8(0x7F606F4Cu + p), vm_read8(0x7F606F8Cu + p) }); if (!sent(0x82, false, l) || l != 8 || (vm_read8(CAME + 1) & 1u) != 1u || vm_read32(CAME + 4) >> 27 != by) { wrong++; continue; } vm_write8(CARS + CAR * by + 0x95u, 7); if (!reads(0x82, l)) wrong++; n++;
        bool ok = false; for (const Call& c : calls) ok |= c.a == 0x0032E5B4u && c.r[0] == CARS + CAR * by + 0x168u; wrong += !ok; }
    say(!wrong, "82: who let him go, 18 x 18", n);
}

int main(int argc, char** argv)
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x80000000ull, MEM_RESERVE | MEM_WRITE_WATCH, PAGE_READWRITE); if (!VirtualAlloc(vm_base, LOW, MEM_COMMIT, PAGE_READWRITE) || !VirtualAlloc(vm_base + HIGH, HIGHS, MEM_COMMIT, PAGE_READWRITE)) return 8;
    FILE* f = fopen(argv[1], "rb"); uint32_t h[2]; while (fread(h, 4, 2, f) == 2) if (fread(vm_base + h[0], 1, h[1], f) != h[1]) return 9; fclose(f); image.assign(vm_base, vm_base + LOW);
    for (const auto& r : REALS) fns[r.a] = r.f;
    TRY("05", seats();) TRY("62", asked();) TRY("14", late_word();) TRY("0A", masks();) TRY("0B", rules();) TRY("2D", evens();) TRY("13 14", kicks();) TRY("29 74", hurt();) TRY("82", frozen();) TRY("26", in_turn(0x26, 0x0025D7B8u, 0x10C, true);) TRY("43", in_turn(0x43, 0x0025DA1Cu, 0x124, false);) TRY("0D", by_owner(0x0D, 0x00261700u, 0x90, true);) TRY("35", by_owner(0x35, 0x0026187Cu, 0x94, false);)
    TRY("0E", of_teams(0x0E, 0x00262410u, 0x60, true, 0);) TRY("0F", of_teams(0x0F, 0x002627A8u, 0x60, true, 1);) TRY("36", of_teams(0x36, 0x002622F0u, 0x94, false, 0);) TRY("3F", of_teams(0x3F, 0x0026268Cu, 0x94, false, 1);) TRY("63", captives();) TRY("lists", lists();) TRY("46", kills();) TRY("full", full();) TRY("kept", kept();) lengths();
    fresh(); for (const auto& [fn, a] : stales) printf("     %06X writes to %08X, where nobody reads any more\n", fn, a); say(stales.empty(), "nobody writes to the old tables", (long long)stales.size());
    printf("%d wrong\n", bad); return bad != 0;
}
