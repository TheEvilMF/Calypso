// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* One PC of room_test.cpp: src/tm_door.cpp as it is, with a stand-in for everything around it (the game's memory and functions, the network, the text field). Built as a library and loaded three times under three names. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <windows.h>
#include "recomp/ppu_recomp.h"
#include "np_vlan.h"
#include "room_pc.h"
#include "tm_gamefile.h"
#include "tm_door.h"
#include "tm_door_word.h"
#include "tm_eighteen.h"
extern "C" { typedef void (*tm_ppu_fn)(void*); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u, g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
}
#define STRAY(...) { fprintf(stderr, "BAD  outside the game's memory\n"); _exit(3); }
extern "C" { uint8_t (vm_read8)(uint64_t) STRAY() uint16_t (vm_read16)(uint64_t) STRAY() uint32_t (vm_read32)(uint64_t) STRAY() uint64_t (vm_read64)(uint64_t) STRAY() void (vm_write8)(uint64_t, uint8_t) STRAY() void (vm_write16)(uint64_t, uint16_t) STRAY() void (vm_write32)(uint64_t, uint32_t) STRAY() void (vm_write64)(uint64_t, uint64_t) STRAY() }
extern "C" { extern const tm_gameface* const g_tm_gameface = nullptr; }      /* a build of our own */
static PcSeen s; static PcSend s_send; static uint32_t s_me; static std::map<uint32_t, void (*)(ppu_context*)> s_fns; static np_vlan_side_fn s_door_fn;
/* the game: which functions are called with what */
static std::string text16(uint32_t at) { std::string t; for (uint32_t i = 0; i < 64; i++) { const uint16_t c = vm_read16(at + 2 * i); if (!c) break; t += (char)c; } return t; }
static void game(ppu_context* c, uint32_t a)
{
    const uint32_t r3 = (uint32_t)c->gpr[3], r4 = (uint32_t)c->gpr[4], r5 = (uint32_t)c->gpr[5]; uint32_t back = 0;
    switch (a) {
    case 0x002543E8u: back = s.host; break;
    case 0x005D8C24u: back = 0x01D00000u; break;
    case 0x005CE164u: if (r3 == 0x01D00000u && r4 == 4 && !r5) s.row_open++; break;
    case 0x005E4494u: if (r4 == 1) strcpy(s.stars, text16((uint32_t)c->gpr[6]).c_str()); break;
    case 0x005D4A18u: s.tab_locked = r5; s.tab = r4; break;
    case 0x005D4C4Cu: back = s.tab_locked; break;
    case 0x005D4DE0u: strcpy(s.tab_name, text16(r5).c_str()); break;
    case 0x004C5CCCu: s.accepted++; break;
    case 0x004C5D9Cu: s.cancelled++; break;
    case 0x00458A48u: s.tab_locked = 1; tm_door_buttons(c, r3); s.kick_open = !s.tab_locked; break;      /* the page's frame: it locks BOOT PLAYER, then come its buttons */
    case 0x0044DEF4u: s.keyboard++; break;      /* the title's own keyboard */
    case 0x00276608u: vm_write8(0x0156CF0Eu, 1); break; }
    c->gpr[3] = back;
}
template <uint32_t A> static void fake(ppu_context* c) { game(c, A); }
#define F(a) { a, fake<a> }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a)
{
    if (const auto i = s_fns.find(a); i != s_fns.end()) return (tm_ppu_fn)i->second;
    static const std::map<uint32_t, void (*)(ppu_context*)> k = { F(0x002543E8u), F(0x005D8C24u), F(0x005CE164u), F(0x005E4494u), F(0x0035AE68u), F(0x005D4A18u), F(0x005D4C4Cu), F(0x005D4CA0u), F(0x005D5010u), F(0x005D4DE0u), F(0x005DEBC8u), F(0x005E1874u), F(0x004C5CCCu), F(0x004C5D9Cu), F(0x0044DEF4u), F(0x00458A48u), F(0x00276608u), F(0x00427694u), F(0x00427788u) };
    const auto i = k.find(a); if (i == k.end()) { fprintf(stderr, "BAD  a function nobody expected: %08X\n", a); _exit(3); } return (tm_ppu_fn)i->second;
}
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { s_fns[(uint32_t)a] = fn; }
/* the network */
extern "C" {
int np_vlan_on(void) { return 1; }
void np_vlan_ip(uint8_t ip[4], int) { for (int i = 0; i < 4; i++) ip[i] = (uint8_t)(s_me >> (24 - 8 * i)); }
int np_vlan_side(const uint8_t ip[4], const void* d, uint32_t n) { s_send(s_me, (uint32_t)ip[0] << 24 | ip[1] << 16 | ip[2] << 8 | ip[3], d, n); return 1; }
void np_vlan_side_to(uint8_t letter, np_vlan_side_fn fn) { if (letter == 'D') s_door_fn = fn; }
void np_vlan_door(int locked, const uint16_t* in, int n, const uint16_t* out, int m) { s.gate_locked = locked; s.n_in = n; memcpy(s.in, in, 2 * n); s.n_out = m; memcpy(s.out, out, 2 * m); s.gate_calls++; }
void np_vlan_kick(const uint8_t room[16], const uint8_t (*out)[4], int n) { s.has_number = room != nullptr; if (room) memcpy(s.number, room, 16); s.n_kicked = n; for (int i = 0; i < n; i++) s.kicked[i] = (uint16_t)(out[i][2] << 8 | out[i][3]); }
void np_vlan_look(const uint8_t*) {}
}
#include "tm_ask.h"
#include "tm_online.h"
/* the field and the question */
bool tm_ask_text(const char*, uint32_t, bool secret) { if (s.field || s.question) return false; s.field = 1; s.secret = secret; s.typed = 0; s.word[0] = 0; s.line[0] = 0; return true; }
int tm_ask_text_state(std::wstring& o) { if (!s.field) return 2; if (s.typed == 1) o = s.word; return s.typed; }
void tm_ask_text_say(const char* l, bool busy) { strcpy(s.line, l); if (!busy) { s.typed = 0; memset(s.word, 0, sizeof s.word); } }
void tm_ask_text_close() { s.field = 0; memset(s.word, 0, sizeof s.word); }
int tm_ask(const char* t) { if (s.field || s.question) return 0; s.question = 1; s.answer = 0; strcpy(s.asked, t); return 1; }
int tm_ask_state() { return s.question ? s.answer : 2; }
void tm_ask_close() { s.question = 0; }
void tm_notice(const char* t) { strcpy(s.notice, t); s.notices++; }
bool bench_key(const std::string& w, const TmRoomId& r, TmRoomKey& k) { return !s.no_key && tm_door_key(w, r, k); }      /* door_test.py: what tm_door.cpp calls tm_door_key */
/* the room */
bool tm_net_host(uint8_t ip[4]) { for (int i = 0; i < 4; i++) ip[i] = (uint8_t)(s.host_ip >> (24 - 8 * i)); return s.host_ip != 0; }
bool tm_net_own() { return s.host != 0; }
uint32_t tm_net_name(uint32_t c, char o[24]) { o[0] = 'P'; o[1] = (char)('0' + c); return 2; }
bool tm_net_end(const uint8_t*) { s.ended++; return true; }
bool leave_room(ppu_context*, const char*) { if (s.no_page) return false; s.left++; return true; }
bool tm_lobby_join(ppu_context* ctx, uint32_t page, uint32_t) { s.joins++; const uint32_t g = 0x01C00000u; s.join_asked = tm_door_join(ctx, page, g); return true; }

static ppu_context ctx; static void at_page(uint32_t a, uint32_t page) { ctx.gpr[1] = 0x01F00000u; ctx.gpr[3] = page; ((void (*)(ppu_context*))ppu_lookup_function(a))(&ctx); }
extern "C" {
__declspec(dllexport) PcSeen* pc_start(uint32_t ip, PcSend send) { s_me = ip; s_send = send; vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x7F800000u, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(vm_base, 0x02000000u, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + 0x7F400000u, 0x400000u, MEM_COMMIT, PAGE_READWRITE);      /* and the tables that moved for 18 people */ vm_write32(0x0156CF08u, 1); vm_write32(0x00F52404u, 0x01A00000u); for (uint32_t c = 0; c < TM_PLACES; c++) { vm_write32(TM_AT_CLIENTS + c * 0xE8u, ~0u); vm_write8(TM_AT_PLACES_OF + 4 * c, 0xFF); } tm_door_hook(); return &s; }
__declspec(dllexport) void pc_heard(uint32_t from, const void* d, uint32_t n) { const uint8_t ip[4] = { (uint8_t)(from >> 24), (uint8_t)(from >> 16), (uint8_t)(from >> 8), (uint8_t)from }; if (s_door_fn) s_door_fn(ip, d, n); }
__declspec(dllexport) void pc_w32(uint32_t a, uint32_t v) { vm_write32(a, v); }
__declspec(dllexport) uint32_t pc_r32(uint32_t a) { return vm_read32(a); }
__declspec(dllexport) void pc_w8(uint32_t a, uint8_t v) { vm_write8(a, v); }
__declspec(dllexport) void pc_person(uint32_t c, uint32_t ip) { const uint32_t r = TM_AT_CLIENTS + c * 0xE8u, p = 0x01695380u + 0x200u * c; char t[16] = ""; if (ip) snprintf(t, sizeof t, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255); vm_write32(r, ip ? c : ~0u); for (uint32_t i = 0; i < 16; i++) vm_write8(r + 0x10 + i, (uint8_t)t[i]); vm_write8(TM_AT_PLACES_OF + 4 * c, ip ? (uint8_t)c : 0xFF); vm_write32(p + 8, c); vm_write32(p + 0x170, ip ? 7 : 0); }
__declspec(dllexport) void pc_page(uint32_t a, uint32_t page) { at_page(a, page); }      /* a page's or a record's function is called, as the game does it */
__declspec(dllexport) int pc_join(uint32_t ip, int locked) { const uint32_t g = 0x01C00000u; for (int i = 0; i < 4; i++) vm_write8(g + 0xA0u + i, (uint8_t)(ip >> (24 - 8 * i))); vm_write32(g + 0x54u, locked); ctx.gpr[1] = 0x01F00000u; return tm_door_join(&ctx, 0x01B00000u, g); }
__declspec(dllexport) void pc_frame(int list) { ctx.gpr[1] = 0x01F00000u; tm_door_frame(&ctx, vm_read32(0x0156CF08u)); if (list) tm_door_lobby(&ctx, 0x01B00000u); }
__declspec(dllexport) void pc_top(uint32_t page) { const uint32_t p = 0x01A00000u + 0x12C; vm_write32(p + 0x2A10, 3); vm_write32(p + 0x10 + 12, page); }      /* the page that lies on top of the others */
__declspec(dllexport) void pc_kick(uint32_t ip) { const uint8_t b[4] = { (uint8_t)(ip >> 24), (uint8_t)(ip >> 16), (uint8_t)(ip >> 8), (uint8_t)ip }; tm_door_kick(b); }
__declspec(dllexport) int pc_locked(void) { return tm_door_locked(); }
__declspec(dllexport) int pc_says(uint32_t ip) { return tm_door_says(ip); }
__declspec(dllexport) int pc_find(const char* t, const wchar_t* w) { int n = 0; for (uint32_t i = 0; i + 32 < 0x02000000u; i++) { if (vm_base[i] == (uint8_t)t[0] && !memcmp(vm_base + i, t, strlen(t))) n++; if (!vm_base[i] && vm_base[i + 1] == (uint8_t)w[0]) { bool all = true; for (size_t k = 0; w[k]; k++) all &= !vm_base[i + 2 * k] && vm_base[i + 2 * k + 1] == (uint8_t)w[k]; n += all; } } return n; }      /* the word in the game's memory */
}
