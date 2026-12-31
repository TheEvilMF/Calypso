// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The switch of tm_occ_rows.h: TM_OCC_ROWS=0 off, 1 on (default), ab: by TM_AB's halves. */
#include <stdlib.h>
extern int tm_ab_phase(void);
static int s_mode = 1;
__attribute__((constructor)) static void tm_occ_rows_init(void)
{
    const char* e = getenv("TM_OCC_ROWS");
    if (e && *e) s_mode = e[0] == 'a' ? 2 : atoi(e) != 0;
}
int tm_occ_rows_on(void) { return s_mode == 2 ? tm_ab_phase() != 0 : s_mode; }
