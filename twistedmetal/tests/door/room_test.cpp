// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Three PCs and a room with a password, without the game: src/tm_door.cpp on each of them (room_pc.cpp), a line between them that loses packets. In real time, about a minute. door_test.py builds and runs it. */
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include <windows.h>
#include "room_pc.h"
#include "tm_eighteen.h"
static int bad; static void is(bool ok, const char* what, const std::string& seen = "") { printf("%s %s%s\n", ok ? "ok  " : "BAD ", what, ok || seen.empty() ? "" : (" -- seen: " + seen).c_str()); fflush(stdout); bad += !ok; }
struct Pc { HMODULE m; PcSeen* s; uint32_t ip; bool list = false; void (*heard)(uint32_t, const void*, uint32_t); void (*w32)(uint32_t, uint32_t); uint32_t (*r32)(uint32_t); void (*w8)(uint32_t, uint8_t); void (*person)(uint32_t, uint32_t); void (*page)(uint32_t, uint32_t); int (*join)(uint32_t, int); void (*frame)(int); int (*locked)(); int (*says)(uint32_t); void (*kick)(uint32_t); void (*top)(uint32_t); int (*find)(const char*, const wchar_t*); uint32_t makes = 0, popup = 0; } P[3];
struct Mail { uint32_t from, to; std::vector<uint8_t> b; ULONGLONG at; }; static std::vector<Mail> mail; static int loss, sent, bytes_with_word; static unsigned dice = 1;
static void send(uint32_t from, uint32_t to, const void* d, uint32_t n) { sent++; const std::string t((const char*)d, n); if (t.find("WOLF") != t.npos || t.find("wolf") != t.npos) bytes_with_word++; dice = dice * 1103515245u + 12345u; if ((int)(dice >> 16) % 100 < loss) return; mail.push_back({ from, to, { (const uint8_t*)d, (const uint8_t*)d + n }, GetTickCount64() + 25 }); }
constexpr uint32_t LIST = 0x01B00000u, PAGE = 0x01B10000u, TABS = 0x01B20000u, ROWS = 0x01B21000u, STATE = 0x0156CF24u, STEP = 0x01652074u, SELF = 0x0156CF30u, POPUP = 0x01B30000u;
static void frame()
{
    Sleep(8); const ULONGLONG t = GetTickCount64(); for (size_t i = 0; i < mail.size();) if (mail[i].at <= t) { const Mail m = mail[i]; mail.erase(mail.begin() + (ptrdiff_t)i); for (Pc& p : P) if (p.ip == m.to) p.heard(m.from, m.b.data(), (uint32_t)m.b.size()); } else i++;
    for (Pc& p : P) { p.frame(p.list); if (p.makes) p.page(0x00458A48u, PAGE); if (p.popup) p.page(0x00427788u, POPUP); }
}
template <class T> static double until(T what, double s = 8) { const ULONGLONG t = GetTickCount64(); for (;;) { frame(); if (what()) return (GetTickCount64() - t) / 1000.0; if (GetTickCount64() > t + s * 1000) return -1; } }
static void run(double s) { until([] { return false; }, s); }
static void types(Pc& p, const wchar_t* w) { wcscpy(p.s->word, w); p.s->typed = 1; }
static bool in(const uint16_t* a, int n, uint32_t ip) { for (int i = 0; i < n; i++) if (a[i] == (uint16_t)ip) return true; return false; }
static void room(Pc& p, Pc& host) { p.list = false; p.makes = 0; p.top(PAGE); p.w32(STATE, 3); p.w32(STEP, 1); p.s->host = &p == &host; p.s->host_ip = host.ip; }
static void out(Pc& p) { p.w32(STATE, 0); p.w32(STEP, 0); p.w8(0x0156CF0Eu, 0); p.s->host = 0; p.s->host_ip = 0; p.list = true; p.top(LIST); p.makes = 0; for (uint32_t c = 0; c < 17; c++) p.person(c, 0); }
static void make(Pc& p, const wchar_t* w)      /* the page CREATE, a word, the room is there */
{
    p.list = false; p.makes = 1; p.top(PAGE); p.w32(STEP, 0); p.w8(TABS + 0x49, 1); p.w8(TABS + 0x4A, 1); p.w8(ROWS + 0x30, 1); run(0.1); if (!w) run(0.6); if (w) { p.page(0x0044DEF4u, PAGE); run(0.05); types(p, w); run(0.05); } room(p, p); }
int main()
{
    setvbuf(stderr, nullptr, _IONBF, 0); static const char* const n[] = { "pc_a.dll", "pc_b.dll", "pc_c.dll" };
    for (int i = 0; i < 3; i++) { Pc& p = P[i]; p.m = LoadLibraryA(n[i]); if (!p.m) return printf("BAD  no %s\n", n[i]), 3; const auto get = [&](auto& f, const char* s) { f = (std::remove_reference_t<decltype(f)>)GetProcAddress(p.m, s); }; PcSeen* (*start)(uint32_t, PcSend); get(start, "pc_start"); get(p.heard, "pc_heard"); get(p.w32, "pc_w32"); get(p.r32, "pc_r32"); get(p.w8, "pc_w8"); get(p.person, "pc_person"); get(p.page, "pc_page"); get(p.join, "pc_join"); get(p.frame, "pc_frame"); get(p.locked, "pc_locked"); get(p.says, "pc_says"); get(p.find, "pc_find"); get(p.kick, "pc_kick"); get(p.top, "pc_top");
        p.ip = 0x0A4D0101u + (uint32_t)i * 0x101u; p.s = start(p.ip, send); p.list = true; p.top(LIST); p.w32(PAGE, 0x00D06098u); p.w32(PAGE + 0x1F8, TABS); p.w32(PAGE + 0x234, ROWS); p.w32(PAGE + 0x58, 1); }
    Pc &a = P[0], &b = P[1], &c = P[2]; run(0.2);

    /* the host makes it */
    a.list = false; a.makes = 1; a.top(PAGE); a.w8(TABS + 0x49, 1); a.w8(TABS + 0x4A, 1); a.w8(ROWS + 0x30, 1); run(0.1); run(0.6); is(a.s->row_open > 0 && !*a.s->stars, "the row PASSWORD can be chosen, and is empty");
    a.page(0x0044DEF4u, PAGE); is(a.s->field && a.s->secret && !a.s->keyboard, "X on it: our field, hidden letters, not the title's keyboard"); a.s->typed = 2; run(0.1); is(!a.s->field && !*a.s->stars, "BACK: no field, no password");
    a.page(0x0044DEF4u, PAGE); types(a, L" wolf"); run(0.1); is(!a.s->field && !strcmp(a.s->stars, "******"), "a word: six stars, however long it is", a.s->stars); a.w8(ROWS + 0x30, 3); a.page(0x0044DEF4u, PAGE); is(a.s->keyboard == 1, "another row is the title's");
    room(a, a); a.person(0, a.ip); a.w32(SELF, 0); is(until([&] { return a.s->gate_locked && a.locked(); }, 1) >= 0 && !a.s->n_in && a.s->has_number, "the room is there: its door is shut at once, nobody is let in, the server has its number");
    is(a.says(b.ip) == 2, "the line in front of it lets nobody by who has not been let in");

    /* a guest */
    is(b.join(a.ip, 1) == 1 && until([&] { return b.s->field; }) >= 0, "JOIN on it: the field"); b.s->typed = 2; run(0.1); is(!b.s->field && !b.s->joins, "BACK: the list, nothing happened");
    b.join(a.ip, 1); until([&] { return b.s->field; }); types(b, L"BEAR"); double t = until([&] { return b.s->field && !strcmp(b.s->line, "WRONG PASSWORD"); }); is(t >= 0 && !b.s->joins && !a.s->n_in, "a wrong word: WRONG PASSWORD, he may write again", b.s->line);
    types(b, L"Wolf "); t = until([&] { return b.s->joins == 1; }); is(t >= 0 && !b.s->field && !b.s->join_asked, "the right word: the field goes, the title joins"); printf("     after %.2f s\n", t); frame(); is(in(a.s->in, a.s->n_in, b.ip) && a.says(b.ip) == 0, "the host's door is open for him, and for him alone");
    room(b, a); b.w32(SELF, 1); a.person(1, b.ip); run(0.3);
    { std::vector<std::string> l; for (int i = 0; i < 5; i++) { if (!c.s->field) c.join(a.ip, 1); until([&] { return c.s->field && !c.s->typed; }); types(c, L"nope"); until([&] { return c.s->typed == 0; }); l.push_back(c.s->line); } types(c, L"wolf"); until([&] { return c.s->typed == 0 || c.s->joins; }); is(l[0] == "WRONG PASSWORD" && l[4] == "WRONG PASSWORD" && !strcmp(c.s->line, "TOO MANY TRIES. WAIT 30 SECONDS.") && !c.s->joins, "five wrong words, then he waits, also with the right one", c.s->line); c.s->typed = 2; run(0.1); }
    run(30.2); loss = 35; c.join(a.ip, 1); until([&] { return c.s->field; }); types(c, L"wolf"); t = until([&] { return c.s->joins == 1; }, 12); is(t >= 0, "after 30 s, with every third packet lost: in"); printf("     after %.2f s\n", t); loss = 0; room(c, a); c.w32(SELF, 2); a.person(2, c.ip); run(0.5);
    for (Pc* p : { &b, &c }) { p->person(0, a.ip); p->person(1, b.ip); p->person(2, c.ip); } run(2.5);

    /* he is thrown out */
    a.makes = 1; a.w8(TABS + 0x4A, 6); run(0.6); is(a.s->tab == 6 && a.s->kick_open && !strcmp(a.s->tab_name, "KICK PLAYER"), "the host has the page KICK PLAYER"); b.makes = 1; run(0.1); is(!b.s->kick_open && b.s->tab != 6, "a guest has not"); b.makes = 0;
    a.popup = 1; for (uint32_t i = 0; i < TM_PLACES; i++) { a.w32(POPUP + TM_KICK_LINES + 4 * i, 0x01B40000u + 0x100 * i); a.w32(0x01B40000u + 0x100 * i + 0x40, 0x01B50000u + 0x100 * i); a.w8(0x01B50000u + 0x100 * i + 0x30, 1); }
    a.page(0x00427694u, POPUP); is(!a.s->question && a.s->accepted == 1, "nobody is marked: it only closes"); a.w8(0x01B50000u + 0x200 + 0x30, 0); a.page(0x00427694u, POPUP); is(a.s->question && !strcmp(a.s->asked, "KICK P2?"), "one is marked: the question", a.s->asked);
    a.s->answer = 2; run(0.1); is(!a.s->question && a.s->cancelled == 1 && !a.r32(0x01220AD0u), "NO: nothing happens"); a.page(0x00427694u, POPUP); a.s->answer = 1; frame(); is(a.r32(0x01220AD0u) == 4 && a.r32(0x01220AD4u) == 4 && a.s->accepted == 2, "YES: the title gets his number and his place");
    a.popup = 0; is(!in(a.s->out, a.s->n_out, c.ip), "the door is still open for his answer to the title's record"); run(0.1); a.w32(0x01220AD0u, 0); t = until([&] { return in(a.s->out, a.s->n_out, c.ip); }, 3); is(t >= 0 && t < 1.6 && !in(a.s->in, a.s->n_in, c.ip) && a.s->n_kicked == 1 && a.s->kicked[0] == (uint16_t)c.ip, "then it is shut, and the server knows him");
    is(!strcmp(c.s->notice, "The host kicked you.\n\nPick another game.") && c.s->notices == 1, "he is told so, once"); run(3.3); is(a.s->ended >= 1 && c.s->left >= 1, "he does not go by himself: the host ends his connection, and his own program leaves"); is(b.s->notices == 0 && in(a.s->in, a.s->n_in, b.ip), "the other one stays");
    a.person(2, 0); b.person(2, 0); out(c); run(0.2); c.s->notices = c.s->joins = 0; c.join(a.ip, 1); until([&] { return c.s->notices; }); is(c.s->notices == 1 && !c.s->joins && !c.s->field, "he comes back with the right word: The host kicked you"); is(a.says(c.ip) == 1, "the line says the same");

    /* another host */
    uint8_t was[16]; memcpy(was, a.s->number, 16); out(a); b.person(0, 0); b.s->host = 1; b.s->host_ip = b.ip; run(0.3); is(b.locked() && b.s->gate_locked && b.s->has_number && !memcmp(was, b.s->number, 16), "the host leaves: the next one has the same number and the password"); is(!a.s->has_number && !a.s->gate_locked && !a.locked(), "the old one's door is gone with him");
    a.s->joins = 0; a.join(b.ip, 1); t = until([&] { return a.s->joins == 1; }); is(t >= 0 && !a.s->field, "the old host comes back without writing the word again"); room(a, b); b.person(0, a.ip); run(0.3); is(in(b.s->in, b.s->n_in, a.ip), "he is in");
    out(b); a.person(1, 0); a.s->host = 1; a.s->host_ip = a.ip; run(0.3); is(a.locked() && in(a.s->in, a.s->n_in, b.ip) == false, "and takes it over again"); out(a); run(0.2);

    /* a room without a password */
    const int calls = a.s->gate_calls; make(a, nullptr); a.person(0, a.ip); a.w32(SELF, 0); run(0.3); is(!a.locked() && !a.s->gate_locked && !*a.s->stars && a.s->has_number && a.s->gate_calls == calls, "a room without a word: open, the stars of the last one are gone, the network's door is not touched", a.s->stars);
    is(memcmp(was, a.s->number, 16) != 0, "another room, another number"); is(!b.join(a.ip, 0) && !b.s->field, "JOIN: the title joins at once"); room(b, a); b.w32(SELF, 1); a.person(1, b.ip); a.person(2, c.ip); run(2.5); is(a.says(b.ip) == 0 && a.says(c.ip) == 0, "who was kicked from the other room may come into this one");
    out(a); b.s->host = 1; b.s->host_ip = b.ip; b.person(1, b.ip); run(0.3); is(!b.locked() && b.s->has_number && !memcmp(a.s->number, b.s->number, 16), "its next host has its number, too"); out(b);

    /* thrown out, and his connection to the host ends before he has left: his library makes him the host of what is left of the room */
    for (int way = 0; way < 3; way++) {
        static const char* const W[] = { "he has heard it, then the host is gone", "the host is gone before he hears it", "he is in a match, and the host is gone" }; make(a, way ? nullptr : L"wolf"); a.person(0, a.ip); a.w32(SELF, 0); until([&] { return a.s->has_number && !!a.s->gate_locked == !way; }, 1);
        c.s->joins = c.s->notices = c.s->left = 0; if (!way) { c.join(a.ip, 1); until([&] { return c.s->field; }); types(c, L"wolf"); is(until([&] { return c.s->joins == 1; }) >= 0, "(a new room, he is let in)"); } else c.join(a.ip, 0); room(c, a); c.w32(SELF, 2); a.person(2, c.ip); c.person(0, a.ip); c.person(2, c.ip); run(2.4);
        c.s->no_page = way == 2; a.kick(c.ip); if (way != 1) until([&] { return c.s->notices; }, 2); c.person(0, 0); c.s->host = 1; c.s->host_ip = c.ip; run(0.1); if (way != 1) is(!c.s->has_number && !c.s->gate_locked, "no ghost: the server hears of no room of his", W[way]);
        if (way < 2) { t = until([&] { return c.s->left; }, 5); is(t >= 0 && t < 1.2 && !c.s->has_number && !c.s->gate_locked && c.s->notices == 1, (std::string("he leaves, although he is his own host now: ") + W[way]).c_str(), std::to_string(t) + " s, notices " + std::to_string(c.s->notices)); }
        else { t = until([&] { return (c.r32(0x0156CF0Cu) >> 8 & 255u) == 1u; }, 5); is(t >= 2 && t < 4 && !c.s->left && !c.s->has_number, "in a match the title leads him out, as if the host's record had come", std::to_string(t)); c.w8(0x0156CF0Eu, 0); run(1); is(!(c.r32(0x0156CF0Cu) >> 8 & 255u), "once, not in each frame"); c.w8(0x0156CF0Eu, 1); c.w32(STATE, 0); run(0.1); is(!(c.r32(0x0156CF0Cu) >> 8 & 255u), "and it is taken back when he is out: it would throw him out of the next room"); c.s->no_page = 0; }
        out(c); out(a); run(0.2); }

    /* a room that was given a word never opens without one */
    const auto writes = [](Pc& p, const wchar_t* w) { p.list = false; p.makes = 1; p.top(PAGE); p.w32(STEP, 0); p.w8(TABS + 0x49, 1); p.w8(TABS + 0x4A, 1); p.w8(ROWS + 0x30, 1); run(0.1); p.page(0x0044DEF4u, PAGE); run(0.05); types(p, w); run(0.1); }; const auto opens = [](Pc& p) { room(p, p); p.person(0, p.ip); p.w32(SELF, 0); run(0.5); return !p.locked() || !p.s->gate_locked; };
    writes(a, L"wolf"); a.list = true; run(1.2); is(!strcmp(a.s->stars, "******") && !opens(a), "the list is drawn under the page all the time: locked"); out(a); run(0.1);
    writes(a, L"wolf"); a.makes = 0; a.list = true; a.top(0x01B70000u); run(4); is(!opens(a), "something else lies on top for 4 s: locked"); out(a); run(0.1);
    writes(a, L"wolf"); a.makes = 0; a.w32(0x0156CF08u, 0); run(0.2); a.w32(0x0156CF08u, 1); is(!opens(a), "the title's network is off for a moment: locked"); out(a); run(0.1);
    writes(a, L"wolf"); a.makes = 0; a.w32(STATE, 3); a.w32(STEP, 1); a.top(PAGE); run(0.1); is(a.locked() && a.says(c.ip) == 2, "before it is known who the host is: the list says LOCKED, the line lets nobody by"); is(!opens(a), ".. and then it is"); out(a); run(0.1);
    writes(a, L"wolf"); a.makes = 0; a.list = true; a.top(LIST); run(1); a.makes = 1; a.list = false; a.top(PAGE); run(0.7); is(!strcmp(a.s->stars, "******"), "back in the list for a second: the page still shows the stars"); a.makes = 0; a.list = true; a.top(LIST); run(3.3); a.makes = 1; a.list = false; a.top(PAGE); run(0.7); is(!*a.s->stars && opens(a), "back in the list for 3 s: forgotten, and the page shows it", a.s->stars); out(a); run(0.1);
    a.s->no_key = 1; a.s->notices = 0; writes(a, L"wolf"); is(!opens(a) && a.s->notices == 1 && !strncmp(a.s->notice, "The password could not be set.", 30), "no key can be made: shut for all, and he is told", a.s->notice); c.s->joins = 0; c.join(a.ip, 1); run(1); is(!c.s->joins && !a.s->n_in, "nobody gets in"); c.s->typed = 2; run(0.1); out(a); a.s->no_key = 0; run(0.1);
    /* .. also when somebody else becomes its host */
    make(a, L"wolf"); a.person(0, a.ip); a.w32(SELF, 0); run(0.4); c.s->joins = 0; c.join(a.ip, 1); until([&] { return c.s->field; }); types(c, L"wolf"); is(until([&] { return c.s->joins == 1; }) >= 0, "(another room, he is let in)"); loss = 100; uint8_t nr[16]; memcpy(nr, a.s->number, 16); room(c, a); c.w32(SELF, 2); c.person(0, a.ip); c.person(2, c.ip); run(0.3);
    out(a); c.person(0, 0); c.s->host = 1; c.s->host_ip = c.ip; c.s->notices = 0; run(0.3); loss = 0; is(c.locked() && c.s->gate_locked && !memcmp(nr, c.s->number, 16) && !c.s->notices, "the host leaves at once, no packet came through: the next one knows number and password");
    room(b, c); b.w32(SELF, 1); c.person(1, b.ip); b.person(2, c.ip); b.person(1, b.ip); b.s->notices = 0; run(2.5); out(c); b.person(2, 0); b.s->host = 1; b.s->host_ip = b.ip; run(0.4); is(b.locked() && b.s->gate_locked && b.s->notices == 1 && !strncmp(b.s->notice, "You are the host now, but", 25), "one becomes the host who does not know the password: shut for all, and he is told", b.s->notice); out(b); run(0.2);

    is(!bytes_with_word, "the word is in no packet"); int found = 0; for (Pc& p : P) found += p.find("WOLF", L"WOLF") + p.find("wolf", L"wolf"); is(!found, "the word is nowhere in the game's memory"); printf("     %d packets\n", sent);
    printf(bad ? "%d BAD\n" : "all good\n", bad); fflush(stdout); _exit(bad != 0);
}
