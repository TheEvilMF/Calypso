// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* 70 levels of Twisted Metal, one after the other: what a level opens and never closes is given back (cellSpurs.c, "What a
 * level leaves open"; sys_event.c; spu_workload.c spu_taskset2_forget). The order of the calls is the one of a log: two SPURS
 * ports, the Taskset2, a port for a moment, four semaphores (lv2 queue, lv2 port, SPURS port); at the end the title closes the
 * first four, joins the tasks and destroys the Taskset2. Before the cure the highest port was 19 + 2 * level, none was left at the 31st.
 *   clang-cl /I include /I runtime/spu /I runtime/ppu tests/test_spurs_taskset2_levels.c runtime/syscalls/sys_event.c
 *            runtime/spu/spu_workload.c build/ps3recomp_runtime.lib ... /link /force:unresolved (the PPU half is not in the library) */
#ifndef SPURS_C
#define SPURS_C "../libs/spurs/cellSpurs.c"
#endif
#include SPURS_C
#include "../runtime/syscalls/sys_event.h"
uint8_t* vm_base; uint32_t ppu_vm_size; int g_resv_store_active; uint32_t g_ww_lo, g_ww_hi, g_barrier_sync_watch;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
extern int spu_ts2_exit_area(uint32_t ea);
extern int spu_taskset2_join(uint32_t taskset_ea, uint32_t task, uint32_t timeout_ms, uint32_t* code);
extern int64_t sys_event_flag_create(ppu_context* ctx);
static int s_bad;
static void check(int ok, const char* what) { if (!ok || what[0] != '.') printf("[%s] %s\n", ok ? "PASS" : "FAIL", what); if (!ok) s_bad++; }
#define PTR(t, ea) ((t)(uintptr_t)(ea))
#define SPURS_EA 0x10000u
#define OUT 0x20000u
static uint32_t call(int64_t (*fn)(ppu_context*), uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    static ppu_context x; memset(&x, 0, sizeof x);
    x.gpr[3] = a; x.gpr[4] = b; x.gpr[5] = c; x.gpr[6] = d;
    return (uint32_t)fn(&x);
}
static uint32_t most_queue, most_port, most_evport;
typedef struct { uint32_t queue, evport, port; } sem;
static uint32_t queue_new(int size) { uint32_t q; if (call(sys_event_queue_create, OUT, 0, 0, size)) return 0; q = vm_read32(OUT); if (q > most_queue) most_queue = q; return q; }
static int attach(uint32_t q) { vm_write8(OUT + 8, 0xFF); if (cellSpursAttachLv2EventQueue(PTR(CellSpurs*, SPURS_EA), q, PTR(u8*, OUT + 8), 1)) return -1; const int p = vm_read8(OUT + 8); if ((uint32_t)p > most_port) most_port = p; return p; }
static sem sem_new(void)          /* 0xA413B0 */
{
    sem s; s.queue = queue_new(50);
    check(s.queue && !call(sys_event_port_create, OUT + 4, 1, 0, 0), ". a queue and an lv2 port"); s.evport = vm_read32(OUT + 4); if (s.evport > most_evport) most_evport = s.evport;
    check(!call(sys_event_port_connect_local, s.evport, s.queue, 0, 0), ". connected");
    const int p = attach(s.queue); check(p >= 0, ". a SPURS port"); s.port = (uint32_t)p; return s;
}
static void sem_delete(sem s) { cellSpursDetachLv2EventQueue(PTR(CellSpurs*, SPURS_EA), (u8)s.port); check(!call(sys_event_port_disconnect, s.evport, 0, 0, 0) && !call(sys_event_port_destroy, s.evport, 0, 0, 0) && !call(sys_event_queue_destroy, s.queue, 0, 0, 0), ". closed by the title"); }
static int used(int what)
{
    int n = 0;
    for (int i = 0; i < SYS_EVENT_QUEUE_MAX && what == 0; i++) n += g_sys_event_queues[i].active != 0;
    for (int i = 0; i < SYS_EVENT_PORT_MAX && what == 1; i++) n += g_sys_event_ports[i].active != 0;
    for (int i = 0; i < SYS_EVENT_FLAG_MAX && what == 2; i++) n += g_sys_event_flags[i].active != 0;
    for (int i = 0; i < 64 && what == 3; i++) n += s_spurs_port_queue[i] != 0;
    return n;
}
static volatile LONG s_woken;
static DWORD WINAPI waiter(LPVOID q) { static ppu_context x; memset(&x, 0, sizeof x); x.gpr[3] = (uintptr_t)q; x.gpr[4] = OUT + 0x100; (void)sys_event_queue_receive(&x); InterlockedIncrement(&s_woken); return 0; }

int main(void)
{
    char line[200]; freopen("NUL", "w", stderr); setvbuf(stdout, NULL, _IONBF, 0);
    vm_base = (uint8_t*)VirtualAlloc(NULL, 0x100000000ull, MEM_RESERVE, PAGE_NOACCESS); if (!vm_base) return 2;
    VirtualAlloc(vm_base + 0x10000, 0x1000000, MEM_COMMIT, PAGE_READWRITE);
    s_inst[0].ea = SPURS_EA;
    /* what stands since the start: three queues, two ports, a task set of the whole run with a port of its own */
    (void)queue_new(127); (void)queue_new(4);
    check(!cellSpursCreateTaskset2(PTR(CellSpurs*, SPURS_EA), PTR(CellSpursTaskset*, 0x30000), 0), "a task set for the whole run");
    const sem run = sem_new();
    int q0 = 0, p0 = 0, f0 = 0, s0 = 0, h40 = 0; uint32_t first = 0;
    for (int level = 1; level <= 70 && !s_bad; level++) {
        const uint32_t ts = 0x100000 + (uint32_t)(level * 7 % 40) * 0x3000;      /* a new address nearly every time */
        const uint32_t q4 = queue_new(10); const int p16 = attach(q4); const sem a = sem_new();
        if (level == 40) h40 = 1;
        check(!cellSpursCreateTaskset2(PTR(CellSpurs*, SPURS_EA), PTR(CellSpursTaskset*, ts), 0), ". the level's task set");
        const sem moment = sem_new(); sem_delete(moment);
        const sem b = sem_new(), c = sem_new();
        const sem lost1 = sem_new(), lost2 = sem_new();
        check(spu_ts2_exit_area(ts + 0x1980) && spu_ts2_exit_area(ts + 0x1980 + 0x7F0), ". known as a Taskset2");
        check(spurs_port_queue(lost1.port) == lost1.queue && spurs_port_queue(lost2.port) == lost2.queue, ". events of the SPU arrive");
        if (level == 1) { q0 = used(0); p0 = used(1); f0 = used(2); s0 = used(3); first = most_port; }
        snprintf(line, sizeof line, ". level %d: %d queues, %d lv2 ports, %d flags, %d SPURS ports (level 1: %d %d %d %d)", level, used(0), used(1), used(2), used(3), q0, p0, f0, s0);
        check(used(0) <= q0 + 2 && used(1) <= p0 + 2 && used(2) == f0 && used(3) <= s0 + 2, line);
        /* the end of the level */
        cellSpursDetachLv2EventQueue(PTR(CellSpurs*, SPURS_EA), (u8)p16); sem_delete(a); sem_delete(b); sem_delete(c);
        check(!call(sys_event_queue_destroy, q4, 0, 0, 0), ". its own queue");
        for (uint32_t t = 0; t < 128; t++) { u32 code; check(spu_taskset2_join(ts, t, 0, &code) == -2, ". no task left"); }
        check(cellSpursDestroyTaskset2(PTR(CellSpursTaskset*, ts)) == CELL_OK && !spu_ts2_exit_area(ts + 0x1980) && !vm_read32(ts + 0x1898) && !vm_read32(ts + 0x189C), ". gone from every list");
        check(spurs_port_queue(lost1.port) == lost1.queue, ". what the level left open still answers until the next one starts");
        if (level % 5 == 0) memset(vm_base + ts, 0xEE, 0x2900);                  /* the memory belongs to something else now */
    }
    snprintf(line, sizeof line, "70 levels: highest SPURS port %u (level 1: %u), highest queue %u, highest lv2 port %u", most_port, first, most_queue, most_evport);
    check(h40 && most_port <= first + 2 && most_queue <= 16 && most_evport <= 16, line);
    check(spurs_port_queue(run.port) == run.queue && g_sys_event_queues[run.queue - 1].active && spu_ts2_exit_area(0x30000 + 0x1980), "the task set of the whole run and its port are untouched");

    /* somebody still waits in a queue that was left open: it stays, and goes at the level after */
    check(!cellSpursCreateTaskset2(PTR(CellSpurs*, SPURS_EA), PTR(CellSpursTaskset*, 0x400000), 0), ". level 71");
    const sem w = sem_new(); HANDLE t = CreateThread(NULL, 0, waiter, PTR(LPVOID, w.queue), 0, NULL);
    for (int i = 0; i < 200 && !g_sys_event_queues[w.queue - 1].waiters; i++) Sleep(5);
    cellSpursDestroyTaskset2(PTR(CellSpursTaskset*, 0x400000));
    check(!cellSpursCreateTaskset2(PTR(CellSpurs*, SPURS_EA), PTR(CellSpursTaskset*, 0x404000), 0) && g_sys_event_queues[w.queue - 1].active && spurs_port_queue(w.port) == w.queue && !s_woken, "somebody waits in a queue: it is left alone");
    sys_event_queue_push_by_id(w.queue, 1, 2, 3, 4); WaitForSingleObject(t, 2000);
    cellSpursDestroyTaskset2(PTR(CellSpursTaskset*, 0x404000));
    check(!cellSpursCreateTaskset2(PTR(CellSpurs*, SPURS_EA), PTR(CellSpursTaskset*, 0x408000), 0) && s_woken == 1 && !g_sys_event_queues[w.queue - 1].active && !spurs_port_queue(w.port), "... and is given back once nobody does");
    /* the title closed it itself after all, and the number belongs to somebody else by now */
    const sem x = sem_new(); cellSpursDestroyTaskset2(PTR(CellSpursTaskset*, 0x408000)); call(sys_event_port_destroy, x.evport, 0, 0, 0); call(sys_event_queue_destroy, x.queue, 0, 0, 0);
    const uint32_t other = queue_new(20);
    check(other == x.queue && !cellSpursCreateTaskset2(PTR(CellSpurs*, SPURS_EA), PTR(CellSpursTaskset*, 0x40C000), 0) && g_sys_event_queues[other - 1].active && !spurs_port_queue(x.port), "a queue that got the number afterwards is nobody's to destroy");
    check((u32)cellSpursDestroyTaskset2(NULL) == (u32)CELL_SPURS_TASK_ERROR_NULL_POINTER, "no address: an error");
    /* the tables themselves */
    int n = 0; while (queue_new(1)) n++; int f = 0; while (!call(sys_event_flag_create, OUT, 0, 0, 0)) f++;
    snprintf(line, sizeof line, "room for %d more queues and %d more flags", n, f); check(n > 1000 && f > 1000, line);
    printf(s_bad ? "%d FAILED\n" : "all right\n", s_bad); fflush(stdout); ExitProcess(s_bad != 0);
}
