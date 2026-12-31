// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * LOCK VEHICLE & SIDEARM (tm_lock.h). BCUS98106 1.06.
 *
 * WHO SAYS SO. The host, in the settings of his room (tm_bots.cpp, a row behind WEATHER). It is a bit in the byte that carries time of day and weather, so everybody has it before a match can start, a late comer too, and a new host goes
 * on saying it. As with those a choice is taken over in the room only, and each PC fixes it when its match is made (002C766C): what the host turns on or off afterwards is for the next one.
 * WHO KEEPS IT. Every PC for the people who sit at it, nobody else's record is touched. What he drives when he stands on the map for the first time is written down with the number of the match (01651A1C, the host's, all have it):
 *   - the page after a death shows it and cannot be moved: the title's own state for that, which it has but never uses. The countdown runs from the first picture and brings him back; nothing has to be pressed, nothing can be waited for.
 *   - whatever writes another vehicle or sidearm into his record during the match is undone before the title looks (002C5EF0 loads a new car when the two numbers differ).
 *   - who leaves and comes back into the same match gets it when his match is made, also after a new start of the program (lock.txt in the player's folder, once more beside the saves), and also when he played in other locked rooms meanwhile: every match is remembered by its number, the last 100 of them. On another controller, too, when nobody sits at his old one.
 * NEXT MATCH. The title keeps its number as long as the room lives. So the host draws a new one when he is back in the room: free pick for everybody. Is he gone before he could, whoever is host after him draws it.
 * KIND. When the title itself takes the vehicle away (a car of which there is only one and somebody else has it by now), or insists on another one, he picks once more and keeps that. Who comes back and finds his vehicle taken like that keeps his sidearm.
 * Skins are not looked at: the title lets nobody change them on that page while the countdown runs.
 * Test: TM_LOCK=1: every room this copy hosts has it on.
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include "tm_guest.h"
#include "tm_lock.h"
#include "tm_test_env.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
bool tm_net_own();                                /* tm_online.cpp: this player is the host of his room */
uint32_t tm_text_own(const char16_t* text);       /* tm_newcars_menu.cpp: a text that stays */

#ifndef TM_LOCK_TEST_CLOCK      /* tests/lock has a clock of its own */
#define TM_LOCK_TEST_CLOCK() std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()
#endif

namespace {
constexpr uint32_t CLIENT = 0x0156CF24u, NET_TYPE = 0x0156CF08u, NET_STATE = 0x015F8208u, STATE = 0x016084C0u /* 2 the room, 9 the match plays */, AGAIN = 0x01653B7Cu /* 1: the host sends the rules again */, LEVEL = 0x00F3EB44u, MODE = 0x016519D5u /* 7 story */, NUMBER = 0x01651A1Cu;
constexpr uint32_t PERSONS = 0x01695300u /* four pointers, by pad */, PLAYERS = 0x01695380u, P_ROW = 0x200u, PLACES = 18u, P_SIDE = 0x50u, P_DRIVER = 0x104u, P_WANTS = 0x124u, P_LOOK = 0x128u /* 16 bytes */, P_HAS = 0x138u, P_STATE = 0x170u /* 12: in the match */, P_PAD = 0x175u, P_GUN = 0x17Cu /* low half; 0x80: he only watches */;
constexpr uint32_t D_VEHICLE = 8u, TELL = 0x015D21D0u /* a pad's record goes to the others again */, WORLD = 0x01608280u, MOST = 0x01609142u /* by vehicle: how many may have it, on each side; 16: no limit */, SOUND = 0x00F58BBCu;
constexpr uint32_t FIRST = 900u, ROWS = 64u;
/* the page after a death, one for each pad */
constexpr uint32_t PAGE = 0x00D06910u, A_INPUT = 4u, A_ITEMS = 0x80u, A_BOX = 0x9Cu, A_ROWS = 0xDCu, A_CAR_LINE = 0xE0u, A_CAR_WORDS = 0xE4u, A_CARS = 0xF0u, A_GUN_LINE = 0x10Cu, A_GUN_WORDS = 0x110u, A_GUNS = 0x11Cu, A_KEYS = 0x120u, A_RUNS = 0x128u, A_CHOSEN = 0x131u, A_MAY = 0x132u, A_ROW = 0x160u;

std::mutex s_mx; bool s_room, s_said; int s_wish = -1;
bool s_on;                        /* it holds in the match of this PC */
struct Kept { bool lived; uint32_t number, car, gun, look[4]; int undone; } s_kept[4];      /* the match that runs, by pad */
struct Past { uint32_t pad; long long at; Kept k; }; std::vector<Past> s_past;      /* every match somebody at this PC began, by its number, the newest last */
struct Page { uint32_t page; bool locked, plain /* its rows are without arrows */; uint32_t words[2]; int64_t pressed; } s_page[4];
tm_ppu_fn s_created, s_picture, s_open, s_update, s_back;

bool in_a_room() { return vm_read32(NET_STATE) && vm_read32(NET_TYPE) == 1u && (int32_t)vm_read32(CLIENT) > 0; }
bool ptr(uint32_t a) { return a >= 0x10000u && !(a & 3u); }
void log(const char* s) { fprintf(stderr, "[lock] %s\n", s); fflush(stderr); }
uint32_t person(uint32_t pad)      /* the record of who sits at this pad and drives; 0: nobody */
{
    const uint32_t p = vm_read32(PERSONS + 4u * pad); if (p < PLAYERS || p >= PLAYERS + P_ROW * PLACES || (p - PLAYERS) % P_ROW) return 0;
    return vm_read8(p + P_PAD) == pad && !(vm_read8(p + P_GUN) & 0x80u) ? p : 0;
}
uint32_t gun_of(uint32_t p) { return vm_read8(p + P_GUN) & 15u; }
bool sits(uint32_t pad)      /* somebody of this PC is at this pad, a watcher too */
{
    const uint32_t p = vm_read32(PERSONS + 4u * pad); return p >= PLAYERS && p < PLAYERS + P_ROW * PLACES && !((p - PLAYERS) % P_ROW) && vm_read8(p + P_PAD) == pad && (int32_t)vm_read32(p + P_STATE) > 0;
}
bool taken(Frame& f, uint32_t p, uint32_t car)      /* there are not enough of it for everybody (002B30FC), and others have them now: counted as the title does (002B211C), without himself */
{
    if (car - FIRST >= 25u || !(f.call(0x002B30FCu, WORLD, car) & 0xFFu)) return false;
    const uint32_t mode = vm_read8(MODE); const bool sides = mode >= 3u && mode <= 8u; uint32_t n = 0;
    for (uint32_t o = PLAYERS; o < PLAYERS + P_ROW * PLACES; o += P_ROW) n += o != p && (int32_t)vm_read32(o + P_STATE) > 0 && vm_read32(o + P_WANTS) == car && (!sides || vm_read32(o + P_SIDE) == vm_read32(p + P_SIDE));
    return n >= std::max<uint32_t>(1u, vm_read8(MOST + car - FIRST));
}

/* ---- what is kept, over a new start of the program too ---- */
std::string store(int i) { const char* r = getenv("PS3_GAMEDATA_ROOT"); return r && *r ? std::string(r) + (i ? "/lock.txt" : "/dev_hdd0/home/00000001/lock.txt") : std::string(); }      /* twice, always both: one of them alone is enough */
void write()
{
    for (int i = 0; i < 2; i++) { const std::string at = store(i); FILE* o = at.empty() ? nullptr : fopen(at.c_str(), "wb"); if (!o) continue;
        for (const Past& q : s_past) fprintf(o, "%u %08x %u %u %08x %08x %08x %08x %lld\n", q.pad, q.k.number, q.k.car, q.k.gun, q.k.look[0], q.k.look[1], q.k.look[2], q.k.look[3], q.at);
        fclose(o); }
}
const Kept* past(uint32_t pad, uint32_t number)
{
    for (const Past& o : s_past) if (o.pad == pad && o.k.number == number) return &o.k;
    if (sits(pad)) for (Past& o : s_past) if (o.k.number == number && !sits(o.pad)) {      /* he has taken another controller: it moves with him, so nobody else gets it */
        fprintf(stderr, "[lock] what pad %u has in match %08X goes to pad %u\n", o.pad, number, pad); fflush(stderr); s_kept[o.pad] = {}; o.pad = pad; write(); return &o.k; }
    return nullptr;
}
void save(uint32_t pad)      /* his first life of this match has begun */
{
    const Kept& k = s_kept[pad]; s_past.erase(std::remove_if(s_past.begin(), s_past.end(), [&](const Past& o) { return o.pad == pad && o.k.number == k.number; }), s_past.end()); s_past.push_back({ pad, (long long)time(nullptr), k });
    if (s_past.size() > 100) s_past.erase(s_past.begin());
    write();
}
void load()      /* no match lasts a day */
{
    for (int i = 0; i < 2; i++) { const std::string at = store(i); FILE* o = at.empty() ? nullptr : fopen(at.c_str(), "rb"); if (!o) continue; char t[200]; const long long now = (long long)time(nullptr);
    while (s_past.size() < 100 && fgets(t, sizeof t, o)) { Past q{}; Kept& k = q.k; if (sscanf(t, "%u %x %u %u %x %x %x %x %lld", &q.pad, &k.number, &k.car, &k.gun, &k.look[0], &k.look[1], &k.look[2], &k.look[3], &q.at) == 9 && q.pad < 4 && k.car - FIRST < ROWS && k.gun < 16u && now - q.at < 86400 && std::none_of(s_past.begin(), s_past.end(), [&](const Past& w) { return w.pad == q.pad && w.k.number == k.number; })) { k.lived = true; s_past.push_back(q); } }
    fclose(o); }
}
void give(ppu_context* ctx, uint32_t pad, uint32_t p)      /* into his record, as the page after a death does it */
{
    const Kept& k = s_kept[pad]; vm_write8(p + P_GUN, (uint8_t)((vm_read8(p + P_GUN) & 0xF0u) | k.gun));
    if (vm_read32(p + P_WANTS) != k.car) { Frame f(ctx); ctx->gpr[3] = p; ctx->gpr[4] = k.car; ctx->gpr[5] = (uint64_t)k.look[0] << 32 | k.look[1]; ctx->gpr[6] = (uint64_t)k.look[2] << 32 | k.look[3]; f.run(0x002B8214u); }
    vm_write32(TELL + 4u * pad, vm_read32(TELL + 4u * pad) | 1u);
}

/* ---- the match ---- */
void created(ppu_context* ctx)      /* the match is made, the cars are built from the records in here */
{
    { std::lock_guard<std::mutex> g(s_mx); s_on = s_room && in_a_room() && vm_read8(MODE) != 7u; }
    for (Page& a : s_page) a.locked = false;
    if (s_on) for (uint32_t pad = 0; pad < 4; pad++) {
        Kept& k = s_kept[pad]; const uint32_t p = person(pad), number = vm_read32(NUMBER); if (!p || (!sits(pad) && (sits(0) || sits(1) || sits(2) || sits(3)))) continue; /* an old pointer of the title to a place that is empty is nobody */ k.undone = 0;
        if (!k.lived || k.number != number) { if (const Kept* const o = past(pad, number)) k = *o; else { k = {}; k.number = number; continue; } }
        bool gone = false; if (vm_read32(p + P_WANTS) != k.car) { Frame f(ctx); gone = taken(f, p, k.car); }
        if (gone) { const uint32_t gun = k.gun; k = {}; k.number = number; vm_write8(p + P_GUN, (uint8_t)((vm_read8(p + P_GUN) & 0xF0u) | gun)); vm_write32(TELL + 4u * pad, vm_read32(TELL + 4u * pad) | 1u); log("he is back in his match, but somebody else has his vehicle now: he picks once more, his sidearm stays"); continue; }
        const bool other = vm_read32(p + P_WANTS) != k.car || gun_of(p) != k.gun; if (other) give(ctx, pad, p);
        fprintf(stderr, "[lock] pad %u is back in match %08X: vehicle %u, sidearm %u%s\n", pad, number, k.car, k.gun, other ? ", not what he picked now" : ""); fflush(stderr); }
    else for (Kept& k : s_kept) k.undone = 0;
    if (s_on) { fprintf(stderr, "[lock] match %08X: vehicle and sidearm are locked\n", vm_read32(NUMBER)); fflush(stderr); }
    s_created(ctx);
}
bool on_the_map(uint32_t p) { const uint32_t d = vm_read32(p + P_DRIVER); return ptr(d) && vm_read32(d + D_VEHICLE); }
void picture(ppu_context* ctx)
{
    if (s_on && vm_read32(STATE) == 9u) for (uint32_t pad = 0; pad < 4; pad++) {
        const uint32_t p = person(pad); if (!p) continue; Kept& k = s_kept[pad]; const uint32_t wants = vm_read32(p + P_WANTS);
        if (!k.lived) {      /* his first life of this match */
            if (vm_read32(p + P_STATE) != 12u || !wants || wants != vm_read32(p + P_HAS) || !on_the_map(p)) continue;
            k.lived = true; k.car = wants; k.gun = gun_of(p); k.undone = 0; for (uint32_t i = 0; i < 4; i++) k.look[i] = vm_read32(p + P_LOOK + 4u * i);
            fprintf(stderr, "[lock] pad %u keeps vehicle %u and sidearm %u until match %08X is over\n", pad, k.car, k.gun, k.number); fflush(stderr); save(pad); continue; }
        if (wants == k.car && gun_of(p) == k.gun) { k.undone = 0; continue; }
        if (++k.undone > 8) { const uint32_t n = k.number; k = {}; k.number = n; log("the title insists on another vehicle: he keeps that one"); continue; }      /* nobody hangs between the two */
        fprintf(stderr, "[lock] pad %u: vehicle %u, sidearm %u put back to %u, %u\n", pad, wants, gun_of(p), k.car, k.gun); fflush(stderr); give(ctx, pad, p); }
    s_picture(ctx);
}

/* ---- the page after a death ---- */
uint32_t item(Frame& f, uint32_t group, uint32_t i) { return f.call(0x005D8C24u, group, i); }
void flag(Frame& f, uint32_t it, uint32_t bit, bool on) { f.call(0x005CE164u, it, bit, on); }
void say(uint32_t text, uint32_t words) { vm_write32(text + 0x24u, words); vm_write32(text + 0x1Cu, 0); vm_write16(text + 0x20u, 0xFFFFu); }
uint32_t own_words(int i) { static uint32_t at[2]; if (!at[i]) at[i] = tm_text_own(i ? u"SIDEARM LOCKED" : u"VEHICLE LOCKED"); return at[i]; }
int pad_of(Frame& f, uint32_t page) { const uint32_t t = vm_read32(page), o = ptr(t) ? vm_read32(t + 0x60u) : 0; if (!ptr(o)) return -1; const uint32_t p = f.call(vm_read32(o), page); return p < 4u ? (int)p : -1; }
Page* locked(uint32_t page) { for (Page& a : s_page) if (a.locked && a.page == page && s_on) return &a; return nullptr; }
void stands(uint32_t page, const Kept& k)      /* list, row and record say the same: at the end of the countdown the title brings him back only then, and a page that takes no choice would wait for ever otherwise */
{
    const uint32_t cars = vm_read32(page + A_CARS), guns = vm_read32(page + A_GUNS); if (cars) vm_write8(cars + 0x30u, (uint8_t)(k.car - FIRST)); if (guns) vm_write8(guns + 0x30u, (uint8_t)k.gun); vm_write32(page + A_ROW, k.car - FIRST);
}
void arrows(Frame& f, uint32_t page, bool on) { for (const uint32_t o : { A_CAR_LINE, A_GUN_LINE }) if (const uint32_t line = vm_read32(page + o)) for (uint32_t i = 2; i < 4; i++) { const uint32_t it = item(f, line, i); f.call(0x005CE504u, it, 4, 1) /* without it the 4 is not looked at */; flag(f, it, 4, !on); } }      /* a line is: words, choices, arrow, arrow */
void open(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; s_open(ctx); drain(ctx); if (vm_read32(page) != PAGE) return;
    Frame f(ctx); const int pad = pad_of(f, page); if (pad < 0) return; Page& a = s_page[pad]; if (a.page != page) a = {}; a.page = page; a.locked = false;
    const uint32_t p = person((uint32_t)pad); Kept& k = s_kept[pad]; const uint32_t words[2] = { vm_read32(page + A_CAR_WORDS), vm_read32(page + A_GUN_WORDS) };
    if (s_on && p && k.lived && vm_read32(page + A_ROW) != k.car - FIRST && vm_read32(p + P_WANTS) == k.car) { const uint32_t n = k.number; k = {}; k.number = n; log("the title has his vehicle no more: he picks once more"); }
    if (!s_on || !p || !k.lived) { if (a.plain) { arrows(f, page, true); a.plain = false; } for (int i = 0; i < 2; i++) if (words[i] && a.words[i] && vm_read32(words[i] + 0x24u) == own_words(i)) say(words[i], a.words[i]); return; }
    if (vm_read32(p + P_WANTS) != k.car || gun_of(p) != k.gun) give(ctx, (uint32_t)pad, p);
    /* as the title makes it where the vehicle may not be changed: no keys, no words about keys. But it hides both lines then (4); here they stay, without their arrows, and say what he has */
    const uint32_t items = vm_read32(page + A_ITEMS), box = vm_read32(page + A_BOX), rows = vm_read32(page + A_ROWS);
    vm_write8(page + A_CHOSEN, 1); vm_write8(page + A_MAY, 0); vm_write32(page + A_INPUT, 0); flag(f, item(f, items, 0xCu), 4, false); f.call(0x005CE504u, box, 4, 1); flag(f, box, 4, true); f.call(0x005D900Cu, vm_read32(page + A_KEYS));
    f.call(0x005F1DB8u, vm_read32(page + A_CARS), k.car - FIRST); f.call(0x005F1DB8u, vm_read32(page + A_GUNS), k.gun); for (uint32_t i = 0; i < 2; i++) flag(f, item(f, rows + 4u, i), 4, false); arrows(f, page, false); a.plain = true;
    for (int i = 0; i < 2; i++) if (words[i]) { if (const uint32_t was = vm_read32(words[i] + 0x24u); was != own_words(i)) a.words[i] = was; say(words[i], own_words(i)); }
    a.locked = true; a.pressed = TM_LOCK_TEST_CLOCK() /* what he still holds from the drive is no press */; stands(page, k); fprintf(stderr, "[lock] pad %d: the page after a death shows vehicle %u, sidearm %u, locked\n", pad, k.car, k.gun); fflush(stderr);
}
void update(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3];
    if (const Page* const a = locked(page)) { const uint32_t pad = (uint32_t)(a - s_page), p = person(pad); const Kept& k = s_kept[pad];
        if (!p || !k.lived) s_page[pad].locked = false; else if (vm_read8(page + A_RUNS)) { if (vm_read32(p + P_WANTS) != k.car || gun_of(p) != k.gun) give(ctx, pad, p); stands(page, k); } }
    s_update(ctx);
}
void back(ppu_context* ctx)      /* in every picture in which he holds a key that would open the choice */
{
    const uint32_t page = (uint32_t)ctx->gpr[3];
    if (Page* const a = locked(page); a && vm_read8(page + A_RUNS)) {
        const int64_t now = TM_LOCK_TEST_CLOCK(); const bool press = now - a->pressed > 150; a->pressed = now;
        if (const uint32_t o = press ? vm_read32(SOUND) : 0u, t = ptr(o) ? vm_read32(o) : 0u, d = ptr(t) ? vm_read32(t + 0x20u) : 0u; ptr(d)) { Frame f(ctx); f.call(vm_read32(d), o); }      /* what the title plays for something that cannot be */
        return; }
    s_back(ctx);
}
void hook(uint32_t at, tm_ppu_fn& old, void (*ours)(ppu_context*)) { old = ppu_lookup_function(at); if (old) ppu_register_function(at, ours); else fprintf(stderr, "[lock] no function 0x%08X\n", at); }
bool hooks()
{
    static int done; if (!done) { hook(0x002C766Cu, s_created, created); hook(0x002C5EF0u, s_picture, picture); hook(0x0046D05Cu, s_open, open); hook(0x0046D920u, s_update, update); hook(0x0046E948u, s_back, back); done = s_created && s_picture && s_open && s_update && s_back ? 1 : -1; load(); }
    return done > 0;
}
}   // namespace

bool tm_lock_room() { std::lock_guard<std::mutex> g(s_mx); return s_wish >= 0 ? s_wish != 0 : s_room; }
void tm_lock_host(bool on) { std::lock_guard<std::mutex> g(s_mx); s_wish = on; }
uint8_t tm_lock_record() { std::lock_guard<std::mutex> g(s_mx); return s_room ? TM_LOCK_BIT : 0u; }
void tm_lock_record(uint8_t b)
{
    if (tm_net_own()) return; const bool on = b & TM_LOCK_BIT; std::lock_guard<std::mutex> g(s_mx); if (on != s_room) log(on ? "the host says: vehicle and sidearm are locked for a match" : "the host says: vehicle and sidearm are free"); s_room = on;
}
void tm_lock_frame(ppu_context*)
{
    static const bool can = hooks(), test = tm_test_env("TM_LOCK") && atoi(tm_test_env("TM_LOCK")); static bool plays, played; static uint32_t of /* the number of the match that was played */; const bool room = in_a_room(); const uint32_t state = vm_read32(STATE), number = vm_read32(NUMBER);
    std::lock_guard<std::mutex> g(s_mx);
    if (!room) { s_room = s_said = plays = played = false; s_wish = -1; return; }      /* what the last room said is not the next one's */
    if (state >= 9u && vm_read32(LEVEL)) { if (!plays) of = number; plays = played = true; }
    if (state == 2u) { if (!plays && number != of) played = false; /* a host has drawn already */ plays = false; }
    const bool back = played && state == 2u;      /* it stays so until there is a new number: the host may go before he draws one, and then it is the next one's to do */
    if (!tm_net_own() || (int32_t)vm_read32(CLIENT) < 3) { s_wish = -1; s_said = s_room; return; }
    if (back) played = false;
    if (back && s_room) { static uint32_t mix = 0x9E3779B9u; mix = (mix ^ (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count()) * 0x01000193u + 0x7F4A7C15u; vm_write32(NUMBER, mix == number ? mix + 1u : mix); vm_write8(AGAIN, 1); log("back in the room: free pick for the next match"); }
    if (test && s_wish < 0 && !s_room && state == 2u) s_wish = 1;
    if (s_wish >= 0 && state == 2u) { s_room = s_wish && can; s_wish = -1; }
    if (s_room != s_said) { s_said = s_room; vm_write8(AGAIN, 1); log(s_room ? "I say for the room: vehicle and sidearm are locked for a match" : "I say for the room: vehicle and sidearm are free"); }
}

/* ---- the pages ---- */
uint32_t tm_lock_word(int which)
{
    static const char16_t* const say[TM_LOCK_WORDS] = { u"LOCK VEHICLE & SIDEARM", u"OFF", u"ON", u"Lock Vehicle & Sidearm: What you start a match with is yours until it is over.", u"VEHICLE & SIDEARM LOCK", u"PICK ONE FOR THE WHOLE MATCH" };
    static std::mutex mx; static uint32_t at[TM_LOCK_WORDS]; std::lock_guard<std::mutex> g(mx); if (which < 0 || which >= TM_LOCK_WORDS) which = 0; if (!at[which]) at[which] = tm_text_own(say[which]); return at[which];
}
static uint32_t text8(uint32_t at, const char* s) { uint32_t i = 0; for (; s[i]; i++) vm_write8(at + i, (uint8_t)s[i]); vm_write8(at + i, 0); return at; }
void tm_lock_head(ppu_context* ctx, uint32_t page)      /* everybody in the room reads it over SCORING and SCORE LIMIT, and over the vehicles instead of SELECT VEHICLE, SIDEARM and FACTION */
{
    static uint32_t of; static int was = -1; static int64_t next; const bool on = in_a_room() && tm_lock_room(); const int64_t now = TM_LOCK_TEST_CLOCK();
    if (page != of) { of = page; was = -1; } if (was == (int)on && (!on || now < next)) return; if (was < 0 && !on) { was = 0; return; }
    was = on; next = now + 1000; Frame f(ctx); const uint32_t none = f.local(0x80); vm_write16(none, 0);
    f.call(0x005DEBC8u, page, text8(f.local(0), "_gameRoom"), text8(f.local(0x20), "lockWords"), on ? tm_lock_word(TM_LOCK_HEAD) : none, 0);
    const uint32_t title = on ? tm_lock_word(TM_LOCK_PICK) : f.call(0x0035AE68u, text8(f.local(0x40), "trans"), 0x2B3Eu); f.call(0x005DEBC8u, page, text8(f.local(0), "_pane_carsel"), text8(f.local(0x20), "Title"), title, 0);
}
void tm_lock_movie(std::vector<uint8_t>& o)      /* GAME ROOM, known by three names in its first picture: the text of its clip "info" once more, smaller, in the head's upper right corner, on top of all. It comes and goes with "limitTitle", a word of the head */
{
    const auto le = [&](size_t p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)o[p + i] << (8 * i); return v; };
    if (o.size() < 32) return; size_t p = 8 + ((5 + 4 * (o[8] >> 3) + 7) >> 3) + 4;
    while (p + 2 <= o.size()) {
        const uint32_t w = le(p, 2), kind = w >> 6; uint32_t len = w & 63u; const size_t h = p; p += 2; const bool wide = len == 63u; if (wide) { if (p + 4 > o.size()) break; len = le(p, 4); p += 4; } if (!kind || len > o.size() - p) break;
        if (kind != 39 || len <= 4 || !wide) { p += len; continue; }
        struct Tag { size_t at, body, next; uint32_t kind, len; }; std::vector<Tag> tags; uint32_t info = 0, top = 0, like = 0; bool skill = false, first = true; size_t end = 0, limit = 0, limit_len = 0;
        for (size_t q = p + 4; q + 2 <= p + len;) {
            const uint32_t v = le(q, 2), k = v >> 6; uint32_t m = v & 63u; const size_t t = q; q += 2; if (m == 63u) { if (q + 4 > p + len) break; m = le(q, 4); q += 4; } if (!k || m > p + len - q) break;
            tags.push_back({ t, q, q + m, k, m }); if (k == 1 && first) { first = false; end = t; }
            if ((k == 26 || k == 70) && m > 5) top = std::max(top, le(q + (k == 70 ? 2 : 1), 2));
            if (first && k == 26 && m > 12 && (o[q] & 0x26u) == 0x26u && !(o[q] & 0xC0u)) {
                const auto ends = [&](const char* s) { const size_t n = strlen(s) + 1; return m > n + 5 && !memcmp(&o[q + m - n], s, n); };
                if (ends("limitTitle")) { limit = q; limit_len = m; like = le(q + 1, 2); } else if (ends("skillFilter")) skill = true; else if (ends("info")) info = le(q + 3, 2); }
            q += m; }
        if (!limit || !skill || !info || !end || top >= 0xFFF0u) { p += len; continue; }
        /* the colours of the word beside it: what stands between its matrix and its name */
        size_t bit = (limit + 5) * 8; const auto bits_of = [&](int n) { uint32_t v = 0; while (n--) { v = v << 1 | (o[bit >> 3] >> (7 - (bit & 7)) & 1u); bit++; } return v; }; for (int i = 0; i < 2; i++) if (bits_of(1)) { const uint32_t n = bits_of(5); bit += 2 * n; } { const uint32_t n = bits_of(5); bit += 2 * n; }
        const size_t from = (bit + 7) >> 3, to = limit + limit_len - 11; const bool colours = o[limit] & 8u && !(o[limit] & 0x10u) && from < to;
        /* what of it, depth, sign, matrix, colours, name; 0.52 of its size: 225 wide around 1142, 32, beside the room's name. The strip of the tabs has no room for it: with RESULTS and KICK PLAYER its QUIT ends at 1077 */
        const uint8_t d0 = (uint8_t)(top + 1u), d1 = (uint8_t)((top + 1u) >> 8); std::vector<uint8_t> t = { (uint8_t)(colours ? 0x2Eu : 0x26u), d0, d1, (uint8_t)info, (uint8_t)(info >> 8) }; uint32_t bits = 0; int n = 0; const auto put = [&](int32_t v, int k) { for (int i = k; i--;) { bits = bits << 1 | ((uint32_t)v >> i & 1u); if (++n == 8) { t.push_back((uint8_t)bits); bits = 0; n = 0; } } };
        put(1, 1); put(17, 5); put(34079, 17); put(34079, 17); put(0, 1); put(15, 5); put(190 * 20, 15); put(-388 * 20, 15); if (n) put(0, 8 - n);
        if (colours) t.insert(t.end(), o.begin() + (ptrdiff_t)from, o.begin() + (ptrdiff_t)to);
        for (const char* s = "lockWords"; ; s++) { t.push_back((uint8_t)*s); if (!*s) break; } if (t.size() > 62) break;
        const uint32_t head = 26u << 6 | (uint32_t)t.size(); t.insert(t.begin(), { (uint8_t)head, (uint8_t)(head >> 8) });
        std::vector<uint8_t> body(o.begin() + (ptrdiff_t)p, o.begin() + (ptrdiff_t)p + 4); size_t done = p + 4;
        for (const Tag& g : tags) {
            if (g.at == end) body.insert(body.end(), t.begin(), t.end()); body.insert(body.end(), o.begin() + (ptrdiff_t)g.at, o.begin() + (ptrdiff_t)g.next); done = g.next;
            if (g.at > end && g.kind == 26 && g.len > 3 && o[g.body] == 9u && le(g.body + 1, 2) == like) { const size_t at = body.size() + (g.body - g.at); body.insert(body.end(), o.begin() + (ptrdiff_t)g.at, o.begin() + (ptrdiff_t)g.next); body[at + 1] = d0; body[at + 2] = d1; } }
        body.insert(body.end(), o.begin() + (ptrdiff_t)done, o.begin() + (ptrdiff_t)(p + len)); const uint32_t size = (uint32_t)body.size();
        o.erase(o.begin() + (ptrdiff_t)p, o.begin() + (ptrdiff_t)(p + len)); o.insert(o.begin() + (ptrdiff_t)p, body.begin(), body.end()); for (int b = 0; b < 4; b++) o[h + 2 + b] = (uint8_t)(size >> (8 * b));
        fprintf(stderr, "[lock] ui.gfx: the page GAME ROOM has the words\n"); return; }
    fprintf(stderr, "[lock] ui.gfx: no place for the words on GAME ROOM\n");
}
