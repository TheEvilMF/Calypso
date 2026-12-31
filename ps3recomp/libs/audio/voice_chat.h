// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Players talk to each other: the microphone's thread, the loudspeaker's thread, and the way between two PCs, beside the title's packets (np_vlan_side). The title's code (tm_voice.cpp) says who is
 * there, who may hear whom and what the player has chosen; the arithmetic is in voice_codec.h, voice_in.h and voice_line.h.
 *
 * A microphone is never open without the player's knowing: it is opened in a room of an online game only, never with VOICE_OFF, and with VOICE_BUTTON not before he has pressed the button for
 * the first time there; without the button held its sound is thrown away as it comes.
 *
 * Nothing here waits for anybody or runs on a thread of the title's; as long as nobody speaks, both threads sleep and the mixer asks one variable.
 *
 * For tests (no microphone is ever opened then): VOICE_MIC=<wav, 16 kHz mono 16 bit> is the microphone, again and again; VOICE_MIC=none: there is none, and so it is without VOICE_MIC when PAD_FILE steers the game. VOICE_OUT=<wav> gets what is heard of the others
 * (48 kHz mono, without the game's sound).
 */
#ifndef VOICE_CHAT_H
#define VOICE_CHAT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { VOICE_OFF, VOICE_BUTTON /* only while a button is held */, VOICE_OPEN /* whenever he speaks */ };
enum { VOICE_PLAYERS = 32 };      /* ids 0 to 31 */
/* device: Windows' name for it (voice_chat_devices), "" = the one Windows uses for talking. volume: of the others, 1 = as loud as they come. */
void voice_chat_set(int mode, const char* device, float volume);
/* VOICE_OPEN: he has switched his microphone off for a while; it is shut then. */
void voice_chat_mute(int on);
/* Who is in the room with us; n = 0: we are in none (offline, in the menus). say: he shall hear us; hear: we want to hear him. Call it as often as you like. */
typedef struct { uint8_t ip[4]; uint8_t id, say, hear; } voice_player;
void voice_chat_room(const voice_player* p, int n);
/* Is the button held? Asked a hundred times a second, by the microphone's thread: the title's thread may be loading. */
extern int (*voice_chat_held)(void);

enum { VOICE_MIC_SHUT, VOICE_MIC_ON, VOICE_MIC_NONE /* there is no microphone */, VOICE_MIC_REFUSED /* Windows does not let programs use it */, VOICE_MIC_FAILED };
typedef struct { int mic, held, says /* his voice goes out at this moment */, to /* to how many who hear it */; uint32_t heard /* a bit for each id: who speaks */; float level /* 0..1 */; } voice_state;
void voice_chat_state(voice_state* s);
/* The microphones there are: n names (id, then what the player calls it). Opens none. */
typedef struct { char id[128]; wchar_t name[96]; } voice_device;
int  voice_chat_devices(voice_device* d, int most);

/* cellAudio.c's: with every block of 48 kHz stereo it mixes. mix: adds the voices (front: a second place for them, or NULL); played: this is what goes out to the loudspeakers. */
void voice_chat_mix(float* stereo, float* front, int n);
void voice_chat_played(const float* stereo, int n);

#ifdef __cplusplus
}
#endif
#endif
