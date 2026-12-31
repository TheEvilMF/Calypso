// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* calypso_film.so, the Linux half (film.h). Built by make_appimage.sh:  gcc -O2 -fPIC -shared -fvisibility=hidden -o calypso_film.so film_unix.c -ldl
 * FFmpeg's headers are not needed: only functions that take and give pointers, options by their names, and the first fields of a picture and a packet, which have had their places
 * since FFmpeg 5 (libavcodec 59) up to the 63 of Electron 45. Another libavcodec than the ones looked at is refused (the film is black then, as without this). */
#include "film.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#if defined __x86_64__      /* the names as old systems have them too (since glibc 2.34 they are in libc itself) */
__asm__(".symver dlopen,dlopen@GLIBC_2.2.5"); __asm__(".symver dlsym,dlsym@GLIBC_2.2.5");
#endif
typedef struct { uint8_t* data[8]; int linesize[8]; uint8_t** extended; int width, height, samples, format; } Picture;      /* AVFrame, its beginning */
typedef struct { void* buf; int64_t pts, dts; uint8_t* data; int size; } Packet;                                             /* AVPacket, its beginning */
typedef struct { void *codec, *packet, *picture; int waits; } Film;
static struct {
    unsigned (*version)(void); void* (*find)(int); void* (*alloc)(const void*); int (*open)(void*, const void*, void*); void (*free)(void**); int (*set)(void*, const char*, const char*, int);
    void* (*packet)(void); int (*fill)(void*, int); void (*empty)(void*); void (*packet_free)(void**); void* (*picture)(void); void (*picture_free)(void**); int (*send)(void*, const void*); int (*receive)(void*, void*); void (*quiet)(int);
} av;
static int load(void)
{
    static int state; if (state) return state > 0;
    state = -1; const char* const path = getenv("CALYPSO_FFMPEG"); void* const l = path && *path ? dlopen(path, RTLD_NOW | RTLD_LOCAL) : NULL; if (!l) return 0;
    static const struct { void** to; const char* name; } want[] = {
        { (void**)&av.version, "avcodec_version" }, { (void**)&av.find, "avcodec_find_decoder" }, { (void**)&av.alloc, "avcodec_alloc_context3" }, { (void**)&av.open, "avcodec_open2" }, { (void**)&av.free, "avcodec_free_context" },
        { (void**)&av.set, "av_opt_set" }, { (void**)&av.packet, "av_packet_alloc" }, { (void**)&av.fill, "av_new_packet" }, { (void**)&av.empty, "av_packet_unref" }, { (void**)&av.packet_free, "av_packet_free" },
        { (void**)&av.picture, "av_frame_alloc" }, { (void**)&av.picture_free, "av_frame_free" }, { (void**)&av.send, "avcodec_send_packet" }, { (void**)&av.receive, "avcodec_receive_frame" }, { (void**)&av.quiet, "av_log_set_level" } };
    for (unsigned i = 0; i < sizeof want / sizeof *want; i++) if (!(*want[i].to = dlsym(l, want[i].name))) return 0;
    const unsigned major = av.version() >> 16; if (major < 59 || major > 63) return 0;
    av.quiet(-8); state = 1; return 1;
}
static void end(Film* f) { if (!f) return; if (f->codec) av.free(&f->codec); if (f->packet) av.packet_free(&f->packet); if (f->picture) av.picture_free(&f->picture); free(f); }
static int film_open(void* a)
{
    struct film_call* const c = a; c->ok = 0; c->film = 0; if (!load()) return 0;
    c->version = (int32_t)av.version(); const void* const h264 = av.find(27); Film* const f = h264 ? calloc(1, sizeof *f) : NULL; if (!f) return 0;
    f->codec = av.alloc(h264); f->packet = av.packet(); f->picture = av.picture();
    /* one thread: with more, FFmpeg keeps a picture back for each of them */
    if (!f->codec || !f->packet || !f->picture || av.set(f->codec, "threads", "1", 0) < 0 || av.open(f->codec, h264, NULL) < 0) { end(f); return 0; }
    c->film = (uint64_t)(uintptr_t)f; c->ok = 1; return 0;
}
static int film_feed(void* a)
{
    struct film_call* const c = a; Film* const f = (Film*)(uintptr_t)c->film; c->ok = 0; if (!f || !c->data || !c->size || c->size > 64u << 20) return 0;
    if (av.fill(f->packet, (int)c->size) < 0) return 0;
    memcpy(((Packet*)f->packet)->data, c->data, c->size); c->ok = av.send(f->codec, f->packet) >= 0; av.empty(f->packet); return 0;
}
static int film_take(void* a)
{
    struct film_call* const c = a; Film* const f = (Film*)(uintptr_t)c->film; c->ok = 0; c->w = c->h = 0; if (!f) return 0;
    if (!f->waits && av.receive(f->codec, f->picture) < 0) return 0;
    const Picture* const p = f->picture; const int w = p->width, h = p->height, half = w / 2; f->waits = 0;
    if ((p->format != 0 && p->format != 12) || w < 16 || h < 16 || w > FILM_SIDE || h > FILM_SIDE || (w | h) & 1 || !p->data[0] || !p->data[1] || !p->data[2]) return 0;      /* 8 bits, 4:2:0, in three planes: all that the discs have */
    c->w = w; c->h = h; if (!c->to || c->room < (uint32_t)(w * h * 3 / 2)) { f->waits = 1; return 0; }
    uint8_t* d = c->to; for (int y = 0; y < h; y++, d += w) memcpy(d, p->data[0] + (ptrdiff_t)y * p->linesize[0], (size_t)w);
    for (int y = 0; y < h / 2; y++, d += w) { const uint8_t *u = p->data[1] + (ptrdiff_t)y * p->linesize[1], *v = p->data[2] + (ptrdiff_t)y * p->linesize[2]; for (int x = 0; x < half; x++) { d[x * 2] = u[x]; d[x * 2 + 1] = v[x]; } }
    c->ok = 1; return 0;
}
static int film_close(void* a) { struct film_call* const c = a; end((Film*)(uintptr_t)c->film); c->film = 0; c->ok = 1; return 0; }
__attribute__((visibility("default"))) int (*const __wine_unix_call_funcs[FILM_CALLS])(void*) = { film_open, film_feed, film_take, film_close };
