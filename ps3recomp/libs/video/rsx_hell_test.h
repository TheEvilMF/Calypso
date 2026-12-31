// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_hell_test.h: for tests only: both attacks of Minion before the camera, out of words, without the tank. Included by rsx_riders.h.
 * Places are feet ahead and to the right from where the camera stands when the file is read, again whenever it has changed.
 *   LD_RIDERS_TEST: from=20,-8 to=130,20: the tank's middle and whom he shoots at     speed=230     side=0
 *   LD_MARK_TEST:   mark=110,0 from=20,-8 radius=18 turn=12 roof=0
 *   both: car=22: so far before the camera the car stands that it follows     ground=-6.5: how far under the camera the road is     z=12.5: or its height in the world     world=1: the places are those of the world (x,y)     hill=.1,0: how steeply the ground rises, feet a foot in x and in y     seed=5     every=7: again after so many seconds     t=2.5: this moment and no other     wait=3: nothing before that */
typedef struct { char* text; u64 when; LONGLONG from; float eye[3], f[2]; int on; float now; u32 turn; } hell_words;
static hell_words g_rdt = { NULL, 0, 0, { 0 }, { 0 }, -1 }, g_mkt = { NULL, 0, 0, { 0 }, { 0 }, -1 };
static int hell_test_on(const char* env) { const char* const e = getenv(env); return e && *e; }
static float hw(const hell_words* w, const char* key, int i, float d) { const size_t n = strlen(key); for (const char* p = w->text; p && (p = strstr(p, key)) != NULL; p += n) if ((p == w->text || p[-1] <= ' ') && p[n] == '=') { p += n + 1; while (i-- > 0) { while (*p && *p != ',' && *p > ' ') p++; if (*p++ != ',') return d; } return (float)atof(p); } return d; }
static void hw_at(const hell_words* w, const char* key, float a, float r, float o[3])
{
    a = hw(w, key, 0, a); r = hw(w, key, 1, r); if (hw(w, "world", 0, 0) > 0) { o[0] = a; o[1] = r; } else { o[0] = w->eye[0] + w->f[0] * a + w->f[1] * r; o[1] = w->eye[1] + w->f[1] * a - w->f[0] * r; } o[2] = hw(w, "z", 0, w->eye[2] + hw(w, "ground", 0, -6.5f)); float m[2] = { hw(w, "hillat", 0, o[0]), hw(w, "hillat", 1, o[1]) }; o[2] += (o[0] - m[0]) * hw(w, "hill", 0, 0) + (o[1] - m[1]) * hw(w, "hill", 1, 0);
}
static void hw_up(const hell_words* w, float up[3]) { up[0] = -hw(w, "hill", 0, 0); up[1] = -hw(w, "hill", 1, 0); up[2] = 1; rd_unit(up); }
static float hell_test_car(float said) { const float a = g_mkt.text ? hw(&g_mkt, "car", 0, 0) : 0, b = g_rdt.text ? hw(&g_rdt, "car", 0, 0) : 0; return a > 0 ? a : b > 0 ? b : said; }
static int hell_words_now(hell_words* w, const char* env, u32 want)      /* 1: there is a test, w->now its time */
{
    if (w->on < 0) w->on = hell_test_on(env); if (!w->on) return 0; u32 list = 0; for (u32 k = 0; k < 4u; k++) if (ld_tm_be_u32(TM_VIEWS + k * TM_VIEWS_STEP) == want) list = TM_VIEWS + k * TM_VIEWS_STEP; if (!list) return w->text != NULL && w->now >= 0;
    LARGE_INTEGER c, hz; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&hz); size_t n = 0; char* const t = g_ld_frames % 15u == 0 || !w->text ? skull_text(env, &n, &w->when) : NULL;
    if (t) {
        free(w->text); w->text = t; w->from = c.QuadPart; const u32 a = list + 0x20u; float d[2]; for (u32 i = 0; i < 3u; i++) w->eye[i] = ld_tm_be_float(a + 0x310u + 4u * i); for (u32 i = 0; i < 2u; i++) d[i] = (ld_tm_be_float(a + 0x2A0u + 4u * i) + ld_tm_be_float(a + 0x2C0u + 4u * i)) * .5f - w->eye[i];
        const float l = sqrtf(d[0] * d[0] + d[1] * d[1]) + 1e-6f; w->f[0] = d[0] / l; w->f[1] = d[1] / l; fprintf(stderr, "[%s] frame %u: %.200s; the eye at %.1f %.1f %.1f looks to %.3f %.3f\n", env, g_ld_frames, t, w->eye[0], w->eye[1], w->eye[2], w->f[0], w->f[1]);
    }
    if (!w->text) return 0; const double s = (double)(c.QuadPart - w->from) / (double)hz.QuadPart - hw(w, "wait", 0, 0), e = hw(w, "every", 0, 11); w->turn = s > 0 ? (u32)(s / e) : 0; w->now = hw(w, "t", 0, s < 0 ? -1.f : (float)(s - w->turn * e)); return w->now >= 0;
}
static void riders_test(riders_set* o, u32 want)
{
    if (!hell_words_now(&g_rdt, "LD_RIDERS_TEST", want)) return; const hell_words* const w = &g_rdt; static const float shot[4] = { .40f, .78f, 1.16f, 1.75f }; float a[3], b[3], way[3], up[3]; hw_at(w, "from", 20, -8, a); hw_at(w, "to", 130, 20, b); hw_up(w, up); for (int i = 0; i < 3; i++) way[i] = b[i] - a[i]; const float far_ = sqrtf(rd_dot(way, way)), v = hw(w, "speed", 0, 230); rd_unit(way); const u32 seed = (u32)hw(w, "seed", 0, 5) + w->turn * 16u; o->n = o->m = o->k = o->np = 0;
    const float flat[3] = { way[0], way[1], 0 }; const float right[3] = { way[1], -way[0], 0 }; const float land = far_ / v; o->now = w->now;
    for (int i = 0; i < 4; i++) {
        const float t = w->now - shot[i]; if (t < 0) continue; const float side = hw(w, "side", 0, 0) * (float)(i - 1.5f); const int last = i == 3;
        if (t < 1.9f) { rsx_muzzle* const m = &o->z[o->m++]; memset(m, 0, sizeof *m); for (int k = 0; k < 3; k++) { m->at[k] = a[k] + way[k] * 13 + (k == 2 ? 7.f : 0) + right[k] * ((i & 1) ? -.6f : .6f); m->tank[k] = a[k]; } memcpy(m->way, way, 12); m->strength = last ? 1.f : .72f; m->age = t; m->which = i; m->seed = seed + (u32)i + 4u; }
        float a13[3]; for (int k = 0; k < 3; k++) a13[k] = a[k] + way[k] * 13;
        if (t < land) { rsx_rider* const r = &o->r[o->n]; memset(r, 0, sizeof *r); float lean[3]; rsx_rider_way(i, rsx_rider_share(t / land), a13, b, r->at, r->way, lean); for (int k = 0; k < 3; k++) { r->at[k] += right[k] * side; r->up[k] = lean[k] + up[k] - (k == 2); o->v[o->n][k] = r->way[k] * v * (.565f + .87f * t / land); } o->n++; r->age = t; r->which = i; r->seed = seed + (u32)i; }
        else if (t - land < 4.5f) { rsx_hit* const h = &o->h[o->k++]; memset(h, 0, sizeof *h); for (int k = 0; k < 3; k++) h->at[k] = b[k] + right[k] * side; memcpy(h->up, up, 12); h->strength = last ? 1.f : .8f; h->age = t - land; h->which = i; h->seed = seed + (u32)i + 8u; }
        rsx_rider r = {0}; r.which = i; r.seed = seed + (u32)i; const float n = rd_num(r.seed), S = RD_SIZE(i); for (float u = 0; u < land && u < t && o->np < RD_PRINTS; u += 1 / 240.f) { r.age = u; const float r0 = rd_ran(&r, n); r.age = u + 1 / 240.f; const float r1 = rd_ran(&r, n); for (int k = 0; k < 4 && o->np < RD_PRINTS; k++) if (floorf(r0 - k_rd_beat[k]) != floorf(r1 - k_rd_beat[k]) && t - u < 3) { rd_print* const p = &o->p[o->np++]; float at[3], w_[3], l_[3]; rsx_rider_way(i, rsx_rider_share(u / land), a13, b, at, w_, l_); const float ah = (k < 2 ? 2.6f : -.2f) * S, sd = ((k & 1) ? -.45f : .45f) * S; for (int j = 0; j < 3; j++) { p->at[j] = at[j] + w_[j] * ah + right[j] * side + (j == 0 ? w_[1] : j == 1 ? -w_[0] : 0) * sd; p->way[j] = w_[j]; } memcpy(p->up, up, 12); p->born = o->now - (t - u); p->size = 1.30f * S; p->which = i; p->seed = r.seed; } }
    }
}
static void marks_test(marks_set* o, u32 want)
{
    if (!hell_words_now(&g_mkt, "LD_MARK_TEST", want)) return; const hell_words* const w = &g_mkt; const float t = w->now; o->n = 0; if (t >= 9) return; rsx_mark* const m = &o->m[o->n++]; memset(m, 0, sizeof *m); hw_at(w, "mark", 110, 0, m->at); hw_at(w, "from", 20, -8, m->from); m->from[2] += 9; hw_up(w, m->up); m->heading = hw(w, "turn", 0, 12) * .0174533f; m->radius = hw(w, "radius", 0, 18); m->shell = t; m->drawn = mk_lim((t - .7f), 0, 1); m->suck = mk_lim((t - 1.7f) / .2f, 0, 1); m->burst = t - 1.9f; m->cool = mk_lim((t - 2.9f) / 6.1f, 0, 1); m->roof = hw(w, "roof", 0, 0); m->seed = (u32)hw(w, "seed", 0, 5) + w->turn;
}
/* the marks of this frame, those of the test instead when there is one */
static void marks_now(marks_set* a, u32 want) { u32 old = HELL_OLD; a->n = 0; AcquireSRWLockShared(&g_hell_lock); for (u32 k = 0; k < HELL_SETS; k++) if (g_marks_set[k].used && want - g_marks_set[k].frame < old) { old = want - g_marks_set[k].frame; *a = g_marks_set[k]; } ReleaseSRWLockShared(&g_hell_lock); marks_test(a, want); }
