// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * tm_honors.cpp: what the server gave to players by name (tm_honors.h): the winner's ghost aura, a name that glows.
 *
 * Whose it is. Only the server says it (np_vlan_honors, by name), and a player's name is the one the server gives for his PC (np_vlan_name_of by his address, np_vlan_name for the own one). The name in
 * a player's record must be that one too: so a guest beside him ("+..."), a computer driver and somebody who calls himself like the winner have nothing.
 * The choice. Who has an aura wears it on every vehicle and can take it off car by car: aura.txt in the player's folder, 128 bits, told to the server (np_vlan_aura_off), which tells the others.
 * Without the internet the own aura comes from aura.dat, written whenever the server spoke, for 30 days and for the own picture only.
 *   TM_HONOR_TEST=me:1:9:3:E4FFF0:7FE8B4:1E8C5A;NightRider_7:0:4:3;p3:1    tests without a server: name, "me" or "p" and a place : aura : effect : speed : colors
 */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "tm_guest.h"
#include "tm_eighteen.h"
#include "tm_files_sums.h"
#include "tm_honors.h"
#include "tm_pc_options.h"
#include "tm_test_env.h"
#include "np_pcid.h"
#include "np_vlan.h"
#include "ps3emu/ps3_write_safely.h"

TmAuraShown tm_aura_shown;

namespace {
constexpr uint32_t PLAYERS = 0x01695380u, P_ROW = 0x200u, P_PC = 0x08u, P_NAME = 0x20u, P_STATE = 0x170u, LOCAL = 0x01695300u /* the players at this PC, four pointers */, CLIENTS = TM_AT_CLIENTS /* 0xE8 for each PC in the room, its address as text at +0x10 */;
constexpr uint32_t NET_TYPE = 0x0156CF08u /* 1: the players' network */, NET_STATE = 0x015F8208u, FIRST = 900u, PLACES = 18u;
constexpr bool FROM_THE_START = true;      /* who gets an aura has it on all vehicles at once; false: on none until he puts it on */
constexpr int64_t NOTE_LASTS = 30 * 86400;

struct Entry { char name[17]; int place; TmHonor h; uint8_t off[16]; };
std::mutex s_mx; std::vector<Entry> s_table, s_test; int s_count = -1; uint32_t s_seq; bool s_any;
uint8_t s_off[16]; bool s_told, s_read, s_mine;      /* the own choice; he was told that it is his; the files were looked at; the last look at the own honor found an aura */
std::atomic<bool> s_note_there; TmHonor s_note;      /* aura.dat; s_note is written before the flag */

std::string folder() { const char* const r = getenv("PS3_GAMEDATA_ROOT"); return r && *r ? std::string(r) + "/" : std::string(); }
bool bit(const uint8_t o[16], uint32_t car) { const uint32_t r = car - FIRST; return r < 128u && o[r >> 3] >> (r & 7u) & 1u; }

/* ---- the kept choice ---- */
void keep()
{
    const std::string at = folder(); if (at.empty()) return; char s[96]; int n = snprintf(s, sizeof s, "off "); for (const uint8_t b : s_off) n += snprintf(s + n, sizeof s - n, "%02x", b); n += snprintf(s + n, sizeof s - n, "\ntold %d\n", (int)s_told);
    if (const int e = write_file_safely_to((at + "aura.txt").c_str(), s, (size_t)n, nullptr)) fprintf(stderr, "[honor] aura.txt could not be written (%d)\n", e);
}
void fetch()
{
    s_read = true; if (!FROM_THE_START) memset(s_off, 0xFF, sizeof s_off); const std::string at = folder(); if (at.empty()) return;
    size_t n = 0; int e = 0; char* const d = (char*)read_file_safely((at + "aura.txt").c_str(), &n, &e); if (!d) return;
    const std::string t(d, std::min<size_t>(n, 200)); free(d); uint8_t o[16]; const char* const p = strstr(t.c_str(), "off "); bool good = p != nullptr;
    for (int i = 0; good && i < 16; i++) { unsigned v; if (sscanf(p + 4 + 2 * i, "%2x", &v) == 1) o[i] = (uint8_t)v; else good = false; }
    if (good) memcpy(s_off, o, sizeof o); s_told = t.find("told 1") != std::string::npos;
}

/* ---- the note for days without the internet ---- */
#pragma pack(push, 1)
struct Note { char is[4]; TmHonor h; uint8_t none; uint32_t day; uint8_t sum[32]; };
#pragma pack(pop)
bool seal(const Note& n, uint8_t out[32])      /* over what it says and over this PC's own numbers: another PC's note is none. Not on the title's thread */
{
    uint8_t b[128] = {}, kind[4] = {}, id[4][16] = {}; if (np_pcid(id, kind, 0) <= 0) return false; static const char salt[] = "Calypso aura note 1";
    size_t at = offsetof(Note, sum); memcpy(b, &n, at); memcpy(b + at, id, sizeof id); at += sizeof id; memcpy(b + at, salt, sizeof salt); at += sizeof salt; return tm_sha256(b, at, out);
}
void note_read()
{
    const std::string at = folder(); if (at.empty()) return; size_t n = 0; int e = 0; void* const d = read_file_safely((at + "aura.dat").c_str(), &n, &e); Note t; uint8_t sum[32]; if (d && n == sizeof t) memcpy(&t, d, n); const bool whole = d && n == sizeof t; free(d);
    if (!whole || memcmp(t.is, "AUR1", 4) || !seal(t, sum) || memcmp(sum, t.sum, 32)) return;
    const int64_t age = (int64_t)time(nullptr) - (int64_t)t.day * 86400; if (age < -86400 || age > NOTE_LASTS) return; s_note = t.h; s_note_there = true; fprintf(stderr, "[honor] aura.dat: aura %u, name %u, for play without the internet\n", t.h.aura, t.h.effect);
}
void note_write(TmHonor h, bool has)
{
    const std::string at = folder(); if (at.empty()) return; if (!has) { remove((at + "aura.dat").c_str()); return; }
    Note t = {}; memcpy(t.is, "AUR1", 4); t.h = h; t.day = (uint32_t)(time(nullptr) / 86400); if (seal(t, t.sum)) write_file_safely_to((at + "aura.dat").c_str(), &t, sizeof t, nullptr);
}

/* ---- the table ---- */
void tests()
{
    const char* e = tm_test_env("TM_HONOR_TEST"); if (!e) return; std::string all = e;
    for (size_t at = 0; at < all.size();) {
        size_t end = all.find(';', at); if (end == std::string::npos) end = all.size(); const std::string one = all.substr(at, end - at); at = end + 1; Entry t = {}; t.place = -1; t.h.speed = 3; static const uint32_t USUAL[3] = { 0xFF5A1Eu, 0xFF5A1Eu, 0xFF5A1Eu };
        unsigned v[3] = { 0, 0, 3 }, c[3] = { USUAL[0], USUAL[1], USUAL[2] }; char name[20] = ""; if (sscanf(one.c_str(), "%16[^:]:%u:%u:%u:%x:%x:%x", name, &v[0], &v[1], &v[2], &c[0], &c[1], &c[2]) < 2) continue;
        snprintf(t.name, sizeof t.name, "%s", name); if (name[0] == 'p' && name[1] >= '0' && name[1] <= '9') { t.place = atoi(name + 1); t.name[0] = 0; }
        t.h.aura = (uint8_t)v[0]; t.h.effect = (uint8_t)(v[1] > 12 ? 1 : v[1]); t.h.speed = (uint8_t)v[2]; for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) t.h.rgb[i][k] = (uint8_t)(c[i] >> (16 - 8 * k));
        s_test.push_back(t); fprintf(stderr, "[honor] TM_HONOR_TEST: %s has aura %u, name %u\n", name, v[0], v[1]); }
}
void table()
{
    const uint32_t now = np_vlan_honors_seq(); if (now == s_seq) return;
    static std::vector<np_honor_t> in; in.resize(NP_HONORS_MOST); uint32_t seq = 0; const int n = np_vlan_honors(in.data(), NP_HONORS_MOST, &seq); std::vector<Entry> t;
    for (int i = 0; i < n; i++) { Entry e = {}; e.place = -1; memcpy(e.name, in[i].name, 16); e.h.aura = in[i].aura; e.h.effect = in[i].effect > 12 ? (uint8_t)1 : in[i].effect; e.h.speed = in[i].speed < 1 || in[i].speed > 5 ? (uint8_t)3 : in[i].speed; memcpy(e.h.rgb, in[i].rgb, 9); memcpy(e.off, in[i].off, 16); if (*e.name) t.push_back(e); }
    fprintf(stderr, "[honor] the server's table %u: %d names\n", seq, n); { std::lock_guard k(s_mx); s_table.swap(t); s_count = n; s_any = n > 0; } s_seq = seq;
}
const Entry* named(const char* name)      /* under s_mx */
{
    for (const Entry& e : s_test) if (e.place < 0 && !strcmp(e.name, name)) return &e;
    for (const Entry& e : s_table) if (!strcmp(e.name, name)) return &e; return nullptr;
}
bool own(TmHonor* out)      /* of the first player at this PC, whatever he does */
{
    char me[17] = ""; np_vlan_name(me); std::lock_guard k(s_mx); for (const Entry& e : s_test) if (!strcmp(e.name, "me")) { *out = e.h; return true; }
    if (s_count >= 0 || !s_test.empty()) { const Entry* const e = *me ? named(me) : nullptr; if (e) *out = e->h; return e != nullptr; }
    if (!s_note_there) return false; *out = s_note; return true;      /* the server has said nothing yet: what it said last time */
}
bool said_by_server(uint32_t pc, char name[17])      /* as in tm_name.cpp */
{
    if (pc >= PLACES) return false; char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(CLIENTS + pc * 0xE8u + 0x10u + k); s[16] = 0; unsigned n[4]; char more;
    if (sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) != 4 || n[0] != 10 || n[1] != 77 || n[2] > 255 || n[3] > 255) return false;
    const uint8_t ip[4] = { 10, 77, (uint8_t)n[2], (uint8_t)n[3] }; return np_vlan_name_of(ip, name) != 0;
}
bool at(uint32_t place, TmHonor* out, uint8_t off[16])
{
    if (place >= PLACES) return false; const uint32_t who = PLAYERS + P_ROW * place; memset(off, 0, 16);
    { std::lock_guard k(s_mx); for (const Entry& e : s_test) if (e.place == (int)place) { *out = e.h; return true; } if (!s_any && s_test.empty() && !s_note_there) return false; }
    if ((int32_t)vm_read32(who + P_STATE) <= 0) return false;
    if (vm_read32(LOCAL) == who) { memcpy(off, s_off, 16); return own(out); }
    if (vm_read32(NET_TYPE) != 1u || !vm_read32(NET_STATE)) return false;
    char name[17]; if (!said_by_server(vm_read32(who + P_PC), name) || !*name) return false;
    for (uint32_t i = 0; i < 17u; i++) { if (vm_read16(who + P_NAME + 2u * i) != (uint8_t)name[i]) return false; if (!name[i]) break; }      /* somebody else at that PC: a guest, a computer driver the host runs */
    std::lock_guard k(s_mx); const Entry* const e = named(name); if (!e) return false; *out = e->h; memcpy(off, e->off, 16); return true;
}
}   // namespace

bool tm_honor_of(const char* name, TmHonor* out) { if (!name || !*name) return false; std::lock_guard k(s_mx); const Entry* const e = named(name); if (e) *out = e->h; return e != nullptr; }
bool tm_honors_any() { return s_any || !s_test.empty(); }
bool tm_honors_at(uint32_t place, TmHonor* out) { uint8_t off[16]; return at(place, out, off); }
int tm_honors_aura(uint32_t place, uint32_t car) { TmHonor h; uint8_t off[16]; return at(place, &h, off) && !bit(off, car) ? h.aura : 0; }
int tm_honors_own(uint32_t car) { TmHonor h; return own(&h) && !bit(s_off, car) ? h.aura : 0; }
bool tm_honors_have() { TmHonor h; return own(&h) && h.aura; }
bool tm_honors_wears(uint32_t car) { return !bit(s_off, car); }
void tm_honors_wear(uint32_t car, bool on)
{
    const uint32_t r = car - FIRST; if (r >= 128u || on == !bit(s_off, car)) return; s_off[r >> 3] ^= (uint8_t)(1u << (r & 7u)); keep(); np_vlan_aura_off(s_off); fprintf(stderr, "[honor] car %u: ghost aura %s\n", car, on ? "on" : "off");
}

void tm_honors_frame(ppu_context* ctx, bool menus)
{
    static bool once; if (!once) { once = true; tests(); fetch(); np_vlan_aura_off(s_off); std::thread(note_read).detach(); }
    table(); TmHonor h = {}; const bool has = own(&h);
    static TmHonor kept; static int was = -1; char me[17] = "";      /* what the server says about him goes into the note, and out of it */
    if (s_test.empty() && s_count >= 0 && (np_vlan_name(me), *me)) { const bool gives = has && (h.aura || h.effect); if (was != (int)gives || (gives && memcmp(&kept, &h, sizeof h))) { was = gives; kept = h; s_note_there = false; std::thread(note_write, h, gives).detach(); } }
    static int calm; calm = menus && has && h.aura && !tm_pc_options_is_open() ? calm + 1 : 0;      /* a few seconds in the menus without a question open */
    if (!s_told && calm > 200 && (s_test.empty() || tm_test_env("TM_HONOR_TOLD_TEST"))) { s_told = true; keep(); tm_notice("THE GHOST AURA IS YOURS.\n\nPut it on any vehicle when you choose your car."); fprintf(stderr, "[honor] he is told that the aura is his\n"); }
    if (!has && s_count >= 0 && s_told && *me) { s_told = false; keep(); }      /* it went to the next winner: should he win again, he is told again */
    tm_honors_marks_frame(ctx, menus);
}
