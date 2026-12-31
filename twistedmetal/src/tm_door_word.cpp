// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a room's door decides (tm_door_word.h). The word itself never leaves the PC it is typed on: the guest shows with a number the host has thrown for him alone that he can make the same key. */
#include <algorithm>
#include <cstring>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#include "np_vlan.h"
#include "tm_door_word.h"

static BCRYPT_ALG_HANDLE hmac() { static const BCRYPT_ALG_HANDLE h = [] { BCRYPT_ALG_HANDLE a = nullptr; return BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0 ? nullptr : a; }(); return h; }
bool tm_door_random(void* out, uint32_t n) { return BCryptGenRandom(nullptr, (PUCHAR)out, n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0; }
bool tm_door_derive(const void* word, uint32_t n, const void* salt, uint32_t salt_n, uint32_t rounds, void* out, uint32_t out_n) { return hmac() && BCryptDeriveKeyPBKDF2(hmac(), (PUCHAR)word, n, (PUCHAR)salt, salt_n, rounds, (PUCHAR)out, out_n, 0) >= 0; }
void tm_wipe(std::string& s) { s.resize(s.capacity()); SecureZeroMemory(s.data(), s.size()); s.clear(); }
void tm_wipe(std::wstring& s) { s.resize(s.capacity()); SecureZeroMemory(s.data(), 2 * s.size()); s.clear(); }

std::string tm_door_word(const std::wstring& typed)
{
    size_t a = 0, b = typed.size(); while (a < b && typed[a] == L' ') a++; while (b > a && typed[b - 1] == L' ') b--;
    wchar_t w[33]; int n = 0; for (; a < b && n < 32; a++) w[n++] = typed[a] >= L'a' && typed[a] <= L'z' ? (wchar_t)(typed[a] - 32) : typed[a];
    std::string s; s.reserve(100); char u[100]; const int m = n ? WideCharToMultiByte(CP_UTF8, 0, w, n, u, sizeof u, nullptr, nullptr) : 0; s.assign(u, (size_t)std::max(m, 0));
    SecureZeroMemory(w, sizeof w); SecureZeroMemory(u, sizeof u); return s;
}
bool tm_door_key(const std::string& word, const TmRoomId& room, TmRoomKey& key) { return !word.empty() && tm_door_derive(word.data(), (uint32_t)word.size(), room.data(), 16, 100000, key.data(), 32); }
bool tm_door_mac(const TmRoomKey& key, const uint8_t nonce[16], uint32_t guest, uint32_t host, uint8_t mac[32])
{
    static const char what[] = "calypso room 1"; uint8_t b[sizeof what - 1 + 24], * p = b; memcpy(p, what, sizeof what - 1); p += sizeof what - 1; memcpy(p, nonce, 16); p += 16;
    for (const uint32_t ip : { guest, host }) for (int k = 24; k >= 0; k -= 8) *p++ = (uint8_t)(ip >> k);
    return hmac() && BCryptHash(hmac(), (PUCHAR)key.data(), 32, b, sizeof b, mac, 32) >= 0;
}

void TmDoor::begin(const TmRoomId& id, bool has_word) { *this = {}; room = id; locked = has_word; }
TmDoor::Peer& TmDoor::peer(uint32_t ip, int64_t t)
{
    for (Peer& p : peers) if (p.ip == ip) { p.last = t; return p; }
    if (peers.size() >= MOST) {      /* the one who has said nothing for longest, and is not in */
        auto old = std::min_element(peers.begin(), peers.end(), [t](const Peer& a, const Peer& b) { return (a.in > t) != (b.in > t) ? b.in > t : a.last < b.last; }); peers.erase(old); }
    Peer p{}; p.ip = ip; p.last = t; peers.push_back(p); return peers.back();
}
bool TmDoor::kicked(uint32_t ip) const { return std::find(out.begin(), out.end(), ip) != out.end(); }
bool TmDoor::let_in(uint32_t ip, int64_t t) const { if (kicked(ip)) return false; if (!locked) return true; for (const Peer& p : peers) if (p.ip == ip) return p.in > t; return false; }
void TmDoor::keep(uint32_t ip, int64_t t, int64_t until) { Peer& p = peer(ip, t); p.in = std::max(p.in, until); }
void TmDoor::kick(uint32_t ip) { if (!kicked(ip)) { if (out.size() >= 64) out.erase(out.begin()); out.push_back(ip); } for (Peer& p : peers) if (p.ip == ip) p.in = 0; }
std::vector<uint16_t> TmDoor::in(int64_t t) const { std::vector<uint16_t> v; for (const Peer& p : peers) if (p.in > t && v.size() < IN_MOST && !kicked(p.ip)) v.push_back((uint16_t)p.ip); return v; }

TmDoor::Say TmDoor::hello(uint32_t ip, uint32_t ask, int64_t t, uint8_t nonce[16], uint8_t& arg)
{
    if (kicked(ip)) { arg = NP_D_OUT; return ANSWER; }
    memset(nonce, 0, 16); arg = locked; if (!locked) return CHALLENGE; if (!ready) return NOTHING;      /* the key is still being made: he asks again */
    Peer& p = peer(ip, t); if (p.wait > t || (wait_all > t && p.in <= t)) { arg = NP_D_WAIT; return ANSWER; }
    if (!p.fresh || p.ask != ask || t > p.made + 60000) { if (p.answered == ask && ask) return NOTHING; /* this try is over */ if (!tm_door_random(p.nonce, 16)) return NOTHING; p.fresh = true; p.ask = ask; p.made = t; }
    memcpy(nonce, p.nonce, 16); return CHALLENGE;
}
TmDoor::Say TmDoor::proof(uint32_t ip, uint32_t me, uint32_t ask, const uint8_t nonce[16], const uint8_t mac[32], int64_t t, uint8_t& arg)
{
    if (kicked(ip)) { arg = NP_D_OUT; return ANSWER; } if (!locked) { arg = NP_D_COME; return ANSWER; } if (!ready) return NOTHING;
    Peer& p = peer(ip, t); if (ask && p.answered == ask) { arg = p.answer; return ANSWER; }      /* his answer got lost: the same one, and it does not count again */
    if (p.wait > t || (wait_all > t && p.in <= t)) { arg = NP_D_WAIT; return ANSWER; }
    if (!p.fresh || p.ask != ask || t > p.made + 60000 || memcmp(p.nonce, nonce, 16)) return NOTHING;      /* not the number that was thrown for him, or a used one */
    uint8_t want[32]; if (!tm_door_mac(key, p.nonce, ip, me, want)) return NOTHING; uint8_t other = 0; for (int i = 0; i < 32; i++) other |= want[i] ^ mac[i];
    p.fresh = false; p.answered = ask; p.answer = other ? NP_D_WRONG : NP_D_COME; arg = p.answer; if (!other) { p.in = std::max(p.in, t + 60000); p.wrong = 0; return ANSWER; }
    if (++p.wrong >= 5) { p.wrong = 0; p.wait = t + 30000; }
    wrongs.push_back(t); wrongs.erase(wrongs.begin(), std::find_if(wrongs.begin(), wrongs.end(), [t](int64_t w) { return w > t - 60000; })); if (wrongs.size() > 30u) { wrongs.clear(); wait_all = t + 30000; }
    return ANSWER;
}
