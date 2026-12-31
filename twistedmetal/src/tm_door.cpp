// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The door of a room: its password, and whom the host has thrown out. BCUS98106 1.06.
 *
 * The title has a row PASSWORD where a room is made, a page BOOT PLAYER in the room and in the pause menu, and the record that throws somebody out (0x13). All three are locked in its LAN mode; its password would go
 * out in clear. Here they are opened. The password is ours: a field of our own (tm_ask.h), a key made of it (tm_door_word.h), side packets 'D' between guest and host (np_vlan.h), and np_vlan's gate, behind which
 * the title of the host does not hear who was not let in. The word is wiped as soon as the key is made: it is in no file, no line of the log, not in the game's memory, and the server never hears of it.
 * The kick is the title's record, then the gate, then the end of his connection; that he does not come back under another name is the server's part (np_vlan_kick: it knows the PCs).
 * A room that was given a word never opens without one: the word is forgotten only where it is certain that he has given that room up (tm_door_lobby, tm_door_join), and a room whose key is not there lets nobody in; its host is told.
 * Who takes a room over has its number and its key from the time he came in, so the room keeps its password and the server its list.
 * Tests, our own builds only: TM_DOOR=0 (the door stands open), TM_DOOR_CHEAT=1 (joins without asking), TM_DOOR_WORD (what the field holds when it opens, tm_ask.cpp).
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "tm_guest.h"
#include "np_vlan.h"
#include "tm_ask.h"
#include "tm_door.h"
#include "tm_door_word.h"
#include "tm_online.h"
#include "tm_eighteen.h"
#include "tm_test_env.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
void tm_notice(const char* text);                                      /* tm_notice.cpp */
bool tm_lobby_join(ppu_context* ctx, uint32_t page, uint32_t ip);      /* tm_lobby.cpp */

namespace {
constexpr uint32_t STATE = 0x0156CF24u /* 3 and more: in a room (tm_online.cpp) */, TYPE = 0x0156CF08u /* 1 LAN: our rooms */, NUMBER = 0x0156CF30u, STEP = 0x01652074u /* the room's page: 0 it is being made, 1 and 2 it is open, 3 the match begins */, THROWN = 0x0156CF0Eu /* the host's record has come */, LEFT = 0x0165152Cu /* the list tells him why he is there again; + 1: the host threw him out */,
    CLIENTS = TM_AT_CLIENTS, CLIENT = 0xE8u, PEOPLE = TM_PLACES /* records of PCs; the title's page for the kick has a line for each */, SEATS = TM_AT_PLACES_OF, PLAYERS = 0x01695380u, PLAYER = 0x200u, MASK_PC = 0x01220AD0u, MASK_PLACE = 0x01220AD4u /* whom the title throws out with its next records */, SOUNDS = 0x00F58BBCu;
constexpr uint32_t ROOM = 0x00D06098u /* UiGameRoom */, TABS = 0x1F8u, ROWS = 0x234u, BUSY = 0x50u, KICK_TAB = 6u, KICK_PAUSE = 3u, POPUP_LINES = TM_KICK_LINES;
constexpr uint32_t TEXTS = 0x00EEE800u;      /* ..EEE87F unused, see tm_pc_options.cpp: a tab keeps the address of its name */
const char* const KICKED_OUT = "The host kicked you.\n\nPick another game.";
const char* const NO_KEY = "The password could not be set.\n\nNobody can join. Make a new room.", * const NOT_KNOWN = "You are the host now, but this PC does not know the room's password.\n\nNobody new can join.";
int64_t ms() { using namespace std::chrono; return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); }
int64_t s_shown;      /* ms, but no picture counts for more than 100 of them: whether a page is still up is asked of this one. A single long picture (1.7 s, seen) closed the field in the middle of the word and forgot it */
uint32_t put(uint32_t at, const char* s) { uint32_t i = 0; do vm_write8(at + i, (uint8_t)s[i]); while (s[i++]); return at; }
uint32_t put16(uint32_t at, const char* s) { uint32_t i = 0; do vm_write16(at + 2 * i, (uint8_t)s[i]); while (s[i++]); return at; }
bool on_top(uint32_t page) { const uint32_t g = vm_read32(0x00F52404u), n = g ? vm_read32(g + 0x12Cu + 0x2A10u) : 0; return n && n < 10u && vm_read32(g + 0x12Cu + 0x10u + 4u * n) == page; }      /* the title's pages lie on each other (leave_room, tm_online.cpp) */
bool lan() { return np_vlan_on() && vm_read32(TYPE) == 1u; }
uint32_t number(const uint8_t ip[4]) { return (uint32_t)ip[0] << 24 | (uint32_t)ip[1] << 16 | (uint32_t)ip[2] << 8 | ip[3]; }
struct Bytes { uint8_t b[4]; explicit Bytes(uint32_t ip) : b{ (uint8_t)(ip >> 24), (uint8_t)(ip >> 16), (uint8_t)(ip >> 8), (uint8_t)ip } {} };
void log(uint32_t ip, const char* what) { fprintf(stderr, "[door] 10.77.%u.%u: %s\n", ip >> 8 & 255, ip & 255, what); fflush(stderr); }
uint32_t client_ip(uint32_t c)      /* 0: nobody has this number, or his address is none of ours */
{
    const uint32_t row = CLIENTS + c * CLIENT; if ((int32_t)vm_read32(row) < 0) return 0; char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(row + 0x10u + k); s[16] = 0; unsigned n[4]; char more;
    return sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) == 4 && n[0] == 10 && n[1] == 77 && n[2] < 256 && n[3] < 256 ? n[0] << 24 | n[1] << 16 | n[2] << 8 | n[3] : 0;
}
bool test_open() { static const bool v = [] { const char* e = tm_test_env("TM_DOOR"); return e && e[0] == '0'; }(); return v; }
bool test_cheat() { static const bool v = tm_test_env("TM_DOOR_CHEAT") != nullptr; return v; }

/* ---- packets: the network's thread puts them here ---- */
struct Packet { uint32_t ip, ask, len; uint8_t kind, arg, b[48]; };
std::mutex s_ear; std::vector<Packet> s_heard;
void heard(const uint8_t ip[4], const void* data, uint32_t len)
{
    static const uint8_t most[6] = { 0, 0, 32, 48, 16, 16 }; const uint8_t* const b = (const uint8_t*)data; if (len < NP_SIDE_HEAD || b[1] != NP_SIDE_VERSION || b[2] < NP_D_HELLO || b[2] > NP_D_KICKED || len < NP_SIDE_HEAD + (uint32_t)most[b[2]]) return;
    Packet p{ number(ip), np_side_ask(b), most[b[2]], b[2], b[3], {} }; memcpy(p.b, b + NP_SIDE_HEAD, most[b[2]]); std::lock_guard<std::mutex> g(s_ear); if (s_heard.size() < 256) s_heard.push_back(p);
}
void say(uint32_t ip, uint8_t kind, uint8_t arg, uint32_t ask, const void* a = nullptr, uint32_t an = 0, const void* b = nullptr, uint32_t bn = 0)
{
    uint8_t d[NP_SIDE_HEAD + 48] = {}; uint8_t* p = np_side_head(d, NP_VLAN_DOOR, kind, arg, ask); if (an) memcpy(p, a, an); if (bn) memcpy(p + an, b, bn); np_vlan_side(Bytes(ip).b, d, NP_SIDE_HEAD + an + bn);
}

/* ---- keys: made on a thread of their own ---- */
struct Job { std::string word; TmRoomId room{}; TmRoomKey key{}; std::atomic<int> done{ 0 }; };      /* 1 there, -1 it does not work on this PC */
typedef std::shared_ptr<Job> JobP;
JobP make_key(std::string& word, const TmRoomId& room)      /* takes the word */
{
    auto j = std::make_shared<Job>(); j->word = word; tm_wipe(word); j->room = room;
    std::thread([j] { const bool ok = tm_door_key(j->word, j->room, j->key); tm_wipe(j->word); if (!ok) { fprintf(stderr, "[door] no key: Windows does not make one\n"); fflush(stderr); } j->done = ok ? 1 : -1; }).detach(); return j;
}
struct Known { TmRoomId room; TmRoomKey key; }; std::vector<Known> s_known;      /* of rooms this PC was in: who comes back does not write the word again */
const TmRoomKey* known(const TmRoomId& r) { for (const Known& k : s_known) if (k.room == r) return &k.key; return nullptr; }
void remember(const TmRoomId& r, const TmRoomKey& k) { s_known.erase(std::remove_if(s_known.begin(), s_known.end(), [&](const Known& o) { return o.room == r; }), s_known.end()); if (s_known.size() >= 8) s_known.erase(s_known.begin()); s_known.push_back({ r, k }); }
struct { uint32_t ip = 0; bool locked = false; Known what; } s_came;      /* the last door that let him in: he knows the room before he is in it */
uint32_t dice() { uint32_t v = 0; tm_door_random(&v, 4); return v ? v : 1u; }

/* ---- the room this player makes ---- */
enum Field { NONE, MAKING, ASKED }; Field s_field;      /* whose text field it is */
struct { bool page, locked, drawn; int64_t seen, draw; TmRoomId room; JobP job; } s_make;      /* page: he has been on the page where one is made, and has not left it for good since; seen: it was drawn */
void make_new() { s_make = {}; s_make.page = s_make.drawn = true; tm_door_random(s_make.room.data(), 16); }

/* ---- the room this player is in ---- */
struct { bool in, known, sure /* the host has said its number himself */, locked, has_key; TmRoomId room; TmRoomKey key; bool foreign; int64_t asked, own_since; uint32_t ask; int own; bool thrown_told, no_key_told; int64_t thrown, goes /* not before then does he try to leave again */; int title_knows /* that he is thrown out: 1 from the host's record, 2 from us */; uint32_t host /* the last one who was not this player */; } s_room;
TmDoor s_door; bool s_ours; JobP s_job;      /* we stand at the door ourselves */
struct Out { uint32_t ip; int64_t at, said, ended; int saids; bool shut; }; std::vector<Out> s_out;
std::vector<uint16_t> s_gate_in, s_gate_out; bool s_gate_locked;
void gate(bool locked, std::vector<uint16_t> in, std::vector<uint16_t> out)
{
    std::sort(in.begin(), in.end()); std::sort(out.begin(), out.end()); if (locked == s_gate_locked && in == s_gate_in && out == s_gate_out) return;
    s_gate_locked = locked; s_gate_in.swap(in); s_gate_out.swap(out); np_vlan_door(locked, s_gate_in.data(), (int)std::min<size_t>(s_gate_in.size(), 32), s_gate_out.data(), (int)std::min<size_t>(s_gate_out.size(), 64));
}
void tell_server(bool none = false)
{
    uint8_t ip[64][4]; int n = 0; for (const Out& o : s_out) if (o.shut && n < 64) memcpy(ip[n++], Bytes(o.ip).b, 4); np_vlan_kick(none ? nullptr : s_room.room.data(), ip, none ? 0 : n);
}
void not_ours() { if (s_ours) { gate(false, {}, {}); tell_server(true); } s_ours = false; s_out.clear(); }
void leave()      /* he is in no room any more */
{
    not_ours(); if (s_room.title_knows == 2) vm_write8(THROWN, 0);      /* it would throw him out of the next room, too: only the start of its network takes it back */
    if (s_room.in) { fprintf(stderr, "[door] out of the room\n"); fflush(stderr); }
    s_room = {}; s_door = {}; s_job.reset();
}
void word_taken()      /* our field on the page where a room is made: has he written something? */
{
    std::wstring w; const int is = tm_ask_text_state(w); if (is) { tm_ask_text_close(); s_field = NONE; }
    if (is == 1) { std::string word = tm_door_word(w); s_make.locked = !word.empty(); s_make.job.reset(); tm_door_random(s_make.room.data(), 16); if (s_make.locked) s_make.job = make_key(word, s_make.room); s_make.draw = 0; fprintf(stderr, "[door] the new room %s\n", s_make.locked ? "gets a password" : "has no password"); fflush(stderr); }
    tm_wipe(w);
}
void take_door(int64_t t)      /* this player is the host now: of the room he has made, or of one that he was in as a guest */
{
    const bool made = s_make.page && !s_room.foreign; s_ours = true; s_job.reset(); if (made && s_field == MAKING) word_taken();
    if (made) { s_room.known = true; s_room.room = s_make.room; s_room.locked = s_make.locked; s_job = s_make.job; s_make = {}; }
    else if (!s_room.known) { s_room.known = true; s_room.locked = false; tm_door_random(s_room.room.data(), 16); }
    if (test_open()) s_room.locked = false; s_door.begin(s_room.room, s_room.locked); if (s_room.has_key) { s_door.key = s_room.key; s_door.ready = true; }
    for (uint32_t c = 0; c < PEOPLE; c++) if (const uint32_t ip = c == vm_read32(NUMBER) ? 0 : client_ip(c)) s_door.keep(ip, t, t + 120000);      /* nobody who sits in the room is thrown out by it */
    fprintf(stderr, "[door] this player is the host%s: the room is %s%s\n", made ? "" : " now", s_room.locked ? "locked" : "open", test_open() ? " (TM_DOOR=0)" : ""); fflush(stderr); tell_server();
}
void host(int64_t t, const std::vector<Packet>& packets)
{
    if (s_job && s_job->done) { if (s_job->done > 0) { s_door.key = s_room.key = s_job->key; s_room.has_key = s_door.ready = true; remember(s_room.room, s_room.key); } s_job.reset(); }
    if (s_door.locked && !s_door.ready && !s_job && !s_room.no_key_told) { s_room.no_key_told = true; fprintf(stderr, "[door] no key for this room: it stays shut\n"); fflush(stderr); tm_notice(s_room.foreign ? NOT_KNOWN : NO_KEY); }
    uint8_t me_ip[4]; np_vlan_ip(me_ip, 0); const uint32_t me = number(me_ip);
    for (const Packet& p : packets) {
        uint8_t arg = 0, nonce[16]; TmDoor::Say s = TmDoor::NOTHING; if (p.kind == NP_D_HELLO) s = s_door.hello(p.ip, p.ask, t, nonce, arg); else if (p.kind == NP_D_PROOF) s = s_door.proof(p.ip, me, p.ask, p.b, p.b + 16, t, arg); else continue;
        if (s == TmDoor::CHALLENGE) say(p.ip, NP_D_CHALLENGE, arg, p.ask, s_room.room.data(), 16, nonce, 16); if (s != TmDoor::ANSWER) continue;
        say(p.ip, NP_D_ANSWER, arg, p.ask, s_room.room.data(), 16); static uint32_t ip, ask; static uint8_t what; if (p.ip != ip || p.ask != ask || arg != what) { ip = p.ip; ask = p.ask; what = arg; log(ip, arg == NP_D_COME ? "let in" : arg == NP_D_WRONG ? "wrong word" : arg == NP_D_OUT ? "was kicked, stays out" : "must wait"); } }
    for (uint32_t c = 0; c < PEOPLE; c++) if (const uint32_t ip = c == vm_read32(NUMBER) ? 0 : client_ip(c)) if (s_door.let_in(ip, t)) s_door.keep(ip, t, t + 120000);      /* also after he has been in: lines break */
    bool news = false;
    for (Out& o : s_out) {
        bool there = false; for (uint32_t c = 0; c < PEOPLE; c++) if (client_ip(c) == o.ip) there = true;
        if (o.saids < 5 && t >= o.said + 200) { o.said = t; o.saids++; say(o.ip, NP_D_KICKED, 0, 0, s_room.room.data(), 16); }
        if (!o.shut && ((t > o.at + 500 && !vm_read32(MASK_PC)) || t > o.at + 1500)) { o.shut = news = true; }      /* not at once: the title's record wants an answer of his */
        if (there && t > o.at + 2000 && t > o.ended + 1000 && t < o.at + 20000) { o.ended = t; const bool any = tm_net_end(Bytes(o.ip).b); log(o.ip, any ? "still in the room: his connection ends" : "still in the room"); } }
    std::vector<uint16_t> out; for (const Out& o : s_out) if (o.shut) out.push_back((uint16_t)o.ip); if (out.size() > 64) out.erase(out.begin(), out.end() - 64);
    std::vector<uint16_t> in = s_door.locked ? s_door.in(t) : std::vector<uint16_t>(); for (const Out& o : s_out) if (!o.shut && s_door.locked && in.size() < 32) in.push_back((uint16_t)o.ip);
    gate(s_door.locked, in, out); if (news) tell_server();
}
bool kicked(const Packet& p) { return p.kind == NP_D_KICKED && p.ip == s_room.host && s_room.foreign && (!s_room.known || !memcmp(p.b, s_room.room.data(), 16)); }      /* the host's word that this player is out */
void guest(int64_t t, uint32_t at_host, const std::vector<Packet>& packets)      /* the room's number, in case he becomes its host; and whether he was thrown out */
{
    if (!s_room.known && s_came.ip == at_host) { s_room.known = true; s_room.room = s_came.what.room; s_room.locked = s_room.has_key = s_came.locked; s_room.key = s_came.what.key; }
    for (const Packet& p : packets) if (p.ip == at_host) {
        if (p.kind == NP_D_CHALLENGE && p.ask == s_room.ask) {
            TmRoomId id; memcpy(id.data(), p.b, 16); s_room.sure = true; if (s_room.known && s_room.room == id) continue; const TmRoomKey* const k = known(id); s_room.known = true; s_room.room = id; s_room.locked = p.arg != 0; s_room.has_key = k != nullptr; if (k) s_room.key = *k; }      /* locked, and the key is not known here: should he become the host, it stays shut */
        else if (!s_room.thrown && kicked(p)) s_room.thrown = t; }
    if (!s_room.sure && t >= s_room.asked + 2000) { s_room.asked = t; if (!s_room.ask) s_room.ask = dice(); say(at_host, NP_D_HELLO, 0, s_room.ask); }
}
void thrown_out() { if (!s_room.thrown_told) { s_room.thrown_told = true; if (!s_room.thrown) s_room.thrown = ms(); fprintf(stderr, "[door] the host has kicked this player\n"); fflush(stderr); tm_notice(KICKED_OUT); } }
void one_box() { if (lan() && vm_read8(LEFT) && vm_read8(LEFT + 1u)) { vm_write8(LEFT, 0); vm_write8(LEFT + 1u, 0); fprintf(stderr, "[door] the title's own box about it stays away\n"); fflush(stderr); } }      /* the list would show BOOTED FROM GAME under our words */

/* ---- in front of somebody's door ---- */
struct {
    enum { OFF, FIRST /* does the host say which room it is? this PC may have its key */, TYPES, ASKS /* the word is there, a number of the host's is not */, KEY, PROVES } at = OFF;
    uint32_t ip = 0, ask = 0; bool field = false, has = false; int64_t begun = 0, sent = 0, looked = 0, seen = 0; TmRoomId room{}; uint8_t nonce[16]{}, mac[32]{}; TmRoomKey key{}; std::string word; JobP job;
    uint32_t pass = 0; int64_t pass_until = 0;
} s_visit;
void visit_end() { auto& v = s_visit; if (v.at == v.OFF) return; if (s_field == ASKED) { tm_ask_text_close(); s_field = NONE; } tm_wipe(v.word); v.job.reset(); v.at = v.OFF; v.field = false; SecureZeroMemory(v.key.data(), 32); }
void visit_types(const char* line)      /* he writes (again) */
{
    auto& v = s_visit; if (!v.field) { if (!tm_ask_text("PASSWORD", 16, true)) { visit_end(); return; } v.field = true; s_field = ASKED; }
    if (line) tm_ask_text_say(line, false); v.at = v.TYPES;
}
void visit_asks(int64_t t) { auto& v = s_visit; v.ask = dice(); v.has = false; v.begun = t; v.sent = 0; }
void visit(ppu_context* ctx, uint32_t page, int64_t t, const std::vector<Packet>& packets)      /* once a frame while the list is up */
{
    auto& v = s_visit; if (v.at == v.OFF) return; v.seen = s_shown; if (t >= v.looked + 1000) { v.looked = t; np_vlan_look(Bytes(v.ip).b); }
    const auto prove = [&](const TmRoomKey& k) { v.key = k; uint8_t me[4]; np_vlan_ip(me, 0); tm_door_mac(k, v.nonce, number(me), v.ip, v.mac); v.at = v.PROVES; v.begun = t; v.sent = 0; };
    int says = -1;
    for (const Packet& p : packets) if (p.ip == v.ip && p.ask == v.ask) {
        if (p.kind == NP_D_CHALLENGE && !v.has) { v.has = true; memcpy(v.room.data(), p.b, 16); memcpy(v.nonce, p.b + 16, 16); if (!p.arg) says = NP_D_COME; }
        else if (p.kind == NP_D_ANSWER) says = p.arg; }
    std::wstring w; const int typed = v.field ? tm_ask_text_state(w) : 0; if (typed == 2) { tm_wipe(w); visit_end(); return; }
    if (says == NP_D_OUT) { visit_end(); tm_notice(KICKED_OUT); return; }
    if (says == NP_D_COME) {
        const uint32_t ip = v.ip; const bool proved = v.at == v.PROVES; if (proved) remember(v.room, v.key); s_came = { ip, proved, { v.room, v.key } }; fprintf(stderr, "[door] the host lets this player in\n"); fflush(stderr); visit_end();
        v.pass = ip; v.pass_until = t + 2000; if (!tm_lobby_join(ctx, page, ip)) { fprintf(stderr, "[door] the game has left the list\n"); fflush(stderr); } v.pass = 0; return; }
    if (says == NP_D_WAIT) { visit_types("TOO MANY TRIES. WAIT 30 SECONDS."); return; }
    if (says == NP_D_WRONG) { fprintf(stderr, "[door] wrong word\n"); fflush(stderr); visit_types("WRONG PASSWORD"); return; }
    switch (v.at) {
    case v.FIRST: if (v.has) { if (const TmRoomKey* k = known(v.room)) prove(*k); else visit_types(nullptr); } else if (s_known.empty() || t > v.begun + 1000) visit_types(nullptr); break;
    case v.TYPES: if (typed == 1) { v.word = tm_door_word(w); if (v.word.empty()) tm_ask_text_say("", false); else { tm_ask_text_say("CHECKING...", true); v.at = v.ASKS; visit_asks(t); } } break;
    case v.ASKS: if (v.has) { v.job = make_key(v.word, v.room); v.at = v.KEY; } break;
    case v.KEY: if (v.job->done) { const JobP j = v.job; v.job.reset(); if (j->done > 0) prove(j->key); else visit_types("THIS PC CANNOT CHECK A PASSWORD."); } break;
    default: break; }
    tm_wipe(w); if (v.at == v.OFF || v.at == v.KEY || v.at == v.TYPES) return;
    if (v.at != v.FIRST && t > v.begun + 5000) { tm_wipe(v.word); visit_types("NO ANSWER FROM THE HOST."); return; }
    if (t >= v.sent + 300) { v.sent = t; if (v.at == v.PROVES) say(v.ip, NP_D_PROOF, 0, v.ask, v.nonce, 16, v.mac, 32); else say(v.ip, NP_D_HELLO, 0, v.ask); }
}
std::vector<Packet> s_packets;      /* of this frame, for the list's page, which comes later in it */

/* ---- the page GAME ROOM ---- */
void kick_words(Frame& f)      /* the title says Boot, we say Kick: as many letters, so they are changed where they stand. Another language stays as it is */
{
    for (const uint32_t id : { 0x299u, 0x415u, 0x416u }) {
        const uint32_t p = f.call(0x0035AE68u, put(f.local(0), "trans"), id); if (p < 0x10000u || p >= 0xC0000000u) continue;
        bool is = true; for (uint32_t i = 0; i < 4; i++) is &= vm_read16(p + 2u * i) == (uint16_t)"Boot"[i]; if (is) for (uint32_t i = 0; i < 4; i++) vm_write16(p + 2u * i, (uint16_t)"Kick"[i]); }
}
void (*s_page)(ppu_context*), (*s_room_button)(ppu_context*), (*s_record)(ppu_context*), (*s_accept)(ppu_context*), (*s_popup)(ppu_context*);
void sound(ppu_context* ctx) { const auto ok = [](uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }; const uint32_t o = vm_read32(SOUNDS), t = ok(o) ? vm_read32(o) : 0, opd = ok(t) ? vm_read32(t + 0x1Cu) : 0; if (ok(opd)) { Frame f(ctx); f.call(vm_read32(opd), o); } }      /* a chosen row's */
bool can_kick(ppu_context* ctx) { if (!lan() || !s_ours || !tm_net_own()) return false; Frame f(ctx); if (!(f.call(0x002543E8u) & 0xFFu)) return false; for (uint32_t c = 0; c < PEOPLE; c++) if (c != vm_read32(NUMBER) && client_ip(c)) return true; return false; }
void making(ppu_context* ctx, uint32_t page, int64_t t)      /* the room's settings before there is a room: the row PASSWORD */
{
    if (!s_make.page) make_new(); s_make.seen = s_shown; if (s_field == MAKING) word_taken(); Frame f(ctx);
    kick_words(f); const uint32_t list = vm_read32(page + ROWS); static int64_t hint; const bool here = list && vm_read8(list + 0x30u) == 1u; if (!here) hint = 0;      /* the title's help for this row speaks of friends and of capital letters, and writes itself again now and then */
    if (here && vm_read32(page + 0x58u) && t > hint + 300) { hint = t; f.call(0x005DEBC8u, page, put(f.local(0), "_pane_roomSettings"), put(f.local(0x20), "hint_long"), put16(f.local(0x40), "Game Password: Only players who know it can join. Capital or small letters, both work. Leave it empty for an open room."), 0); }
    if (vm_read32(page + 0x58u) && (s_make.locked || s_make.drawn) && t > s_make.draw + 500) {      /* always six: how long the word is, is nobody's business */
        s_make.draw = t; s_make.drawn = s_make.locked; f.call(0x005E4494u, page, 1, f.call(0x0035AE68u, put(f.local(0), "trans"), 0x6Fu), put16(f.local(0x20), s_make.locked ? "******" : ""), put(f.local(0x40), "_pane_roomSettings")); }
}
void kick_tab(ppu_context* ctx, uint32_t page)      /* the title's page BOOT PLAYER; it locks it anew in every picture, before it takes the buttons */
{
    const uint32_t tabs = vm_read32(page + TABS); if (!tabs) return;
    if (!can_kick(ctx)) { if (vm_read8(tabs + 0x4Au) == KICK_TAB) { Frame f(ctx); f.call(0x005D435Cu, tabs, 0); f.call(0x005D43DCu, tabs, 0); } return; }      /* the last guest is gone, and the tab with him: the cursor goes to the first one, not into nothing */
    Frame f(ctx); f.call(0x005D4A18u, tabs, KICK_TAB, 0); static int64_t said; const int64_t t = ms(); if (t < said + 500) return; said = t; kick_words(f);
    f.call(0x005D4DE0u, tabs, KICK_TAB, put16(TEXTS, "KICK PLAYER")); if (vm_read32(page + 0x58u)) f.call(0x005E1874u, page, put(f.local(0), "_gameRoom"), put(f.local(0x20), "btn6"), TEXTS); vm_write32(page + 0x188u, vm_read32(page + 0x16Cu));
}
void page_done(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; s_page(ctx); drain(ctx); if (!lan()) return;
    if (!vm_read32(STEP)) making(ctx, page, ms());
}
void room_button(ppu_context* ctx)      /* a button in the room's page (0x0044DEF4): on the row PASSWORD our field, never the title's keyboard, which would write the word into the room's block */
{
    const uint32_t page = (uint32_t)ctx->gpr[3], tabs = vm_read32(page + TABS), list = vm_read32(page + ROWS);
    if (!lan() || vm_read32(STEP) || vm_read32(page + BUSY) || !tabs || !list || !vm_read8(tabs + 0x49u) || vm_read8(tabs + 0x4Au) != 1u || vm_read8(list + 0x30u) != 1u) { s_room_button(ctx); return; }
    if (s_field == NONE && tm_ask_text("PASSWORD", 16, true)) { s_field = MAKING; sound(ctx); }
}

/* ---- KICK PLAYER: the title's page with everybody's name, and our question behind it ---- */
struct Chosen { uint32_t client, ip, place; std::string name; }; struct { uint32_t popup = 0; int64_t seen = 0; std::vector<Chosen> who; } s_kick;
void accept(ppu_context* ctx)      /* 0x00427694: its OK. On the title's page a line stands on "stays" (1) or "goes" (0) */
{
    const uint32_t popup = (uint32_t)ctx->gpr[3]; if (!lan()) { s_accept(ctx); return; } if (s_kick.popup) return;
    std::vector<Chosen> who; if (can_kick(ctx)) for (uint32_t c = 0; c < PEOPLE; c++) {
        const int8_t place = (int8_t)vm_read8(SEATS + 4u * c); if (place < 0) continue; const uint32_t p = PLAYERS + PLAYER * (uint32_t)place, client = vm_read32(p + 8u); if (!vm_read32(p + 0x170u) || (int8_t)vm_read8(p + 0x17Cu) < 0 || client >= PEOPLE || client == vm_read32(NUMBER)) continue;
        const uint32_t line = vm_read32(popup + POPUP_LINES + 4u * client), value = line ? vm_read32(line + 0x40u) : 0, ip = client_ip(client); if (!value || vm_read8(value + 0x30u) || !ip) continue;
        char name[24]; const uint32_t n = tm_net_name(client, name); who.push_back({ client, ip, (uint32_t)place, std::string(name, n) }); }
    if (who.empty()) { Frame f(ctx); f.call(0x004C5CCCu, popup); return; }
    const std::string ask = who.size() > 1 ? "KICK " + std::to_string(who.size()) + " PLAYERS?" : "KICK " + (who[0].name.empty() ? std::string("THIS PLAYER") : who[0].name) + "?";
    if (tm_ask(ask.c_str())) { s_kick.popup = popup; s_kick.seen = s_shown; s_kick.who = std::move(who); }
}
void popup_frame(ppu_context* ctx)      /* 0x00427788, once a frame while it is up */
{
    const uint32_t popup = (uint32_t)ctx->gpr[3]; s_popup(ctx); if (s_kick.popup != popup) return; drain(ctx); s_kick.seen = s_shown; const int is = tm_ask_state(); if (!is) return;
    tm_ask_close(); const std::vector<Chosen> who = std::move(s_kick.who); s_kick = {}; Frame f(ctx); if (is != 1) { f.call(0x004C5D9Cu, popup); return; }
    if (can_kick(ctx)) for (const Chosen& c : who) if (client_ip(c.client) == c.ip) {      /* the number is still his */
        vm_write32(MASK_PC, vm_read32(MASK_PC) | 1u << c.client); vm_write32(MASK_PLACE, vm_read32(MASK_PLACE) | 1u << c.place); tm_door_kick(Bytes(c.ip).b); }
    f.call(0x004C5CCCu, popup);
}
void record(ppu_context* ctx) { const bool was = vm_read8(THROWN) != 0; s_record(ctx); drain(ctx); if (!was && vm_read8(THROWN) && lan()) { s_room.title_knows = 1; thrown_out(); } }      /* 0x00276608: the host's record */
}   // namespace

void tm_door_hook(void)
{
    const auto on = [](uint32_t a, void (*&was)(ppu_context*), void (*fn)(ppu_context*)) { was = (void (*)(ppu_context*))ppu_lookup_function(a); if (was) ppu_register_function(a, fn); else { fprintf(stderr, "[door] %08X is not where it was\n", a); fflush(stderr); } };
    on(0x0044DEF4u, s_room_button, room_button); on(0x00458A48u, s_page, page_done); on(0x00276608u, s_record, record); on(0x00427694u, s_accept, accept); on(0x00427788u, s_popup, popup_frame); np_vlan_side_to(NP_VLAN_DOOR, heard);
}
void tm_door_frame(ppu_context* ctx, uint32_t type)
{
    one_box(); const int64_t t = ms(); s_packets.clear(); { std::lock_guard<std::mutex> g(s_ear); s_packets.swap(s_heard); }
    { static int64_t last = t; s_shown += std::min<int64_t>(t - last, 100); last = t; }
    if (s_visit.at != s_visit.OFF && s_shown > s_visit.seen + 500) visit_end();      /* the list is no longer up */
    if (s_field == MAKING && s_shown > s_make.seen + 500) { tm_ask_text_close(); s_field = NONE; }
    if (s_kick.popup && s_shown > s_kick.seen + 500) { tm_ask_close(); s_kick = {}; }      /* the match has ended, or the title has closed its page: nobody is kicked */
    const int32_t at = type == 1u ? (int32_t)vm_read32(STATE) : 0; if (at < 3) { if (s_room.in || s_ours) leave(); return; }
    uint8_t ip[4]; const bool own = tm_net_own(), any = tm_net_host(ip); s_room.in = true;
    if (!own) { if (any) { not_ours(); s_room.foreign = true; s_room.host = number(ip); s_room.own = 0; s_room.own_since = 0; s_make = {}; guest(t, number(ip), s_packets); } }
    else {      /* whoever joins is his own host for the first moments: only who has made the room, or was a guest in it before, is one at once */
        if (!s_room.own_since) s_room.own_since = t; if (t < s_room.own_since + 3000) for (const Packet& p : s_packets) if (!s_room.thrown && kicked(p)) s_room.thrown = t;      /* the connection to the host can end before his word is here */
        if (s_room.thrown) not_ours();      /* what he is the host of now is a ghost of the room he was thrown out of: nobody hears of it, and he goes, too */
        else if (!s_ours && ++s_room.own >= 2 && (s_make.page || s_room.foreign || t > s_room.own_since + 3000)) take_door(t); if (s_ours) host(t, s_packets); }
    if (s_room.thrown) {
        thrown_out(); if (t < s_room.goes || (!own && t <= s_room.thrown + 3000)) return; if (leave_room(ctx, "kicked")) s_room.goes = t + 5000;      /* the title has 3 s to do it by itself, as long as there is a host */
        else if (t > s_room.thrown + 3000 && !s_room.title_knows) { s_room.title_knows = 2; vm_write8(THROWN, 1); } }      /* in a match, or another page is up: as if the host's record had come, then the title leads him out (0x002A9A48) */
}
void tm_door_lobby(ppu_context* ctx, uint32_t page)      /* he is back in the list, and has given up the room he was making: only when the list is the page on top and the other one has not been drawn for 3 s */
{
    const int64_t t = ms(); if (s_make.page && (int32_t)vm_read32(STATE) < 1 && s_shown > s_make.seen + 3000 && on_top(page)) { if (s_make.locked) { fprintf(stderr, "[door] no room was made: its password is forgotten\n"); fflush(stderr); } s_make = {}; } visit(ctx, page, t, s_packets);
}
bool tm_door_join(ppu_context*, uint32_t, uint32_t game)
{
    auto& v = s_visit; uint8_t b[4]; for (uint32_t i = 0; i < 4; i++) b[i] = vm_read8(game + 0xA0u + i); const uint32_t ip = number(b); const int64_t t = ms();
    s_make = {}; if (v.pass == ip && t < v.pass_until) return false; s_came = {}; if (!vm_read32(game + 0x54u)) return false; if (test_cheat()) { fprintf(stderr, "[door] TM_DOOR_CHEAT: joins a locked room without asking\n"); fflush(stderr); return false; }
    if (v.at != v.OFF) return true; v.ip = ip; v.at = v.FIRST; v.field = false; v.seen = s_shown; v.looked = 0; visit_asks(t); return true;
}
bool tm_door_locked(void) { return s_ours ? s_room.locked : s_room.known ? s_room.locked : s_make.locked; }      /* also in the first moments of a new one */
int tm_door_says(uint32_t ip)
{
    if (!s_ours) return s_make.locked && !s_room.foreign ? 2 : 0; const int64_t t = ms(); if (s_door.kicked(ip)) return 1; if (!s_door.let_in(ip, t)) { static uint32_t last; if (last != ip) log(last = ip, "not let in"); return 2; }
    if (s_door.locked) s_door.keep(ip, t, t + 60000); return 0;
}
void tm_door_head(ppu_context* ctx, uint32_t page) { if (lan() && tm_door_locked()) { Frame f(ctx); f.call(0x005E19D4u, page, 0x00CCD5C8u /* "pwd" */, 2); } }      /* the padlock in the head of GAME ROOM: the title shuts it for a word in the room's block, where ours never stands */
void tm_door_buttons(ppu_context* ctx, uint32_t page)
{
    if (vm_read32(page) != ROOM || !lan()) return; const uint32_t step = vm_read32(STEP), list = vm_read32(page + ROWS); if (step) { if (step < 3u) kick_tab(ctx, page); return; }
    if (list) { Frame f(ctx); f.call(0x005CE164u, f.call(0x005D8C24u, list + 4u, 1), 4, 0); }
}
void tm_door_kick(const uint8_t b[4])
{
    const uint32_t ip = number(b); if (!s_ours) return; s_door.kick(ip); for (const Out& o : s_out) if (o.ip == ip) return; s_out.push_back({ ip, ms(), 0, 0, 0, false }); log(ip, "kicked");
}
void tm_door_pause(ppu_context* ctx, uint32_t page)      /* the row the title locks when it opens the menu. Only the first player of this PC has it, as in the title */
{
    const uint32_t tabs = vm_read32(page + 0xACu); if (!tabs || !lan()) return; Frame f(ctx); const uint32_t cls = vm_read32(page), o = cls ? vm_read32(cls + 0x50u) : 0; if (!o) return;
    const bool may = can_kick(ctx) && f.call(vm_read32(o), page) == vm_read32(0x01915DDCu), shut = (f.call(0x005D4C4Cu, tabs, KICK_PAUSE) & 0xFFu) != 0; if (may != shut) return;
    f.call(0x005D4A18u, tabs, KICK_PAUSE, !may); f.call(0x005D4CA0u, tabs, KICK_PAUSE, !may); if (may) f.call(0x005D4DE0u, tabs, KICK_PAUSE, put16(TEXTS + 0x40u, "Kick Player")); f.call(0x005D5010u, tabs);
}
