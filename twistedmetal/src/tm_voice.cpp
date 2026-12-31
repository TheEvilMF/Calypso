// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Voice chat in rooms and matches. The title has all of it, but its speech went to Sony's voice library and with every match packet; here the speech has a way of its own beside the title's packets
 * (ps3recomp/libs/audio/voice_chat.h), and this file keeps the title's rules for it: who is in the room, who is on whose channel (its line VOICE CHAT: OFF, TEAM, ALL), whom somebody has switched off
 * there. The title's own signs light up with it: the loudspeaker in the list of players, over a car and in the match.
 *
 * Also here: the plate at the lower right that says when the player's own voice goes out and who speaks, and the page VOICE of PC SETTINGS. voiceChat in Calypso.json: "push" (the default: only while a key
 * or button is held), "open", "off"; voiceMic: the microphone's name in Windows, "" = the one Windows uses for talking; voiceVolume: percent. TM_VOICE=push, open or off: instead of the file's. Off: as if
 * there were no voice chat. TM_VOICE_PLATE=0: without the plate.
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_hud.h"
#include "tm_page.h"
#include "tm_pc_options.h"
#include "tm_voice.h"
#include "tm_watch.h"
#include "np_vlan.h"
#include "../../ps3recomp/libs/audio/voice_chat.h"
#include "../../ps3recomp/libs/input/cellPad.h"
#include "../../ps3recomp/libs/video/rsx_live_draw.h"

namespace {

/* ---- the title's own numbers (1.06) ---- */
constexpr uint32_t CONNECTED = 0x0156CF24u /* 3 and more: in a room, 6: in a match */, ME = 0x0156CF30u /* our number in the room */, CLIENTS = TM_AT_CLIENTS, CLIENT = 0xE8u /* who they are; + 0x10 the address in letters */,
    MY_CHANNEL_IS = 0x0153E7E8u, MY_CHANNEL = 0x0153F7F8u, CHANNEL = TM_AT_CHANNEL /* everybody's, by number: 0 and 1 the teams, 2 all, 3 nobody, 4 a party */, HEARS = TM_AT_HEARS /* everybody's: a bit for each player he wants to hear, 2 bytes a row, 4 with 18 cars */,
    I_SPEAK = 0x01651524u, HE_SPEAKS = TM_AT_HE_SPEAKS /* the signs: seconds they still stay lit */, PLAYERS = 0x01695380u, PLAYER = 0x200u;

enum Mode { OFF, PUSH, OPEN };
std::atomic<int> s_mode{ PUSH }; bool s_read;
int mode_of(const std::string& v) { return v.find("off") != std::string::npos ? OFF : v.find("open") != std::string::npos ? OPEN : PUSH; }
std::string bare(const std::string& v)      /* a JSON string without its signs */
{
    std::string o; if (v.size() < 2 || v[0] != '"') return o; for (size_t i = 1; i + 1 < v.size(); i++) { if (v[i] == '\\' && i + 2 < v.size()) i++; o += v[i]; } return o;
}
int held();
void settings()      /* from the file into the voice chat; at the start and after a change on the page */
{
    const char* e = getenv("TM_VOICE"); const std::string vol = tm_setting("voiceVolume"); s_mode = mode_of(e && *e ? e : tm_setting("voiceChat")); s_read = true;
    voice_chat_held = held;      /* here: the page may be used before the first room */
    voice_chat_set(s_mode, bare(tm_setting("voiceMic")).c_str(), vol.empty() ? 1.0f : (float)atof(vol.c_str()) / 100.0f);
}

/* ---- the plate ------------------------------------------------------------------------------------------------------------------ */

constexpr int LAYER = RSX_LAYER_VOICE; constexpr float ROW = 26, WIDE = 330, EDGE = 24;
enum Sign { NONE, IDLE, TALKS, BROKEN };      /* the little microphone: not there, dim, lit, struck through */
struct Says {      /* what it shows; compared to see whether it has to be drawn again */
    int sign = NONE; std::wstring words; std::vector<std::wstring> others; bool match = false; uint32_t w = 0, h = 0; int right = 0;      /* right: where it ends, pixels */
    bool operator==(const Says& o) const { return sign == o.sign && words == o.words && others == o.others && match == o.match && w == o.w && h == o.h && right == o.right; }
    bool empty() const { return sign == NONE && words.empty() && others.empty(); }
};
std::mutex s_mx; Says s_says; bool s_runs; HANDLE s_wake;

void microphone(Pen& p, float x, float y, uint32_t rgb, float a, bool struck)
{
    p.col(rgb, a); p.rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x - 3.2f, y - 8.5f, x + 3.2f, y + 2.5f), 3.2f, 3.2f), p.br);
    auto line = [&](float x0, float y0, float x1, float y1, float th) { p.rt->DrawLine(D2D1::Point2F(x + x0, y + y0), D2D1::Point2F(x + x1, y + y1), p.br, th); };
    line(-6, -1.5f, -6, 1.2f, 1.6f); line(-6, 1.2f, -3.6f, 5.2f, 1.6f); line(-3.6f, 5.2f, 3.6f, 5.2f, 1.6f); line(3.6f, 5.2f, 6, 1.2f, 1.6f); line(6, 1.2f, 6, -1.5f, 1.6f); line(0, 5.2f, 0, 8.5f, 1.8f); line(-3.6f, 8.5f, 3.6f, 8.5f, 1.8f);
    if (struck) { p.col(C_RED, a); line(-8, 8, 8, -8, 2.4f); }
}
void waves(Pen& p, float x, float y, uint32_t rgb)      /* a loudspeaker that speaks */
{
    p.col(rgb, 1); auto line = [&](float x0, float y0, float x1, float y1, float th) { p.rt->DrawLine(D2D1::Point2F(x + x0, y + y0), D2D1::Point2F(x + x1, y + y1), p.br, th); };
    p.rt->FillRectangle(D2D1::RectF(x - 8, y - 3, x - 4.5f, y + 3), p.br); line(-4.5f, 0, -1.5f, 0, 5); line(-2.6f, -5.4f, -2.6f, 5.4f, 2.4f); line(1.6f, -3.2f, 2.9f, 0, 1.5f); line(2.9f, 0, 1.6f, 3.2f, 1.5f); line(5.2f, -5.8f, 7.2f, 0, 1.5f); line(7.2f, 0, 5.2f, 5.8f, 1.5f);
}
void show(const Says& t)
{
    if (t.empty() || !t.w || !t.h) { rsx_live_draw_layer(LAYER, nullptr, 0, 0, 0, 0); return; }
    const float k = std::min(t.h / 720.0f, t.w / 1280.0f); const DWRITE_FONT_WEIGHT f = DWRITE_FONT_WEIGHT_SEMI_BOLD; const bool own = t.sign != NONE || !t.words.empty(); const size_t rows = t.others.size() + own;
    const uint32_t w = (uint32_t)std::ceil(WIDE * k), h = (uint32_t)std::ceil(ROW * (float)rows * k) + 1; const float low = t.match ? 642.0f : 648.0f;      /* over the bars of health and turbo; in a room under the vehicle's rows */
    tm_paint(w, h, [&](Pen& p) {
        p.k = k; p.ox = p.oy = 0; p.page();
        for (size_t i = 0; i < rows; i++) {      /* from the right edge */
            const bool mine = own && i + 1 == rows; const std::wstring& s = mine ? t.words : t.others[i]; const float y = ROW * ((float)i + 0.5f), n = s.empty() ? 0 : p.width(s, 17, f) + 10, x = WIDE - 16; const bool lit = !mine || t.sign == TALKS;
            p.box(x - n - 13, y - ROW / 2 + 1.5f, WIDE, y + ROW / 2 - 1.5f, 0x0A0605, lit || mine ? 0.72f : 0.6f); if (mine && t.sign == TALKS) p.box(WIDE - 3, y - ROW / 2 + 1.5f, WIDE, y + ROW / 2 - 1.5f, C_RED);
            if (n > 0) p.text(s, x - 14, y - 0.5f, 17, lit ? C_LIT : C_MID, 1, 2, f, false);
            if (mine) microphone(p, x, y, t.sign == TALKS ? 0x7BD36A : C_MID, t.sign == IDLE ? 0.8f : 1, t.sign == BROKEN); else waves(p, x, y, 0x7BD36A); }
    }, [&](const void* px) { rsx_live_draw_layer(LAYER, px, w, h, t.right - (int)w - (int)std::lround(EDGE * k), (int)std::lround(low * k - ROW * (float)rows * k + ((float)t.h - 720 * k) / 2)); });
}
void work()
{
    Says up, t; for (;;) {
        WaitForSingleObject(s_wake, up.empty() && t.empty() ? INFINITE : 250);
        { std::lock_guard<std::mutex> lk(s_mx); t = s_says; }
        const Says now = [&] {
            if (tm_pc_options_is_open()) return Says(); Says n = t; if (n.empty()) return n; rsx_live_draw_window_size(&n.w, &n.h);      /* under the page it waits: it is there again when that closes */
            /* in a match where the HUD ends, in a room where the title's 16:9 page does: the real corner of an ultrawide screen is far away */
            n.right = (int)(std::min((float)n.w, n.w * 0.5f + (640 + (n.match ? (float)tm_hud_further() : 0)) * std::min(n.h / 720.0f, n.w / 1280.0f)) + 0.5f); return n; }();
        if (!(now == up)) { show(now); up = now; } }
}
void says(Says&& t)      /* the game's thread, only when something has changed */
{
    static Says was; if (t == was) return; was = t;
    static const bool on = [] { const char* e = getenv("TM_VOICE_PLATE"); return !e || *e != '0'; }(); if (!on) return;
    if (!s_runs) { if (t.empty()) return; s_runs = true; s_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); std::thread(work).detach(); }
    { std::lock_guard<std::mutex> lk(s_mx); s_says = std::move(t); } SetEvent(s_wake);
}
/* What a player calls the button: the key when the keyboard plays, else the controller's. */
std::wstring button_word(const char* n, int kind)
{
    if (const char* const star = strchr(n, '*')) return button_word(std::string(n, star).c_str(), kind) + L" TWICE"; if (const char* const plus = n[0] ? strchr(n + 1, '+') : nullptr) return button_word(std::string(n, plus).c_str(), kind) + L" + " + button_word(plus + 1, kind);
    if (n[0] && n[1] == 'S' && n[2] == '_') return (n[0] == 'L' ? L"LEFT STICK " : L"RIGHT STICK ") + button_word(n + 3, kind);
    static const struct { const char* pad; const wchar_t* name[3]; } t[] = {      /* Xbox, PlayStation, Switch */
        { "BACK", { L"VIEW", L"SELECT", L"MINUS" } }, { "LS", { L"LEFT STICK", L"L3", L"LEFT STICK" } }, { "RS", { L"RIGHT STICK", L"R3", L"RIGHT STICK" } }, { "UP", { L"\u2191", L"\u2191", L"\u2191" } }, { "DOWN", { L"\u2193", L"\u2193", L"\u2193" } },
        { "LEFT", { L"\u2190", L"\u2190", L"\u2190" } }, { "RIGHT", { L"\u2192", L"\u2192", L"\u2192" } } };
    const int c = kind == 2 || kind == 3 ? 1 : kind == 4 ? 2 : 0; for (const auto& x : t) if (!strcmp(n, x.pad)) return x.name[c];
    return tm_wide_text(n);
}
std::wstring key_words(int k) { if (k >= 1 << 20) return key_words(k & 1023) + (k >> 10 & 1023 ? L" + " + key_words(k >> 10 & 1023) : L" TWICE"); const char* n = k ? cellPad_key_name(k) : ""; return !strncmp(n, "MOUSE", 5) ? L"MOUSE " + tm_wide_text(n + 5) : tm_wide_text(n); }
std::wstring how(bool drives)
{
    const int kind = cellPad_prompt_kind(); const char* b = cellPad_talk_button(); std::wstring k = key_words((int)cellPad_talk_key(drives));
    if (kind && *b) return button_word(b, kind); return k.empty() && *b ? button_word(b, 1) : k;
}

/* ---- the room --------------------------------------------------------------------------------------------------------------------- */

/* ALWAYS OPEN: the button switches the microphone off and on, the DualSense's own for that too; it has a light for "off". Off stays off, in the next room too, until he switches it on. */
bool s_quiet;
void quiet(bool on) { s_quiet = on; voice_chat_mute(on); cellPad_mic_light(on); }
void quiet_buttons(bool first)
{
    static bool was; static uint32_t pressed; const bool now = cellPad_talk_held() != 0; const uint32_t p = cellPad_mic_presses(); const bool hit = !first && ((now && !was) || p != pressed); was = now; pressed = p;
    if (s_mode == OPEN && hit) quiet(!s_quiet); else if (s_mode != OPEN && s_quiet) quiet(false);
}

bool address(uint32_t a, uint8_t ip[4])      /* "10.77.x.y" */
{
    char t[17] = {}; for (uint32_t i = 0; i < 16; i++) t[i] = (char)vm_read8(a + i);
    unsigned x, y; char end; if (sscanf(t, "10.77.%u.%u%c", &x, &y, &end) != 2 || x > 255 || y > 255) return false;
    ip[0] = 10; ip[1] = 77; ip[2] = (uint8_t)x; ip[3] = (uint8_t)y; return true;
}
std::wstring name_of(uint32_t c)
{
    for (uint32_t p = 0; p < TM_DRIVERS; p++) { const uint32_t e = PLAYERS + PLAYER * p; if (vm_read32(e + 8u) != c) continue;      /* an empty place says 0 there too: it has no name */
        std::wstring t; for (uint32_t i = 0; i < 16u; i++) { const wchar_t w = (wchar_t)vm_read16(e + 0x20u + 2u * i); if (!w) break; t += w < 32 ? L' ' : w; } if (!t.empty()) return t; }
    return L"PLAYER";
}
uint32_t hears(uint32_t c) { return TM_E18_DOORS ? vm_read32(HEARS + 4u * c) : vm_read16(HEARS + 2u * c); }
void light(uint32_t a) { vm_write32(a, 0x3F800000u); }      /* 1.0: the title counts it down to nothing */

int held() { return s_mode == PUSH ? cellPad_talk_held() : 0; }
}   // namespace

void tm_voice_frame(uint32_t type)
{
    static bool in; static ULONGLONG since, hint, told; static int beat; static uint32_t was_channel = ~0u; const ULONGLONG t = GetTickCount64();
    uint8_t mine[4] = {}; const bool room = type == 1u && np_vlan_state() == NP_VLAN_JOINED && (int32_t)vm_read32(CONNECTED) >= 3;
    if (!room && !in) return;
    if (!s_read) settings();
    if (room != in) { in = room; cellPad_mic_light(room && s_quiet); since = t; hint = t + 9000; beat = 0; was_channel = ~0u; if (!room) { cellPad_talk_on = 0; voice_chat_room(nullptr, 0); says(Says()); return; } }
    const uint32_t me = vm_read32(ME); const bool match = vm_read32(CONNECTED) == 6u; cellPad_talk_on = s_mode != OFF; quiet_buttons(since == t);
    voice_state st; voice_chat_state(&st);
    if (s_mode != OFF) { if (st.says) light(I_SPEAK); for (uint32_t c = 0; st.heard >> c; c++) if (st.heard >> c & 1u) light(HE_SPEAKS + 4u * c); }

    static uint32_t can; static bool alone;      /* who is on our channel; nobody is */
    if (beat++ % 8 == 0) {
        voice_player p[VOICE_PLAYERS]; int n = 0; can = 0; alone = true; const int32_t my = vm_read8(MY_CHANNEL_IS) ? (int32_t)vm_read32(MY_CHANNEL) : 2; const uint32_t i_hear = me < TM_PLACES ? hears(me) : 0; np_vlan_ip(mine, 0);
        for (uint32_t c = 0; c < TM_PLACES && me < TM_PLACES; c++) {
            const uint32_t row = CLIENTS + CLIENT * c; uint8_t ip[4]; if (c == me || (int32_t)vm_read32(row) < 0 || !address(row + 0x10u, ip) || !memcmp(ip, mine, 4)) continue;
            const int32_t his = (int32_t)vm_read32(CHANNEL + 4u * c); const bool same = s_mode != OFF && my >= 0 && my <= 2 && his == my; voice_player& q = p[n++];
            memcpy(q.ip, ip, 4); q.id = (uint8_t)c; q.say = same && (hears(c) >> me & 1u); q.hear = same && (i_hear >> c & 1u); if (const bool he = tm_watches_pc(c); he != tm_watching()) (he ? q.hear : q.say) = false;      /* who watches hears the drivers, and they do not hear him */
            if (q.say || q.hear) can |= 1u << c; if (q.say) alone = false; }
        if (!n) { memset(p, 0, sizeof *p); p[0].id = VOICE_PLAYERS - 1; n = 1; }      /* a room with nobody in it yet: nobody hears, nobody is heard */
        voice_chat_room(p, n);
        const uint32_t now = (uint32_t)(my + 1) << 24 | can | (uint32_t)s_mode << 20; if (now != was_channel) { was_channel = now; static const char* const words[] = { "push to talk", "open microphone" };
            fprintf(stderr, "[voice] %s, we are number %u, on channel %d; the others on it: %04X; %s\n", match ? "match" : "room", me, my, can, s_mode == OFF ? "switched off" : words[s_mode - 1]); fflush(stderr); } }

    if (s_mode == OFF) { says(Says()); return; }
    Says w; w.match = match; const bool bad = st.mic == VOICE_MIC_NONE || st.mic == VOICE_MIC_REFUSED || st.mic == VOICE_MIC_FAILED;
    const auto wrong = [&] { return std::wstring(st.mic == VOICE_MIC_NONE ? L"NO MICROPHONE" : st.mic == VOICE_MIC_REFUSED ? L"WINDOWS BLOCKS THE MICROPHONE" : L"THE MICROPHONE DOES NOT WORK"); };
    if (st.held || s_mode == OPEN) {
        if (bad) { w.sign = BROKEN; if (st.held) told = t + 2500; if (st.held || t < hint) w.words = wrong(); }
        else if (st.says) { w.sign = TALKS; w.words = !alone && st.to ? L"YOU ARE TALKING" : L"NOBODY HEARS YOU"; }
        else if (s_quiet) { w.sign = BROKEN; w.words = L"MICROPHONE OFF"; }
        else { w.sign = IDLE; if (st.held) w.words = L"MICROPHONE ON"; else if (t < hint) w.words = L"YOUR MICROPHONE IS OPEN"; }
    } else if (bad && t < told) { w.sign = BROKEN; w.words = wrong(); }
    else if (t < hint && t > since + 1500) { const std::wstring b = how(match); if (!b.empty()) { w.sign = IDLE; w.words = L"HOLD " + b + L" TO TALK"; } }
    for (uint32_t c = 0; c < TM_PLACES && w.others.size() < (match ? 5u : 1u); c++) if (st.heard >> c & 1u) w.others.push_back(name_of(c));
    if (!match && !w.others.empty()) { if (w.sign == IDLE && !st.held) { w.sign = NONE; w.words.clear(); } else if (w.sign != NONE) w.others.clear(); }      /* in a room there is one line: who speaks goes before a hint, our own voice before him; the list there has a sign for each of them */
    says(std::move(w));
}

/* ---- PC SETTINGS, the page VOICE ----------------------------------------------------------------------------------------------------- */

namespace {
/* The microphones: Windows is asked on a thread of its own when the page comes up; it can take its time. */
std::mutex s_dev_mx; std::vector<voice_device> s_dev; std::atomic<bool> s_asks;
void ask_devices()
{
    if (s_asks.exchange(true)) return;
    std::thread([] { std::vector<voice_device> v(16); v.resize((size_t)voice_chat_devices(v.data(), 16)); bool other; { std::lock_guard<std::mutex> lk(s_dev_mx); other = v.size() != s_dev.size(); for (size_t i = 0; !other && i < v.size(); i++) other = strcmp(v[i].id, s_dev[i].id) != 0; s_dev = v; }
        s_asks = false; if (other) tm_page_rebuild(); }).detach();
}
std::string quoted(const char* s) { std::string o = "\""; for (; *s; s++) { if (*s == '"' || *s == '\\') o += '\\'; o += *s; } return o + "\""; }
std::wstring off_now(const Row&) { return tm_row_val("voiceChat") == "\"off\"" ? L"Voice chat is off." : L""; }

const TmPageRows voice(TM_PAGE_VOICE, 0, [](Tab& t) {
    const auto now = [](const Row&) { settings(); };
    t.rows.push_back({ false, "voiceChat", L"VOICE CHAT", {
        { "\"push\"", L"PUSH TO TALK", L"The others hear you only while you hold the button. Before you press it the first time in a room, your microphone is not even opened." },
        { "\"open\"", L"ALWAYS OPEN", L"The others hear you whenever you speak. Your microphone is open as long as you are in a room or an online match. The talk key or button switches it off and on." },
        { "\"off\"", L"OFF", L"You hear nobody, nobody hears you, and your microphone is never opened." } }, 0, L"", true, now });
    Row k{ false, "", L"TALK KEY", { { "", L"T" } }, 0, L"The key you hold to talk, while you drive and in the room. With an open microphone it switches it off and on.", true }; k.act = [] { tm_keys_choose(0, "TALK"); }; k.verb = L"CHANGE"; k.look = [](Row& r) { const std::wstring a = key_words(cellPad_talk_key(1)), b = key_words(cellPad_talk_key(0)); r.c[0].text = (a.empty() ? L"NONE" : a) + (a == b || b.empty() ? L"" : L", IN MENUS " + b); };
    k.off = off_now; t.rows.push_back(k);
    Row b{ true, "talk_button", L"TALK BUTTON", { { "BACK", L"VIEW / SELECT" }, { "LS", L"LEFT STICK" }, { "RS", L"RIGHT STICK" }, { "NONE", L"NONE", L"No button of the controller lets you talk." } }, 0, L"The controller's button you hold to talk. A short press does what it always does. The DualSense's microphone button switches an open microphone off and on.", true };
    b.look = [](Row& r) { const int kind = cellPad_port_kind(0); for (Choice& c : r.c) if (c.val != "NONE") c.text = kind ? button_word(c.val.c_str(), kind) : c.val == "BACK" ? L"VIEW / SELECT" : c.val == "LS" ? L"LEFT STICK / L3" : L"RIGHT STICK / R3"; }; b.off = k.off; t.rows.push_back(b);
    Row m{ false, "voiceMic", L"MICROPHONE", { { "\"\"", L"AS IN WINDOWS", L"The microphone that Windows uses for talking (Settings, System, Sound)." } }, 0, L"The microphone the others hear you with.", true, now };
    { std::lock_guard<std::mutex> lk(s_dev_mx); for (const voice_device& d : s_dev) { std::wstring n = d.name; if (n.size() > 34) n = n.substr(0, 33) + L"\u2026"; for (wchar_t& c : n) c = (wchar_t)towupper(c); m.c.push_back({ quoted(d.id), n }); } }
    const std::string is = tm_setting("voiceMic"); if (is.size() > 2 && std::none_of(m.c.begin(), m.c.end(), [&](const Choice& c) { return c.val == is; })) m.c.push_back({ is, L"ONE THAT IS NOT THERE", L"Until it is back, the microphone that Windows uses for talking is taken." });
    m.off = off_now; t.rows.push_back(m);
    std::vector<Choice> v; for (int i = 25; i <= 200; i += 25) v.push_back({ std::to_string(i), std::to_wstring(i) + L"%" }); Row l{ false, "voiceVolume", L"VOICES", v, 3, L"How loud you hear the other players. Who is too loud or unwanted can be switched off in the room, under CHAT, VOICE CHAT.", true, now }; l.off = off_now; t.rows.push_back(l);
    t.shown = [](bool on) { if (on) ask_devices(); }; });
}   // namespace
