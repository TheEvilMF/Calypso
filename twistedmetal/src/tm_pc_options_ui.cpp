// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The PC OPTIONS page (opened by tm_pc_options.cpp from the game's own Options menu): drawn with Direct2D into a
 * picture the renderer lays over the frame, driven by the pad reports cellPad hands over while the page is open.
 *
 * It changes the launcher's own files, so both always show the same: Calypso.json (picture, frames, game) and
 * input.cfg (controller). What can change while the game runs does so at once; the rest says "next start".
 * The rows of a page come from the files that know what they do (tm_page.h: TmPageRows); those of the controller, the
 * mouse and the game are here.
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "tm_page.h"
#include "ps3emu/ps3_write_safely.h"
#include "tm_pc_options.h"
#include "tm_balance.h"
#include "tm_designs.h"
#include "tm_designs_on.h"
#include "tm_pointer.h"
#include "tm_start_screen.h"
#include "tm_music.h"
void tm_wide_set(bool window);   /* tm_wide.cpp */
extern "C" {
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
void rsx_live_draw_overlay(const void* bgra, u32 w, u32 h);
void rsx_live_draw_hdr_field(int kind, float x0, float y0, float x1, float y1);
void rsx_live_draw_window_size(u32* w, u32* h);
typedef int (*cellPad_ui_hook_fn)(u32 port, u16 buttons, u8 left_x, u8 left_y);
void cellPad_set_ui_hook(cellPad_ui_hook_fn fn);
int  cellPad_prompt_kind(void); int cellPad_keyboard_player(int on); int cellPad_stands_for(void);      /* cellPad.h: keyboard and mouse are player 1, the controllers the others */
void cellPad_config_reload(void);
u32  cellpad_host_buttons(void);
typedef struct CellMsgDialogUi { int (*show)(u32, const char*, const int[2], const char* const[2]); int (*poll)(void); void (*hide)(void); } CellMsgDialogUi;
void cellMsgDialog_set_ui(const CellMsgDialogUi* ui);
extern volatile int cellPad_keys_off;
const char* np_own_name(void);      /* np_vlan.h */
/* ps3recomp/libs/misc/osk_native.h */
typedef struct { uint64_t token; uint32_t limit, panels, prohibit; uint16_t message[513], initial[513]; } OskNativeRequest;
typedef struct { void (*open)(const OskNativeRequest*); void (*close)(uint64_t); } OskProgramHost;
void osk_program_host(const OskProgramHost* host);
void osk_native_did_open(uint64_t token);
void osk_native_did_finish(uint64_t token, int32_t result, const uint16_t* text, uint32_t length);
}

namespace {

/* ---- the settings files ------------------------------------------------------------------------------------- */

std::string root() { const char* e = getenv("ROOT"); std::string r = e && *e ? e : ".\\"; if (r.back() != '\\' && r.back() != '/') r += '\\'; return r; }
/* A file that is not there is empty. One that another program holds (a virus scanner, for a moment) is not: false, and then nothing may be written into its place,
 * or all the other settings in it were gone. *err: why, for write_error_words. */
bool read_file(const std::string& p, std::string& s, int* err = nullptr)
{
    size_t n = 0; int e = 0; char* const d = (char*)read_file_safely(p.c_str(), &n, &e); s.clear(); if (d) { s.assign(d, n); free(d); }
    if (d || read_file_missing(e)) return true;
    fprintf(stderr, "[pc-options] could not read %s (error %d)\n", p.c_str(), e); fflush(stderr); if (err) *err = e; return false;
}
std::string read_all(const std::string& p) { std::string s; read_file(p, s); return s; }
bool write_all(const std::string& p, const std::string& s, int* err = nullptr)   /* whole or not at all, tried again for a moment while somebody holds it */
{
    const int e = write_file_safely_to(p.c_str(), s.data(), s.size(), nullptr); if (!e) return true;
    fprintf(stderr, "[pc-options] could not write %s (error %d)\n", p.c_str(), e); fflush(stderr); if (err) *err = e; return false;
}
bool s_cfg_held;      /* input.cfg could not be read the last time: what came out is not the file, and does not go back into it */

/* A top-level key of a JSON object: where its value's text starts and ends. Strings and nesting are stepped over. */
bool json_find(const std::string& s, const std::string& key, size_t& a, size_t& b)
{
    int depth = 0;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') depth--;
        else if (c == '"') {
            size_t e = i + 1; while (e < s.size() && s[e] != '"') e += s[e] == '\\' ? 2 : 1;
            if (e >= s.size()) return false;
            size_t q = e + 1; while (q < s.size() && isspace((unsigned char)s[q])) q++;
            if (depth == 1 && q < s.size() && s[q] == ':' && !s.compare(i + 1, e - i - 1, key)) {
                q++; while (q < s.size() && isspace((unsigned char)s[q])) q++;
                a = q; int d = 0;
                for (; q < s.size(); q++) {
                    if (s[q] == '"') { q++; while (q < s.size() && s[q] != '"') q += s[q] == '\\' ? 2 : 1; continue; }
                    if (s[q] == '{' || s[q] == '[') d++;
                    else if ((s[q] == '}' || s[q] == ']') && d-- == 0) break;
                    else if (s[q] == ',' && d == 0) break;
                }
                b = q; while (b > a && isspace((unsigned char)s[b - 1])) b--;
                return true;
            }
            i = e;
        }
    }
    return false;
}
std::string json_get(const std::string& s, const std::string& key) { size_t a, b; return json_find(s, key, a, b) ? s.substr(a, b - a) : std::string(); }
void json_set(std::string& s, const std::string& key, const std::string& val)
{
    size_t a, b;
    if (json_find(s, key, a, b)) { s.replace(a, b - a, val); return; }
    size_t e = s.rfind('}');
    if (e == std::string::npos) { s = "{\n  \"version\": 1\n}\n"; e = s.rfind('}'); }
    size_t l = e; while (l > 0 && isspace((unsigned char)s[l - 1])) l--;
    s = s.substr(0, l) + (l && s[l - 1] != '{' ? "," : "") + "\n  \"" + key + "\": " + val + "\n" + s.substr(e);
}

/* input.cfg: key=value lines, '#' notes. */
std::string cfg_get(const std::string& s, const std::string& key)
{
    std::string v;
    for (size_t i = 0; i < s.size();) {
        size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size();
        std::string l = s.substr(i, e - i); i = e + 1;
        const size_t h = l.find('#'); if (h != std::string::npos) l.resize(h);
        const size_t q = l.find('='); if (q == std::string::npos) continue;
        auto trim = [](std::string x) { while (!x.empty() && isspace((unsigned char)x.back())) x.pop_back(); size_t k = 0; while (k < x.size() && isspace((unsigned char)x[k])) k++; return x.substr(k); };
        if (trim(l.substr(0, q)) == key) v = trim(l.substr(q + 1));
    }
    return v;
}
void cfg_set(std::string& s, const std::string& key, const std::string& val)
{
    for (size_t i = 0; i < s.size();) {
        size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size();
        std::string l = s.substr(i, e - i); size_t k = 0; while (k < l.size() && isspace((unsigned char)l[k])) k++;
        size_t n = k + key.size(), q = n; while (q < l.size() && l[q] == ' ') q++;
        if (!l.compare(k, key.size(), key) && q < l.size() && l[q] == '=') { const bool cr = !l.empty() && l.back() == '\r'; s.replace(i, e - i, key + "=" + val + (cr ? "\r" : "")); return; }
        i = e + 1;
    }
    if (!s.empty() && s.back() != '\n') s += "\n";
    s += key + "=" + val + "\n";
}

std::string cfg_path() { const char* e = getenv("PAD_CONFIG"); return e && *e ? e : root() + "input.cfg"; }

/* ---- the page's contents ------------------------------------------------------------------------------------- */

std::vector<Tab> s_tabs;
std::recursive_mutex s_mx;      /* one thread's own: what a row does may ask for a new picture */
using Lock = std::lock_guard<std::recursive_mutex>;
TmOver* s_over, * s_top;         /* the page that lies over PC SETTINGS; the question that lies over everything */
std::vector<TmSpot> s_spots;
struct Adder { int page, place; void (*add)(Tab&); };
std::vector<Adder>& adders() { static std::vector<Adder> v; return v; }
std::vector<std::pair<std::string, std::string>> s_began;      /* what the game was started with, for the rows that say NEXT START */
enum { PADS = 4 };      /* as many as cellPad.c takes */
bool s_open = false;
std::atomic<bool> s_alone{ false };      /* s_open, but only for s_over: PC SETTINGS is not under it (tm_page_alone) */
/* The page belongs to the player who opened it (s_owner, his controller): the others' buttons do nothing. s_wait: a bit for each controller
 * whose buttons belong to nobody until they are all up, because they opened or closed something here. s_x: who pressed X last. */
int s_owner = 0, s_x = 0, s_silent = 0; u32 s_wait = 0;
/* A dialog over everything: the system's (cellMsgDialog), or a notice of ours (tm_notice.cpp). Every player can answer it.
 * yes: the highlighted button; buttons: 0 none (bars), 1 OK, 2 yes and no; mouse: what it has clicked; fresh: this controller has said nothing since it came up. */
struct { bool up, ours, back, yes; int buttons, pc[2]; std::wstring text, bar[2]; u16 mouse; ULONGLONG opened; struct { u16 prev, held; bool fresh; ULONGLONG at; } pad[PADS]; } s_dlg;
/* The text field the title asks for with cellOskDialog (a game's name, a message). up: 1 typing, 2 answered, until the title closes it. */
struct { int up; uint64_t token; uint32_t limit; std::wstring text, ask; u16 prev[PADS]; ULONGLONG repeat[PADS]; } s_osk;
int s_tab = 0, s_row[TM_PAGES] = {};
u16 s_prev = 0; ULONGLONG s_next_repeat = 0;

std::vector<Choice> percent(int lo, int hi, int step) { std::vector<Choice> v; for (int p = lo; p <= hi; p += step) v.push_back({ std::to_string(p), p ? std::to_wstring(p) + L"%" : L"OFF" }); return v; }
int index_of(const std::vector<Choice>& c, const std::string& v) { const double d = atof(v.c_str()); for (size_t i = 0; i < c.size(); i++) if (c[i].val == v) return (int)i; for (size_t i = 0; i < c.size(); i++) if (!v.empty() && !_stricmp(c[i].val.c_str(), v.c_str())) return (int)i;      /* the launcher writes talk_button=back */
    if (!v.empty() && (isdigit((unsigned char)v[0]) || v[0] == '.')) for (size_t i = 0; i < c.size(); i++) if (std::fabs(atof(c[i].val.c_str()) - d) < 0.001) return (int)i; return -1; }

void build()
{
    static const wchar_t* const name[TM_PAGES] = { L"DISPLAY", L"HDR", L"GRAPHICS", L"EFFECTS", L"HUD", L"CONTROLLER", L"KEYBOARD & MOUSE", L"MUSIC", L"VOICE", L"GAME" };
    static const TmPage own_page[3] = { TM_PAGE_CONTROLLER, TM_PAGE_KEYS, TM_PAGE_GAME };
    std::vector<Choice> dead = percent(0, 40, 4); dead[0].text = L"AS ON THE PS3"; dead[0].help = L"The stick counts from a third of its way on: that is the game's own deadzone.";
    dead.insert(dead.begin(), { "fine", L"FINE", L"Without the game's own deadzone: the smallest move counts. For a stick that comes back to its middle by itself." });
    std::vector<Tab> own = {
        { L"CONTROLLER", {
            { true, "vibration", L"VIBRATION", percent(0, 100, 25), 4, L"How strongly the controller shakes.", true },
            { true, "trigger_effects", L"TRIGGER EFFECTS", { { "0", L"OFF" }, { "50", L"LIGHT" }, { "100", L"NORMAL" }, { "150", L"STRONG" } }, 2, L"DualSense: the triggers push back. The gun shakes in its own rhythm, a weapon has a point to break, an empty one is loose.", true },
            { true, "light_bar", L"LIGHT BAR", { { "0", L"OFF" }, { "1", L"ON" } }, 1, L"DualSense and DualShock 4: green, yellow, red as your health goes down, your side's colour in team matches.", true },
            { true, "touch_pad", L"TOUCH PAD", { { "map", L"BIG MAP" }, { "camera", L"CAMERA" }, { "off", L"NOTHING" } }, 0, L"DualSense and DualShock 4: what pressing the touch pad does in a match.", true },
            { true, "deadzone_left", L"LEFT STICK DEADZONE", dead, 1, L"How far the stick moves before it counts, on top of the game's own deadzone. More helps a worn stick that moves by itself.", true },
            { true, "deadzone_right", L"RIGHT STICK DEADZONE", dead, 1, L"How far the stick moves before it counts, on top of the game's own deadzone. More helps a worn stick that moves by itself.", true },
            { true, "sensitivity_right", L"RIGHT STICK SPEED", percent(50, 200, 25), 2, L"How fast the right stick reacts.", true },
            { true, "invert_right_y", L"INVERT RIGHT STICK", { { "0", L"OFF" }, { "1", L"ON" } }, 0, L"Up looks down and down looks up.", true },
            { true, "prompts", L"BUTTON SYMBOLS", { { "auto", L"AS THE CONTROLLER" }, { "xbox", L"XBOX" }, { "ps", L"PLAYSTATION" }, { "switch", L"SWITCH" }, { "keys", L"KEYBOARD" } }, 0, L"Which buttons the menus and the screen in a match show.", true } } },
        { L"MOUSE", {
            { true, "mouse_stick", L"MOUSE MOVES", { { "right", L"LOOK AROUND, AIM" }, { "left", L"LEFT STICK (STEER)" }, { "off", L"NOTHING" } }, 0, L"What moving the mouse does while you drive. You can switch between controller and keyboard at any time.", true },
            { true, "mouse_speed", L"MOUSE SPEED", { { "25", L"25%" }, { "50", L"50%" }, { "75", L"75%" }, { "100", L"100%" }, { "125", L"125%" }, { "150", L"150%" }, { "200", L"200%" }, { "300", L"300%" }, { "400", L"400%" } }, 3, L"How far a move of the mouse goes.", true },
            { true, "mouse_invert_y", L"INVERT MOUSE", { { "0", L"OFF" }, { "1", L"ON" } }, 0, L"Up looks down and down looks up.", true } } },
        { L"GAME", {
            { false, "balance", L"BALANCE", {
                { "\"console\"", L"AS ON THE PS3", L"Offline the numbers on the disc, in your online rooms the last ones known from Sony's servers. In a room the host's choice counts for everybody." },
                { "\"official\"", L"LAST OFFICIAL", L"The last numbers known from Sony's servers, offline too: Roadkill, Crimson Fury, Reaper, Axel, Death Warrant and Darkside. From the next match on." },
                { "\"shipped\"", L"AS SHIPPED", L"The numbers on the disc, in the online rooms you open too. From the next match on." } }, 0, L"Damage, health and recharge of some cars.", true,
                [](const Row& r) { const std::string& v = r.c[r.cur].val; tm_balance_row(v.substr(1, v.size() - 2).c_str()); } } } } };
    if (tm_designs_on()) own[2].rows.push_back({ false, "designsOfOthers", L"OTHER PLAYERS' DESIGNS", { { "\"all\"", L"EVERYONE" }, { "\"none\"", L"NOBODY" } }, 0, L"Paint jobs that other players made themselves. Nobody: their cars wear the game's own paint.", true,
        [](const Row& r) { tm_designs_show(r.c[r.cur].val == "\"all\""); } });
    std::vector<Tab> all(TM_PAGES); for (int i = 0; i < TM_PAGES; i++) all[i].name = name[i];
    for (int i = 0; i < 3; i++) all[own_page[i]].rows = std::move(own[i].rows);
    for (auto& a : adders()) a.add(all[a.page]);
    const std::string js = read_all(root() + "Calypso.json"), ic = tm_input_cfg(); s_tabs.clear();
    for (auto& t : all) if (!t.rows.empty()) s_tabs.push_back(std::move(t));
    for (auto& t : s_tabs) for (auto& r : t.rows) {
        if (r.key.empty()) { r.cur = std::max(0, r.cur); continue; }
        const std::string v = r.cfg ? cfg_get(ic, r.key) : json_get(js, r.key); const int i = index_of(r.c, v);
        if (r.cur >= 0) {}
        else if (i < 0 && !v.empty() && v[0] != '"' && v != "true" && v != "false" && v != "null") { r.c.push_back({ v, std::wstring(v.begin(), v.end()) }); r.cur = (int)r.c.size() - 1; }   /* set by hand to something else: kept and shown */
        else r.cur = i >= 0 ? i : r.def;
        const auto b = std::find_if(s_began.begin(), s_began.end(), [&](auto& p) { return p.first == r.key; });
        if (b == s_began.end()) s_began.push_back({ r.key, r.start = r.c[r.cur].val }); else r.start = b->second;
    }
}

std::wstring s_unsaved;      /* what the help line says instead until the next press: a change that could not be kept */
bool store(Row& r)      /* the row has another value: into its file, and what it does at once. false: the file could not be changed, and nothing is */
{
    const std::string v = r.c[r.cur].val;
    if (!r.key.empty()) {
        const std::string p = r.cfg ? cfg_path() : root() + "Calypso.json"; std::string s; int no = 0; bool ok = read_file(p, s, &no);
        if (ok) { if (r.cfg) cfg_set(s, r.key, v); else json_set(s, r.key, v); ok = write_all(p, s, &no); }
        if (!ok) { char why[300]; write_error_words(no, p.c_str(), why, sizeof why); s_unsaved = L"This could not be saved, so nothing has changed. " + tm_wide_text(why); return false; }
        fprintf(stderr, "[pc-options] %s = %s\n", r.key.c_str(), v.c_str()); fflush(stderr); }
    if (r.cfg) cellPad_config_reload();
    if (r.apply) { const auto f = r.apply; f(Row(r)); }      /* a copy: it may fill the pages anew */
    return true;
}
std::wstring why_off(const Row& r) { return r.off ? r.off(r) : std::wstring(); }
void change(Row& r, int to) { if (to != r.cur && to >= 0 && to < (int)r.c.size()) { const int was = r.cur; r.cur = to; if (!store(r)) r.cur = was; } }
void look() { if (s_tab < (int)s_tabs.size()) for (Row& r : s_tabs[s_tab].rows) if (r.look) r.look(r); }

/* ---- drawing ---------------------------------------------------------------------------------------------------- */

void draw_dialog(ID2D1RenderTarget* rt, Pen& p, const Names& nm)
{
    const uint32_t RED = C_RED, DIM = C_TITLE_DIM, LIT = C_LIT;
    IDWriteTextFormat* f = p.fmt(27, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER); IDWriteTextLayout* l = nullptr; DWRITE_TEXT_METRICS m = {};
    if (!f) return;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    if (SUCCEEDED(tm_dw->CreateTextLayout(s_dlg.text.c_str(), (UINT32)s_dlg.text.size(), f, 620, 440, &l))) l->GetMetrics(&m);
    const int bars = (s_dlg.pc[0] >= 0) + (s_dlg.pc[1] >= 0);
    const float body = m.height + bars * 62.0f, h = body + (s_dlg.buttons ? 150.0f : 90.0f), top = 360 - h / 2;
    p.col(0x000000, 0.90f); rt->FillRectangle(D2D1::RectF(280, top, 1000, top + h), p.br);
    p.stroke(272, 1008, top, 9, RED, 1, 17); p.stroke(272, 1008, top + h, 9, RED, 1, 53);
    if (l) { p.col(LIT, 1); rt->DrawTextLayout(D2D1::Point2F(330, top + 45), l, p.br, D2D1_DRAW_TEXT_OPTIONS_CLIP); l->Release(); }
    f->Release();
    float y = top + 45 + m.height + 30;
    for (int i = 0; i < 2; i++) if (s_dlg.pc[i] >= 0) {
        p.text(s_dlg.bar[i], 640, y, 18, DIM, 1, 1, DWRITE_FONT_WEIGHT_SEMI_BOLD, false);
        p.col(0x2A2422, 1); rt->FillRectangle(D2D1::RectF(380, y + 16, 900, y + 26), p.br);
        p.col(RED, 1); rt->FillRectangle(D2D1::RectF(380, y + 16, 380 + 5.2f * std::min(100, s_dlg.pc[i]), y + 26), p.br); y += 62; }
    if (!s_dlg.buttons) return;
    y = top + h - 48;
    if (s_dlg.buttons == 1) { p.stroke(560, 720, y, 38, RED, 1, 91); p.text(L"OK", 640, y - 1, 27, LIT, 1, 1); s_spots.push_back({ TmSpot::BUTTON, 0, 560, y - 22, 720, y + 22 }); }
    else for (int i = 0; i < 2; i++) { const float x = i ? 760.0f : 520.0f; const bool on = s_dlg.yes == (i == 0);
        if (on) p.stroke(x - 80, x + 80, y, 38, RED, 1, 91);
        p.text(i ? L"NO" : L"YES", x, y - 1, 27, on ? LIT : DIM, 1, 1); s_spots.push_back({ TmSpot::BUTTON, i, x - 80, y - 22, x + 80, y + 22 }); }
    float x = s_dlg.back ? 545.0f : 595.0f; const float ky = top + h + 30;
    const float ka = nm.accept.size() < 2 ? 0.0f : p.width(nm.accept, 15, DWRITE_FONT_WEIGHT_BOLD) / 2 - 5, kb = nm.back.size() < 2 ? 0.0f : p.width(nm.back, 15, DWRITE_FONT_WEIGHT_BOLD) / 2 - 5;
    x -= ka + kb; p.key(x, ky, nm.accept, LIT, nm.accept.size() < 2); x += ka; p.text(L"SELECT", x + 20, ky - 1, 19, 0xC9BFB4, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD); x += 115;
    x += kb;
    if (s_dlg.back) { p.key(x, ky, nm.back, nm.cb, nm.back.size() < 2); x += kb; p.text(L"BACK", x + 20, ky - 1, 19, 0xC9BFB4, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD); }
}
void draw_field(ID2D1RenderTarget* rt, Pen& p, const Names& nm)
{
    const uint32_t RED = C_RED, DIM = C_TITLE_DIM, LIT = C_LIT; const float top = 255, h = 190;
    p.col(0x000000, 0.90f); rt->FillRectangle(D2D1::RectF(280, top, 1000, top + h), p.br);
    p.stroke(272, 1008, top, 9, RED, 1, 17); p.stroke(272, 1008, top + h, 9, RED, 1, 53);
    p.text(s_osk.ask.empty() ? L"ENTER TEXT" : s_osk.ask, 640, top + 46, 25, LIT, 1, 1);
    p.col(0x2A2422, 1); rt->FillRectangle(D2D1::RectF(330, top + 76, 950, top + 124), p.br);
    std::wstring t = s_osk.text; float w = p.width(t, 27, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    while (w > 590 && !t.empty()) { t.erase(0, 1); w = p.width(t, 27, DWRITE_FONT_WEIGHT_SEMI_BOLD); }        /* the end of a long one */
    p.text(t, 342, top + 99, 27, LIT, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD, false);
    p.col(RED, 1); rt->FillRectangle(D2D1::RectF(346 + w, top + 84, 349 + w, top + 116), p.br);
    wchar_t n[32]; swprintf(n, 32, L"%u / %u", (unsigned)s_osk.text.size(), s_osk.limit); p.text(n, 950, top + 146, 16, DIM, 1, 2, DWRITE_FONT_WEIGHT_SEMI_BOLD, false);
    const bool keys = cellPad_prompt_kind() == 0; const float ky = top + h + 30; float x = 330;
    auto prompt = [&](const std::wstring& b, const wchar_t* s, uint32_t c, u16 press) {
        const float from = x - 11;
        const bool round = b.size() < 2; const float half = round ? 11.0f : std::max(11.0f, p.width(b, 15, DWRITE_FONT_WEIGHT_BOLD) / 2 + 6);
        p.key(x + half - 11, ky, b, c, round); x += 2 * half + 8; p.text(s, x, ky - 1, 19, 0xC9BFB4, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD); x += p.width(s, 19, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 40;
        if (press) s_spots.push_back({ TmSpot::PRESS, press, from, ky - 16, x - 34, ky + 16 }); };
    if (keys) { prompt(L"ENTER", L"OK", LIT, B_X); prompt(L"ESC", L"CANCEL", LIT, B_O); }
    else { prompt(nm.accept, L"OK", LIT, B_X); prompt(nm.back, L"CANCEL", nm.cb, B_O); prompt(L"\u2195", L"LETTER", LIT, 0); prompt(L"\u2194", L"DELETE / NEXT", LIT, 0); }
}
void head(Pen& p, const Names& nm) { std::vector<std::wstring> names; for (auto& t : s_tabs) names.push_back(t.name); tm_page_head(p, nm, L"PC SETTINGS", names, s_tab); }
void draw_page(Pen& p, const Names& nm)
{
    look();
    const Tab& t = s_tabs[s_tab]; const int sel = s_row[s_tab]; const Row& at = t.rows[sel]; const std::wstring why = why_off(at); const TmDraw d = { p, nm, at, s_dlg.up || s_osk.up == 1 };
    if (t.whole && t.whole(d)) return;
    tm_page_backdrop(p); head(p, nm);
    /* there is room for 8 rows: a page with more moves with the chosen one, and arrows beside it say that there is more (they can be clicked) */
    static size_t first, of; const size_t n = t.rows.size(), room = 8; if (of != (size_t)s_tab) { of = (size_t)s_tab; first = 0; }
    first = n <= room ? 0 : std::clamp(first, (size_t)std::max(0, sel - (int)room + 1), std::min((size_t)sel, n - room));
    if (n > room) for (const int down : { 0, 1 }) if (down ? first + room < n : first > 0) {
        const float y = down ? 530.0f : 201.0f; p.text(down ? L"\u25BC" : L"\u25B2", t.right + 24, y - 1, 17, C_LIT, 1, 1); s_spots.push_back({ TmSpot::PRESS, down ? B_DOWN : B_UP, t.right + 8, y - 20, t.right + 40, y + 20 }); }
    for (size_t i = first; i < std::min(n, first + room); i++) {
        const Row& r = t.rows[i]; const float y = 201 + 47.0f * (i - first); const bool on = (int)i == sel, grey = on ? !why.empty() : !why_off(r).empty(); const float a = !grey ? (r.pale && !on ? 0.45f : 1.0f) : on ? 0.62f : 0.42f;
        s_spots.push_back({ TmSpot::ROW, (int)i, 108, y - 22, t.right, y + 22 });
        if (on) p.stroke(108, t.right, y, 38, C_RED, 1, 91);
        p.text(r.label, 419, y - 1, 29, on ? C_LIT : C_DIM, a, 2);
        const std::wstring& v = r.c[r.cur].text; const float vw = p.width(v, 23, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        p.text(v, 460, y - 1, 23, on ? C_LIT : C_MID, a, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        if (on && !r.act) {
            p.arrow(438, y, -1, C_LIT, !grey && (r.cur > 0 || r.turn) ? 1 : 0.35f); p.arrow(460 + vw + 21, y, 1, C_LIT, !grey && (r.cur + 1 < (int)r.c.size() || r.turn) ? 1 : 0.35f);
            s_spots.push_back({ TmSpot::LEFT, (int)i, 422, y - 20, 456, y + 20 }); s_spots.push_back({ TmSpot::RIGHT, (int)i, 460 + vw + 4, y - 20, 460 + vw + 38, y + 20 });
            s_spots.push_back({ TmSpot::VALUE, (int)i, 456, y - 20, 460 + vw + 4, y + 20 }); }
        if (on && r.act) s_spots.push_back({ TmSpot::VALUE, (int)i, 108, y - 22, t.right, y + 22 });
        const std::wstring tag = !r.live && !r.key.empty() && r.c[r.cur].val != r.start ? L"NEXT START" : r.tag ? r.tag(r) : std::wstring();
        if (!tag.empty()) p.text(tag, t.right - 17, y - 1, 16, on ? C_NEXT_ON : C_NEXT, 1, 2, DWRITE_FONT_WEIGHT_SEMI_BOLD, false);
    }
    if (t.side) t.side(d);
    const std::wstring& own = at.c[at.cur].help;
    p.sentence(!s_unsaved.empty() ? s_unsaved : !why.empty() ? why : (own.empty() ? at.help : own) + (at.live || at.key.empty() ? L"" : L" Takes effect the next time the game starts."), 519, 614, 19, C_HELP, 960);
    tm_page_hints(p, { { { L"\u2195", L"PREV/NEXT", C_LIT }, 0 }, at.act || at.turn ? std::pair<Pen::Hint, u16>{ { nm.accept, at.verb, C_LIT }, B_X } : std::pair<Pen::Hint, u16>{ { L"\u2194", L"CHANGE", C_LIT }, 0 },
        { { nm.l + L" " + nm.r, L"PAGES", C_LIT }, B_R1 }, { { nm.def, L"DEFAULTS", nm.cd }, B_TRI }, { { nm.back, L"BACK", nm.cb }, B_O } });
}
bool up() { return s_open || s_dlg.up || s_osk.up == 1 || s_top; }      /* something of ours is on the screen */
u32 s_drawn_w, s_drawn_h;
void draw()
{
    if (!up()) { rsx_live_draw_overlay(nullptr, 0, 0); return; }
    u32 W = 0, H = 0; rsx_live_draw_window_size(&W, &H); s_drawn_w = W; s_drawn_h = H;
    const Names nm = tm_names(s_open && !s_dlg.up && !s_top && s_osk.up != 1 ? s_owner : -1); s_spots.clear();
    tm_paint(W, H, [&](Pen& p) {
        if (s_top && s_over) rsx_live_draw_hdr_field(0, 0, 0, 0, 0);      /* CALIBRATE lies under it and is not drawn */
        if (s_top) {      /* of the page only its title and its tabs stay, dimmed: nothing else can be pressed */
            if (s_open) { tm_page_backdrop(p); if (!s_alone) head(p, nm); }
            const float y = p.oy + 150 * p.k; p.whole(); p.box(0, 0, p.W, s_open ? y : p.H, 0x000000, 0.45f); if (s_open) p.box(0, y, p.W, p.H, 0x000000, 0.96f); p.page();
            s_spots.clear(); s_top->draw(p, nm); return; }
        if (s_over) s_over->draw(p, nm); else if (s_open) draw_page(p, nm);
        if (!s_dlg.up && s_osk.up != 1) return;
        p.whole(); p.box(0, 0, p.W, p.H, 0x000000, 0.45f); p.page(); s_spots.clear();      /* what lies under it cannot be reached */
        if (s_dlg.up) draw_dialog(p.rt, p, nm); else draw_field(p.rt, p, nm);
    }, [&](const void* px) { rsx_live_draw_overlay(px, W, H); });
}
void follow_window() { u32 w = 0, h = 0; if (!up()) return; rsx_live_draw_window_size(&w, &h); if (w != s_drawn_w || h != s_drawn_h) draw(); }      /* it has another size now */
void page_shown(bool on) { if (s_open && !s_alone && s_tab < (int)s_tabs.size() && s_tabs[s_tab].shown) s_tabs[s_tab].shown(on); }
void turn_to(int tab) { if (tab == s_tab) return; page_shown(false); s_tab = tab; page_shown(true); }

/* ---- the pad ---------------------------------------------------------------------------------------------------- */

int on_pad(u32 port, u16 b, u8 lx, u8 ly);
void osk_end(int result)      /* s_mx held. 0 = the text, 1 = cancelled */
{
    if (s_osk.up != 1) return;
    std::vector<uint16_t> t(s_osk.text.begin(), s_osk.text.end());
    s_osk.up = 2; osk_native_did_finish(s_osk.token, result, t.data(), (uint32_t)t.size());
    draw();
}
/* Without a keyboard: up and down change the last letter, right adds one, left takes it away. */
void osk_pad(u32 port, u16 b, u8 lx, u8 ly)
{
    if (lx < 50) b |= B_LEFT; if (lx > 205) b |= B_RIGHT; if (ly < 50) b |= B_UP; if (ly > 205) b |= B_DOWN;
    const u16 dirs = B_UP | B_DOWN | B_LEFT | B_RIGHT; const ULONGLONG now = GetTickCount64();
    u16 hit = b & ~s_osk.prev[port]; s_osk.prev[port] = b;
    if (hit & dirs) s_osk.repeat[port] = now + 380; else if ((b & dirs) && now >= s_osk.repeat[port]) { hit |= b & dirs; s_osk.repeat[port] = now + 90; }
    if (!hit) return;
    if (hit & B_X) { osk_end(0); return; }
    if (hit & B_O) { osk_end(1); return; }
    static const wchar_t set[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz0123456789-_.!'"; const int n = (int)wcslen(set);
    std::wstring& t = s_osk.text;
    if ((hit & B_LEFT) && !t.empty()) t.pop_back();
    else if ((hit & B_RIGHT) && t.size() < s_osk.limit) t += L'A';
    else if (hit & (B_UP | B_DOWN)) {
        if (t.empty()) t = L"A";
        else { const wchar_t* at = wcschr(set, t.back()); t.back() = at ? set[((int)(at - set) + (hit & B_UP ? 1 : n - 1)) % n] : L'A'; } }
    draw();
}
void osk_open(const OskNativeRequest* r)
{
    { Lock lk(s_mx);
      s_osk.token = r->token; s_osk.limit = r->limit; s_osk.text.clear(); s_osk.ask.clear(); for (u16& p : s_osk.prev) p = 0xFFFF;
      for (const uint16_t* c = r->message; *c; c++) s_osk.ask += (wchar_t)*c;
      for (const uint16_t* c = r->initial; *c; c++) s_osk.text += (wchar_t)*c;
      if (s_osk.text.empty() && r->limit <= 32) { const char* e = np_own_name(); s_osk.text = tm_wide_text(*e ? e : "Calypso").substr(0, r->limit); }     /* one press is enough */
      if (s_dlg.ours) s_dlg.up = s_dlg.ours = false;      /* a notice makes room */
      s_osk.up = 1; cellPad_keys_off = 1; cellPad_set_ui_hook(on_pad); }
    osk_native_did_open(r->token);
    Lock lk(s_mx); if (tm_gfx()) draw();
}
void osk_close(uint64_t token)
{
    Lock lk(s_mx); if (!s_osk.up || s_osk.token != token) return;
    const bool shown = s_osk.up == 1; s_osk.up = 0; cellPad_keys_off = 0; s_prev = 0xFFFF; s_wait |= (1u << PADS) - 1u;      /* the press that answered it (Enter: controller 1) is not the game's */
    if (shown) draw();
}
}   // namespace

/* A character of the keyboard (the window's WM_CHAR). 1 = taken. */
int tm_text_char(unsigned c, bool again)
{
    Lock lk(s_mx); if (s_top && s_top->text(c, again)) return 1; if (!s_top && !s_dlg.up && s_alone && s_over && s_over->types() && s_over->text(c, again)) return 1;
    if (s_osk.up != 1) return s_osk.up != 0;
    if (c == L'\r' || c == 27) { if (!again) osk_end(c == 27); return 1; }
    if (c == L'\b') { if (!s_osk.text.empty()) s_osk.text.pop_back(); }
    else if (c >= 32 && c != 127 && s_osk.text.size() < s_osk.limit) s_osk.text += (wchar_t)c;
    draw(); return 1;
}

namespace {
void page_press(u16 hit)
{
    s_unsaved.clear(); Tab& t = s_tabs[s_tab]; look(); Row& r = t.rows[s_row[s_tab]]; const int n = (int)t.rows.size(), nt = (int)s_tabs.size(); const bool can = why_off(r).empty();
    if (hit & (B_O | B_START)) { page_shown(false); s_open = false; s_wait |= 1u << s_owner; draw(); tm_pc_options_closed(); return; }
    if (hit & B_UP) s_row[s_tab] = (s_row[s_tab] + n - 1) % n;
    else if (hit & B_DOWN) s_row[s_tab] = (s_row[s_tab] + 1) % n;
    else if (hit & B_L1) turn_to((s_tab + nt - 1) % nt);
    else if (hit & B_R1) turn_to((s_tab + 1) % nt);
    else if (hit & B_TRI) for (size_t i = s_tabs[s_tab].rows.size(); i-- > 0;) { if (i >= s_tabs[s_tab].rows.size()) continue; Row& q = s_tabs[s_tab].rows[i]; if (!q.act && !q.turn && why_off(q).empty()) change(q, q.def); }      /* from below: HDR OUTPUT off or FULL SCREEN greys the rows under it */
    else if (r.turn) { if (can && (hit & (B_LEFT | B_RIGHT | B_X))) { const auto f = r.turn; f(hit); } }
    else if (r.act) { if (can && (hit & B_X)) { const auto f = r.act; f(); } }
    else if (can && (hit & (B_LEFT | B_RIGHT | B_X))) { const int c = (int)r.c.size(); change(r, hit & B_X ? (r.cur + 1) % c : r.cur + (hit & B_LEFT ? -1 : 1)); }
    draw();
}
bool question(u32 port, u16 b)      /* true: it is up and has the pads: every controller can answer it. Controller 1 looks whether it comes or goes, he always reports */
{
    static u16 prev[PADS]; static ULONGLONG repeat[PADS]; static bool typed; TmOver* const q = port ? s_top : tm_question(); bool ended = false;
    if (!port && typed != (q ? q->types() : s_alone && s_over && !s_dlg.up && s_over->types())) { typed = !typed; ended = !typed; cellPad_keys_off = typed || s_osk.up == 1; }
    if (q != s_top) {
        if (q) page_shown(false); s_top = q;
        if (!q) { page_shown(true); s_prev = 0xFFFF; const bool any = ended || std::any_of(prev, prev + PADS, [](u16 b) { return b != 0; }); for (int p = 0; p < PADS; p++) { s_dlg.pad[p].prev = 0xFFFF; if (any) s_wait |= 1u << p; } }      /* the press that answered it is nobody else's */
        for (u16& p : prev) p = 0xFFFF; draw(); }
    if (ended && s_alone) { s_prev = 0xFFFF; for (int p = 0; p < PADS; p++) s_wait |= 1u << p; }
    if (!q) return ended;      /* this report was made before the keyboard was a controller again: the key that ended it is still down */
    const u16 dirs = B_UP | B_DOWN | B_LEFT | B_RIGHT; const ULONGLONG now = GetTickCount64(); u16 hit = b & ~prev[port]; prev[port] = b;
    if (hit & dirs) repeat[port] = now + 380; else if ((b & dirs) && now >= repeat[port]) { hit |= b & dirs; repeat[port] = now + 90; }
    if (!port) q->tick(); if (hit) q->pad(hit, b); return true;
}
int on_pad(u32 port, u16 b, u8 lx, u8 ly)
{
    if (port == 0) tm_prompts_tick();
    if (port >= PADS) return 0;
    std::unique_lock<std::recursive_mutex> lk(s_mx, std::defer_lock); if (!s_alone) lk.lock(); else if (!lk.try_lock()) return 1;      /* such a page is drawn by a thread of its own: the game does not wait for it, the next report says the same */
    const ULONGLONG now = GetTickCount64(); const u32 me = 1u << port;
    if (port == 0) { tm_pointer_tick(up() && !(s_open && s_owner && !s_dlg.up && !s_top && s_osk.up != 1 && cellPad_keyboard_player(-1) && cellPad_stands_for() != s_owner)); follow_window(); }      /* another player's page is not for the mouse */
    static u16 last[PADS]; if (b & ~last[port] & B_X) s_x = (int)port; last[port] = b;      /* the game's Options menu obeys every controller */
    if (question(port, b | (lx < 50 ? B_LEFT : lx > 205 ? B_RIGHT : 0) | (ly < 50 ? B_UP : ly > 205 ? B_DOWN : 0))) return 1;
    if (s_dlg.up) {                                        /* the system has the pads; dlg_answer takes what they say from here */
        if (lx < 50) b |= B_LEFT; if (lx > 205) b |= B_RIGHT;
        auto& d = s_dlg.pad[port]; d.held = b; d.at = now;
        if (d.fresh) { if (now - s_dlg.opened < 500) d.prev |= b; d.fresh = false; }      /* the first report: what is down is the press that opened it */
        return 1; }
    if (s_osk.up) { if (s_osk.up == 1) osk_pad(port, b, lx, ly); return 1; }
    if (!s_open && !(s_wait & me)) return tm_music_pad((int)port, b);
    if (lx < 50) b |= B_LEFT; if (lx > 205) b |= B_RIGHT; if (ly < 50) b |= B_UP; if (ly > 205) b |= B_DOWN;   /* the stick as the d-pad */
    if (s_wait & me) { if (!b) s_wait &= ~me; if ((int)port == s_owner) s_prev = b; return 1; }      /* the press that closed the page is not the game's, nor is the one that opened it ours */
    if ((int)port == s_owner) s_silent = 0;
    else if (++s_silent < 300 || !b) return 1;
    else { s_owner = (int)port; s_silent = 0; s_prev = 0; }      /* the owner's controller is gone: the page is his who presses something */
    const u16 dirs = B_UP | B_DOWN | B_LEFT | B_RIGHT;
    u16 hit = b & ~s_prev;
    if (hit & dirs) s_next_repeat = now + 380;
    else if ((b & dirs) && now >= s_next_repeat) { hit |= b & dirs; s_next_repeat = now + 110; }
    s_prev = b;
    if (s_over) { s_over->tick(); if (s_over && hit) s_over->pad(hit, b); return 1; }
    if (hit) page_press(hit);
    return 1;
}

/* ---- a system dialog ------------------------------------------------------------------------------------------------- */

void dlg_up(bool ours, bool yes)      /* s_mx held: what is held now answers nothing */
{
    s_dlg.up = true; s_dlg.ours = ours; s_dlg.yes = yes; s_dlg.mouse = 0; s_dlg.opened = GetTickCount64(); for (auto& d : s_dlg.pad) d = { 0xFFFF, 0, true, 0 };
    cellPad_set_ui_hook(on_pad);
}
void dlg_down(void)                   /* s_mx held: the press that answered it is not the game's */
{
    s_dlg.up = s_dlg.ours = false; s_prev = 0xFFFF; bool any = false; for (const auto& d : s_dlg.pad) any |= (d.prev & (B_X | B_O)) != 0; if (any) s_wait |= (1u << PADS) - 1u;      /* nor that of the one it stands in for (cellPad_stands_for) */
    draw();
}
int dlg_answer(u32 host)              /* s_mx held. host: controller 1 as cellPad knows it: the game reads its pads less often than it asks here, or not at all */
{
    tm_pointer_tick(true); follow_window();
    const ULONGLONG now = GetTickCount64(); u16 hit = 0; bool asks = false;
    for (int p = 0; p < PADS; p++) {
        auto& d = s_dlg.pad[p]; if (now - d.at > 250) d.held = 0; const u16 b = d.held | (p ? 0 : (u16)host);
        if (question((u32)p, b)) { asks = true; continue; }      /* the screen's question lies over the dialog */
        hit |= b & ~d.prev; d.prev = b; }
    if (asks) return 0;
    hit |= s_dlg.mouse; s_dlg.mouse = 0;
    if (hit & B_X) return s_dlg.buttons == 2 && !s_dlg.yes ? 2 : 1;
    if (hit & B_O) { if (s_dlg.back) return 3; if (s_dlg.buttons == 2) return 2; }      /* a question that cannot be backed out of: no */
    if (s_dlg.buttons == 2 && (hit & (B_LEFT | B_RIGHT))) { const bool y = (hit & B_LEFT) != 0; if (y != s_dlg.yes) { s_dlg.yes = y; draw(); } }
    return 0;
}
int dlg_show(u32 type, const char* text, const int pc[2], const char* const bar[2])
{
    Lock lk(s_mx);
    if (!tm_gfx()) return 0;
    const bool fresh = !s_dlg.up || s_dlg.ours;      /* a notice makes room: tm_notice.cpp shows it again afterwards */
    s_dlg.text = tm_wide_text(text); s_dlg.buttons = (type >> 12) & 0xFu ? 0 : (type & 0x30u) == 0x10u ? 2 : 1; s_dlg.back = !(type & 0x80u);
    for (int i = 0; i < 2; i++) { s_dlg.pc[i] = pc[i]; s_dlg.bar[i] = tm_wide_text(bar[i]); }
    if (s_dlg.buttons) tm_start_end();      /* a question: the start picture makes room */
    if (fresh) dlg_up(false, !(type & 0x100u));
    draw();
    return 1;
}
int dlg_poll(void) { const u32 host = cellpad_host_buttons(); Lock lk(s_mx); return dlg_answer(host); }
void dlg_hide(void) { Lock lk(s_mx); dlg_down(); }
}   // namespace

void tm_dialog_install(void)
{
    cellPad_set_ui_hook(on_pad);                                             /* the page, the dialogs, and tm_prompts_tick */
    { Lock lk(s_mx); build(); }                                              /* what the game starts with */
    const char* e = getenv("TM_DIALOGS"); const bool ask = !e || e[0] != '0';
    tm_notice_install(ask); if (ask) tm_trophy_install();
    if (!ask) return;                                                        /* 0 = answered by the program, as before 2026-12-22 */
    static const CellMsgDialogUi ui = { dlg_show, dlg_poll, dlg_hide };
    cellMsgDialog_set_ui(&ui);
    static const OskProgramHost osk = { osk_open, osk_close }; osk_program_host(&osk);
}

/* For tm_notice.cpp: a sentence of ours with an OK, when nobody else's dialog stands ... */
bool tm_dialog_notice(const char* text)
{
    Lock lk(s_mx);
    if (s_dlg.up || s_osk.up || s_top || !tm_gfx()) return false;
    s_dlg.text = tm_wide_text(text); s_dlg.buttons = 1; s_dlg.back = true; /* BACK reads it too: nobody is kept by a message */ s_dlg.pc[0] = s_dlg.pc[1] = -1;
    dlg_up(true, true); draw(); return true;
}
/* ... once a frame while it stands: 1 = read and gone, 0 = not yet, -1 = the game's own dialog has taken its place ... */
int tm_dialog_notice_read(void)
{
    const u32 host = cellpad_host_buttons(); Lock lk(s_mx);
    if (!s_dlg.up || !s_dlg.ours) return -1;
    if (!dlg_answer(host)) return 0;
    dlg_down(); return 1;
}
/* ... and a picture over the whole window that takes no buttons (nullptr: away with it). false: something of ours stands there, whose picture stays. */
bool tm_overlay_picture(const void* bgra, u32 w, u32 h)
{
    Lock lk(s_mx); if (up()) return false;
    rsx_live_draw_overlay(bgra, w, h); return true;
}

bool tm_pc_options_is_open(void) { return s_open || s_dlg.up || s_top; }      /* a dialog and the screen's question too: their buttons are the menus' keys, also in a match */
bool tm_pc_options_show(int port)
{
    Lock lk(s_mx);
    if (s_open || !tm_gfx()) return false;
    const std::wstring was = s_tab < (int)s_tabs.size() ? s_tabs[s_tab].name : L""; const int row = s_row[s_tab];
    build(); s_tab = 0; memset(s_row, 0, sizeof s_row); s_open = true; s_prev = 0xFFFF;
    for (size_t i = 0; i < s_tabs.size(); i++) if (was == L"MUSIC" && s_tabs[i].name == was && tm_music_now().state != TM_MUSIC_OFF) { s_tab = (int)i; s_row[i] = std::min(row, (int)s_tabs[i].rows.size() - 1); }      /* who looks for another song in a match does it again: straight back to it */
    s_owner = port >= 0 && port < PADS ? port : s_x; s_silent = 0; s_wait |= 1u << s_owner;
    cellPad_set_ui_hook(on_pad); page_shown(true);
    draw();
    return true;
}

/* ---- for the files with the rows (tm_page.h) ----------------------------------------------------------------------------- */

TmPageRows::TmPageRows(TmPage page, int place, void (*add)(Tab&)) { auto& v = adders(); v.push_back({ page, place, add }); std::stable_sort(v.begin(), v.end(), [](const Adder& a, const Adder& b) { return a.place < b.place; }); }
std::string tm_root(void) { return root(); }
std::string tm_setting(const char* key) { return json_get(read_all(root() + "Calypso.json"), key); }
bool tm_setting_set(const char* key, const std::string& val) { Lock lk(s_mx); const std::string p = root() + "Calypso.json"; std::string s; if (!read_file(p, s)) return false; json_set(s, key, val); return write_all(p, s); }
std::string tm_input_cfg(void) { Lock lk(s_mx); std::string s; s_cfg_held = !read_file(cfg_path(), s); return s; }
bool tm_input_cfg_held(void) { Lock lk(s_mx); return s_cfg_held; }
bool tm_input_cfg_write(const std::string& text) { Lock lk(s_mx); const bool ok = !s_cfg_held && write_all(cfg_path(), text); cellPad_config_reload(); return ok; }
std::string tm_cfg_get(const std::string& text, const std::string& key) { return cfg_get(text, key); }
void tm_cfg_set(std::string& text, const std::string& key, const std::string& val) { cfg_set(text, key, val); }

Row* tm_row(const char* key) { Lock lk(s_mx); for (auto& t : s_tabs) for (auto& r : t.rows) if (r.key == key) return &r; return nullptr; }
std::string tm_row_val(const char* key) { Lock lk(s_mx); const Row* r = tm_row(key); return r ? r->c[r->cur].val : std::string(); }
bool tm_row_set(const char* key, const std::string& val) { Lock lk(s_mx); Row* r = tm_row(key); const int i = r ? index_of(r->c, val) : -1; if (i >= 0) change(*r, i); return i >= 0; }

bool tm_page_covered(void) { return s_top || s_dlg.up || s_osk.up == 1; }
bool tm_page_alone(TmOver* o, int port)
{
    Lock lk(s_mx); if (!o || up() || !tm_gfx()) return false;
    s_open = true; s_alone = true; s_over = o; s_prev = 0xFFFF; s_owner = port >= 0 && port < PADS ? port : s_x; s_silent = 0; s_wait |= 1u << s_owner; rsx_live_draw_window_size(&s_drawn_w, &s_drawn_h); cellPad_set_ui_hook(on_pad); return true;      /* its owner draws it */
}
bool tm_page_is_alone(void) { return s_alone; }
void tm_page_unspot(void) { s_spots.clear(); }
void tm_page_over(TmOver* o)
{
    Lock lk(s_mx); if (!s_open || o == s_over) return; TmOver* was = s_over;
    if (s_alone && !o) { s_over = nullptr; s_alone = false; s_open = false; s_wait |= 1u << s_owner; if (was) was->closed(); draw(); return; }
    if (!was) page_shown(false); s_over = o; if (was) was->closed(); if (!s_over) page_shown(true); draw();
}
void tm_page_redraw(void) { Lock lk(s_mx); if (up()) draw(); }
void tm_page_rebuild(void)
{
    Lock lk(s_mx); if (!s_open || s_alone) return;
    const std::wstring tab = s_tabs[s_tab].name; const std::string key = s_tabs[s_tab].rows[s_row[s_tab]].key;
    build();
    for (size_t i = 0; i < s_tabs.size(); i++) { s_row[i] = std::min(s_row[i], (int)s_tabs[i].rows.size() - 1); if (s_tabs[i].name == tab) s_tab = (int)i; }
    for (size_t i = 0; i < s_tabs[s_tab].rows.size(); i++) if (!key.empty() && s_tabs[s_tab].rows[i].key == key) s_row[s_tab] = (int)i;
    draw();
}
bool tm_page_place(float x, float y, float w, float h, float out[4])
{
    u32 W = 0, H = 0; rsx_live_draw_window_size(&W, &H); if (!W || !H) return false;
    const float k = std::min(H / 720.0f, W / 1280.0f), ox = (W - 1280 * k) / 2, oy = (H - 720 * k) / 2;
    out[0] = (ox + x * k) / W; out[1] = (oy + y * k) / H; out[2] = (ox + (x + w) * k) / W; out[3] = (oy + (y + h) * k) / H; return true;
}
void tm_page_backdrop(Pen& p, float left, float middle, float right) { p.shade(left, middle, right); }
void tm_page_head(Pen& p, const Names& nm, const std::wstring& title, const std::vector<std::wstring>& tabs, int on, float size, float gap)
{
    p.stroke(74, 450, 59, 42, C_RED, 1, 7); p.text(title, 93, 56, 31, C_INK, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false);
    for (;;) { float all = 0; for (const std::wstring& s : tabs) all += p.width(s, size, DWRITE_FONT_WEIGHT_BOLD) + gap; if (all < 1030 || size < 15) break; size -= 0.5f; gap = std::max(18.0f, gap - 1); }      /* many pages: closer together and smaller, so that all of them stand there */
    float x = 168; p.key(124, 132, nm.l, C_LIT, false);
    for (size_t i = 0; i < tabs.size(); i++) {
        const float w = p.width(tabs[i], size, DWRITE_FONT_WEIGHT_BOLD); const bool s = (int)i == on;
        if (s) p.stroke(x - 17, x + w + 17, 132, 34, C_TAB, 1, 31 + (uint32_t)i);
        p.text(tabs[i], x, 131, size, s ? C_LIT : C_DIM); s_spots.push_back({ TmSpot::TAB, (int)i, x - gap / 2, 112, x + w + gap / 2, 152 }); x += w + gap; }
    p.key(std::max(x - gap / 2 + 14, std::min(x - gap + 44, 1212.0f)), 132, nm.r, C_LIT, false);      /* as far from the last page as the other one is from the first: its stroke does not touch the sign */
}
const std::vector<TmSpot>& tm_page_spots(void) { return s_spots; }
void tm_page_spot(TmSpot::Kind kind, int index, float x0, float y0, float x1, float y1) { s_spots.push_back({ kind, index, x0, y0, x1, y1 }); }
void tm_page_go(int tab, int row)
{
    Lock lk(s_mx); if (!s_open || s_over) return;
    if (tab >= 0 && tab < (int)s_tabs.size()) turn_to(tab);
    if (row >= 0 && row < (int)s_tabs[s_tab].rows.size()) s_row[s_tab] = row;
    draw();
}
void tm_page_press(uint16_t b)
{
    Lock lk(s_mx);
    if (s_top) s_top->pad(b, b);
    else if (s_dlg.up) s_dlg.mouse |= b & (B_X | B_O);
    else if (s_osk.up == 1) { if (b & (B_X | B_O)) osk_end((b & B_O) != 0); }
    else if (s_open) { if (s_over) s_over->pad(b, b); else page_press(b); }
}
void tm_page_hints(Pen& p, const std::vector<std::pair<Pen::Hint, uint16_t>>& l, float x, float y)
{
    for (auto& i : l) { const float e = p.hints({ i.first }, x, y); if (i.second) s_spots.push_back({ TmSpot::PRESS, i.second, x - 6, y - 16, e + 6, y + 16 }); x = e + 40; }
}
void tm_page_point(float x, float y, bool click)
{
    Lock lk(s_mx); const std::vector<TmSpot> l = s_spots; const TmSpot* at = nullptr;      /* a copy: what is done here draws the page anew */
    for (const TmSpot& s : l) if (x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) at = &s;      /* the last one lies on top */
    if (at && click && at->kind == TmSpot::PRESS) { tm_page_press((uint16_t)at->index); return; }
    if (s_top) { s_top->point(x, y, click); return; }
    if (s_dlg.up) {
        if (!at || at->kind != TmSpot::BUTTON) return;
        const bool yes = at->index == 0; if (s_dlg.yes != yes && s_dlg.buttons == 2) { s_dlg.yes = yes; draw(); }
        if (click) s_dlg.mouse |= B_X;
        return; }
    if (!s_open || s_osk.up == 1) return;
    if (s_over) { s_over->point(x, y, click); return; }
    if (!at || at->kind == TmSpot::PRESS || at->kind == TmSpot::BUTTON) return;
    if (at->kind == TmSpot::TAB) { if (click) { turn_to(at->index); draw(); } return; }
    if (at->index != s_row[s_tab]) { s_row[s_tab] = at->index; draw(); }
    if (click && at->kind != TmSpot::ROW) page_press(at->kind == TmSpot::LEFT ? B_LEFT : at->kind == TmSpot::RIGHT ? B_RIGHT : B_X);
}
