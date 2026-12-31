// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What the shaders of rsx_mark.hlsl are given for one Mark of the Beast (rsx_mark.h; also tools/riders/bench.cpp), and the ram's skull that stands in its pillar as a field of distances. Feet, seconds. */
#include <math.h>
#include <string.h>
#include <stdint.h>
enum { RSX_MARKS = 4, MK_STONES = 120, MK_STONE_CORNERS = 240, MK_PUFFS = 370, MK_SPARKS = 540, MK_TRAIL = 228, MK_SKULL_X = 192, MK_SKULL_Y = 152, MK_SKULL_Z = 168 };
#define MK_BOX_X 1.55f      /* the skull's field reaches so far from its middle, in halves of its size (rsx_mark.hlsl: BOX_) */
#define MK_BOX_Y 1.25f
#define MK_BOX_Z 1.40f
#define MK_HEAD 1.25f       /* how much larger the head is than it is written down in mk_head and mk_jaw (rsx_mark.hlsl: HEAD) */
typedef struct mark_params {
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];      /* as storm_params begins */
    float at[4];                    /* the middle on the ground; w: radius of the ring */
    float x[4], y[4], z[4];         /* right, ahead (one point of the star), up from the ground; w: how much is drawn, how much sucked in, seconds since hell opened (less than 0: not yet) */
    float more[4];                  /* how far cooled 0..1, height of a ceiling (0: none), a number of its own 0..1, seconds since the shot */
    float from[4];                  /* where the shell left the barrel; w: how its light flickers 0..1 */
    float disp[4];                  /* undoes exposure and tint: what glows looks the same on every map */
    float col[4];                   /* the pillar: height, its foot, strength 0..1, how far it has spread along a ceiling */
    float sk[4], skx[4], sky[4], skz[4];      /* the skull: middle, half its height; its axes; skx.w: strength 0..1, sky.w: how far his jaw is open */
} mark_params;
static float mk_lim(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float mk_ss(float a, float b, float x) { x = mk_lim((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float mk_dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void mk_unit(float v[3], const float other[3]) { const float l = sqrtf(mk_dot(v, v)); for (int i = 0; i < 3; i++) v[i] = l > 1e-6f ? v[i] / l : other[i]; }
static void mk_cross(const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static float mk_num(uint32_t s) { s ^= s >> 15; s *= 0x2C1B3C6Du; s ^= s >> 12; s *= 0x297A2D39u; s ^= s >> 15; return (float)(s & 0xFFFFFF) / 16777216.f; }
static float mk_flick(float t, float n) { return .5f + .22f * sinf(t * 31 + n * 40) + .17f * sinf(t * 53 + n * 91) + .11f * sinf(t * 97 + n * 17); }

/* ---- the skull: x to its right, y out of its face, z up; the horns end at +-1.17, his chin at -1.2 */
static float mk_cap(const float p[3], const float a[3], const float b[3], float ra, float rb) { float d[3], e[3]; for (int i = 0; i < 3; i++) { d[i] = b[i] - a[i]; e[i] = p[i] - a[i]; } const float t = mk_lim(mk_dot(d, e) / (mk_dot(d, d) + 1e-9f), 0, 1); for (int i = 0; i < 3; i++) e[i] -= d[i] * t; return sqrtf(mk_dot(e, e)) - ra - (rb - ra) * t; }
static float mk_ball(const float p[3], float x, float y, float z, float a, float b, float c) { const float q[3] = { (p[0] - x) / a, (p[1] - y) / b, (p[2] - z) / c }; const float l = sqrtf(mk_dot(q, q)), m = a < b ? (a < c ? a : c) : (b < c ? b : c); return (l - 1) * m; }
static float mk_min(float a, float b, float k) { const float h = mk_lim(.5f + .5f * (b - a) / k, 0, 1); return b + (a - b) * h - k * h * (1 - h); }
static float mk_max(float a, float b, float k) { return -mk_min(-a, -b, k); }
static float mk_line(float z, const float (*t)[2], int n) { if (z >= t[0][0]) return t[0][1]; for (int i = 1; i < n; i++) if (z >= t[i][0]) { const float f = (z - t[i][0]) / (t[i - 1][0] - t[i][0]), g = f * f * (3 - 2 * f); return t[i][1] + (t[i - 1][1] - t[i][1]) * (f * .5f + g * .5f); } return t[n - 1][1]; }
static float mk_turned(const float p[3], float x, float y, float z, float a, float b, float c, float w) { const float X = p[0] - x, Z = p[2] - z, cw = cosf(w), sw = sinf(w); const float q[3] = { X * cw + Z * sw, p[1] - y, -X * sw + Z * cw }; return mk_ball(q, 0, 0, 0, a, b, c); }
static float mk_head(float x, float y, float z)
{
    const float p[3] = { fabsf(x), y, z };
#define V3(a, b, c) (const float[3]) { a, b, c }
    /* the bare bone of the head: broad at the eyes, then long and narrow down to the mouth; half its width, half its depth and its middle by height */
    static const float W[8][2] = { { .60f, .10f }, { .50f, .20f }, { .32f, .265f }, { .14f, .255f }, { -.04f, .185f }, { -.26f, .150f }, { -.50f, .120f }, { -.68f, .085f } }, D[8][2] = { { .60f, .14f }, { .50f, .26f }, { .32f, .31f }, { .14f, .27f }, { -.04f, .21f }, { -.26f, .165f }, { -.50f, .125f }, { -.68f, .085f } }, M[5][2] = { { .60f, -.10f }, { .32f, -.02f }, { 0, .13f }, { -.40f, .26f }, { -.68f, .33f } };
    const float zc = mk_lim(z, -.68f, .60f), w = mk_line(zc, W, 8), h = mk_line(zc, D, 8), m = mk_line(zc, M, 5), dz = z - zc; float d; { const float a = p[0] / w, b = (y - m) / h; const float l = powf(powf(fabsf(a), 2.5f) + powf(fabsf(b), 2.5f), .4f); d = (l - 1) * (w < h ? w : h) * .92f; if (dz != 0) d = d > 0 ? sqrtf(d * d + dz * dz) : mk_max(d, fabsf(dz), .01f); }
    { float a[3] = { .085f, .35f, .345f }, b[3] = { .375f, .10f, .500f }; d = mk_min(d, mk_cap(p, a, b, .044f, .060f), .030f); }                /* the brows: heavy, rising outwards */
    { float a[3] = { .365f, .08f, .43f }, b[3] = { .345f, .10f, .16f }; d = mk_min(d, mk_cap(p, a, b, .050f, .044f), .03f); }                  /* the outer rim of the eye */
    { float a[3] = { .340f, .11f, .15f }, b[3] = { .165f, .25f, -.10f }; d = mk_min(d, mk_cap(p, a, b, .048f, .040f), .035f); }               /* the cheek bones */
    d = mk_max(d, -mk_turned(p, .225f, .33f, .262f, .172f, .27f, .122f, .56f), .012f);                      /* the eyes: big, dark, slanting down to the nose */
    { float a[3] = { .075f, .39f, .285f }, b[3] = { .395f, .15f, .445f }; d = mk_min(d, mk_cap(p, a, b, .040f, .058f), .012f); }                /* a ridge over them that looks down in anger */
    { const float q[3] = { p[0], 0, z }; float a[3] = { 0, 0, -.27f }, b[3] = { 0, 0, -.60f }; const float n = mk_cap(q, a, b, .006f, .082f); d = mk_max(d, -(n > m - .02f - y ? n : m - .02f - y), .012f); }      /* the open nose: pointed above, broad below */
    { float a[3] = { .088f, .40f, .04f }, b[3] = { .070f, .46f, -.27f }; d = mk_max(d, -mk_cap(p, a, b, .010f, .020f), .012f); }              /* a hollow on each side of the nose bone */
    { float a[3] = { .215f, .24f, -.02f }, b[3] = { .150f, .34f, -.34f }; d = mk_max(d, -mk_cap(p, a, b, .040f, .022f), .015f); }             /* under the cheeks he is fallen in */
    { float a[3] = { .010f, .33f, .56f }, b[3] = { .006f, .40f, .10f }; d = mk_max(d, -mk_cap(p, a, b, .008f, .010f), .010f); }               /* the seam of his brow */
    for (int i = 0; i < 5; i++) { static const float X[5] = { .026f, .074f, .098f, .118f, .136f }, Y[5] = { .410f, .375f, .315f, .250f, .185f }, Z[5] = { -.665f, -.655f, -.62f, -.57f, -.51f }, L[5] = { .10f, .13f, .085f, .080f, .075f }; float a[3] = { X[i], Y[i], Z[i] }, b[3] = { X[i] * .92f, Y[i] + .012f, Z[i] - L[i] }; d = mk_min(d, mk_cap(p, a, b, .025f, .010f), .008f); }      /* his bared teeth */
    return d;
}
static float mk_horns(float x, float y, float z)      /* sideways out of his brow, over, down and forward, the points turned out; ribs all along: narrow, sharp, no two alike */
{
    const float p[3] = { fabsf(x), y, z }; enum { N = 10 }; static const float H[N][3] = { { .14f, -.08f, .56f }, { .36f, -.17f, .68f }, { .60f, -.19f, .69f }, { .83f, -.12f, .56f }, { .97f, .02f, .33f }, { .955f, .18f, .08f }, { .86f, .34f, -.09f }, { .84f, .50f, -.15f }, { .97f, .65f, -.08f }, { 1.17f, .75f, .08f } }; float hn = 9, along = 0, s = 0;
    for (int i = 0; i < N - 1; i++) { float a[3], e[3]; for (int j = 0; j < 3; j++) { a[j] = H[i + 1][j] - H[i][j]; e[j] = p[j] - H[i][j]; } const float l2 = mk_dot(a, a), l = sqrtf(l2), t = mk_lim(mk_dot(a, e) / l2, 0, 1); for (int j = 0; j < 3; j++) e[j] -= a[j] * t; const float o = s + l * t, r = .172f * powf(mk_lim(1 - o / 2.46f, 0, 1), .72f) + .006f, v = sqrtf(mk_dot(e, e)) - r; if (v < hn) { hn = v; along = o; } s += l; }
    const float w = along * 33 + 1.1f * sinf(along * 9.3f) + .7f * sinf(along * 21.7f + 1), c = fabsf(sinf(w)), high = .026f * (.65f + .35f * sinf(floorf(w / 3.14159f) * 2.7f)); return hn - high * powf(1 - c, 2.2f) * mk_lim((2.25f - along) * 1.6f, 0, 1) + .010f;
}
static float mk_jaw(float x, float y, float z)      /* his lower jaw, hinged at (0, -.05, .02) */
{
    const float p[3] = { fabsf(x), y, z }; float d; { float a[3] = { .205f, -.08f, .10f }, b[3] = { .185f, -.03f, -.20f }; d = mk_cap(p, a, b, .038f, .055f); } { float a[3] = { .185f, -.03f, -.20f }, b[3] = { .050f, .25f, -.78f }; d = mk_min(d, mk_cap(p, a, b, .052f, .034f), .03f); } { float a[3] = { .03f, .27f, -.78f }, b[3] = { .02f, .33f, -.86f }; d = mk_min(d, mk_cap(p, a, b, .050f, .036f), .03f); }
    for (int i = 0; i < 6; i++) { const float t = i / 5.f, X = .028f + .100f * t, Y = .365f - .30f * t, Z = -.845f + .36f * t; float a[3] = { X, Y - .03f, Z }, b[3] = { X * .95f, Y + (i < 2 ? .10f : .07f), Z + .045f }; d = mk_min(d, mk_cap(p, a, b, .024f, .009f), .008f); } return d;
}
static float mk_ram(float x, float y, float z) { const float h = mk_horns(x, y, z), k = 1 / MK_HEAD, w = .80f, c = cosf(w), s = sinf(w); x *= k; y *= k; z *= k; const float Y = y + .05f, Z = z - .02f; return mk_min(h, mk_min(mk_head(x, y, z), mk_jaw(x, Y * c + Z * s - .05f, -Y * s + Z * c + .02f), .010f) * MK_HEAD, .015f); }
static void mark_skull(uint8_t* o)      /* MK_SKULL_X * Y * Z bytes: 128 the surface, 255 a half outside; blocks far from it in one go */
{
    enum { B = 8 }; const float cx = 2 * MK_BOX_X / MK_SKULL_X, cy = 2 * MK_BOX_Y / MK_SKULL_Y, cz = 2 * MK_BOX_Z / MK_SKULL_Z, far_ = .5f + .5f * B * sqrtf(cx * cx + cy * cy + cz * cz) * 1.15f;
    for (int k = 0; k < MK_SKULL_Z; k += B) for (int j = 0; j < MK_SKULL_Y; j += B) for (int i = 0; i < MK_SKULL_X / 2; i += B) {
        const float x = (i + B * .5f) * cx - MK_BOX_X, y = (j + B * .5f) * cy - MK_BOX_Y, z = (k + B * .5f) * cz - MK_BOX_Z, d = mk_ram(x, y, z); const int out_ = d > far_;
        for (int c = k; c < k + B; c++) for (int b = j; b < j + B; b++) for (int a = i; a < i + B; a++) { const uint8_t v = out_ ? 255 : (uint8_t)mk_lim(127.5f + mk_ram((a + .5f) * cx - MK_BOX_X, (b + .5f) * cy - MK_BOX_Y, (c + .5f) * cz - MK_BOX_Z) * 255, 0, 255); uint8_t* const r = o + (c * MK_SKULL_Y + b) * MK_SKULL_X; r[a] = v; r[MK_SKULL_X - 1 - a] = v; } }
#undef V3
}

static void mark_disp(float d[4], float expo, const float tint[3]) { const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(mk_lim(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) d[i] = e * (l > .01f && tint[i] > .01f ? mk_lim(powf(tint[i] / l, -.65f), .5f, 2) : 1); d[3] = e; }
/* the shot itself, as the horsemen's fire at the barrel: 1 when there is something to be seen of it */
static int mark_muzzle(const rsx_mark* m, rsx_muzzle* z)
{
    if (m->shell < 0 || m->shell >= 1.1f || (m->from[0] == 0 && m->from[1] == 0 && m->from[2] == 0)) return 0; memset(z, 0, sizeof *z); memcpy(z->at, m->from, 12); float d[3] = { m->at[0] - m->from[0], m->at[1] - m->from[1], 0 }; const float l = sqrtf(d[0] * d[0] + d[1] * d[1]) + 1e-3f; z->way[0] = d[0] / l * .06f + .002f; z->way[1] = d[1] / l * .06f; z->way[2] = .998f; z->strength = .95f; z->age = m->shell; z->which = 2; z->seed = m->seed + 77; memcpy(z->tank, m->from, 12); z->tank[2] -= 9.5f; return 1;
}
/* fills everything but the eye's and the scene's part and disp, which the caller has put in; clock: what flickers goes by it */
static void mark_mark(mark_params* p, const rsx_mark* m, float clock)
{
    static const float U[3] = { 0, 0, 1 }, F[3] = { 0, 1, 0 }; const float n = mk_num(m->seed), R = m->radius > 1 ? m->radius : 18, b = m->burst; memcpy(p->at, m->at, 12); p->at[3] = R; float z[3], y[3], x[3], h[3] = { cosf(m->heading), sinf(m->heading), 0 }; memcpy(z, m->up, 12); mk_unit(z, U); const float k = mk_dot(h, z); for (int i = 0; i < 3; i++) y[i] = h[i] - z[i] * k; mk_unit(y, F); mk_cross(y, z, x); mk_unit(x, F);
    memcpy(p->x, x, 12); memcpy(p->y, y, 12); memcpy(p->z, z, 12); p->x[3] = mk_lim(m->drawn, 0, 1); p->y[3] = mk_lim(m->suck, 0, 1); p->z[3] = b; p->more[0] = mk_lim(m->cool, 0, 1); p->more[1] = m->roof > 0 ? m->roof : 0; p->more[2] = n; p->more[3] = m->shell; memcpy(p->from, m->from, 12); p->from[3] = mk_flick(clock, n); p->eye[3] = clock;
    const float H = (m->roof > 4 && m->roof < 90 ? m->roof : 90) * (b > 0 ? 1 - .72f * expf(-b * 16) : 0), f = mk_lim((b - .95f) / 1.05f, 0, 1); p->col[0] = H; p->col[1] = H * 1.12f * f * f - 6 * (1 - f) - 34 * (1 - mk_ss(.90f, 1.20f, b));      /* so low at first that nothing of it is gone; then it rises without a step */ p->col[2] = b >= 0 && b < 2.05f ? 1.f : 0.f; p->col[3] = m->roof > 4 && m->roof < 90 ? mk_ss(.05f, .7f, b) : 0;
    /* the skull stands up in the fire, screams upwards and burns away */
    float e[3] = { p->eye[0] - m->at[0], p->eye[1] - m->at[1], 0 }; mk_unit(e, F); const float dist = sqrtf((p->eye[0] - m->at[0]) * (p->eye[0] - m->at[0]) + (p->eye[1] - m->at[1]) * (p->eye[1] - m->at[1])), close_ = 1 - mk_ss(46, 64, dist);      /* nearer than some 50 feet it stands behind, lower, smaller, and looks down at him: eyes, nose and teeth are in the picture together */
    const int low = m->roof > 4 && m->roof < 60; const float t = b, half = (low ? m->roof * .28f : 15.5f) * (1 - .28f * close_); const float up_ = low ? m->roof * .5f : 21.5f + 15 * mk_ss(-.05f, .95f, t) - close_ * (9.5f + 13 * mk_ss(-.05f, .95f, t)); for (int i = 0; i < 3; i++) p->sk[i] = m->at[i] + (i == 2 ? up_ : 0) + e[i] * R * (.30f - .70f * close_); p->sk[3] = half;
    const float tilt = (-.12f + .30f * mk_ss(.05f, .70f, t)) * (1 - close_) - .42f * close_, ct = cosf(tilt), st = sinf(tilt); for (int i = 0; i < 3; i++) { const float u = i == 2 ? 1.f : 0.f; p->sky[i] = e[i] * ct + u * st; p->skz[i] = u * ct - e[i] * st; } mk_cross(p->sky, p->skz, p->skx); p->skx[3] = t > 0 ? mk_ss(.03f, .10f, t) * (1 - mk_ss(.62f, .92f, t)) : 0; { float w[3]; for (int i = 0; i < 3; i++) w[i] = p->eye[i] - p->sk[i]; p->skx[3] *= mk_ss(1.6f, 2.6f, sqrtf(mk_dot(w, w)) / half) * mk_ss(30, 34, dist); }      /* whoever stands in the fire sees fire, not the inside of a skull */  p->sky[3] = 0; p->skz[3] = 0; if (!(p->ry[3] > 5 && p->ry[3] < 90)) p->ry[3] = dist;      /* nobody has said where his car is: in the middle of it */
}
