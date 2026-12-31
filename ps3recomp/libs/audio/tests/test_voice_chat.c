// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * voice_chat.c as a whole, its two threads and its clocks, without a game, a net, a microphone or a loudspeaker: a file speaks, the packets go round to ourselves through a stand-in for np_vlan.c
 * (some lost, some twice), a thread asks for sound as the mixer does, and the voice heard is in another file.
 *   clang-cl /std:c17 /O2 /I libs/audio libs/audio/tests/test_voice_chat.c libs/audio/voice_codec.c libs/audio/voice_in.c libs/audio/voice_line.c ole32.lib      (Windows)
 *   test_voice_chat <speech.wav, 16 kHz mono 16 bit> <heard.wav>      some 25 seconds
 */
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "../voice_chat.c"

static np_vlan_side_fn s_fn; static volatile LONG s_packets, s_bytes, s_lose, s_button; static int s_bad;
void np_vlan_side_to(uint8_t letter, np_vlan_side_fn fn) { if (letter == NP_VLAN_VOICE) s_fn = fn; }
int  np_vlan_side(const uint8_t ip[4], const void* data, uint32_t len)
{
    static uint32_t dice = 1; dice = dice * 1664525u + 1013904223u; InterlockedIncrement(&s_packets); InterlockedExchangeAdd(&s_bytes, (LONG)len); const np_vlan_side_fn fn = s_fn; if (!fn) return 0;
    if ((LONG)(dice >> 16) % 100 < s_lose) return 1; fn(ip, data, len); if (dice >> 28 == 3) fn(ip, data, len); return 1;
}
int  np_vlan_quality(const uint8_t ip[4], np_vlan_quality_t* q) { memset(q, 0, sizeof *q); q->state = ip[3] == 9 ? 3 : 2; return 1; }

static double s_took, s_most; static volatile LONG s_stop, s_mixed; static double s_sum;
static DWORD WINAPI mixer(LPVOID unused)      /* 256 frames each 5.33 ms, as cellAudio.c does it */
{
    (void)unused; double due = now_ms();
    while (!s_stop) {
        float x[512] = { 0 }, game[512]; static uint32_t dice = 7; for (int i = 0; i < 512; i++) { dice = dice * 1664525u + 1013904223u; game[i] = (float)(dice >> 16) / 65536.0f * 0.1f - 0.05f; }      /* he has headphones: what is played does not come back, and not his own voice either */
        const double a = now_ms(); voice_chat_mix(x, NULL, 256); voice_chat_played(game, 256); const double t = now_ms() - a; s_took += t; if (t > s_most) s_most = t; for (int i = 0; i < 512; i++) s_sum += x[i] * x[i];
        s_mixed++; due += 256 / 48.0; const double left = due - now_ms(); if (left > 1) Sleep((DWORD)left); }
    return 0;
}
static int button(void) { return s_button; }
static void check(int ok, const char* what, double seen) { if (!ok) s_bad++; printf("%s  %s (%g)\n", ok ? "ok  " : "BAD ", what, seen); fflush(stdout); }
static double part(int ms, uint32_t* heard, int* says) { s_sum = 0; *heard = 0; *says = 0; for (const double until = now_ms() + ms; now_ms() < until;) { voice_state s; voice_chat_state(&s); *heard |= s.heard; *says |= s.says; Sleep(20); } return s_sum; }

int main(int c, char** a)
{
    if (c < 3) { printf("test_voice_chat <speech.wav> <heard.wav>\n"); return 2; }
    char e[600]; snprintf(e, sizeof e, "VOICE_MIC=%s", a[1]); _putenv(e); snprintf(e, sizeof e, "VOICE_OUT=%s", a[2]); _putenv(e);
    HANDLE m = CreateThread(NULL, 0, mixer, NULL, 0, NULL); uint32_t heard; int says; voice_state s; voice_chat_held = button;
    voice_chat_set(VOICE_BUTTON, "", 1); s_button = 1; double sum = part(300, &heard, &says); voice_chat_state(&s); check(!s_packets && s.mic == VOICE_MIC_SHUT && !s.held, "in no room: the button does nothing, the microphone stays shut", s.mic);
    s_button = 0; const voice_player p[3] = { { { 10, 77, 0, 2 }, 3, 1, 1 }, { { 10, 77, 0, 3 }, 5, 0, 1 }, { { 10, 77, 0, 9 }, 6, 0, 0 } }; voice_chat_room(p, 3); part(500, &heard, &says); voice_chat_state(&s); check(!s_packets && s.mic == VOICE_MIC_SHUT, "in a room, not pressed: the microphone is shut", s.mic);
    s_button = 1; sum = part(8000, &heard, &says); voice_chat_state(&s); check(says && s.held && s.mic == VOICE_MIC_ON && s_packets > 100, "pressed: packets", s_packets); check(heard == 1u << 3 && sum > 10, "   and heard, as number 3", heard); printf("      %.1f kbit/s\n", s_bytes * 8.0 / 8000);
    s_button = 0; Sleep(120); LONG n = s_packets; Sleep(300); part(1500, &heard, &says); check(s_packets == n && !says, "let go: nothing more goes out", s_packets - n); part(500, &heard, &says); check(!heard, "   nobody speaks", heard);
    voice_chat_room(p + 1, 2); s_button = 1; n = s_packets; part(1500, &heard, &says); check(s_packets == n, "nobody may hear us: nothing goes out", s_packets - n);
    voice_player q[2] = { p[0], p[2] }; q[0].hear = 0; voice_chat_room(q, 2); n = s_packets; sum = part(2500, &heard, &says); voice_chat_state(&s); check(s_packets > n && !heard && sum < 1e-6, "we have switched him off: his packets are not heard", heard); check(s_packets < n + 10 && says && !s.to, "   and he knows it, and sends no more", s_packets - n);
    n = s_packets; part(2500, &heard, &says); voice_chat_state(&s); check(s_packets > n && s_packets < n + 40 && !s.to, "   but asks again", s_packets - n); q[0].hear = 1; voice_chat_room(q, 2); part(600, &heard, &says); voice_chat_state(&s); check(heard && s.to == 1, "we switch him on: heard at once", heard);
    q[0].ip[3] = 9; s_lose = 10; voice_chat_room(q, 2); n = s_bytes; sum = part(4000, &heard, &says); check(heard == 1u << 3 && sum > 5, "through the host, every tenth lost: heard", sum); printf("      %.1f kbit/s\n", (s_bytes - n) * 8.0 / 4000);
    voice_chat_set(VOICE_OFF, "", 1); Sleep(100); n = s_packets; part(1000, &heard, &says); voice_chat_state(&s); check(s_packets == n && s.mic == VOICE_MIC_SHUT, "OFF: nothing goes out, the microphone is shut", s.mic);
    s_button = 0; voice_chat_set(VOICE_OPEN, "", 1); n = s_packets; part(4000, &heard, &says); check(s_packets > n + 30 && says, "always open: packets", s_packets - n);
    voice_chat_mute(1); Sleep(150); n = s_packets; part(1000, &heard, &says); voice_chat_state(&s); check(s_packets == n && s.mic == VOICE_MIC_SHUT, "   switched off for a while", s.mic); voice_chat_mute(0);
    for (int i = 0; i < 20000; i++) { uint8_t b[300]; for (int k = 0; k < 300; k++) b[k] = (uint8_t)(rand() >> 3); b[0] = 'V'; const uint8_t who[4] = { 10, 77, 0, (uint8_t)(i % 5 * 3) }; if (s_fn) s_fn(who, b, (uint32_t)(i % 300)); if (i % 200 == 0) Sleep(1); } check(1, "20000 packets of anything", s_dropped);
    voice_chat_room(NULL, 0); part(600, &heard, &says); voice_chat_state(&s); check(s.mic == VOICE_MIC_SHUT && !s.heard && !s.says, "out of the room: all is shut", s.mic + 10 * s.says + 100 * (int)s.heard);
    s_stop = 1; WaitForSingleObject(m, 1000); printf("the mixer's part: %.2f us a block, %.0f us at the most\n", s_took * 1000 / s_mixed, s_most * 1000); printf("%d bad\n", s_bad); return s_bad != 0;
}
