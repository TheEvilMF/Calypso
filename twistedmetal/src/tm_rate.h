// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The frame rate: what the places of tools/rate_places.txt call.
 *
 * The game was written for 30 pictures a second. It measures the time of every picture, so most of it runs right at any
 * rate, but in some 500 places it does something once a picture (a step, a share of the way, a count) and means once in
 * 1/30 s. The list names these instructions, tools/post_lift.py puts the calls beside them.
 *
 * k is the part of 1/30 s that this picture took. With k = 1 (30 pictures a second or fewer, or the rules are off) every
 * function hands its value back as it came, to the bit.
 *
 * ppu_recomp.h includes this. The played build has the same functions in Rust (tmrs/crates/ppu_rt/src/rate.rs, the layout
 * of tm_rate_state stands there too); tests/rate holds the two against each other. */
#pragma once
#include <math.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Written once a picture, when the game reads its clock (tm_rate_clock); read by every thread. */
typedef struct tm_rate_state {
    double   k;
    double   ratio;     /* k through the k of the picture before */
    double   half;      /* 1 - .5^k */
    double   since;     /* seconds from the last picture with `tick` to this one or the last; 0 while the rules are off */
    uint32_t tick;      /* a new 1/30 s begins with this picture */
    uint32_t behind;    /* how far the number of 1/30 s is behind the game's number of the picture */
    uint32_t uneven;    /* this picture or the one before was shorter than 1/30 s */
} tm_rate_state;
extern tm_rate_state tm_rate_now;

/* tm_rate.cpp */
double   tm_rate_clock(double seconds, uint32_t places);
double   tm_rate_sum(double old, double step);
uint32_t tm_rate_ms(double ms, uint32_t cut, uint32_t which);
double   tm_rate_moment(double at, uint32_t old);
double   tm_rate_again(double seconds, uint32_t old);
uint64_t tm_rate_later(uint64_t due, uint32_t now);
uint32_t tm_rate_is_due(uint32_t due);
double   tm_rate_turn(double share, double wish, uint32_t car);
double   tm_rate_blow(double speed, double enough, uint32_t who);
void     tm_rate_path(uint32_t path, uint32_t shot);
void     tm_rate_files(void);
uint32_t tm_rate_files_wait(uint32_t state);
uint64_t tm_rate_listed(uint64_t count, uint32_t list);

#define TM_RATE_GET(T, field) ({ T _v; __atomic_load(&tm_rate_now.field, &_v, __ATOMIC_RELAXED); _v; })
static inline double tm_rate_k(void) { return TM_RATE_GET(double, k); }

static inline int tm_rate_on(void) { return tm_rate_k() != 1.0; }
static inline int tm_rate_tick(void) { return (int)TM_RATE_GET(uint32_t, tick); }

/* a step per picture */
static inline double tm_rate_part(double x) { const double k = tm_rate_k(); return k == 1.0 ? x : (double)(float)(x * k); }
/* a step per picture that is made of what one picture brought (k times too small already, and measured against 1/30 s) */
static inline double tm_rate_over(double x) { const double k = tm_rate_k(); return k == 1.0 ? x : (double)(float)(x / k); }
/* what is kept of a value per picture */
static inline double tm_rate_keep(double x) { const double k = tm_rate_k(); return k == 1.0 || !(x > 0.0) ? x : (double)(float)pow(x, k); }
/* the share of the way to a target per picture */
static inline double tm_rate_mix(double x) { const double k = tm_rate_k(); return k == 1.0 || !(x > 0.0 && x < 1.0) ? x : (double)(float)(1.0 - pow(1.0 - x, k)); }
/* a number of pictures to wait */
static inline uint64_t tm_rate_count(uint64_t n) { const double k = tm_rate_k(); return k == 1.0 || n <= 1 || n > 100000 ? n : (uint64_t)((double)n / k + 0.5); }
/* a limit on what one picture does (bytes it may move) */
static inline uint64_t tm_rate_room(uint64_t n) { const double k = tm_rate_k(); return k == 1.0 ? n : (uint64_t)((double)n * k); }
/* what is never less than this on the console, where a picture is always two ticks or more */
static inline uint64_t tm_rate_least(uint64_t n, uint64_t least) { return tm_rate_on() && (uint32_t)n < (uint32_t)least ? least : n; }
/* the number of the picture: the number of 1/30 s */
static inline uint64_t tm_rate_number(uint64_t n) { return (uint32_t)((uint32_t)n - TM_RATE_GET(uint32_t, behind)); }
/* n was added to a register: only when a new 1/30 s begins */
static inline uint64_t tm_rate_undo(uint64_t r, uint64_t n) { return tm_rate_tick() ? r : r - n; }
/* a: when a new 1/30 s begins. b: in the pictures between */
static inline uint64_t tm_rate_tick_r(uint64_t a, uint64_t b) { return tm_rate_tick() ? a : b; }
static inline double tm_rate_tick_f(double a, double b) { return tm_rate_tick() ? a : b; }
/* a: with k = 1. b: in shorter pictures; `run`: and in the first long one behind them */
static inline double tm_rate_pick(double a, double b) { return tm_rate_on() ? b : a; }
static inline double tm_rate_run(double a, double b) { return TM_RATE_GET(uint32_t, uneven) ? b : a; }
/* a sum has taken the step of a whole picture: only its part */
static inline double tm_rate_rest(double sum, double step) { const double k = tm_rate_k(); return k == 1.0 ? sum : (double)(float)(sum + step * (k - 1.0)); }
/* what the last picture brought, as long as that one was */
static inline double tm_rate_last(double x) { const double q = TM_RATE_GET(double, ratio); return q == 1.0 ? x : (double)(float)(x * q); }
/* ticks of 1/60 s, where the game takes a whole one for anything shorter: here 1/30 s of slow motion is shorter */
static inline double tm_rate_span(double t) { const double k = tm_rate_k(); return k == 1.0 || t > k ? t : k; }
/* a task waits for this number of the picture (or, marked by tm_rate_later, of 1/30 s: then a number that has come or never comes) */
static inline uint64_t tm_rate_due(uint64_t due) { return (uint32_t)due >> 31 ? tm_rate_is_due((uint32_t)due) : due; }
/* the time since a thing ran that runs with `tick` */
static inline double tm_rate_since(double seconds) { const double s = TM_RATE_GET(double, since); return s > 0.0 ? s : seconds; }
/* sum = old + wanted, and the game takes half of it */
static inline double tm_rate_halfway(double sum, double wanted) { const double old = sum - wanted; return tm_rate_on() ? (double)(float)(2.0 * (old + (wanted - old) * TM_RATE_GET(double, half))) : sum; }
/* a where a register says so, else b */
static inline double tm_rate_when(uint64_t is, uint64_t that, double a, double b) { return (uint32_t)is == (uint32_t)that ? a : b; }

/* Vector registers: the same for all four parts (guest order, big-endian). */
static inline float tm_rate_lane(const ppu_vr* v, int i) { uint32_t w = __builtin_bswap32(v->w[i]); float f; memcpy(&f, &w, 4); return f; }
static inline void tm_rate_set_lane(ppu_vr* v, int i, float f) { uint32_t w; memcpy(&w, &f, 4); v->w[i] = __builtin_bswap32(w); }
static inline void vmx_rate_part(ppu_vr* d, const ppu_vr* s) { if (!tm_rate_on()) { *d = *s; return; } for (int i = 0; i < 4; i++) tm_rate_set_lane(d, i, (float)tm_rate_part(tm_rate_lane(s, i))); }
static inline void vmx_rate_over(ppu_vr* d, const ppu_vr* s) { if (!tm_rate_on()) { *d = *s; return; } for (int i = 0; i < 4; i++) tm_rate_set_lane(d, i, (float)tm_rate_over(tm_rate_lane(s, i))); }
static inline void vmx_rate_keep(ppu_vr* d, const ppu_vr* s) { if (!tm_rate_on()) { *d = *s; return; } for (int i = 0; i < 4; i++) tm_rate_set_lane(d, i, (float)tm_rate_keep(tm_rate_lane(s, i))); }
static inline void vmx_rate_mix(ppu_vr* d, const ppu_vr* s) { if (!tm_rate_on()) { *d = *s; return; } for (int i = 0; i < 4; i++) tm_rate_set_lane(d, i, (float)tm_rate_mix(tm_rate_lane(s, i))); }
/* the other share of 1, in all four parts */
static inline void vmx_rate_lost(ppu_vr* d, double x) { if (tm_rate_on()) for (int i = 0; i < 4; i++) tm_rate_set_lane(d, i, (float)(1.0 - x)); }

/* tm_rate.cpp too (it takes a vector) */
double   tm_rate_ground(double x, uint32_t car, double up, const ppu_vr* normal);
#ifdef __cplusplus
}
#endif
