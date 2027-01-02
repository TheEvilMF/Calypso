// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What else the walker calls by now, for its tests on Windows (test_gcm_flip_stream.c, test_gcm_resync_labels.c):
 *   clang -O2 -std=gnu17 -I include -I libs/video <test>.c walker_rest_win.c -ffunction-sections -fdata-sections -fuse-ld=lld -Wl,/OPT:REF -o <test>.exe */
#include <stdint.h>
#define REST(n) __attribute__((weak)) uint64_t n(void) { return 0; }
REST(rsx_live_draw_set_present_interval)
REST(rsx_upscale_frame_number)
REST(rsx_draw_engine_set_display_buffer)
REST(rsx_reflex_flip_request)
REST(rsx_live_draw_zpass_report)
