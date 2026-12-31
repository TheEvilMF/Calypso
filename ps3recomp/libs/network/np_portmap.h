// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - a door in the player's router, so that others can reach this PC without anybody configuring anything
 *
 * The router is asked with PCP, NAT-PMP and UPnP; the first that opens the door has it. It is asked for the port the PC itself uses; if somebody else
 * has that one outside, the door gets another. The door is kept open (also after the router was restarted, or in another network) until np_portmap_stop.
 *
 * PS3_NET_ROUTER=a.b.c.d[:port[:port]]   tests: this is the router (UDP ports of PCP/NAT-PMP and of the UPnP search; else 5351 and 1900), asked from
 *                                        PS3_NET_BIND if that is set. 0 = no doors.
 * With PS3_NET_VIA set and no PS3_NET_ROUTER there are no doors either: a test with a made-up network never touches the real router.
 */
#ifndef PS3RECOMP_NP_PORTMAP_H
#define PS3RECOMP_NP_PORTMAP_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* A door is open, or its outside is another one now. Called from the module's own thread; it must not wait long, nor call the two functions below.
 * outside_ip is what the router says: 0.0.0.0 = it does not say (the address others see is the right one then); a private address = this router is
 * behind another one, and the door alone does not lead out to the internet. Nothing is said when a door is lost (an address that does not answer costs
 * nothing), nor when it is soon open again as it was. */
typedef void (*np_portmap_fn)(const uint8_t outside_ip[4], uint16_t outside_port);

/* UDP port of this PC, the same one wanted outside. Returns at once. Again with the same port: look now whether the door is still there. */
void np_portmap_start(uint16_t port, np_portmap_fn fn);
/* Closes the door; at most 1.5 s, and no call of fn after it. exit() does it too. Do not hold a lock that fn waits for. */
void np_portmap_stop(void);

#ifdef __cplusplus
}
#endif
#endif
