/*
 * Paint jobs that other players made: who offers what, fetching it from them, the store on disk, which car wears it, and hiding one. 1.06.
 *
 * A design is one file (calypso_designs.dll reads it), named by its content. Every player tells the others the names of his (np_share.h); who does
 * not have one yet fetches it from him. Three threads: the game's tells who is in the room (tm_designs_frame) and asks who wears what
 * (tm_design_of); "network" fetches and stores; "paint" turns a file into pictures for the graphics card, half a second each.
 * Until then the players see the factory paint that the owner chose beneath his design.
 * Nobody the match depends on ever waits for us: the game's thread only tries the lock, np_vlan's thread has a ring without one, and what takes
 * np_vlan's lock runs with the priority of np_vlan's own thread (it waits with it too: else a busy PC would not wake it for seconds).
 *
 * post_lift.py, group 'paint': '005D4A18', '005D4CA0', '004705AC', '004708D8'. tm_online_frame calls tm_designs_frame. TM_DESIGNS_OF_OTHERS=none: other
 * players' designs are off (the launcher's setting; PC OPTIONS switches it while the game runs). Plan and measurements: our notes.
 */
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <bitset>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "../../ps3recomp/runtime/platform/ps3_lend.h"
#include "np_vlan.h"
#include "np_share.h"
#include "rsx_livery.h"
#include "calypso_designs.h"
#include "tm_designs.h"
#include "tm_newcars.h"
#include "tm_designs_on.h"
#define OFF(X) if (!tm_designs_on()) { func_##X##_lifted(ctx); drain(ctx); return; }      /* the new paint shop is off: the game's own */
namespace {
constexpr uint32_t STATE = 0x015F8208u /* of the title's network, 0: shut down */, TYPE = 0x0156CF08u /* 1 LAN; stays 1 after an online match, so never without STATE */, CONNECTED = 0x0156CF24u /* 3 the game room, 6 the match: the table in tm_online.cpp */, PHASE = 0x016084C0u /* 2 the room, 3 the clock before the match, 4 to 8 it loads, 9 it runs */, ME = 0x01695300u, MENUS = 0x00F52C18u /* the menus of an online match, 0: there is none */;
constexpr uint32_t CLIENTS = TM_AT_CLIENTS, CLIENT = 0xE8u, C_TEXT = 0x10u /* "10.77.x.y" */, C_IN = 0xE5u, PLAYERS = 0x01695380u, PLAYER = 0x200u, OWNER = TM_AT_OWNER /* s8 per place, -1: a bot's or free */, SEATS = TM_AT_PLACES_OF /* s8 [client][pad]: his place */;
#ifndef MAX_FILES      /* the test rig builds a small one */
constexpr int MAX_FILES = 96 /* more than 16 players offer at once: 16 x NS_HAVES */, MAX_CARD = 20 /* of the renderer's 24: 4 are for the players here */;
#endif
constexpr uint32_t FIRST = 900u, LAST = FIRST + TM_DESIGN_CARS - 1u;      /* vehicle types a design can be for */
constexpr int MAX_ASKED = 24 /* different designs of one player at once, then one a minute */; constexpr uint64_t DISK = 256ull << 20;

struct Name { uint8_t b[16]; bool operator==(const Name& o) const { return !memcmp(b, o.b, 16); } };
struct File { Name name; uint8_t* d; uint32_t size, no; uint16_t what; uint8_t state; bool mine, worn, asleep; };      /* no: what the renderer calls it; asleep: only onto the card when somebody drives it */
enum : uint8_t { HERE, READING, READY, BROKEN };
struct Offer { uint16_t ip; uint8_t n, bad; bool hidden; uint32_t asked; uint64_t asked_at; ns_file f[NS_HAVES]; Name names[MAX_ASKED]; };
struct World { uint16_t ip[NS_PEERS], host; int n; bool quiet; struct { uint16_t what; int design; } mine[NS_HAVES]; int nmine; };

std::mutex s_lock;                                         /* the next line; only "network" adds or frees files */
File s_file[MAX_FILES]; int s_files; Offer s_offer[NS_PEERS]; World s_world; std::vector<Name>& s_hidden = *new std::vector<Name>; bool s_look, s_save;      /* never destroyed: the program ends with exit() while the threads run */
bool everyone() { const char* e = getenv("TM_DESIGNS_OF_OTHERS"); return !e || strcmp(e, "none"); }
std::atomic<bool>     s_all = everyone();                   /* the switch "other players' designs" */
std::atomic<uint64_t> s_shown[TM_DRIVERS];                         /* what each player's car shows: vehicle << 32 | design */
std::atomic<uint8_t>  s_tag[TM_DRIVERS];                           /* his line in the page: 0 shown, 1 hidden, 2 he has none */
HANDLE s_wake_net, s_wake_paint, s_painter; std::string& s_dir = *new std::string; bool s_up;
std::atomic<uint64_t> s_since;                             /* when "paint" began the picture it is at, 0: it has nothing to do */
cdz_check_fn s_check; cdz_pictures_fn s_pictures; cdz_free_fn s_free;

/* The renderer's number for a picture (own designs have small ones): counted, never used twice, and not taken from the file's name: with some minutes of work somebody can make a design
 * whose name begins like that of another player's, and that one would wear his picture. */
uint32_t number() { static uint32_t n; return 0x80000000u | ++n; }      /* only "paint" */
std::string brief(const Name& n) { char s[9]; snprintf(s, sizeof s, "%02x%02x%02x%02x", n.b[0], n.b[1], n.b[2], n.b[3]); return s; }      /* for the log and for talking about it, never to decide anything */
void ip_of(uint16_t p, uint8_t ip[4]) { ip[0] = 10; ip[1] = 77; ip[2] = (uint8_t)(p >> 8); ip[3] = (uint8_t)p; }
File*  file(const Name& n) { for (int i = 0; i < s_files; i++) if (s_file[i].name == n) return &s_file[i]; return nullptr; }
Offer* offer(uint16_t ip) { for (Offer& o : s_offer) if (ip && o.ip == ip) return &o; return nullptr; }
bool a_car(uint32_t veh) { return veh >= FIRST && veh <= LAST && (!tm_newcar(veh) || tm_newcar_there(veh)); }      /* a new one without its files wears the body of another car here: no design fits */
bool hidden(const Name& n) { return std::find(s_hidden.begin(), s_hidden.end(), n) != s_hidden.end(); }
bool trusted(const Offer* o) { return !o || o->bad < 2; }      /* twice something that was not what he said: no more from him, nor through him */
bool wanted(const Offer& o, const ns_file& f) { return s_all && !o.hidden && trusted(&o) && !hidden(*(const Name*)f.name); }
std::string path(const Name& n) { char t[40]; for (int i = 0; i < 16; i++) snprintf(t + 2 * i, 3, "%02x", n.b[i]); return s_dir + "others\\" + t + ".cdz"; }      /* 32 digits made here: nothing a player sends is ever a name */
struct At { int was = ps3_own_priority(); explicit At(int p) { SetThreadPriority(GetCurrentThread(), p); } ~At() { SetThreadPriority(GetCurrentThread(), was); } };      /* this thread's priority for a while */
uint64_t now() { static LARGE_INTEGER f; LARGE_INTEGER c; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 100000000ull + (uint64_t)(c.QuadPart / f.QuadPart) * 1000000ull + (uint64_t)(c.QuadPart % f.QuadPart) * 1000000ull / (uint64_t)f.QuadPart; }

/* ---- files ---- */
uint8_t* read_file(const std::string& p, uint32_t& size)      /* at most NS_FILE_MAX */
{
    FILE* f = fopen(p.c_str(), "rb"); if (!f) return nullptr;
    fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f); uint8_t* d = n > 0 && n <= (long)NS_FILE_MAX ? (uint8_t*)malloc((size_t)n) : nullptr;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = nullptr; }
    fclose(f); size = d ? (uint32_t)n : 0; return d;
}
/* Whole or not at all; 0 = good, else the Windows error. Goes out when ps3emu/ps3_write_safely.h is in the tree: the same name, the same arguments. */
int write_file_safely(const char* path, const void* data, size_t n)
{
    const std::string t = std::string(path) + ".new"; FILE* f = fopen(t.c_str(), "wb"); if (!f) return (int)GetLastError();
    bool ok = fwrite(data, 1, n, f) == n; ok &= fclose(f) == 0; if (ok && MoveFileExA(t.c_str(), path, MOVEFILE_REPLACE_EXISTING)) return 0;
    const int e = ok ? (int)GetLastError() : ERROR_DISK_FULL; DeleteFileA(t.c_str()); return e;
}
void keep(const std::string& p, const void* d, size_t n) { static int said; if (const int e = write_file_safely(p.c_str(), d, n); e && said++ < 3) fprintf(stderr, "[design] cannot write %s: Windows error %d\n", p.c_str(), e); }      /* no reason to stop: it is in memory */
void tidy()      /* what was not written to its end; then the least used until the rest fits */
{
    namespace fs = std::filesystem; std::error_code e; struct F { fs::path p; fs::file_time_type t; uint64_t n; }; std::vector<F> v; uint64_t all = 0;
    for (fs::directory_iterator it(s_dir + "others", e), end; !e && it != end; it.increment(e)) { std::error_code no; const fs::path q = it->path(); if (q.extension() == L".new") fs::remove(q, no); else if (q.extension() == L".cdz") { F f{ q, it->last_write_time(no), it->file_size(no) }; if (!no) { all += f.n; v.push_back(f); } } }
    std::sort(v.begin(), v.end(), [](const F& a, const F& b) { return a.t < b.t; });
    for (const F& f : v) { if (all <= DISK) break; if (fs::remove(f.p, e)) all -= f.n; }
}
void hidden_load() { uint32_t n; uint8_t* d = read_file(s_dir + "hidden", n); if (!d) return; for (uint32_t i = 0; i + 32 <= n;) { Name m; char h[3] = {}; int k = 0; for (; k < 16 && isxdigit(d[i + 2 * k]) && isxdigit(d[i + 2 * k + 1]); k++) { h[0] = (char)d[i + 2 * k]; h[1] = (char)d[i + 2 * k + 1]; m.b[k] = (uint8_t)strtoul(h, nullptr, 16); }
    if (k == 16) s_hidden.push_back(m); while (i < n && d[i] != '\n') i++; i++; } free(d); }
void hidden_save(const std::vector<Name>& v) { std::string s; char h[4]; for (const Name& m : v) { for (uint8_t b : m.b) { snprintf(h, sizeof h, "%02x", b); s += h; } s += '\n'; } keep(s_dir + "hidden", s.data(), s.size()); }

/* ---- "network": the only thread that touches s_s ---- */
np_share s_s;
ns_file s_own[NS_HAVES]; int s_owns;                       /* what we offer */
uint64_t s_later, s_looked;                                /* look() left something for this time; its last time */
bool look_now() { const uint64_t t = now(); return t > s_looked + 100000 && (s_look || (s_later && t > s_later)); }      /* under the lock. At most ten times a second, whatever they send */
struct In { uint16_t from, len; uint8_t b[NS_WIRE_MAX]; };
In s_in[1024]; std::atomic<uint32_t> s_put, s_take, s_pieces;      /* np_vlan's thread puts, ours takes; pieces of files that came, wanted or not */

void side_in(const uint8_t ip[4], const void* data, uint32_t len)      /* np_vlan's thread: copy and go. Full: thrown away, it is asked for again */
{
    if (len && *(const uint8_t*)data == 4) s_pieces++;
    const uint32_t k = s_put.load(std::memory_order_relaxed); if (len > NS_WIRE_MAX || k - s_take.load(std::memory_order_acquire) >= 1024) return;
    In& p = s_in[k & 1023]; p.from = (uint16_t)(ip[2] << 8 | ip[3]); p.len = (uint16_t)len; memcpy(p.b, data, len); s_put.store(k + 1, std::memory_order_release); SetEvent(s_wake_net);
}
void cb_out(void*, uint16_t to, const void* b, uint32_t len) { uint8_t ip[4]; ip_of(to, ip); np_vlan_side(ip, b, len); }
int  cb_way(void*, uint16_t p) { uint8_t ip[4]; ip_of(p, ip); np_vlan_quality_t q; return !trusted(offer(p)) || !np_vlan_quality(ip, &q) ? 0 : q.state == 2 ? 1 : q.state == 3 ? 2 : 0; }
const uint8_t* cb_have(void*, const uint8_t n[16], uint32_t* size) { File* f = file(*(const Name*)n); if (!f || f->state == BROKEN) return nullptr; *size = f->size; return f->d; }
void cb_name(void*, const uint8_t* d, uint32_t size, uint8_t n[16]) { At work(THREAD_PRIORITY_NORMAL); uint8_t h[32]; BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)d, size, h, 32); memcpy(n, h, 16); }
void cb_heard(void*, uint16_t from, const ns_file* f, int n)      /* from the player with this address: what he offers from now on */
{
    std::lock_guard<std::mutex> g(s_lock); Offer* o = offer(from); if (!o) for (Offer& x : s_offer) if (!x.ip) { o = &x; memset(o, 0, sizeof *o); o->ip = from; break; }
    if (!o) return;
    o->n = 0; for (int i = 0; i < n; i++) if (f[i].size >= 200 && f[i].what >> 12 < 4 && a_car(f[i].what & 0xFFFu)) o->f[o->n++] = f[i];
    s_look = true;
}
bool offered(const Name& n)      /* by somebody who is here, or by us */
{
    for (const Offer& o : s_offer) for (int i = 0; o.ip && i < o.n; i++) if (*(const Name*)o.f[i].name == n) return true;
    for (int i = 0; i < s_owns; i++) if (*(const Name*)s_own[i].name == n) return true;
    return false;
}
bool add(const ns_file& f, uint8_t* d, bool mine)
{
    { std::lock_guard<std::mutex> g(s_lock); int k = s_files < MAX_FILES ? s_files++ : -1;
      for (int i = 0; k < 0 && i < MAX_FILES; i++) if (File& o = s_file[i]; o.state != READING && !o.worn && !offered(o.name)) {      /* a room can stay for hours: the file of somebody who has gone, or has another one now, makes room */
          k = i; if (o.state == READY) rsx_live_draw_livery_drop(o.no); np_share_forget(&s_s, o.name.b); free(o.d); }
      if (k >= 0) { File& x = s_file[k]; x = {}; memcpy(x.name.b, f.name, 16); x.d = d; x.size = f.size; x.what = f.what; x.mine = mine; d = nullptr; } }
    if (d) { free(d); return false; }
    SetEvent(s_wake_paint); return true;
}
/* A file that is no good. Whose fault? Not what its name says: who gave it (from). The right one, but no design, or for another car than was said: who offers it so (what; 0: whatever he says).
 * Never somebody else: or he could be made to look bad. */
void blame(uint16_t from, const Name& n, uint16_t what)
{
    std::lock_guard<std::mutex> g(s_lock);
    for (Offer& o : s_offer) { bool his = o.ip && o.ip == from; for (int i = 0; o.ip && !from && i < o.n; i++) his |= *(const Name*)o.f[i].name == n && (!what || o.f[i].what == what); if (his && o.bad < 9) o.bad++; }
    s_look = true;
}
bool good(const uint8_t* d, uint32_t size, uint16_t what, const uint8_t name[16]) { uint16_t v = 0; uint8_t n[16]; return s_check(d, size, &v, n) && v == (what & 0xFFF) && !memcmp(n, name, 16); }
void cb_got(void*, uint16_t from, const ns_file* f, uint8_t* d)
{
    At work(THREAD_PRIORITY_NORMAL); const bool ok = good(d, f->size, f->what, f->name);
    fprintf(stderr, "[design] %s %s from .%u.%u, %u KB\n", ok ? "got" : "REFUSED", brief(*(const Name*)f->name).c_str(), from >> 8, from & 255, f->size / 1000);
    if (!ok) { free(d); blame(0, *(const Name*)f->name, f->what); return; }
    { std::lock_guard<std::mutex> g(s_lock); s_look = true; }      /* somebody else may have said something false about this file: that is not fetched any more */
    if (file(*(const Name*)f->name)) { free(d); return; }
    static uint64_t wrote; if ((wrote += f->size) > DISK / 4) { wrote = f->size; tidy(); }
    keep(path(*(const Name*)f->name), d, f->size); add(*f, d, false);
}
void cb_bad(void*, uint16_t from, const ns_file* f) { fprintf(stderr, "[design] RUBBISH from .%u.%u\n", from >> 8, from & 255); blame(from, *(const Name*)f->name, 0); }

void look()      /* what do the offers still need? Only this thread adds offers and files, so it may read them without the lock; the disk is read without it */
{
    bool want[NS_PEERS][NS_HAVES] = {};
    { std::lock_guard<std::mutex> g(s_lock); s_later = 0; for (int k = 0; k < NS_PEERS; k++) for (int i = 0; i < s_offer[k].n; i++) want[k][i] = wanted(s_offer[k], s_offer[k].f[i]); }
    for (const ns_job& j : s_s.j) if (j.state) {      /* what is being fetched, but not wanted any more: he has another design now, he is hidden, he cheated, it came from somebody else */
        bool keep = false; for (int k = file(*(const Name*)j.f.name) ? NS_PEERS : 0; k < NS_PEERS; k++) for (int i = 0; s_offer[k].ip == j.owner && i < s_offer[k].n; i++) if (const ns_file& f = s_offer[k].f[i]; want[k][i] && f.what == j.f.what && f.size == j.f.size && !memcmp(f.name, j.f.name, 16)) keep = true;
        if (!keep) { At work(THREAD_PRIORITY_TIME_CRITICAL); np_share_drop(&s_s, &j.f); } }      /* tells the giver */
    for (int first = 1; first >= 0; first--) for (int k = 0; k < NS_PEERS; k++) for (int i = 0; s_offer[k].ip && i < s_offer[k].n; i++) {      /* the cars they drive now, then the others */
        Offer& o = s_offer[k]; const ns_file& f = o.f[i]; const Name& n = *(const Name*)f.name; if ((i == 0) != (first == 1) || !want[k][i] || file(n)) continue;
        if (std::find(o.names, o.names + MAX_ASKED, n) == o.names + MAX_ASKED) {      /* before anything costs time: he could invent names */
            if (const uint64_t t = now(); o.asked >= MAX_ASKED && t < o.asked_at + 60000000) { s_later = t + 5000000; continue; } else o.asked_at = t;
            o.names[o.asked++ % MAX_ASKED] = n; fprintf(stderr, "[design] .%u.%u offers %s for car %u, %u KB\n", o.ip >> 8, o.ip & 255, brief(n).c_str(), f.what & 0xFFFu, f.size / 1000); }
        uint32_t size; if (uint8_t* d = read_file(path(n), size)) {
            uint16_t v = 0; uint8_t m[16]; const bool whole = s_check(d, size, &v, m) && !memcmp(m, n.b, 16);
            if (whole && size == f.size && v == (f.what & 0xFFF)) { std::error_code e; std::filesystem::last_write_time(path(n), std::filesystem::file_time_type::clock::now(), e); add(f, d, false); continue; }
            free(d); if (whole) { blame(o.ip, n, 0); continue; }      /* he says something about it that is not so; or he says it for ever, and it is read and summed up each time */
            DeleteFileA(path(n).c_str()); }
        np_share_get(&s_s, o.ip, &f, first); }
}
void offer_mine(const World& w)
{
    s_owns = 0;
    for (int i = 0; i < w.nmine; i++) {
        static struct { int design; uint16_t what; ns_file f; } known[32]; static int k; int j = 0; while (j < k && (known[j].design != w.mine[i].design || known[j].what != w.mine[i].what)) j++;
        if (j == k || !file(*(const Name*)known[j].f.name)) {      /* new, or freed when the last room was left */
            const std::string p = tm_design_file(w.mine[i].design); uint32_t size = 0; uint16_t v = 0; uint8_t* d = p.empty() ? nullptr : read_file(p, size);
            ns_file x = { w.mine[i].what, size, {} }; if (!d || !s_check(d, size, &v, x.name) || v != (x.what & 0xFFF)) { free(d); static int said; if (said != w.mine[i].design) fprintf(stderr, "[design] own design %d has no file for the others\n", said = w.mine[i].design); continue; }
            if (file(*(const Name*)x.name)) free(d); else if (!add(x, d, true)) continue;
            if (j == k && k == 32) j = k = 0; if (j == k) k++; known[j] = { w.mine[i].design, w.mine[i].what, x }; }
        s_own[s_owns++] = known[j].f; }
    if (s_owns != s_s.n || memcmp(s_own, s_s.f, (size_t)s_owns * sizeof *s_own)) { std::string t; for (int i = 0; i < s_owns; i++) t += " " + brief(*(const Name*)s_own[i].name) + " for car " + std::to_string(s_own[i].what & 0xFFF); fprintf(stderr, "[design] offered to the others:%s\n", s_owns ? t.c_str() : " nothing"); }
    np_share_mine(&s_s, s_own, s_owns);
}
void left_room()      /* everybody is gone: nothing is given or fetched any more */
{
    for (;;) { { std::lock_guard<std::mutex> g(s_lock); bool busy = false; for (int i = 0; i < s_files; i++) busy |= s_file[i].state == READING;
            if (!busy) { for (int i = 0; i < s_files; i++) { if (s_file[i].state == READY) rsx_live_draw_livery_drop(s_file[i].no); free(s_file[i].d); } s_files = 0; memset(s_offer, 0, sizeof s_offer); return; } } SetThreadPriority(s_painter, THREAD_PRIORITY_NORMAL); Sleep(20); }
}
DWORD WINAPI network(LPVOID)
{
    tidy(); static World was; uint16_t me = 0; bool all = s_all; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);      /* microseconds for each packet; files, sums and checks: At work */
    for (;;) {
        World w; bool again, save; std::vector<Name> v; { std::lock_guard<std::mutex> g(s_lock); w = s_world; again = look_now(); if (again) s_look = false; save = s_save; s_save = false; if (save) v = s_hidden; }
        if (save) { At work(THREAD_PRIORITY_NORMAL); hidden_save(v); }
        if (const bool a = s_all; a != all) { all = a; fprintf(stderr, "[design] other players' designs: %s; %u pieces of files have come until now\n", all ? "EVERYONE" : "NOBODY", s_pieces.load()); }
        if (w.n && !me) { uint8_t ip[4]; np_vlan_ip(ip, 0); me = (uint16_t)(ip[2] << 8 | ip[3]); np_share_init(&s_s, me); s_s.out = cb_out; s_s.way = cb_way; s_s.have = cb_have; s_s.name = cb_name; s_s.heard = cb_heard; s_s.got = cb_got; s_s.bad = cb_bad; np_vlan_side_to(NP_VLAN_SHARE, side_in); }
        if (me && memcmp(&w, &was, sizeof w)) { At work(THREAD_PRIORITY_NORMAL);
            np_share_room(&s_s, now(), w.ip, w.n, w.host); np_share_quiet(&s_s, w.quiet);
            if (!w.n) { np_share_mine(&s_s, nullptr, s_owns = 0); left_room(); me = 0; np_vlan_side_to(NP_VLAN_SHARE, nullptr); }
            else { offer_mine(w); std::lock_guard<std::mutex> g(s_lock); for (Offer& o : s_offer) if (o.ip && std::find(w.ip, w.ip + w.n, o.ip) == w.ip + w.n) memset(&o, 0, sizeof o); }
            was = w; again = true; }      /* a design that was coming from somebody who has left: perhaps another one offers it too */
        if (me && again) { At work(THREAD_PRIORITY_NORMAL); s_looked = now(); look(); }
        for (uint32_t k = s_take.load(std::memory_order_relaxed); k != s_put.load(std::memory_order_acquire); s_take.store(++k, std::memory_order_release)) { const In& p = s_in[k & 1023]; if (me) np_share_packet(&s_s, now(), p.from, p.b, p.len); }
        const uint64_t t = now(), b = s_since; if (me && s_s.due <= t) np_share_tick(&s_s, t);
        if (b && t > b + 1500000) SetThreadPriority(s_painter, THREAD_PRIORITY_NORMAL);      /* this PC is so busy that the painter gets no time at all: now his fair share */
        { std::lock_guard<std::mutex> g(s_lock); again = look_now(); }
        WaitForSingleObject(s_wake_net, again ? 0 : me && s_s.due < t + 250000 ? (DWORD)(s_s.due > t ? (s_s.due - t + 999) / 1000 : 0) : 250);
    }
}

/* ---- "paint": with what the others leave over; see s_since ---- */
DWORD WINAPI paint(LPVOID)
{
    for (;;) {
        int k = -1; uint8_t* d = nullptr; uint32_t size = 0, no = 0, gone = 0; Name name;
        { std::lock_guard<std::mutex> g(s_lock); int card = 0; for (int i = 0; i < s_files; i++) card += s_file[i].state == READY;
          for (int worn = 1; k < 0 && worn >= 0; worn--) for (int i = 0; k < 0 && i < s_files; i++) { const File& f = s_file[i]; if (f.state == HERE && f.worn == (worn == 1) && (worn || (!f.mine && !f.asleep && card < MAX_CARD))) k = i; }      /* mine: only if somebody else wears the same */
          if (k >= 0 && card >= MAX_CARD) for (int i = 0; i < s_files && !gone; i++) if (s_file[i].state == READY && !s_file[i].worn) { gone = s_file[i].no; s_file[i].state = HERE; s_file[i].asleep = true; }
          if (k >= 0) { s_file[k].state = READING; d = s_file[k].d; size = s_file[k].size; no = s_file[k].no = number(); name = s_file[k].name; } }
        if (k < 0) { WaitForSingleObject(s_wake_paint, INFINITE); continue; }
        if (gone) rsx_live_draw_livery_drop(gone);
        s_since = now(); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        cdz_pics p = {}; const bool ok = s_pictures(d, size, 0, &p) != 0;      /* the 0: 1 = half size, for the live option of render.md 8.3-10 */
        s_since = 0; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);      /* only the unpacking is low: a thread that waits low is not woken on a busy PC */
        if (ok) { float v[16]; tm_design_params(p.look, v);
            rsx_live_draw_livery_load_mem(no, p.w, p.fw, p.sheets, p.colour, p.colour_len, p.finish, p.finish_len, v); s_free(&p); fprintf(stderr, "[design] %s is picture %08x\n", brief(name).c_str(), no); }
        else { fprintf(stderr, "[design] %s cannot be read\n", brief(name).c_str()); DeleteFileA(path(name).c_str()); blame(0, name, 0); }
        std::lock_guard<std::mutex> g(s_lock); s_file[k].state = ok ? READY : BROKEN;      /* nobody takes a file away that is READING, so k is still the same one */
    }
}

/* ---- the game's thread ---- */
bool lan() { return s_up && vm_read32(STATE) && vm_read32(TYPE) == 1u; }      /* as tm_online_frame has it */
uint16_t ip_text(uint32_t a)      /* "10.77.x.y" -> x.y, else 0 */
{
    char t[17] = {}; for (uint32_t i = 0; i < 16; i++) t[i] = (char)vm_read8(a + i);
    unsigned x, y; char end; return sscanf(t, "10.77.%u.%u%c", &x, &y, &end) == 2 && x < 256 && y < 256 ? (uint16_t)(x << 8 | y) : 0;
}
bool client_on(uint32_t row) { return (int32_t)vm_read32(row) >= 0 && vm_read8(row + C_IN); }      /* as the game's own skin thread asks, 0x1B5D94 */
/* The address of the person at this place, 0: a bot, free, or somebody on this PC. True from the room on, before his car is made. */
uint16_t ip_at(uint32_t p)
{
    const uint32_t e = PLAYERS + PLAYER * p; if ((int8_t)vm_read8(OWNER + p) < 0 || vm_read8(e + 0x175u) < 4u) return 0;
    const uint32_t c = vm_read32(e + 8u), row = CLIENTS + CLIENT * c; return c < TM_PLACES && client_on(row) ? ip_text(row + C_TEXT) : 0;
}
const ns_file* design_file(const Offer& o, uint32_t p, uint32_t veh)      /* under the lock, like the next two; o: his */
{
    const uint32_t seats = SEATS + 4u * vm_read32(PLAYERS + PLAYER * p + 8u); uint32_t pad = 0; while (pad < 3u && vm_read8(seats + pad) != p) pad++;      /* several players on his PC: whose design? */
    for (int i = 0; i < o.n; i++) if (o.f[i].what == (veh | pad << 12) && wanted(o, o.f[i])) return &o.f[i];
    return nullptr;
}
bool hidden_at(const Offer* o, uint32_t veh)      /* is what he drives now switched off? */
{
    if (!s_all || (o && o->hidden)) return true;
    for (int i = 0; o && i < o->n; i++) if ((o->f[i].what & 0xFFFu) == veh && hidden(*(const Name*)o->f[i].name)) return true;
    return false;
}
uint8_t tag(const Offer* o, uint32_t veh) { return hidden_at(o, veh) ? 1 : o && o->n ? 0 : 2; }
void gold(uint32_t e, bool on)      /* the golden skin's program does not look at the picture: off while a design is on */
{
    const uint32_t place = vm_read8(e + 0x169u), car = vm_read32(e + 0x170u) == 12u && place < TM_DRIVERS ? vm_read32(0x012BB0F0u + 4u * place) : 0, body = car ? vm_read32(car + 8u) : 0;
    if (body) vm_write8(body + 0xFu, (uint8_t)(on ? vm_read8(body + 0xFu) | 0x10u : vm_read8(body + 0xFu) & 0xEFu));
}
void start()
{
    static bool tried; if (tried) return; tried = true;
    const HMODULE m = LoadLibraryExW(L"calypso_designs.dll", nullptr, LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    if (m) { s_check = (cdz_check_fn)GetProcAddress(m, "cdz_check"); s_pictures = (cdz_pictures_fn)GetProcAddress(m, "cdz_pictures"); s_free = (cdz_free_fn)GetProcAddress(m, "cdz_free"); }
    if (!s_check || !s_pictures || !s_free) { fprintf(stderr, "[design] no calypso_designs.dll: other players' designs are off\n"); return; }
    s_dir = tm_root() + "designs\\"; std::error_code e; std::filesystem::create_directories(s_dir + "others", e); hidden_load();
    if (!s_all) fprintf(stderr, "[design] other players' designs: NOBODY\n");
    s_wake_net = CreateEventW(nullptr, FALSE, FALSE, nullptr); s_wake_paint = CreateEventW(nullptr, FALSE, FALSE, nullptr); s_up = true;
    s_painter = CreateThread(nullptr, 0, paint, nullptr, 0, nullptr); CloseHandle(CreateThread(nullptr, 0, network, nullptr, 0, nullptr));
}
}   // namespace

/* What the car of this player shows: a number for the renderer, 0 = factory paint. Asked when a car is dressed (tm_designs_car.cpp); a car he has not
 * driven before gets its design at the next look (tm_designs_frame). Any thread, never waits. */
uint32_t tm_design_of(uint32_t player, uint32_t veh) { const uint64_t s = player < TM_DRIVERS && s_all ? s_shown[player].load() : 0; return (uint32_t)(s >> 32) == veh ? (uint32_t)s : 0; }
/* The switch "other players' designs" (PC OPTIONS, apply_live). */
void tm_designs_show(bool all) { s_all = all; { std::lock_guard<std::mutex> g(s_lock); s_look = true; } if (s_up) SetEvent(s_wake_net); }

/* Once a frame, from tm_online_frame. type: 1 = LAN (our online play), 0 = offline. */
void tm_designs_frame(ppu_context* ctx, uint32_t type)
{
    static int beat; if (type != 1u && !s_up) return; if (beat++ % 8) return;
    start(); if (!s_up) return;
    World w; memset(&w, 0, sizeof w);      /* compared as bytes */
    if (type == 1u && np_vlan_state() == NP_VLAN_JOINED && (int32_t)vm_read32(CONNECTED) >= 3) {
        uint8_t my[4]; np_vlan_ip(my, 0); const uint16_t me = (uint16_t)(my[2] << 8 | my[3]);
        for (uint32_t c = 0; c < TM_PLACES; c++) if (client_on(CLIENTS + CLIENT * c)) if (const uint16_t ip = ip_text(CLIENTS + CLIENT * c + C_TEXT); ip && ip != me) w.ip[w.n++] = ip;
        uint8_t h[4]; w.host = tm_net_host(h) ? (uint16_t)(h[2] << 8 | h[3]) : 0;
        const uint32_t ph = vm_read32(PHASE); w.quiet = ph >= 4u && ph < 10u;      /* in the room there is time: at full speed */
        /* our own: the cars driven now, then the last ones. A car counts when it has been the same for a second: not each one he only looks at while he chooses */
        static uint16_t drove[NS_HAVES]; static struct { uint16_t what; uint64_t at; } seen[4]; const uint64_t t = now();
        for (uint32_t pad = 4; pad-- > 0;) if (const uint32_t e = vm_read32(ME + 4u * pad)) if (const uint32_t v = vm_read32(e + 0x124u); a_car(v)) {
            const uint16_t what = (uint16_t)(v | pad << 12); if (seen[pad].what != what) seen[pad] = { what, t }; if (drove[0] == what || t < seen[pad].at + 1000000) continue; uint16_t* at = std::find(drove, drove + NS_HAVES, what); if (at == drove + NS_HAVES) at--; std::copy_backward(drove, at, at + 1); drove[0] = what; }
        for (uint16_t what : drove) if (const int d = what ? tm_design_for(what >> 12, what & 0xFFFu) : 0; d && tm_design_ready(d) > 0) w.mine[w.nmine].what = what, w.mine[w.nmine++].design = d;
    }
    static uint16_t whose[TM_DRIVERS]; uint32_t shows[TM_DRIVERS] = {}; bool off[TM_DRIVERS]; std::fill(off, off + TM_DRIVERS, true); Name names[TM_DRIVERS];      /* off: nothing of his may be seen (hidden, the switch, he has gone); names: for the log */
    { std::unique_lock<std::mutex> g(s_lock, std::try_to_lock); if (!g) { beat = 0; return; }      /* one of the others has it: again in the next frame */
      if (memcmp(&w, &s_world, sizeof w)) { s_world = w; SetEvent(s_wake_net); }
      bool wake = false; for (int i = 0; i < s_files; i++) s_file[i].worn = false;
      for (uint32_t p = 0; w.n && p < TM_DRIVERS; p++) {
          const uint32_t veh = vm_read32(PLAYERS + PLAYER * p + 0x124u); const uint16_t ip = ip_at(p); const bool same = ip == whose[p]; whose[p] = ip; const Offer* his = offer(ip); s_tag[p] = tag(his, veh); if (!his) continue;
          off[p] = !s_all || his->hidden || !same;      /* somebody else has the place now: nothing of the one before him stays */ const ns_file* o = design_file(*his, p, veh); if (!o) continue;
          if (File* f = file(*(const Name*)o->name)) { f->worn = true; wake |= f->state == HERE; if (f->state == READY && rsx_live_draw_livery_state(f->no) == 2) { shows[p] = f->no; names[p] = f->name; } }
          /* he has changed his design and the new one is on its way: the old one stays until it is here */
          if (const uint64_t was = s_shown[p]; same && !shows[p] && (uint32_t)(was >> 32) == veh && (uint32_t)was) for (int i = 0; i < s_files; i++) if (s_file[i].state == READY && s_file[i].no == (uint32_t)was) { s_file[i].worn = true; shows[p] = (uint32_t)was; names[p] = s_file[i].name; } }
      if (wake) SetEvent(s_wake_paint); }
    /* Came late, changed, switched off: the car's mark stays, what it stands for changes. Said again every time, not only when it changes: the dressing
     * of a car (tm_designs_car.cpp) says it too, and may have said "none" a moment too early. */
    static std::bitset<TM_DESIGN_CARS> cars[TM_DRIVERS];      /* the vehicle types on which he wore one: the car he drove before can still lie there as a wreck */
    for (uint32_t p = 0; p < TM_DRIVERS; p++) {      /* the places of a match; one more = the player's own cars in the menus, never ours */
        const uint32_t e = PLAYERS + PLAYER * p, veh = vm_read32(e + 0x124u), d = shows[p]; const uint64_t is = (uint64_t)veh << 32 | d, was = s_shown[p].exchange(is);
        if (vm_read8(e + 0x175u) < 4u) { cars[p].reset(); continue; }      /* somebody on this PC: tm_designs_car.cpp binds what he wears */
        if (off[p] && cars[p].any()) { for (uint32_t v = FIRST; v <= LAST; v++) if (cars[p][v - FIRST]) rsx_live_draw_livery_bind((int)p, (int)v, 0); cars[p].reset(); }
        if (d && veh - FIRST < TM_DESIGN_CARS) cars[p].set(veh - FIRST);
        if ((!d && !(uint32_t)was) || veh < FIRST || veh > LAST) continue;
        rsx_live_draw_livery_bind((int)p, (int)veh, d); gold(e, !d && vm_read8(e + 0x134u) == 12u); if (is != was) fprintf(stderr, "[design] player %u, car %u: %s\n", p, veh, d ? brief(names[p]).c_str() : "factory paint"); }
    /* The switch was turned while the pause menu of the match is open (PC OPTIONS lies above it): its row comes or goes now, as the game does it in an open menu, 0x467A2C */
    static bool row = true;
    if (const bool all = s_all; type == 1u && all != row) { row = all; Frame f(ctx); const uint32_t v = vm_read32(MENUS); for (uint32_t pad = 0; v && pad < 4u; pad++) if (const uint32_t m = vm_read32(v + 0x3960u + 4u * pad), list = m ? vm_read32(m + 0xACu) : 0; list) { f.call(0x005D4A18u, list, 4u, !all); f.call(0x005D4CA0u, list, 4u, !all); f.call(0x005DE46Cu, m); } }
}

/* ---- the pause menu of an online match: "Skin Complaint" (row 4, hidden in LAN) becomes PLAYERS' DESIGNS ------------------------------------
 * The menu hides the row when it is laid out (0x465FA0, on opening); the two calls that do it answer "shown" here for this row of this menu, unless all designs are off. X opens the
 * game's own page with the names of the others (made in LAN too). X on a name hides or shows his designs; reasons and report to Sony's server are never reached.
 * The tab's name ("Players' Designs", mixed like its neighbours): build_pause in tm_pc_options.cpp. */
static bool our_row(uint32_t list, uint32_t row)
{
    const uint32_t v = (row & 255u) == 4u && s_all && lan() ? vm_read32(MENUS) : 0;
    for (uint32_t pad = 0; v && pad < 4u; pad++) { const uint32_t m = vm_read32(v + 0x3960u + 4u * pad); if (m && vm_read32(m + 0xACu) == list) return true; }
    return false;
}
void func_005D4A18_lifted(ppu_context* ctx);      /* (list, row, hidden) */
void func_005D4A18(ppu_context* ctx) { OFF(005D4A18) if (our_row((uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4])) ctx->gpr[5] = 0; func_005D4A18_lifted(ctx); }
void func_005D4CA0_lifted(ppu_context* ctx);      /* (list, row, off) */
void func_005D4CA0(ppu_context* ctx) { OFF(005D4CA0) if (our_row((uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4])) ctx->gpr[5] = 0; func_005D4CA0_lifted(ctx); }

/* The page lists the others in this order with these tests, 0x470730 (car+0x8E94: 1 person, 2 computer, 0x10 this PC). TM_DRIVERS: none */
static uint32_t nth_other(uint32_t n)
{
    for (uint32_t p = 0; p < TM_DRIVERS; p++) { const uint32_t e = PLAYERS + PLAYER * p, f = vm_read32(vm_read32(e + 0x104u) + 0x8E94u); if (!(f & 2u) && (f & 0x11u) != 0x11u && (int32_t)vm_read32(e + 0x4Cu) != -1 && !n--) return p; }
    return 16;
}
constexpr uint32_t TEXTS = TM_DESIGN_TEXT_ONLINE;      /* the title (0x40 bytes), 16 rows of 0x30, then the tab's name (build_pause) */
void func_004705AC_lifted(ppu_context* ctx);      /* the page, every frame: puts the names into the rows */
void func_004705AC(ppu_context* ctx)
{ OFF(004705AC)
    const uint32_t self = (uint32_t)ctx->gpr[3]; func_004705AC_lifted(ctx); drain(ctx);
    if (!lan() || vm_read8(vm_read32(self + 0x90u) + 0x30u)) return;
    const uint32_t list = vm_read32(self + 0xB8u), first = vm_read32(list + 0x1Cu), rows = vm_read32(list + 0x24u); if ((int32_t)first < 0) return;
    Frame f(ctx);
    { const char* t = "PLAYERS' DESIGNS"; if (!vm_read16(TEXTS)) for (uint32_t i = 0; !i || t[i - 1]; i++) vm_write16(TEXTS + 2u * i, (uint16_t)t[i]); f.call(0x005F4508u, list, TEXTS); }      /* the list's title */
    for (uint32_t k = 0; k < rows && k < TM_DRIVERS; k++) {
        const uint32_t p = nth_other(first + k), e = PLAYERS + PLAYER * p, row = p < TM_DRIVERS ? f.call(0x005F3E2Cu, list, k, 0) : 0; if (!row) continue;
        static const char* const SAYS[] = { "", "   HIDDEN", "   -" }; const char* s = SAYS[s_tag[p]];
        uint32_t at = TEXTS + 0x40u + 0x30u * k, i = 0; const uint32_t a = at; for (; i < 20u; i++) { const uint8_t c = vm_read8(e + 0xCu + i); if (!c) break; vm_write8(at++, c); }
        for (; *s; s++) vm_write8(at++, (uint8_t)*s); vm_write8(at, 0);
        vm_write32(row + 0x1Cu, a); vm_write16(row + 0x20u, 0xFFFFu); vm_write32(row + 0x24u, 0); }
}
void func_004708D8_lifted(ppu_context* ctx);      /* the page's X */
void func_004708D8(ppu_context* ctx)
{ OFF(004708D8)
    if (!lan()) { func_004708D8_lifted(ctx); return; }
    const uint32_t self = (uint32_t)ctx->gpr[3], list = vm_read32(self + 0xB8u); const int32_t first = (int32_t)vm_read32(list + 0x1Cu); if (first < 0 || !vm_read32(list + 0x24u)) return;
    const uint32_t p = nth_other((uint32_t)first + vm_read8(list + 0x2Du)); bool hide = false;
    { std::lock_guard<std::mutex> g(s_lock); Offer* o = p < TM_DRIVERS ? offer(ip_at(p)) : nullptr; if (!o) return;      /* nothing was heard from him yet */
      const uint32_t veh = vm_read32(PLAYERS + PLAYER * p + 0x124u); hide = o->hidden = !hidden_at(o, veh); for (int i = 0; i < o->n; i++) { const Name& n = *(const Name*)o->f[i].name; auto at = std::find(s_hidden.begin(), s_hidden.end(), n); if (hide && at == s_hidden.end()) s_hidden.push_back(n); else if (!hide && at != s_hidden.end()) s_hidden.erase(at); }
      s_look = s_save = true; s_tag[p] = tag(o, veh); }
    SetEvent(s_wake_net); fprintf(stderr, "[design] a player's designs: %s\n", hide ? "hidden" : "shown");
    const uint32_t snd = vm_read32(0x00F58BBCu), opd = vm_read32(vm_read32(snd) + 0x1Cu); Frame f(ctx); f.call(vm_read32(opd), snd);      /* the menu's sound for "chosen", 0x4709C4 */
}
