// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_skull_test.h: for tests only (LD_SKULL_TEST=<file>): a skull and a jet before the camera instead of the title's, out of words. Included by rsx_skull.h.
 * Places are feet ahead, to the right and up from where the camera stands when the file is read, again whenever it has changed; with follow=1 they go along with it.
 *   skull=1 from=8,0,-3 to=60,0 car=52,14,-4 height=7 boom=5.7 flight=1.25 loop=9 times=1    car: the one who is caught, its middle; without the word nobody is
 *   neither skull=1 nor jet=: the title's own ones are drawn
 *   jet=14,0,-4 jetway=-1,0,0 length=32 jetend=3.4        ground=-6.5: how far under the camera the road is        t=2.5: this moment and no other */
static struct { char* text; u64 when; LONGLONG from; float eye[3], f[2]; } g_skt;
static float skt(const char* key, int i, float d)
{
    const size_t n = strlen(key); for (const char* p = g_skt.text; p && (p = strstr(p, key)) != NULL; p += n) if ((p == g_skt.text || p[-1] <= ' ') && p[n] == '=') { p += n + 1; while (i-- > 0) { while (*p && *p != ',' && *p > ' ') p++; if (*p++ != ',') return d; } return (float)atof(p); } return d;
}
static void skt_at(float o[3], float a, float r, float u) { o[0] = g_skt.eye[0] + g_skt.f[0] * a + g_skt.f[1] * r; o[1] = g_skt.eye[1] + g_skt.f[1] * a - g_skt.f[0] * r; o[2] = g_skt.eye[2] + u; }
static void skt_skull(rsx_skull* s, float t)      /* its whole life, as the title does it */
{
    memset(s, 0, sizeof *s); const float ground = skt("ground", 0, -6.5f), T = skt("flight", 0, 1.25f), grab = skt("grab", 0, 1.5f), pulled = skt("pulled", 0, 1.4f), boom = skt("boom", 0, 5.7f), h0 = skt("height", 0, 8), none = -1e9f; const int who = skt("car", 0, none) > none; float from[3], to[3], car[3] = {0};
    skt_at(from, skt("from", 0, 8), skt("from", 1, 0), skt("from", 2, -3)); skt_at(to, skt("to", 0, 60), skt("to", 1, 0), ground); if (who) skt_at(car, skt("car", 0, 50), skt("car", 1, 10), skt("car", 2, -4));
    const float u = sk_lim(t / T, 0, 1), k = 1 - (1 - u) * (1 - u), pl = who ? sk_ss(0, 1, (t - grab) / pulled) : 0, lift = who ? sk_ss(0, 1, (t - grab - pulled * .6f) / 1.2f) : 0; const float w[2] = { to[0] - from[0], to[1] - from[1] }, l = sqrtf(w[0] * w[0] + w[1] * w[1]) + 1e-3f; s->way[0] = w[0] / l; s->way[1] = w[1] / l;
    s->at[0] = from[0] + w[0] * k; s->at[1] = from[1] + w[1] * k; s->floor = to[2]; s->at[2] = from[2] + (to[2] + h0 + (14.5f - h0) * lift - from[2]) * sk_ss(0, 1, u) + .25f * sinf(t * 3); s->turn = skt("turn", 0, 0) + skt("spin", 0, 7) * t; s->age = t; s->there = sk_lim(t / .22f, 0, 1); s->lit = 1;
    s->jaw = who && t > grab ? .55f + .15f * sinf(t * 9) : sk_lim(t * 5, 0, .75f) - .25f * sk_ss(.5f, 1.2f, t); if (boom - t < .5f) s->jaw = 1; s->boom = t >= boom ? t - boom : -1; const float a = t * 6.2832f * skt("turns", 0, 2.2f), r = skt("reach", 0, 42) * sk_ss(.1f, .9f, t); s->whip_on = sk_lim((t - .15f) / .15f, 0, 1); s->whip[0] = s->at[0] + r * cosf(a); s->whip[1] = s->at[1] + r * sinf(a); s->whip[2] = s->floor + .8f;
    if (who && t >= grab && !(s->boom > 1.2f)) { s->held[0] = car[0] + (s->at[0] - car[0]) * pl; s->held[1] = car[1] + (s->at[1] - car[1]) * pl; s->held[2] = car[2] + (to[2] + 2.3f + 3 * lift - car[2]) * pl; s->held_size = skt("size", 0, 16); s->pull = pl; s->held_floor = s->held[2] - 2.3f - 3 * lift; memcpy(s->whip, s->held, 12); s->whip[2] += 1; }
}
static void skt_jet(rsx_jet* j, float t)
{
    memset(j, 0, sizeof *j); float a[3] = { skt("jetway", 0, -1), skt("jetway", 1, 0), skt("jetway", 2, 0) }; const float l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) + 1e-6f, end = skt("jetend", 0, 3.4f); for (int i = 0; i < 3; i++) a[i] /= l; skt_at(j->at, skt("jet", 0, 14), skt("jet", 1, 0), skt("jet", 2, -4));
    j->way[0] = g_skt.f[0] * a[0] + g_skt.f[1] * a[1]; j->way[1] = g_skt.f[1] * a[0] - g_skt.f[0] * a[1]; j->way[2] = a[2]; j->age = t; j->length = skt("length", 0, 32); j->seed = 5; j->heat = t < .35f ? t : t < end ? sk_lim(.35f + (t - .35f) / .25f, 0, 1) : sk_lim(1 - (t - end) / .6f, 0, 1);
}
static void skull_test(skull_set* o, u32 list)
{
    static int on = -1; if (on < 0) { const char* const e = getenv("LD_SKULL_TEST"); on = e && *e; } if (!on) return; LARGE_INTEGER c, hz; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&hz); size_t n = 0; char* const t = g_ld_frames % 15u == 0 ? skull_text("LD_SKULL_TEST", &n, &g_skt.when) : NULL;
    if (t) { free(g_skt.text); g_skt.text = t; g_skt.from = c.QuadPart; fprintf(stderr, "[skull] frame %u: a test: %.200s\n", g_ld_frames, t); } if (!g_skt.text) return;
    if (t || skt("follow", 0, 0) > 0) { const u32 a = list + 0x20u; float d[2]; for (u32 i = 0; i < 3u; i++) g_skt.eye[i] = ld_tm_be_float(a + 0x310u + 4u * i); for (u32 i = 0; i < 2u; i++) d[i] = (ld_tm_be_float(a + 0x2A0u + 4u * i) + ld_tm_be_float(a + 0x2C0u + 4u * i)) * .5f - g_skt.eye[i]; const float l = sqrtf(d[0] * d[0] + d[1] * d[1]) + 1e-6f; g_skt.f[0] = d[0] / l; g_skt.f[1] = d[1] / l; if (t) fprintf(stderr, "[skull] the eye at %.1f %.1f %.1f looks to %.3f %.3f\n", g_skt.eye[0], g_skt.eye[1], g_skt.eye[2], g_skt.f[0], g_skt.f[1]); }
    if (skt("skull", 0, 0) <= 0 && skt("jet", 0, -1e9f) <= -1e9f) return;      /* no word of either: the title's own ones stay */
    float now = (float)((double)(c.QuadPart - g_skt.from) / (double)hz.QuadPart); now = fmodf(now, skt("loop", 0, 9)); now = skt("t", 0, now); static skull_past sp; static jet_past jp; memset(&sp, 0, sizeof sp); memset(&jp, 0, sizeof jp); o->n = o->m = 0;
    if (skt("skull", 0, 0) > 0) { const int k = (int)sk_lim(skt("times", 0, 1), 1, RSX_SKULLS); for (int i = 0; i < k; i++) { rsx_skull s; memset(&sp, 0, sizeof sp); for (float x = 0; x < now; x += 1 / 60.f) { skt_skull(&s, x); skull_follow(&sp, &s); } skt_skull(&s, now); if (s.boom > 3.5f) break; skull_follow(&sp, &s); const float r[2] = { g_skt.f[1] * 22 * i, -g_skt.f[0] * 22 * i }; for (int q = 0; q < 2; q++) { s.at[q] += r[q]; s.whip[q] += r[q]; s.held[q] += r[q]; sp.lash[q] += r[q]; sp.lash_was[q] += r[q]; for (int y = 0; y < SK_DRAG; y++) sp.drag[y][q] += r[q]; } s.seed = 77u + (u32)i; o->s[o->n] = s; o->sp[o->n++] = sp; } }
    if (skt("jet", 0, -1e9f) > -1e9f) { rsx_jet j; for (float x = 0; x < now; x += 1 / 60.f) { skt_jet(&j, x); jet_follow(&jp, &j); } skt_jet(&j, now); jet_follow(&jp, &j); if (j.heat > 0) { o->j[0] = j; o->jp[0] = jp; o->m = 1; } }
}
