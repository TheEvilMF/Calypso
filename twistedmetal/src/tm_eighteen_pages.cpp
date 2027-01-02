// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* 18 people on the title's pages: rooms, results, end of a match.
 *
 * The title's lists have 16 lines. The movie gets two more in each of three tables (tm_eighteen_movie: copies of the last two, line16 / line17 and row16 / row17, that come, glow and go with the others). Up to 16
 * people nothing on a page is another: the two stay hidden and no clip is touched. With 17 or 18 the lines stand closer, in the space of 16: what is INSIDE each line is moved, never the line itself (a clip that a
 * script has moved is out of its page's fade and stays unseen).
 * The game's own loops count to 18 / 19 (post_lift.py, group e18pages); what they could not do by a longer count is here: the lines of the room's list and MAX. PLAYERS. Addresses: 1.06.
 * TM_E18_FAKE=18 (tests only): every table is filled up to that many lines with names of 15 letters. */
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "tm_guest.h"
#include "tm_honors.h"
#include "tm_pc_options.h"
#include "tm_eighteen.h"
#include "tm_test_env.h"

void func_00455450_lifted(ppu_context* ctx);
void func_00432E44_lifted(ppu_context* ctx);
void func_0043D408_lifted(ppu_context* ctx);
void func_004442FC_lifted(ppu_context* ctx);
void func_0053F1D0_lifted(ppu_context* ctx);

namespace {
constexpr uint32_t DRIVERS = 18u, WAS = 16u;
constexpr uint32_t PLAYERS = 0x01695380u, P_ROW = 0x200u, P_PC = 0x08u, P_NAME = 0x20u, P_CLAN = 0x5Cu, P_SKILL = 0x10Cu, P_CAR = 0x124u, P_STATE = 0x170u, P_PAD = 0x175u;
constexpr uint32_t MAX_PLAYERS = 0x016519DBu /* people + 1 */, NET = 0x01608280u, VOICE = TM_AT_HE_SPEAKS, VOICE_MINE = 0x01651524u, TRANS = 0x00CFABA0u, ORDER = 0x015FBFECu, COUNT = 0x01653A9Cu;
constexpr uint32_t G_MOVIE = 0x58u, G_CLIP = 0x5Du, R_TAB = 0x164u, R_HEAD = 0x1A12u /* the room's name, over everything */, R_LINES = 0x1EC0u, R_LIST = 0x460u, R_TEXTS = 0xEB4u, R_TEXTS_NEW = 0x2FA4u /* post_lift.py: 0043D6F8, 0044FC7C, 003D1D48 */;
constexpr uint32_t ROOM = 0x7F700000u;      /* ..7F703FFF is ours: words, the texts of the two lines; 7F701000 the lines of a match's score table (post_lift.py, 00467DE4) */
constexpr uint32_t T_LINE = ROOM, T_ROOM = ROOM + 0x20u, T_START = ROOM + 0x40u, T_RESULTS = ROOM + 0x60u, T_KID = ROOM + 0x80u /* 0x20 each */, T_17 = ROOM + 0x200u, T_18 = ROOM + 0x210u, T_SKILL = ROOM + 0x240u, T_CLAN = ROOM + 0x280u,
                   T_ANY = ROOM + 0x300u, FAKES = ROOM + 0x800u;

uint32_t text8(uint32_t at, const char* s) { uint32_t i = 0; do vm_write8(at + i, (uint8_t)s[i]); while (s[i++]); return at; }
uint32_t text16(uint32_t at, const char* s) { uint32_t i = 0; do vm_write16(at + 2 * i, (uint8_t)s[i]); while (s[i++]); return at; }
float number(uint32_t at) { const uint32_t v = vm_read32(at); float f; memcpy(&f, &v, 4); return f; }
uint32_t fakes() { static const uint32_t n = [] { const char* e = tm_test_env("TM_E18_FAKE"); return e ? std::min<uint32_t>(DRIVERS, (uint32_t)atoi(e)) : 0u; }(); return n; }
const char* fake_name(uint32_t i) { static char s[32]; static const char* const w[] = { "WWWWWWWWWWWWWWW", "Sweet_Tooth_Fan", "MinionHunter_77", "Roadkill-Driver", "CalypsoWishes15", "Axel_On_2Wheels", "Doll_Face_Queen", "Mr_Grimm_Reaper",
    "Dollface-Racer1", "Junkyard_Dog_99", "Reaper_On_Wheel", "Talon_Gunner_18", "Kamikaze_Pilot7", "Outlaw_Patrol_4", "Vermin_Truck_16", "Meat_Wagon_Crew", "Seventeenth_Guy", "Eighteenth_Lady" }; snprintf(s, sizeof s, "%s", w[i % 18]); return s; }

/* ---- the tables of the movie ---- */
struct Kid { const char* name; double y; };
struct Table { const char* row; int columns; std::vector<Kid> kids; double y[DRIVERS] = {}, scale = 1; bool there = false; };
Table s_list{ "line", 2, { { "playerFld", -11.8 }, { "skillFld", -11.8 }, { "clanFld", -8.4 }, { "vo_icon", 45.35 }, { "car_icon", -25.35 } } };
Table s_room{ "row", 1, { { "col0", -11.8 }, { "col1", -11.8 }, { "col2", -11.8 }, { "col3", -11.8 }, { "col4", -11.8 }, { "col5", -11.8 }, { "col6", -11.8 }, { "col7", -11.8 }, { "col8", -11.8 } } };
Table s_end{ "row", 1, { { "name", -41.85 }, { "n0", -40.7 }, { "n1", -40.7 }, { "n2", -40.7 }, { "n3", -40.7 }, { "n4", -40.7 }, { "n5", -40.7 }, { "n6", -40.7 }, { "n7", -40.7 } } };

/* How far up what is in line k goes, so that 18 lines stand from the first of 16 to the last of 16. */
double lift(const Table& t, uint32_t k)
{
    const uint32_t c = (uint32_t)t.columns, first = k % c, last = WAS - c + first, steps = DRIVERS / c - 1u; return (t.y[first] + (t.y[last] - t.y[first]) * (k / c) / steps - t.y[k]) / t.scale;
}
bool read_number(ppu_context* ctx, uint32_t movie, const std::string& path, double* out)      /* GFxMovie::GetVariable */
{
    Frame f(ctx); const uint32_t v = f.local(0x80); vm_write64(v, 0); vm_write64(v + 8, 0); const uint32_t opd = vm_read32(vm_read32(movie) + 0x44u), code = opd ? vm_read32(opd) : 0;
    if (!code || !(f.call(code, movie, v, text8(f.local(0xA0), path.c_str())) & 0xFFu) || (vm_read32(v + 4) & 0x3Fu) != 3u) return false;
    const uint64_t u = vm_read64(v + 8); memcpy(out, &u, 8); return true;
}
/* Once a picture while a table with more than 16 is up, and once more to put it back. A page that opened anew has its clips where the movie has them: the last line of 16 tells it. */
void stand(ppu_context* ctx, uint32_t page, const std::string& clip, Table& t, bool close, bool& closed)
{
    const uint32_t movie = vm_read32(page + G_MOVIE); if (!t.there || !movie || (!close && !closed)) return;
    double is = 0; const Kid& k = t.kids[0]; const std::string a = clip + "." + t.row; const double want = k.y + (close ? lift(t, 15) : 0);
    if (!read_number(ctx, movie, a + "15." + k.name + "._y", &is) || std::fabs(is - want) < .06) { closed = close; return; }
    for (uint32_t i = 0; i < DRIVERS; i++) for (const Kid& c : t.kids) tm_movie_set_number(ctx, movie, (a + std::to_string(i) + "." + c.name + "._y").c_str(), c.y + (close ? lift(t, i) : 0));
    closed = close; static int said; if (said++ < 40) fprintf(stderr, "[eighteen] %s: %s\n", clip.c_str(), close ? "18 lines in the room of 16" : "16 lines again");
}
bool s_list_close, s_room_close, s_end_close;

/* A name that glows (tm_honors.h) on line i of a table: whoever sits at `place`, or of our own fakes this name; else the film's own color. */
void honor(ppu_context* ctx, uint32_t movie, const std::string& field, int place, const char* fake)
{
    TmHonor h; const bool has = fake ? tm_honor_of(fake, &h) : place >= 0 && tm_honors_at((uint32_t)place, &h); tm_honors_mark(ctx, movie, field.c_str(), has ? &h : nullptr);
}

/* ---- the list of the people in a room ---- */
void words() { static bool done; if (done && vm_read8(T_ROOM) == '_') return; done = true; text8(T_ROOM, "_gameRoom"); text8(T_START, "_pane_start"); text8(T_RESULTS, "_pane_results"); text16(T_17, "17"); text16(T_18, "18"); }
uint32_t kid(uint32_t i, const char* s) { return text8(T_KID + 0x20u * i, s); }
uint32_t trans(Frame& f, uint32_t n) { return f.call(0x0035AE68u, TRANS, n); }
/* One line as the title's own loop writes it (00455450), for the lines its page has no place for: only what the movie shows. */
void line(Frame& f, uint32_t page, uint32_t n, uint32_t who, uint32_t place)
{
    char s[32]; snprintf(s, sizeof s, "line%u", n); const uint32_t at = text8(T_LINE, s), skill = T_SKILL + 0x20u * (n & 1u), clan = T_CLAN + 0x20u * (n & 1u);
    f.call(0x005E30CCu, page, T_ROOM, T_START, at, 1u); f.call(0x005E0340u, page, T_ROOM, T_START, at, kid(0, "playerFld"), who + P_NAME);
    const uint32_t pc = vm_read32(who + P_PC); uint32_t icon = 4;
    if (f.call(0x002A4C90u, NET, pc)) {
        const bool talks = f.call(0x002B8EE8u, who) && number(VOICE + 4u * pc) > 0.f && !f.call(0x002A463Cu, NET, place);
        icon = talks || (f.call(0x002B8E6Cu, who) && number(VOICE_MINE) > 0.f && !vm_read8(who + P_PAD)) ? 3u : 2u; }
    f.call(0x005E2134u, page, T_ROOM, T_START, at, kid(1, "vo_icon"), icon);
    vm_write16(clan, 0); const float v = number(who + P_SKILL);
    if (f.call(0x002545D4u) && v >= 0.f && v <= 100.f) { snprintf(s, sizeof s, "%3.1f", v); text16(skill, s); f.call(0x005E0340u, page, T_ROOM, T_START, at, kid(2, "skillFld"), skill); }
    else f.call(0x005E0340u, page, T_ROOM, T_START, at, kid(2, "skillFld"), trans(f, 0x10Du));
    if (f.call(0x002545D4u) && vm_read16(who + P_CLAN) && !f.call(0x002C987Cu, 0x01695300u)) {
        uint32_t i = 0; vm_write16(clan, '['); for (; i < 6 && vm_read16(who + P_CLAN + 2 * i); i++) vm_write16(clan + 2 + 2 * i, vm_read16(who + P_CLAN + 2 * i)); vm_write16(clan + 2 + 2 * i, ']'); vm_write16(clan + 4 + 2 * i, 0); }
    f.call(0x005E0340u, page, T_ROOM, T_START, at, kid(3, "clanFld"), clan);
    f.call(0x005E2134u, page, T_ROOM, T_START, at, kid(4, "car_icon"), (uint32_t)std::max(0, (int32_t)vm_read32(who + P_CAR) - 900) + 2u);
}
void hidden(Frame& f, uint32_t page, uint32_t n) { char s[16]; snprintf(s, sizeof s, "line%u", n); f.call(0x005E30CCu, page, T_ROOM, T_START, text8(T_LINE, s), 0u); }

/* ---- the movie ---- */
struct Bits {
    std::vector<uint8_t>& o; size_t at;      /* counted in bits */
    uint32_t get(int n) { uint32_t v = 0; while (n--) { v = v << 1 | (o[at >> 3] >> (7 - (at & 7)) & 1u); at++; } return v; }
    int32_t gets(int n) { const uint32_t v = get(n); return n && v >> (n - 1) ? (int32_t)(v | ~((1u << n) - 1u)) : (int32_t)v; }
    void put(int n, uint32_t v) { while (n--) { const uint8_t m = (uint8_t)(0x80u >> (at & 7)); if (v >> n & 1u) o[at >> 3] |= m; else o[at >> 3] &= (uint8_t)~m; at++; } }
};
uint32_t le(const uint8_t* p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)p[i] << (8 * i); return v; }
struct Place { bool place = false, gone = false; uint32_t depth = 0, what = 0; size_t depth_at = 0, name_at = 0, ty_at = 0; int ty_bits = 0; double ty = 0, sy = 1; std::string name; };      /* positions inside the tag's body */
Place look(uint32_t kind, std::vector<uint8_t>& b)
{
    Place p; if (kind == 28 && b.size() >= 2) { p.gone = true; p.depth = le(&b[0], 2); return p; } if ((kind != 26 && kind != 70) || b.size() < 4) return p;
    const uint32_t fl = b[0], fl2 = kind == 70 ? b[1] : 0; size_t q = kind == 70 ? 2 : 1; p.place = true; p.depth_at = q; p.depth = le(&b[q], 2); q += 2;
    if (fl2 & 8u || (fl2 & 0x10u && fl & 2u)) { while (q < b.size() && b[q]) q++; q++; }      /* a class by its name */
    if (fl & 2u) { p.what = le(&b[q], 2); q += 2; }
    if (fl & 4u) {
        Bits r{ b, q * 8 }; if (r.get(1)) { const int n = (int)r.get(5); r.gets(n); p.sy = r.gets(n) / 65536.0; } if (r.get(1)) { const int n = (int)r.get(5); r.gets(n); r.gets(n); }
        const int n = (int)r.get(5); r.gets(n); p.ty_at = r.at; p.ty_bits = n; p.ty = r.gets(n) / 20.0; q = (r.at + 7) >> 3; }
    if (fl & 8u) { Bits r{ b, q * 8 }; const bool add = r.get(1), mul = r.get(1); const int n = (int)r.get(4); if (mul) for (int i = 0; i < 4; i++) r.gets(n); if (add) for (int i = 0; i < 4; i++) r.gets(n); q = (r.at + 7) >> 3; }
    if (fl & 0x10u) q += 2;
    if (fl & 0x20u && q < b.size()) { p.name_at = q; while (q < b.size() && b[q]) p.name += (char)b[q++]; }
    return p;
}
void tag(std::vector<uint8_t>& o, uint32_t kind, const std::vector<uint8_t>& b, bool wide)
{
    const uint32_t n = (uint32_t)b.size(); const bool w = wide || n > 62u; const uint32_t h = kind << 6 | (w ? 63u : n); o.push_back((uint8_t)h); o.push_back((uint8_t)(h >> 8)); if (w) for (int i = 0; i < 4; i++) o.push_back((uint8_t)(n >> (8 * i)));
    o.insert(o.end(), b.begin(), b.end());
}
/* Lines 16 and 17 of one table: every tag of 14 and 15 once more, a line's step further down, on depths of their own over all others. */
bool grown(std::vector<uint8_t>& body, Table& t)
{
    struct Tag { uint32_t kind; std::vector<uint8_t> b; bool wide; Place p; }; std::vector<Tag> all; size_t q = 4; uint32_t top = 0;
    while (q + 2 <= body.size()) {
        const uint32_t w = le(&body[q], 2), kind = w >> 6; uint32_t n = w & 63u; q += 2; const bool wide = n == 63u; if (wide) { if (q + 4 > body.size()) return false; n = le(&body[q], 4); q += 4; } if (n > body.size() - q) return false;
        Tag g{ kind, { body.begin() + q, body.begin() + q + n }, wide, {} }; g.p = look(kind, g.b); top = std::max(top, g.p.depth); all.push_back(std::move(g)); q += n; if (!kind) break; }
    uint32_t depth[WAS]; bool have[WAS] = {}; const size_t l = strlen(t.row);
    for (const Tag& g : all) if (g.p.place && g.p.name.size() > l && !g.p.name.compare(0, l, t.row)) { const int i = atoi(g.p.name.c_str() + l); if (i >= 0 && i < (int)WAS && !have[i] && g.p.ty_bits) { have[i] = true; depth[i] = g.p.depth; t.y[i] = g.p.ty; if (i == (int)WAS - 1) t.scale = g.p.sy; } }
        else if (g.p.place && g.p.name.empty() && g.p.ty_bits) for (uint32_t i = 0; i < WAS; i++) if (have[i] && depth[i] == g.p.depth) t.y[i] = g.p.ty;      /* it has moved to where it stays */
    for (bool h : have) if (!h) return false;
    const uint32_t c = (uint32_t)t.columns; for (uint32_t i = WAS; i < DRIVERS; i++) t.y[i] = t.y[i - c] + (t.y[WAS - c] - t.y[0]) / (WAS / c - 1u);
    std::vector<uint8_t> o(body.begin(), body.begin() + 4);
    for (Tag& g : all) {
        tag(o, g.kind, g.b, g.wide); if (!g.p.place && !g.p.gone) continue;
        for (uint32_t from = WAS - 2u; from < WAS; from++) {
            if (g.p.depth != depth[from]) continue; std::vector<uint8_t> b = g.b; const uint32_t d = top + 8u + from, at = (uint32_t)(g.p.gone ? 0 : g.p.depth_at); b[at] = (uint8_t)d; b[at + 1] = (uint8_t)(d >> 8);
            if (g.p.ty_bits) { const int32_t v = (int32_t)std::lround(t.y[from + 2u] * 20); if (v >= 1 << (g.p.ty_bits - 1) || v < -(1 << (g.p.ty_bits - 1))) return false; Bits r{ b, g.p.ty_at }; r.put(g.p.ty_bits, (uint32_t)v & ((1u << g.p.ty_bits) - 1u)); }
            if (!g.p.name.empty()) { const std::string n = t.row + std::to_string(from + 2u); if (n.size() != g.p.name.size()) return false; memcpy(&b[g.p.name_at], n.data(), n.size()); }
            tag(o, g.kind, b, g.wide); }
    }
    o.insert(o.end(), body.begin() + q, body.end()); body.swap(o); return true;
}
}   // namespace

void tm_eighteen_movie(std::vector<uint8_t>& o)      /* tm_prompts.cpp: ui.gfx, unpacked, on its way to the disc */
{
    size_t p = 8 + ((5 + 4 * (o[8] >> 3) + 7) >> 3) + 4; int n = 0; std::map<uint32_t, std::string> clips;      /* a clip's number: what is in it by name (the discs' films have other numbers than the update's) */
    while (p + 2 <= o.size()) {
        const size_t h = p; const uint32_t w = le(&o[p], 2), kind = w >> 6; uint32_t len = w & 63u; p += 2; if (len == 63u) { if (p + 4 > o.size()) break; len = le(&o[p], 4); p += 4; } if (!kind || len > o.size() - p) break;
        if (kind != 39 || len <= 4) { p += len; continue; }
        std::string names = " "; uint32_t last = 0; const char* row = "";
        for (size_t q = p + 4; q + 2 <= p + len;) { const uint32_t v = le(&o[q], 2), k = v >> 6; uint32_t m = v & 63u; q += 2; if (m == 63u) { if (q + 4 > p + len) break; m = le(&o[q], 4); q += 4; } if (!k || m > p + len - q) break;
            if (k == 26 || k == 70) { std::vector<uint8_t> b(o.begin() + q, o.begin() + q + m); const Place g = look(k, b); if (!g.name.empty()) { names += g.name + " "; if (g.name == "line15" || g.name == "row15") last = g.what, row = g.name[0] == 'l' ? "line" : "row"; } } q += m; }
        clips[le(&o[p], 2)] = names; const auto in = clips.find(last); if (!last || in == clips.end()) { p += len; continue; }
        for (Table* t : { &s_list, &s_room, &s_end }) if (!strcmp(t->row, row) && std::all_of(t->kids.begin(), t->kids.end(), [&](const Kid& k) { return in->second.find(std::string(" ") + k.name + " ") != std::string::npos; })) {
            std::vector<uint8_t> body(o.begin() + p, o.begin() + p + len), now; Table was = *t; if (!grown(body, *t)) { *t = was; break; }
            t->there = true; n++; tag(now, kind, body, true); o.erase(o.begin() + h, o.begin() + p + len); o.insert(o.begin() + h, now.begin(), now.end()); p = h + 6; len = (uint32_t)body.size(); break; }
        p += len;
    }
    fprintf(stderr, "[eighteen] ui.gfx: %d of 3 tables have 18 lines\n", n);
}

void func_00455450(ppu_context* ctx)      /* (page): the list of the people in the room, every picture */
{
    const uint32_t page = (uint32_t)ctx->gpr[3], most = vm_read8(MAX_PLAYERS); uint32_t here[DRIVERS + 1], n = 0; words();
    for (uint32_t i = 0; i + 1u < most && n < DRIVERS; i++) if ((int32_t)vm_read32(PLAYERS + P_ROW * i + P_STATE) > 1) here[n++] = i;
    if (n > WAS) vm_write8(MAX_PLAYERS, (uint8_t)(here[WAS] + 1u));      /* the title's own loop does the first 16, whatever places they have: its page has no room for the 17th's */
    func_00455450_lifted(ctx); drain(ctx);
    if (n > WAS) vm_write8(MAX_PLAYERS, (uint8_t)most);
    Frame f(ctx, 0x500u); const uint32_t all = std::max(n, fakes()); static bool two;
    if (vm_read32(page + R_TAB) == 0u) {
        for (uint32_t i = WAS; i < n; i++) line(f, page, i, PLAYERS + P_ROW * here[i], here[i]);
        for (uint32_t i = n; i < all; i++) { const uint32_t who = FAKES; for (uint32_t b = 0; b < P_ROW; b += 4) vm_write32(who + b, vm_read32(PLAYERS + b)); text16(who + P_NAME, fake_name(i)); vm_write32(who + P_CAR, 900u + i % 18u); line(f, page, i, who, 0); }
        if (two || all > WAS) for (uint32_t i = std::max(all, WAS); i < DRIVERS; i++) hidden(f, page, i);
        two = all > WAS; }
    int host = -1; for (uint32_t k = 0; k < n && host < 0; k++) for (uint32_t c = 0; c < 17u; c++) { const uint16_t is = vm_read16(page + R_HEAD + 2u * c); if (!is && !c) break; if (is != vm_read16(PLAYERS + P_ROW * here[k] + P_NAME + 2u * c)) break; if (!is) { host = (int)here[k]; break; } }
    honor(ctx, vm_read32(page + G_MOVIE), "_gameRoom.gameName", host, nullptr);      /* the room is called like its host */
    if (vm_read32(page + R_TAB) == 0u) for (uint32_t i = 0; i < DRIVERS; i++) honor(ctx, vm_read32(page + G_MOVIE), "_gameRoom._pane_start.line" + std::to_string(i) + ".playerFld", i < n ? (int)here[i] : -1, i >= n && i < all ? fake_name(i) : nullptr);
    if (n > WAS) vm_write32(page + R_LINES, n);
    stand(ctx, page, "_gameRoom._pane_start", s_list, all > WAS, s_list_close);
}

#if TM_E18_DOORS
void func_00432E44(ppu_context* ctx)      /* (page, factory): MAX. PLAYERS with 0 to 16, and what a room may have beyond them (nothing: TM_ROOM). Its texts are read from behind the page now (0044F87C, 0043D408), 19 of them */
{
    const uint32_t page = (uint32_t)ctx->gpr[3], factory = (uint32_t)ctx->gpr[4]; func_00432E44_lifted(ctx); drain(ctx); words(); Frame f(ctx, 0x500u);
    for (uint32_t i = 0; i <= WAS; i++) vm_write32(page + R_TEXTS_NEW + 4u * i, vm_read32(page + R_TEXTS + 4u * i));
    for (uint32_t i = 0; i < DRIVERS - WAS; i++) { const uint32_t n = WAS + 1u + i, text = n > TM_ROOM ? vm_read32(page + R_TEXTS + 4u * WAS) : i ? T_18 : T_17; vm_write32(page + R_TEXTS_NEW + 4u * n, text); if (n > TM_ROOM) continue;
        f.call(0x005F1874u, vm_read32(page + R_LIST), f.call(0x005F7F54u, factory, vm_read16(page + 0xA94u) + 0x28u, vm_read16(page + 0xA96u), text)); }
}
#if TM_E18_DOORS >= 2      /* the first game code of 12-29 (1) has not got this door */
/* (page): MAX. PLAYERS and the kept places (health trucks) hold each other below 18 in the game code (0043D720..7F0), below 16 on the console. Here, before it looks, what the console's own code did: the one that was changed
 * stays, the other one makes room. A room of 16 has no truck, and a truck asked for makes it 15 people. */
void func_0043D408(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], list = vm_read32(page + R_LIST), kept = vm_read32(page + 0x468u);
    if (list && kept) { constexpr int32_t ALL = (int32_t)TM_ROOM; const auto is = [](uint32_t l) { return (int32_t)(int8_t)vm_read8(l + 0x30u); }; Frame f(ctx, 0x500u); if (is(list) > ALL) f.call(0x005F1DB8u, list, TM_ROOM);
        const int32_t most = is(list); if (most != (int32_t)vm_read32(page + 0x1F08u) && is(kept) > 0 && most + is(kept) > ALL && ALL - most < 5) f.call(0x005F1DB8u, kept, (uint32_t)(ALL - most));
        const int32_t trucks = is(kept); if (trucks != (int32_t)vm_read32(page + 0x1F10u) && trucks > 0 && trucks < 5 && most + trucks > ALL) f.call(0x005F1DB8u, list, (uint32_t)(ALL - trucks)); }
    ctx->gpr[3] = page; func_0043D408_lifted(ctx);
}
#endif
#endif

#if TM_E18_DOORS
/* 00454D90, the page SWITCH TEAMS: 16 lines for each side, on the page and in its two lists of them, which lie one behind the other. In front of "is somebody here" (00455164, place by place) it says no for whoever
 * would be the 17th of a side; r26 and r24: the next free line of the own side and of the other one. */
void tm_e18_switch_who(ppu_context* ctx)
{
    constexpr uint32_t NOBODY = 0x7F7F0000u /* a player without a car: all 0 but the word that leads to his car's record */, P_SIDE = 0x50u, P_RECORD = 0x104u;
    const bool own = vm_read32((uint32_t)ctx->gpr[31] + P_SIDE) == (uint32_t)vm_read64((uint32_t)ctx->gpr[1] + 0x90u);
    if ((uint32_t)ctx->gpr[own ? 26 : 24] >= WAS) { vm_write32(NOBODY + P_RECORD, NOBODY); ctx->gpr[3] = NOBODY; }
}
#endif

namespace {
uint32_t rows()      /* the last line a table of the results writes, and one */
{
    uint32_t n = 0; for (uint32_t i = 0; i < DRIVERS && i < vm_read32(COUNT); i++) if ((int32_t)vm_read32(ORDER + 4u * i) >= 0) n = i + 1u; return n;
}
}
#if TM_E18_DOORS
void func_004442FC(ppu_context* ctx)      /* (page): RESULTS in the room */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; func_004442FC_lifted(ctx); drain(ctx); words(); uint32_t n = rows();
    if (fakes()) { Frame f(ctx, 0x500u); for (uint32_t i = 0; i < fakes(); i++) { char s[32]; snprintf(s, sizeof s, "row%u", i); const uint32_t at = text8(T_LINE, s); f.call(0x005E30CCu, page, T_ROOM, T_RESULTS, at, 1u);
        for (uint32_t c = 0; c < 9; c++) { char k[8]; snprintf(k, sizeof k, "col%u", c); snprintf(s, sizeof s, "%u", 1234u / (c + 1u) - i * 7u); f.call(0x005E04CCu, page, T_ROOM, T_RESULTS, at, kid(0, k), text8(T_ANY, c ? s : fake_name(i))); } } n = std::max(n, fakes()); }
    for (uint32_t i = 0; i < DRIVERS; i++) honor(ctx, vm_read32(page + G_MOVIE), "_gameRoom._pane_results.row" + std::to_string(i) + ".col0", i < n && !fakes() ? (int32_t)vm_read32(ORDER + 4u * i) : -1, i < fakes() ? fake_name(i) : nullptr);
    stand(ctx, page, "_gameRoom._pane_results", s_room, n > WAS, s_room_close);
}
#endif
void tm_eighteen_end(ppu_context* ctx, uint32_t page)      /* tm_last_match.cpp: the results at the end of a match are written */
{
    char clip[48]; uint32_t i = 0; for (; i < sizeof clip - 1 && vm_read8(page + G_CLIP + i); i++) clip[i] = (char)vm_read8(page + G_CLIP + i); clip[i] = 0; uint32_t n = rows(); words();
    if (fakes()) { Frame f(ctx, 0x500u); const uint32_t table = text8(T_KID + 0x20u, "DMtable"); for (uint32_t r = 0; r < fakes(); r++) { char s[32]; snprintf(s, sizeof s, "row%u", r); const uint32_t at = text8(T_LINE, s); f.call(0x005E34A4u, page, table, at, 1u);
        for (uint32_t c = 0; c < 9; c++) { char k[8]; snprintf(k, sizeof k, "n%u", c - 1u); snprintf(s, sizeof s, "%u", 1234u / (c + 1u) - r * 7u); f.call(0x005DFE88u, page, table, at, kid(0, c ? k : "name"), text8(T_ANY, c ? s : fake_name(r))); if (c) f.call(0x005E35DCu, page, table, at, kid(0, k), 1u); } } n = std::max(n, fakes()); }
    for (uint32_t i = 0; i < DRIVERS; i++) honor(ctx, vm_read32(page + G_MOVIE), std::string(clip) + ".DMtable.row" + std::to_string(i) + ".name", i < n && !fakes() ? (int32_t)vm_read32(ORDER + 4u * i) : -1, i < fakes() ? fake_name(i) : nullptr);
    stand(ctx, page, std::string(clip) + ".DMtable", s_end, n > WAS, s_end_close);
}

/* ---- the lists of the teams ----
 * 015FBF6C: who is in a team, best first, 16 rows for each; the end page looks through the first one to say WON or LOST. The title's loop fills count rows, so with 17 or 18 cars the first list would run into the
 * second. In such a match the lists are ours; up to 16 the title's own code runs. */
#if TM_E18_DOORS
namespace { constexpr uint32_t TEAM_LISTS = ROOM + 0x3000u /* 0x80 each */, FROZEN = 0x01653AA0u, SCORE_TEAM = 0x7F405608u /* 01606F88, eighteen.txt "scores: team" */; }
bool tm_eighteen_teams(ppu_context* ctx)      /* tm_bots.cpp, in place of 00297DB8 (match statistics); false: the title does it itself */
{
    const uint32_t m = (uint32_t)ctx->gpr[3], count = vm_read32(COUNT); if (count <= WAS) return false;
    Frame f(ctx, 0x500u); f.call(0x00296530u, m); std::vector<uint32_t> l[2];
    for (uint32_t i = 0; i < count && i < DRIVERS; i++) {
        const uint32_t who = PLAYERS + P_ROW * i, pc = vm_read32(who + 0x4Cu); int32_t team;
        if (vm_read8(FROZEN)) { if (!vm_read8(TM_AT_THERE + i)) continue; team = (int32_t)vm_read32(SCORE_TEAM + 4u * i); }
        else { if ((int32_t)pc < 0 || !f.call(0x002B27D4u, NET, pc & 0xFFu) || vm_read8(who + 0x17Cu) & 0x40u || (int32_t)vm_read32(who + P_STATE) < 12) continue; team = (int32_t)vm_read32(who + 0x50u); }
        if (team == 0 || team == 1) l[team].push_back(i); }
    for (uint32_t t = 0; t < 2; t++) { std::stable_sort(l[t].begin(), l[t].end(), [&](uint32_t a, uint32_t b) { return (int32_t)vm_read32(m + 0x54u * a + 0xCu) > (int32_t)vm_read32(m + 0x54u * b + 0xCu); });
        for (uint32_t i = 0; i < 32u; i++) { const uint32_t v = i < l[t].size() ? l[t][i] : 0xFFFFFFFFu; vm_write32(TEAM_LISTS + 0x80u * t + 4u * i, v); if (i < WAS) vm_write32(m + 0x948u + 0x40u * t + 4u * i, v); } }
    return true;
}
void tm_e18_team_list(ppu_context* ctx) { if (vm_read32(COUNT) > WAS) ctx->gpr[6] = TEAM_LISTS; }      /* 004B5C8C: the list of the first team, for the words of the end page */
#else
bool tm_eighteen_teams(ppu_context*) { return false; }
#endif

/* ---- start places ----
 * A map's points (pts/<map>.pts) of the kind 1 are the starts of people, kind 2 those of computer drivers. Place p stands on number (p + the match's own number) of ITS list, so 18 cars need 18 of them, and a person and
 * a computer driver never the same. 15 of the 46 lists have 12 to 17 (small versions of Canals, Chase, City, Park, Rooftops, Suburbs, Times Square). In a room of more than 16 both kinds get ONE list: the starts of
 * people, and, up to 18, those of the map's computer drivers that lie farthest from all others and from the trucks (then those of the bosses' cars and, in a room without a truck, the trucks'). Every PC has the same points and comes to the same list. */
#if TM_E18_DOORS
void func_0053F1D0(ppu_context* ctx)      /* (points): the points of a map have been read, its lists are made */
{
    constexpr uint32_t PEOPLE = 0x24CB4u, BOTS = 0x24CB8u, SEMIS = 0x24CBCu, TRUCKS = 0x24CC8u, AT_PEOPLE = 0x1928u, AT_BOTS = 0x1A28u, AT_SEMIS = 0x1AA8u, AT_TRUCKS = 0x1B28u, MOST = 32u /* what the bots' list holds */;
    const uint32_t m = (uint32_t)ctx->gpr[3]; func_0053F1D0_lifted(ctx); drain(ctx);
    const uint32_t kept = vm_read16(0x01651A14u) >> 2 & 15u /* places for health trucks and the like */, cars = vm_read8(MAX_PLAYERS) - 1u + kept; if ((int32_t)vm_read32(0x0156CF24u) <= 0 || cars <= WAS || cars > 32u) return;
    const uint32_t points = vm_read32(m + 4u), all = vm_read32(m + 0xD0u), had = vm_read32(m + PEOPLE); if (had < 2u || had > 64u || !points) return;
    std::vector<uint32_t> l, more, rigs; if (kept) for (uint32_t i = 0; i < vm_read32(m + TRUCKS) && i < 32u; i++) rigs.push_back(vm_read32(m + AT_TRUCKS + 4u * i));      /* there the trucks stand: no new start near them */
    for (uint32_t i = 0; i < std::min(had, MOST); i++) l.push_back(vm_read32(m + AT_PEOPLE + 4u * i));
    const auto far = [&](uint32_t p) { double least = 1e30; for (const auto* o : { &l, &rigs }) for (uint32_t q : *o) { if (q >= all) continue; double d = 0; for (uint32_t k = 0; k < 3; k++) { const double x = number(points + 0x40u * p + 4u * k) - number(points + 0x40u * q + 4u * k); d += x * x; } least = std::min(least, d); } return std::sqrt(least); };
    double least = 1e30;
    for (const auto& kind : { std::pair{ BOTS, AT_BOTS }, { SEMIS, AT_SEMIS }, { TRUCKS, AT_TRUCKS } }) {
        if (kept && kind.first == TRUCKS) break;
        more.clear(); for (uint32_t i = 0; i < vm_read32(m + kind.first) && i < 32u; i++) if (const uint32_t p = vm_read32(m + kind.second + 4u * i); p < all) more.push_back(p);
        while (l.size() < DRIVERS && !more.empty()) { const auto best = std::max_element(more.begin(), more.end(), [&](uint32_t a, uint32_t b) { return far(a) < far(b); }); const double d = far(*best); if (d < 40.) break; least = std::min(least, d); l.push_back(*best); more.erase(best); } }
    for (uint32_t i = 0; i < l.size(); i++) { vm_write32(m + AT_PEOPLE + 4u * i, l[i]); vm_write32(m + AT_BOTS + 4u * i, l[i]); } vm_write32(m + PEOPLE, (uint32_t)l.size()); vm_write32(m + BOTS, (uint32_t)l.size());
    fprintf(stderr, "[eighteen] start places: %u of the map's own for people, %zu now", had, l.size()); if (l.size() > had) fprintf(stderr, " (the nearest new one %.0f from the next)", least); fprintf(stderr, "\n"); fflush(stderr);
}
/* The last place of a bot (016519ED >> 4) has four bits. Behind the ten instructions that take it out to count with: 15 there is what our byte says when that is 16 or 17 (tm_bots.cpp writes it, the host's rules bring it). */
#define LAST(a, reg) void tm_e18_last_##a(ppu_context* ctx) { if ((uint32_t)ctx->gpr[reg] == 15u) { const uint32_t n = vm_read8(TM_AT_LAST_BOT); if (n > 15u && n < TM_DRIVERS) ctx->gpr[reg] = n; } }
LAST(152F34, 27) LAST(153534, 3) LAST(1550F8, 25) LAST(267DF4, 4) LAST(267E2C, 3) LAST(2AB2F8, 3) LAST(2AB390, 3) LAST(2AE840, 29) LAST(2AFC00, 3) LAST(2C7730, 21)
#endif
