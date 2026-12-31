#pragma once
/*
 * Guards for the GX2 calls that wait for or flush the GPU.
 *
 * Once ProcUI takes the foreground away (HOME Menu -> Close, or the system
 * shutting the app down), GX2DrawDone, GX2Flush, GX2Invalidate and
 * GX2WaitTimeStamp can block forever and hang the console. Any GL call the
 * app makes in that window (a last frame, glDelete* in its cleanup...) would
 * reach one of them. So every use inside gx2gl goes through these, which do
 * nothing without the foreground. Finding by N3koSempai (wiiu-sdl3-gx2,
 * docs/notes-es/BUGS_DEL_DRIVER.md).
 *
 * This header is force-included into every gx2gl source file (see
 * CMakeLists.txt), after which the plain names refer to the guarded ones.
 */
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/state.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Set from the ProcUI acquire/release callbacks (gx2gl_sdl.cpp). Starts at 1
   so apps that never register them behave exactly as before. */
extern volatile int gx2gl_g_has_foreground;

static inline BOOL gx2gl_guarded_GX2DrawDone(void)
{
    return gx2gl_g_has_foreground ? GX2DrawDone() : TRUE;
}

static inline void gx2gl_guarded_GX2Flush(void)
{
    if (gx2gl_g_has_foreground) GX2Flush();
}

static inline void gx2gl_guarded_GX2Invalidate(GX2InvalidateMode mode, void *buffer, uint32_t size)
{
    if (gx2gl_g_has_foreground) GX2Invalidate(mode, buffer, size);
}

static inline BOOL gx2gl_guarded_GX2WaitTimeStamp(OSTime time)
{
    return gx2gl_g_has_foreground ? GX2WaitTimeStamp(time) : TRUE;
}

#ifdef __cplusplus
}
#endif

#define GX2DrawDone gx2gl_guarded_GX2DrawDone
#define GX2Flush gx2gl_guarded_GX2Flush
#define GX2Invalidate gx2gl_guarded_GX2Invalidate
#define GX2WaitTimeStamp gx2gl_guarded_GX2WaitTimeStamp
