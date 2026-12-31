// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
/*
 * Who does what nobody can do: what this PC sees of the others' cars in one online match, and the text for the server that comes of it (tm_report.cpp gives it what it needs; tests/report plays matches to it).
 * No memory of the game in here, no clock, no file: packets as they came, a few numbers of the title's tables, and times.
 *
 * AN HONEST PLAYER MUST NOT GET INTO THE TEXT: whoever looks after the server bans for ever on it. So:
 *  - a word about a place counts only from the PC that place belongs to; nobody can make somebody else look guilty;
 *  - what is older than what is known, or comes twice, is left out, as the title does it;
 *  - times are those of the sender's own clock (message 0x01): packets that were late or came in one bundle change nothing;
 *  - what only one glance shows is nothing: every check needs many of them in a row, and one glance to the contrary takes back more than one gives;
 *  - each limit lies above what the title's own tables allow, by the factor that is written at it.
 * Why each limit cannot be reached by honest play: our notes, "The game".
 */
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace tm_report {
enum { MOST = 32 /* places and PCs are bits of 32 */ };
enum Kind : uint8_t { NOBODY, PERSON, BOT, WATCHER };
enum Word { GOD, HEAL, SPEED, AMMO, RATE, TURBO, WORDS };
enum Item : uint8_t { NOTHING, WEAPON, HEALTH, FUEL };      /* what lies there to be picked up, as far as it matters here */

struct Place {
    int client = -1; Kind kind = NOBODY; uint8_t side = 2; uint16_t car = 0 /* 900.. */;
    float whole = 0 /* his whole health in points; 0: nothing is said about it (cars of several parts, each with health of its own) */, top = 0, fast = 0 /* feet a second by the title's table, without and with turbo; 0: not known */, tank = 0 /* seconds a full one lasts */;
    bool safe = false /* a special of his by which no hit counts just now */, flies = false /* a helicopter: no top speed, and who hangs on its magnet is as fast as it */, line = true /* what goes between him and this PC gets there, both ways */;
    int32_t score = 0; uint16_t kills = 0, deaths = 0; char name[33] = {};
    bool there = false; float x = 0, y = 0 /* where this PC's own picture has his car, feet */;
};
struct World {
    int me = -1 /* place */, client = -1 /* this PC's number */, host = -1; bool runs = false, teams = false, few_shots = true /* no endless weapons, no mode with one weapon for all */, full_hits = true /* a hit takes what it says */, heals = false /* a place on this map gives health bit by bit to whoever stands on it */;
    float interval[256] = {} /* seconds between two shots of a weapon type, the title's table */; uint16_t size[256] = {} /* of each message, bytes */; Item item[256] = {} /* by its number on this map */; Place at[MOST];
};

class Core {
public:
    Core(); ~Core();
    void begin(double now);                                               /* a match of this PC begins */
    void world(const World& w, double now);                               /* what the title's tables say; a few times a second */
    void packet(int client, const uint8_t* p, uint32_t len, double now);  /* a datagram of the kind that can get lost, already looked through (tm_net_check.cpp) */
    void hit(int place, int by, float points, double now);                /* this PC's own picture: a shot hits this car. by: who fired, any number that is his */
    void laid(int place, int type, double now);                           /* this PC's own picture: a shot of type 38 or 39 lies there that was not there before. Its own ones come in no packet; those of others are left to their word */
    void frame(double now, uint32_t clock);                               /* once a frame; clock: the title's own of this session, ms */
    /* end: over, left. name: this player's. first: the second of the match at which begin() was. */
    std::string text(const char* id, int mode, int map, double seconds, double first, const char* end, const char* name) const;
    int  found() const;                                                   /* how many lines "saw" it would have */
    std::string nearest() const;                                          /* our own tests: how near to each limit everybody came, 1 = there */
    std::string news();                                                   /* what has been found since the last call, for the log; no names */
private:
    struct In; std::unique_ptr<In> d;
};
}
