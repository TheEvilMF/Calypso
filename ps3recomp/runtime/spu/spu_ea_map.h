// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - a thread's own view of guest memory for the DMA of the SPU code it runs
 *
 * A title's scheduler that runs independent SPU jobs on several host threads (Twisted Metal's sound mixer: tm_mixer.c)
 * gives each of them its own copy of the few buffers all of them add to, and puts the copies together afterwards. While
 * g_spu_ea_map is set on a thread, every plain transfer of the SPU code it runs is offered to it first.
 */
#ifndef SPU_EA_MAP_H
#define SPU_EA_MAP_H
#include "spu_context.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct spu_ea_map {
    int (*transfer)(struct spu_ea_map* map, uint8_t* ls, uint32_t lsa, uint32_t ea, uint32_t size, int put);   /* 1: done here; 0: guest memory as always */
} spu_ea_map;
extern SPU_THREAD_LOCAL spu_ea_map* g_spu_ea_map;               /* spurs_policy.c; NULL: none */

/* spu_run_policy_module keeps one local store for each (SPURS instance, workload, SPU). A thread that runs jobs of the
 * same workload beside the workload's own SPU names a key of its own here (a guest address nothing else uses as an
 * instance); 0: the instance itself. */
extern SPU_THREAD_LOCAL uint32_t g_spurs_policy_key;
/* Counts every time a workload or an instance gave up its local stores: whoever keeps some under a key gives his up, too. */
extern volatile unsigned g_spurs_policy_epoch;
int  spu_run_policy_module(void (*entry)(spu_context*), int image_id, const uint8_t* pm_host, uint32_t pm_size,
                           uint64_t wkl_data, uint32_t wid, uint32_t spurs_ea, uint32_t spu_num);
void spurs_policy_release_instance(uint32_t ea);
/* For the owner of a key: the next run under it starts with a local store and a policy module as fresh as the first one did (the policy module of a job
 * that was dropped has lost its DMA tags; one that ran into data has lost everything). Not while a module runs under it. */
void spurs_policy_renew(uint32_t key, uint32_t wid, uint32_t spu_num);
/* The cheap half of it, after runs that ended well: the local store below `end` (the policy module, its variables, the kernel's context) as at the first
 * start. Whatever wrote there by mistake meanwhile is gone. */
void spurs_policy_wash(uint32_t key, uint32_t wid, uint32_t spu_num, uint32_t end);
/* From another thread: the module that runs under the key is to stop, because it has been at it for far too long. It ends at its next channel operation
 * (a job inside a landing pad is dropped, otherwise the run ends without exitToKernel), and wants a renew then. */
void spurs_policy_stop(uint32_t key, uint32_t wid, uint32_t spu_num);
/* 1: that context is asleep before an empty channel (rdch), it waits for somebody. */
int spurs_policy_waits(uint32_t key, uint32_t wid, uint32_t spu_num);

/* How many jobs of this host thread ended in a landing pad so far (spu_channels.c: an assertion, a halt, a refused transfer): a scheduler that compares it
 * before and after a job knows whether the job did its work. */
extern SPU_THREAD_LOCAL unsigned g_spu_landed;
/* From within transfer(): ends the job that asked for it, as if it had finished. Comes back when no job runs inside a pad (the policy module's own transfers). */
void spu_landing_leave(void);
/* A PUT whose bytes lie in host memory: what a job wrote on another thread and was kept until its turn. Everything a job's own PUT does is done
 * (the range is looked at, reservations hear of it, so do the listeners). 0: done. */
int  spu_host_put(const uint8_t* from, uint32_t ea, uint32_t size);
#ifdef __cplusplus
}
#endif
#endif
