// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the text field of cellOskDialog drawn by the program itself (osk_native.h, osk_program_host).
 */
#include "osk_native.h"
#if defined(_WIN32) && defined(PS3RECOMP_NATIVE_OSK) && !defined(PS3RECOMP_TEST_NATIVE_OSK)

static const OskProgramHost* s_host;

void osk_program_host(const OskProgramHost* host) { s_host = host; }
int  osk_native_available(void) { return s_host != 0; }
void osk_native_open(const OskNativeRequest* request) { if (s_host) s_host->open(request); }
void osk_native_close(uint64_t token) { if (s_host) s_host->close(token); }
void osk_native_confirm(uint64_t token) { (void)token; }      /* no mailbox on this system */
#endif
