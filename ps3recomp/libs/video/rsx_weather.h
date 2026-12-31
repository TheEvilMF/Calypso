// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_weather.h: which hour and which weather the match that is played or loaded has. twistedmetal/src/tm_sky.cpp says it in every frame; all parts of the renderer read it here. C and C++.
 * All zero: as made, and then nothing of it does anything: the same picture to the bit.
 * The room's choice alone decides (never a player's own setting): whatever hides or shows an enemy is the same for all.
 * Who owns what: rsx_rain.h, rsx_above.h rain; rsx_snowfall.h snow that falls and lies; tm_sky_light.cpp light, sky, haze and fog; tm_sky_snow.cpp the snow of Metro Square that goes;
 * tm_sky_sound.cpp the sounds. The gate that lets rain and snow run without Evil HD: ev_weather() in rsx_evil_parts.h. */
#ifndef RSX_WEATHER_H
#define RSX_WEATHER_H
#ifdef __cplusplus
extern "C" {
#endif
enum { WX_HOUR_AS_MADE, WX_DAY, WX_NIGHT };
enum { WX_AS_MADE, WX_CLEAR, WX_RAIN, WX_FOG, WX_SNOW, WX_KINDS };      /* 5 was STORM: taken out 12-30, its rain was too thick to drive in (tm_sky_heard) */
typedef struct rsx_weather {
    int hour, kind;         /* the choice for this match (WX_.., in this order), fixed from the beginning of its loading to its end; 0, 0 in the menus, in story, training and the bosses' fights */
    int level;              /* the title's number of the level (u32[0121B620]) while one is there or loads; -1 in the menus */
    int night;              /* it is dark in the picture: NIGHT, or AS MADE on a map that was made for the night (4, 5, 8, 16, 18, 19) */
    int no_snow;            /* 1: level 4 or 19 with a weather that is neither AS MADE nor SNOW: all of the map's own snow is gone */
    int play;               /* 1: the match runs and is drawn (the pause too); 0: loading, results, menus */
    int hold;               /* 1: the match stands (pause of a game on one PC): nothing moves, no sound */
    float speed;            /* how fast the world goes, 1 as ever (slow motion: less), 0 with hold */
    double seconds;         /* a clock that runs evenly and is the same on all PCs of a room (to about a tenth of a second), also for who comes late: the title's own (0x01571264 in a room, 0x017DFD80 else), smoothed. It does not begin at 0 in a room */
} rsx_weather;
extern rsx_weather g_wx;    /* the render thread's own copy: it changes only between two frames. Other threads: tm_sky_now(), twistedmetal/src/tm_sky.h */
void rsx_live_draw_weather(const rsx_weather* w);      /* the title's thread, once a frame */
static inline int wx_kind(void) { return g_wx.kind; }
static inline int wx_hour(void) { return g_wx.hour; }
static inline double wx_seconds(void) { return g_wx.seconds; }
static inline int wx_wet(void) { return g_wx.kind == WX_RAIN; }
#ifdef __cplusplus
}
#endif
#endif
