// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* 18 cars in one match: what a longer count (tools/eighteen.txt) cannot do in the title's own code.
 *
 * A table by place or by car that had 16 rows has 18 now, where it is; what lay behind it moved to 7F400000.. (our notes). Two kinds of table are in two pieces since:
 *   scores    a record of 3BCh has a list by opponent inside it (+C8, 14h each); that list is in a block of its own, one for the rows of the people, one for the two of the sides
 *   vehicles  16 pointers by place were cleared as four blocks of 16 bytes: 16 and 17 need two words more
 * The pager has 18 slots for loaded cars (it had 16). The match's own memory has no room for the two more: 2.5 MB and 7 MB of video memory are free in a common match, in a nuke match 0.4 and 2.9, and a slot takes 1.1 and 2.5.
 * They come from the title's "global" memory (26 MB are free there, always), once, and are used again in every match: the main part. The pictures do not: a car's file says of each of them "in the video memory", with nothing but
 * the offset. In 1.1.8 they lay in the global memory, too, and the paint mixed for these cars (6BCCF4 takes the offset for one in the video memory) went over what the map has there: 1.4 MB for each car. Where that was pictures, the map or
 * another car had wrong ones; where it was vertices and lists of corners (Dead Man's Crossing), black lines went across the whole picture. The two cars themselves kept the disc's paint. So their pictures lie at the end of the video memory, in
 * the 7 MB between the 249 the title knows of and the 256 there are (TM_E18_VIDEO; its offsets: tm_a2o_fast in hle_extra.cpp). Should anybody else ever use that end, it is said once and they come from the match's own video memory.
 * Addresses: 1.06. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "tm_guest.h"
#include "tm_eighteen.h"
#include "tm_watch.h"
#include "tm_test_env.h"

#if TM_E18_DOORS
#define DOOR(a) void func_##a##_lifted(ppu_context* ctx); void func_##a(ppu_context* ctx)

namespace {
constexpr uint32_t WAS = 16u, CARS = 0x012BB0F0u;      /* vehicles by place */
constexpr uint32_t RECORDS = 0x0156F528u, RECORD_ROW = 0x1E0u;      /* NetCodes + 1A8: who drives this car for the net, a word */
constexpr uint32_t SCORES = 0x015FE5A8u, SCORES_END = SCORES + 2u * 0x4338u, SCORES_BY = 0x7F430008u, SIDES = 0x7F440008u, SIDES_END = SIDES + 2u * 0x4338u, SIDES_BY = 0x7F450008u;
constexpr uint32_t BY = 0xC8u, BY_ROW = 0x14u;

void clear_cars() { for (uint32_t i = WAS; i < TM_DRIVERS; i++) vm_write32(CARS + 4u * i, 0); }
/* Which level does this address belong to? The title asks that at 90 places (003B559C: a list of level, from, to, sorted by address, 64 rows) with the address of a car or of a thing in it, and what they ask for next comes out of that
 * level's memory. For an address outside of the list the answer is 0 and they get the address 0. So memory for cars that is not the match's own stands in that list, of the level that would have given it. Made anew for every map.
 * The slots of the cars on 16 and 17 stand in it by places_listed() in tm_fullcars.cpp. */
void of_level(uint32_t from, uint32_t to, uint32_t stack)
{
    constexpr uint32_t LIST = 0x01729308u, MOST = 60u, STACK = 0x150u; struct Row { uint32_t level, from, to; } r[64]; const uint32_t n = vm_read8(LIST + 0x310u); uint32_t level = 0, k = 0; if (n > MOST) { fprintf(stderr, "[18 cars] !! the list of levels is full\n"); return; }
    const auto at = [](uint32_t i) { return LIST + 0x10u + 12u * i; };
    for (uint32_t i = 0; i < n; i++) { const Row x{ vm_read32(at(i)), vm_read32(at(i) + 4u), vm_read32(at(i) + 8u) }; if (!level && x.level && vm_read32(x.level + STACK) == stack) level = x.level; if (x.from < from || x.from >= to) r[k++] = x; }
    if (!level) { fprintf(stderr, "[18 cars] !! no level has the memory 0x%08X\n", stack); fflush(stderr); return; }
    uint32_t i = k++; for (; i && r[i - 1u].from > from; i--) r[i] = r[i - 1u]; r[i] = { level, from, to - 1u }; if (i && r[i - 1u].to >= from) r[i - 1u].to = from - 1u;
    for (uint32_t j = 0; j < k; j++) { vm_write32(at(j), r[j].level); vm_write32(at(j) + 4u, r[j].from); vm_write32(at(j) + 8u, r[j].to); } vm_write8(LIST + 0x310u, (uint8_t)k);
    static int said; if (said++ < 8) { fprintf(stderr, "[18 cars] the memory of the cars belongs to level 0x%08X (row %u of %u)\n", level, i, k); fflush(stderr); }
}
void rows(uint32_t value) { for (uint32_t i = WAS; i < TM_DRIVERS; i++) vm_write32(RECORDS + RECORD_ROW * i, value); }
}

/* A record of scores back to nothing. The title clears the list by opponent inside the record; the one in use is elsewhere. (A record on the stack has no list that anybody reads.) */
DOOR(0029C1E8)
{
    const uint32_t r = (uint32_t)ctx->gpr[3]; func_0029C1E8_lifted(ctx);
    const uint32_t list = r >= SCORES && r < SCORES_END ? r - SCORES + SCORES_BY + BY : r >= SIDES && r < SIDES_END ? r - SIDES + SIDES_BY + BY : 0u;
    if (list) for (uint32_t i = 0; i < TM_DRIVERS * BY_ROW; i += 4) vm_write32(list + i, 0);
}

/* Everything in a match that can be hit has a number; a car on place p has 4p + 1 to 4p + 4, the map's own things come behind the cars: from 40h on, room for 16. With 18 cars the first and the fifth thing of the map
 * had the numbers of the cars on places 16 and 17, and whoever was entered last owned them. The start of the map's numbers stands in three places: the counters of what is entered with a fixed number and of parts
 * without a car (made anew for every map, here), and the number the messages about the map's things count from (a data word of the program, read by 00267F88 and 002707F8). */
DOOR(0013E5AC)
{
    constexpr uint32_t FIRST = 4u * TM_DRIVERS;
    func_0013E5AC_lifted(ctx); vm_write16(0x011E2D10u, (uint16_t)FIRST); vm_write32(0x011E2D1Cu, FIRST); vm_write32(0x00F3F0E8u, FIRST);
}

/* The vehicles: made, made with their memory, emptied */
DOOR(001DA830) { func_001DA830_lifted(ctx); clear_cars(); }
/* Their memory is one block, F180h for each. The title takes it out of the match's own memory for every map; two rows more are 121 KB, and a nuke match in Sunsprings has 57 KB left with 16 rows: with 18 it ran 90 KB over its
 * end ("exceeded memory limit", 808 times) and what was asked for last got nothing. So the block comes from the global memory, once, as the two slots below; the match has 1 MB more than it ever had.
 * The title's function is the same: r4, the MemoryStack it asks, is one of ours that holds this block and nothing else (+0 start, +4 used up to here, +C and +10 its end, +1C its name), empty again for every map. */
DOOR(001DA884)
{
    constexpr uint32_t ALL = TM_DRIVERS * 0xF180u, NAME = 0x00C9D5F8u; static uint32_t s_at;
    if (!s_at) { Frame f(ctx); s_at = f.call(0x004ED728u, 0x017DFC90u, ALL + 0x40u, 0x10u, NAME, 17u); fprintf(stderr, "[18 cars] memory for all %u cars at 0x%08X\n", TM_DRIVERS, s_at); fflush(stderr); }
    const uint32_t own = s_at + ALL; for (uint32_t i = 0; i < 0x40u; i += 4) vm_write32(own + i, 0);
    vm_write32(own, s_at); vm_write32(own + 4u, s_at); vm_write32(own + 0xCu, own); vm_write32(own + 0x10u, own); vm_write32(own + 0x1Cu, NAME);
    of_level(s_at, s_at + ALL, (uint32_t)ctx->gpr[4]); ctx->gpr[4] = own; func_001DA884_lifted(ctx); clear_cars();
}
DOOR(001DAC18) { func_001DAC18_lifted(ctx); clear_cars(); }

/* Testing only: TM_E18_FIRE=16,17: the bots on these places fire everything they have, one kind after the other, by the title's own way: 00334BD8 chooses it, +28h of the weapon's class is the button. Full health, never without ammunition. */
void tm_e18_test_fire(ppu_context* ctx, uint32_t ai)
{
    static const uint32_t places = [] { const char* e = tm_test_env("TM_E18_FIRE"); uint32_t m = 0; for (; e && *e; ) { char* to; const unsigned long n = strtoul(e, &to, 10); if (to == e) break; if (n < TM_DRIVERS) m |= 1u << n; e = *to ? to + 1 : to; } return m; }();
    const uint32_t car = places ? vm_read32(ai) : 0u, place = car >= 0x10000u && car < 0xC0000000u ? vm_read8(car + 0x4F54u) : 255u; if (place >= TM_DRIVERS || !(places >> place & 1u) || !vm_read32(car + 8u) || (int32_t)vm_read32(car + 0x28u) <= 0) return;
    static struct One { std::chrono::steady_clock::time_point next; uint32_t k = 0, fired = 0; bool pull = false; } s_one[TM_DRIVERS]; One& o = s_one[place]; const auto now = std::chrono::steady_clock::now(); const uint32_t list = car + 0x168u, n = vm_read32(list + 4u);
    vm_write32(car + 0x28u, vm_read32(car + 0x10u)); if (now < o.next || !n || n > 32u) return; Frame f(ctx); const uint32_t w = vm_read32(list + 0x20u + 4u * (o.k % n)), kind = w >= 0x10000u ? vm_read32(w + 0xD0u) : 0u; if (w < 0x10000u) { o.k++; return; }
    if (!o.pull) { if ((int32_t)vm_read32(w + 0x11Cu) < 3) vm_write32(w + 0x11Cu, 3u); f.call(0x00334BD8u, list, kind); o.pull = true; o.next = now + std::chrono::milliseconds(700); return; }
    const uint32_t chosen = vm_read32(list + 8u), ammo = vm_read32(w + 0x11Cu); f.call(vm_read32(vm_read32(vm_read32(w) + 0x28u)), w); o.pull = false; o.k++; o.next = now + std::chrono::milliseconds(1800);
    fprintf(stderr, "[18 test] place %u fires kind %u (chosen %u of %u, ammunition %d), shot %u\n", place, kind, chosen, n, (int)ammo, ++o.fired); fflush(stderr);
}

/* NetCodes clears its 16 records of cars 8 at a time: a third round would write past the 18th. */
void tm_e18_rows_2A71F4(ppu_context* ctx) { rows((uint32_t)ctx->gpr[28]); }
void tm_e18_rows_2A75F4(ppu_context* ctx) { rows((uint32_t)ctx->gpr[23]); }

/* 001DC014 makes the slots; r25: number of the slot. 16 and 17 ask the match's memory for 16 bytes only and then get their own block. */
namespace {
constexpr uint32_t SLOT_MAIN = 0x119999u, SLOT_VIDEO = 0x280000u, SLOT_ALIGN = 0x1000u;      /* as the title's slots of the other cars */
constexpr uint32_t up(uint32_t n) { return (n + SLOT_ALIGN - 1) & ~(SLOT_ALIGN - 1); }
bool more(ppu_context* ctx) { return (uint32_t)ctx->gpr[25] - WAS < TM_DRIVERS - WAS; }
constexpr uint32_t VIDEO_USED = TM_E18_VIDEO + (TM_DRIVERS - WAS) * up(SLOT_VIDEO); static_assert(VIDEO_USED < TM_E18_VIDEO_END);
std::atomic<bool> s_video_ours, s_video_lost; bool s_video_asked;      /* the end of the video memory: used by these slots; somebody else was there; what the title was asked for this slot is the whole of it */
void video_lost(const char* how, uint32_t at) { if (!s_video_lost.exchange(true)) { fprintf(stderr, "[18 cars] !! somebody else %s the end of the video memory (0x%08X): the last cars get the match's own\n", how, at); fflush(stderr); } }
/* Asked once for each slot of a new match. Before the first car ever: nothing may have been written there. Later: nothing behind the two slots. */
bool video_end()
{
    if (s_video_lost) return false;
    uint32_t from = VIDEO_USED;
    if (!s_video_ours) {
        from = TM_E18_VIDEO;
#ifdef _WIN32
        if (!VirtualAlloc(vm_base + TM_E18_VIDEO, TM_E18_VIDEO_END - TM_E18_VIDEO, MEM_COMMIT, PAGE_READWRITE)) { video_lost("has", TM_E18_VIDEO); return false; }      /* at once: files are read straight into it */
#endif
    }
    for (uint32_t a = from; a < TM_E18_VIDEO_END; a += 8u) if (*(const uint64_t*)(vm_base + a)) { video_lost("writes to", a); return false; }
    return s_video_ours = true;
}
uint32_t block(ppu_context* ctx, bool video)
{
    static uint32_t s_at; constexpr uint32_t ONE = up(SLOT_MAIN); if (video) return TM_E18_VIDEO + ((uint32_t)ctx->gpr[25] - WAS) * up(SLOT_VIDEO);
    if (!s_at) { Frame f(ctx); s_at = f.call(0x004ED728u, 0x017DFC90u, (TM_DRIVERS - WAS) * ONE, SLOT_ALIGN, 0x00C9D5F8u, 18u); fprintf(stderr, "[18 cars] memory for %u more cars at 0x%08X\n", TM_DRIVERS - WAS, s_at); fflush(stderr); }
    return s_at + ((uint32_t)ctx->gpr[25] - WAS) * ONE;
}
}
/* Rooms have 16 at most (TM_ROOM): the list of places for loaded cars ends at the 16th, as on the console, before anything is asked for the two behind it. r31: the list, +18h how many, read again after each; r24: this
 * place, +4 the next one. The list is made anew for every match, and as many orders as it has places right after it (001DC3B4). What was begun of the two is 410h each, in no list, and goes with the match's memory. */
void tm_e18_slot_ask_main(ppu_context* ctx)
{
    const uint32_t list = (uint32_t)ctx->gpr[31], place = (uint32_t)ctx->gpr[24];
    if ((uint32_t)ctx->gpr[25] == TM_ROOM - 1u && vm_read32(list + 0x18u) > TM_ROOM) { vm_write32(list + 0x18u, TM_ROOM); vm_write32(place + 4u, 0); }
    if (more(ctx)) ctx->gpr[4] = 16u;
}
void tm_e18_slot_ask_video(ppu_context* ctx) { if (more(ctx) && !(s_video_asked = !video_end())) ctx->gpr[4] = 16u; }
void tm_e18_slot_main(ppu_context* ctx) { if (more(ctx)) ctx->gpr[4] = block(ctx, false); }
void tm_e18_slot_video(ppu_context* ctx)
{
    if (!more(ctx)) return;
    if (!s_video_asked || !(uint32_t)ctx->gpr[4]) { ctx->gpr[4] = block(ctx, true); s_video_ours = true; }      /* the match has none left: better there than at address 0 */
    const uint32_t slot = (uint32_t)ctx->gpr[25], at = (uint32_t)ctx->gpr[4]; static uint32_t said[TM_DRIVERS - WAS]; if (said[slot - WAS] == at) return; said[slot - WAS] = at;
    fprintf(stderr, at >= 0xC0000000u && at < TM_E18_VIDEO_END ? "[18 cars] slot %u: pictures at 0x%08X\n" : "[18 cars] !! slot %u: pictures at 0x%08X, that is not the video memory\n", slot, at); fflush(stderr);
}
/* cellGcmAddressToOffset is asked about the end of the video memory (hle_extra.cpp). false: that is none of ours */
bool tm_e18_video_offset(uint32_t at) { if (s_video_ours && at < VIDEO_USED) return true; video_lost("asks for", at); return false; }

/* 002A92C4 (the host gives a late one his side) writes it down at 01652030 as well, a word for each of 16 places with other things right behind; 16 and 17 have it in their player's record only. The title's store goes elsewhere (tools/eighteen.txt). */
namespace { void side(uint32_t at, uint32_t is) { if (at >= 0x01652030u && at < 0x01652070u) vm_write32(at, is); } }
void tm_e18_side_2A970C(ppu_context* ctx) { side((uint32_t)ctx->gpr[5], (uint32_t)ctx->gpr[28]); }
void tm_e18_side_2A97E0(ppu_context* ctx) { side((uint32_t)ctx->gpr[24], (uint32_t)ctx->gpr[5]); }

/* The sound banks of cars: 29 banks in all (01926FD0, 2Ch each), 11 to 26 for cars, one each, and no room behind them. The 17th and the 18th car got none and had no engine. The bank says only which file is open; what a car
 * plays from it hangs on the car. So cars of a kind can have one bank together: here two of them have, in a match with more than 16 cars, always others' (a car of this PC has a file of its own, nearer and in stereo) and only
 * as many as are too many. One bank stays free until this PC's car is there. Every car keeps a paper of its own (2Ch: the bank's number and two names), as the title's.
 * If 17 different kinds drive (not seen yet), the last one borrows the engine of one that is most like it. A bank is given back with the last car that has it. */
namespace {
constexpr uint32_t BANKS = 0x01926FD0u, BANK_ROW = 0x2Cu, BANK_FIRST = 11u, BANK_LAST = 26u, BANKS_CARS = BANK_LAST - BANK_FIRST + 1u, B_KIND = 4u, B_NAME = 8u, B_FILE = 0x18u;
constexpr uint32_t PAPERS = 0x7F40C000u, SOUND_OF = 0x5070u /* in a vehicle */, S_PAPER = 4u, NAME_OF = 0x79u, TYPE_OF = 0x68u, OTHERS = 3u, MOST = 0x016519DBu /* people a match has room for, and one more */;
struct Heard { uint32_t sound, paper, bank, kind, type; char name[32]; };      /* a car with a bank. It holds as long as the car still has the paper */
Heard s_heard[32]; constexpr uint32_t HEARD = 32u;
bool alive(const Heard& h) { return h.sound && vm_read32(h.sound + S_PAPER) == h.paper; }
bool open_(ppu_context* ctx, uint32_t bank) { const uint32_t b = BANKS + BANK_ROW * bank; if (vm_read32(b + B_FILE)) return true; Frame f(ctx); return (f.call(0x006193C8u, b) & 0xFFu) != 0; }
uint32_t like(uint32_t type) { return type == 901u ? 1u : type == 902u ? 2u : type == 904u ? 3u : 0u; }      /* in the air, on two wheels, on tracks, the rest */
uint32_t cars_now() { uint32_t n = 0; for (uint32_t i = 0; i < TM_DRIVERS; i++) n += (vm_read32(TM_AT_CARS_SEATS + 0x9550u * i + 0x8E94u) & 3u) != 0; const uint32_t room = vm_read8(MOST) - 1u; return room > n && room <= TM_DRIVERS ? room : n; }
}
DOOR(0061D8D8)      /* (banks, the name of his file, he is of this PC, one picture): his paper, 0: no bank */
{
    const uint32_t name = (uint32_t)ctx->gpr[4], car = name - NAME_OF, sound = car + SOUND_OF, mine = (uint32_t)ctx->gpr[5] & 0xFFu, kind = !mine ? OTHERS : (uint32_t)ctx->gpr[6] & 0xFFu ? 2u : 4u, type = vm_read32(car + TYPE_OF);
    Heard me = { sound, 0, 0, kind, type, {} }; for (uint32_t i = 0; i < sizeof me.name - 1u && (me.name[i] = (char)vm_read8(name + i)); i++) {}
    uint32_t cars = 0, used = 0, shared = 0; bool own = mine != 0; const Heard *same = nullptr, *near_ = nullptr; Heard* room = nullptr;
    for (Heard& h : s_heard) {
        if (h.sound == sound || !alive(h) || !open_(ctx, h.bank)) { h.sound = 0; room = &h; continue; }
        cars++; shared += used >> h.bank & 1u; used |= 1u << h.bank; own |= h.kind != OTHERS; if (h.kind != kind) continue;
        if (!strcmp(h.name, me.name)) same = &h; if (!near_ || (like(h.type) == like(type) && like(near_->type) != like(type))) near_ = &h;
    }
    const bool many = cars_now() > WAS, full = cars - shared + (own || !many || tm_watching() ? 0u : 1u) >= BANKS_CARS; const Heard* from = kind != OTHERS ? nullptr : same && (full || (many && shared < TM_DRIVERS - WAS)) ? same : full ? near_ : nullptr;
    if (!from) { func_0061D8D8_lifted(ctx); me.paper = (uint32_t)ctx->gpr[3]; if (!me.paper && !(from = same ? same : near_)) return; }
    if (from && room) {
        me.bank = from->bank; me.paper = PAPERS + BANK_ROW * (uint32_t)(room - s_heard); { Frame f(ctx); f.call(0x00618790u, me.paper, me.bank); } ctx->gpr[3] = me.paper;
        static int said; if (said++ < 24) { fprintf(stderr, "[18 cars] %s (car %u) has the engine of %s: bank %u, %u cars, %u banks\n", me.name, type, from->name, me.bank, cars + 1u, cars - shared); fflush(stderr); }
    } else me.bank = me.paper ? vm_read32(me.paper) : 0u;
    if (room && me.paper) *room = me;
}
DOOR(006118F0)      /* (a car's sounds) the end of them: his bank stays while another one has it */
{
    const uint32_t sound = (uint32_t)ctx->gpr[3]; Heard* me = nullptr; bool others = false; for (Heard& h : s_heard) if (h.sound == sound && alive(h)) me = &h;
    if (me) { for (const Heard& h : s_heard) others |= &h != me && h.bank == me->bank && alive(h); if (others) vm_write32(sound + S_PAPER, 0); me->sound = 0; }
    func_006118F0_lifted(ctx);
}
#endif
