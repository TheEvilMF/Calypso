/* Made by a tool of ours from handling_rows.json, driver/seats.json and dragula_rows.json: change the numbers there, never here.
 * The own numbers of Crazy 8, Yellow Jacket, Twister and the Dragula, and newcar_rows(), which writes their rows of the program's tables. Include it once, in tm_newcars.cpp, after tm_newcars.h.
 * O = the lender's number stays (it is copied while the game runs: no number of the game stands here). Feet, pounds, miles per hour, seconds. */
namespace newcar_numbers { constexpr float O = __builtin_nanf("");
constexpr TmNewCarRows ROWS[TM_NEWCARS] = {
  { /* 925 Crazy 8, lender 914 */
    /* health, recharge, size of the people */ 150, 32, 0.74f,   /* size when ramming, turbo use, hack time */ 2, 1, 1,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 3400, 138, 1.3f, 0.008f, 2.5f, O, O, 0.023f,
       O, O, O, 0, 140, 1.1f, 0.01f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.705f, 5.127f, -0.527f, 1.281f, -2.825f, -5.127f, -0.405f, 1.424f, 2.705f, 5.127f, -0.527f, 1.281f,
       2.825f, -5.127f, -0.405f, 1.424f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3.2f, 6.3f, 0, 0, -3.2f, -6.3f, 0, 0,
       3.2f, 6.3f, 0, 0, 3.2f, -6.3f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -0.98f, 1.5f, 1.96f, -1.28f, -0.9f, 2.16f, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 926 Yellow Jacket, lender 910 */
    /* health, recharge, size of the people */ 200, 32, 0.76f,   /* size when ramming, turbo use, hack time */ 3, 0.8f, 1.2f,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 4500, 124, 1.3f, 0.0072f, 2.4f, O, O, 0.018f,
       O, O, O, 0, 140, 1.5f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.488f, 4.816f, -0.577f, 1.251f, -2.488f, -4.816f, -0.577f, 1.251f, 2.488f, 4.816f, -0.577f, 1.251f,
       2.488f, -4.816f, -0.577f, 1.251f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3, 6.5f, 0, 0, -3, -6.9f, 0, 0,
       3, 6.5f, 0, 0, 3, -6.9f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -1.05f, 3.24f, 1.87f, -1.35f, 0.84f, 2.07f, 0, 0, 2.4f, 0, -16.5f, 5,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 927 Twister, lender 901 */
    /* health, recharge, size of the people */ 160, 24, 0.57f,   /* size when ramming, turbo use, hack time */ 0, 1.1f, 0.6f,   /* explosion: size, strength, reach */
     { 4, 3, 12, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 1800, 165, 1.3f, 0.0085f, 2.8f, O, O, 0.028f,
       O, O, O, -0.2f, 180, 0.5f, 0, 2.2f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.688f, 4.707f, -0.304f, 1.004f, -3.057f, -4.707f, -0.067f, 1.191f, 2.688f, 4.707f, -0.304f, 1.004f,
       3.057f, -4.707f, -0.067f, 1.191f, 0.6f, 0.6f, 0.6f, 0.6f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -2.9f, 6, 0, 0, -3.3f, -5.6f, 0, 0,
       2.9f, 6, 0, 0, 3.3f, -5.6f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { 0, 2.14f, 0.89f, 0, -0.26f, 1.09f, 0, 0, 1.4f, 0, -15.5f, 3.7f,
       0, 0, 1.4f, 0, -23.5f, 5.4f, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 916 Dragula, lender 910 */
    /* health, recharge, size of the people */ 200, 32, 0.8f,   /* size when ramming, turbo use, hack time */ 3, 1, 1.2f,   /* explosion: size, strength, reach */
     { 5, 4, 14, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 5000, 140, 1.3f, 0.0074f, 2.4f, O, O, 0.019f,
       O, O, O, 0, 140, 1.5f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -3.103f, 7.775f, -1.626f, 1.295f, -3.155f, -7.775f, -1.088f, 1.834f, 3.103f, 7.775f, -1.626f, 1.295f,
       3.155f, -7.775f, -1.088f, 1.834f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3, 9, 0, 0, -3, -9, 0, 0,
       3, 9, 0, 0, 3, -9, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -0.77f, -0.28f, 0.54f, -1.07f, -2.68f, 0.74f, 0, 0, 2.6f, 0, -23, 7,
       0, 0, 2.4f, 0, -33, 9.5f, 0, 2, 1, 0, -72, 22.8f,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } }
}; }
constexpr const TmNewCarRows (&k_newcar_rows)[TM_NEWCARS] = newcar_numbers::ROWS;      /* health, recharge and size of the list of the cars come from here, too */
static TmNewCarRows s_newcar_rows[TM_NEWCARS] = { k_newcar_rows[0], k_newcar_rows[1], k_newcar_rows[2], k_newcar_rows[3] };      /* the same, changed by a mod: balance() in tm_newcars.cpp */
static_assert(TM_NEWCARS == 4 && TM_NEWCAR_FAR == 0x1F880000u);
const TmNewCarRows& tm_newcar_rows(uint32_t k) { return s_newcar_rows[k < TM_NEWCARS ? k : 0]; }

/* All 17 tables of the program that are read by vehicle+0x6C: the lender's row, then the own numbers. Called each time a car is made (1DAD9C, right after +0x6C is set), not at the start of the
 * program: a server's or a mod's numbers go into the game's own rows and are ours from then on, too. Each word is stored once and only when it is a new one, so a car of the same kind that is
 * driving at that moment never sees half a row.
 * files = false: a PC without this car's files. He drives, rams and explodes like himself there, too; only what belongs to the body is the lender's, whose body he wears: height, springs, wheels,
 * corners, views. */
void newcar_rows(uint32_t k, bool files) {
    if (k >= TM_NEWCARS) return;
    static constexpr struct { uint32_t base, size; } TAB[17] = { {0x00F37FB0u, 0x8u}, {0x00F38074u, 0x10u}, {0x00F382B8u, 0xC0u}, {0x00F3AE08u, 0x40u}, {0x00F3B410u, 0x90u}, {0x00F3C788u, 0x4u}, {0x00F3C960u, 0x40u}, {0x00F46A40u, 0x10u}, {0x00F473C4u, 0x4u}, {0x00F4748Cu, 0x4u}, {0x00F474F0u, 0x28u}, {0x00F478D8u, 0x4u}, {0x00F4793Cu, 0x4u}, {0x00F479A0u, 0x4u}, {0x00F47DF0u, 0x20u}, {0x00F5379Cu, 0x10u}, {0x00F53920u, 0x4u} };
    static constexpr uint32_t LENDER[TM_NEWCARS] = { 914, 910, 901, 910 };
    static constexpr char NAME[TM_NEWCARS][16] = { "Crazy 8", "Yellow Jacket", "Twister", "Dragula" };
    const TmNewCarRows& r = s_newcar_rows[k];
    for (const auto& t : TAB) {
        const float* own = nullptr; uint32_t body = 0;                       /* body: these words only with the car's own files (one bit each) */
        switch (t.base) {
        case 0x00F382B8u: own = files ? r.camera : nullptr; break;
        case 0x00F3AE08u: own = r.handling; body = 1u << 11 | 1u << 12; break;
        case 0x00F3B410u: own = files ? r.wheels : nullptr; break;
        case 0x00F3C960u: own = files ? r.feelers : nullptr; break;
        case 0x00F4793Cu: own = &r.turbo_use; break;
        case 0x00F479A0u: own = &r.hack_time; break;
        case 0x00F47DF0u: own = r.explosion; break;
        }
        const auto ours = [&](uint32_t i, uint32_t& w) { uint32_t o; __builtin_memcpy(&o, &own[i], 4); if ((o & 0x7FFFFFFFu) <= 0x7F800000u) w = o; };      /* O is told by its bits, whatever the compiler thinks of NaN */
        const uint32_t from = t.base + t.size * (LENDER[k] - 900u), to = t.base + t.size * (TM_NEWCAR_FAR + k);      /* wraps: that is the trick */
        for (uint32_t i = 0; i < t.size / 4u; i++) {
            uint32_t w = vm_read32(from + 4u * i);
            if (t.base == 0x00F38074u) w = (uint32_t)(uint8_t)NAME[k][4 * i] << 24 | (uint32_t)(uint8_t)NAME[k][4 * i + 1] << 16 | (uint32_t)(uint8_t)NAME[k][4 * i + 2] << 8 | (uint8_t)NAME[k][4 * i + 3];
            else if (t.base == 0x00F473C4u) w = (uint32_t)r.ram_size;
            else if (own && (files || !(i < 32u && body >> i & 1u))) ours(i, w);
            if (vm_read32(to + 4u * i) != w) vm_write32(to + 4u * i, w);
        }
    }
}
