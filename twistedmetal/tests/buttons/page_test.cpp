// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#include "tm_keys_page.cpp"
#include "tm_watch_look.h"
#include "act.inc"
uint32_t tm_mouse_act(int a, int l) { return a < 0 || a > 12 || l < 0 || l > 2 ? 0 : k_act[a][l]; }
static int g_layout = 0; static TmOver* g_over; static std::vector<TmSpot> s_spots; static const char* CFG = "t.cfg"; static std::string g_mouse = "right";
extern "C" { void ps3_at_leave(void (*)(void)) {} unsigned long long cellGcm_flip_request_count(void) { return 0; } uint8_t* vm_base; }
int tm_prompts_layout(void) { return cellPad_pad_classic() ? 0 : g_layout; }
void tm_page_over(TmOver* o) { g_over = o; } void tm_page_redraw() {} bool tm_page_covered() { return false; }
TmPageRows::TmPageRows(TmPage, int, void (*add)(Tab&)) { Tab t; add(t); } 
std::string tm_row_val(const char* k) { return !strcmp(k, "mouse_stick") ? g_mouse : ""; }
static std::string slurp() { std::string s; if (FILE* f = fopen(CFG, "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); } return s; }
static void spit(const std::string& s) { FILE* f = fopen(CFG, "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); cellPad_config_reload(); }
void tm_cfg_set(std::string& s, const std::string& k, const std::string& v) { const size_t i = s.find(k + "="); if (i == s.npos) s += k + "=" + v + "\n"; else { const size_t e = s.find('\n', i); s.replace(i, e == s.npos ? s.npos : e - i, k + "=" + v); } }
std::string tm_input_cfg(void) { return slurp(); } bool tm_input_cfg_held(void) { return false; } bool tm_input_cfg_write(const std::string& t) { spit(t); return true; }
void tm_page_backdrop(Pen& p, float a, float b, float c) { p.shade(a, b, c); }
void tm_page_head(Pen& p, const Names& nm, const std::wstring& title, const std::vector<std::wstring>& tabs, int on, float size, float gap)
{
    p.stroke(74, 450, 59, 42, C_RED, 1, 7); p.text(title, 93, 56, 31, C_INK, 1, 0, DWRITE_FONT_WEIGHT_BOLD, false);
    float x = 168; p.key(124, 132, nm.l, C_LIT, false);
    for (size_t i = 0; i < tabs.size(); i++) { const float w = p.width(tabs[i], size, DWRITE_FONT_WEIGHT_BOLD); const bool s = (int)i == on; if (s) p.stroke(x - 17, x + w + 17, 132, 34, C_TAB, 1, 31 + (uint32_t)i); p.text(tabs[i], x, 131, size, s ? C_LIT : C_DIM); x += w + gap; }
    p.key(x - gap / 2 + 14, 132, nm.r, C_LIT, false);
}
const std::vector<TmSpot>& tm_page_spots(void) { return s_spots; }
void tm_page_hints(Pen& p, const std::vector<std::pair<Pen::Hint, uint16_t>>& l, float x, float y) { for (auto& i : l) x = p.hints({ i.first }, x, y) + 40; }
bool tm_page_place(float, float, float, float, float*) { return false; }
static int drives(void) { return 1; }
/* The rule for a job on a button (tm_mouse.cpp action), as it stands there. */
namespace rule {
constexpr uint32_t LS_UP = 1u << 16, LS_DOWN = 1u << 17, RS_UP = 1u << 20, RS_DOWN = 1u << 21, L2 = CELL_PAD_CTRL_L2, L3 = CELL_PAD_CTRL_L3, R3 = CELL_PAD_CTRL_R3;
static int now; static int layout_next(u32) { return now; } static bool tm_moves_back(uint32_t) { return false; }
#include "rule.inc"
}
static unsigned long long act_hook(int a, unsigned, u32) { return tm_mouse_act(a, tm_prompts_layout()); }
static void shot(TmOver* o, const char* f, uint32_t W = 1280, uint32_t H = 720)
{
    const Names nm = tm_names(-1); std::string path = f; tm_paint(W, H, [&](Pen& p) { p.whole(); p.box(0, 0, p.W, p.H, 0x553322, 1); p.page(); o->draw(p, nm); }, [&](const void* px) { const uint8_t* b = (const uint8_t*)px; FILE* h = fopen(f, "wb"); fprintf(h, "P6 %u %u 255\n", W, H);
        std::vector<uint8_t> o3((size_t)W * H * 3); for (size_t i = 0; i < (size_t)W * H; i++) { o3[i*3] = b[i*4+2]; o3[i*3+1] = b[i*4+1]; o3[i*3+2] = b[i*4]; } fwrite(o3.data(), 1, o3.size(), h); fclose(h); });
}
static int bad; static const tm_watch_look::Own own = { tm_watch_key, tm_watch_button };
static void target_rule()      /* change target in the three layouts: with R3 as the turbo (Dual Stick) for 50 ms of a press, else as long as it is held */
{
    static const uint32_t want[3] = { CELL_PAD_CTRL_R3, CELL_PAD_CTRL_R3, CELL_PAD_CTRL_L3 };
    for (int l = 0; l < 3; l++) for (const unsigned ms : { 0u, 50u, 51u, 400u, (unsigned)PAD_ACT_ASK }) { rule::now = l; const unsigned long long b = rule::action(PAD_ACT_TARGET, ms, 1), w = l == 1 && ms == 51u ? 0 : l == 1 && ms == 400u ? 0 : want[l]; if (b != w) { bad++; printf("BAD target, layout %d after %u ms: %llX\n", l, ms, b); } }
    puts("ok   change target: only the press in Dual Stick");
}
static void choose(const char* to) { for (int p = 0; p < 3; p++) for (size_t i = 0; i < k_pads[p].acts.size(); i++) if (!strcmp(k_pads[p].acts[i].to, to)) { s_buttons.part = p; s_buttons.row[p] = (int)i; return; } printf("no row %s\n", to); bad++; }
static int btn(const char* n) { for (int i = 0; i < BUTTONS; i++) if (!strcmp(k_btn[i], n)) return i; return -1; }
static std::string pads() { std::string o; const Pads m = pads_in_use(); for (int i = 0; i < BUTTONS; i++) if (m[(size_t)i] != k_usual[i]) o += std::string(k_btn[i]) + "=" + m[(size_t)i] + " "; if (!o.empty()) o.pop_back(); return o; }
/* layout, file before, job, button -> the changed buttons afterwards, classic or not */
static void is(int l, const char* before, const char* to, const char* b, const char* want, int classic, const char* say = nullptr)
{
    g_layout = l; spit(before); s_buttons.open(); choose(to); s_buttons.now = ButtonsPage::ASK; s_buttons.answer(btn(b)); const std::string got = pads(); const int c = cellPad_pad_classic(); const std::string w(s_buttons.said.begin(), s_buttons.said.end());
    const bool ok = got == want && c == classic && (!say || w.find(say) != std::string::npos); if (!ok) bad++;
    printf("%s layout %d [%s] %s on %s: [%s] classic %d | %s\n", ok ? "ok  " : "BAD ", l, before, to, b, got.c_str(), c, w.c_str()); s_buttons.now = ButtonsPage::LOOK;
}
/* Every job on every button, twice after another, in every layout and from some files: for the launcher's page, which has to do the same (launcher/tests/pad_jobs.py). */
static void all()
{
    static const char* const from[] = { "", "pad.X=DASH\n", "pad.LB=DASH\npad.RB=REARVIEW\n", "pad.X=CROSS\npad.A=SQUARE\n", "pad.RT=GAS\npad.LT=REVERSE\npad.B=JUMP\n", "pad.LS=LS_LEFT\npad.Y=NONE\n", "rear_view=0\npad.B=L3\n", "talk_button=LB\npad.RS=TURBO\n" };
    const auto say = [](Became w) { return w == SAME ? "same" : w == STAYS ? "stays" : w == SWAPPED ? "swapped" : "given"; };
    for (const char* f : from) for (int l = 0; l < 3; l++) { g_layout = l; spit(f); const int lay = tm_prompts_layout(); const bool rear = cellPad_rear_default() != 0; const Pads start = pads_in_use();
        std::string head = f; for (char& c : head) if (c == '\n') c = ' ';
        for (const Part& p : k_pads) for (const Act& a : p.acts) { std::string w; for (const int i : with_job(lay, start, a.to, rear)) w += std::string(" ") + k_btn[i]; const Way y = way(lay, start, a.to, rear); w += " |"; for (const int i : y.b) w += std::string(" ") + k_btn[i]; for (const wchar_t c : y.words) w += c < 128 ? (char)c : c == 0x2191 ? '^' : 'v'; printf("HAS\t%s\t%d\t%s\t%s\t%d\n", head.c_str(), l, a.to, w.c_str(), (int)changes_places(lay, start, a.to, rear));
            if (strcmp(a.to, "TALK")) for (int b = 0; b < BUTTONS; b++) { Pads m = start; const Pressed c = press(lay, m, a.to, b, rear); std::string o; for (int i = 0; i < BUTTONS; i++) if (m[(size_t)i] != start[(size_t)i]) o += std::string(k_btn[i]) + "=" + m[(size_t)i] + " "; std::string g; for (const std::string& s : c.lost) g += s + " "; printf("PRESS\t%s\t%d\t%s\t%s\t%s\t%s\t%s\t%s\n", head.c_str(), l, a.to, k_btn[b], say(c.what), o.c_str(), g.c_str(), c.other >= 0 ? k_btn[c.other] : ""); } } }
}
/* ---- SPECTATOR ---- */
static void watch_row(int part, const char* to) { (void)part; for (size_t i = 0; i < k_part[4].acts.size(); i++) if (!strcmp(k_part[4].acts[i].to, to)) s_page.row[4] = (int)i; for (size_t i = 0; i < k_watch.acts.size(); i++) if (!strcmp(k_watch.acts[i].to, to)) s_buttons.row[3] = (int)i; }
static std::string lines(const char* with) { std::string o, t = slurp(); for (size_t i = 0; i < t.size();) { size_t e = t.find('\n', i); if (e == t.npos) e = t.size(); const std::string l = t.substr(i, e - i); i = e + 1; if (!l.compare(0, strlen(with), with)) o += l + " "; } return o; }
static void wkey(const char* before, const char* to, int vk, const char* has, const char* say)      /* has: a piece of the file afterwards, nullptr: it is as it was */
{
    spit(before); s_page.open(); s_page.part = 4; watch_row(4, to); s_page.now = KeysPage::ASK; s_page.answer(vk); const std::string got = lines("watch."), w(s_page.said.begin(), s_page.said.end()); const bool ok = (has ? got.find(has) != got.npos : slurp() == before) && w.find(say) != w.npos; if (!ok) bad++;
    printf("%s [%s] %s: %s| %s\n", ok ? "ok  " : "BAD ", before, to, got.c_str(), w.c_str()); s_page.now = KeysPage::LOOK;
}
static void wbtn(const char* before, const char* to, const char* b, const char* want, const char* say)
{
    spit(before); s_buttons.open(); s_buttons.part = 3; watch_row(3, to); s_buttons.now = ButtonsPage::ASK; s_buttons.answer(btn(b)); const std::string got = lines("watchpad."), w(s_buttons.said.begin(), s_buttons.said.end()); const bool ok = got == want && w.find(say) != w.npos; if (!ok) bad++;
    printf("%s [%s] %s on %s: %s| %s\n", ok ? "ok  " : "BAD ", before, to, b, got.c_str(), w.c_str()); s_buttons.now = ButtonsPage::LOOK;
}
static void spectator()
{
    g_layout = 0; wkey("", "MAP", 'E', "watch.E=MAP ", "E is MAP now, and M is NEXT PLAYER."); wkey("", "MAP", 'X', "watch.X=MAP ", "X is MAP now."); wkey("", "MAP", 'M', nullptr, "does that already"); wkey("", "MAP", 'T', nullptr, "You talk with T"); wkey("", "MAP", VK_ESCAPE, nullptr, "Press another"); wkey("", "NEXT", VK_MBUTTON, "watch.MOUSE3=NEXT ", "MIDDLE MOUSE is NEXT PLAYER");
    wkey("drive.W=GAS\ndrive.X=TALK\n", "MAP", 'X', nullptr, "You talk with X"); wkey("drive.W=GAS\ndrive.X=TALK\n", "MAP", 'W', "watch.W=MAP ", "and M is FLY FORWARD"); if (lines("drive.") .find("drive.W=GAS drive.X=TALK") == std::string::npos) { bad++; puts("BAD the driving keys moved"); }
    wkey("watch.E=NEXT\nwatch.Q=NEXT\nwatch.M=MAP\n", "MAP", 'E', "watch.E=MAP ", "E is MAP now."); wkey("watch.M=MAP\n", "NEXT", 'M', "watch.M=NEXT ", "MAP has no key any more");
    { spit(""); int most = 0; char b[96]; while (cellPad_watch_line(most, b, sizeof b)) most++; if (most != 20) { bad++; printf("BAD %d keys to watch with\n", most); } }
    spit("drive.W=GAS\nwatch.M=NEXT\nwatchpad.A=MAP\n"); s_page.open(); s_page.defaults(); s_page.defaults(); if (slurp() != "watchpad.A=MAP\n") { bad++; printf("BAD the keys' defaults:\n%s\n", slurp().c_str()); } s_buttons.open(); s_buttons.defaults(); s_buttons.defaults(); if (!slurp().empty()) { bad++; printf("BAD the buttons' defaults:\n%s\n", slurp().c_str()); }
    for (int l = 0; l < 3; l++) { g_layout = l; wbtn("pad.LB=DASH\n", "NEXT", "A", "watchpad.RB=DIRECTOR watchpad.A=NEXT ", "A is NEXT PLAYER now, and RB is DIRECTOR."); if (pads() != "LB=DASH") { bad++; puts("BAD a driving button moved"); } }
    wbtn("", "MAP", "START", "", "always opens the menu"); wbtn("", "MAP", "BACK", "", "does that already"); wbtn("watchpad.rb = DIRECTOR  # x\nwatchpad.A=NEXT\nvibration=5\n", "NEXT", "RB", "watchpad.RB=NEXT watchpad.A=DIRECTOR ", "and A is DIRECTOR"); wbtn("", "UP", "BACK", "watchpad.BACK=UP watchpad.RT=MAP ", "give TALK another"); wbtn("", "MAP", "LS", "watchpad.BACK=FAST watchpad.LS=MAP ", "give TALK another");
    wbtn("watchpad.Y=NEXT\n", "CAMERA", "Y", "watchpad.Y=CAMERA ", "Y is CAMERA now.");      /* two buttons with one job, written by hand */
    spit("watch.X=MAP\nwatch.MOUSE1=NEXT\nwatchpad.A=MAP\nwatchpad.BACK=DIRECTOR\n"); if (tm_watch_key("MAP") != L"X" || tm_watch_key("NEXT") != L"LEFT MOUSE" || !tm_watch_key("PREV").empty() || tm_watch_button("MAP") != 12 || tm_watch_button("DIRECTOR") != 5) { bad++; puts("BAD the line of keys"); }
    if (tm_watch_look::key_lines(0, false, &own).line[1].front().button != L"X" || tm_watch_look::key_lines(1, false, &own).line[1][4].button != L"A" || tm_watch_look::key_lines(0, false, &own).line[0].front().words != L"PLAYER") { bad++; puts("BAD the words of the line of keys"); }
    for (int k = 0; k < 5; k++) for (const bool f : { false, true }) { spit(""); const auto a = tm_watch_look::key_lines(k, f), b = tm_watch_look::key_lines(k, f, &own); for (int i = 0; i < 2; i++) { bool same = a.line[i].size() == b.line[i].size(); for (size_t j = 0; same && j < a.line[i].size(); j++) same = a.line[i][j].button == b.line[i][j].button && a.line[i][j].words == b.line[i][j].words && a.line[i][j].rgb == b.line[i][j].rgb; if (!same) { bad++; printf("BAD the usual line of keys %d %d\n", k, i); } } }
}
/* every key for every job, every button for every job: for the launcher (launcher/tests/pad_jobs.py) */
static void all_watch()
{
    static const char* const from[] = { "", "watch.E=MAP\nwatch.Q=MAP\nwatch.W=NEXT\nwatch.X=PREV\n", "drive.W=GAS\ndrive.X=TALK\nwatchpad.RB=DIRECTOR\nwatchpad.A=NEXT\n", "watchpad.Y=NEXT\n" };
    static const int K[] = { 'A', 'C', 'E', 'M', 'Q', 'T', 'W', 'X', '1', VK_ESCAPE, VK_RETURN, VK_SHIFT, VK_LBUTTON, VK_UP, 0x101 };
    for (const char* f : from) { spit(f); const Map start = in_use(); const Pads p0 = watch_pads_in_use(); std::string head = f; for (char& c : head) if (c == '\n') c = ' ';
        const auto text = [](const Map& m) { std::string o; for (const Line& l : m) if (l.when == 'w') o += l.key + "=" + l.to + " "; return o; };
        for (const Act& a : k_part[4].acts) for (const int vk : K) { Map m = start; const Change c = give(m, 'w', a.to, cellPad_key_name(vk)); printf("WKEY\t%s\t%s\t%s\t%s\t%s\n", head.c_str(), a.to, cellPad_key_name(vk), c.what == SAME || c.what == STAYS ? "no" : "yes", text(m).c_str()); }
        for (const Act& a : k_watch.acts) for (int b = 0; b < BUTTONS; b++) { Pads m = p0; int o; const Became c = watch_press(m, a.to, b, &o); std::string t; for (int i = 0; i < BUTTONS; i++) if (m[(size_t)i] != p0[(size_t)i]) t += std::string(k_btn[i]) + "=" + m[(size_t)i] + " ";
            printf("WPAD\t%s\t%s\t%s\t%s\t%s\t%s\n", head.c_str(), a.to, k_btn[b], c == SAME ? "same" : c == STAYS ? "stays" : c == SWAPPED ? "swapped" : "given", t.c_str(), o < 0 ? "" : k_btn[o]); } }
}
int main(int argc, char** argv)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); cellPad_driving_hook = drives; cellPad_action_hook = act_hook; _putenv("PAD_CONFIG=t.cfg"); spit("");
    target_rule();
    if (argc > 1 && !strcmp(argv[1], "all")) { all(); all_watch(); return 0; }
    is(0, "", "DASH", "LB", "LB=DASH", 0, "Without a button: JUMP, HEADLIGHTS, PREVIOUS WEAPON"); is(0, "", "GAS", "A", "A=GAS X=TURN", 0); is(0, "", "REARVIEW", "LS", "", 0, "does that already"); is(0, "", "REARVIEW", "RB", "RB=REARVIEW", 0, "NEXT WEAPON");
    is(0, "", "DASH", "START", "", 0, "PAUSE needs"); is(0, "", "GAS", "START", "START=GAS X=START", 0); is(0, "", "TURBO", "BACK", "BACK=TURBO", 0, "give TALK"); is(0, "", "DASH", "LS", "LS=DASH", 0, "REAR VIEW");
    is(0, "pad.LB=DASH\n", "PREV", "LB", "", 0, "Without a button: TURBO DASH"); is(0, "pad.LB=DASH\n", "PREV", "Y", "LB=DASH Y=PREV", 0, "SPECIAL"); is(0, "pad.X=CROSS\npad.A=SQUARE\n", "GAS", "X", "", 0); is(0, "pad.X=CROSS\npad.A=SQUARE\n", "DASH", "LB", "LB=DASH A=SQUARE X=CROSS", 1);
    is(1, "", "GAS", "RT", "RT=GAS", 0, "FIRE MAIN"); is(1, "", "TURN", "A", "LS=NONE A=TURN", 0); is(1, "", "REARVIEW", "X", "X=REARVIEW", 0, "REAR VIEW now."); is(1, "", "UP", "A", "UP=NONE A=UP", 0);
    is(2, "", "GAS", "A", "RT=FIRE A=GAS", 0); is(2, "", "TARGET", "X", "LS=SIDEARM X=TARGET", 0); is(2, "", "FIRE", "RT", "RT=FIRE A=GAS", 0); is(2, "pad.RT=FIRE\r\npad.A=GAS\r\n", "GAS", "RT", "", 0); is(2, "pad.LB=L2\npad.LT=L1\n", "DASH", "Y", "LB=L2 LT=L1 Y=DASH", 1);
    is(0, "pad.Q=TALK\npad.Y = talk  # me\npad.LB=DASH\n", "TALK", "RB", "LB=DASH", 0, "NEXT WEAPON"); if (slurp() != "pad.LB=DASH\ntalk_button=RB\n" || strcmp(cellPad_talk_button(), "RB")) { bad++; printf("BAD talk:\n%s\n", slurp().c_str()); }
    is(2, "talk_button=LS\n", "TALK", "LS", "", 0, "already");
    /* the file: only his lines change */
    g_layout = 0; spit("# mine\r\nvibration=50\r\nPAD.lb = L1   # hm\r\npad.Q=1\r\npad.X=TURN\r\npad.A=GAS\r\nrear_view=1\r\n\r\ndrive.W=GAS\r\n"); s_buttons.open(); choose("DASH"); s_buttons.now = ButtonsPage::ASK; s_buttons.answer(btn("LB"));
    const std::string want = "# mine\r\nvibration=50\r\npad.LB=DASH\r\npad.Q=1\r\npad.X=TURN\r\npad.A=GAS\r\nrear_view=1\r\n\r\ndrive.W=GAS\r\n"; if (slurp() != want) { bad++; printf("BAD the file:\n%s\n", slurp().c_str()); } else puts("ok   the file keeps everything else");
    s_buttons.now = ButtonsPage::LOOK; s_buttons.defaults(); s_buttons.defaults(); if (slurp() != "# mine\r\nvibration=50\r\n\r\ndrive.W=GAS\r\n") { bad++; printf("BAD defaults:\n%s\n", slurp().c_str()); } else puts("ok   the defaults");
    /* what was set in Calypso: a stick, a double press, two together: a job leaves it for a button, which takes places with it; nothing of the rest is touched; the defaults take it away */
    { const auto is = [&](const char* what, const char* want) { if (slurp() != want) { bad++; printf("BAD %s:\n%s\n", what, slurp().c_str()); } else printf("ok   %s\n", what); }; const auto give_to = [&](const char* job, const char* b) { s_buttons.open(); choose(job); s_buttons.now = ButtonsPage::ASK; s_buttons.answer(btn(b)); s_buttons.now = ButtonsPage::LOOK; };
      g_layout = 0; spit("vibration=5\npad.LS_DOWN=REVERSE\npad.B*2=REVTURBO\npad.LB+B=LIGHTS\nwatchpad.X*2=MAP\n"); give_to("REVERSE", "Y"); is("reverse from the stick to Y", "vibration=5\npad.LS_DOWN=SPECIAL\npad.B*2=REVTURBO\npad.LB+B=LIGHTS\npad.Y=REVERSE\nwatchpad.X*2=MAP\n");
      give_to("LIGHTS", "LB"); is("the lights from two together to LB", "vibration=5\npad.LS_DOWN=SPECIAL\npad.B*2=REVTURBO\npad.LB+B=PREV\npad.Y=REVERSE\npad.LB=LIGHTS\nwatchpad.X*2=MAP\n"); s_buttons.open(); s_buttons.defaults(); s_buttons.defaults(); is("the defaults take them away", "vibration=5\n"); }
    spectator();
    printf("%s\n", bad ? "SOMETHING IS WRONG" : "ALL RIGHT");
    /* pictures */
    const auto page = [&](int l, const char* cfg, const char* prompts, const char* to, const char* f, bool ask, uint32_t W, uint32_t H) { g_layout = l; spit(std::string("prompts=") + prompts + "\n" + cfg); s_buttons.open(); choose(to); if (ask) { s_buttons.now = ButtonsPage::ASK; s_buttons.second = 8; } shot(&s_buttons, f, W, H); s_buttons.now = ButtonsPage::LOOK; };
    page(0, "", "xbox", "DASH", "b1.ppm", false, 1280, 720); page(0, "pad.LB=DASH\n", "ps", "GAS", "b2.ppm", false, 1280, 720); page(0, "pad.LB=DASH\npad.RB=REARVIEW\npad.B=JUMP\n", "xbox", "FIRE", "b3.ppm", false, 1280, 720); s_holds = 3; page(1, "", "ps", "TURBO", "b4.ppm", true, 1280, 720); page(1, "pad.RB=JUMP\n", "ps", "JUMP", "b10.ppm", true, 1280, 720); page(2, "", "ps", "DASH", "b11.ppm", true, 1280, 720); s_holds = 1; page(2, "", "xbox", "TALK", "b12.ppm", true, 1280, 720);
    page(0, "pad.LS_DOWN=REVERSE\npad.B*2=REVTURBO\npad.LB+B=LIGHTS\npad.RT*2=JUMP\npad.RS_UP=GAS\n", "xbox", "REVERSE", "b13.ppm", false, 1280, 720); page(0, "pad.LS_DOWN=REVERSE\npad.B*2=REVTURBO\npad.LB+Y=LIGHTS\n", "ps", "LIGHTS", "b14.ppm", false, 1280, 720); s_holds = 1;
    page(2, "pad.B=TURBO\n", "ps", "LIGHTS", "b5.ppm", false, 1280, 720); page(1, "", "xbox", "RS_UP", "b6.ppm", false, 1280, 720); page(2, "pad.RB=DASH\n", "ps", "TARGET", "b7.ppm", false, 2560, 1440); page(0, "pad.LB=DASH\n", "xbox", "REARVIEW", "b8.ppm", false, 2560, 1440); page(0, "", "switch", "DROP", "b9.ppm", false, 1280, 960);
    g_layout = 0; spit("prompts=xbox\n"); s_page.open(); s_page.row[0] = 8; shot(&s_page, "k1.ppm"); s_page.row[0] = 7; s_page.now = KeysPage::ASK; shot(&s_page, "k6.ppm"); s_page.now = KeysPage::LOOK; s_page.part = 1; shot(&s_page, "k2.ppm"); spit("prompts=ps\n"); s_page.open(); s_page.row[0] = 11; shot(&s_page, "k3.ppm", 2560, 1440); s_page.part = 3; shot(&s_page, "k4.ppm"); s_page.part = 2; shot(&s_page, "k5.ppm");
    tm_keys_choose(0, "TALK"); if (s_page.part != 0 || strcmp(s_page.act().to, "TALK")) puts("BAD tm_keys_choose"); tm_keys_choose(0, "TARGET"); if (s_page.part != 1) puts("BAD tm_keys_choose 2"); tm_keys_choose(2, "TALK"); if (s_page.part != 3) puts("BAD tm_keys_choose 3");
    /* SPECTATOR: both pages, and the line of keys: the usual ones, his own, one that is too long */
    g_layout = 0; spit("prompts=xbox\n"); s_page.open(); s_page.part = 4; s_page.row[4] = 3; shot(&s_page, "w1.ppm"); s_page.row[4] = 5; s_page.now = KeysPage::ASK; shot(&s_page, "w2.ppm"); s_page.now = KeysPage::LOOK; s_buttons.open(); s_buttons.part = 3; s_buttons.row[3] = 0; shot(&s_buttons, "w3.ppm"); spit("prompts=ps\nwatchpad.RB=DIRECTOR\nwatchpad.A=NEXT\n"); s_buttons.open(); s_buttons.part = 3; s_buttons.row[3] = 13; shot(&s_buttons, "w4.ppm");
    struct Row : TmOver { void draw(Pen& p, const Names&) override { int y = 0; for (const char* c : { "", "watch.MOUSE4=NEXT\nwatch.BACKSPACE=PREV\nwatch.MOUSE3=CAMERA\nwatch.CAPSLOCK=FREE\nwatch.ENTER=DIRECTOR\nwatch.PAGEDOWN=CLEAN\nwatch.NUM5=MAP\nwatch.UP=BOARD\nwatch.DOWN=NAMES\nwatch.LEFT=KILLS\nwatch.RIGHT=PLATE\nwatch.F1=KEYS\nwatchpad.A=NEXT\nwatchpad.RB=DIRECTOR\nwatchpad.BACK=FREE\nwatchpad.X=MAP\n" })
        for (const int k : { 0, 1, 2 }) { spit(c); for (const bool f : { false, true }) { p.ox = (1280 - tm_watch_look::W_W) / 2 * p.k; p.oy = 20.0f * p.k + 56 * p.k * (float)y++; p.page(); tm_watch_look::keys(p, tm_watch_look::key_lines(k, f, &own)); } } } void tick() override {} void pad(uint16_t, uint16_t) override {} void point(float, float, bool) override {} void closed() override {} } r; shot(&r, "w5.ppm");
    struct Tight : TmOver { bool free; void draw(Pen& p, const Names&) override { int y = 0; for (const int k : { 0, 2 }) for (const float w : { 690.0f, tm_watch_look::W_W }) { p.ox = 60 * p.k; p.oy = 10.0f * p.k + 175 * p.k * (float)y++; p.page(); p.box(0, 0, w, tm_watch_look::W_MOST, 0x334455, 1); tm_watch_look::keys(p, tm_watch_look::key_lines(k, free, &own), w, w / 2); } } void tick() override {} void pad(uint16_t, uint16_t) override {} void point(float, float, bool) override {} void closed() override {} } t;      /* beside the leaderboard and the small map: 690 units */
    spit("prompts=xbox\nwatch.MOUSE2=NEXT\nwatch.BACKSPACE=PREV\nwatch.MOUSE3=CAMERA\nwatch.CAPSLOCK=FREE\nwatch.MOUSE1=DIRECTOR\nwatch.PAGEDOWN=CLEAN\nwatch.PAGEUP=MAP\nwatch.NUMPERIOD=BOARD\nwatch.NUMSTAR=NAMES\nwatch.NUMSLASH=KILLS\nwatch.NUMMINUS=PLATE\nwatch.INSERT=KEYS\nwatch.SEMICOLON=FORWARD\nwatch.BACKSLASH=BACK\nwatch.LBRACKET=LEFT\nwatch.RBRACKET=RIGHT\nwatch.NUMPLUS=UP\nwatch.DELETE=DOWN\nwatch.SHIFT=FAST\n"); t.free = false; shot(&t, "w6.ppm"); t.free = true; shot(&t, "w7.ppm");
    return bad;
}
