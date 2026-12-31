// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Players' names. BCUS98106 1.06.
 *
 * A name is chosen once, in the game, the first time somebody opens the list of games with a PC the server does not know, and stays for good. The server keeps the names (np_vlan.h: np_vlan_name)
 * and knows the PC by its prints (np_pcid.h); what the launcher or the settings call the player counts for nothing once he has one. The page for it lies over the list and lets nobody by; BACK
 * leads out of online play. Who plays alone is never asked, and nobody is while the server is away or keeps no names.
 *
 * In a room everybody is called what the server says, whatever his PC says. Every name of a player goes through 0x00295EB0(player, name); another PC's comes in message 0x14 (0x00276824).
 *
 * The page has two sides: pad, text, point and draw come under the pages' lock, tm_name_* on the title's thread. s_mx is taken inside the pages' lock, never the other way round, and held for
 * copying only.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include "tm_guest.h"
#include "tm_letters.h"
#include "tm_name.h"
#include "tm_pc_options.h"
#include "tm_eighteen.h"
#include "tm_test_env.h"
#include "tm_watch.h"
#include "np_pcid.h"
#include "np_vlan.h"
#include "ps3emu/ps3_write_safely.h"
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
void tm_notice(const char* text);        /* tm_notice.cpp */
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t TYPE = 0x0156CF08u /* 1: LAN */, NET = 0x015F8208u /* 0: its network is shut down */, STATE = 0x0156CF24u /* tm_online.cpp: 3 and more: in a room */, OWN = 0x015D4FE4u /* what the title calls this player, 16 letters and a 0 */,
    LOCAL = 0x01695300u /* the players at this PC, four pointers */, ROW = TM_AT_CLIENTS /* 0xE8 for each PC in the room, its address as text at +0x10 */, IN_LIST = 0x16A4u /* the page's: the cursor is in the list */,
    OURS = 0x7F2F0000u /* four texts of 0x20; nothing else lies there (tm_newcars.h) */;
bool online() { return vm_read32(TYPE) == 1u && vm_read32(NET); }
bool has(const char* own, uint32_t at) { for (uint32_t i = 0; i < 17u; i++) { if (vm_read8(at + i) != (uint8_t)own[i]) return false; if (!own[i]) return true; } return true; }
void log(const char* what, const char* name = "") { fprintf(stderr, *name ? "[name] %s\"%s\"\n" : "[name] %s%s\n", what, name); fflush(stderr); }      /* quoted: the launcher's report hides it */

/* ---- the page ---- */

std::mutex s_mx; using Lock = std::lock_guard<std::mutex>;
constexpr const wchar_t* RULE = L"3 TO 15 LETTERS AND NUMBERS, A LETTER FIRST", * SILENT = L"NO ANSWER FROM THE SERVER. TRY AGAIN.";
const wchar_t* words(int code)
{
    switch (code) {
    case 0: case 1: return L"FREE";
    case 2: return L"TAKEN";
    case 3: return L"TOO CLOSE TO SOMEBODY'S NAME";
    case 4: return RULE;
    case 5: return L"THIS NAME IS NOT FOR PLAYERS";
    case 6: return L"TOO MANY NEW NAMES FROM YOUR INTERNET CONNECTION. TRY AGAIN TOMORROW.";
    default: return L"THE SERVER CANNOT SAVE NAMES RIGHT NOW. TRY AGAIN LATER."; }
}
struct Page : TmOver {
    enum At { AWAY, CHOOSE, SURE, WAIT } at = AWAY; TmLetters l; const wchar_t* line = L""; bool good = false, bad = false /* the server does not give this one */, yes = false, leave = false;
    ULONGLONG since = 0 /* this page of it is up */, changed = 0 /* the text, and nobody has been asked yet */, asked = 0;
    bool fits() const { int k = 0; for (uint32_t i = 0; i < l.n; i++) k += l.text[i] != L'-' && l.text[i] != L'_'; return l.n >= 3 && k >= 3 && (l.text[0] | 32) >= L'a' && (l.text[0] | 32) <= L'z'; }
    std::string name() const { return std::string(l.text, l.text + l.n); }
    void go(At to) { at = to; since = GetTickCount64(); yes = false; asked = 0; }
    void say(const wchar_t* w, bool ok = false) { line = w; good = ok; }

    void draw(Pen& p, const Names& nm) override
    {
        Lock k(s_mx); const auto f = DWRITE_FONT_WEIGHT_NORMAL;
        if (at == CHOOSE) {
            const float y = 74, h = 470; p.box(250, y, 1030, y + h, 0x000000, 0.95f); p.stroke(242, 1038, y, 9, C_RED, 1, 17); p.stroke(242, 1038, y + h, 9, C_RED, 1, 53);
            p.text(L"PICK YOUR NAME", 640, y + 44, 34, C_LIT, 1, 1); p.text(L"This is your name online. FOREVER. You cannot change it later.", 640, y + 84, 20, C_HELP, 1, 1, f);
            l.draw(p, y + 112); p.text(line, 640, y + 112 + 65, 17, good ? 0x7FC27F : C_NEXT, 1, 1, DWRITE_FONT_WEIGHT_SEMI_BOLD, false);
            p.text(L"One PC, one name. The server knows this PC by scrambled numbers, nothing else.", 640, y + h - 42, 16, C_TITLE_DIM, 1, 1, f, false); l.hints(p, nm, y + h + 36); return; }
        const float y = 210, h = 270, b = y + 214; p.box(280, y, 1000, y + h, 0x000000, 0.95f); p.stroke(272, 1008, y, 9, C_RED, 1, 17); p.stroke(272, 1008, y + h, 9, C_RED, 1, 53);
        if (at == WAIT) { p.text(L"One moment...", 640, y + h / 2, 27, C_LIT, 1, 1); return; }
        p.text(L"ARE YOU SURE?", 640, y + 46, 27, C_LIT, 1, 1); p.text(std::wstring(l.text, l.n), 640, y + 96, 40, C_LIT, 1, 1);
        p.text(L"You keep this name FOREVER. There is no way back.", 640, y + 146, 20, C_HELP, 1, 1, f); tm_two_answers(p, L"GO BACK", L"THAT'S ME", !yes, b);
        const auto s = DWRITE_FONT_WEIGHT_SEMI_BOLD; const float w = 2 * p.key_half(nm.accept) + 2 * p.key_half(nm.back) + p.width(L"SELECT", 19, s) + p.width(L"GO BACK", 19, s) + 54;
        tm_page_hints(p, { { { nm.accept, L"SELECT", C_LIT }, B_X }, { { nm.back, L"GO BACK", nm.cb }, B_O } }, 640 - w / 2, y + h + 34);
    }
    void choosing(TmLetters::Is is)      /* with the lock */
    {
        if (is == TmLetters::CHANGED) { changed = GetTickCount64(); asked = 0; bad = false; say(L""); }
        if (is == TmLetters::BACK) { leave = true; at = AWAY; }
        if (is == TmLetters::DONE) { if (!fits()) say(RULE); else if (!bad) go(SURE); }
    }
    void pad(uint16_t hit, uint16_t) override
    {
        { Lock k(s_mx); if (at == CHOOSE) choosing(l.pad(hit));
          else if (at == SURE && GetTickCount64() - since >= 500) {      /* the press that led here, and one more by mistake, answer nothing */
              if (hit & B_O) go(CHOOSE); else if (hit & B_X) go(yes ? WAIT : CHOOSE); else if (hit & (B_LEFT | B_RIGHT)) yes = (hit & B_RIGHT) != 0; } }
        tm_page_redraw();
    }
    bool types() override { Lock k(s_mx); return at == CHOOSE; }
    bool text(unsigned c, bool again) override { { Lock k(s_mx); if (at != CHOOSE) return at != AWAY; choosing(l.key(c, again)); } tm_page_redraw(); return true; }
    void point(float x, float y, bool click) override
    {
        if (types()) { TmLetters::Is is; { Lock k(s_mx); is = l.point(x, y, click); choosing(is); } if (is != TmLetters::NOTHING) tm_page_redraw(); return; }
        const int a = tm_answer_at(x, y, 210 + 214); { Lock k(s_mx); if (at != SURE || a < 0 || (yes == (a == 1) && !click)) return; yes = a == 1; } if (click) pad(B_X, 0); else tm_page_redraw();
    }
} s_page;
ULONGLONG s_seen;       /* the list of games was there last */
bool s_away;            /* he has gone back without a name: not asked again before he comes to the list the next time */

std::string bare(const std::string& v) { return v.size() > 1 && v[0] == '"' ? v.substr(1, v.size() - 2) : v; }
void open()
{
    std::string n = bare(tm_setting("playerName")); if (n.empty()) if (const char* e = getenv("PS3_NP_ONLINE_ID")) n = e;
    int digits = 0; if (n.size() == 10 && !n.compare(0, 6, "Driver")) for (size_t i = 6; i < 10; i++) digits += n[i] >= '0' && n[i] <= '9'; if (digits == 4) n.clear();      /* the launcher made that one up */
    size_t a = 0; while (a < n.size() && !((n[a] | 32) >= 'a' && (n[a] | 32) <= 'z')) a++;
    { Lock k(s_mx); s_page.l.open(15, true, false, tm_wide_text(n.c_str() + a).c_str()); s_page.say(L""); s_page.bad = s_page.leave = false; s_page.go(Page::CHOOSE); s_page.changed = s_page.l.n ? GetTickCount64() : 0; }
    int t; char s[17]; np_vlan_name_says(s, &t);      /* an old answer */
    log("he has none yet: the page is up");
}
/* The questions and the server's answers, once a frame. */
void ask_server(int is, const char* own)
{
    char said[17]; int take = 0; const int code = np_vlan_name_says(said, &take); std::string ask; int what = -1; bool news = false; const ULONGLONG now = GetTickCount64();
    { Lock k(s_mx); Page& p = s_page; if (p.at == Page::AWAY) return;
      if (is != NP_NAME_NEEDED || !online() || (int32_t)vm_read32(STATE) >= 3 || np_vlan_ban(nullptr, 0, nullptr) || now - s_seen > 2000) p.at = Page::AWAY;      /* he has one, or the list has gone from under it */
      else {
          if (code >= 0) fprintf(stderr, "[name] the server says %d about \"%s\"%s\n", code, said, take ? " (to keep)" : "");
          if (code >= 0 && take && p.at == Page::WAIT) { p.go(Page::CHOOSE); p.say(words(code)); p.bad = code >= 2 && code <= 5; news = true; }
          else if (code >= 0 && !take && p.at == Page::CHOOSE && p.name() == said) { p.say(words(code), code < 2); p.bad = code >= 2 && code <= 5; p.asked = 0; news = true; }
          if (p.at == Page::CHOOSE && p.changed && now - p.changed >= 350) { p.changed = 0; if (p.fits()) { ask = p.name(); what = 0; p.asked = now; } else if (p.l.n >= 3) { p.say(RULE); news = true; } }
          if (p.at == Page::WAIT && !p.asked) { ask = p.name(); what = 1; p.asked = now; }
          if (p.asked && now - p.asked > 5000) { if (p.at == Page::WAIT) p.go(Page::CHOOSE); p.asked = 0; p.say(SILENT); news = true; log("the server says nothing"); } } }
    if (what >= 0) np_vlan_name_ask(ask.c_str(), what); if (news) tm_page_redraw();
    if (is == NP_NAME_HAS) { log("the page is away: he is ", own); tm_notice(("You are " + std::string(own) + " now.").c_str()); }
}

/* ---- his name in the title and in the settings ---- */

/* What the server calls him. TM_NAME_LIE=<name> (tests of our own builds): what a changed game would say instead; the others must not believe it. */
int mine(char own[17]) { static const char* const lie = tm_test_env("TM_NAME_LIE"); const int is = np_vlan_name(own); if (lie && is == NP_NAME_HAS) snprintf(own, 17, "%s", lie); return is; }
void keep(ppu_context* ctx, const char* own)
{
    static char last[17]; static int beat; const bool news = strcmp(last, own) != 0; if (!news && ++beat % 30) return;
    if (!has(own, OWN)) for (uint32_t i = 0; i < 20u; i++) vm_write8(OWN + i, i < 16u ? (uint8_t)own[strnlen(own, 16) > i ? i : 16] : 0);      /* when its network starts the title asks for it anew */
    if (const uint32_t me = online() && (int32_t)vm_read32(STATE) < 3 ? vm_read32(LOCAL) : 0; me && !has(own, me + 0xCu)) { Frame f(ctx); f.call(0x00295EB0u, me, OWN); }
    if (!news) return;
    memcpy(last, own, sizeof last); log("this PC is ", own); const std::string v = "\"" + std::string(own) + "\"";
    if (tm_setting("playerName") != v) tm_setting_set("playerName", v); if (tm_setting("nameForever") != "true") tm_setting_set("nameForever", "true");
}

/* ---- the others' names ---- */

int s_from = -1, s_number;      /* while message 0x14 is read: the number of the PC it comes from; the player's number there, 0 its owner, 1 to 3 his guests in split screen, 255 a computer driver */
void (*s_message)(ppu_context*);
void message(ppu_context* ctx)      /* 0x00276824, called through the messages' table only. The only hook of it */
{
    if (tm_watch_swallow(ctx)) return;
    const uint32_t net = (uint32_t)ctx->gpr[3], m = vm_read32(net + 0x6354Cu); s_from = (int)(vm_read32(net + 0x64068u) & 0xFFu); s_number = m ? vm_read8(m + 1u) : 255;
    s_message(ctx); drain(ctx); s_from = -1;
}
bool said_by_server(int pc, char name[17])
{
    char s[17]; const uint32_t row = ROW + (uint32_t)pc * 0xE8u; for (uint32_t k = 0; k < 16; k++) s[k] = pc < (int)TM_PLACES ? (char)vm_read8(row + 0x10u + k) : 0; s[16] = 0; unsigned n[4]; char more;
    if (sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) != 4 || n[0] != 10 || n[1] != 77 || n[2] > 255 || n[3] > 255) return false;
    const uint8_t ip[4] = { 10, 77, (uint8_t)n[2], (uint8_t)n[3] }; if (np_vlan_name_of(ip, name)) return true;
    static uint32_t told[32]; static int k; const uint32_t a = n[2] << 8 | n[3]; if (std::find(told, told + 32, a) == told + 32) { told[k++ & 31] = a; fprintf(stderr, "[name] the server has not said who 10.77.%u.%u is: he is called what he says\n", n[2], n[3]); fflush(stderr); }
    return false;
}
uint32_t put(const char* s) { static uint32_t k; const uint32_t at = OURS + 0x20u * (k++ & 3u); uint32_t i = 0; for (; i < 16u && s[i]; i++) vm_write8(at + i, (uint8_t)s[i]); for (; i < 0x20u; i++) vm_write8(at + i, 0); return at; }
uint32_t guest(uint32_t name)      /* somebody beside a registered player: no name the server gives begins with a plus, so he can pass for nobody */
{
    char s[18] = "+"; uint32_t n = 0; if (vm_read8(name) == '+') return name;
    while (n < 15u && (s[1 + n] = (char)vm_read8(name + n))) n++; if (n == 15u) while (n && (vm_read8(name + n) & 0xC0u) == 0x80u) n--;      /* whole letters */
    s[1 + n] = 0; return put(s);
}
}   // namespace

TmOver* tm_name_page(void) { Lock k(s_mx); return s_page.at == Page::AWAY ? nullptr : &s_page; }      /* tm_question */

void tm_name_hook(void) { s_message = (void (*)(ppu_context*))ppu_lookup_function(0x00276824u); if (s_message) ppu_register_function(0x00276824u, message); }
void tm_name_key(void)
{
    const std::string p = tm_root() + "calypso.key"; size_t n = 0; int e = 0; uint8_t key[16]; uint8_t* const d = (uint8_t*)read_file_safely(p.c_str(), &n, &e);
    if (d && n == sizeof key) { np_pcid_key(d); free(d); return; }
    if (!d && !read_file_missing(e)) return;      /* somebody holds it: this time without */
    free(d); if (BCryptGenRandom(nullptr, key, sizeof key, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 || write_file_safely_to(p.c_str(), key, sizeof key, nullptr)) { log("calypso.key cannot be kept"); return; }
    np_pcid_key(key);
}
void tm_name_frame(ppu_context* ctx, uint32_t)
{
    char own[17]; const int is = mine(own); ask_server(is, own); if (is == NP_NAME_HAS) keep(ctx, own);
}
void tm_name_check(ppu_context* ctx)
{
    char own[17]; if (!online() || mine(own) != NP_NAME_HAS) return;
    const uint32_t player = (uint32_t)ctx->gpr[3], name = (uint32_t)ctx->gpr[4], from = (uint32_t)ctx->lr;
    if (player && player == vm_read32(LOCAL)) {
        if (has(own, name)) return;
        if (from - 0x0047ABB8u < 0xC0Cu) for (uint32_t i = 0; i < 17u; i++) { const uint8_t c = i < 16u ? (uint8_t)own[i] : 0; if (i < 16u) vm_write8(name + i, c); vm_write16(name - 0x50u + 2u * i, c); if (!c) break; }      /* the field in SPLITSCREEN he has typed into shows it, too */
        ctx->gpr[4] = put(own); return; }
    for (uint32_t i = 1; i < 4u; i++) if (player && player == vm_read32(LOCAL + 4u * i)) { ctx->gpr[4] = guest(name); return; }
    if (s_from < 0 || s_number == 255) return;
    if (s_number) ctx->gpr[4] = guest(name); else if (said_by_server(s_from, own)) ctx->gpr[4] = put(own);
}
void tm_name_lobby_open(ppu_context*, uint32_t) { s_away = false; }
bool tm_name_lobby(ppu_context* ctx, uint32_t page)
{
    s_seen = GetTickCount64(); if (np_vlan_name(nullptr) != NP_NAME_NEEDED || np_vlan_ban(nullptr, 0, nullptr) || (int32_t)vm_read32(STATE) >= 3) return false;
    bool leave, up; { Lock k(s_mx); leave = s_page.leave; s_page.leave = false; up = s_page.at != Page::AWAY; }
    if (leave) { s_away = true; log("he goes back without one"); vm_write32(page + IN_LIST, 0); Frame f(ctx); f.call(0x0047D65Cu, page); return true; }      /* the page's own way out: it does it only with the cursor on the tabs */
    if (!up && np_vlan_state() != NP_VLAN_JOINED) return false;      /* the server is away: the list says so, and BACK is the page's own */
    if (!up && !s_away && !tm_pc_options_is_open()) open();
    return true;
}
const char* tm_name_line(void) { return np_vlan_name(nullptr) == NP_NAME_NEEDED && np_vlan_state() == NP_VLAN_JOINED ? "Pick your name first." : nullptr; }
bool tm_name_needed(void) { if (np_vlan_name(nullptr) != NP_NAME_NEEDED) return false; s_away = false; return true; }
bool tm_name_page_up(void) { return tm_name_page() != nullptr; }
