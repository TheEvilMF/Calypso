// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * A PlayStation pad that is not there (testing): it speaks the real pad's reports, byte for byte, so that everything from the
 * parser to the last output report runs as with a real one.
 *
 * PAD_SIM=ds5usb | ds5bt | ds4usb | ds4bt puts one in, with
 *   PAD_SIM_FILE=<path>   what is held on it, read every 15 ms: "<buttons as XInput's bits, hex> <L2> <R2> <lx> <ly> <rx> <ry> <touch pad 0/1>
 *                         <microphone button 0/1> <battery 0-10> <cable 0/1>", as much of it as wanted; "gone" = pulled out
 *   PAD_SIM_LOG=<path>    every report it was sent: milliseconds, the bytes, what they say
 */
#ifndef PAD_SIM_H
#define PAD_SIM_H
#include "pad_hid.h"
typedef struct { u16 buttons; u8 lt, rt; int lx, ly, rx, ry; u8 touch, mic, battery, cable; } pad_sim_state;
#ifdef __cplusplus
extern "C" {
#endif
int  pad_sim_read_line(const char* line, pad_sim_state* s);                            /* 0 = gone */
u32  pad_sim_report(int kind, int bluetooth, const pad_sim_state* s, u32 ms, u8 out[78]);   /* the full input report; its length */
#ifdef __cplusplus
}
#endif
#endif
