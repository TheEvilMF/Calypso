// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/* What a room's door decides, without the game and without a line: the key made of a password, and the host's answers to those who stand in front of it. tm_door_word.cpp; tests/door. */
#include <array>
#include <cstdint>
#include <string>
#include <vector>
typedef std::array<uint8_t, 16> TmRoomId;
typedef std::array<uint8_t, 32> TmRoomKey;

/* A word as it was typed: without blanks at its ends, a to z as capitals (a controller writes no small ones), in UTF-8. Empty: no password. Whoever has it wipes it (tm_wipe). */
std::string tm_door_word(const std::wstring& typed);
void tm_wipe(std::string& s);
void tm_wipe(std::wstring& s);
bool tm_door_random(void* out, uint32_t n);
bool tm_door_derive(const void* word, uint32_t n, const void* salt, uint32_t salt_n, uint32_t rounds, void* out, uint32_t out_n);      /* PBKDF2-HMAC-SHA256 */
bool tm_door_key(const std::string& word, const TmRoomId& room, TmRoomKey& key);                                                      /* 0.02 s, in Wine 0.14: never on the game's thread */
bool tm_door_mac(const TmRoomKey& key, const uint8_t nonce[16], uint32_t guest, uint32_t host, uint8_t mac[32]);

struct TmDoor {      /* the host's. Addresses as one number, times in ms */
    enum { MOST = 64, IN_MOST = 32 };
    enum Say { NOTHING, CHALLENGE /* the room's number and `nonce` */, ANSWER /* `arg`: NP_D_... */ };
    struct Peer { uint32_t ip, ask, answered; uint8_t nonce[16], answer; bool fresh; int wrong; int64_t made, wait, in, last; };
    bool locked = false, ready = false; TmRoomId room{}; TmRoomKey key{};
    std::vector<Peer> peers; std::vector<uint32_t> out; std::vector<int64_t> wrongs; int64_t wait_all = 0;

    void begin(const TmRoomId& id, bool has_word);
    Say  hello(uint32_t ip, uint32_t ask, int64_t t, uint8_t nonce[16], uint8_t& arg);
    Say  proof(uint32_t ip, uint32_t me, uint32_t ask, const uint8_t nonce[16], const uint8_t mac[32], int64_t t, uint8_t& arg);
    bool kicked(uint32_t ip) const;
    bool let_in(uint32_t ip, int64_t t) const;               /* an open room: everybody who was not thrown out */
    void keep(uint32_t ip, int64_t t, int64_t until);        /* he stays let in until then at least */
    void kick(uint32_t ip);
    std::vector<uint16_t> in(int64_t t) const;               /* for np_vlan_door */
private:
    Peer& peer(uint32_t ip, int64_t t);
};
