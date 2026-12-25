/*
 * PC SETTINGS, KEYBOARD & MOUSE, CHANGE KEYS: which key or mouse button does what while driving, flying and in menus. Choose an action, press its new
 * key; if another action has that key, the two change places. Kept are the key lines of input.cfg, written the way the launcher's Controls page writes
 * them (InputConfig.cs), so both always show the same; the game takes them over at once. The two rows about the controller's feel are here too.
 */
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_page.h"
#include "tm_voice.h"
#include "../../ps3recomp/libs/input/cellPad.h"

namespace {

/* ---- the map ---------------------------------------------------------------------------------------------------------- */

struct Line { char when; std::string key, to; };      /* drive.W=GAS: when = the first letter: d driving, f flying, m in menus, k (key.) always */
using Map = std::vector<Line>;
constexpr size_t MOST = 128;                          /* cellPad.c reads no more of them */

Map in_use()
{
    Map m; char b[96];
    for (int i = 0; cellPad_key_line(i, b, sizeof b); i++) { const char *dot = strchr(b, '.'), *is = strchr(b, '='); if (dot && is) m.push_back({ b[0], std::string(dot + 1, is), is + 1 }); }
    return m;
}
bool counts(const Line& l, char when) { return l.when == when || (l.when == 'k' && when != 'f'); }      /* in the air every driving key works that has no job of its own there */
/* Esc always means pause or back. In menus Enter and the arrows stay as well, so that no map can lock anybody in (cellPad.c, pad_cfg_fixed_keys). */
bool fixed_key(char when, const std::string& key) { return key == "ESC" || (when == 'm' && (key == "ENTER" || key == "UP" || key == "DOWN" || key == "LEFT" || key == "RIGHT")); }

enum Became { SAME, GIVEN, SWAPPED, LOST /* the other action has no key now */, STAYS, FULL };
struct Change { Became what; std::string other, has; };      /* the action that had the key, the key it has now */
/* key does `to` from now on, instead of the keys that did it. */
Change give(Map& m, char when, const std::string& to, const std::string& key)
{
    std::string other; std::vector<std::string> old; bool has = false;
    for (const Line& l : m) if (counts(l, when)) {
        if (l.key == key) { if (l.to == to) has = true; else if (other.empty()) other = l.to; }
        else if (l.to == to && !fixed_key(when, l.key)) old.push_back(l.key); }
    if (fixed_key(when, key)) return { has ? SAME : STAYS };
    if (has && old.empty() && other.empty()) return { SAME };
    Map n; bool placed = false;
    for (const Line& l : m) {
        if (!counts(l, when) || (l.key != key && (l.to != to || fixed_key(when, l.key)))) { n.push_back(l); continue; }
        if (!placed && l.to == to) { n.push_back({ when, key, to }); placed = true; }
        if (l.when == 'k') n.push_back({ when == 'd' ? 'm' : 'd', l.key, l.to });      /* a key for always: what it does in the other place stays */
    }
    if (!placed) n.push_back({ when, key, to });
    Change c{ GIVEN, other };
    if (!other.empty() && std::none_of(n.begin(), n.end(), [&](const Line& l) { return counts(l, when) && l.to == other; })) {
        if (old.empty()) c.what = LOST; else { c.what = SWAPPED; c.has = old[0]; n.push_back({ when, old[0], other }); } }
    if (n.size() > MOST) return { FULL };
    m = std::move(n); return c;
}
/* The keys of an action, the one people know best first: the wheel and Esc, then in the file's order. */
std::vector<std::string> keys_of(const Map& m, char when, const std::string& to)
{
    std::vector<std::string> v; auto add = [&](const std::string& k) { if (std::find(v.begin(), v.end(), k) == v.end()) v.push_back(k); };
    for (const Line& l : m) if (counts(l, when) && l.to == to) add(l.key);
    if (when == 'f') for (const Line& l : m) if (counts(l, 'd') && l.to == to && std::none_of(m.begin(), m.end(), [&](const Line& f) { return f.when == 'f' && f.key == l.key; })) add(l.key);
    std::stable_partition(v.begin(), v.end(), [](const std::string& k) { return k == "ESC" || !k.compare(0, 5, "WHEEL"); });
    return v;
}
/* input.cfg with the map m in the place of its own; an empty one = none, the game uses its default. */
std::string with_map(const std::string& text, const Map& m)
{
    static const char head[] = "# Keyboard and mouse (from Calypso's Controls page)";      /* the launcher's */
    const std::string nl = text.find("\r\n") != std::string::npos ? "\r\n" : "\n"; std::vector<std::string> l; size_t at = std::string::npos;
    for (size_t i = 0; i < text.size();) {
        size_t e = text.find('\n', i); if (e == std::string::npos) e = text.size();
        std::string s = text.substr(i, e - i), t; i = e + 1; if (!s.empty() && s.back() == '\r') s.pop_back();
        const size_t a = s.find_first_not_of(" \t"), z = s.find_last_not_of(" \t"); if (a != std::string::npos) t = s.substr(a, z + 1 - a);
        const std::string k = t.substr(0, t.find_first_of("=# \t"));
        const bool key = !k.compare(0, 4, "key.") || !k.compare(0, 6, "drive.") || !k.compare(0, 4, "fly.") || !k.compare(0, 5, "menu.");
        if (key || t == head) { if (at == std::string::npos) at = l.size(); } else l.push_back(s); }
    if (at == std::string::npos) { while (!l.empty() && l.back().find_first_not_of(" \t") == std::string::npos) l.pop_back(); if (!l.empty() && !m.empty()) l.push_back(""); at = l.size(); }
    std::vector<std::string> mine; if (!m.empty()) mine.push_back(head);
    for (const Line& x : m) mine.push_back((x.when == 'd' ? "drive." : x.when == 'f' ? "fly." : x.when == 'm' ? "menu." : "key.") + x.key + "=" + x.to);
    l.insert(l.begin() + (ptrdiff_t)at, mine.begin(), mine.end());
    std::string o; for (const std::string& s : l) o += s + nl; return o;
}

/* ---- the words -------------------------------------------------------------------------------------------------------- */

struct Act { const wchar_t* name; const char* to; };
struct Part { const wchar_t* name; char when; std::vector<Act> acts; const wchar_t* help; };
const Part k_part[3] = {
    { L"DRIVING", 'd', { { L"GAS", "GAS" }, { L"REVERSE", "REVERSE" }, { L"TURN LEFT", "LS_LEFT" }, { L"TURN RIGHT", "LS_RIGHT" }, { L"TIGHT TURN", "TURN" }, { L"TURBO", "TURBO" }, { L"BRAKE", "BRAKE" }, { L"JUMP", "JUMP" },
        { L"FIRE MAIN WEAPON", "FIRE" }, { L"FIRE SIDEARM", "SIDEARM" }, { L"NEXT WEAPON", "NEXT" }, { L"PREVIOUS WEAPON", "PREV" }, { L"STD./ALT. SPECIAL", "SPECIAL" }, { L"CHANGE TARGET", "TARGET" }, { L"DETONATE, WHEELIE", "DETONATE" },
        { L"FREEZE", "UP" }, { L"SHIELD", "RIGHT" }, { L"REAR FIRE", "DOWN" }, { L"DROP MINE", "LEFT" }, { L"CAMERA", "SELECT" }, { L"PAUSE", "START" }, { L"TALK TO THE OTHERS", "TALK" } },
      L"Choose what you want to change, then press the new key or mouse button for it. The keys mean the same in all three control layouts." },
    { L"FLYING", 'f', { { L"FORWARD", "LS_UP" }, { L"BACK", "LS_DOWN" }, { L"LEFT", "LS_LEFT" }, { L"RIGHT", "LS_RIGHT" }, { L"UP", "FLYUP" }, { L"DOWN", "FLYDOWN" }, { L"TURN LEFT", "RS_LEFT" }, { L"TURN RIGHT", "RS_RIGHT" }, { L"TURBO", "L3" } },
      L"Talon, and Sweet Tooth\u2019s robot in the air. The mouse turns and goes up and down; the weapons keep their driving keys." },
    { L"MENUS", 'm', { { L"UP", "UP" }, { L"DOWN", "DOWN" }, { L"LEFT", "LEFT" }, { L"RIGHT", "RIGHT" }, { L"SELECT", "CROSS" }, { L"BACK", "CIRCLE" }, { L"SQUARE", "SQUARE" }, { L"TRIANGLE", "TRIANGLE" }, { L"L1", "L1" }, { L"R1", "R1" }, { L"L2", "L2" },
        { L"R2", "R2" }, { L"START", "START" }, { L"SELECT BUTTON", "SELECT" }, { L"TALK", "TALK" } },
      L"The same keys do other things in menus. ENTER, ESC and the arrows always work there, whatever you choose here." } };
std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
std::wstring key_word(const std::string& k)
{
    static const struct { const char* k; const wchar_t* w; } t[] = { { "MOUSE1", L"LEFT MOUSE" }, { "MOUSE2", L"RIGHT MOUSE" }, { "MOUSE3", L"MIDDLE MOUSE" }, { "MOUSE4", L"MOUSE 4" }, { "MOUSE5", L"MOUSE 5" }, { "WHEELUP", L"WHEEL UP" }, { "WHEELDOWN", L"WHEEL DOWN" },
        { "UP", L"\u2191" }, { "DOWN", L"\u2193" }, { "LEFT", L"\u2190" }, { "RIGHT", L"\u2192" }, { "CAPSLOCK", L"CAPS LOCK" }, { "PAGEUP", L"PAGE UP" }, { "PAGEDOWN", L"PAGE DOWN" }, { "COMMA", L"," }, { "PERIOD", L"." }, { "MINUS", L"-" }, { "PLUS", L"+" } };
    for (const auto& x : t) if (k == x.k) return x.w;
    return k.size() == 4 && !k.compare(0, 3, "NUM") ? L"NUM " + wide(k.substr(3)) : wide(k);
}
std::wstring act_word(const Part& p, const std::string& to) { for (const Act& a : p.acts) if (to == a.to) return a.name; return wide(to); }

/* ---- the page ----------------------------------------------------------------------------------------------------------- */

constexpr int COLUMN = 11; constexpr float LABEL[2] = { 336, 816 }, TOP = 190, STEP = 35.5f;      /* rows in the first column; where the names end; the first line, from one to the next */
constexpr ULONGLONG WAIT = 5000;

struct KeysPage : TmOver {
    Map map; int part = 0, row[3] = {};
    enum { LOOK, ASK /* for a key */, LET_GO /* it is still down: not a press for the page */ } now = LOOK;
    ULONGLONG until = 0, armed = 0, clicked = 0; int second = 0, down = 0;      /* clicked: with the mouse, until when a second click is none of the answers */
    std::wstring said;                       /* what has just happened, in the place of the help line */

    void open() { map = in_use(); part = 0; memset(row, 0, sizeof row); now = LOOK; said.clear(); armed = clicked = 0; tm_page_over(this); }
    void closed() override { look(); }
    const Part& at() const { return k_part[part]; }
    const Act& act() const { return at().acts[(size_t)row[part]]; }

    static float place_y(int i) { return TOP + STEP * (float)(i % COLUMN); }
    static float plate(Pen& p, float x, float y, const std::wstring& s)      /* a key from x on; gives back where it ends */
    {
        const float hw = plate_half(p, s); const D2D1_ROUNDED_RECT q = D2D1::RoundedRect(D2D1::RectF(x, y - 11, x + 2 * hw, y + 11), 4, 4);
        p.col(0x000000, 0.55f); p.rt->FillRoundedRectangle(q, p.br); p.col(C_LIT, 0.9f); p.rt->DrawRoundedRectangle(q, p.br, 1.6f);
        p.text(s, x + hw, y - 0.5f, 16, C_LIT, 1, 1, DWRITE_FONT_WEIGHT_BOLD, false); return x + 2 * hw;
    }
    static float plate_half(Pen& p, const std::wstring& s) { return s.size() > 1 ? std::max(12.0f, p.width(s, 16, DWRITE_FONT_WEIGHT_BOLD) / 2 + 7) : 12.0f; }
    void draw(Pen& p, const Names& n) override
    {
        tm_page_backdrop(p); std::vector<std::wstring> tabs; for (const Part& q : k_part) tabs.push_back(q.name);
        tm_page_head(p, n, L"CHANGE KEYS", tabs, part, 26, 46);
        for (int i = 0; i < (int)at().acts.size(); i++) {
            const Act& a = at().acts[(size_t)i]; const float y = place_y(i), end = LABEL[i / COLUMN]; float x = end + 30; const bool on = i == row[part];
            if (on) p.stroke(end - 236, end + 212, y, 32, C_RED, 1, 91);
            p.text(a.name, end, y - 1, 23, on ? C_LIT : C_MID, 1, 2);
            if (on && now == ASK) { p.text(L"PRESS A KEY   " + std::to_wstring(second), x, y - 1, 19, C_LIT); continue; }
            std::vector<std::wstring> v; for (const std::string& k : keys_of(map, at().when, a.to)) v.push_back(key_word(k));
            if (at().when == 'f' && !strncmp(a.to, "RS_", 3) && tm_row_val("mouse_stick") != "off") v.push_back(L"MOUSE");
            if (v.empty()) p.text(L"NO KEY", x, y - 1, 16, on ? C_LIT : C_DIM, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false);
            for (const std::wstring& k : v) { if (x > end + 30 && x + 2 * plate_half(p, k) > end + 208) break; x = plate(p, x, y, k) + 7; }      /* as many as there is room for */
        }
        p.sentence(!said.empty() ? said : now == ASK ? L"Press the key or the mouse button you want for " + std::wstring(act().name) + L". If another action has it, the two change places." :
            cellPad_port_kind(0) ? L"What you used last plays: the controller, or the keyboard and the mouse. " + std::wstring(at().help) : at().help, 519, 614, 19, C_HELP, 960);
        if (now == ASK) tm_page_hints(p, { { { L"ESC", L"LEAVE IT AS IT IS", C_LIT }, 0 } });      /* every other key and button is an answer */
        else tm_page_hints(p, { { { L"\u2195", L"PREV/NEXT", C_LIT }, 0 }, { { n.accept, L"CHANGE", C_LIT }, B_X }, { { n.l + L" " + n.r, L"PAGES", C_LIT }, B_R1 }, { { n.def, L"DEFAULTS", n.cd }, B_TRI }, { { n.back, L"BACK", n.cb }, B_O } });
    }

    void ask() { said.clear(); armed = clicked = 0; now = ASK; until = GetTickCount64() + WAIT; second = (int)(WAIT / 1000); cellPad_key_pressed(1); }
    void done(int key) { down = key; now = LET_GO; }
    void look() { now = LOOK; cellPad_key_held(0); }      /* the keys are the page's and the game's again */
    void answer(int key)
    {
        const std::string k = cellPad_key_name(key); const std::wstring kw = key_word(k), aw = act().name; Map m = map; const Change c = give(m, at().when, act().to, k);
        if (c.what == STAYS) { said = L"ENTER, ESC and the arrows always do the same in menus. Press another key for " + aw + L"."; until = GetTickCount64() + WAIT; return; }
        const std::wstring other = act_word(at(), c.other); done(key);
        if (c.what == SAME) { said = kw + L" does that already."; return; }
        if (c.what == FULL) { said = L"That would be more than 128 keys: nothing has changed."; return; }
        if (!tm_input_cfg_write(with_map(tm_input_cfg(), m))) { said = L"The file input.cfg cannot be written: nothing has changed."; map = in_use(); return; }
        map = in_use();
        said = kw + L" is " + aw + L" now" + (c.what == SWAPPED ? L", and " + key_word(c.has) + L" is " + other : c.what == LOST ? L". " + other + L" has no key any more" : std::wstring()) + L".";
        fprintf(stderr, "[pc-options] keys: %c %s = %s\n", at().when, k.c_str(), act().to); fflush(stderr);
    }
    void defaults()
    {
        const ULONGLONG t = GetTickCount64();
        if (!armed || t - armed > 3000) { armed = t; said = L"DEFAULTS once more puts all keys back: driving, flying and menus."; return; }
        const std::string was = tm_input_cfg(), without = with_map(was, {}); armed = 0;
        said = !tm_input_cfg_held() && (without == was || tm_input_cfg_write(without)) ? L"All keys are back to the defaults." : L"The file input.cfg cannot be written: nothing has changed."; map = in_use();
        fprintf(stderr, "[pc-options] keys: the defaults\n"); fflush(stderr);
    }
    void tick() override
    {
        if (now == LET_GO) { if (!cellPad_key_held(down)) now = LOOK; return; }
        if (now == LOOK) { if (armed && GetTickCount64() - armed > 3000) { armed = 0; said.clear(); tm_page_redraw(); } return; }
        int key = cellPad_key_pressed(0); const ULONGLONG t = GetTickCount64(); if (key == VK_LBUTTON && t < clicked) key = 0;
        if (key == VK_ESCAPE) { said.clear(); done(key); }
        else if (key > 0) answer(key);
        else if (key < 0) { said = L"That key cannot be used. Press another one for " + std::wstring(act().name) + L"."; until = t + WAIT; }
        else if (t >= until) { said = L"No key was pressed: " + std::wstring(act().name) + L" stays as it is."; look(); }
        const int s = now == ASK ? (int)((until - t + 999) / 1000) : 0; if (key || s != second) { second = s; tm_page_redraw(); }
    }
    void pad(uint16_t hit, uint16_t) override
    {
        if (now == LET_GO) return;
        if (now == ASK) { if (hit & (B_O | B_START)) { said.clear(); look(); tm_page_redraw(); } return; }      /* from a controller: the keyboard answers now */
        const int n = (int)at().acts.size(); int& r = row[part];
        if (hit & (B_O | B_START)) { tm_page_over(nullptr); return; }
        if (!(hit & B_TRI)) { said.clear(); armed = 0; }
        if (hit & B_X) ask();
        else if (hit & B_TRI) defaults();
        else if (hit & B_L1) part = (part + 2) % 3;
        else if (hit & B_R1) part = (part + 1) % 3;
        else if (hit & B_UP) r = (r + n - 1) % n;
        else if (hit & B_DOWN) r = (r + 1) % n;
        else if ((hit & (B_LEFT | B_RIGHT)) && n > COLUMN) r = r >= COLUMN ? r - COLUMN : std::min(r + COLUMN, n - 1);
        tm_page_redraw();
    }
    void point(float x, float y, bool click) override
    {
        if (now != LOOK) return;
        if (click) for (const TmSpot& s : tm_page_spots()) if (s.kind == TmSpot::TAB && x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) { if (part != s.index) { part = s.index; said.clear(); armed = 0; tm_page_redraw(); } return; }
        for (int i = 0; i < (int)at().acts.size(); i++) {
            const float e = LABEL[i / COLUMN]; if (x < e - 236 || x >= e + 212 || std::fabs(y - place_y(i)) > STEP / 2) continue;
            if (i != row[part]) { row[part] = i; said.clear(); armed = 0; tm_page_redraw(); }
            if (click) { pad(B_X, B_X); clicked = GetTickCount64() + 500; }      /* a double click is no answer */
            return; }
    }
} s_page;

/* ---- the rows ------------------------------------------------------------------------------------------------------------- */

const TmPageRows keys_row(TM_PAGE_KEYS, 1, [](Tab& t) {
    Row r{ false, "", L"CHANGE KEYS", { { "", L"DRIVING, FLYING, MENUS ..." } }, 0, L"Which key or mouse button does what.", true }; r.act = [] { s_page.open(); }; t.rows.push_back(std::move(r)); });

/* A number that is not in the list (the launcher has finer steps) gets its words and its place in the row. */
void in_order(Row& r)
{
    auto less = [](const Choice& a, const Choice& b) { return atof(a.val.c_str()) < atof(b.val.c_str()); }; if (std::is_sorted(r.c.begin(), r.c.end(), less)) return;
    const std::string cur = r.c[(size_t)r.cur].val, def = r.c[(size_t)r.def].val; std::stable_sort(r.c.begin(), r.c.end(), less);
    for (size_t i = 0; i < r.c.size(); i++) { if (r.c[i].val == cur) r.cur = (int)i; if (r.c[i].val == def) r.def = (int)i; }
}
std::wstring trigger_words(double v) { return std::to_wstring((int)(v / 2.55 + 0.5)) + L"%"; }      /* cellPad.c counts to 255 */
const TmPageRows pad_rows(TM_PAGE_CONTROLLER, 1, [](Tab& t) {
    std::vector<Choice> press; for (int v : { 0, 10, 20, 30, 40, 50, 60, 75, 100, 125, 150, 175, 200, 225, 250 }) press.push_back({ std::to_string(v), trigger_words(v) });
    Row r{ true, "trigger_threshold", L"TRIGGER POINT", press, 3, L"How far down a trigger counts as pressed.", true };
    r.look = [](Row& q) { in_order(q); for (Choice& c : q.c) c.text = trigger_words(atof(c.val.c_str())); }; t.rows.push_back(std::move(r));
    Row s{ true, "stick_curve", L"STICK CURVE", { { "1", L"STRAIGHT" }, { "1.5", L"SMOOTH" }, { "2", L"FINE" }, { "2.5", L"FINER" } }, 0, L"STRAIGHT: the car turns as far as the stick is moved. The others are finer around the middle of the stick.", true };
    s.look = in_order; t.rows.push_back(std::move(s)); });

}   // namespace

void tm_keys_choose(int part, const char* act) { s_page.open(); s_page.part = part; for (size_t i = 0; i < k_part[part].acts.size(); i++) if (!strcmp(k_part[part].acts[i].to, act)) s_page.row[part] = (int)i; tm_page_redraw(); }
