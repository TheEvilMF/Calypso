// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * For a program that shows a picture of its own from the window's first moment until the title draws. All NULL: the window is black until the
 * first picture (live draw), or shows the null backend's own page.
 */
#ifndef PS3RECOMP_RSX_START_HOOKS_H
#define PS3RECOMP_RSX_START_HOOKS_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct rsx_start_hooks {
    /* rsx_null_backend.c, on the window's own thread */
    void (*window)(void* hwnd);                       /* the window is made and not visible yet: this one shows it */
    int  (*paint)(void* hwnd, void* hdc);             /* WM_PAINT; 1 = painted */
    int  (*key)(unsigned vk, int again);              /* a key goes down in the window (again: it is held); 1 = taken */
    int  (*close)(void* hwnd);                        /* the player closes the window; 1 = dealt with */
    /* rsx_live_draw.c, on the thread that draws */
    void (*pipelines)(unsigned done, unsigned all, double share);      /* what the title is going to draw is made before it may draw; share: of the work. 0, 0: the start goes on */
    int  (*now)(int ask);                             /* 1: the player does not want to wait for it; ask: it takes a while, offer it to him */
    void (*presented)(unsigned draws);                /* a picture of the title went to the screen; draws of the one before it */
    /* rsx_prepare.h: what the title is going to draw. Any thread */
    const void* list; unsigned list_size;             /* its pipelines, without anything of the title in it (tools/shader_list) */
    int  (*programs)(void (*add)(void* u, int vertex, const void* code, unsigned size), void (*share)(void* u, double done), void* u);
                                                      /* every shader program in the player's own files; 0 all read, 1 some are missing or damaged, -1 none */
    int  (*playing)(void);                            /* a match runs: the processor belongs to it */
} rsx_start_hooks;
extern rsx_start_hooks g_rsx_start;                   /* rsx_live_draw.c */
#ifdef __cplusplus
}
#endif
#endif
