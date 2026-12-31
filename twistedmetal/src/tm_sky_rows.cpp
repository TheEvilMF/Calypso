// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* TIME OF DAY and WEATHER on the pages GAME SETUP for one, two and four players (three play on the last one, too). BCUS98106 1.06.
 *
 * The rows are made as the title makes its own, at the end of its list; the list's own way from row to row (two tables of bytes) leads to them behind the row with the map. Each needs a clip in the page's film: the one row of clips
 * it has to spare on the page for one player, and copies of the last one (tm_sky_rows_movie). A film without them, from a mod: no rows, all else is as it was.
 * The title places its rows itself in every picture, 8, 17 and 21 of them, whatever the list has. So all rows are placed here once more behind its page's own turn, and nothing of that is seen, the film is drawn later.
 * The choice (tm_sky_row) is made with ACCEPT: entered anew it stands on AS MADE, as the title's rows on their defaults; back from a match it is what it was; DEFAULT sets AS MADE. */
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include "tm_guest.h"
#include "tm_sky_rows.h"
#include "tm_cage_page.h"      /* tm_text_own */
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

/* ---- words ---- */
static uint32_t own(std::atomic<uint32_t>& at, const char* s)
{
    uint32_t a = at.load(std::memory_order_acquire); if (a) return a;
    const std::u16string t(s, s + strlen(s)); at.store(a = tm_text_own(t.c_str()), std::memory_order_release); return a;
}
uint32_t tm_sky_label(int row) { static std::atomic<uint32_t> at[TM_SKY_ROWS]; return own(at[row], row ? "WEATHER" : "TIME OF DAY"); }
uint32_t tm_sky_value(int row, int i) { static std::atomic<uint32_t> at[TM_SKY_ROWS][WX_KINDS]; if (i < 0 || i >= TM_SKY_VALUES[row]) i = 0; return own(at[row][i], row ? tm_sky_kind_word(TM_SKY_KIND_ORDER[i]) : tm_sky_hour_word(i)); }
uint32_t tm_sky_hint(int row) { static std::atomic<uint32_t> at[TM_SKY_ROWS]; return own(at[row], row ? "Weather: Clear, rain, fog or snow. It is for the looks only, the cars drive the same." : "Time of Day: Fight by day or by night. Everybody in the match sees the same."); }
/* How wide the letters are in the head of the room and in the list (the film's font "Recreant Dirty" at 22), in eighths, from the space on. */
static const uint8_t k_wide[95] = {
    49, 49, 59, 98, 98, 156, 117, 39, 59, 59, 78, 106, 49, 59, 49, 64, 98, 98, 98, 98, 102, 98, 98, 91, 95, 98, 43, 49, 108, 106, 106, 78,
    141, 98, 98, 98, 98, 88, 78, 98, 108, 49, 59, 98, 78, 130, 102, 98, 98, 98, 98, 98, 91, 102, 102, 147, 105, 98, 88, 59, 69, 59, 97, 91,
    54, 88, 85, 88, 88, 88, 49, 88, 88, 49, 49, 88, 49, 127, 88, 88, 88, 88, 59, 78, 49, 88, 78, 117, 78, 78, 78, 59, 39, 59, 106 };
static int wide(const std::u16string& s) { int w = 0; for (char16_t c : s) w += c >= 32 && c < 127 ? k_wide[c - 32] : 80; return (w + 7) / 8; }
/* A map's name on one line: without the letter for its size, then "&" for "and", then without its last words. */
static std::u16string one_line(std::u16string s, int most)
{
    const auto cut = [&](size_t at) { s.resize(at); while (!s.empty() && (s.back() == u' ' || s.back() == u',' || s.back() == u'&')) s.pop_back(); };
    if (wide(s) > most) if (const size_t i = s.rfind(u" ("); i != s.npos && i) cut(i);
    if (wide(s) > most && !s.rfind(u"The ", 0)) s.erase(0, 4);
    if (wide(s) > most) if (const size_t i = s.find(u" and "); i != s.npos) { s.replace(i, 5, u" & "); if (wide(s) > most) if (const size_t e = s.rfind(u' '); e != s.npos && e > i + 2) cut(e); }
    while (wide(s) > most) { const size_t i = s.rfind(u' '); if (i == s.npos || !i) break; cut(i); }
    return s;
}
void tm_sky_behind(uint32_t at, uint32_t name, uint8_t b, int most)
{
    std::u16string s; for (uint32_t n = 0; name && n < 48u; n++) { const uint16_t c = vm_read16(name + 2u * n); if (!c) break; s += (char16_t)c; }
    char w[32]; tm_sky_words(b, w, sizeof w); if (*w) { s = one_line(s, most); if (!s.empty()) s += u'\n'; for (int i = 0; w[i]; i++) s += (char16_t)(i && w[i - 1] != ' ' ? tolower(w[i]) : w[i]); }      /* as the names of the maps are written */
    uint32_t n = 0; for (char16_t c : s) vm_write16(at + 2u * n++, (uint16_t)c); vm_write16(at + 2u * n, 0);
}

namespace {
enum { P_ONE, P_TWO, P_FOUR, P_ROOM, PAGES };
struct Page {
    uint32_t table, text;                                      /* the page's functions; the title asks for its last text, all rows are there */
    uint32_t list_from; uint16_t list;                         /* who asks for the list; where the page keeps it */
    uint8_t rows, after;                                       /* the title's own; the row ours come behind: MAP SELECT or MAP VARIATION */
    double x, y, step; uint32_t shown;                         /* where the first row stands and the way to the next; how many the page has room for */
    uint16_t hint, a, b;                                       /* the hint (not seen); where a row's text stands (not seen either): a height of letters, a place */
    uint32_t hint_clip; uint16_t fresh;                        /* in the menus' object: the page one comes from when it begins anew */
    uint32_t fn[5];                                            /* once a picture; it opens (r4: from where); ACCEPT; BACK; DEFAULT. Reached through tables only */
};
constexpr Page k_pages[3] = {
    { 0x00D04FC0u, 0x003EDF68u, 0x003EDD2Cu, 0x1F4,  8, 2, 180.0, 175.0, 37.0, 0x00F5264Cu, 0x21C, 0x1D2, 0x1D6, 0x00CC93B4u, 0x3B60, { 0x003EEEB0u, 0x003EE0B0u, 0x003EF350u, 0x003EF420u, 0x003EF490u } },
    { 0x00D05040u, 0x003F2CC8u, 0x003F2990u, 0x2F4, 17, 1, 270.0, 100.0, 30.0, 0x00F52654u, 0x334, 0x2D2, 0x2D6, 0x00CC94F8u, 0x3AC4, { 0x003F49B0u, 0x003F30B0u, 0x003F4F9Cu, 0x003F5108u, 0x003F5178u } },
    { 0x00D050C0u, 0x003F93B8u, 0x003F9010u, 0x314, 21, 1, 270.0, 100.0, 30.0, 0x00F526F0u, 0x344, 0x2F2, 0x2F6, 0x00CC964Cu, 0x3AC0, { 0x003FB428u, 0x003FA058u, 0x003FC118u, 0x003FC2E0u, 0x003FC350u } } };
constexpr uint32_t MENUS = 0x00F52408u, FILM = 0x58u, L_ROWS = 0x1Cu, L_COUNT = 0x20u, L_PLACE = 0x30u, L_NEXT = 0x3Cu, L_BACK = 0x40u, OFF = 4u /* a row's flag: it cannot be chosen now */;
constexpr uint32_t ROW = 0x005D8C24u /* (list + 4, i) */, FLAG_IS = 0x005CE198u, FLAG_SET = 0x005CE164u, CHOOSE = 0x005F1DB8u, ADD = 0x005E696Cu, TO_LIST = 0x005F1874u, TEXT = 0x005F7F54u;

std::atomic<unsigned> s_lines{ 0 };      /* a bit for each page whose film has the clips */
struct Ours { uint32_t page = 0, box[TM_SKY_ROWS] = {}; int shown[TM_SKY_ROWS] = {}, top = 0; } s[3];
tm_ppu_fn s_was[3][5];

uint32_t text8(uint32_t at, const char* t) { uint32_t i = 0; do vm_write8(at + i, (uint8_t)t[i]); while (t[i++]); return at; }
int place(uint32_t list) { return (int8_t)vm_read8(list + L_PLACE); }
bool mine(int k, uint32_t page) { return page && s[k].page == page && s[k].box[0] && s[k].box[1]; }
uint8_t chosen(int k) { return tm_sky_chosen(place(s[k].box[0]), place(s[k].box[1])); }
void show(Frame& f, int k, uint8_t b) { for (int r = 0; r < TM_SKY_ROWS; r++) f.call(CHOOSE, s[k].box[r], (uint32_t)tm_sky_place(r, b)); }
void clip(Frame& f, uint32_t page, const char* name, bool there) { f.call(0x005E2E80u, page, text8(f.local(0), name), there); }

/* Every row where it belongs, those that are scrolled away or have no use now without their words: as 003EE710, 003F39D8 and 003FA370 do it, in the order the cursor goes, and with ours. */
void lay_out(Frame& f, int k, uint32_t page)
{
    const Page& p = k_pages[k]; const uint32_t list = vm_read32(page + p.list), n = vm_read8(list + L_COUNT), next = vm_read32(list + L_NEXT); const int room = std::max(1, (int)vm_read32(p.shown)), at = place(list); if (!vm_read32(page + FILM) || !next) return;
    int in[32], count = 0, sel = 0; for (uint32_t i = 0, r = 0; i < n && i < 32u && r < n; i++, r = vm_read8(next + r)) { if (f.call(FLAG_IS, f.call(ROW, list + 4u, r), OFF)) { f.call(0x005E4540u, page, r, 0); continue; } if ((int)r == at) sel = count; in[count++] = (int)r; }
    int& top = s[k].top; if (sel < top) top = sel; else if (sel >= top + room) top = sel - room + 1; top = std::clamp(top, 0, std::max(0, count - room));
    constexpr double LAST = 580; const int in_view = std::min(count, room); const double step = in_view > 1 ? std::min(p.step, (LAST - p.y) / (in_view - 1)) : p.step;      /* where the last of the title's 17 rows for two players stands: one more under it would lie on the words of the buttons */
    clip(f, page, "arrow_up", top > 0); clip(f, page, "arrow_down", top + room < count);
    for (int i = 0; i < count; i++) {
        const bool there = i >= top && i < top + room; char name[16]; snprintf(name, sizeof name, "line%d", in[i]);
        if (there) { const uint32_t at_name = text8(f.local(0), name); f.c->gpr[3] = page; f.c->gpr[4] = at_name; f.c->fpr[1] = p.x; f.c->fpr[2] = p.y + step * (i - top); f.run(0x005E4FC0u); }
        clip(f, page, name, there);      /* one that is scrolled away still lies where it was: the mouse would find it there */
        f.call(0x005E4540u, page, (uint32_t)in[i], there); }
}

template <int K> void turn(ppu_context* ctx)      /* once a picture */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; s_was[K][0](ctx); drain(ctx); if (!mine(K, page)) return;
    Frame f(ctx); const Page& p = k_pages[K]; const int at = place(vm_read32(page + p.list)) - p.rows;
    for (int r = 0; r < TM_SKY_ROWS; r++) if (const int i = place(s[K].box[r]); i != s[K].shown[r]) { f.call(0x005E43FCu, page, p.rows + (uint32_t)r, tm_sky_label(r), tm_sky_value(r, i)); s[K].shown[r] = i; }
    if (at >= 0 && at < TM_SKY_ROWS) { const uint32_t w = tm_sky_hint(at), box = vm_read32(page + p.hint); if (box) f.call(0x005FB6D0u, vm_read32(box + 0x10u), w); f.call(0x005DE72Cu, page, p.hint_clip, w); }
    lay_out(f, K, page);
}
template <int K> void open(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], from = (uint32_t)ctx->gpr[4]; s_was[K][1](ctx); drain(ctx); if (!mine(K, page)) return;
    if (from == vm_read32(vm_read32(MENUS) + k_pages[K].fresh)) tm_sky_row(0);
    Frame f(ctx); show(f, K, tm_sky_row()); s[K].top = 0; s[K].shown[0] = s[K].shown[1] = -1; char t[32]; fprintf(stderr, "[sky] GAME SETUP for %s: %s\n", K == P_ONE ? "one" : K == P_TWO ? "two" : "four", tm_sky_row() ? tm_sky_words(tm_sky_row(), t, sizeof t) : "AS MADE"); fflush(stderr);
}
template <int K> void accept(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; if (mine(K, page)) tm_sky_row(chosen(K)); s_was[K][2](ctx); }
template <int K> void back(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; if (mine(K, page)) tm_sky_row(0); s_was[K][3](ctx); }      /* what is played from another page is as made */
template <int K> void defaults(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; s_was[K][4](ctx); drain(ctx); if (mine(K, page)) { Frame f(ctx); show(f, K, 0); tm_sky_row(0); } }
template <int K> bool listen()
{
    static constexpr void (*ours[5])(ppu_context*) = { turn<K>, open<K>, accept<K>, back<K>, defaults<K> };
    if (s_was[K][0]) return true; tm_ppu_fn was[5]; for (int i = 0; i < 5; i++) if (!(was[i] = ppu_lookup_function(k_pages[K].fn[i]))) return false;
    for (int i = 0; i < 5; i++) { s_was[K][i] = was[i]; ppu_register_function(k_pages[K].fn[i], ours[i]); } return true;
}
bool listen(int k) { return k == P_ONE ? listen<P_ONE>() : k == P_TWO ? listen<P_TWO>() : listen<P_FOUR>(); }
bool has(int k) { return s_lines.load() >> k & 1u; }

uint32_t make_row(Frame& f, uint32_t page, uint32_t mgr, int k, int r)      /* as 003ED5F4 makes OPPONENTS' row */
{
    const Page& p = k_pages[k]; const uint32_t list = vm_read32(page + p.list), like = f.call(ROW, list + 4u, 0), row = f.call(0x005E6348u, mgr, 4), at = p.rows + (uint32_t)r, y = vm_read16(page + p.b + 8u);
    vm_write8(row + 0x84u, vm_read8(page + p.a)); vm_write32(row + 0x20u, vm_read32(like + 0x20u)); vm_write32(row + 0x2Cu, vm_read32(like + 0x2Cu));
    f.call(ADD, row, f.call(TEXT, mgr, (vm_read16(page + p.b) - vm_read8(page + p.a)) & 0xFFFFu, y, tm_sky_label(r))); f.call(FLAG_SET, f.call(ROW, row, 0), 16, 1);
    const uint32_t box = f.call(0x005F12A0u, mgr, (uint32_t)TM_SKY_VALUES[r]); for (int i = 0; i < TM_SKY_VALUES[r]; i++) f.call(TO_LIST, box, f.call(TEXT, mgr, vm_read16(page + p.b + 4u), y, tm_sky_value(r, i)));
    f.call(ADD, row, box + 4u); for (uint32_t i = 0; i < 2; i++) f.call(ADD, row, f.call(TEXT, mgr, vm_read16(page + p.b + 2u + 4u * i), y, f.call(0x0035AE68u, text8(f.local(0), "notrans"), 3u + i)));      /* the arrows */
    f.call(0x005E3E94u, page, at, tm_sky_label(r), tm_sky_value(r, 0)); f.call(TO_LIST, list, row);
    const uint32_t item = f.call(ROW, list + 4u, at); f.call(0x005CE504u, item, 4, 1); f.call(FLAG_SET, item, OFF, 0); return box;
}
}   // namespace

/* Who builds: only what a function is called with is true in the registers of the game's code, r29 and r30 are not. So the page is the one that has just called the first of its own functions (009B32E0, each page does it, before
 * it makes its list), and what makes its parts is what the list was asked of. */
static uint32_t s_builds, s_maker; static tm_ppu_fn s_own_was;
static void own_place(ppu_context* ctx) { s_builds = (uint32_t)ctx->gpr[3]; s_own_was(ctx); }
uint32_t tm_sky_rows_more(ppu_context* ctx)
{
    for (int k = 0; k < 3; k++) if ((uint32_t)ctx->lr == k_pages[k].list_from) {
        s[k] = {}; s_maker = (uint32_t)ctx->gpr[3]; const bool it = s_builds && vm_read32(s_builds) == k_pages[k].table; if (!it) { s_builds = 0; fprintf(stderr, "[sky] GAME SETUP: not known which page is made, no rows\n"); fflush(stderr); }
        return it && has(k) && listen(k) ? TM_SKY_ROWS : 0u; }
    return 0;
}
void tm_sky_rows_build(ppu_context* ctx)
{
    const uint32_t from = (uint32_t)ctx->lr, page = s_builds, mgr = s_maker;
    for (int k = 0; k < 3; k++) {
        const Page& p = k_pages[k]; if (from != p.text || !has(k) || !s_was[k][0] || !page || vm_read32(page) != p.table || vm_read8(vm_read32(page + p.list) + L_COUNT) != p.rows) continue;
        Frame f(ctx, 0x500u); const uint32_t list = vm_read32(page + p.list); uint32_t box[TM_SKY_ROWS]; for (int r = 0; r < TM_SKY_ROWS; r++) box[r] = make_row(f, page, mgr, k, r);
        const uint32_t next = vm_read32(list + L_NEXT), before = vm_read32(list + L_BACK), n = p.rows + TM_SKY_ROWS; uint8_t order[32]; uint32_t c = 0;
        for (uint32_t i = 0; i < p.rows; i++) { order[c++] = (uint8_t)i; if (i == p.after) for (uint32_t r = 0; r < TM_SKY_ROWS; r++) order[c++] = (uint8_t)(p.rows + r); }
        for (uint32_t i = 0; i < n; i++) { vm_write8(next + order[i], order[(i + 1u) % n]); vm_write8(before + order[i], order[(i + n - 1u) % n]); }
        s[k].page = page; for (int r = 0; r < TM_SKY_ROWS; r++) s[k].box[r] = box[r];
        fprintf(stderr, "[sky] GAME SETUP for %s has TIME OF DAY and WEATHER, %u rows, %d are seen at once\n", k == P_ONE ? "one" : k == P_TWO ? "two" : "four", vm_read8(list + L_COUNT), (int)vm_read32(p.shown)); fflush(stderr); return; }
}

/* ---- the film ---- */
void tm_sky_rows_lines(unsigned pages)
{
    if (!s_own_was && (s_own_was = ppu_lookup_function(0x009B32E0u))) ppu_register_function(0x009B32E0u, own_place);
    s_lines = s_own_was ? pages : pages & ~7u;
}
bool tm_sky_rows_room() { return has(P_ROOM); }
unsigned tm_sky_rows_movie(std::vector<uint8_t>& o)
{
    /* In a page's sprite the clips line0.. are put down in its first frame, one tag each, all in one place (the title moves them), the last one lowest with free depths under it. Known by its last line and by the names beside it. */
    static const struct { int last, more; const char* with[2]; } want[PAGES] = { { 8, 1, { "gsBannerText1", "legend" } }, { 16, 2, { "gsBannerText1", "legend" } }, { 20, 2, { "gsBannerText1", "legend" } }, { 50, 2 /* and LOCK VEHICLE & SIDEARM */, { "hint_long", "arrow_up" } } };
    const auto le = [](const uint8_t* p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)p[i] << (8 * i); return v; };
    unsigned done = 0; if (o.size() < 32) return 0; size_t p = 8 + ((5 + 4 * (o[8] >> 3) + 7) >> 3) + 4;
    while (p + 2 <= o.size()) {
        const uint32_t w = le(&o[p], 2), kind = w >> 6; uint32_t len = w & 63u; const size_t h = p; p += 2; const bool wide = len == 63u; if (wide) { if (p + 4 > o.size()) break; len = le(&o[p], 4); p += 4; } if (!kind || len > o.size() - p) break;
        if (kind != 39 || len <= 4 || !wide) { p += len; continue; }
        struct Line { size_t at, len, name; } last{}; int most = -1; uint32_t lowest = 0, under = 0; std::string names = " ";
        for (size_t q = p + 4; q + 2 <= p + len;) {
            const uint32_t v = le(&o[q], 2), k = v >> 6; uint32_t m = v & 63u; const size_t t = q; q += 2; if (m == 63u) { if (q + 4 > p + len) break; m = le(&o[q], 4); q += 4; } if (k <= 1 || m > p + len - q) break;      /* the first frame only */
            if (k == 26 && m > 5 && o[q] & 0x20u && !(o[q] & 0xD1u)) {      /* a name, and it is the last thing in the tag */
                const size_t e = q + m - 1; const uint32_t depth = le(&o[q + 1], 2); const auto ends = [&](const char* s) { const size_t n = strlen(s); return !o[e] && m > n + 4 && !memcmp(&o[e - n], s, n); };
                for (const auto& x : want) for (const char* s : x.with) if (ends(s)) names += std::string(s) + " ";
                for (size_t digits = 1; digits < 3 && !o[e] && m > digits + 9; digits++) if (!memcmp(&o[e - digits - 4], "line", 4)) { const int i = atoi((const char*)&o[e - digits]); if (i > most) { most = i; last = { t, q + m - t, e - digits - 4 - t }; lowest = depth; } } }
            if ((k == 26 || k == 70) && m > 3) { const uint32_t depth = le(&o[q + (k == 70 ? 2 : 1)], 2); if (!lowest || depth < lowest) under = std::max(under, depth); }
            q += m; }
        for (int i = 0; i < PAGES; i++) {
            const auto& x = want[i]; if (most != x.last || done >> i & 1u || names.find(std::string(" ") + x.with[0] + " ") == std::string::npos || names.find(std::string(" ") + x.with[1] + " ") == std::string::npos) continue;
            if (lowest < under + 1u + (uint32_t)x.more) break;
            std::vector<uint8_t> ours; const std::vector<uint8_t> was(o.begin() + last.at, o.begin() + last.at + last.len); const size_t body = (le(&was[0], 2) & 63u) == 63u ? 6 : 2;
            bool good = true; for (int n = 1; n <= x.more; n++) { std::vector<uint8_t> t = was; const std::string name = "line" + std::to_string(x.last + n); if (name.size() != was.size() - 1 - last.name) { good = false; break; }
                const uint32_t depth = lowest - (uint32_t)n; t[body + 1] = (uint8_t)depth; t[body + 2] = (uint8_t)(depth >> 8); memcpy(&t[last.name], name.data(), name.size()); ours.insert(ours.end(), t.begin(), t.end()); }
            if (!good) break;
            o.insert(o.begin() + last.at, ours.begin(), ours.end()); len += (uint32_t)ours.size(); for (int b = 0; b < 4; b++) o[h + 2 + b] = (uint8_t)(len >> (8 * b)); done |= 1u << i; break; }
        p += len;
    }
    fprintf(stderr, "[sky] ui.gfx: clips for TIME OF DAY and WEATHER on %d of 4 pages\n", (int)((done & 1u) + (done >> 1 & 1u) + (done >> 2 & 1u) + (done >> 3 & 1u))); return done;
}
