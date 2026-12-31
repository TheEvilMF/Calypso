// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A room's door without the game (src/tm_door_word.cpp): the key, and what the host answers. door_test.py builds and runs it. */
#include <chrono>
#include <cstdio>
#include <cstring>
#include "../../src/tm_door_word.h"
#include "np_vlan.h"
static int bad; static void is(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "BAD ", what); bad += !ok; }
static bool hex(const uint8_t* b, const char* s) { for (; *s; s += 2, b++) { unsigned v; sscanf(s, "%2x", &v); if (v != *b) return false; } return true; }
constexpr uint32_t HOST = 0x0A4D0101, A = 0x0A4D0102, B = 0x0A4D0103;
int main()
{
    uint8_t o[64], n[16], m[32], arg = 99;
    is(tm_door_derive("passwd", 6, "salt", 4, 1, o, 64) && hex(o, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783"), "RFC 7914, 11: passwd, salt, 1 round");
    is(tm_door_derive("Password", 8, "NaCl", 4, 80000, o, 64) && hex(o, "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56a1d425a1225833549adb841b51c9b3176a272bdebba1d078478f62b397f33c8d"), "RFC 7914, 11: Password, NaCl, 80000 rounds");
    is(tm_door_word(L"  wolf 7 ") == "WOLF 7" && tm_door_word(L"   ").empty() && tm_door_word(L"\u00e9A") == "\xc3\xa9" "A", "a word: blanks at its ends go, small letters are capitals, blanks alone are none");

    {      /* the same on every PC, Windows or Linux (Wine, tests/door/wine.sh): the numbers are from Python's hashlib and hmac */
        TmRoomId r; TmRoomKey k; uint8_t q[16]; for (int i = 0; i < 16; i++) { r[i] = (uint8_t)i; q[i] = (uint8_t)(100 + i); } const auto t0 = std::chrono::steady_clock::now(); const bool made = tm_door_key("WOLF 7", r, k); const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        is(made && hex(k.data(), "72e91ff665745029b404f661587514c109cad8ec6c6f0cdfc382613cbbc7a16b"), "WOLF 7 in room 000102..0f: its key"); is(tm_door_mac(k, q, A, HOST, m) && hex(m, "c8ed594fa7db5e1a1d2c67e53ce1d196892c23e85917a2694b011bc20957512e"), ".. and a guest's proof"); printf("     a key takes %.2f s\n", s); is(s < 3, "not longer than somebody waits for it"); }
    TmRoomId id, id2; tm_door_random(id.data(), 16); tm_door_random(id2.data(), 16); TmRoomKey right, wrong, other; tm_door_key("WOLF", id, right); tm_door_key("BEAR", id, wrong); tm_door_key("WOLF", id2, other);
    is(id != id2 && right != wrong && right != other, "another word or another room is another key");
    TmDoor d; d.begin(id, true); int64_t t = 1000;
    is(d.hello(A, 1, t, n, arg) == TmDoor::NOTHING, "no answer before the key is made"); d.key = right; d.ready = true;
    is(d.hello(A, 1, t, n, arg) == TmDoor::CHALLENGE && arg == 1 && !d.let_in(A, t), "he is asked, and is not in yet");
    uint8_t n2[16]; d.hello(A, 1, t + 300, n2, arg); is(!memcmp(n, n2, 16), "the same question again: the same number"); uint8_t nb[16]; d.hello(B, 1, t, nb, arg); is(memcmp(n, nb, 16) != 0, "somebody else: another number");
    tm_door_mac(right, n, A, HOST, m); is(d.proof(B, HOST, 1, n, m, t, arg) == TmDoor::NOTHING && !d.let_in(B, t), "somebody else with his proof: nothing");
    uint8_t mb[32]; tm_door_mac(right, nb, A, HOST, mb); is(d.proof(B, HOST, 1, nb, mb, t, arg) == TmDoor::ANSWER && arg == NP_D_WRONG, "a proof made for another address is wrong");
    is(d.proof(A, HOST, 1, n, m, t, arg) == TmDoor::ANSWER && arg == NP_D_COME && d.let_in(A, t + 59000) && !d.let_in(A, t + 61000), "the right word: in, for a minute");
    is(d.proof(A, HOST, 1, n, m, t + 400, arg) == TmDoor::ANSWER && arg == NP_D_COME, "his answer got lost: the same one"); is(d.proof(A, HOST, 2, n, m, t, arg) == TmDoor::NOTHING, "a used number: nothing");
    d.keep(A, t, t + 500000); is(d.let_in(A, t + 400000) && d.in(t + 400000).size() == 1 && d.in(t + 400000)[0] == 0x0102, "who sits in the room stays let in"); is(!d.let_in(B, t), "the other one still is not");

    d.begin(id, true); d.key = right; d.ready = true; uint32_t ask = 10; int tries = 0;
    for (; tries < 9; tries++) { if (d.hello(A, ++ask, t, n, arg) != TmDoor::CHALLENGE) break; tm_door_mac(wrong, n, A, HOST, m); d.proof(A, HOST, ask, n, m, t, arg); if (arg != NP_D_WRONG) break; d.proof(A, HOST, ask, n, m, t, arg); }
    is(tries == 5 && arg == NP_D_WAIT, "five wrong words, repeated packets do not count, then he waits"); is(d.hello(A, ++ask, t + 29000, n, arg) == TmDoor::ANSWER && arg == NP_D_WAIT && d.hello(A, ask, t + 31000, n, arg) == TmDoor::CHALLENGE, ".. for 30 seconds");
    is(d.hello(B, 5, t, n, arg) == TmDoor::CHALLENGE, "the others do not wait with him"); tm_door_mac(right, n, B, HOST, m); is(d.proof(B, HOST, 5, n, m, t + 61000, arg) == TmDoor::NOTHING, "a number is good for a minute");

    d.begin(id, true); d.key = right; d.ready = true; d.keep(0x0A4D0909, t, t + 100000); for (uint32_t i = 0; i < 31; i++) { const uint32_t ip = 0x0A4D0200 + i; d.hello(ip, 1, t, n, arg); tm_door_mac(wrong, n, ip, HOST, m); d.proof(ip, HOST, 1, n, m, t, arg); }
    is(d.hello(A, 1, t, n, arg) == TmDoor::ANSWER && arg == NP_D_WAIT && d.hello(0x0A4D0909, 1, t, n, arg) == TmDoor::CHALLENGE, "31 wrong words in a minute: everybody waits who is not in");
    for (uint32_t i = 0; i < 200; i++) d.hello(0x0A4D0300 + i, 1, t + 40000, n, arg); is(d.peers.size() <= TmDoor::MOST && d.let_in(0x0A4D0909, t + 40000), "many who only ask do not push out who is in");

    d.begin(id, true); d.key = right; d.ready = true; d.keep(A, t, t + 100000); d.kick(A); is(!d.let_in(A, t) && d.in(t).empty() && d.hello(A, 1, t, n, arg) == TmDoor::ANSWER && arg == NP_D_OUT && d.proof(A, HOST, 1, n, m, t, arg) == TmDoor::ANSWER && arg == NP_D_OUT, "thrown out: also with the right word");
    d.keep(A, t, t + 100000); is(!d.let_in(A, t), ".. whatever stands on the list");
    d.begin(id, false); is(d.hello(A, 1, t, n, arg) == TmDoor::CHALLENGE && !arg && d.let_in(A, t), "an open room: everybody"); d.kick(A); is(!d.let_in(A, t) && d.let_in(B, t), ".. but who was thrown out");
    printf(bad ? "%d BAD\n" : "all good\n", bad); return bad != 0;
}
