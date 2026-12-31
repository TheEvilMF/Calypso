// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The game's own numbers of this PC (np_pcid.c), for show_test.py: does the launcher find the same ones?   prints.exe calypso.key|- 0|1     clang-cl /O2 /std:c17 /D_CRT_SECURE_NO_WARNINGS prints.c */
#include "../../../ps3recomp/libs/network/np_pcid.c"
#include <stdio.h>
int main(int c, char** v)
{
    uint8_t key[16], a[4][16], k[4]; FILE* f = c > 1 ? fopen(v[1], "rb") : NULL; if (f && fread(key, 1, 16, f) == 16) np_pcid_key(key);
    const int n = np_pcid(a, k, c > 2 && v[2][0] == '1'); for (int i = 0; i < n; i++) { printf("%d:", k[i]); for (int j = 0; j < 16; j++) printf("%02x", a[i][j]); puts(""); } return 0;
}
