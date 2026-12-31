// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The people in Crazy 8, Yellow Jacket, Twister and the Dragula. BCUS98106 1.06.
 *
 * The program makes and moves the people of a car by the number at vehicle+0x68. For ours that is the lender's, so all of it works; what has to be different:
 *   size      .74 / .76 / .58 / .80 of a grown person. With the lender's .85 / .85 / .70 heads and knees go through roof and doors.
 *   specials  the lender's gunner climbs out of the window with a rocket launcher as soon as his special attack is chosen. Ours come from the car, nobody moves.
 *   Twister   has one seat. The game's cars with one seat give their driver other clips and other weapons, so she keeps a gunner who holds the heavy weapons: .001 big, at the muzzle of her right gun (locator 2 of her
 *             file). He says nothing and does not fly out of the wreck. Her driver has both hands on the wheel all the time (there is no gear lever), and Sweet Tooth's head burns, as in the game's other open cars.
 * Where the seats are and how they move while somebody leans out stands in the car files (a tool of ours).
 *
 * Person (AiChar): +0x08 its drawn instance (+0x0F bit 7 visible, +0x5C size), +0x14 clips, +0x594 which entry of their list is clip 0x10, +0x1728 flame on the head (+0x172C size, +0x1730 seconds until it is out),
 * +0x1770 place, +0x1784 size. Its brain: +0x54 person, +0x578 a weapon with a model of its own, +0x582 seat * 8, +0x584 vehicle.
 */
#include <cmath>
#include <cstring>
#include "tm_newcars.h"
#include "tm_newcars_hands.inc"
#include "tm_newcars_hatch.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void func_00397208_lifted(ppu_context*); void func_003A8A6C_lifted(ppu_context*); void func_0062528C_lifted(ppu_context*); void func_00625460_lifted(ppu_context*); void func_00625620_lifted(ppu_context*);

static inline bool tiny_driver(const TmNewCar* c) { return c && c->entry->tiny_driver; }      /* Minion is shut all round: his driver is .001 big and sits before the left slit, where his side arms start. He must be there: guns, voices and launchers ask for him */
static inline bool one_seat(const TmNewCar* c) { return c && c->entry->one_seat; }
static inline bool minion(const TmNewCar* c) { return c && c->entry->special == TM_SPECIAL_MINION; }
static inline uint32_t rel(uint32_t a) { return a + vm_read32(a); }      /* a pointer that counts from its own place */

/* The clip of a driver with both hands on the wheel: the player's own clip 0x10 (31 pictures, full left .. full right) turned by k_hand_turn; the right arm is the left one at the opposite steering angle, the legs lie flat under the wheel. It is written once
 * a level over the empty clips 1..33: they all have the number 0, and a search stops at the first of these, entry 0. -> its entry, 33, or -1 when the list is not the one we know.
 * A clip: +0 number, pictures | +4 bytes of list and constants, bytes of one picture | +8 events, speed, length | +0x14 list | +0x18 constants | +0x1C pictures. The list: how many floats and angles stand still, how many
 * floats and angles move, then the place of each in the pose. List and pictures begin at 16 bytes and a picture is a multiple of 16, because the SPU program fetches them by these numbers. */
static int hands_clip(uint32_t list)
{
    constexpr uint32_t ENTRY = 33, NUMBER = 0x1FC, PICS = 31, N = 3 * 54;
    const auto clip = [list](uint32_t i) { return rel(list + 0x24 + 4 * i); };
    const uint32_t n = vm_read16(list), joints = rel(list + 0x18), angles = 4 * vm_read16(joints + 2);      /* where the angles begin in the pose, x y z of 54 joints */
    if (n <= ENTRY || 3 * vm_read16(joints) != N) return -1;
    const uint32_t ours = clip(ENTRY); if (vm_read16(ours) == NUMBER) return ENTRY;
    uint32_t base = 0, end = rel(clip(1) + 0x14); const uint32_t at = end;
    for (uint32_t i = 1; i <= ENTRY; i++) { const uint32_t c = clip(i); if (vm_read16(c) || rel(c + 0x14) != end) return -1; end = rel(c + 0x1C) + vm_read16(c + 2) * vm_read16(c + 6); }
    for (uint32_t i = ENTRY + 1; i < n && !base; i++) if (vm_read16(clip(i)) == 0x10) base = clip(i);
    if (!base || vm_read16(base + 2) != PICS) return -1;

    const uint32_t L = rel(base + 0x14), C = rel(base + 0x18), P = rel(base + 0x1C), step = vm_read16(base + 6), floats = vm_read16(L), still = vm_read16(L + 2), move = vm_read16(L + 6);
    int16_t a[N][PICS]; bool has[N] = {}; if (vm_read16(L + 4)) return -1;
    for (uint32_t i = 0; i < still + move; i++) {
        const uint32_t k = (vm_read16(L + 8 + 2 * (floats + i)) - angles) / 2; if (k >= N) return -1;
        has[k] = true; for (uint32_t p = 0; p < PICS; p++) a[k][p] = (int16_t)vm_read16(i < still ? C + 4 * floats + 2 * i : P + step * p + 2 * (i - still)); }
    for (uint32_t j = 0; j < sizeof k_hand_joint; j++) for (uint32_t x = 0; x < 3; x++) { const uint32_t k = 3 * k_hand_joint[j] + x; if (!has[k]) return -1; for (uint32_t p = 0; p < PICS; p++) a[k][p] = (int16_t)(a[k][p] + k_hand_turn[j][p][x]); }
    static constexpr uint8_t ARM[4][2] = { { 9, 32 }, { 10, 33 }, { 11, 34 }, { 13, 36 } };      /* right, left; both sides count their angles the same way */
    for (const auto& m : ARM) for (uint32_t x = 0; x < 3; x++) { has[3 * m[0] + x] = true; for (uint32_t p = 0; p < PICS; p++) a[3 * m[0] + x][p] = a[3 * m[1] + x][PICS - 1 - p]; }

    uint8_t s[N], m[N]; uint32_t ns = 0, nm = 0;
    for (uint32_t k = 0; k < N; k++) if (has[k]) { uint32_t p = 1; while (p < PICS && a[k][p] == a[k][0]) p++; if (p == PICS) s[ns++] = (uint8_t)k; else m[nm++] = (uint8_t)k; }
    const uint32_t c = at + ((8 + 2 * (floats + ns + nm) + 3) & ~3u), q = (c + 4 * floats + 2 * ns + 15) & ~15u, size = (2 * nm + 15) & ~15u; if (at & 15 || q + PICS * size > end) return -1;
    for (uint32_t i = at; i < q + PICS * size; i += 4) vm_write32(i, 0);
    vm_write16(at, (uint16_t)floats); vm_write16(at + 2, (uint16_t)ns); vm_write16(at + 6, (uint16_t)nm);
    for (uint32_t i = 0; i < floats; i++) { vm_write16(at + 8 + 2 * i, vm_read16(L + 8 + 2 * i)); vm_write32(c + 4 * i, vm_read32(C + 4 * i)); }
    for (uint32_t i = 0; i < ns; i++) { vm_write16(at + 8 + 2 * (floats + i), (uint16_t)(angles + 2 * s[i])); vm_write16(c + 4 * floats + 2 * i, (uint16_t)a[s[i]][0]); }
    for (uint32_t i = 0; i < nm; i++) { vm_write16(at + 8 + 2 * (floats + ns + i), (uint16_t)(angles + 2 * m[i])); for (uint32_t p = 0; p < PICS; p++) vm_write16(q + size * p + 2 * i, (uint16_t)a[m[i]][p]); }
    vm_write32(ours + 0x14, at - (ours + 0x14)); vm_write32(ours + 0x18, c - (ours + 0x18)); vm_write32(ours + 0x1C, q - (ours + 0x1C));
    for (uint32_t i = 8; i < 0x14; i += 4) vm_write32(ours + i, vm_read32(base + i));
    vm_write32(ours + 4, (q - at) << 16 | size); vm_write32(ours, NUMBER << 16 | PICS); return ENTRY;
}

/* (manager, vehicle): a car gets its people. */
void func_00397208(ppu_context* ctx)
{
    const uint32_t mgr = (uint32_t)ctx->gpr[3], v = (uint32_t)ctx->gpr[4]; func_00397208_lifted(ctx); drain(ctx);
    const TmNewCar* c = tm_newcar_body(v); if (!c) return;
    const uint32_t key = vm_read16(vm_read32(v + 8) + 0x50), n = vm_read32(mgr + 0x1081C); uint32_t e = mgr + 0x10250, i = 0; while (i < n && vm_read32(e) != key) i++, e += 8;
    const uint32_t squad = i < n ? vm_read32(mgr + 0x11010 + 4 * vm_read16(e + 4)) : 0; if (!squad) return;
    for (uint32_t j = 0; j < 2 && j < vm_read32(squad + 0x744); j++) {
        const uint32_t p = vm_read32(vm_read32(squad + 0x6E4 + 4 * j) + 0x54), shown = vm_read32(p + 8); const float size = (j ? one_seat(c) : tiny_driver(c)) ? .001f : c->size;
        tm_float(p + 0x1784, size); if (shown) tm_float(shown + 0x5C, size);
        const uint32_t clips = vm_read32(p + 0x14); if (j || !one_seat(c) || !clips) continue;
        const int k = hands_clip(rel(clips + 0xC)); if (k < 0) { fprintf(stderr, "[cars] the driver of the Twister has one hand on the wheel: unknown list of clips\n"); continue; }
        vm_write16(p + 0x594, (uint16_t)k); Frame(ctx).call(0x0037BFB8u, p + 0x10, 1, vm_read32(v + 0x68)); }      /* and he sits down once more, with it */
}
/* (brain, weapon) -> what he does with it, 0 = it fires from the car. */
void func_003A8A6C(ppu_context* ctx)
{
    const uint32_t weapon = (uint32_t)ctx->gpr[4];
    if (const TmNewCar* c = weapon == 0 || weapon == 0x55 ? tm_newcar_of(vm_read32((uint32_t)ctx->gpr[3] + 0x584)) : nullptr; tm_newcar_attacks(c)) { ctx->gpr[3] = 0; return; }
    func_003A8A6C_lifted(ctx); drain(ctx);
}
/* Before 3941E0(manager, how many ..) in 1CA538: the people who fly out of a wreck; one less after a shot in the head. */
void tm_newcars_crew(ppu_context* ctx) { const uint32_t v = (uint32_t)ctx->gpr[31]; if (one_seat(tm_newcar_body(v))) ctx->gpr[4] = vm_read8(v + 0x4DBD) ? 0 : 1; }

/* (voices, vehicle): the driver says something, then the gunner, except in 902 and 921. */
static void voices(ppu_context* ctx, void (*fn)(ppu_context*))
{
    const uint32_t v = (uint32_t)ctx->gpr[4], type = one_seat(tm_newcar_body(v)) ? vm_read32(v + 0x68) : 0;
    if (type) vm_write32(v + 0x68, 902); fn(ctx); drain(ctx); if (type) vm_write32(v + 0x68, type);
}
void func_0062528C(ppu_context* ctx) { voices(ctx, func_0062528C_lifted); }
void func_00625460(ppu_context* ctx) { voices(ctx, func_00625460_lifted); }
void func_00625620(ppu_context* ctx) { voices(ctx, func_00625620_lifted); }

/* ---- reached through the tables of their classes only ---- */
static tm_ppu_fn s_joint, s_hand, s_frame, s_drive;
/* (brain, matrix, , joint; f1 = size): where a joint of his is in the world. Weapons in his hands start there, and they ask with the size of the lender's people. */
static void joint(ppu_context* ctx) { const uint32_t b = (uint32_t)ctx->gpr[3]; if (tm_newcar_body(vm_read32(b + 0x584))) ctx->fpr[1] = tm_float(vm_read32(b + 0x54) + 0x1784); s_joint(ctx); drain(ctx); }
/* Minion's gunner and the C4 of the story's first boss fight (weapon 0x11, only boss1.cpp arms it, 3A4AE0(.., 3, 0x1A)). NOT the remote bomb that lies in the streets: that one is 0xE, flies as 0x4B, and nobody leans out for it. The title has no clip of the car for this weapon (1D5180 knows none for 0x11): in the game's cars he only leans out of the window, here he came through the roof beside the shut lid. His own clips: 0x172 out, and
 * backwards in again, 0x173 while he holds it. He stands as with the shotgun, so lid and seat go the shotgun's way, clip 74, as far as he is on his own way. -> 0 inside .. 1 out, -1 another weapon */
static float bomb_out(ppu_context* ctx, uint32_t person)
{
    const uint32_t q = vm_read32(person + 0x128), clip = q ? vm_read32(q + 4) : 0, n = clip ? vm_read16(clip) : 0; if (n == 0x173) return 1.f; if (n != 0x172) return -1.f;
    FloatFrame f(ctx); f.call(0x00678838u, q); const float at = f.f1(); return at < 0 ? 0 : at > 1 ? 1 : at;
}
/* (brain, matrix): the same for the hand that throws. The program takes everybody for a grown person: a foot off for the game's people, two for ours. */
static void hand(ppu_context* ctx)
{
    const uint32_t b = (uint32_t)ctx->gpr[3], to = (uint32_t)ctx->gpr[4] + 0x30, own = vm_read32(b + 0x578); s_hand(ctx); drain(ctx);
    if ((own && vm_read32(own)) || !tm_newcar_body(vm_read32(b + 0x584))) return;
    const uint32_t p = vm_read32(b + 0x54), v = vm_read32(b + 0x584); for (uint32_t i = 0; i < 12; i += 4) { const float o = tm_float(p + 0x1770 + i); tm_float(to + i, o + (tm_float(to + i) - o) * tm_float(p + 0x1784)); }
    /* Minion: from the hatch the C4 would start over his own deck (reckoned from the hand, 6 ft behind his middle). It starts over the rear edge of the deck, where his launcher for bombs is. Never seen thrown: no boss fight was played with him */
    if (minion(tm_newcar_body(v)) && vm_read8(b + 0x582) >> 3 && bomb_out(ctx, p) >= 0) {
        const uint32_t car = vm_read32(v + 8) + 0x10; constexpr float Y = -11.2f * MINION_BIG, Z = mn_height(2.2f); if (car != 0x10) for (uint32_t i = 0; i < 12; i += 4) tm_float(to + i, tm_float(car + 0x30 + i) + Y * tm_float(car + 0x10 + i) + Z * tm_float(car + 0x20 + i)); }
}
/* (brain): every frame of a person in a car. The flame on Sweet Tooth's head is lit with the size of the lender's people, and in a closed car only while he leans out. */
static void frame(ppu_context* ctx)
{
    const uint32_t b = (uint32_t)ctx->gpr[3]; s_frame(ctx); drain(ctx);
    const uint32_t v = vm_read32(b + 0x584); const TmNewCar* c = tm_newcar_body(v); if (!c) return;
    if (vm_read8(b + 0x582) >> 3) { if (minion(c)) if (const float at = bomb_out(ctx, vm_read32(b + 0x54)); at >= 0) tm_newcar_clip(ctx, v, 74, at); return; }      /* the gunner: lid and seat, see bomb_out. His way in ends at place 0, there it stays shut until the next one */
    const uint32_t p = vm_read32(b + 0x54), shown = vm_read32(p + 8), player = vm_read32(v + 0x41F4), lit = vm_read32(p + 0x1728);
    if (tiny_driver(c)) { if (lit) tm_float(p + 0x172C, .001f); return; }
    const bool always = one_seat(c) && player && !(vm_read8(player + 0x17C) >> 4 & 3) && shown && vm_read8(shown + 0xF) & 0x80 && vm_read8(vm_read32(v + 8) + 0xF) & 0x80;      /* Sweet Tooth's people; he and the car can be seen */
    if (always && !lit) FloatFrame(ctx).callf(c->size, 0x00377C88u, p, 1);
    else if (lit) { tm_float(p + 0x172C, c->size); if (always) vm_write32(p + 0x1730, 0); }
}
/* (what a driver does): every frame. As the car gets faster than 40, 90, 130 and 160 he changes gear, clip 0x50. In Twister his hand would go into her side: for him she was faster all along. */
static void drive(ppu_context* ctx)
{
    const uint32_t p = vm_read32((uint32_t)ctx->gpr[3] + 4), b = vm_read32(p + 0x1704) == 1 ? vm_read32(p + 0x1708) : 0, v = b ? vm_read32(b + 0x584) : 0;
    if (!one_seat(tm_newcar_body(v))) { s_drive(ctx); drain(ctx); return; }
    const float before = tm_float(v + 0x8474); tm_float(v + 0x8474, 1000.f); s_drive(ctx); drain(ctx); tm_float(v + 0x8474, before);
}
/* (brain): he is put on his seat, every time he is drawn (p+0x1740, the matrix of the whole person). Four of the added cars have low roofs, and the seat goes up and tilts while he leans out; when he sits down before it is back, ducks or is shaken,
 * his head came through the roof. Inside the car it never gets higher than where it is when he sits still; past the edge of the roof he is free. Measured in the game over 100 s of a match: joint 19 (the head), in feet from the car's middle. */
struct TmRoof { uint32_t number; float head, edge; };
static constexpr TmRoof k_roofs[] = { { 930, 1.07f, 2.45f }, { 931, .57f, 2.1f }, { 932, .43f, 2.45f }, { 933, 1.05f, 2.2f } };
static tm_ppu_fn s_seat;
static void seat(ppu_context* ctx)
{
    const uint32_t b = (uint32_t)ctx->gpr[3]; s_seat(ctx); drain(ctx);
    const uint32_t v = vm_read32(b + 0x584); const TmNewCar* c = tm_newcar_body(v); const TmRoof* r = nullptr; if (c) for (const TmRoof& q : k_roofs) if (q.number == c->entry->number) r = &q;
    if (!r) return;
    const uint32_t p = vm_read32(b + 0x54), joints = p ? vm_read32(p + 0x1310) : 0, car = vm_read32(v + 8) + 0x10; if (!joints || car == 0x10) return;
    float at[3], up[3], out[3], x = 0, z = 0; const uint32_t m = p + 0x1740; const float size = tm_float(p + 0x1784);
    for (uint32_t i = 0; i < 3; i++) { at[i] = tm_float(m + 0x30 + 4 * i) - tm_float(car + 0x30 + 4 * i); out[i] = tm_float(car + 4 * i); up[i] = tm_float(car + 0x20 + 4 * i); }
    float far_ = 0; for (float q : at) far_ += q * q; if (!(far_ < 36.f)) return;       /* no longer in the car */
    for (uint32_t i = 0; i < 3; i++) { float h = at[i]; for (uint32_t k = 0; k < 3; k++) h += tm_float(joints + 19 * 0x90 + 0x30 + 4 * k) * size * tm_float(m + 0x10 * k + 4 * i); x += h * out[i]; z += h * up[i]; }
    const float past = fabsf(x) - r->edge, over = z - r->head - (past > 0 ? 3.f * past : 0.f); if (!(over > 0.f && over < 4.f)) return;
    for (uint32_t i = 0; i < 3; i++) tm_float(m + 0x30 + 4 * i, tm_float(m + 0x30 + 4 * i) - over * up[i]);
}
void tm_newcars_crew_start(void)
{
    const auto put = [](uint32_t a, void (*fn)(ppu_context*), tm_ppu_fn& was) { was = ppu_lookup_function(a); if (was) ppu_register_function(a, fn); else fprintf(stderr, "[cars] no function 0x%08X for the people\n", a); };
    put(0x003A9CBCu, joint, s_joint); put(0x003A9930u, hand, s_hand); put(0x003A7EB8u, frame, s_frame); put(0x003A0990u, drive, s_drive);
    put(0x003A8508u, seat, s_seat);
}
