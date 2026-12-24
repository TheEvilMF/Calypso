/*
 * PlayStation and Switch controllers on Windows without XInput: DualShock 4, DualSense (and Edge) and the Switch
 * Pro Controller, over USB or Bluetooth. A pad's state comes out in XInput's layout, so cellPad.c treats it like an
 * Xbox pad (input.cfg's deadzones, remap, trigger point and rumble strength apply). PAD_NATIVE=0 turns it off.
 * Any other game device of Windows' plays with the order of buttons most of them have, from the first press on one of its
 * buttons on (a wheel or a throttle that only lies there takes nobody's place), with PAD_GUESS=1. Without it: named, not read.
 */
#ifndef PAD_HID_H
#define PAD_HID_H
#include "ps3emu/ps3types.h"

typedef short i16hid;
enum { PAD_KIND_NONE = 0, PAD_KIND_XBOX = 1, PAD_KIND_DS4 = 2, PAD_KIND_DS5 = 3, PAD_KIND_NSW = 4 };
#define PAD_HID_SLOTS 4
/* XInput's wButtons bits */
enum { HIDPAD_UP = 0x1, HIDPAD_DOWN = 0x2, HIDPAD_LEFT = 0x4, HIDPAD_RIGHT = 0x8, HIDPAD_START = 0x10, HIDPAD_BACK = 0x20,
       HIDPAD_LS = 0x40, HIDPAD_RS = 0x80, HIDPAD_LB = 0x100, HIDPAD_RB = 0x200,
       HIDPAD_A = 0x1000, HIDPAD_B = 0x2000, HIDPAD_X = 0x4000, HIDPAD_Y = 0x8000 };
typedef struct { u16 buttons; u8 lt, rt; i16hid lx, ly, rx, ry;                    /* sticks: up and right positive */
    int nose;                      /* how fast the front of the pad goes up (minus: down), 16.4 = one degree a second */
    u8 motion, flicks;             /* 1 = the pad really has motion sensors; how many times it was flicked forward so far */
} pad_hid_state;
typedef struct { int was; unsigned long long at; } pad_flick;
typedef struct { int centre[4], neg[4], pos[4]; } pad_nsw_cal;                     /* left x, y, right x, y */

#ifdef __cplusplus
extern "C" {
#endif
void pad_hid_start(void);                                       /* begins looking for pads; once */
int  pad_hid_get(int slot, pad_hid_state* out, int* kind);      /* 1 = a pad is in this slot */
void pad_hid_rumble(int slot, u16 lo, u16 hi);                  /* large and small motor, 0..65535 */
void pad_hid_quiet(u32 ms);                                     /* the end: all motors stand still, for good; waits so long at most */
/* A controller the program does not know, once for each name: reads = 1: a button of it was pressed, it plays with guessed buttons;
 * 0: it was found and cannot be read. Any thread. */
extern void (*pad_hid_unknown_hook)(const char* name, int reads);

/* the parts without a device (tests/test_pad_hid.c) */
int  pad_hid_kind_of(u32 vid, u32 pid);
/* What Windows says of an unknown one: its buttons (b[0] = the first), its six axes X Y Z Rx Ry Rz from -1 to 1 (down and right
 * positive; have: a bit for each it has) and the cross, 0 = up .. 7 clockwise, -1 = nothing. */
typedef struct { u8 b[16]; float axis[6]; u32 have; int cross; } pad_hid_raw;
void pad_hid_guess(const pad_hid_raw* r, pad_hid_state* s);
int  pad_hid_parse(int kind, const pad_nsw_cal* cal, const u8* report, u32 n, pad_hid_state* s);
void pad_hid_nsw_default_cal(pad_nsw_cal* c);
int  pad_hid_nsw_parse_cal(const u8* flash18, pad_nsw_cal* c);
int  pad_hid_flick(pad_flick* f, int nose, unsigned long long ms);      /* with every report: 1 = the pad was flicked forward just now */
u32  pad_hid_crc32(u8 first, const u8* p, u32 n);
u32  pad_hid_ps_rumble(int kind, int bluetooth, u8 lo, u8 hi, u8 out[78]);
void pad_hid_nsw_rumble(double lo, double hi, u8 out[4]);
#ifdef __cplusplus
}
#endif
#endif
