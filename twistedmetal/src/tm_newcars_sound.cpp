/*
 * The sound of the new cars. Everything they sound like is lent by cars of the game, no sound file ships; the engine gets a pitch of its own. BCUS98106 1.06, notes: our notes.
 *
 * The sound belongs to the body: a car's own name stands at vehicle+0x79 only where his files are, so on a PC without them all of this stays out and the lender's own sound plays.
 *   621150  SoundPath(name, folder, kind, buf, n)  "audio/<folder>/<name>.<kind>": the donor's file for our name. Banks in cars/ sscars/ rcars/ (load and reload) and the crossfader files of rcars/
 *                                                  (Yellow Jacket's is a copy of the Outlaw's without its last sound, the police siren)
 *   9C6070  snd_BankLoadFromMem(file in memory)    one caller, 619438: the pitch goes into the bank before the library sees it
 *   613FB0 61416C 614650 61480C                    "arti_<car>_<weapon>_in/out", the sounds of what folds out: the donor's name while the function runs. Played only where the car's file has the clip of that weapon (1D5948)
 * Not here, because nothing has to be done: skids, tyres, impacts, landing, turbo, death (the lender's number decides, 610130), horn (no player's car has one).
 *
 * The announcer names a car that is destroyed (2696D0, a list of the game's numbers: ours are not in it). For ours the program puts the one line of that kind into his queue that the game never uses, the limousine's: its loudness, its place
 * among the other lines and how long it may wait are those of all cars. When he comes to read it, it gets the name of our file (a tool of ours): the four are sound files of ours: <car>/audio/streams/vo/na_destroyed_<car>.xvag.
 */
#include "tm_newcars.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#define LIFTED(X) void func_##X##_lifted(ppu_context*);
LIFTED(00621150) LIFTED(009C6070) LIFTED(00613FB0) LIFTED(0061416C) LIFTED(00614650) LIFTED(0061480C)
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
/* engine: the car it is lent from, for the player's own car, split screen and everybody else's (bank and .xfx of rcars/ belong together). fold: whose folding launchers the car's file carries. semis: semitones, may have fractions.
 * Loudness needs no hand: measured over idle, gears, top, rev and air, all three stay inside the range of the game's sixteen (our notes).
 * without: what the donor's .xfx holds besides the engine and ours must not have. The Outlaw is a police car: his siren wails as long as another player or the computer drives him; a taxi has none. */
struct Donor { const char *engine, *fold; float semis; const char* without; };
constexpr Donor DONORS[TM_NEWCARS] = {
    { "roadboat", "classic", 0.0f, nullptr },            /* Crazy 8: lumpy old hot rod */
    { "suv",      "muscle", -2.5f, "siren_outlaw" },     /* Yellow Jacket: big lazy V8 */
    { "crimson",  "crimson", 4.0f, nullptr },            /* Twister: racing engine */
    { "muscle",   "muscle", -3.0f, nullptr } };          /* Dragula: Death Warrant's V8 with the blower, three semitones bigger (loops and gear changes as clean as the donor's: our notes) */

/* Which of ours is called like the text at `name`? -1 = none. */
int which(uint32_t name)
{
    if (!name) return -1;
    char s[9]; uint32_t n = 0; while (n < 9 && (s[n] = (char)vm_read8(name + n))) n++;
    if (n == 9) return -1;                 /* ours have 8 letters at most */
    for (uint32_t k = 0; k < TM_NEWCARS; k++) if (const TmNewCar* c = tm_newcar(tm_newcar_type(k))) if (!strcmp(s, c->file)) return (int)k;
    return -1;
}
/*
 * The bank at `mem`, exactly as on the disc, `semis` semitones higher. Tones: |note| and fine (1/128 semitone), smaller note = higher. Scripts: every delay (1/240 s) shorter by the same factor,
 * else the gears, which are samples of one length each, would overlap or leave holes. Same bytes as audio_bnk.py on all 60 car banks (a tool of ours).
 */
bool retune(uint32_t mem, float semis)
{
    const uint32_t b = mem + vm_read32(mem + 8u);            /* first section */
    if (vm_read32(b) != 0x6B6C4253u /* klBS */ || vm_read32(b + 4u) != 5u) return false;
    const uint32_t sounds = b + vm_read32(b + 0x1Cu), grains = b + vm_read32(b + 0x20u), data = b + vm_read32(b + 0x34u), n = vm_read16(b + 0x16u);
    const int u = (int)std::lrint(semis * 128.0f); const double k = std::pow(2.0, semis / 12.0);
    uint32_t seen[512]; int ns = 0;                          /* no two sounds of the game's car banks share a tone; right also if they did */
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t s = sounds + 12u * i, first = grains + vm_read32(s + 8u); const int cnt = vm_read8(s + 4u);
        for (int g = 0; g < cnt; g++) {
            const uint32_t at = first + 8u * (uint32_t)g, w = vm_read32(at), op = w >> 24; const int32_t delay = (int32_t)vm_read32(at + 4u);
            if (delay > 0) { const int32_t d = (int32_t)(delay / k + 0.5); vm_write32(at + 4u, (uint32_t)(d > 1 ? d : 1)); }
            if (op != 1u && op != 9u) continue;
            const uint32_t t = data + (w & 0xFFFFFFu); bool again = false; for (int j = 0; j < ns; j++) again |= seen[j] == t;
            if (again) continue;
            if (ns < 512) seen[ns++] = t;
            const int note = (int8_t)vm_read8(t + 2u), f = (int8_t)vm_read8(t + 3u) + u, m = (note < 0 ? -note : note) - (f >> 7);
            if (m < 1 || m > 127) continue;
            vm_write8(t + 2u, (uint8_t)(int8_t)(note < 0 ? -m : m)); vm_write8(t + 3u, (uint8_t)(f & 127)); } }
    return true;
}
/*
 * The engine of a car that others drive is a crossfader file (.xfx); all of them are in memory since the start, in a table of 64 places (39 taken) that 60A988 searches by the file's path. The donor's file stands there a second time
 * for ours, under our name and one element shorter (`without` is its last). The entry stays for the rest of the run. false: not possible, the donor's file as it is. Asked for on the main thread only (a car is made).
 */
constexpr uint32_t XF_TABLE = 0x0191D528u, XF_ENTRY = 0x98u, XF_PLACES = 64u, XF_COUNT = 0x0191FB28u, XF_COPY = TM_NC_SOUND + 0x40u, XF_ROOM = 0x7C0u;
bool reads(uint32_t at, const char* t) { do if (vm_read8(at++) != (uint8_t)*t) return false; while (*t++); return true; }
bool shorter(int k)
{
    char his[40], ours[40]; snprintf(his, sizeof his, "audio/rcars/%s.xfx", DONORS[k].engine); snprintf(ours, sizeof ours, "audio/rcars/%s.xfx", tm_newcar(tm_newcar_type((uint32_t)k))->file);
    const uint32_t n = vm_read32(XF_COUNT), to = XF_TABLE + XF_ENTRY * n; uint32_t from = 0; if (n >= XF_PLACES) return false;
    for (uint32_t i = 0; i < n; i++) { const uint32_t e = XF_TABLE + XF_ENTRY * i; if (reads(e, ours)) return true; if (reads(e, his)) from = e; }
    const uint32_t d = from ? vm_read32(from + 0x80u) : 0, size = from ? vm_read32(from + 0x84u) : 0;
    if (!d || size < 0x1Cu || size > XF_ROOM || vm_read32(from + 0x94u) /* still being read */ || vm_read32(d) != 0x58464458u /* XFDX */) return false;
    for (uint32_t i = 0; i < size; i += 4) vm_write32(XF_COPY + i, vm_read32(d + i));
    /* Its pointers are offsets until it is used for the first time (+8), then addresses. */
    const bool used = vm_read32(XF_COPY + 8u) != 0; const uint32_t controllers = vm_read32(XF_COPY + 0xCu), elements = vm_read32(XF_COPY + 0x10u); bool good = elements > 1u;
    const auto move = [&](uint32_t at) { const uint32_t p = vm_read32(at) - (used ? d : 0); good &= p < size; if (used) vm_write32(at, p + XF_COPY); return p < size ? p + XF_COPY : 0; };
    const uint32_t c = move(XF_COPY + 0x14u), t = move(XF_COPY + 0x18u); uint32_t e = 0;
    for (uint32_t i = 0; good && i < controllers; i++) move(c + 0x60u * i + 0x5Cu);
    for (uint32_t i = 0; good && i < elements; i++) if ((e = move(t + 4u * i)) != 0) { const uint32_t p = vm_read8(e + 0x17u) ? 0x28u : 0x1Cu; move(e + p); move(e + p + 4u); }
    if (!good || !reads(e + 1u, DONORS[k].without)) return false;
    vm_write32(XF_COPY + 0x10u, elements - 1u);
    for (uint32_t i = 0; i < XF_ENTRY; i += 4) vm_write32(to + i, i < 0x80u ? 0 : vm_read32(from + i));
    for (uint32_t i = 0; ours[i]; i++) vm_write8(to + i, (uint8_t)ours[i]);
    vm_write32(to + 0x80u, XF_COPY); vm_write32(XF_COUNT, n + 1u);
    fprintf(stderr, "[newcars] sound: %s's engine, as others hear it, is %s without %s\n", tm_newcar(tm_newcar_type((uint32_t)k))->file, his, DONORS[k].without); return true;
}
/* The four functions spell the car's name (vehicle+0x79, 9 bytes, live fields behind it) into the name of the sound: it reads as the donor's while one of them runs. */
void folding(ppu_context* ctx, void (*lifted)(ppu_context*))
{
    const uint32_t v = vm_read32((uint32_t)ctx->gpr[3]), name = v ? v + 0x79u : 0; const int k = which(name); uint8_t was[9]; uint32_t n = 0;
    if (k >= 0) { const char* s = DONORS[k].fold; n = (uint32_t)strlen(s) + 1u; for (uint32_t i = 0; i < n; i++) { was[i] = vm_read8(name + i); vm_write8(name + i, (uint8_t)s[i]); } }
    lifted(ctx); drain(ctx);
    for (uint32_t i = 0; i < n; i++) vm_write8(name + i, was[i]);
}
constexpr bool fits() { for (const Donor& d : DONORS) { int n = 0; while (d.fold[n]) n++; if (n > 8) return false; } return true; }
static_assert(fits(), "vehicle+0x79 holds 8 letters and a 0");
}   // namespace

/* r3 name, r4 folder (2 cars, 3 rcars, 4 sscars), r5 kind of file (0 bank, 1 crossfader), r6 r7 where to */
void func_00621150(ppu_context* ctx)
{
    const uint32_t dir = (uint32_t)ctx->gpr[4]; const int k = dir >= 2u && dir <= 4u ? which((uint32_t)ctx->gpr[3]) : -1;
    if (k >= 0 && !(dir == 3u && (uint32_t)ctx->gpr[5] == 1u && DONORS[k].without && shorter(k))) {      /* always the same letters at the same place: two threads may do it at once */
        const uint32_t a = TM_NC_SOUND + 16u * (uint32_t)k; const char* s = DONORS[k].engine; uint32_t i = 0;
        for (; s[i]; i++) vm_write8(a + i, (uint8_t)s[i]);
        vm_write8(a + i, 0); ctx->gpr[3] = a; }
    func_00621150_lifted(ctx); drain(ctx);
}
/* r3 = the bank's file in memory. Whose bank is it? The cars' banks are 11..26 of SoundBanks (1926FD0, 0x2C each): +4 folder, +8 name, +0x24 memory. (The caller has the number in r31, but its r14-r31 are not here in the Rust build.) */
void func_009C6070(ppu_context* ctx)
{
    static const char* const folder[5] = { "", "", "cars", "rcars", "sscars" };
    const uint32_t mem = (uint32_t)ctx->gpr[3];
    if (mem) for (uint32_t i = 11; i <= 26; i++) {
        const uint32_t b = 0x01926FD0u + 0x2Cu * i; if (vm_read32(b + 0x24u) != mem) continue;
        if (const int k = which(vm_read32(b + 8u)); k >= 0) {
            const bool ok = retune(mem, DONORS[k].semis); const uint32_t dir = vm_read32(b + 4u);
            fprintf(stderr, "[newcars] sound: %s has the engine of %s/%s, %+.2f semitones (bank %u)%s\n", tm_newcar(tm_newcar_type((uint32_t)k))->file, folder[dir < 5u ? dir : 0u], DONORS[k].engine, DONORS[k].semis, i,
                    ok ? "" : ": NOT a bank, left as it is"); }
        break; }
    func_009C6070_lifted(ctx); drain(ctx);
}
#define FOLDING(X) void func_##X(ppu_context* ctx) { folding(ctx, func_##X##_lifted); }
FOLDING(00613FB0) FOLDING(0061416C) FOLDING(00614650) FOLDING(0061480C)

/* ---- the announcer ---- */
namespace {
constexpr uint32_t A_PLAYERS = 0x01695380u, A_HERE = 0x01695300u /* the players at this PC, 4 pointers */, A_ONLINE = 0x0156CF24u, A_MODE = 0x016519D6u, A_NOW = 0x017DFD70u /* seconds, 8 bytes */;
constexpr uint32_t A_QUEUE = 0x01931A48u, A_FIRST = 0x288u /* the line that comes next: +0 the one behind it, +8 its name */, A_BANK = 0x0192DC3Cu, A_LINE = 0x191u, A_NAMES = 0x00F59298u;
std::timed_mutex s_said_mx; std::vector<int> s_said; float s_when[16];      /* the cars he has been told of, in this order */
std::string line_of(int k) { return std::string("audio/streams/vo/na_destroyed_") + tm_newcar(tm_newcar_type((uint32_t)k))->file + ".xvag"; }
uint32_t waiting() { const uint32_t name = vm_read32(A_NAMES + 4u * A_LINE); uint32_t n = 0, i = 0; for (uint32_t p = vm_read32(A_QUEUE + A_FIRST); p && i++ < 16u; p = vm_read32(p)) n += vm_read32(p + 8u) == name; return n; }
uint32_t kind(uint32_t p) { const uint32_t m = vm_read32(p + 0x104u); return m ? vm_read32(m + 0x8E94u) : 0; }      /* 1 plays, 2 a computer driver, 0x10 at this PC */
}   // namespace
void tm_newcars_announcer(ppu_context* ctx)      /* the title's own rule: offline, a computer driver, destroyed by a player at this PC or by his side */
{
    if ((int32_t)vm_read32(A_ONLINE) > 0 || vm_read8(A_MODE) == 0x13u) return;
    const uint64_t u = vm_read64(A_NOW); double d; memcpy(&d, &u, 8); const float t = (float)d;
    for (uint32_t n = 0; n < 16u; n++) {
        const uint32_t p = A_PLAYERS + 0x200u * n, by = vm_read8(p + 0x178u), v = vm_read8(p + 0x169u) < 16u ? vm_read32(0x012BB0F0u + 4u * vm_read8(p + 0x169u)) : 0; const TmNewCar* c = tm_newcar(vm_read32(p + 0x124u));
        if (!c || by >= 16u || by == n || !v || tm_float(p + 0x13Cu) != t /* hit in this moment */ || tm_float(v + 0x28u) > 0 || !(kind(p) & 2u)) continue;
        if (s_when[n] != 0 && t >= s_when[n] && t - s_when[n] < 2.0f) continue;      /* asked for more than once */
        const uint32_t q = A_PLAYERS + 0x200u * by, his = vm_read32(q + 0x50u), side = vm_read32(p + 0x50u); bool ours = (kind(q) & 0x13u) == 0x11u;
        for (uint32_t i = 0; !ours && i < 4u; i++) if (const uint32_t h = vm_read32(A_HERE + 4u * i); h && !(vm_read8(h + 0x174u) & 0x80u)) { const uint32_t s = vm_read32(h + 0x50u); if (s == his) ours = true; else if (s == side) break; }
        if (!ours || his == side || !kind(q)) continue;
        s_when[n] = t; const bool file = tm_newcar_file(line_of((int)c->k)); uint32_t before = 0, after = 0;
        if (file) { const std::lock_guard<std::timed_mutex> hold(s_said_mx); before = waiting(); { Frame f(ctx); f.call(0x00623B88u, A_BANK, A_LINE); } after = waiting(); if (after > before) { s_said.push_back((int)c->k); if (s_said.size() > 32u) s_said.erase(s_said.begin(), s_said.begin() + 16); } }
        static int said; if (said++ < 40) { fprintf(stderr, "[newcars] announcer: player %u's %s was destroyed by player %u%s\n", n, c->file, by, !file ? ": no line for it" : after > before ? "" : ", he has something else to say"); fflush(stderr); }
    }
}
/* A line that is kept by its name would be heard again for the next car. So each car has a name of its own: the sound library asks for a stream with a record (+8: the text of its path), and there the
 * limousine's name becomes the car's. The library reaches its player of streams through a list of routines (u32[0x01ADF860]); the first one, 9F4A38, opens and starts it, and its .opd entry names ours. */
namespace {
constexpr uint32_t A_START = 0x009F4A38u, A_RECORD = 0x00F1B700u; tm_ppu_fn s_start;
void on_stream(ppu_context* ctx)
{
    const uint32_t at = vm_read32((uint32_t)ctx->gpr[3] + 8u); char path[256]; uint32_t n = 0; if (at) while (n < 255u && (path[n] = (char)vm_read8(at + n))) n++; path[n] = 0;
    if (const char* name = strstr(path, "na_destroyed_limo_001_a")) {
        /* The one who gives a line has this lock while he waits for the sound library's, which this thread holds: never wait for him without end. Whoever holds it now has not added his car yet. */
        const std::unique_lock<std::timed_mutex> hold(s_said_mx, std::chrono::milliseconds(20)); uint32_t left = waiting();      /* what still waits is not what he reads */
        if (!hold && left && s_said.size() <= left) left = (uint32_t)s_said.size() - (s_said.empty() ? 0u : 1u);
        if (s_said.size() > left) { const std::string file = line_of(s_said[s_said.size() - 1u - left]), ours = std::string(path, (size_t)(name - path)) + file.substr(file.rfind('/') + 1u);
            if (ours.size() < 256u) for (uint32_t i = 0; i <= ours.size(); i++) vm_write8(at + i, (uint8_t)ours.c_str()[i]);
            static int said; if (said++ < 40) { fprintf(stderr, "[newcars] announcer: %s (%u more wait)\n", ours.c_str(), left); fflush(stderr); } }
    }
    s_start(ctx);
}
}   // namespace
bool tm_newcars_announcer_file(const std::string& key, std::string& ours)      /* any language: fr and es have a folder of their own, ours are in English */
{
    if (key.compare(0, 17, "audio/streams/vo/") || key.size() < 21u || key[19] != '/') return false;
    ours = key.substr(0, 17) + key.substr(20); return tm_newcar_file(ours);
}

void tm_newcars_sound_start(void) {}       /* the rest happens when a car is loaded */
void tm_newcars_sound_hook(void)          /* on the game's thread, once the loader has registered its functions */
{
    static bool done; if (done) return; done = true; const uint32_t ours = A_START + 4u;      /* in the middle of the routine: no function begins there */
    if (vm_read32(A_RECORD) != A_START || ppu_lookup_function(ours) || !(s_start = ppu_lookup_function(A_START))) { fprintf(stderr, "[newcars] announcer: routine 0x%08X is not where it should be\n", A_START); return; }
    ppu_register_function(ours, on_stream); vm_write32(A_RECORD, ours);
}
