#ifndef GX2GL_SHADER_CACHE_H
#define GX2GL_SHADER_CACHE_H

/*
 * Shader cache on the SD card. CafeGLSL takes tenths of a second per shader,
 * and games compile their shaders when they start or when a level loads.
 * gx2gl keeps every compiled shader in a file named after a hash of its
 * source, the compiler's version and the cache format; the next time the
 * same source is compiled, the file is read instead.
 *
 * Files go to sd:/wiiu/gx2gl/shadercache/<title id>/ unless the app picks
 * another directory, or none, with GX2GL_SetShaderCacheDirectory().
 */

#include <gx2/shaders.h>
#include <stdbool.h>
#include <stdint.h>

#include "gx2gl_cafeglsl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t hash;
    uint32_t check;
} gx2gl_shader_cache_key_t;

/* Kinds of entries. */
enum {
    GX2GL_SHADER_CACHE_VERTEX = 1,
    GX2GL_SHADER_CACHE_PIXEL = 2,
    GX2GL_SHADER_CACHE_GEOMETRY_SET = 3,
};

/* The key of up to three sources compiled as `kind` with `flags`. */
gx2gl_shader_cache_key_t gx2gl_shader_cache_key(uint32_t kind, uint32_t flags,
                                                const char *compiler_version,
                                                const char *source0, const char *source1,
                                                const char *source2);

/* NULL when the cache is off or has no entry. */
GX2VertexShader *gx2gl_shader_cache_load_vertex(gx2gl_shader_cache_key_t key);
GX2PixelShader *gx2gl_shader_cache_load_pixel(gx2gl_shader_cache_key_t key);
bool gx2gl_shader_cache_load_geometry_set(gx2gl_shader_cache_key_t key,
                                          gx2gl_cafeglsl_geometry_set_t *out);

void gx2gl_shader_cache_store_vertex(gx2gl_shader_cache_key_t key, const GX2VertexShader *shader);
void gx2gl_shader_cache_store_pixel(gx2gl_shader_cache_key_t key, const GX2PixelShader *shader);
void gx2gl_shader_cache_store_geometry_set(gx2gl_shader_cache_key_t key,
                                           const gx2gl_cafeglsl_geometry_set_t *set);

/* Shaders the cache loaded are freed here, not by CafeGLSL. Return false
 * for shaders the cache didn't load. */
bool gx2gl_shader_cache_free_vertex(GX2VertexShader *shader);
bool gx2gl_shader_cache_free_pixel(GX2PixelShader *shader);
bool gx2gl_shader_cache_free_geometry(GX2GeometryShader *shader);

#ifdef __cplusplus
}
#endif

#endif
