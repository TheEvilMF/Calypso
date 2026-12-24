/* Real MFC registry: a thread that goes on with the same context never takes the
 * registry lock (it remembers its last node), and what it remembers is never
 * another owner's: release, address reuse, a node that serves the next context. */
#include "../../platform/win32_compat.h"
#include <stdatomic.h>
#include <sys/mman.h>
static SRWLOCK* cache_fixture_lock;
static atomic_uint cache_fixture_reads;
static void cache_fixture_shared(SRWLOCK* lock)
{
    if (lock == cache_fixture_lock) atomic_fetch_add(&cache_fixture_reads, 1);
    AcquireSRWLockShared(lock);
}
#define AcquireSRWLockShared cache_fixture_shared
#define main cache_existing_main
#include "test_spu_mfc_slots.c"
#undef main
#undef AcquireSRWLockShared
struct cache_request { spu_context* ctx; mfc_engine* engine; int action, stable; };
static void* cache_worker(void* opaque)
{
    struct cache_request* req = opaque;
    if (req->action == 1) spu_mfc_release(req->ctx);
    else if (req->action == 2)
        spu_mfc_forget_range((uintptr_t)req->ctx, (uintptr_t)req->ctx + sizeof(*req->ctx));
    else {
        req->engine = mfc_for(req->ctx); req->stable = 1;
        for (unsigned i = 0; i < 10000; ++i)
            if (mfc_for(req->ctx) != req->engine) req->stable = 0;
    }
    return NULL;
}
static void cache_join(struct cache_request* request)
{
    pthread_t thread;
    CHECK(pthread_create(&thread, NULL, cache_worker, request) == 0);
    CHECK(pthread_join(thread, NULL) == 0);
}
int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (cache_existing_main()) return 1;
    cache_fixture_lock = &s_mfc_claim_lock;
    spu_context* ctx = calloc(1, sizeof(*ctx)); CHECK(ctx != NULL);
    mfc_engine* original = mfc_for(ctx); original->tag_completed = 0x12345678;
    atomic_store(&cache_fixture_reads, 0);
    for (unsigned i = 0; i < 100000; ++i) CHECK(mfc_for(ctx) == original);
    unsigned reads = atomic_load(&cache_fixture_reads);
    printf("100000 established lookups: %u registry read locks\n", reads);
    CHECK(reads == 0u);
    CHECK(original->tag_completed == 0x12345678);

    /* A new host thread must resolve the same virtual engine, then reuse it;
     * its own TLS cannot borrow an engine from a previous physical SPU. */
    struct cache_request migration = {.ctx = ctx};
    atomic_store(&cache_fixture_reads, 0); cache_join(&migration);
    CHECK(migration.stable && migration.engine == original);
    CHECK(atomic_load(&cache_fixture_reads) == 1u);

    /* Another thread releases only after this owner has ceased engine use.
     * The same context address, without memset, begins with fresh MFC state. */
    struct cache_request release = {.ctx = ctx, .action = 1}; cache_join(&release);
    mfc_engine* fresh = mfc_for(ctx);
    CHECK(fresh->queue_count == 0 && fresh->tag_completed == 0xFFFFFFFFu);
    fresh->queue_count = 7; fresh->tag_completed = 0;
    struct cache_request forget = {.ctx = ctx, .action = 2}; cache_join(&forget);
    fresh = mfc_for(ctx);
    CHECK(fresh->queue_count == 0 && fresh->tag_completed == 0xFFFFFFFFu);
    spu_mfc_release(ctx); spu_mfc_release(ctx); free(ctx);

    /* Abandoned context memory is unreadable. Cleanup must compare addresses
     * without trying to clear a cache field inside the dead stack owner. */
    void* inaccessible = mmap(NULL, sizeof(spu_context), PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    CHECK(inaccessible != MAP_FAILED);
    spu_context* abandoned = inaccessible;
    mfc_for(abandoned)->tag_completed = 0;
    struct cache_request dead = {.ctx = abandoned, .action = 2}; cache_join(&dead);
    CHECK(mfc_for(abandoned)->tag_completed == 0xFFFFFFFFu);
    spu_mfc_release(abandoned);
    CHECK(munmap(inaccessible, sizeof(spu_context)) == 0);
    CHECK(s_mfc_slots == NULL);
    /* A released node serves the next context. This thread still remembers it as
     * the first one's: for the first it must go to the registry and get another
     * node, for the second the one it remembers is right, without the lock. */
    spu_context* first = calloc(1, sizeof(*first)); spu_context* second = calloc(1, sizeof(*second));
    CHECK(first != NULL && second != NULL);
    mfc_engine* node = mfc_for(first); node->tag_completed = 1;
    struct cache_request gone = {.ctx = first, .action = 1}; cache_join(&gone);
    struct cache_request next = {.ctx = second}; cache_join(&next);
    CHECK(next.stable && next.engine == node && node->tag_completed == 0xFFFFFFFFu);
    node->tag_completed = 2;
    atomic_store(&cache_fixture_reads, 0);
    CHECK(mfc_for(second) == node && node->tag_completed == 2);
    CHECK(atomic_load(&cache_fixture_reads) == 0);
    mfc_engine* other = mfc_for(first);
    CHECK(other != node && other->tag_completed == 0xFFFFFFFFu);
    CHECK(mfc_for(second) == node && node->tag_completed == 2);
    spu_mfc_release(first); spu_mfc_release(second); free(first); free(second);
    CHECK(s_mfc_slots == NULL);
    printf("SPU MFC lookup cache: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
