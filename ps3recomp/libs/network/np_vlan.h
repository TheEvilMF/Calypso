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
enum { NP_VLAN_CONNECTING = 0, NP_VLAN_JOINED = 1, NP_VLAN_WRONG_VERSION = 2, NP_VLAN_NO_SERVER = 3, NP_VLAN_OFF = 4, NP_VLAN_NOT_YET = 5 /* PS3_NET_LAN=none: there is no server to ask */ };
int      np_vlan_state(void);                 /* JOINED also while the server is away (or has become a newer one), as long as there are connections to other players */
void     np_vlan_keep_off(void);              /* the program does not want this copy to play with others: no connection (state NP_VLAN_OFF) */
void     np_vlan_ip(uint8_t ip[4], int wait_ms);     /* this player's address; before there is one 10.77.254.1 */
void     np_vlan_stop(void);                  /* the program ends: tells the other players, closes the router's door (at most 1.5 s). exit() does it by itself */

/* Packets. The ports are the title's (a second one for P2P sockets, else 0). From any thread, never waits. A packet to one player
 * makes the connection to him if there is none and waits for it (at most 2 s); of those to everybody only a search for rooms means
 * something: the server's list answers it, now or as soon as there is a server again; 0 = it goes nowhere.
 * All of these take the network's lock for some microseconds: no thread below normal priority may call them. On a busy PC
 * Windows can stop such a thread in the middle, and everybody's packets wait for it. */
int      np_vlan_send(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len);
/* sysNet's: a packet for one of its sockets. On the network's own thread or on the one that talks to the server (the rooms), which hold no lock then: be quick. */
typedef void (*np_vlan_packet_fn)(const uint8_t from_ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len);
void     np_vlan_handlers(np_vlan_packet_fn packet);
/* The program's own packets to a player (6 to 1200 bytes), beside the title's: only where a connection is up, may get lost. 1 = it went out.
 * What comes in goes to the handler, on the network's own thread: copy it and go. */
int      np_vlan_side(const uint8_t ip[4], const void* data, uint32_t len);
typedef void (*np_vlan_side_fn)(const uint8_t from_ip[4], const void* data, uint32_t len);
void     np_vlan_side_handler(np_vlan_side_fn fn);
#define NP_VLAN_VOICE 'V'     /* those that begin with this byte are speech (voice_chat.h) and have a handler of their own; np_share.h's begin with 1 to 5 */
void     np_vlan_voice_handler(np_vlan_side_fn fn);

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
