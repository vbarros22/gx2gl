#ifndef GX2GL_SHADER_CACHE_PUBLIC_H
#define GX2GL_SHADER_CACHE_PUBLIC_H

/*
 * gx2gl keeps every shader it compiles on the SD card, in
 * sd:/wiiu/gx2gl/shadercache/<title id>/, and reads it from there the next
 * time the same source is compiled: the first run of a game compiles, the
 * next ones don't. Entries are named after a hash of the source and the
 * compiler's version, so a changed shader or a new gx2gl compiles again by
 * itself. Delete the folder to start over.
 *
 * Under Aroma, OSGetTitleID() is the same for every homebrew app, so all of
 * them would share that folder: apps should pass a folder of their own to
 * GX2GL_SetShaderCacheDirectory().
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Where to keep the cache ("fs:/vol/external01/..." for the SD card), or
 * NULL to turn it off. Call before compiling shaders. */
void GX2GL_SetShaderCacheDirectory(const char *directory);

typedef struct {
    uint32_t hits;     /* shaders read from the cache */
    uint32_t misses;   /* shaders compiled because the cache had none */
    uint32_t stores;   /* shaders written to the cache */
    uint32_t failures; /* writes that failed (SD card full or read-only) */
} GX2GL_ShaderCacheStats;

void GX2GL_GetShaderCacheStats(GX2GL_ShaderCacheStats *stats);

#ifdef __cplusplus
}
#endif

#endif
