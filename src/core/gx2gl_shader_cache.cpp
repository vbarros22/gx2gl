#include "gx2gl_shader_cache.h"

#include <gx2gl/shader_cache.h>

#include <errno.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <vector>

extern "C" {
#include <coreinit/cache.h>
#include <coreinit/title.h>
}

/* Bump when the file layout, or what gx2gl does with a compiled shader
 * before storing it, changes: old files are then ignored. */
static const uint32_t kFormatVersion = 1;
static const uint32_t kMagic = 0x47585343; /* 'GXSC' */

static struct {
    bool configured;
    bool enabled;
    bool directory_made;
    char directory[256];
    uint32_t hits, misses, stores, failures;
    std::vector<void *> owned;
} g_cache;

/* ---- configuration ---- */

/* mkdir every directory of `path` below the SD card's root. */
static void make_directories(const char *path) {
    static const char kRoot[] = "fs:/vol/external01/";
    char partial[256];
    size_t length = strlen(path);
    if (length >= sizeof(partial)) return;
    memcpy(partial, path, length + 1);
    size_t start = strncmp(partial, kRoot, sizeof(kRoot) - 1) == 0 ? sizeof(kRoot) - 1 : 1;
    for (size_t i = start; i < length; ++i) {
        if (partial[i] != '/') continue;
        partial[i] = '\0';
        mkdir(partial, 0777);
        partial[i] = '/';
    }
    mkdir(partial, 0777);
}

static void configure_default(void) {
    if (g_cache.configured) return;
    g_cache.configured = true;
    snprintf(g_cache.directory, sizeof(g_cache.directory),
             "fs:/vol/external01/wiiu/gx2gl/shadercache/%016llx",
             (unsigned long long)OSGetTitleID());
    g_cache.enabled = true;
}

extern "C" void GX2GL_SetShaderCacheDirectory(const char *directory) {
    g_cache.configured = true;
    g_cache.directory_made = false;
    if (!directory || !directory[0]) {
        g_cache.enabled = false;
        g_cache.directory[0] = '\0';
        return;
    }
    snprintf(g_cache.directory, sizeof(g_cache.directory), "%s", directory);
    size_t length = strlen(g_cache.directory);
    while (length > 1 && g_cache.directory[length - 1] == '/')
        g_cache.directory[--length] = '\0';
    g_cache.enabled = true;
}

extern "C" void GX2GL_GetShaderCacheStats(GX2GL_ShaderCacheStats *stats) {
    if (!stats) return;
    stats->hits = g_cache.hits;
    stats->misses = g_cache.misses;
    stats->stores = g_cache.stores;
    stats->failures = g_cache.failures;
}

static bool entry_path(gx2gl_shader_cache_key_t key, char *path, size_t size) {
    configure_default();
    if (!g_cache.enabled) return false;
    int n = snprintf(path, size, "%s/%016llx%08lx.gxs", g_cache.directory,
                     (unsigned long long)key.hash, (unsigned long)key.check);
    return n > 0 && (size_t)n < size;
}

/* ---- keys ---- */

static void fnv(uint64_t *h, uint32_t *c, const void *data, size_t size) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < size; ++i) {
        *h = (*h ^ p[i]) * 1099511628211ull;
        *c = (*c * 33u) ^ p[i];
    }
}

extern "C" gx2gl_shader_cache_key_t gx2gl_shader_cache_key(uint32_t kind, uint32_t flags,
                                                           const char *compiler_version,
                                                           const char *source0,
                                                           const char *source1,
                                                           const char *source2) {
    uint64_t h = 1469598103934665603ull;
    uint32_t c = 5381u;
    uint32_t header[3] = {kFormatVersion, kind, flags};
    fnv(&h, &c, header, sizeof(header));
    const char *parts[4] = {compiler_version ? compiler_version : "", source0, source1, source2};
    uint32_t total = 0;
    for (const char *part : parts) {
        uint32_t length = part ? (uint32_t)strlen(part) : 0xFFFFFFFFu;
        fnv(&h, &c, &length, sizeof(length));
        if (part) {
            fnv(&h, &c, part, length);
            total += length;
        }
    }
    gx2gl_shader_cache_key_t key = {h, c ^ total};
    return key;
}

/* ---- writing ---- */

namespace {

struct Writer {
    std::vector<uint8_t> data;
    void u32(uint32_t v) { bytes(&v, sizeof(v)); }
    void bytes(const void *p, size_t n) {
        const uint8_t *b = (const uint8_t *)p;
        data.insert(data.end(), b, b + n);
    }
    void str(const char *s) {
        uint32_t n = s ? (uint32_t)strlen(s) : 0;
        u32(n);
        bytes(s ? s : "", n);
    }
};

struct Reader {
    const uint8_t *p, *end;
    bool ok = true;
    bool take(void *out, size_t n) {
        if (!ok || (size_t)(end - p) < n) return ok = false;
        memcpy(out, p, n);
        p += n;
        return true;
    }
    uint32_t u32() {
        uint32_t v = 0;
        take(&v, sizeof(v));
        return v;
    }
    char *str() {
        uint32_t n = u32();
        if (!ok || (size_t)(end - p) < n) {
            ok = false;
            return NULL;
        }
        char *s = (char *)malloc(n + 1);
        if (!s) {
            ok = false;
            return NULL;
        }
        memcpy(s, p, n);
        s[n] = '\0';
        p += n;
        return s;
    }
    void *program(uint32_t *size_out) {
        uint32_t n = u32();
        *size_out = n;
        if (!ok || n == 0 || (size_t)(end - p) < n) {
            ok = false;
            return NULL;
        }
        void *program = memalign(GX2_SHADER_PROGRAM_ALIGNMENT, n);
        if (!program) {
            ok = false;
            return NULL;
        }
        memcpy(program, p, n);
        p += n;
        DCFlushRange(program, n);
        return program;
    }
    template <typename T> T *array(uint32_t count) {
        if (!ok || count == 0) return NULL;
        if (count > 4096) {
            ok = false;
            return NULL;
        }
        T *a = (T *)calloc(count, sizeof(T));
        if (!a) ok = false;
        return a;
    }
};

template <typename S> void write_common(Writer &w, const S *s) {
    w.u32((uint32_t)s->mode);
    w.u32(s->uniformBlockCount);
    for (uint32_t i = 0; i < s->uniformBlockCount; ++i) {
        w.str(s->uniformBlocks[i].name);
        w.u32(s->uniformBlocks[i].offset);
        w.u32(s->uniformBlocks[i].size);
    }
    w.u32(s->uniformVarCount);
    for (uint32_t i = 0; i < s->uniformVarCount; ++i) {
        w.str(s->uniformVars[i].name);
        w.u32((uint32_t)s->uniformVars[i].type);
        w.u32(s->uniformVars[i].count);
        w.u32(s->uniformVars[i].offset);
        w.u32((uint32_t)s->uniformVars[i].block);
    }
    w.u32(s->initialValueCount);
    if (s->initialValueCount)
        w.bytes(s->initialValues, s->initialValueCount * sizeof(GX2UniformInitialValue));
    w.u32(s->loopVarCount);
    if (s->loopVarCount) w.bytes(s->loopVars, s->loopVarCount * sizeof(GX2LoopVar));
    w.u32(s->samplerVarCount);
    for (uint32_t i = 0; i < s->samplerVarCount; ++i) {
        w.str(s->samplerVars[i].name);
        w.u32((uint32_t)s->samplerVars[i].type);
        w.u32(s->samplerVars[i].location);
    }
    w.u32(s->size);
    w.bytes(s->program, s->size);
}

template <typename S> void read_common(Reader &r, S *s) {
    s->mode = (GX2ShaderMode)r.u32();
    s->uniformBlockCount = r.u32();
    s->uniformBlocks = r.array<GX2UniformBlock>(s->uniformBlockCount);
    for (uint32_t i = 0; r.ok && i < s->uniformBlockCount; ++i) {
        s->uniformBlocks[i].name = r.str();
        s->uniformBlocks[i].offset = r.u32();
        s->uniformBlocks[i].size = r.u32();
    }
    s->uniformVarCount = r.ok ? r.u32() : 0;
    s->uniformVars = r.array<GX2UniformVar>(s->uniformVarCount);
    for (uint32_t i = 0; r.ok && i < s->uniformVarCount; ++i) {
        s->uniformVars[i].name = r.str();
        s->uniformVars[i].type = (GX2ShaderVarType)r.u32();
        s->uniformVars[i].count = r.u32();
        s->uniformVars[i].offset = r.u32();
        s->uniformVars[i].block = (int32_t)r.u32();
    }
    s->initialValueCount = r.ok ? r.u32() : 0;
    s->initialValues = r.array<GX2UniformInitialValue>(s->initialValueCount);
    if (s->initialValues)
        r.take(s->initialValues, s->initialValueCount * sizeof(GX2UniformInitialValue));
    s->loopVarCount = r.ok ? r.u32() : 0;
    s->loopVars = r.array<GX2LoopVar>(s->loopVarCount);
    if (s->loopVars) r.take(s->loopVars, s->loopVarCount * sizeof(GX2LoopVar));
    s->samplerVarCount = r.ok ? r.u32() : 0;
    s->samplerVars = r.array<GX2SamplerVar>(s->samplerVarCount);
    for (uint32_t i = 0; r.ok && i < s->samplerVarCount; ++i) {
        s->samplerVars[i].name = r.str();
        s->samplerVars[i].type = (GX2SamplerVarType)r.u32();
        s->samplerVars[i].location = r.u32();
    }
    if (r.ok) s->program = r.program(&s->size);
}

template <typename S> void free_common(S *s) {
    for (uint32_t i = 0; s->uniformBlocks && i < s->uniformBlockCount; ++i)
        free((void *)s->uniformBlocks[i].name);
    free(s->uniformBlocks);
    for (uint32_t i = 0; s->uniformVars && i < s->uniformVarCount; ++i)
        free((void *)s->uniformVars[i].name);
    free(s->uniformVars);
    for (uint32_t i = 0; s->samplerVars && i < s->samplerVarCount; ++i)
        free((void *)s->samplerVars[i].name);
    free(s->samplerVars);
    free(s->initialValues);
    free(s->loopVars);
    free(s->program);
}

void write_vertex(Writer &w, const GX2VertexShader *s) {
    w.bytes(&s->regs, sizeof(s->regs));
    write_common(w, s);
    w.u32(s->attribVarCount);
    for (uint32_t i = 0; i < s->attribVarCount; ++i) {
        w.str(s->attribVars[i].name);
        w.u32((uint32_t)s->attribVars[i].type);
        w.u32(s->attribVars[i].count);
        w.u32(s->attribVars[i].location);
    }
    w.u32(s->ringItemsize);
    w.u32((uint32_t)s->hasStreamOut);
    w.bytes(s->streamOutStride, sizeof(s->streamOutStride));
}

void free_vertex(GX2VertexShader *s) {
    if (!s) return;
    free_common(s);
    for (uint32_t i = 0; s->attribVars && i < s->attribVarCount; ++i)
        free((void *)s->attribVars[i].name);
    free(s->attribVars);
    free(s);
}

GX2VertexShader *read_vertex(Reader &r) {
    GX2VertexShader *s = (GX2VertexShader *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    r.take(&s->regs, sizeof(s->regs));
    read_common(r, s);
    s->attribVarCount = r.ok ? r.u32() : 0;
    s->attribVars = r.array<GX2AttribVar>(s->attribVarCount);
    for (uint32_t i = 0; r.ok && i < s->attribVarCount; ++i) {
        s->attribVars[i].name = r.str();
        s->attribVars[i].type = (GX2ShaderVarType)r.u32();
        s->attribVars[i].count = r.u32();
        s->attribVars[i].location = r.u32();
    }
    s->ringItemsize = r.u32();
    s->hasStreamOut = (BOOL)r.u32();
    r.take(s->streamOutStride, sizeof(s->streamOutStride));
    if (!r.ok) {
        free_vertex(s);
        return NULL;
    }
    return s;
}

void write_pixel(Writer &w, const GX2PixelShader *s) {
    w.bytes(&s->regs, sizeof(s->regs));
    write_common(w, s);
}

void free_pixel(GX2PixelShader *s) {
    if (!s) return;
    free_common(s);
    free(s);
}

GX2PixelShader *read_pixel(Reader &r) {
    GX2PixelShader *s = (GX2PixelShader *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    r.take(&s->regs, sizeof(s->regs));
    read_common(r, s);
    if (!r.ok) {
        free_pixel(s);
        return NULL;
    }
    return s;
}

void write_geometry(Writer &w, const GX2GeometryShader *s) {
    w.bytes(&s->regs, sizeof(s->regs));
    write_common(w, s);
    w.u32(s->ringItemSize);
    w.u32((uint32_t)s->hasStreamOut);
    w.bytes(s->streamOutStride, sizeof(s->streamOutStride));
    w.u32(s->vertexProgramSize);
    w.bytes(s->vertexProgram, s->vertexProgramSize);
}

void free_geometry(GX2GeometryShader *s) {
    if (!s) return;
    free_common(s);
    free(s->vertexProgram);
    free(s);
}

GX2GeometryShader *read_geometry(Reader &r) {
    GX2GeometryShader *s = (GX2GeometryShader *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    r.take(&s->regs, sizeof(s->regs));
    read_common(r, s);
    s->ringItemSize = r.u32();
    s->hasStreamOut = (BOOL)r.u32();
    r.take(s->streamOutStride, sizeof(s->streamOutStride));
    if (r.ok) s->vertexProgram = r.program(&s->vertexProgramSize);
    if (!r.ok) {
        free_geometry(s);
        return NULL;
    }
    return s;
}

void begin_entry(Writer &w, uint32_t kind, gx2gl_shader_cache_key_t key) {
    w.u32(kMagic);
    w.u32(kFormatVersion);
    w.u32(kind);
    w.bytes(&key.hash, sizeof(key.hash));
    w.u32(key.check);
}

void save(gx2gl_shader_cache_key_t key, const Writer &w) {
    char path[300], temporary[310];
    if (!entry_path(key, path, sizeof(path))) return;
    if (!g_cache.directory_made) {
        make_directories(g_cache.directory);
        g_cache.directory_made = true;
        printf("gx2gl: shader cache in %s\n", g_cache.directory);
    }
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *f = fopen(temporary, "wb");
    if (!f) {
        ++g_cache.failures;
        return;
    }
    bool ok = fwrite(w.data.data(), 1, w.data.size(), f) == w.data.size();
    ok = (fclose(f) == 0) && ok;
    if (ok) {
        remove(path);
        ok = rename(temporary, path) == 0;
    }
    if (!ok) {
        remove(temporary);
        ++g_cache.failures;
        return;
    }
    ++g_cache.stores;
}

/* The entry's contents after its header, or empty. */
bool load(gx2gl_shader_cache_key_t key, uint32_t kind, std::vector<uint8_t> &data, Reader &r) {
    char path[300];
    if (!entry_path(key, path, sizeof(path))) return false;
    FILE *f = fopen(path, "rb");
    if (!f) {
        ++g_cache.misses;
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 4 * 1024 * 1024) {
        fclose(f);
        ++g_cache.misses;
        return false;
    }
    data.resize((size_t)size);
    bool ok = fread(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    r.p = data.data();
    r.end = data.data() + data.size();
    uint64_t hash = 0;
    ok = ok && r.u32() == kMagic && r.u32() == kFormatVersion && r.u32() == kind &&
         r.take(&hash, sizeof(hash)) && hash == key.hash && r.u32() == key.check && r.ok;
    if (!ok) {
        ++g_cache.misses;
        remove(path);
        return false;
    }
    return true;
}

/* A line in the app's log now and then: how much the cache saves. */
void report(void) {
    uint32_t lookups = g_cache.hits + g_cache.misses;
    if (lookups == 1 || lookups % 32 == 0)
        printf("gx2gl: shader cache: %u read, %u compiled, %u stored, %u write failures\n",
               (unsigned)g_cache.hits, (unsigned)g_cache.misses, (unsigned)g_cache.stores,
               (unsigned)g_cache.failures);
}

bool owned_remove(void *p) {
    for (size_t i = 0; i < g_cache.owned.size(); ++i) {
        if (g_cache.owned[i] == p) {
            g_cache.owned[i] = g_cache.owned.back();
            g_cache.owned.pop_back();
            return true;
        }
    }
    return false;
}

} // namespace

/* ---- API ---- */

extern "C" GX2VertexShader *gx2gl_shader_cache_load_vertex(gx2gl_shader_cache_key_t key) {
    std::vector<uint8_t> data;
    Reader r = {NULL, NULL};
    if (!load(key, GX2GL_SHADER_CACHE_VERTEX, data, r)) return NULL;
    GX2VertexShader *s = read_vertex(r);
    if (!s) {
        ++g_cache.misses;
        return NULL;
    }
    g_cache.owned.push_back(s);
    ++g_cache.hits;
    report();
    return s;
}

extern "C" GX2PixelShader *gx2gl_shader_cache_load_pixel(gx2gl_shader_cache_key_t key) {
    std::vector<uint8_t> data;
    Reader r = {NULL, NULL};
    if (!load(key, GX2GL_SHADER_CACHE_PIXEL, data, r)) return NULL;
    GX2PixelShader *s = read_pixel(r);
    if (!s) {
        ++g_cache.misses;
        return NULL;
    }
    g_cache.owned.push_back(s);
    ++g_cache.hits;
    report();
    return s;
}

extern "C" bool gx2gl_shader_cache_load_geometry_set(gx2gl_shader_cache_key_t key,
                                                     gx2gl_cafeglsl_geometry_set_t *out) {
    std::vector<uint8_t> data;
    Reader r = {NULL, NULL};
    if (!out || !load(key, GX2GL_SHADER_CACHE_GEOMETRY_SET, data, r)) return false;
    GX2VertexShader *vs = read_vertex(r);
    GX2GeometryShader *gs = vs ? read_geometry(r) : NULL;
    GX2PixelShader *ps = gs ? read_pixel(r) : NULL;
    if (!ps) {
        free_vertex(vs);
        free_geometry(gs);
        ++g_cache.misses;
        return false;
    }
    g_cache.owned.push_back(vs);
    g_cache.owned.push_back(gs);
    g_cache.owned.push_back(ps);
    out->vertex = vs;
    out->geometry = gs;
    out->pixel = ps;
    ++g_cache.hits;
    report();
    return true;
}

extern "C" void gx2gl_shader_cache_store_vertex(gx2gl_shader_cache_key_t key,
                                                const GX2VertexShader *shader) {
    if (!shader || !shader->program) return;
    Writer w;
    begin_entry(w, GX2GL_SHADER_CACHE_VERTEX, key);
    write_vertex(w, shader);
    save(key, w);
    report();
}

extern "C" void gx2gl_shader_cache_store_pixel(gx2gl_shader_cache_key_t key,
                                               const GX2PixelShader *shader) {
    if (!shader || !shader->program) return;
    Writer w;
    begin_entry(w, GX2GL_SHADER_CACHE_PIXEL, key);
    write_pixel(w, shader);
    save(key, w);
    report();
}

extern "C" void gx2gl_shader_cache_store_geometry_set(gx2gl_shader_cache_key_t key,
                                                      const gx2gl_cafeglsl_geometry_set_t *set) {
    if (!set || !set->vertex || !set->geometry || !set->pixel) return;
    Writer w;
    begin_entry(w, GX2GL_SHADER_CACHE_GEOMETRY_SET, key);
    write_vertex(w, set->vertex);
    write_geometry(w, set->geometry);
    write_pixel(w, set->pixel);
    save(key, w);
    report();
}

extern "C" bool gx2gl_shader_cache_free_vertex(GX2VertexShader *shader) {
    if (!shader || !owned_remove(shader)) return false;
    free_vertex(shader);
    return true;
}

extern "C" bool gx2gl_shader_cache_free_pixel(GX2PixelShader *shader) {
    if (!shader || !owned_remove(shader)) return false;
    free_pixel(shader);
    return true;
}

extern "C" bool gx2gl_shader_cache_free_geometry(GX2GeometryShader *shader) {
    if (!shader || !owned_remove(shader)) return false;
    free_geometry(shader);
    return true;
}
