// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - files from player to player, beside the title's own packets and out of their way
 *
 * Only the thinking, like np_path: no sockets, no clock, no threads, no lock, no allocation but the file being fetched. The
 * caller brings the time (microseconds, never goes back, above 100 s) and holds one lock. What is in a file is the title's
 * business: here it has a name (the first 16 bytes of its SHA-256), a size, and a number `what` that the title understands.
 *
 * One packet = one packet of np_path of kind 7, sealed like the others. It is never waited for, never sent twice, and goes
 * only where there is a way already. Inside, all big-endian, the first byte says what it is:
 *   1 HAVE    serial u8 | heard u8 | count u8 | count x (what u16 | size u32 | name [16]), count 0: 2 zeros        what others should fetch from me (heard: the serial of your list that I know,
 *                    0 = none). Again every second until
 *   2 HEARD   serial u8 | 4 zeros
 *   3 WANT    job u16 | name [16] | top u32 | got u32 | late u16 | n u8 | n bytes, one bit per missing piece, lowest first        every 200 ms while something is missing; n = 0: done
 *   4 PIECE   job u16 | piece u16 | number u32 | time u32 | up to 1024 bytes
 *   5 NO      job u16 | why u8 | 2 zeros        1 = I have not got that, 2 = wait, others are first
 * number: counts the pieces sent for this job. top: the highest number that came, got: how many came: what is missing between is lost.
 * late: how much longer than at best the pieces are under way (the least of the last 200 ms, in 0.1 ms; 65535: none came) = how full the line is.
 */
#ifndef PS3RECOMP_NP_SHARE_H
#define PS3RECOMP_NP_SHARE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define NS_PIECE    1024
#define NS_FILE_MAX (1u << 20)
#define NS_PIECES   (NS_FILE_MAX / NS_PIECE)
#define NS_PEERS    32          /* players in the room */
#define NS_HAVES    4           /* files one player may offer */
#define NS_JOBS     64          /* files to fetch */
#define NS_ACTIVE   3           /* at once, each from somebody else */
#define NS_GIVES    3           /* players served at once */
#define NS_GIVE_MAX (16u << 20) /* bytes one player gets from us in 10 minutes, whatever he asks for; a file he has begun he may finish */
#define NS_WIRE_MAX (1 + 12 + NS_PIECE)

typedef struct { uint16_t what; uint32_t size; uint8_t name[16]; } ns_file;

typedef struct {
    uint16_t ip; uint8_t told, tells; uint64_t tell_at;                             /* our list: the serial he has heard */
    uint8_t  serial, n; ns_file f[NS_HAVES];                                        /* his */
    /* what he gets from us */
    uint8_t  name[16], on, fine; uint16_t job, pieces, at, late; const uint8_t* d; uint32_t size, no, top, got, rate, given;
    uint64_t since, asked, first, due, last, cut, no_at, said;                              /* said, fine: his last word on the line, and whether it was good */
    uint8_t  miss[NS_PIECES / 8]; uint32_t num[NS_PIECES];                          /* num: the number a piece last went with, 0 = not yet */
} ns_peer;

typedef struct {
    ns_file  f; uint16_t owner, from, job; uint8_t state, tries; uint8_t* d;        /* state: 0 free, 1 waits, 2 is being fetched */
    uint32_t left, top, got; uint64_t ask, heard, again, began; int64_t base[2], low; uint64_t base_at;
    uint8_t  miss[NS_PIECES / 8];
} ns_job;

typedef struct np_share {
    /* the caller's */
    void* user;
    void (*out)(void* user, uint16_t to, const void* b, uint32_t len);
    int  (*way)(void* user, uint16_t ip);                                           /* to this player: 0 none, 1 direct, 2 through the host */
    const uint8_t* (*have)(void* user, const uint8_t name[16], uint32_t* size);     /* a file we can give away; stays where it is until np_share_forget */
    void (*name)(void* user, const uint8_t* d, uint32_t size, uint8_t name[16]);
    void (*heard)(void* user, uint16_t from, const ns_file* f, int n);              /* what a player offers: ask for what you want with np_share_get */
    void (*got)(void* user, uint16_t from, const ns_file* f, uint8_t* d);           /* complete and with the right name; from: who gave it; d is yours (free) */
    void (*bad)(void* user, uint16_t from, const ns_file* f);                       /* complete, but something else than its name says */
    /* its own; to look at, not to change */
    uint16_t me, host, jobs; uint8_t serial, n, quiet; ns_file f[NS_HAVES];
    uint64_t now, due, free_at, calm_at; uint32_t sent, resent, fetched;
    uint32_t line, went; uint8_t fast; uint64_t line_at, line_cut;                  /* what our own line seems to carry (bytes/s), what went out since line_at */
    ns_peer p[NS_PEERS]; ns_job j[NS_JOBS];
} np_share;

void np_share_init(np_share* s, uint16_t me);
void np_share_mine(np_share* s, const ns_file* f, int n);                           /* what we offer from now on (0 = nothing) */
void np_share_room(np_share* s, uint64_t now, const uint16_t* ip, int n, uint16_t host);     /* who is in the room */
void np_share_quiet(np_share* s, int on);                                           /* a match is running: hold back */
int  np_share_get(np_share* s, uint16_t from, const ns_file* f, int first);         /* fetch it (asked for already: once is enough); first = before all that wait */
void np_share_drop(np_share* s, const ns_file* f);                                  /* no longer wanted; may call out() to stop the one who is sending it */
void np_share_forget(np_share* s, const uint8_t name[16]);                          /* we do not have this file any more: nobody gets it from here on, its memory may go */
void np_share_packet(np_share* s, uint64_t now, uint16_t from, const uint8_t* b, uint32_t len);
void np_share_tick(np_share* s, uint64_t now);                                      /* at s->due, or any time */

#ifdef __cplusplus
}
#endif
#endif
