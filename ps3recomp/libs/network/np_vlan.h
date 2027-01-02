// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - a network of all players, for a title's LAN mode (server: Calypso's server/, JOIN_LAN)
 *
 * PS3_NET_LAN=host[:port]   (port 36100) the server; PS3_NET_ONLINE=1 is needed too.
 *
 * Every player gets an address in 10.77.0.0/16. sysNet hands what the title's sockets send to this module. The server only
 * says who is there, brings players together and keeps the list of rooms: a title's broadcast that looks for rooms ends
 * here and is answered from that list. Everything else goes straight from player to player over UDP (np_path.h), through
 * their routers, or, for two who cannot reach each other, through the host of their room. Nobody opens a port. Packets
 * only: a TCP connection of the title is refused.
 *
 * PS3_NET_DUP=0|1   never / always send every packet twice (else: when the line loses some, and the first few to somebody
 *                   after a silence)
 * PS3_NET_DOOR=0    leave the router alone (np_portmap.h)
 * PS3_NET_V6=0      IPv4 only (tests: =1 with PS3_NET_BIND, IPv6 on ::1)
 * PS3_NET_LOG=1     more lines ([vlan]): every candidate and measurement
 * PS3_NET_VIA=address:port   test: every datagram goes there, with address [4] | port u16 in front (np_vlan.c)
 * PS3_NET_BIND=address       test: all of it from this address of the PC, 127.x.x.x (with PS3_NET_VIA: the connection to the server)
 */
#ifndef PS3RECOMP_NP_VLAN_H
#define PS3RECOMP_NP_VLAN_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

int      np_vlan_on(void);                    /* the variable is set; starts the connection the first time */
enum { NP_VLAN_CONNECTING = 0, NP_VLAN_JOINED = 1, NP_VLAN_WRONG_VERSION = 2, NP_VLAN_NO_SERVER = 3, NP_VLAN_OFF = 4, NP_VLAN_NOT_YET = 5 /* PS3_NET_LAN=none: there is no server to ask */, NP_VLAN_BANNED = 6 /* the server keeps this player out: np_vlan_ban */, NP_VLAN_ELSEWHERE = 7 /* his name plays on another PC just now (np_vlan_name says which); tried again every 10 s */ };
int      np_vlan_state(void);                 /* JOINED also while the server is away (or has become a newer one), as long as there are connections to other players */
int      np_vlan_ban(char* why, uint32_t size, uint32_t* left);      /* 1: he is kept out, also while np_vlan_state says JOINED for the match he is in; why (UTF-8 on one line, 641 bytes hold every one, "": none was given) and how many seconds yet, 0: for good. Either may be NULL. Any thread */
void     np_vlan_keep_off(void);              /* the program does not want this copy to play with others: no connection (state NP_VLAN_OFF) */
void     np_vlan_ip(uint8_t ip[4], int wait_ms);     /* this player's address; before there is one 10.77.254.1 */
void     np_vlan_stop(void);                  /* the program ends: tells the other players, closes the router's door (at most 1.5 s). exit() does it by itself */

/* Packets. The ports are the title's (a second one for P2P sockets, else 0). From any thread, never waits. A packet to one player
 * makes the connection to him if there is none and waits for it (at most 2 s); of those to everybody only a search for rooms means
 * something: the server's list answers it, now or as soon as there is a server again; 0 = it goes nowhere.
 * All of these take the network's lock for some microseconds: no thread below normal priority may call them. On a busy PC
 * Windows can stop such a thread in the middle, and everybody's packets wait for it. Without the lock are only np_vlan_on (from the second time on),
 * np_vlan_state, np_vlan_files, np_vlan_files_again and np_vlan_lists. */
int      np_vlan_send(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len);
/* sysNet's: a packet for one of its sockets. On the network's own thread or on the one that talks to the server (the rooms), which hold no lock then: be quick. */
typedef void (*np_vlan_packet_fn)(const uint8_t from_ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len);
void     np_vlan_handlers(np_vlan_packet_fn packet);
/* The program's own packets to a player (6 to 1200 bytes), beside the title's: only where a connection is up, may get lost. 1 = it went out.
 * What comes in goes to the handler of its first byte, on the network's own thread: copy it and go. from_ip is true (only the two of them can seal a packet); an address inside a packet is not. */
int      np_vlan_side(const uint8_t ip[4], const void* data, uint32_t len);
typedef void (*np_vlan_side_fn)(const uint8_t from_ip[4], const void* data, uint32_t len);
enum { NP_VLAN_SHARE = 1 /* np_share.h's, 1 to 5, and whatever has no letter of its own */, NP_VLAN_VOICE = 'V' /* speech (voice_chat.h) */, NP_VLAN_DOOR = 'D' /* a room's password, and who was thrown out */, NP_VLAN_JOIN = 'J' /* the line of those who want in */, NP_VLAN_WATCH = 'W' /* who only watches */, NP_VLAN_REPORT = 'R' /* the number of a match */, NP_VLAN_CAGE = 'C' /* how long the ring of ELECTRIC CAGE has run */ };
void     np_vlan_side_to(uint8_t letter, np_vlan_side_fn fn);      /* one handler for each of these letters; NULL: they are dropped */
/* 'D', 'J', 'W', 'R' and 'C' begin alike: letter | version | kind | arg | ask u32, then what the kind has; numbers big-endian. ask: 0 where it says nothing; an answer has its question's. Another version or an unknown kind: drop it.
 *   'D' HELLO      guest -> host   -                                      'J' WANT    guest -> host   arg: bit 0 = he wants to watch, bit 1 = this host has called him already
 *       CHALLENGE  host -> guest   arg: locked | room [16] | nonce [16]       ANSWER  host -> guest   arg: NP_J_... | n u8 (his place in line) | 0 0 0
 *       PROOF      guest -> host   nonce [16] | mac [32]                      LEAVE   guest -> host   3 times in 200 ms
 *                                                                          'R' MATCH   host -> all     number of this match [8] | its seconds so far u32      at its start and every 3 s
 *                                                                          'C' CLOCK   host -> all     arg: 1, from the host (0: to a new one) | ask = the room's number | ms u32 | step u8 | 0 0 0      every 2 s and at each move
 *       ANSWER     host -> guest   arg: NP_D_... | room [16]
 *       KICKED     host -> guest   room [16], 5 times in 1 s              'W' WATCH   to everybody    arg: 0, 1 | place u8 | 0 0 0      when it changes and every 2 s */
enum { NP_SIDE_VERSION = 1, NP_SIDE_HEAD = 8,
       NP_D_HELLO = 1, NP_D_CHALLENGE = 2, NP_D_PROOF = 3, NP_D_ANSWER = 4, NP_D_KICKED = 5, /* what the answer says */ NP_D_COME = 0, NP_D_WRONG = 1, NP_D_OUT = 2, NP_D_WAIT = 3,
       NP_J_WANT = 1, NP_J_ANSWER = 2, NP_J_LEAVE = 3, /* the answer */ NP_J_COME = 1, NP_J_WAIT = 2, NP_J_FULL = 3, NP_J_OUT = 4,
       NP_W_WATCH = 1, NP_R_MATCH = 1, NP_C_CLOCK = 1 };
static inline uint8_t* np_side_head(uint8_t* b, uint8_t letter, uint8_t kind, uint8_t arg, uint32_t ask) { b[0] = letter; b[1] = NP_SIDE_VERSION; b[2] = kind; b[3] = arg; b[4] = (uint8_t)(ask >> 24); b[5] = (uint8_t)(ask >> 16); b[6] = (uint8_t)(ask >> 8); b[7] = (uint8_t)ask; return b + NP_SIDE_HEAD; }
static inline uint32_t np_side_ask(const uint8_t* b) { return (uint32_t)b[4] << 24 | (uint32_t)b[5] << 16 | (uint32_t)b[6] << 8 | b[7]; }

/* What this game saw of the others in a match that is over (tm_report.cpp), for the server to lay beside what the others saw. Only when the server has asked for it at the beginning of this connection; without that nothing is kept.
 * text: plain lines. It goes out 0 to 20 s later, by chance: not a whole room at once. The newest four wait while the line to the server is broken. */
enum { NP_REPORT_MAX = 8192 };
int      np_vlan_reports(void);
void     np_vlan_report(const char* text, uint32_t len);

/* While we are the host of a room: whose packets our title gets. Only the title's own; what is said above and the measuring of the lines go on. Asked in this order: thrown out, the room is locked and he has not been let in, it is not his turn.
 * An address is its last two bytes, as one number. All zero (as at the start): the door is open for everybody. */
void     np_vlan_door(int locked, const uint16_t* in, int n /* to 32 */, const uint16_t* out, int m /* to 64 */);      /* tm_door.cpp */
void     np_vlan_line(int on, const uint16_t* in, int n /* to 32 */);                                                   /* tm_join.cpp */
/* The number of our room, which goes to the server behind what our title says about it, and whom we have thrown out of it: the server lets their PCs neither see nor meet it. NULL: it has none. The list is the whole one each time. */
void     np_vlan_kick(const uint8_t room[16], const uint8_t (*out)[4], int n /* to 64 */);

/* The names the server knows, one for each PC (0 to 3 of them are off as long as the server says nothing about names). Any thread. */
enum { NP_NAME_UNKNOWN = 0 /* not asked yet */, NP_NAME_OFF = 1 /* this server has none: everybody is called what he says */, NP_NAME_HAS = 2, NP_NAME_NEEDED = 3 /* he has to choose one before he can play with others */ };
int      np_vlan_name(char out[17]);                             /* one of these; out (may be NULL): his name, else "" */
void     np_vlan_name_ask(const char* name, int take);           /* is it free (0); it shall be mine (1). The answer comes once: */
int      np_vlan_name_says(char name[17], int* take);            /* -1: none yet; 0 free, 1 yours, 2 taken, 3 too close to somebody's, 4 no name, 5 not for players, 6 too many new ones from this house, 7 cannot be kept just now, 8 you have one already: name */
int      np_vlan_name_of(const uint8_t ip[4], char out[17]);     /* another player's, as the server gave it when we met him; 0: not known */
const char* np_own_name(void);                                   /* the server's name for this player, else PS3_NP_ONLINE_ID, else "" */

/* Who has been given a ghost aura and a name in colors, as the server says it: by the NAME it knows a player by, never by an address. Only what stands here counts, nothing another game says.
 * The table stays while the server is away. Nobody has anything: 0 of them, which is not the same as -1 (not told yet, or a server that knows none of this: then nobody has anything either). */
typedef struct { char name[17]; uint8_t aura /* 0 none, 1 ghost; one you do not know: draw 1 */, effect /* 0 none, 1 to 12, rsx_names_params.h */, speed /* 1 to 5 */, rgb[3][3], off[16] /* a bit for each vehicle, number - 900: there he wears none */; } np_honor_t;
enum { NP_HONORS_MOST = 80 };
int      np_vlan_honors(np_honor_t* out, int most, uint32_t* seq);   /* how many, -1: none yet; seq: np_vlan_honors_seq of this table. Any thread but one below normal priority */
uint32_t np_vlan_honors_seq(void);                               /* without the lock: another number = another table, 0 = none yet */
void     np_vlan_aura_off(const uint8_t off[16]);                /* on which vehicles this player wears none: goes out now, if it is something new, and at each new connection */

/* The server asks what the program's files are. Who answers: tm_files.cpp; without a handler nobody does. */
typedef struct { uint8_t state[8], sum[5][32]; } np_files_t;     /* exe, code, program, cars, data | memory, switches, extra. state: 0 the sum counts, 1 not there, and that is right, 2 cannot be read, 3 still looking, 4 odd since the setup, 5 changed */
typedef void (*np_vlan_files_fn)(np_files_t* out);               /* on the server's thread: at once, nothing from the disc */
void     np_vlan_files_handler(np_vlan_files_fn fn);
void     np_vlan_files_again(void);                              /* something of it is new: the server hears it, if it has asked */
int      np_vlan_files(uint32_t* kinds);                         /* 0 nothing against him, 1 changed (kinds: a bit for each), 2 they could not be checked, 3 the server waits for the first answer. kinds may be NULL. Any thread, also one of the lowest priority: no lock */

/* How good the connection to a player is. */
typedef struct {
    int state;                  /* 0 none yet, 1 being made, 2 up, 3 through the host, 4 no way */
    int bars;                   /* 0-5, -1 = not known yet */
    int rtt_ms, jitter_ms;      /* there and back, and how much it varies; -1 = not known yet */
    int loss_pm;                /* lost packets per thousand, the worse direction */
} np_vlan_quality_t;
int      np_vlan_quality(const uint8_t ip[4], np_vlan_quality_t* q);   /* what is known about the connection to this player; 0 = nothing */
void     np_vlan_look(const uint8_t ip[4]);                            /* the player looks at this host in the list: make a path and measure it (call it as often as you like; it counts for 5 s) */
void     np_vlan_set_host(const uint8_t ip[4]);                        /* who the host of our room is; NULL = nobody. Our own address = we are: then our room is in the server's list. (Never called: it is there as long as the title answers searches, and nobody passes packets on) */
uint32_t np_vlan_lists(void);                                          /* how many whole lists of rooms the title has been given (one for each of its searches, at most one a second) */
int      np_vlan_listed(const uint8_t ip[4]);                          /* is this player's room in the last one? 1 yes, 0 no: it is gone, -1 not known (no list yet, the server is away or has just come back) */

#ifdef __cplusplus
}
#endif
#endif
