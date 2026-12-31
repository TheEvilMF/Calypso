// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_mark.h: Minion's second special, the Mark of the Beast: the shell that goes up, a star that burns itself into the road, the pillar of hellfire with the ram's skull in it, slabs and stones,
 * the wall of dust, embers, the crack that cools. Included once, by rsx_live_draw.c, behind rsx_riders.h, whose means on the card it uses.
 *
 * The title's hooks say for each of its frames where marks are and how far they have come (rsx_live_draw_marks). Drawn where the horsemen are, for every player's view: the cuts in the ground, found by
 * its true depth, and the light on road, walls and cars; stones, solid bodies in the title's depth; pillar, dust and smoke into a small picture that is smoothed; embers and the shell's trail.
 * Whoever stands in the pillar sees his own car before the flames, however far behind it his camera is: rsx_live_draw_followed(frame, views, n) says for each player's view where its eye and its car are.
 * The skull is no file: a field of distances, worked out once in the background (rsx_mark_params.h). The shaders: rsx_mark.hlsl. The bench: tools/riders.
 *
 *   LD_MARK=0             none of this is drawn; rsx_live_draw_marks says so, and the title's hooks use particles
 *   LD_MARK_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_MARK_TEST=<file>   for tests: a mark before the camera, from words (rsx_hell_test.h)
 */
#ifndef RSX_MARK_H
#define RSX_MARK_H
int rsx_live_draw_marks(uint32_t frame, const rsx_mark* m, int n)
{
    AcquireSRWLockExclusive(&g_hell_lock); u32 q = 0; while (q < HELL_SETS && !(g_marks_set[q].used && g_marks_set[q].frame == frame)) q++; if (q == HELL_SETS) q = g_marks_put++ % HELL_SETS; marks_set* const o = &g_marks_set[q]; o->frame = frame; o->used = 1; o->n = 0;
    for (int i = 0; i < n && o->n < RSX_MARKS; i++) if (m[i].cool < 1 && hell_good(m[i].at, 14) && hell_good(m[i].from, 3)) o->m[o->n++] = m[i]; ReleaseSRWLockExclusive(&g_hell_lock); return hell_answer("LD_MARK");
}
static int marks_there(void) { static int off = -1; if (off < 0) off = hell_off("LD_MARK"); return g_hell.state == 2 && !off; }
static void ld_marks_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_hell.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static marks_set a; marks_now(&a, want);
    if (a.n <= 0) return; { static u64 when; hell_reload("LD_MARK_HLSL", &when, g_hell.marks, g_marks_way, MKD_PSOS, "mark"); } hell_run o; if (!hell_begin(&o, scene, zslot, want, 1)) return; ld_own_drew(OWN_MARK); D3D12_CPU_DESCRIPTOR_HANDLE over = {0};
    const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; D3D12_RESOURCE_STATES zs = see;
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, o.list, v, &view[v], o.w, o.h, q); base.pic[3] = (float)(g_ld_frames & 255u); const float car = hell_car(want, base.eye); float disp[4]; mark_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), o.tint); int order[RSX_MARKS]; float far_[RSX_MARKS]; for (int i = 0; i < a.n; i++) { far_[i] = 0; for (int k = 0; k < 3; k++) far_[i] += (a.m[i].at[k] - base.eye[k]) * (a.m[i].at[k] - base.eye[k]); int k = i; for (; k > 0 && far_[order[k - 1]] < far_[i]; k--) order[k] = order[k - 1]; order[k] = i; }
        for (int j = 0; j < a.n; j++) {      /* one after the other, the farthest first: two pillars at the same time are rare */
            const rsx_mark* const m = &a.m[order[j]]; mark_params x; memset(&x, 0, sizeof x); memcpy(&x, &base, offsetof(mark_params, at)); memcpy(x.disp, disp, 16); x.sunc[3] = x.up[3] = 0; x.ry[3] = car; x.dn[3] = sqrtf((m->at[0] - x.eye[0]) * (m->at[0] - x.eye[0]) + (m->at[1] - x.eye[1]) * (m->at[1] - x.eye[1])) + 75; mark_mark(&x, m, (m->shell > 0 ? m->shell : 0) + 3 + 50 * mk_num(m->seed)); const float R = x.at[3], b = m->burst;
            float light[4] = {0}, fire[4] = {0}, dust[4] = {0}, stones[4] = {0}, on[4] = {0}; if (x.col[2] > 0 || b < 0) memcpy(light, base.view, 16); else hell_ball(&base, m->at, 5 * R, light);
            if (x.col[2] > 0) { const float W = R * (2.1f + 1.7f * x.col[3]), lo[3] = { -W, -W, -4 }, hi[3] = { W, W, m->roof > 0 ? m->roof + 1 : x.col[0] * 1.12f + 3 }; hell_box(&base, x.at, x.x, x.y, x.z, lo, hi, fire); } else if (m->drawn > 0 && b < 0) { const float W = R * 1.1f, lo[3] = { -W, -W, -.6f }, hi[3] = { W, W, 12 }; hell_box(&base, x.at, x.x, x.y, x.z, lo, hi, fire); }
            if (b >= 0 && b < 3.1f) { const float W = R * (.85f + 3.5f * (1 - expf(-2.1f * b))) + 12, lo[3] = { -W, -W, -6 }, hi[3] = { W, W, 17 }; hell_box(&base, x.at, x.x, x.y, x.z, lo, hi, dust); } if (m->drawn > 0 && (b < 0 || (b > .9f && m->cool < 1))) { const float W = R + 11, lo[3] = { -W, -W, -3 }, hi[3] = { W, W, b < 0 ? 14.f : 38.f }; hell_box(&base, x.at, x.x, x.y, x.z, lo, hi, dust); }
            if (b >= 0 && m->cool < .9f) { const float W = 150, lo[3] = { -W, -W, -8 }, hi[3] = { W, W, 92 }; hell_box(&base, x.at, x.x, x.y, x.z, lo, hi, stones); } if (x.more[1] <= 0 && b > .1f && b < 6.2f) { const float W = R * 2.6f + 14, lo[3] = { -W, -W, 45 }, hi[3] = { W, W, 172 }; hell_box(&base, x.at, x.x, x.y, x.z, lo, hi, dust); }      /* the smoke over the pillar */
            if (m->shell < 2.1f && (m->from[0] != 0 || m->from[1] != 0 || m->from[2] != 0)) { static const float ax[3] = { 1, 0, 0 }, ay[3] = { 0, 1, 0 }, az[3] = { 0, 0, 1 }; const float hz = 60 * m->shell + 560 * m->shell * m->shell, lo[3] = { -10, -10, -4 }, hi[3] = { 19, 14, (hz < 150 ? hz : 150) + 8 }; hell_box(&base, m->from, ax, ay, az, lo, hi, dust); }      /* the shell's trail */
            hell_join(on, fire); hell_join(on, dust);
            float grain = 2; const float area = (fire[2] - fire[0]) * (fire[3] - fire[1]) + (dust[2] - dust[0]) * (dust[3] - dust[1]) * .30f; while (grain < 4 && area > 520000 * grain * grain) grain += .5f; const float shrunk = 1 / grain; x.pic[2] = grain; for (int k = 0; k < 4; k++) x.part[k] = k < 2 ? floorf(on[k] * shrunk) : ceilf(on[k] * shrunk);
            const u32 at = o.at + (v * RSX_MARKS + (u32)j) * HELL_MARK; memcpy(g_hell.cb_map + at, &x, sizeof x); o.thing = o.all = o.cb + at; const float all[4] = { 0, 0, (float)o.w, (float)o.h }, *const see_ = base.view; o.look = o.first; if (zs != HELL_TEXT) { tmfx_state(o.depth, zs, HELL_TEXT); zs = HELL_TEXT; }
            tmfx_state(o.pic, see, draw); hell_to(1, &o.to, NULL); storm_port(all, 1); if (light[2] > light[0]) { storm_rect(light, 1); hell_draw(&o, MKD_GROUND, 3, 1); }
            if (stones[2] > stones[0]) { tmfx_state(o.depth, zs, D3D12_RESOURCE_STATE_DEPTH_WRITE); hell_to(1, &o.to, &o.dsv); storm_port(see_, 1); storm_rect(see_, 1); hell_draw(&o, MKD_STONE, MK_STONE_CORNERS, MK_STONES); tmfx_state(o.depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, HELL_TEXT); zs = HELL_TEXT; }
            if (on[2] > on[0]) {
                tmfx_state(g_hell.t[0], see, draw); tmfx_state(g_hell.t[1], see, draw); hell_to(2, o.rt, NULL); storm_port(all, shrunk); storm_rect(on, shrunk); hell_draw(&o, MKD_EMPTY, 3, 1); if (fire[2] > fire[0]) { storm_rect(fire, shrunk); hell_draw(&o, x.col[2] > 0 ? MKD_PILLAR : MKD_RISE, 3, 1); } if (dust[2] > dust[0]) { storm_port(see_, shrunk); storm_rect(dust, shrunk); hell_draw(&o, MKD_PUFF, 6, MK_PUFFS); storm_port(all, shrunk); }
                tmfx_state(g_hell.t[0], draw, see); tmfx_state(g_hell.t[1], draw, see); tmfx_state(g_hell.t[2], see, draw); hell_to(1, &o.rt[2], NULL); storm_rect(on, shrunk); hell_draw(&o, MKD_SOFT, 3, 1); tmfx_state(g_hell.t[2], draw, see); hell_to(1, &o.to, NULL); o.look = o.soft; storm_port(all, 1); storm_rect(on, 1); hell_draw(&o, MKD_OVER, 3, 1);
            }
            o.look = o.soft; hell_to(1, &o.to, NULL); storm_port(see_, 1); storm_rect(see_, 1); if (m->drawn > 0) hell_draw(&o, MKD_SPARK, 6, MK_SPARKS); if (m->shell > 0 && m->shell < 2) hell_draw(&o, MKD_TRAIL, MK_TRAIL, 1); tmfx_state(o.pic, draw, see);
            if (cover && on[2] > on[0] && ups_cover(g.list, &over)) { hell_to(1, &over, NULL); storm_port(all, 1); storm_rect(on, 1); hell_draw(&o, MKD_COVER, 3, 1); storm_port(see_, 1); storm_rect(see_, 1); if (stones[2] > stones[0]) hell_draw(&o, MKD_COVER_STONE, MK_STONE_CORNERS, MK_STONES); ups_cover_done(g.list); }
        }
    }
    if (zs != see) tmfx_state(o.depth, zs, see); { static double sum[3]; char s[48]; snprintf(s, sizeof s, "; %d now", a.n); hell_cost("mark", &o, g_gp.marks, &g_gp.n_marks, sum, s); }
}
#endif
