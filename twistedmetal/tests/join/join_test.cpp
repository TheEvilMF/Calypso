// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The line in front of a room (src/tm_join.cpp) without the game: when somebody who wants in is given up, by himself and by the host. join_test.py builds and runs it. */
#include "game.h"
#include "tm_join.cpp"
struct Said { uint32_t to; uint8_t kind, arg, n; uint32_t ask; }; static std::vector<Said> s_said; static np_vlan_side_fn s_fn; static bool s_own_ = true; static int s_door;
extern "C" {
int  np_vlan_on(void) { return 1; }
int  np_vlan_quality(const uint8_t*, np_vlan_quality_t* q) { *q = { 2, 5, 20, 1, 0 }; return 1; }
int  np_vlan_side(const uint8_t ip[4], const void* d, uint32_t n) { const uint8_t* b = (const uint8_t*)d; s_said.push_back({ (uint32_t)ip[0] << 24 | (uint32_t)ip[1] << 16 | (uint32_t)ip[2] << 8 | ip[3], b[2], b[3], (uint8_t)(n > NP_SIDE_HEAD ? b[NP_SIDE_HEAD] : 0), np_side_ask(b) }); return 1; }
void np_vlan_side_to(uint8_t, np_vlan_side_fn fn) { s_fn = fn; }
void np_vlan_look(const uint8_t*) {}
}
void tm_notice(const char*) {}
bool tm_net_own() { return s_own_; }
bool tm_watches_pc(uint32_t) { return false; }
int  tm_door_says(uint32_t) { return s_door; }

constexpr uint32_t HOST = 0x0A4D0101u, HE = 0x0A4D0202u, PAGE = 0x01B00000u, STATE = 0x0156CF24u, NUMBER = 0x0156CF30u, CONN = 0x01B80000u;
static int said(uint8_t kind) { int n = 0; for (const Said& s : s_said) n += s.kind == kind; return n; }
static void hears(uint32_t from, uint8_t kind, uint8_t arg, uint32_t ask, uint8_t n = 0) { uint8_t b[NP_SIDE_HEAD + 4]; *np_side_head(b, NP_VLAN_JOIN, kind, arg, ask) = n; const uint8_t ip[4] = { (uint8_t)(from >> 24), (uint8_t)(from >> 16), (uint8_t)(from >> 8), (uint8_t)from }; s_fn(ip, b, sizeof b); }
/* one frame of the guest. step: of the box, -9: another page is up */
static void frame(int step, double ms = 1000.0 / 240) { static double rest; rest += ms; s_now += (int64_t)rest; rest -= (int64_t)rest; tm_join_frame(&ctx, 1); if (step != -9) tm_join_box(&ctx, PAGE, (uint32_t)step); }
static void starts() { frame(0); s_said.clear(); vm_write32(STATE, 0); vm_write32(TARGET_IP, HOST); for (int i = 0; i < 3; i++) frame(1); hears(HOST, NP_J_ANSWER, NP_J_COME, s_mine.ask); frame(1); vm_write32(STATE, 1); for (int i = 0; i < 60; i++) frame(2); }
static void in_room() { vm_write32(STATE, 3); vm_write8(SEATS + 4 * 2, 2); vm_write32(NUMBER, 2); }
static void out_of_it() { vm_write32(STATE, 0); vm_write8(SEATS + 4 * 2, 0xFF); for (int i = 0; i < 400; i++) frame(-9, 10); }
/* the host: his library's row of the one who comes */
static void row(uint32_t state) { std::lock_guard<std::mutex> g(s_lock); s_nrows = 3; memset(s_rows, 0, sizeof s_rows); s_rows[1] = { state, 0, state >= 3 ? CONN : 0, HE }; s_drop.clear(); vm_write32(CONN, 0x1B); vm_write32(CONN + 0x54, 20000); }
static bool ended() { std::lock_guard<std::mutex> g(s_lock); return !s_drop.empty() || vm_read32(CONN + 0x54) == 1; }
static void asks(uint32_t ask, uint8_t arg, int frames = 20) { for (int i = 0; i < frames; i++) { if (i % 18 == 0) hears(HE, NP_J_WANT, arg, ask); frame(-9, 16.7); } }
static uint8_t answer() { for (size_t i = s_said.size(); i--;) if (s_said[i].kind == NP_J_ANSWER) return s_said[i].arg; return 0; }

int main()
{
    game_starts(); for (uint32_t c = 0; c < 17; c++) vm_write8(SEATS + 4 * c, 0xFF); tm_join_hook();
    /* the guest */
    starts(); is(said(NP_J_WANT) >= 1 && !said(NP_J_LEAVE), "he asks, is called, joins"); for (int i = 0; i < 120; i++) frame(-9); is(!said(NP_J_LEAVE), "240 fps, another page for half a second while he joins: he stays"); in_room(); frame(-9); for (int i = 0; i < 600; i++) frame(-9); is(!said(NP_J_LEAVE), ".. and is in"); out_of_it();
    starts(); frame(-9, 5000); for (int i = 0; i < 5; i++) frame(2); is(!said(NP_J_LEAVE), "one frame takes 5 s: he stays"); for (int i = 0; i < 240; i++) frame(-9); is(!said(NP_J_LEAVE), "the box is gone for a second: not yet"); for (int i = 0; i < 480; i++) frame(-9); is(said(NP_J_LEAVE) == 3, "for longer: he says so, three times", std::to_string(said(NP_J_LEAVE))); out_of_it();
    starts(); frame(-1); frame(-1); frame(-1); is(said(NP_J_LEAVE) == 1, "BACK: at once"); for (int i = 0; i < 100; i++) frame(0); is(said(NP_J_LEAVE) == 3, ".. three times"); const uint32_t old = s_mine.ask; starts(); is(s_mine.ask != old, "the next try has a new number"); out_of_it();
    { frame(0); vm_write32(TARGET_IP, HOST); frame(1); frame(1); hears(HOST, NP_J_ANSWER, NP_J_WAIT, s_mine.ask, 3); frame(1); const uint32_t a = s_mine.ask; for (int i = 0; i < 5; i++) frame(-9); frame(1); is(s_mine.ask == a, "five frames without the box: the same try, he keeps his place in the line"); vm_write32(TARGET_IP, HOST + 1); frame(1); is(s_mine.ask != a, "another host: another try"); } out_of_it();
    { starts(); s_said.clear(); for (int i = 0; i < 100; i++) frame(2); bool all = said(NP_J_WANT) > 0; for (const Said& s : s_said) all &= s.kind != NP_J_WANT || s.arg == 2; is(all, "whoever has been called says so"); } out_of_it();
    /* he has a place: the box may close only when the host's word about the room is here (0x016084C0), or the page is the one for a new room */
    { const uint32_t WORD = 0x016084C0u; const auto stays = [&](double ms) { s_now += (int64_t)ms; return tm_join_box(&ctx, PAGE, 3); }; const uint32_t had = vm_read32(WORD); starts(); vm_write32(WORD, 2); in_room(); is(!stays(4), "a place, and the word was here first: the title goes on"); out_of_it();
      starts(); vm_write32(WORD, 0); is(!stays(4), "no place yet: the title waits by itself"); in_room(); bool all = true; for (int i = 0; i < 60; i++) all &= stays(16.7); is(all, "a place and no word for a second: the box stays"); vm_write32(WORD, 9); is(!stays(4), ".. the word is here (a match runs): the title goes on"); out_of_it();
      starts(); vm_write32(WORD, 0); in_room(); int n = 0; while (n < 2000 && stays(16.7)) n++; is(n > 500 && n < 700, "the word never comes: after 10 s the title goes on"); out_of_it();
      starts(); vm_write32(WORD, 0); in_room(); stays(4); is(stays(30000), "one frame takes 30 s: that is not the host's fault, the box stays"); vm_write32(STATE, 0); is(!stays(4), "the connection has ended meanwhile: the title says so"); out_of_it(); vm_write32(WORD, had); }

    /* the host */
    vm_write32(STATE, 3); vm_write32(NUMBER, 0); vm_write8(SEATS, 0); vm_write8(ROOM_MAX, 17); for (uint32_t i = 0; i < 17; i++) vm_write8(OWNER + i, i ? 0xFF : 0); s_own_ = true; row(0); s_said.clear();
    asks(7, 0); is(answer() == NP_J_COME, "somebody asks: he is called"); row(2); asks(7, 2); is(!ended(), "he connects");
    s_own_ = false; frame(-9, 16.7); s_own_ = true; asks(7, 2); is(!ended() && answer() == NP_J_COME, "one frame in which nobody is known as the host: he goes on", ended() ? "his connection was ended" : "");
    row(3); s_own_ = false; frame(-9, 5000); for (int i = 0; i < 60; i++) frame(-9, 16.7); s_own_ = true; asks(7, 2); is(!ended(), "a long frame and a second of it: he goes on"); s_own_ = false; hears(HE, NP_J_LEAVE, 0, 7); frame(-9, 16.7); is(!ended(), "he goes back in such a frame .."); s_own_ = true; frame(-9, 16.7); is(ended(), ".. and that is not forgotten");
    row(0); asks(8, 0); row(3); asks(8, 2); is(!ended(), "he comes anew and connects"); asks(9, 0, 3); is(ended(), "a new number of one who is known: his old connection ends"); row(0); asks(9, 0, 200); is(answer() == NP_J_COME, ".. and he is called");
    row(3); s_own_ = false; for (int i = 0; i < 150; i++) frame(-9, 16.7); is(s_comers.empty(), "no host for more than 1.5 s: the list is empty"); s_own_ = true; asks(9, 2); is(!ended(), "the list is lost, but he says that he has been called: he goes on"); is(s_comers.size() == 1 && s_comers[0].come, ".. and is counted");
    s_own_ = false; for (int i = 0; i < 150; i++) frame(-9, 16.7); s_own_ = true; row(3); asks(11, 0, 3); is(ended(), "nobody knows him, he has not been called, and there is a connection of his: his program was started again, the old one ends"); s_door = 2; s_said.clear(); asks(12, 0, 3); is(answer() == NP_J_OUT, "the door comes first"); s_door = 0;
    /* two on the way: number 1 came first, number 2 waits for him. The bench's room is open (2: the room) */
    s_door = 0; constexpr uint32_t SHE = 0x0A4D0303u, CONN2 = CONN + 0x400u; vm_write32(STATE, 3); vm_write32(DOES, 2);
    const auto two = [&](uint32_t one, uint32_t other) { row(one); std::lock_guard<std::mutex> g(s_lock); s_rows[1].order = 5; s_rows[2] = { other, 0, other >= 3 ? CONN2 : 0, SHE }; s_rows[2].order = 6; vm_write32(CONN2, 0x1B); vm_write32(CONN2 + 0x54, 20000); };
    const auto both = [&](uint32_t a, uint32_t b, int frames, bool he) { for (int i = 0; i < frames; i++) { if (i % 18 == 0) { if (he) hears(HE, NP_J_WANT, 2, a); hears(SHE, NP_J_WANT, 2, b); } frame(-9, 16.7); } };
    const auto she_ends = [] { return vm_read32(CONN2 + 0x54) == 1; }; const auto fresh = [&] { s_own_ = false; for (int i = 0; i < 150; i++) frame(-9, 16.7); s_own_ = true; row(0); frame(-9, 16.7); };
    fresh(); both(20, 21, 30, true); two(3, 3); both(20, 21, 170, true); is(!ended(), "two on the way, the first says something and gets no place for 2.8 s: he stays"); both(20, 21, 280, true); is(ended() && !she_ends(), ".. for more than 6 s: he ends, she goes on");
    row(0); { std::lock_guard<std::mutex> g(s_lock); s_rows[2] = { 3, 0, CONN2, SHE }; } both(20, 21, 700, true); is(!she_ends(), "nobody waits behind her: she has all the time");
    fresh(); both(22, 23, 30, true); two(3, 3); vm_write32(DOES, 6); both(22, 23, 700, true); is(!ended() && !she_ends(), "the host's match loads: nobody gets a place, nobody ends"); vm_write32(DOES, 2);
    fresh(); both(24, 25, 30, true); two(3, 3); both(24, 25, 100, false); is(!ended(), "the first has been silent for 1.7 s: he stays"); both(24, 25, 100, false); is(ended() && !she_ends(), ".. for more than 3 s: he ends, she goes on");
    fresh(); both(26, 27, 30, true); two(2, 3); both(26, 27, 200, false); is(ended() && !she_ends(), "the same when his connection does not stand yet");
    fresh(); both(28, 29, 30, true); two(3, 3); s_now += 8000; both(28, 29, 60, true); is(!ended() && !she_ends(), "the host's PC stands still for 8 s: both stay");
    vm_write8(SEATS + 4, 1); both(28, 29, 700, false); is(!ended(), "he has his place and says nothing more: that is as it should be"); vm_write8(SEATS + 4, 0xFF);
    /* a room for 16 (ROOM_MAX 17, the last one is the truck's): 16 people sit in it, a 17th comes */
    { const auto sit = [](uint32_t n) { for (uint32_t i = 0; i < 17; i++) vm_write8(OWNER + i, i < n ? (uint8_t)i : 0xFF); }; const auto comes = [&](uint32_t ask, uint8_t arg) { fresh(); s_said.clear(); asks(ask, arg); return answer(); };
      vm_write8(ROOM_MAX, 17); sit(16); is(comes(40, 0) == NP_J_FULL, "16 of 16: the 17th hears that the room is full"); is(comes(41, 1) == NP_J_FULL, ".. also with the word for watching that 1.1.8 knew"); sit(15); is(comes(42, 0) == NP_J_COME, "15 of 16: he is called"); is(comes(43, 1) == NP_J_COME, ".. the same with that word");
      row(0); fresh(); s_said.clear(); for (int i = 0; i < 20; i++) { if (i % 18 == 0) { hears(HE, NP_J_WANT, 0, 44); hears(SHE, NP_J_WANT, 1, 45); } frame(-9, 16.7); } int come = 0; for (const Said& x : s_said) come += x.kind == NP_J_ANSWER && x.arg == NP_J_COME && x.to == SHE; is(!come && answer() != NP_J_FULL, "one place, two come: the second waits, nobody is let in beyond 16"); sit(1); }
    printf(bad ? "%d BAD\n" : "all good\n", bad); return bad != 0;
}
