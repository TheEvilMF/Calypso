// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * PC SETTINGS, KEYBOARD & MOUSE, CHANGE KEYS: which key or mouse button does what while driving, flying and in menus. Choose an action, press its new
 * key; if another action has that key, the two change places. Kept are the key lines of input.cfg, written the way the launcher's Controls page writes
 * them (InputConfig.cs), so both always show the same; the game takes them over at once. The two rows about the controller's feel are here too.
 *
 * CONTROLLER, CHANGE BUTTONS: the same for the controller while driving (menus keep the usual buttons). It knows the control layout chosen in the game and
 * writes what a button is to do (pad.LB=DASH, pad.X=FIRE), which means the same in all three; the launcher writes the PS3's buttons for the title's own
 * jobs, and those mean the first layout (cellPad_pad_classic, tm_prompts_tick).
 *
 * SPECTATOR, on both: what somebody does who only watches a match (tm_watch_keys.cpp). Lines of their own, watch.E=NEXT and watchpad.RB=NEXT: nobody drives and watches at once, so these keys may be driving keys too.
 */
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_page.h"
#include "tm_pc_options.h"
#include "tm_voice.h"
#include "../../ps3recomp/libs/input/cellPad.h"

uint32_t tm_mouse_act(int a, int layout);      /* tm_mouse.cpp: the buttons (and the sticks' ways, from bit 16 on) of a job in a control layout */

namespace {

/* ---- the map ---------------------------------------------------------------------------------------------------------- */

struct Line { char when; std::string key, to; };      /* drive.W=GAS: when = the first letter: d driving, f flying, m in menus, w watching, k (key.) always, but for one who watches */
using Map = std::vector<Line>;
constexpr size_t MOST = 128;                          /* cellPad.c reads no more of them */

Map in_use()
{
    Map m; char b[96];
    for (int i = 0; cellPad_key_line(i, b, sizeof b); i++) { const char *dot = strchr(b, '.'), *is = strchr(b, '='); if (dot && is) m.push_back({ b[0], std::string(dot + 1, is), is + 1 }); }
    for (int i = 0; cellPad_watch_line(i, b, sizeof b); i++) { const char *dot = strchr(b, '.'), *is = strchr(b, '='); if (dot && is) m.push_back({ 'w', std::string(dot + 1, is), is + 1 }); }
    return m;
}
bool counts(const Line& l, char when) { return l.when == when || (l.when == 'k' && when != 'f' && when != 'w'); }      /* in the air every driving key works that has no job of its own there */
/* Esc always means pause or back. In menus Enter and the arrows stay as well, so that no map can lock anybody in (cellPad.c, pad_cfg_fixed_keys). */
bool fixed_key(char when, const std::string& key) { return key == "ESC" || (when == 'm' && (key == "ENTER" || key == "UP" || key == "DOWN" || key == "LEFT" || key == "RIGHT")); }

/* No key for one who watches: the wheel (it moves the camera) and what he talks with, which works then too. */
bool no_watch_key(const Map& m, const std::string& key) { return !key.compare(0, 5, "WHEEL") || std::any_of(m.begin(), m.end(), [&](const Line& l) { return l.key == key && l.to == "TALK" && counts(l, 'd'); }); }

enum Became { SAME, GIVEN, SWAPPED, LOST /* the other action has no key now */, STAYS, FULL };
struct Change { Became what; std::string other, has; };      /* the action that had the key, the key it has now */
/* key does `to` from now on, instead of the keys that did it. */
Change give(Map& m, char when, const std::string& to, const std::string& key)
{
    std::string other; std::vector<std::string> old; bool has = false;
    for (const Line& l : m) if (counts(l, when)) {
        if (l.key == key) { if (l.to == to) has = true; else if (other.empty()) other = l.to; }
        else if (l.to == to && !fixed_key(when, l.key)) old.push_back(l.key); }
    if (fixed_key(when, key) || (when == 'w' && no_watch_key(m, key))) return { has ? SAME : STAYS };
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
    if (std::count_if(n.begin(), n.end(), [](const Line& l) { return l.when != 'w'; }) > (ptrdiff_t)MOST) return { FULL };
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
        const bool key = !k.compare(0, 4, "key.") || !k.compare(0, 6, "drive.") || !k.compare(0, 4, "fly.") || !k.compare(0, 5, "menu.") || !k.compare(0, 6, "watch.");
        if (key || t == head) { if (at == std::string::npos) at = l.size(); } else l.push_back(s); }
    if (at == std::string::npos) { while (!l.empty() && l.back().find_first_not_of(" \t") == std::string::npos) l.pop_back(); if (!l.empty() && !m.empty()) l.push_back(""); at = l.size(); }
    std::vector<std::string> mine; if (!m.empty()) mine.push_back(head);
    for (const Line& x : m) mine.push_back((x.when == 'd' ? "drive." : x.when == 'f' ? "fly." : x.when == 'm' ? "menu." : x.when == 'w' ? "watch." : "key.") + x.key + "=" + x.to);
    l.insert(l.begin() + (ptrdiff_t)at, mine.begin(), mine.end());
    std::string o; for (const std::string& s : l) o += s + nl; return o;
}

/* ---- the words -------------------------------------------------------------------------------------------------------- */

struct Act { const wchar_t* name; const char* to; const wchar_t* tip = nullptr; };      /* tip: the help line when it is chosen */
struct Part { const wchar_t* name; char when; std::vector<Act> acts; const wchar_t* help; };
/* What takes two buttons on the console or a flick of the controller, on one: the same words on both pages. */
const wchar_t k_dash[] = L"TURBO DASH: the quick burst forward, on one button. It costs turbo, as always.", k_rear[] = L"REAR VIEW: hold it to look behind you.", k_back[] = L"REVERSE TURBO: hold it to go backwards at full speed.",
    k_lights[] = L"HEADLIGHTS: on and off. They also show a Juggernaut on your team that you want in.", k_doors[] = L"TRUCK DOORS: opens and closes the back of the Juggernaut for your team.", k_map[] = L"BIG MAP: the map in the middle of the screen, and away again.",
    k_drop[] = L"LET GO: drops what your special has caught, and lets a teammate out.", k_story[] = L"An upgrade of the story: it works once you have unlocked it.", k_talk[] = L"TALK: hold it to talk in the online rooms. A short press still does the button\u2019s other job.", k_air[] = L"TURBO IN THE AIR: for Talon, and Sweet Tooth\u2019s robot when it flies.";
const wchar_t k_free[] = L"FREE CAMERA: fly where you want. The same again: back to the player.", k_director[] = L"DIRECTOR: the camera goes where the action is, by itself.", k_clean[] = L"HIDE EVERYTHING: only the picture. The same again: all as it was.", k_near[] = L"With the free camera up or down; behind a car closer to it or farther away.", k_fast[] = L"FLY FAST: hold it while the free camera flies.",
    k_look[] = L"The free camera flies with it.", k_wmap[] = L"MAP: large, small in the corner, away.", k_kinds[] = L"CAMERA: chase, close, wide, orbit.";
const Part k_part[5] = {
    { L"DRIVING", 'd', { { L"GAS", "GAS" }, { L"REVERSE", "REVERSE" }, { L"BRAKE", "BRAKE" }, { L"TURN LEFT", "LS_LEFT" }, { L"TURN RIGHT", "LS_RIGHT" }, { L"TIGHT TURN", "TURN" }, { L"TURBO", "TURBO" }, { L"REVERSE TURBO", "REVTURBO", k_back },
        { L"TURBO DASH", "DASH", k_dash }, { L"JUMP", "JUMP" }, { L"DETONATE, WHEELIE", "DETONATE" },
        { L"REAR VIEW", "REARVIEW", k_rear }, { L"CAMERA", "SELECT" }, { L"HEADLIGHTS", "LIGHTS", k_lights }, { L"TRUCK DOORS", "DOORS", k_doors }, { L"BIG MAP", "MAP", k_map }, { L"TALK TO THE OTHERS", "TALK" }, { L"PAUSE", "START" } },
      L"Choose what you want to change, then press the new key or mouse button for it. The keys mean the same in all three control layouts." },
    { L"WEAPONS", 'd', { { L"FIRE MAIN WEAPON", "FIRE" }, { L"FIRE SIDEARM", "SIDEARM" }, { L"PREVIOUS WEAPON", "PREV" }, { L"NEXT WEAPON", "NEXT" }, { L"STD./ALT. SPECIAL", "SPECIAL" }, { L"CHANGE TARGET", "TARGET" },
        { L"FREEZE", "UP" }, { L"SHIELD", "RIGHT" }, { L"REAR FIRE", "DOWN" }, { L"DROP MINE", "LEFT" }, { L"LET GO OF AN ENEMY", "DROP", k_drop },
        { L"REAR FREEZE", "REARFREEZE", k_story }, { L"SUPER MINE", "SUPERMINE", k_story }, { L"ABSORB SHIELD", "ABSORB", k_story }, { L"LOOK UP", "RS_UP" }, { L"LOOK DOWN", "RS_DOWN" }, { L"LOOK LEFT", "RS_LEFT" }, { L"LOOK RIGHT", "RS_RIGHT" } },
      L"Choose what you want to change, then press the new key or mouse button for it. The keys mean the same in all three control layouts." },
    { L"FLYING", 'f', { { L"FORWARD", "LS_UP" }, { L"BACK", "LS_DOWN" }, { L"LEFT", "LS_LEFT" }, { L"RIGHT", "LS_RIGHT" }, { L"UP", "FLYUP" }, { L"DOWN", "FLYDOWN" }, { L"TURN LEFT", "RS_LEFT" }, { L"TURN RIGHT", "RS_RIGHT" }, { L"TURBO", "L3" } },
      L"Talon, and Sweet Tooth\u2019s robot in the air. The mouse turns and goes up and down; the weapons keep their driving keys." },
    { L"MENUS", 'm', { { L"UP", "UP" }, { L"DOWN", "DOWN" }, { L"LEFT", "LEFT" }, { L"RIGHT", "RIGHT" }, { L"SELECT", "CROSS" }, { L"BACK", "CIRCLE" }, { L"SQUARE", "SQUARE" }, { L"TRIANGLE", "TRIANGLE" }, { L"L1", "L1" }, { L"R1", "R1" }, { L"L2", "L2" },
        { L"R2", "R2" }, { L"START", "START" }, { L"SELECT BUTTON", "SELECT" }, { L"TALK", "TALK" } },
      L"The same keys do other things in menus. ENTER, ESC and the arrows always work there, whatever you choose here." },
    { L"SPECTATOR", 'w', { { L"NEXT PLAYER", "NEXT" }, { L"PREVIOUS PLAYER", "PREV" }, { L"CAMERA", "CAMERA", k_kinds }, { L"FREE CAMERA", "FREE", k_free }, { L"DIRECTOR", "DIRECTOR", k_director }, { L"MAP", "MAP", k_wmap }, { L"LEADERBOARD", "BOARD" }, { L"NAMES", "NAMES" }, { L"KILL FEED", "KILLS" },
        { L"DRIVER\u2019S PLATE", "PLATE" }, { L"HIDE EVERYTHING", "CLEAN", k_clean }, { L"SHOW THE KEYS", "KEYS" }, { L"FLY FORWARD", "FORWARD", k_look }, { L"FLY BACK", "BACK", k_look }, { L"FLY LEFT", "LEFT", k_look }, { L"FLY RIGHT", "RIGHT", k_look }, { L"UP, CLOSER", "UP", k_near }, { L"DOWN, FARTHER", "DOWN", k_near },
        { L"FLY FAST", "FAST", k_fast }, { L"FLY SLOWLY", "SLOW", L"FLY SLOWLY: hold it while the free camera flies." } },
      L"When you only watch a match. These keys may be driving keys too. The mouse looks around, the wheel goes closer and farther, ESC opens the menu." } };
std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
std::wstring key_word(const std::string& k)
{
    if (const size_t star = k.find('*'); star != std::string::npos) return key_word(k.substr(0, star)) + L" TWICE"; if (const size_t plus = k.find('+'); plus != std::string::npos) return key_word(k.substr(0, plus)) + L" + " + key_word(k.substr(plus + 1));      /* set in Calypso */
    static const struct { const char* k; const wchar_t* w; } t[] = { { "MOUSE1", L"LEFT MOUSE" }, { "MOUSE2", L"RIGHT MOUSE" }, { "MOUSE3", L"MIDDLE MOUSE" }, { "MOUSE4", L"MOUSE 4" }, { "MOUSE5", L"MOUSE 5" }, { "WHEELUP", L"WHEEL UP" }, { "WHEELDOWN", L"WHEEL DOWN" },
        { "UP", L"\u2191" }, { "DOWN", L"\u2193" }, { "LEFT", L"\u2190" }, { "RIGHT", L"\u2192" }, { "CAPSLOCK", L"CAPS LOCK" }, { "PAGEUP", L"PAGE UP" }, { "PAGEDOWN", L"PAGE DOWN" }, { "COMMA", L"," }, { "PERIOD", L"." }, { "MINUS", L"-" }, { "PLUS", L"+" } };
    for (const auto& x : t) if (k == x.k) return x.w;
    static const struct { const char* k; UINT vk; wchar_t us; } sign[] = { { "SEMICOLON", VK_OEM_1, L';' }, { "SLASH", VK_OEM_2, L'/' }, { "GRAVE", VK_OEM_3, L'`' }, { "LBRACKET", VK_OEM_4, L'[' }, { "BACKSLASH", VK_OEM_5, L'\\' }, { "RBRACKET", VK_OEM_6, L']' }, { "QUOTE", VK_OEM_7, L'\'' }, { "LESS", VK_OEM_102, L'<' } };
    for (const auto& x : sign) if (k == x.k) { const wchar_t c = (wchar_t)(MapVirtualKeyW(x.vk, MAPVK_VK_TO_CHAR) & 0xFFFF); return std::wstring(1, c > L' ' ? (wchar_t)towupper(c) : x.us); }      /* what stands on it on his keyboard */
    static const struct { const char* k; const wchar_t* w; } num[] = { { "NUMPLUS", L"NUM +" }, { "NUMMINUS", L"NUM -" }, { "NUMPERIOD", L"NUM ." }, { "NUMSTAR", L"NUM *" }, { "NUMSLASH", L"NUM /" } }; for (const auto& x : num) if (k == x.k) return x.w;
    return k.size() == 4 && !k.compare(0, 3, "NUM") ? L"NUM " + wide(k.substr(3)) : wide(k);
}
std::wstring act_word(char when, const std::string& to) { for (const Part& p : k_part) if (p.when == when) for (const Act& a : p.acts) if (to == a.to) return a.name; return wide(to); }

/* ---- the page ----------------------------------------------------------------------------------------------------------- */

constexpr int COLUMN = 11; constexpr float LABEL[2] = { 336, 816 }, TOP = 190, STEP = 35.5f;      /* rows in the first column; where the names end; the first line, from one to the next */
constexpr ULONGLONG WAIT = 5000;
float place_y(int i) { return TOP + STEP * (float)(i % COLUMN); }
float plate_half(Pen& p, const std::wstring& s) { return s.size() > 1 ? std::max(12.0f, p.width(s, 16, DWRITE_FONT_WEIGHT_BOLD) / 2 + 7) : 12.0f; }
float plate(Pen& p, float x, float y, const std::wstring& s, float a = 1)      /* a key from x on; gives back where it ends */
{
    const float hw = plate_half(p, s); const D2D1_ROUNDED_RECT q = D2D1::RoundedRect(D2D1::RectF(x, y - 11, x + 2 * hw, y + 11), 4, 4);
    p.col(0x000000, 0.55f * a); p.rt->FillRoundedRectangle(q, p.br); p.col(C_LIT, 0.9f * a); p.rt->DrawRoundedRectangle(q, p.br, 1.6f);
    p.text(s, x + hw, y - 0.5f, 16, C_LIT, a, 1, DWRITE_FONT_WEIGHT_BOLD, false); return x + 2 * hw;
}
int row_at(float x, float y, int n) { for (int i = 0; i < n; i++) { const float e = LABEL[i / COLUMN]; if (x >= e - 236 && x < e + 212 && std::fabs(y - place_y(i)) <= STEP / 2) return i; } return -1; }      /* the row under the mouse */

struct KeysPage : TmOver {
    Map map; int part = 0, row[5] = {};
    enum { LOOK, ASK /* for a key */, LET_GO /* it is still down: not a press for the page */ } now = LOOK;
    ULONGLONG until = 0, armed = 0, clicked = 0; int second = 0, down = 0;      /* clicked: with the mouse, until when a second click is none of the answers */
    std::wstring said;                       /* what has just happened, in the place of the help line */

    void open() { map = in_use(); part = 0; memset(row, 0, sizeof row); now = LOOK; said.clear(); armed = clicked = 0; tm_page_over(this); }
    void closed() override { look(); }
    const Part& at() const { return k_part[part]; }
    const Act& act() const { return at().acts[(size_t)row[part]]; }
    bool has_key() const { const char w = at().when; return std::any_of(map.begin(), map.end(), [&](const Line& l) { return counts(l, w) && l.to == act().to && !fixed_key(w, l.key); }); }      /* one it can give away (give) */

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
        p.sentence(!said.empty() ? said : now == ASK ? L"Press the key or the mouse button you want for " + std::wstring(act().name) + (has_key() ? L". If another action has it, the two change places." : L". If another action has it, that one loses it.") :
            act().tip ? std::wstring(act().tip) : cellPad_port_kind(0) ? L"What you used last plays: the controller, or the keyboard and the mouse. " + std::wstring(at().help) : at().help, 519, 614, 19, C_HELP, 960);
        if (now == ASK) tm_page_hints(p, { { { L"ESC", L"LEAVE IT AS IT IS", C_LIT }, 0 } });      /* every other key and button is an answer */
        else tm_page_hints(p, { { { L"\u2195", L"PREV/NEXT", C_LIT }, 0 }, { { n.accept, L"CHANGE", C_LIT }, B_X }, { { n.l + L" " + n.r, L"PAGES", C_LIT }, B_R1 }, { { n.def, L"DEFAULTS", n.cd }, B_TRI }, { { n.back, L"BACK", n.cb }, B_O } });
    }

    void ask() { said.clear(); armed = clicked = 0; now = ASK; until = GetTickCount64() + WAIT; second = (int)(WAIT / 1000); cellPad_key_pressed(1); }
    void done(int key) { down = key; now = LET_GO; }
    void look() { now = LOOK; cellPad_key_held(0); }      /* the keys are the page's and the game's again */
    void answer(int key)
    {
        const std::string k = cellPad_key_name(key); const std::wstring kw = key_word(k), aw = act().name; Map m = map; const Change c = give(m, at().when, act().to, k);
        if (c.what == STAYS) { said = (at().when != 'w' ? std::wstring(L"ENTER, ESC and the arrows always do the same in menus.") : !k.compare(0, 5, "WHEEL") ? std::wstring(L"The wheel moves the camera.") : L"You talk with " + kw + L", also while you watch.") + L" Press another key for " + aw + L"."; until = GetTickCount64() + WAIT; return; }
        const std::wstring other = act_word(at().when, c.other); done(key);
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
        if (!armed || t - armed > 3000) { armed = t; said = L"DEFAULTS once more puts all keys back: driving, flying, menus and spectator."; return; }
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
        else if (hit & B_L1) part = (part + 4) % 5;
        else if (hit & B_R1) part = (part + 1) % 5;
        else if (hit & B_UP) r = (r + n - 1) % n;
        else if (hit & B_DOWN) r = (r + 1) % n;
        else if ((hit & (B_LEFT | B_RIGHT)) && n > COLUMN) r = r >= COLUMN ? r - COLUMN : std::min(r + COLUMN, n - 1);
        tm_page_redraw();
    }
    void point(float x, float y, bool click) override
    {
        if (now != LOOK) return;
        if (click) for (const TmSpot& s : tm_page_spots()) if (s.kind == TmSpot::TAB && x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) { if (part != s.index) { part = s.index; said.clear(); armed = 0; tm_page_redraw(); } return; }
        const int i = row_at(x, y, (int)at().acts.size()); if (i < 0) return;
        if (i != row[part]) { row[part] = i; said.clear(); armed = 0; tm_page_redraw(); }
        if (click) { pad(B_X, B_X); clicked = GetTickCount64() + 500; }      /* a double click is no answer */
    }
} s_page;

/* ---- CHANGE BUTTONS ------------------------------------------------------------------------------------------------------ */

constexpr int BUTTONS = 16;      /* as cellPad_pad_line counts them */
const char* const k_btn[BUTTONS] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y" };
const char* const k_usual[BUTTONS] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "SELECT", "L3", "R3", "L1", "R1", "L2", "R2", "CROSS", "CIRCLE", "SQUARE", "TRIANGLE" };      /* what each is on the console */
using Pads = std::array<std::string, BUTTONS>;      /* what each does: a button of the console's controller, or an action */

Pads pads_in_use() { Pads w; char b[96]; for (int i = 0; i < BUTTONS && cellPad_pad_line(i, b, sizeof b); i++) if (const char* is = strchr(b, '=')) w[(size_t)i] = is + 1; return w; }
/* What is no button pressed once: a stick's direction, a double press, two together ("LS_DOWN", "B*2", "LB+B"). They are set in Calypso, on the page CONTROLS; here they are shown, and a job leaves them for a button. */
using More = std::vector<std::pair<std::string, std::string>>; More s_more, s_watch_more;
More more_in_use(int (*line)(int, char*, u32)) { More w; char b[96]; for (int i = BUTTONS; line(i, b, sizeof b); i++) if (const char* is = strchr(b, '=')) w.push_back({ std::string((const char*)b, is), is + 1 }); return w; }
bool taken(const char* stick) { return std::any_of(s_more.begin(), s_more.end(), [&](const auto& m) { return m.first == stick; }); }
bool by_more(const More& w, const std::string& to) { return std::any_of(w.begin(), w.end(), [&](const auto& m) { return m.second == to; }); }
/* input.cfg with this line, "NONE": without it */
std::string with_more(const std::string& text, const std::string& key, const std::string& to)
{
    std::string o; for (size_t i = 0; i < text.size();) { size_t e = text.find('\n', i); e = e == std::string::npos ? text.size() : e + 1; const std::string l = text.substr(i, e - i); i = e; std::string u; for (const char c : l.substr(0, l.find_first_of("=#"))) if (!isspace((unsigned char)c)) u += (char)toupper((unsigned char)c);
        std::string K = key; for (char& c : K) c = (char)toupper((unsigned char)c); if (u != K) o += l; else if (to != "NONE") o += key + "=" + to + (l.size() > 1 && l[l.size() - 2] == '\r' ? "\r\n" : "\n"); } return o;
}
const struct { int act; const char* to; } k_job[] = { { PAD_ACT_GAS, "GAS" }, { PAD_ACT_REVERSE, "REVERSE" }, { PAD_ACT_BRAKE, "BRAKE" }, { PAD_ACT_TURN, "TURN" }, { PAD_ACT_FIRE, "FIRE" }, { PAD_ACT_SIDEARM, "SIDEARM" }, { PAD_ACT_PREV, "PREV" },
    { PAD_ACT_NEXT, "NEXT" }, { PAD_ACT_SPECIAL, "SPECIAL" }, { PAD_ACT_TARGET, "TARGET" } };
/* The console's button (its bit) that this word is in control layout l (0 classic, 1 the gas on the right stick, 2 race); 0 = none, or more than one. */
uint32_t bit_of(int l, const std::string& w)
{
    static const char* const bit[16] = { "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT", "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE" };
    for (int b = 0; b < 16; b++) if (w == bit[b]) return 1u << b; for (const auto& x : k_job) if (w == x.to) return tm_mouse_act(x.act, l) & 0xFFFFu; return 0;
}
/* The job of one of the console's buttons in that layout, as the action's word; "" = none that the page has. */
std::string job(int l, const std::string& w) { const uint32_t b = bit_of(l, w); if (b) for (const auto& x : k_job) if (w != x.to && (tm_mouse_act(x.act, l) & 0xFFFFu) == b) return x.to; return std::string(); }
bool is_job(int l, const std::string& w, const char* to) { return w == to || (!w.empty() && job(l, w) == to); }
bool does(int l, const std::string& w, const char* to) { return is_job(l, w, to) || (!strcmp(to, "L3") && w == "TURBO"); }      /* in the air the button for the turbo is the turbo too */
/* The buttons with this job. The rear view is on L3 until a button has it (rear_view in input.cfg); where the gas is on the right stick, L3 is the tight turn. */
std::vector<int> with_job(int l, const Pads& m, const char* to, bool rear)
{
    std::vector<int> v; if (!strcmp(to, "TALK")) { const char* const t = cellPad_talk_button(); for (int i = 0; i < BUTTONS; i++) if (!strcmp(k_btn[i], t)) v.push_back(i); return v; }      /* a setting of its own (talk_button): the button keeps its job */
    for (int i = 0; i < BUTTONS; i++) if (does(l, m[(size_t)i], to)) v.push_back(i);
    if (v.empty() && rear && l != 1 && !strcmp(to, "REARVIEW")) for (int i = 0; i < BUTTONS; i++) if (m[(size_t)i] == "L3") v.push_back(i);
    return v;
}
int s_holds = 1;      /* the controller that played last, whatever symbols are shown (PAD_KIND_*): one from Xbox has no motion sensor */
/* What does a job without a button of its own: a stick, or two buttons together; "" and no buttons = nothing. */
struct Way { std::vector<int> b; std::wstring words; bool none() const { return b.empty() && words.empty(); } };
Way way(int l, const Pads& m, const std::string& to, bool rear)
{
    const auto one = [&](const char* t) { const std::vector<int> v = with_job(l, m, t, rear); return v.empty() ? -1 : v[0]; }; const auto pad = [&](uint32_t bit) { for (int i = 0; i < BUTTONS; i++) if (bit_of(l, m[(size_t)i]) == bit) return i; return -1; };
    const auto both = [](int x, int y) { return x < 0 || y < 0 ? Way{} : Way{ { x, y }, L"" }; };
    if (to == "GAS") return { {}, l == 1 && !taken("RS_UP") ? L"RIGHT STICK \u2191" : L"" }; if (to == "REVERSE") return { {}, l != 2 && !taken("RS_DOWN") ? L"RIGHT STICK \u2193" : L"" };
    if (to == "DASH" && s_holds == 1 && std::any_of(s_more.begin(), s_more.end(), [](const auto& m) { return m.first.find("LS_UP") != std::string::npos; })) return {};
    if (to == "DASH") return { {}, s_holds == 1 ? L"LEFT STICK \u2191 TWICE" : L"FLICK THE CONTROLLER" };
    if (to == "TURBO") { const int g = l == 1 ? pad(CELL_PAD_CTRL_R3) : one("GAS"); return g < 0 ? Way{} : Way{ { g }, l == 1 ? L"+ STICK \u2191" : L"TWICE" }; }
    if (to == "JUMP") return both(pad(CELL_PAD_CTRL_L1), pad(CELL_PAD_CTRL_R1)); if (to == "DETONATE") return both(pad(CELL_PAD_CTRL_L3), pad(CELL_PAD_CTRL_R3));
    if (to == "DROP") return both(one("SPECIAL"), one("DOWN")); if (to == "LIGHTS") return both(one("SPECIAL"), one("PREV")); if (to == "DOORS") return both(one("SPECIAL"), one("NEXT"));
    if (to == "LS_LEFT" || to == "LS_RIGHT") return { {}, taken(to.c_str()) ? L"" : L"LEFT STICK" }; if (to == "FLYUP" || to == "FLYDOWN") return { {}, to == "FLYUP" ? L"RIGHT STICK \u2191" : L"RIGHT STICK \u2193" };
    if (!to.compare(0, 3, "RS_") && l != 1 && !taken(to.c_str())) return { {}, L"RIGHT STICK" };
    return {};
}
/* One who watches: 15 buttons, 15 jobs, each has exactly one (START is the menu); a change is always a swap. */
Pads watch_pads_in_use() { Pads w; char b[96]; for (int i = 0; i < BUTTONS && cellPad_watch_pad_line(i, b, sizeof b); i++) if (const char* is = strchr(b, '=')) w[(size_t)i] = is + 1; return w; }
int watch_button(const Pads& m, const std::string& to) { for (int i = 0; i < BUTTONS; i++) if (m[(size_t)i] == to) return i; return -1; }
Became watch_press(Pads& m, const std::string& to, int b, int* other)
{
    *other = -1; if (m[(size_t)b] == to) return SAME; if (b == 4) return STAYS; const std::string before = m[(size_t)b];
    for (int i = 0; i < BUTTONS; i++) if (m[(size_t)i] == to) { m[(size_t)i] = before; if (*other < 0) *other = i; } m[(size_t)b] = to; return *other < 0 ? GIVEN : SWAPPED;
}
bool watch_holds(const std::string& w) { return w == "FAST" || w == "UP" || w == "DOWN"; }      /* no use on the button that talks when it is held */
bool reached(int l, const Pads& m, const char* to, bool rear) { return !with_job(l, m, to, rear).empty() || by_more(s_more, to) || !way(l, m, to, rear).none(); }
const Part k_pads[3] = {
    { L"DRIVING", 'd', { { L"GAS", "GAS" }, { L"REVERSE", "REVERSE" }, { L"BRAKE", "BRAKE" }, { L"TIGHT TURN", "TURN" }, { L"TURBO", "TURBO" }, { L"REVERSE TURBO", "REVTURBO", k_back }, { L"TURBO DASH", "DASH", k_dash }, { L"JUMP", "JUMP" }, { L"DETONATE, WHEELIE", "DETONATE" },
        { L"REAR VIEW", "REARVIEW", k_rear }, { L"CAMERA", "SELECT" }, { L"HEADLIGHTS", "LIGHTS", k_lights }, { L"TRUCK DOORS", "DOORS", k_doors }, { L"BIG MAP", "MAP", k_map }, { L"TURBO IN THE AIR", "L3", k_air }, { L"PAUSE", "START" }, { L"TALK TO THE OTHERS", "TALK", k_talk } }, nullptr },
    { L"WEAPONS", 'd', { { L"FIRE MAIN WEAPON", "FIRE" }, { L"FIRE SIDEARM", "SIDEARM" }, { L"PREVIOUS WEAPON", "PREV" }, { L"NEXT WEAPON", "NEXT" }, { L"STD./ALT. SPECIAL", "SPECIAL" }, { L"CHANGE TARGET", "TARGET" },
        { L"FREEZE", "UP" }, { L"SHIELD", "RIGHT" }, { L"REAR FIRE", "DOWN" }, { L"DROP MINE", "LEFT" }, { L"LET GO OF AN ENEMY", "DROP", k_drop },
        { L"REAR FREEZE", "REARFREEZE", k_story }, { L"SUPER MINE", "SUPERMINE", k_story }, { L"ABSORB SHIELD", "ABSORB", k_story } }, nullptr },
    { L"STICKS", 'd', { { L"TURN LEFT", "LS_LEFT" }, { L"TURN RIGHT", "LS_RIGHT" }, { L"LOOK UP", "RS_UP" }, { L"LOOK DOWN", "RS_DOWN" }, { L"LOOK LEFT", "RS_LEFT" }, { L"LOOK RIGHT", "RS_RIGHT" }, { L"FLY UP", "FLYUP" }, { L"FLY DOWN", "FLYDOWN" } }, nullptr } };
const Part k_watch = { L"SPECTATOR", 'w', { { L"NEXT PLAYER", "NEXT" }, { L"PREVIOUS PLAYER", "PREV" }, { L"CAMERA", "CAMERA", k_kinds }, { L"FREE CAMERA", "FREE", k_free }, { L"DIRECTOR", "DIRECTOR", k_director }, { L"MAP", "MAP", k_wmap }, { L"LEADERBOARD", "BOARD" }, { L"NAMES", "NAMES" }, { L"KILL FEED", "KILLS" },
        { L"DRIVER\u2019S PLATE", "PLATE" }, { L"HIDE EVERYTHING", "CLEAN", k_clean }, { L"SHOW THE BUTTONS", "KEYS" }, { L"UP, CLOSER", "UP", k_near }, { L"DOWN, FARTHER", "DOWN", k_near }, { L"FLY FAST", "FAST", k_fast } },
      L"When you only watch a match, in all three controls. The left stick flies the free camera, the right stick looks around, START opens the menu." };
std::wstring job_word(const std::string& to) { for (const Part& p : k_pads) for (const Act& a : p.acts) if (to == a.to) return a.name; return wide(to); }

struct Pressed { Became what; std::vector<std::string> lost; int other = -1; std::string has; };      /* the jobs that have no button now; a swap: the other button and what it does */
/* Button b does `to` from now on, instead of the button that did it; that one takes b's old job. */
Pressed press(int l, Pads& m, const char* to, int b, bool rear)
{
    const std::vector<int> had = with_job(l, m, to, rear); if (std::find(had.begin(), had.end(), b) != had.end()) return { SAME, {} };
    Pads n = m; const std::string before = m[(size_t)b], j = job(l, before); bool swapped = false;
    const auto put = [&](int i, const std::string& w) { n[(size_t)i] = is_job(l, k_usual[i], w.c_str()) ? k_usual[i] : w; };
    const std::string handed = !j.empty() ? j : before.empty() || before == "CROSS" || before == "SQUARE" ? "NONE" : before;      /* these two have no job where the gas is on the right stick */
    for (const int i : had) if (is_job(l, m[(size_t)i], to)) { put(i, handed); swapped = true; }
    put(b, to); std::vector<std::string> lost;
    for (const Part& p : k_pads) for (const Act& a : p.acts) if (strcmp(a.to, to) && reached(l, m, a.to, rear) && (!reached(l, n, a.to, rear) || (!strcmp(a.to, "DASH") && !with_job(l, m, a.to, rear).empty() && with_job(l, n, a.to, rear).empty()))) lost.push_back(a.to);      /* the dash goes by the stick too, but he had given it a button */
    if (std::find(lost.begin(), lost.end(), "START") != lost.end()) return { STAYS, {} };      /* nobody drives without a way to pause */
    m = n; return { swapped ? SWAPPED : GIVEN, lost, swapped && handed != "NONE" ? had[0] : -1, handed };
}
/* Before he presses: does the button's old job go to another button, or away? The same question as in press(). */
bool changes_places(int l, const Pads& m, const char* to, bool rear) { for (const int i : with_job(l, m, to, rear)) if (is_job(l, m[(size_t)i], to)) return true; return false; }
/* input.cfg with these jobs: only the lines of the buttons that have another one than before are touched; nullptr: without any (the defaults). */
std::string with_pads(const std::string& text, const Pads& was, const Pads* m, const char* pre = "pad.")      /* or "watchpad." */
{
    std::string PRE = pre; for (char& c : PRE) c = (char)toupper((unsigned char)c); const size_t P = PRE.size();
    const std::string nl = text.find("\r\n") != std::string::npos ? "\r\n" : "\n"; std::vector<std::string> l; size_t at = std::string::npos, last = std::string::npos;
    for (size_t i = 0; i < text.size();) {
        size_t e = text.find('\n', i); if (e == std::string::npos) e = text.size(); std::string s = text.substr(i, e - i), k; i = e + 1; if (!s.empty() && s.back() == '\r') s.pop_back();
        size_t a = s.find_first_not_of(" \t"); for (; a != std::string::npos && a < s.size() && !strchr("=# \t", s[a]); a++) k += (char)toupper((unsigned char)s[a]);
        bool mine = !m && (k == "REAR_VIEW" || k == "TALK_BUTTON" || !k.compare(0, 9, "WATCHPAD.")); if (!k.compare(0, P, PRE)) { if (!m) mine = true; else for (int b = 0; b < BUTTONS; b++) if (k.substr(P) == k_btn[b] && (*m)[(size_t)b] != was[(size_t)b]) mine = true; }
        if (mine) { if (at == std::string::npos) at = l.size(); } else { l.push_back(s); if (!k.compare(0, P, PRE)) last = l.size(); } }
    if (at == std::string::npos) at = last; if (at == std::string::npos) { while (!l.empty() && l.back().find_first_not_of(" \t") == std::string::npos) l.pop_back(); at = l.size(); }
    if (m) for (int b = 0; b < BUTTONS; b++) if ((*m)[(size_t)b] != was[(size_t)b]) l.insert(l.begin() + (ptrdiff_t)at++, pre + std::string(k_btn[b]) + "=" + (*m)[(size_t)b]);
    std::string o; for (const std::string& s : l) o += s + nl; return o;
}

struct Sign { std::wstring s; uint32_t rgb; };      /* one letter or sign: round */
Sign sign_of(int kind, int b)
{
    static const wchar_t* const xb[BUTTONS] = { L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"MENU", L"VIEW", L"LS", L"RS", L"LB", L"RB", L"LT", L"RT", L"A", L"B", L"X", L"Y" };
    static const wchar_t* const ps[BUTTONS] = { L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"OPTIONS", L"SHARE", L"L3", L"R3", L"L1", L"R1", L"L2", L"R2", L"\u2715", L"\u25cb", L"\u25a1", L"\u25b3" };
    static const wchar_t* const sw[BUTTONS] = { L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"+", L"-", L"LS", L"RS", L"L", L"R", L"ZL", L"ZR", L"B", L"A", L"Y", L"X" };
    static const uint32_t xc[4] = { 0x8CC45A, 0xE4584C, 0x6FA8E8, 0xE2B53A };
    if (kind == 2 || kind == 3) return { kind == 3 && b == 5 ? L"CREATE" : ps[b], C_LIT };
    return kind == 4 ? Sign{ sw[b], C_LIT } : Sign{ xb[b], b >= 12 ? xc[b - 12] : (uint32_t)C_LIT };
}
bool is_round(int kind, int b) { return b >= 12 || (kind == 4 && (b == 4 || b == 5)); }

struct ButtonsPage : TmOver {
    Pads map, watch; int part = 0, row[4] = {}, layout = 0, kind = 1; bool rear = true;
    enum { LOOK, ASK, LET_GO } now = LOOK; ULONGLONG until = 0, armed = 0; int second = 0; std::wstring said;
    static constexpr ULONGLONG LONG_WAIT = 8000;

    void read() { map = pads_in_use(); watch = watch_pads_in_use(); layout = tm_prompts_layout(); rear = cellPad_rear_default() != 0; s_more = more_in_use(cellPad_pad_line); s_watch_more = more_in_use(cellPad_watch_pad_line); }
    void open() { read(); part = 0; memset(row, 0, sizeof row); now = LOOK; said.clear(); armed = 0; tm_page_over(this); }
    void closed() override { look(); }
    const Part& at() const { return part < 3 ? k_pads[part] : k_watch; }
    bool watches() const { return part == 3; }
    const Act& act() const { return at().acts[(size_t)row[part]]; }
    int kind_now()      /* whose signs: the controller's in use, or the one that was used last */
    {
        for (uint32_t i = 0; i < 7; i++) if (const int h = cellPad_port_kind(i)) { s_holds = h; break; }
        int k = cellPad_prompt_kind(); for (uint32_t i = 0; !k && i < 7; i++) k = cellPad_port_kind(i); if (k) kind = k; return kind;
    }

    float button(Pen& p, float x, float y, int b, float a = 1) const
    {
        const Sign s = sign_of(kind, b); if (!is_round(kind, b)) return plate(p, x, y, s.s, a);
        p.key(x + 11, y, s.s, a < 1 ? (uint32_t)C_DIM : s.rgb, true); return x + 22;
    }
    std::wstring part_word(const std::string& w) const
    {
        static const struct { const char* k; const wchar_t* w; } way[] = { { "UP", L"\u2191" }, { "DOWN", L"\u2193" }, { "LEFT", L"\u2190" }, { "RIGHT", L"\u2192" } }; for (const auto& x : way) if (w.size() > 3 && w[2] == '_' && w.substr(3) == x.k) return (w[0] == 'L' ? L"LEFT STICK " : L"RIGHT STICK ") + std::wstring(x.w);
        for (int i = 0; i < BUTTONS; i++) if (w == k_btn[i]) return i < 4 ? L"D-PAD " + std::wstring(way[i].w) : sign_of(kind, i).s; return wide(w);
    }
    std::wstring more_word(const std::string& w) const { const size_t star = w.find('*'), plus = w.find('+'); return star != std::string::npos ? part_word(w.substr(0, star)) + L" TWICE" : plus != std::string::npos ? part_word(w.substr(0, plus)) + L" + " + part_word(w.substr(plus + 1)) : part_word(w); }
    std::wstring more_words(const More& w, const char* to) const { std::wstring o; for (const auto& m : w) if (m.second == to) o += (o.empty() ? L"" : L" / ") + more_word(m.first); return o; }
    bool usual(const char* to) const { Pads u; for (size_t i = 0; i < u.size(); i++) u[i] = k_usual[i]; return strcmp(to, "L3") && reached(layout, u, to, rear); }      /* the console has a way for it */
    void draw(Pen& p, const Names& n) override
    {
        static const wchar_t* const names[3] = { L"CLASSIC TM", L"DUAL STICK", L"RACE CONTROLS" }; kind_now();
        tm_page_backdrop(p); std::vector<std::wstring> tabs; for (const Part& q : k_pads) tabs.push_back(q.name); tabs.push_back(k_watch.name);
        tm_page_head(p, n, L"CHANGE BUTTONS", tabs, part, 26, 46);
        for (int i = 0; i < (int)at().acts.size(); i++) {
            const Act& a = at().acts[(size_t)i]; const float y = place_y(i), end = LABEL[i / COLUMN]; float x = end + 30; const bool on = i == row[part];
            if (on) p.stroke(end - 236, end + 212, y, 32, C_RED, 1, 91);
            p.text(a.name, end, y - 1, 23, on ? C_LIT : C_MID, 1, 2);
            if (on && now == ASK) { p.text(L"PRESS A BUTTON   " + std::to_wstring(second), x, y - 1, 19, C_LIT); continue; }
            const std::wstring more = more_words(watches() ? s_watch_more : s_more, a.to);
            if (watches()) { const int b = watch_button(watch, a.to); if (b >= 0) x = button(p, x, y, b) + 7; if (!more.empty()) p.text(more, x, y - 1, 16, on ? C_LIT : C_MID, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false); else if (b < 0) p.text(L"NO BUTTON", x, y - 1, 16, on ? (uint32_t)C_LIT : (uint32_t)C_RED, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false); continue; }
            const std::vector<int> v = with_job(layout, map, a.to, rear); for (const int b : v) if (x < end + 180) x = button(p, x, y, b) + 7;
            if (!more.empty()) { p.text(more, x, y - 1, 16, on ? C_LIT : C_MID, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false); continue; }
            const Way w = way(layout, map, a.to, rear); const uint32_t dim = on ? C_LIT : C_MID;
            if (!v.empty() && !(layout == 1 && !strcmp(a.to, "GAS"))) continue;
            for (size_t k = 0; k < w.b.size(); k++) { if (k) { p.text(L"+", x + 1, y - 1, 16, dim, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false); x += 15; } x = button(p, x, y, w.b[k], on ? 1.0f : 0.6f) + 6; }
            if (!w.words.empty()) p.text(w.words, x, y - 1, 16, dim, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false);
            else if (w.none() && v.empty()) p.text(usual(a.to) ? L"NO BUTTON" : L"\u2013", x, y - 1, 16, usual(a.to) && !on ? (uint32_t)C_RED : dim, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false);
        }
        p.sentence(!said.empty() ? said : now == ASK ? L"Press the button you want for " + std::wstring(act().name) + (watches() ? L". The button\u2019s old job goes to the one it has now." : !strcmp(act().to, "TALK") ? L". A short press still does what is on it now." : changes_places(layout, map, act().to, rear) ? L". If another job is on it, the two change places." : L". What is on it now loses its button.") :
            act().tip ? std::wstring(act().tip) : watches() ? std::wstring(at().help) : std::wstring(L"These are the buttons of ") + names[layout] + L". Choose what you want to change, then press the new button for it. A stick, a double press or two together: in Calypso, on the page CONTROLS.", 519, 614, 19, C_HELP, 960);
        if (now == ASK) tm_page_hints(p, { { { L"ESC", L"LEAVE IT AS IT IS", C_LIT }, 0 } });
        else tm_page_hints(p, { { { L"\u2195", L"PREV/NEXT", C_LIT }, 0 }, { { n.accept, L"CHANGE", C_LIT }, B_X }, { { n.l + L" " + n.r, L"PAGES", C_LIT }, B_R1 }, { { n.def, L"DEFAULTS", n.cd }, B_TRI }, { { n.back, L"BACK", n.cb }, B_O } });
    }

    void ask() { said.clear(); armed = 0; now = ASK; until = GetTickCount64() + LONG_WAIT; second = (int)(LONG_WAIT / 1000); cellPad_pad_pressed(1); cellPad_key_pressed(1); }
    void look() { now = LOOK; cellPad_key_held(0); }
    void talk(int b)      /* hold b to talk */
    {
        const std::wstring bw = sign_words(b); now = LET_GO; if (!strcmp(cellPad_talk_button(), k_btn[b])) { said = bw + L" does that already."; return; }
        std::string t = tm_input_cfg(), o; for (size_t i = 0; i < t.size();) {      /* without pad.X=TALK, the setting's other name */
            size_t e = t.find('\n', i); e = e == std::string::npos ? t.size() : e + 1; std::string l = t.substr(i, e - i), u; i = e; for (const char c : l.substr(0, l.find('#'))) if (!isspace((unsigned char)c)) u += (char)toupper((unsigned char)c);
            if (u.compare(0, 4, "PAD.") || u.size() < 6 || u.compare(u.size() - 5, 5, "=TALK")) o += l; }
        tm_cfg_set(o, "talk_button", k_btn[b]); if (!tm_input_cfg_write(o)) { said = L"The file input.cfg cannot be written: nothing has changed."; return; }
        read(); const std::string w = map[(size_t)b], j = job(layout, w); said = L"Hold " + bw + L" to talk. A short press still does its other job" + (w == "NONE" ? std::wstring() : L": " + job_word(j.empty() ? w : j)) + L".";
        fprintf(stderr, "[pc-options] buttons: talk = %s\n", k_btn[b]); fflush(stderr);
    }
    void answer(int b)
    {
        if (watches()) { answer_watch(b); return; } if (!strcmp(act().to, "TALK")) { talk(b); return; }
        const std::wstring bw = sign_words(b), aw = act().name; const Pads was = map; Pads m = map; const Pressed c = press(layout, m, act().to, b, rear); now = LET_GO;
        if (c.what == SAME) { said = bw + L" does that already."; return; }
        if (c.what == STAYS) { said = L"PAUSE needs a button. Give PAUSE another one first."; return; }
        std::string text = with_pads(tm_input_cfg(), was, &m); const std::string handed = c.has.empty() ? "NONE" : c.has; std::wstring moved; for (const auto& q : s_more) if (q.second == act().to) { text = with_more(text, "pad." + q.first, handed); if (handed != "NONE") moved = L", and " + more_word(q.first) + L" is " + job_word(handed); }      /* it changes places with a stick or a double press just the same */
        if (!tm_input_cfg_write(text)) { said = L"The file input.cfg cannot be written: nothing has changed."; read(); return; }
        read(); std::wstring gone; for (const std::string& l : c.lost) if (moved.empty() || l != c.has) gone += (gone.empty() ? L"" : L", ") + job_word(l);
        said = bw + L" is " + aw + L" now" + (c.other >= 0 ? L", and " + sign_words(c.other) + L" is " + job_word(c.has) : moved) + L"." + (gone.empty() ? std::wstring() : L" Without a button: " + gone + L".");
        if (!strcmp(cellPad_talk_button(), k_btn[b]) && strcmp(act().to, "SELECT")) said += L" Online, holding it lets you talk: give TALK another button.";
        fprintf(stderr, "[pc-options] buttons: %s = %s\n", k_btn[b], map[(size_t)b].c_str()); fflush(stderr);
    }
    void answer_watch(int b)
    {
        const std::wstring bw = sign_words(b), aw = act().name; const Pads was = watch; Pads m = watch; int other; const Became c = watch_press(m, act().to, b, &other); now = LET_GO;
        if (c == SAME) { said = bw + L" does that already."; return; } if (c == STAYS) { said = bw + L" always opens the menu. Choose another button for " + aw + L"."; return; }
        if (!tm_input_cfg_write(with_pads(tm_input_cfg(), was, &m, "watchpad."))) { said = L"The file input.cfg cannot be written: nothing has changed."; read(); return; }
        read(); const auto word = [&](int i) { for (const Act& a : k_watch.acts) if (watch[(size_t)i] == a.to) return std::wstring(a.name); return std::wstring(); };
        said = bw + L" is " + aw + L" now" + (other >= 0 ? L", and " + sign_words(other) + L" is " + word(other) : std::wstring()) + L".";
        for (int i = 0; i < BUTTONS; i++) if (!strcmp(cellPad_talk_button(), k_btn[i]) && watch_holds(watch[(size_t)i])) said += L" Online, holding " + sign_words(i) + L" lets you talk: give TALK another button.";
        fprintf(stderr, "[pc-options] buttons, spectator: %s = %s\n", k_btn[b], watch[(size_t)b].c_str()); fflush(stderr);
    }
    std::wstring sign_words(int b) const
    {
        static const wchar_t* const arrow[4] = { L"D-PAD UP", L"D-PAD DOWN", L"D-PAD LEFT", L"D-PAD RIGHT" }; static const wchar_t* const sign[4] = { L"CROSS", L"CIRCLE", L"SQUARE", L"TRIANGLE" };
        return b < 4 ? arrow[b] : b >= 12 && (kind == 2 || kind == 3) ? sign[b - 12] : sign_of(kind, b).s;
    }
    void defaults()
    {
        const ULONGLONG t = GetTickCount64(); if (!armed || t - armed > 3000) { armed = t; said = L"DEFAULTS once more puts all buttons back, those of the spectator too."; return; }
        const std::string was = tm_input_cfg(), without = with_pads(was, map, nullptr); armed = 0;
        said = !tm_input_cfg_held() && (without == was || tm_input_cfg_write(without)) ? L"All buttons are back to the defaults." : L"The file input.cfg cannot be written: nothing has changed."; read();
        fprintf(stderr, "[pc-options] buttons: the defaults\n"); fflush(stderr);
    }
    void tick() override
    {
        if (now == LET_GO) { if (!cellPad_pad_held()) look(); return; }
        if (now == LOOK) { if (armed && GetTickCount64() - armed > 3000) { armed = 0; said.clear(); tm_page_redraw(); } const int k = kind; if (kind_now() != k) tm_page_redraw(); return; }
        const int b = cellPad_pad_pressed(0), key = cellPad_key_pressed(0); const ULONGLONG t = GetTickCount64();
        if (b == 17) { said = L"A stick, a double press or two together: set it in Calypso, on the page CONTROLS. Here, press a button for " + std::wstring(act().name) + L"."; until = t + LONG_WAIT; }
        else if (b) answer(b - 1); else if (key == VK_ESCAPE) { said.clear(); look(); }
        else if (t >= until) { said = L"No button was pressed: " + std::wstring(act().name) + L" stays as it is."; look(); }
        const int s = now == ASK ? (int)((until - t + 999) / 1000) : 0; if (b || key || s != second) { second = s; tm_page_redraw(); }
    }
    void pad(uint16_t hit, uint16_t) override
    {
        if (now != LOOK) return;      /* every button is an answer */
        const int n = (int)at().acts.size(); int& r = row[part]; if (hit & (B_O | B_START)) { tm_page_over(nullptr); return; }
        if (!(hit & B_TRI)) { said.clear(); armed = 0; }
        if (hit & B_X) ask(); else if (hit & B_TRI) defaults(); else if (hit & B_L1) part = (part + 3) % 4; else if (hit & B_R1) part = (part + 1) % 4;
        else if (hit & B_UP) r = (r + n - 1) % n; else if (hit & B_DOWN) r = (r + 1) % n; else if ((hit & (B_LEFT | B_RIGHT)) && n > COLUMN) r = r >= COLUMN ? r - COLUMN : std::min(r + COLUMN, n - 1);
        tm_page_redraw();
    }
    void point(float x, float y, bool click) override
    {
        if (now != LOOK) return;
        if (click) for (const TmSpot& s : tm_page_spots()) if (s.kind == TmSpot::TAB && x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) { if (part != s.index) { part = s.index; said.clear(); armed = 0; tm_page_redraw(); } return; }
        const int i = row_at(x, y, (int)at().acts.size()); if (i < 0) return;
        if (i != row[part]) { row[part] = i; said.clear(); armed = 0; tm_page_redraw(); }
        if (click) pad(B_X, B_X);
    }
} s_buttons;


/* ---- the rows ------------------------------------------------------------------------------------------------------------- */

const TmPageRows keys_row(TM_PAGE_KEYS, 1, [](Tab& t) {
    Row r{ false, "", L"CHANGE KEYS", { { "", L"DRIVING, FLYING, MENUS, SPECTATOR ..." } }, 0, L"Which key or mouse button does what.", true }; r.act = [] { s_page.open(); }; t.rows.push_back(std::move(r)); });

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
    s.look = in_order; t.rows.push_back(std::move(s));
    Row b{ false, "", L"CHANGE BUTTONS", { { "", L"TURBO DASH, REAR VIEW, WEAPONS ..." } }, 0, L"Which button of the controller does what while you drive, and while you watch. Menus keep the usual buttons.", true }; b.act = [] { s_buttons.open(); };
    t.rows.insert(t.rows.begin(), std::move(b)); });

}   // namespace

/* The line of keys over a watched match (tm_watch_look.h, Own): what he has set. The key that does a job, L"" = none; the button, as sign_of counts them, -1 = none. */
std::wstring tm_watch_key(const char* job) { char b[96]; for (int i = 0; cellPad_watch_line(i, b, sizeof b); i++) { const char *dot = strchr(b, '.'), *is = strchr(b, '='); if (dot && is && !strcmp(is + 1, job)) return key_word(std::string(dot + 1, is)); } return L""; }
int tm_watch_button(const char* job) { return watch_button(watch_pads_in_use(), job); }

void tm_keys_choose(int part, const char* act)
{
    const char when = "dfm"[part]; s_page.open();
    for (int p = 0; p < 4; p++) if (k_part[p].when == when) for (size_t i = 0; i < k_part[p].acts.size(); i++) if (!strcmp(k_part[p].acts[i].to, act)) { s_page.part = p; s_page.row[p] = (int)i; }
    tm_page_redraw();
}
