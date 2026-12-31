// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* What join_test.cpp and lost_test.cpp have around the source they try: the game's memory, functions that do nothing, and a clock that is made up: minutes take milliseconds. Include it before the source. */
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <process.h>
extern "C" __declspec(dllimport) void* __stdcall VirtualAlloc(void*, size_t, unsigned long, unsigned long);      /* (windows.h takes the name SHORT, which tm_online.cpp uses) */
static int64_t s_now = 1000000;      /* ms */
namespace std::chrono { struct bench_clock { using duration = nanoseconds; using rep = duration::rep; using period = duration::period; using time_point = std::chrono::time_point<bench_clock>; static constexpr bool is_steady = true; static time_point now() { return time_point(milliseconds(s_now)); } }; }
#define steady_clock bench_clock
#include "recomp/ppu_recomp.h"
#include "tm_gamefile.h"
extern "C" {
typedef void (*tm_ppu_fn)(void*); uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u, g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*); extern const tm_gameface* const g_tm_gameface = nullptr;
#define STRAY(...) { fprintf(stderr, "BAD  outside the game's memory\n"); _exit(3); }
uint8_t (vm_read8)(uint64_t) STRAY() uint16_t (vm_read16)(uint64_t) STRAY() uint32_t (vm_read32)(uint64_t) STRAY() uint64_t (vm_read64)(uint64_t) STRAY() void (vm_write8)(uint64_t, uint8_t) STRAY() void (vm_write16)(uint64_t, uint16_t) STRAY() void (vm_write32)(uint64_t, uint32_t) STRAY() void (vm_write64)(uint64_t, uint64_t) STRAY()
}
static std::map<uint32_t, void (*)(ppu_context*)> s_fns; static std::vector<uint32_t> s_calls;
static void nothing(ppu_context* c) { c->gpr[3] = 0; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { s_calls.push_back(a); const auto i = s_fns.find(a); return (tm_ppu_fn)(i == s_fns.end() ? nothing : i->second); }
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { s_fns[(uint32_t)a] = fn; }
static ppu_context ctx; static int bad; static void is(bool ok, const char* what, const std::string& seen = "") { printf("%-4s %s%s\n", ok ? "ok" : "BAD", what, ok || seen.empty() ? "" : ("   seen: " + seen).c_str()); fflush(stdout); bad += !ok; }
static void game_starts() { vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x7F800000u, 0x2000 /* reserve */, 1 /* no access */); VirtualAlloc(vm_base, 0x02000000u, 0x1000 /* commit */, 4 /* read and write */); VirtualAlloc(vm_base + 0x7F400000u, 0x400000u, 0x1000 /* commit */, 4 /* read and write */);      /* the second piece: the tables that moved for 18 cars (src/tm_eighteen.h) */ ctx.gpr[1] = 0x01F00000u; }
