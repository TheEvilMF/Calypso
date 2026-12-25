/*
 * The sound of the new cars. Everything they sound like is lent by cars of the game, no sound file ships; the engine gets a pitch of its own. BCUS98106 1.06, notes: our notes.
 *
 * The sound belongs to the body: a car's own name stands at vehicle+0x79 only where his files are, so on a PC without them all of this stays out and the lender's own sound plays.
 *   621150  SoundPath(name, folder, kind, buf, n)  "audio/<folder>/<name>.<kind>": the donor's file for our name. Banks in cars/ sscars/ rcars/ (load and reload) and the crossfader files of rcars/
 *                                                  (Yellow Jacket's is a copy of the Outlaw's without its last sound, the police siren)
 *   9C6070  snd_BankLoadFromMem(file in memory)    one caller, 619438: the pitch goes into the bank before the library sees it
 *   613FB0 61416C 614650 61480C                    "arti_<car>_<weapon>_in/out", the sounds of what folds out: the donor's name while the function runs. Played only where the car's file has the clip of that weapon (1D5948)
 * Not here, because nothing has to be done: skids, tyres, impacts, landing, turbo, death (the lender's number decides, 610130), horn (no player's car has one), announcer (no line, no crash).
 */
#include "tm_newcars.h"
#include <cmath>
#include <cstdio>
#include <cstring>

#define LIFTED(X) void func_##X##_lifted(ppu_context*);
LIFTED(00621150) LIFTED(009C6070) LIFTED(00613FB0) LIFTED(0061416C) LIFTED(00614650) LIFTED(0061480C)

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

void tm_newcars_sound_start(void) {}       /* nothing to prepare: all of it happens when a car is loaded */
