// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Packets of other players without the game: src/tm_net_check.cpp in front of the title's own code (lifted.inc: the library's ways in, 0x00739F5C, 0x0025C078, 0x0025C144, 0x0025BD48 and the
 * sizes 0x00258DD4, cut out of src/recomp). The handlers are stand-ins that go on by the title's sizes. A packet ends where a page begins that nobody may read. net_check_test.py builds and runs it,
 * and once more with TM_NET_CHECK=0, which has to end badly. */
#include <chrono>
#include <cstring>
#include <map>
#include <random>
#include <vector>
#include <windows.h>
#include "recomp/ppu_recomp.h"
extern "C" { typedef void (*tm_ppu_fn)(void*); }
static std::map<uint32_t, void (*)(ppu_context*)> fns;
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); fflush(stdout); _exit(3); }
static void handler(ppu_context* c, uint32_t code); static std::map<uint32_t, uint32_t> code_of; static void a_reader(ppu_context*) {}
extern "C" {
void (*g_ps3_nowhere)(ppu_context*);      /* the runtime calls it when an address is no function */
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x02000000u, ppu_hle_inject_base = 0xD0000000u;
uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
/* What lies behind the first 32 MB: only the tables of 18 places (src/tm_eighteen.h); all else is a stray. */
extern "C++" template <class T> static T far_read(uint64_t a) { if (a < 0x7F400000u || a + sizeof(T) > 0x7F800000u) stray("read", a); T v = 0; for (size_t i = 0; i < sizeof(T); i++) v = (T)((uint64_t)v << 8 | vm_base[a + i]); return v; }
extern "C++" template <class T> static void far_write(uint64_t a, T v) { if (a < 0x7F400000u || a + sizeof(T) > 0x7F800000u) stray("write", a); for (size_t i = sizeof(T); i-- > 0; v = (T)((uint64_t)v >> 8)) vm_base[a + i] = (uint8_t)v; }
uint8_t (vm_read8)(uint64_t a) { return far_read<uint8_t>(a); }
uint16_t (vm_read16)(uint64_t a) { return far_read<uint16_t>(a); }
uint32_t (vm_read32)(uint64_t a) { return far_read<uint32_t>(a); }
uint64_t (vm_read64)(uint64_t a) { return far_read<uint64_t>(a); }
void (vm_write8)(uint64_t a, uint8_t v) { far_write(a, v); }
void (vm_write16)(uint64_t a, uint16_t v) { far_write(a, v); }
void (vm_write32)(uint64_t a, uint32_t v) { far_write(a, v); }
void (vm_write64)(uint64_t a, uint64_t v) { far_write(a, v); }
tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = fns.find(a); return i != fns.end() ? (tm_ppu_fn)i->second : code_of.count(a) ? (tm_ppu_fn)a_reader : nullptr; }
void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { fns[(uint32_t)a] = fn; }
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
/* .. (the lifted files have readers of their own) and the usual ones back */
#define vm_read8(a) vm_read8_inl(a)
#define vm_write8(a, v) vm_write8_inl(a, v)
#define vm_read16(a) vm_read16_inl(a)
#define vm_write16(a, v) vm_write16_inl(a, v)
#define vm_read32(a) vm_read32_inl(a)
#define vm_write32(a, v) vm_write32_inl(a, v)
#define vm_read64(a) vm_read64_inl(a)
#define vm_write64(a, v) vm_write64_inl(a, v)
#include "tm_net_check.cpp"

static constexpr uint32_t OPDS = 0x00F11898u, WALL = 0x01E20000u, LIB = 0x01E00000u, RECS = LIB + 0x100, MAXES = LIB + 0x800, STATS = LIB + 0x900, LONGS = LIB + 0x1000, INCOMING = 0x01E08000u, STACK = 0x01DF0000u, WHOLE = 0x01E30000u, POISON = 0x01E40000u;
static std::vector<uint8_t> got; static int empties; static uint32_t returned; static int bad; static uint32_t nowheres;
static void say(bool ok, const char* what, long long n = 0) { printf("%s %s", ok ? "ok  " : "BAD ", what); if (n) printf(": %lld", n); printf("\n"); bad += !ok; }
extern "C" void ps3_indirect_call(ppu_context* c)
{
    const uint32_t a = (uint32_t)c->ctr;
    if (const auto h = code_of.find(a); h != code_of.end()) { handler(c, h->second); return; }
    const auto i = fns.find(a); if (i == fns.end() && nowheres && g_ps3_nowhere) { if (++nowheres > 1000) stray("called for ever:", a); g_ps3_nowhere(c); c->gpr[3] = 0; return; } if (i == fns.end()) stray("the title calls a handler that does not exist:", a);
    i->second(c); while (g_trampoline_fn) { void (*f)(void*) = g_trampoline_fn; g_trampoline_fn = nullptr; f(c); } if (a == 0x0025C078u || a == 0x0025C144u) returned = (uint32_t)c->gpr[3];
}
static uint32_t own_size(uint32_t code, const uint8_t* m)      /* as the handlers themselves have it (0x00272688, 0x0027DD78, 0x00285DB0) */
{ return code == 4 ? ((m[1] & 7) * 5 + 0x25) & ~3 : code == 0x3D ? (m[2] * 5 + 0x25) & ~3 : code == 0x5F ? (uint32_t)((int16_t)(m[2] << 8 | m[3]) + 8) & ~3u : vm_read32(0x0156F100u + 4 * code); }
static uint32_t shifted;
static void handler(ppu_context* c, uint32_t code)
{
    const uint32_t net = (uint32_t)c->gpr[3], at = vm_read32(net + 0x6354Cu); if (net != 0x0156F380u || vm_read8(at) != code) stray("a handler for another message", at);
    if (code == 0x56 || code == 0x71 || code == 0x86 || code == 0x91) { if (++empties > 1000) stray("the title stands still at message", code); return; }
    const uint32_t n = own_size(code, vm_base + at); for (uint32_t i = 0; i < n; i++) (void)*(volatile uint8_t*)(vm_base + at + i);      /* all of it may be read */
    got.push_back((uint8_t)code); if (shifted && shifted == code) { vm_write8(at + n, 0xC7); vm_write32(net + 0x6354Cu, at + n); return; } vm_write32(net + 0x6354Cu, at + n); if (!code) vm_write8(net + 0x62EB4u, 0); if (code == 1) vm_write32(net + 0x6405Cu, vm_read32(at) >> 12 & 0x7FC);
}
using Row = std::vector<uint8_t>;
static std::mt19937 dice(8); static uint32_t roll(uint32_t n) { return dice() % n; }
static void add(Row& r, uint32_t code, int variable = -1)      /* a message, filled with chance */
{
    uint8_t h[4] = { (uint8_t)code, (uint8_t)dice(), (uint8_t)dice(), (uint8_t)dice() };
    if (code == 4 && variable >= 0) h[1] = (uint8_t)((h[1] & 0xF8) | variable); if (code == 0x3D) h[2] = (uint8_t)(variable >= 0 ? variable : roll(10)); if (code == 0x5F) { const int n = variable >= 0 ? variable : (int)roll(300); h[2] = (uint8_t)(n >> 8); h[3] = (uint8_t)n; }
    const uint32_t n = own_size(code, h); for (uint32_t i = 0; i < n; i++) r.push_back(i < 4 ? h[i] : (uint8_t)dice());
}
static void close(Row& r) { add(r, 0); const uint32_t w = (uint32_t)r.size() / 4; r[0] = 1; r[1] = (uint8_t)(0x80 | w >> 2 & 0x7F); r[2] = (uint8_t)((w << 6 & 0xC0) | (r[2] & 0x3F)); }      /* 0x0025C39C */
static ppu_context ctx;
static void send(const Row& r, int kind, int way = 0)      /* what came in: kind, number, packet; through the library's own code */
{
    const uint32_t n = (uint32_t)r.size() + 2; vm_write8(INCOMING, 2); vm_write8(INCOMING + 1, (uint8_t)kind); memcpy(vm_base + INCOMING + 2, r.data(), r.size()); vm_write32(LIB + 0x28, WALL - (uint32_t)r.size());
    got.clear(); empties = 0; returned = ~0u; ctx = {}; ctx.gpr[1] = STACK; ctx.gpr[2] = 0x00F31AC0u; const uint32_t me = LIB + 0x3000;
    if (!way) { ctx.gpr[3] = me; ctx.gpr[4] = 3; ctx.gpr[5] = INCOMING; ctx.gpr[6] = n; ctx.ctr = 0x0072BF74u; } else { ctx.gpr[3] = 3; ctx.gpr[4] = INCOMING; ctx.gpr[5] = n; ctx.gpr[6] = 0; ctx.gpr[7] = me; ctx.ctr = 0x0072BE1Cu; }
    ps3_indirect_call(&ctx); if (ctx.gpr[1] != STACK) stray("the stack is not where it was", ctx.gpr[1]);
}
static std::vector<uint8_t> codes(const Row& r) { std::vector<uint8_t> v; for (uint32_t at = 0; at < r.size();) { v.push_back(r[at]); if (!r[at]) break; at += own_size(r[at], &r[at]); } return v; }
static bool none(uint32_t c) { return c == 0x56 || c == 0x71 || c == 0x86 || c == 0x91; }
static Row valid(uint32_t most) { Row r; add(r, 1); for (;;) { uint32_t c = roll(0x9F) + 1; if (roll(3) == 0) c = roll(2) ? 4 : 0x3D; if (none(c)) continue; const size_t was = r.size(); add(r, c); if (r.size() + 4 > most) { r.resize(was); break; } if (roll(12) == 0) break; } close(r); return r; }

int main(int argc, char** argv)
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x7F800000u, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(vm_base, ppu_vm_size, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + 0x7F400000u, 0x400000u, MEM_COMMIT, PAGE_READWRITE) /* the tables of 18 places: src/tm_eighteen.h */; FILE* f = fopen(argv[1], "rb"); uint32_t h[3]; while (fread(h, 4, 2, f) == 2) if (fread(vm_base + h[0], 1, h[1], f) != h[1]) return 9; fclose(f);
#define F(a) fns[0x##a] = func_##a;
    F(0025C078) F(0025C144) F(0021E7F4) F(0072BDB0) F(0072BE1C) F(0072BF74)
    /* the title's tables: the sizes from its own code, the handlers' descriptors stand in its file one behind the other */
    ctx.gpr[1] = STACK; ctx.gpr[2] = 0x00F31AC0u; ctx.gpr[3] = NET; func_00258DD4(&ctx);
    int blr = 0; for (uint32_t c = 0; c < 0xA0; c++) { const uint32_t o = OPDS + 8 * c, fn = vm_read32(o); vm_write32(NET + 0x64464u + 8 * c, o); code_of[fn] = c; if (vm_read32(o + 4) != 0x00F31AC0u) stray("no descriptor", o); if ((vm_read32(fn) == 0x4E800020u) != none(c)) blr++; }
    say(!blr && code_of.size() == 0xA0, "the title's file: 160 handlers, exactly 56 71 86 91 are empty"); for (uint32_t c = 0xA0; c < 0x100; c++) vm_write32(NET + 0x64464u + 8 * c, POISON); vm_write32(POISON, 0xDEAD0000u);
    vm_write32(0x0156CF30u, 1); vm_write32(0x0156CF24u, 6); for (uint32_t i = 0; i < 17; i++) vm_write32(0x016084C4u + 4 * i, i << 24 | 0xFFFFFF);
    vm_write32(0x00F2AC14u, LIB); vm_write8(LIB + 8, 1); vm_write32(LIB + 0xC, RECS); vm_write32(LIB + 0x10, MAXES); vm_write32(LIB + 0x14, 3); vm_write32(LIB + 0x18, 4); vm_write32(LIB + 0x1C, STATS); vm_write32(LIB + 0x2C, 0x600);
    const uint32_t D[3] = { 0x00F11888u, 0x00F11890u, 0x00F112A0u }; for (uint32_t k = 0; k < 3; k++) { const uint32_t r = RECS + (2 * 4 + k) * 16; vm_write32(r, D[k]); vm_write32(r + 4, 2); vm_write32(r + 12, k == 2 ? 0x0162B394u : 0); }
    const uint32_t obj = LIB + 0x3200; vm_write32(vm_read32(0x00F2AAA8u), obj); vm_write32(obj + 8, obj + 0x20); vm_write32(obj + 0x20, 0xF00D0000u); fns[0xF00D0000u] = [](ppu_context* c) { c->gpr[3] = 0; }; vm_write32(vm_read32(0x00F2AA98u), obj + 0x100);
    DWORD old; VirtualProtect(vm_base + WALL, 4096, PAGE_NOACCESS, &old);
    setvbuf(stdout, nullptr, _IONBF, 0); tm_net_check_install();

    /* 1. one of each, and those that say their length with every length */
    int n = 0, wrong = 0; for (uint32_t c = 1; c < 0xA0; c++) { const int to = c == 4 ? 7 : c == 0x3D ? 255 : c == 0x5F ? 0x40C : 0; for (int v = 0; v <= to; v++) for (int k = 0; k < 2; k++) for (int w = 0; w < 2; w++) {
        Row r; add(r, 1); add(r, c, to ? v : -1); close(r); if (none(c)) continue; send(r, k, w); n++; const std::vector<uint8_t> want = { 1, (uint8_t)c, 0 }; if (got != want || returned != r.size() || memcmp(vm_base + WALL - r.size(), r.data(), r.size())) { if (!wrong++) printf("  message %02X (%d)\n", c, v); } } }
    say(!wrong, "each message the title knows, with every length it can have, both kinds, both ways in: passes unchanged", n);
    /* what the port itself puts into messages of the title */
    n = wrong = 0; for (uint32_t c : { 0x0Bu, 0x16u, 0x29u, 0x2Bu, 0x5Bu, 0x28u }) for (int i = 0; i < 500; i++) { Row r; add(r, 1); for (int k = 0; k <= i % 4; k++) add(r, c); add(r, 4); close(r); send(r, c == 0x0B || c == 0x29 || c == 0x2B); n++; wrong += got != codes(r); }
    say(!wrong, "the port's own words in 0B 16 28 29 2B 5B: pass", n);
    n = wrong = 0; for (int i = 0; i < 20000; i++) { const Row r = valid(i % 8 ? 0x558 : 0x100); send(r, i & 1, i >> 1 & 1); n++; wrong += got != codes(r) || returned != r.size(); } say(!wrong, "full packets of chance: pass, every message in its order", n);
    /* 2. what a changed program could send */
    n = 0; int left = 0; for (uint32_t c = 0; c < 256; c++) if (c >= 0xA0 || none(c)) { Row r; add(r, 1); add(r, 4); r.insert(r.end(), { (uint8_t)c, 1, 2, 3 }); for (int i = 0; i < 300; i++) r.push_back(0); close(r); send(r, c & 1); n++; left += got.empty(); } say(left == n, "each code without a handler: left out", left);
    for (int v : { -4, -8, -12, -32768, 0x40D, 0x500, 0x7FFF }) { Row r; add(r, 1); add(r, 0x5F, 1100); r[10] = (uint8_t)(v >> 8); r[11] = (uint8_t)v; close(r); send(r, 0); if (!got.empty()) { say(false, "a voice of a length that cannot be", v); break; } }
    int passed = 0; left = 0; for (int i = 0; i < 100000; i++) {
        Row r = valid(roll(4) ? 0x300 : 0x558); switch (i % 5) {
        case 0: r.resize(8 + roll((uint32_t)r.size() - 8)); break;                       /* cut */
        case 1: for (size_t k = 4; k < r.size(); k++) r[k] = (uint8_t)dice(); break;      /* noise behind the 01 */
        case 2: for (int k = roll(4); k >= 0; k--) r[roll((uint32_t)r.size())] = (uint8_t)dice(); break;      /* some bytes changed */
        case 3: r.resize(1 + roll(16)); break;                                            /* very short */
        case 4: { const uint32_t w = roll(512); r[1] = (uint8_t)(0x80 | w >> 2); r[2] = (uint8_t)(w << 6 | (r[2] & 0x3F)); if (roll(2)) r.resize(r.size() - 4); } }      /* a wrong length in the first word; without its end */
        send(r, i & 1, i >> 1 & 1); if (got.empty()) left++; else { passed++; if (got.back() || got != codes(r)) stray("a packet that passed was not worked through", i); } }
    say(left > 40000 && passed > 5000, "100000 cut and random packets: no missing handler, nothing read behind the end; left out", left);
    /* 3. a long one that came in pieces: its record says its length */
    vm_write32(LIB + 0x20, LONGS); vm_write32(LIB + 0x28, 0x01E10000u); for (int i = 0; i < 2; i++) { Row r = valid(0x700); if (i) r.resize(r.size() - 4); const uint32_t at = WALL - (uint32_t)r.size(); memcpy(vm_base + at, r.data(), r.size()); vm_write32(LONGS + 0x34 * 5, 1); vm_write32(LONGS + 0x34 * 5 + 0xC, (uint32_t)r.size()); vm_write32(LONGS + 0x34 * 5 + 0x30, at);
        got.clear(); ctx = {}; ctx.gpr[1] = STACK; ctx.gpr[2] = 0x00F31AC0u; ctx.gpr[5] = 3; ctx.gpr[6] = at; ctx.ctr = 0x0025C144u; ps3_indirect_call(&ctx); say(i ? got.empty() : got == codes(r), i ? "the same without its end: left out" : "a packet that came in pieces: passes"); }
    /* 4. a party's message, without a party and in one (its handler 0: the end) */
    { Row r; add(r, 1); close(r); int calls = 0; static int* c = &calls; fns[0xF00D0010u] = [](ppu_context* x) { ++*c; vm_write8(0x0162B394u + 0x5F8, 0); }; vm_write32(POISON + 0x10, 0xF00D0010u); vm_write32(0x0162B394u + 8, POISON + 0x10); send(r, 2); const int without = calls; vm_write32(0x0162B394u + 0x25C, 77); send(r, 2); say(!without && calls == 1, "a party's message: only in a party"); }
    /* an entry of the title's table that leads nowhere: the packet is left out, and all is well again when the entry is */
    { Row r; add(r, 1); add(r, 0x28); close(r); const uint32_t entry = 0x0156F380u + 0x64464u + 8 * 0x28u, was = vm_read32(entry); bool all = true; for (uint32_t v : { 0x53746174u, 0x3F800000u, 0x01D00000u, 3u }) { vm_write32(entry, v); send(r, 0); all = all && got.empty(); } vm_write32(entry, was); send(r, 0); say(all && got == codes(r), "a broken entry for a message: left out, whole again: passes"); }
    /* the reader leaves the cursor somewhere else than the walk said: the packet is over, the title does not call for ever */
    { Row r; add(r, 1); add(r, 0x28); close(r); shifted = 0x28; nowheres = 1; send(r, 0); say(nowheres > 1 && nowheres < 1000 && !got.empty(), "a cursor that went wrong: the packet is over"); shifted = nowheres = 0; }
    /* 5. what it costs */
    { Row r; add(r, 1); while (r.size() < 700) add(r, roll(3) ? 4 : 0x28); close(r); vm_write32(LIB + 0x28, 0x01E10000u); memcpy(vm_base + 0x01E10000u, r.data(), r.size()); s_came = (uint32_t)r.size() + 2; const auto t = std::chrono::steady_clock::now(); uint32_t code, ok = 0; for (int i = 0; i < 1000000; i++) ok += walk(0x01E10000u, length(0x01E10000u), code) == GOOD;
      const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count() / 1e6; printf("     a host's packet of %zu bytes, %zu messages: %.0f ns\n", r.size(), codes(r).size(), ns); say(ok == 1000000 && ns < 2000, "the cost"); }
    printf(bad ? "BAD\n" : "ALL OK\n"); return bad != 0;
}
