// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A PlayStation pad that is not there (pad_sim.h). */
#include "pad_sim.h"
#include "pad_ps.h"
#include <stdio.h>
#include <string.h>

int pad_sim_read_line(const char* line, pad_sim_state* s)
{
    unsigned b = 0; int v[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 8, 0 };
    memset(s, 0, sizeof *s); if (!strncmp(line, "gone", 4)) return 0;
    sscanf(line, "%x %d %d %d %d %d %d %d %d %d %d", &b, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9);
    s->buttons = (u16)b; s->lt = (u8)v[0]; s->rt = (u8)v[1]; s->lx = v[2]; s->ly = v[3]; s->rx = v[4]; s->ry = v[5];
    s->touch = v[6] != 0; s->mic = v[7] != 0; s->battery = (u8)(v[8] < 0 ? 0 : v[8] > 10 ? 10 : v[8]); s->cable = v[9] != 0;
    return 1;
}

static u8 stick(int v) { v = 128 + v * 127 / 32767; return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }

u32 pad_sim_report(int kind, int bluetooth, const pad_sim_state* s, u32 ms, u8 out[78])
{
    static const u8 way[16] = { 8, 0, 4, 8, 6, 7, 5, 6, 2, 1, 3, 2, 8, 0, 4, 8 };      /* up 1, down 2, left 4, right 8 */
    const u16 b = s->buttons;
    const u8 b0 = (u8)(way[b & 15] | (b & HIDPAD_X ? 0x10 : 0) | (b & HIDPAD_A ? 0x20 : 0) | (b & HIDPAD_B ? 0x40 : 0) | (b & HIDPAD_Y ? 0x80 : 0));
    const u8 b1 = (u8)((b & HIDPAD_LB ? 1 : 0) | (b & HIDPAD_RB ? 2 : 0) | (s->lt ? 4 : 0) | (s->rt ? 8 : 0) | (b & HIDPAD_BACK ? 0x10 : 0) | (b & HIDPAD_START ? 0x20 : 0) | (b & HIDPAD_LS ? 0x40 : 0) | (b & HIDPAD_RS ? 0x80 : 0));
    const u8 b2 = (u8)(s->touch ? 2 : 0); u8* p;
    memset(out, 0, 78);
    if (kind == PAD_KIND_DS4) {
        out[0] = bluetooth ? 0x11 : 0x01; if (bluetooth) out[1] = 0xC0; p = out + (bluetooth ? 3 : 1);
        p[0] = stick(s->lx); p[1] = stick(-s->ly); p[2] = stick(s->rx); p[3] = stick(-s->ry);
        p[4] = b0; p[5] = b1; p[6] = (u8)(b2 | (ms / 4 & 63) << 2); p[7] = s->lt; p[8] = s->rt; p[12] = 1;
        p[29] = (u8)(s->battery | (s->cable ? 0x10 : 0));
    } else {
        const u32 t = ms * 3000u;                      /* a third of a microsecond */
        out[0] = bluetooth ? 0x31 : 0x01; if (bluetooth) out[1] = 0x01; p = out + (bluetooth ? 2 : 1);
        p[0] = stick(s->lx); p[1] = stick(-s->ly); p[2] = stick(s->rx); p[3] = stick(-s->ry);
        p[4] = s->lt; p[5] = s->rt; p[6] = (u8)(ms / 4); p[7] = b0; p[8] = b1; p[9] = (u8)(b2 | (s->mic ? 4 : 0)); p[15] = 1;
        for (int i = 0; i < 4; i++) p[27 + i] = (u8)(t >> (8 * i));
        p[32] = p[36] = 0x80; p[52] = (u8)(s->battery | (s->cable ? 0x10 : 0)); }
    if (!bluetooth) return 64;
    const u32 crc = pad_ps_crc32(0xA1, out, 74); for (int i = 0; i < 4; i++) out[74 + i] = (u8)(crc >> (8 * i));
    return 78;
}
