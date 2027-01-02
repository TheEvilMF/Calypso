// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * tm_honors_menu.cpp: names that glow in the menus' films, and the switch GHOST AURA on the seven pages with a car (tm_honors.h).
 *
 * Names. The films write a player's name into a text field `<clip>.DynText`. A field whose name has an effect gets a MARK as its color: the effect's main color with the lowest two bits of red, green
 * and blue replaced by a number. The renderer knows these letters by it and draws the effect over them (rsx_names.h); where it cannot, the name stands there in that color, still and easy to read.
 */
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include "tm_guest.h"
#include "tm_honors.h"
#include "rsx_live_draw.h"

namespace {
uint32_t s_frame;
/* ---- the marks ---- */
struct Style { rsx_name n; uint32_t seen; bool there; }; Style s_style[RSX_NAMES]; bool s_told_any;
uint32_t rgb(const uint8_t c[3]) { return (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]; }
uint32_t main_color(const TmHonor& h)
{
    static const uint8_t WHICH[13] = { 0, 0, 0, 3, 1, 1, 1, 1, 1, 0, 1, 0, 1 }; const uint32_t w = WHICH[h.effect]; uint32_t c = w == 3u ? 0xFFD040u : rgb(h.rgb[w]);
    const uint32_t r = c >> 16, g = c >> 8 & 255u, b = c & 255u, light = (r * 54u + g * 183u + b * 19u) >> 8; if (light < 48u) { const uint32_t up = 64u - light; c = (r + up > 255u ? 255u : r + up) << 16 | (g + up > 255u ? 255u : g + up) << 8 | (b + up > 255u ? 255u : b + up); } return c;      /* never black on black, if no effect can be drawn */
}
uint32_t mark_of(const TmHonor& h)      /* 0: none to be had */
{
    int at = -1; for (int i = 0; i < RSX_NAMES; i++) { Style& s = s_style[i]; if (s.there && s.n.effect == h.effect && s.n.speed == h.speed && !memcmp(s.n.rgb, h.rgb, 9)) { s.seen = s_frame; return s.n.mark; } if (at < 0 && (!s.there || s_frame - s.seen > 300u)) at = i; }
    if (at < 0) return 0; static const uint32_t TAKEN[] = { 0x93805Fu, 0x99928Bu, 0x4A241Cu, 0xC9BDA5u, 0xFFFFFFu, 0x000000u, 0xAAA79Eu }; const uint32_t c = main_color(h) & 0xFCFCFCu;
    for (uint32_t k = 0; k < 64u; k++) { const uint32_t v = (k + (uint32_t)at * 7u) & 63u, m = c | (v >> 4 & 3u) << 16 | (v >> 2 & 3u) << 8 | (v & 3u); bool free = true; for (const uint32_t t : TAKEN) free &= t != m; for (const Style& s : s_style) free &= !s.there || s.n.mark != m;
        if (free) { Style& s = s_style[at]; s.n.mark = m; s.n.effect = h.effect; s.n.speed = h.speed; memcpy(s.n.rgb, h.rgb, 9); s.seen = s_frame; s.there = true; s_told_any = false; return m; } }
    return 0;
}

/* ---- a page's film ---- */
struct Film : Frame {
    uint32_t movie; Film(ppu_context* ctx, uint32_t m) : Frame(ctx), movie(m) {}
    uint32_t path(const std::string& s) { const uint32_t at = local(0x60u); uint32_t i = 0; for (; i < 0x7Fu && i < s.size(); i++) vm_write8(at + i, (uint8_t)s[i]); vm_write8(at + i, 0); return at; }
    uint32_t code(uint32_t at) const { return vm_read32(vm_read32(vm_read32(movie) + at)); }
    bool get(const std::string& name, double& d)
    {
        const uint32_t v = local(0); vm_write64(v, 0); vm_write64(v + 8u, 0); if (!(call(code(0x44u), movie, v, path(name)) & 0xFFu) || (vm_read32(v + 4u) & 0x3Fu) != 3u) return false;
        const uint64_t u = vm_read64(v + 8u); memcpy(&d, &u, 8); return true;
    }
    void set(const std::string& name, double d) { const uint32_t v = local(0x10u); uint64_t u; memcpy(&u, &d, 8); vm_write32(v, 0); vm_write32(v + 4u, 3u); vm_write64(v + 8u, u); call(code(0x40u), movie, path(name), v, 1); }
};
struct Field { uint32_t is, was, movie, set; };      /* the mark it has; the film's own color; when it was set */
std::unordered_map<std::string, Field> s_field;
}   // namespace

void tm_honors_mark(ppu_context* ctx, uint32_t movie, const char* path, const TmHonor* h)
{
    if (!movie || (!h && s_field.empty())) return; const auto it = s_field.find(path); const bool knows = it != s_field.end() && it->second.movie == movie; const uint32_t m = h && h->effect ? mark_of(*h) : 0u;
    if (!knows) { if (!m) return; Film f(ctx, movie); double d; if (!f.get(std::string(path) + ".DynText.textColor", d)) { static int no; if (no++ < 6) fprintf(stderr, "[honor] the film has no text field %s\n", path); return; } f.set(std::string(path) + ".DynText.textColor", (double)m); s_field[path] = { m, (uint32_t)d, movie, s_frame };
        static int said; if (said++ < 40) fprintf(stderr, "[honor] %s: color %06X for %06X, name %u\n", path, m, (uint32_t)d, h->effect); return; }
    Field& k = it->second; if (k.is == m && s_frame - k.set < 15u) return;      /* a film's time line makes its fields anew: every now and then once more */
    Film f(ctx, movie); f.set(std::string(path) + ".DynText.textColor", (double)(m ? m : k.was)); if (m) { k.is = m; k.set = s_frame; } else s_field.erase(it);
}

void tm_honors_marks_frame(ppu_context*, bool)
{
    s_frame++; static int have = -1; int n = 0; rsx_name all[RSX_NAMES]; for (const Style& s : s_style) if (s.there && s_frame - s.seen < 120u) all[n++] = s.n;      /* the picture is a frame or two behind */
    static uint32_t last; uint32_t sum = (uint32_t)n; for (int i = 0; i < n; i++) sum = sum * 31u + all[i].mark; if (n != have || sum != last || !s_told_any) { have = n; last = sum; s_told_any = true; rsx_live_draw_names(all, n); }
}

/* ---- the switch ---- */
void tm_honors_page(ppu_context*, uint32_t page, uint32_t pad, uint32_t car)      /* what the aura of the turning car needs to know (tm_aura.cpp) */
{
    if (!pad) tm_aura_shown = { page, car, vm_read32(0x0194B524u), car ? tm_honors_own(car) : 0 };
}
