// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ps3_host_yield(): one turn of a short busy wait.
 *
 * SwitchToThread hands the processor to any thread that is ready on it, one of a lower priority included, and that
 * thread keeps it until its turn is over (10 to 30 ms) or it waits for something -- the caller is not put back when
 * what it waits for has happened. On a thread with a processor of its own (g_host_own_core) nothing of this program
 * can be queued behind it, so yielding there only lets other programs in: a wait for a few microseconds then took
 * 10 to 30 ms several times a minute (Twisted Metal, recorded 2026-12-22: most of the slowest frames). Such a thread pauses
 * instead; everybody else yields as before. PS3_OWN_CORE_SPIN=0: everybody yields. Defined in syscalls/sys_timer.c. */
#ifndef PS3_HOST_YIELD_H
#define PS3_HOST_YIELD_H
#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif
void ps3_host_yield(void);
#ifdef __cplusplus
}
#endif
#pragma comment(linker, "/alternatename:ps3_host_yield=SwitchToThread")   /* a program without sys_timer.c */
#else
#include <sched.h>
static inline void ps3_host_yield(void) { sched_yield(); }
#endif
#endif
