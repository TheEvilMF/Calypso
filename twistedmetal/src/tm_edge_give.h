// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The output rings of the Edge geometry jobs: given back when nobody can read what is in them any more.
 *
 * An Edge job writes its commands and vertices into a ring of 42 segments and starts each segment only when the FIFO walker has left it:
 * it waits while the ring's label (the last segment the walker has read to its end; the walker writes it) is the number of the segment it wants.
 * A segment ends in a jump to itself until the job has the next one; the job's place in the command stream (its hole) is one, too, until then. On the console every segment is read sooner or later. Here a picture can be lost: the title writes over commands that nobody has
 * read, or the walker jumps to `put` over a stretch it cannot follow. Then the segments of the lost picture stay "in use" for good, the
 * rings run full, the next jobs wait for room, the walker waits at the hole one of them has to fill, and the match stands still.
 *
 * What makes it safe to give a ring back: the jobs are pushed in the order of their holes in the command stream, and each gets a running number
 * then, every part of a cut job its own (a time is no order: the parts of one job are pushed at the same moment). A ring knows the highest number
 * whose output went into it before the job that runs on it now (`newest`). So while the walker stands at the hole of job J, a ring whose `newest`
 * is below J holds only what was written for places the walker has passed: it is read, or it is lost. One that holds the output of J's own later
 * parts, or of any later job, is left alone. The label is set to the last segment of the jobs that had finished before the running job began
 * (`seg`), so nothing the running job has written itself is touched. Stands the walker inside J's own ring, at the end of the segment x, then
 * everything up to the segment before x is read or lost: the label is set to that one.
 *
 * Only these rules are here, without locks, clocks and the game, so that tests/edge_ring can try them. */
#pragma once
#include <cstdint>

namespace tm_edge_give {
constexpr uint32_t SEGMENTS = 42u, SEG_BYTES = 0x8000u, LABELS = 0x20000800u, LABELS_END = 0x200008E0u;      /* labels 0x80 to 0x8D */

/* the job a worker is running: its ring's state block {base, segment, label index, label address}, or 0; the segment in it when the job began;
 * its number, the highest number in the ring before it (0: none), and when it began */
struct Running { uint32_t state, seg; uint64_t number, newest, began; };

/* Mem: r32(address), w32(address, value) */
template <class Mem> bool give(Mem& m, const Running& r)
{
    if (!r.state || r.seg >= SEGMENTS) return false;
    const uint32_t label = m.r32(r.state + 12u);
    if (label < LABELS || label >= LABELS_END || (label & 15u) || m.r32(label) == r.seg) return false;
    m.w32(label, r.seg);
    return true;
}
/* The walker stands at the hole of the job `number`, or inside that job's ring: then `in` is the job, and in_ring looks after its ring.
 * How many rings were given back. */
template <class Mem> unsigned at_hole(Mem& m, const Running* run, unsigned n, uint64_t number, const Running* in = nullptr)
{
    unsigned k = 0;
    for (unsigned i = 0; i < n; i++) if (run[i].state && run + i != in && run[i].newest < number && give(m, run[i])) k++;
    return k;
}
/* The walker has read everything there is and the title waits for the jobs: no command will come that empties a ring. Jobs that have been
 * running for less than `least` are left alone. What the title has not handed over yet may be written over: one picture with a hole in it. */
template <class Mem> unsigned nothing_left(Mem& m, const Running* run, unsigned n, uint64_t now, uint64_t least)
{
    unsigned k = 0;
    for (unsigned i = 0; i < n; i++) if (run[i].state && now - run[i].began >= least && give(m, run[i])) k++;
    return k;
}
/* The walker stands at the end of a segment (the jump to itself at `at`) in the ring of the running job r. */
template <class Mem> bool in_ring(Mem& m, const Running& r, uint32_t at)
{
    const uint32_t label = r.state ? m.r32(r.state + 12u) : 0u, x = (at - m.r32(r.state)) / SEG_BYTES;
    if (label < LABELS || label >= LABELS_END || (label & 15u) || x >= SEGMENTS || r.newest >= r.number) return false;
    if ((x + SEGMENTS - m.r32(label) % SEGMENTS) % SEGMENTS <= 1u) return false;      /* as it should be */
    m.w32(label, (x + SEGMENTS - 1u) % SEGMENTS);
    return true;
}
/* The walker stands at a self-jump at `at` inside the ring of the state block `state`: only a job that is running on that ring fills it. */
template <class Mem> bool inside(Mem& m, uint32_t state, uint32_t at)
{
    if (!state) return false;
    const uint32_t base = m.r32(state);
    return base && at >= base && at - base < SEGMENTS * SEG_BYTES;
}
}
