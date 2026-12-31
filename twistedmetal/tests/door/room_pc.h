// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#pragma once
#include <cstdint>
struct PcSeen {      /* what a PC of the test shows, and (first line) what the test sets */
    int host; uint32_t host_ip; int typed /* 0 he types, 1 OK, 2 BACK */, answer; wchar_t word[40];
    int row_open, keyboard, field, secret, question, notices, joins, join_asked, accepted, cancelled, ended, left, no_page /* a match runs: the room's page is not up */, no_key /* Windows makes none */, gate_calls; char stars[64], tab_name[64], line[80], asked[80], notice[200]; uint32_t tab, tab_locked; int kick_open;
    int gate_locked, n_in, n_out, has_number, n_kicked; uint16_t in[32], out[64], kicked[64]; uint8_t number[16];
};
typedef void (*PcSend)(uint32_t from, uint32_t to, const void* data, uint32_t len);
