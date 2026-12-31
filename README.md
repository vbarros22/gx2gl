# gx2gl

OpenGL 3.3 Core for Wii U homebrew, on top of GX2, the console's own
graphics API. GLSL shaders are compiled on the console when the app calls
`glCompileShader`, by [CafeGLSL](https://github.com/vbarros22/CafeGLSL) (Mesa's
R600 compiler built for the Wii U). If your game or engine renders with
OpenGL 3.3, gx2gl lets you port it without rewriting its renderer.

This is a fork of [ExpansionPak/gx2gl](https://github.com/ExpansionPak/gx2gl)
with geometry shaders and the fixes that the ports below needed.

**Status:** it works well enough to run full games, but it isn't a
conformant OpenGL implementation. See [what works](#what-works) and
[what doesn't](#what-doesnt-work-yet).

## Who uses it

| Project | What it shows |
|---|---|
| [Quake II (yquake2)](https://github.com/vbarros22/yquake2-wiiu/tree/wiiu) | the GL3 renderer, the full game and both mission packs |
| [Taisei](https://github.com/vbarros22/taisei-wiiu/tree/wiiu) | the GL 3.3 renderer, heavy post-processing |
| [LearnOpenGL](https://github.com/vbarros22/LearnOpenGL-wiiu/tree/wiiu) | 25 examples from the tutorial site, used as a test suite ([results](docs/compatibility.md)) |

## Quick start

1. Install devkitPro with the Wii U toolchain (`wut`) and CMake.
2. Download `gx2gl-sdk.tar.gz` from the
   [latest release](https://github.com/vbarros22/gx2gl/releases) and
   unpack it. It has the headers, `libgl33_gx2_core.a`, `libcafeglsl.a` and a
   template app.
3. Build the template:

   ```sh
   cd gx2gl-sdk/template
   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake
   cmake --build build
   ```

   Copy `build/my_gx2gl_app.wuhb` to `sd:/wiiu/apps/` and run it from the
   Aroma menu.

In your own CMake project, add the SDK's `include/` and link both libraries:

```cmake
target_include_directories(my_app PRIVATE ${GX2GL_SDK}/include)
target_link_libraries(my_app PRIVATE
    ${GX2GL_SDK}/lib/libgl33_gx2_core.a
    ${GX2GL_SDK}/lib/libcafeglsl.a
    wut stdc++ m)
```

### The app loop

```c
#include <gl/gl.h>
#include <gx2gl/present.h>
#include <vpad/input.h>
#include <whb/proc.h>

int main(void)
{
    WHBProcInit();
    GX2GL_Context context = GX2GL_CreateContext();
    GX2GL_MakeCurrent(context);
    /* ... create shaders, buffers, textures with plain OpenGL ... */
    while (WHBProcIsRunning()) {
        VPADStatus vpad;
        VPADReadError error;
        VPADRead(VPAD_CHAN_0, &vpad, 1, &error);  /* every frame, see below */
        /* ... draw ... */
        GX2GL_Present();  /* shows the frame on the TV and the GamePad */
    }
    GX2GL_DeleteContext(context);
    WHBProcShutdown();
    return 0;
}
```

Three rules (the template follows them):

- **Read input every frame** with `VPADRead` (and `KPADReadEx` for Wii
  Remotes), even if you ignore it: Aroma's screenshot button and plugin menu
  hook those calls.
- **Keep the `WHBProcIsRunning()` / `GX2GL_Present()` loop** and call
  `GX2GL_DeleteContext()` after it. Closing from the HOME Menu then exits
  cleanly.
- **Don't hard-code 1280x720.** The TV buffer follows the console's video
  setting (480p, 720p or 1080p). The default viewport already covers it; for
  the size, use `WHBGfxGetTVColourBuffer()`.

Apps that use SDL2 can get GL functions through `<gx2gl/gx2gl_sdl.h>`; the
Quake II and Taisei ports do that. For a GLFW-style app, see the small GLFW
shim of the LearnOpenGL port (`wiiu/glfw_wiiu.cpp`).

## What works

Tested on a console, by the ports above and the test apps in `examples/`:

- Vertex, fragment and **geometry shaders** (GLSL 330), uniforms, uniform
  arrays and structs, uniform blocks, `bool` uniforms.
- Vertex arrays, VAOs, instancing (`glDrawArraysInstanced`, divisors),
  streaming buffers (`glBufferData` / `glBufferSubData` every draw).
- 2D, cube map, 2D array and 3D textures, mipmaps, sRGB textures, float
  textures (16- and 32-bit), 1- and 2-channel formats, S3TC/DXT compressed
  textures (also sRGB), anisotropic filtering up to 16x.
- Framebuffer objects: several color attachments (G-buffers with 3 or more
  targets), float targets, depth and depth-stencil, renderbuffers, MSAA with
  `glBlitFramebuffer` resolves, depth blits to the screen.
- Depth, stencil, blending, face culling, scissor.

Where each feature was checked: [docs/compatibility.md](docs/compatibility.md).

## What doesn't work yet

- **Layered rendering:** `gl_Layer` / `gl_ViewportIndex` from a geometry
  shader are ignored, so one-pass point-light shadows and cascaded shadows draw
  into one layer. [docs/gl_layer.md](docs/gl_layer.md) describes a way to add
  it.
- **Transform feedback with a geometry shader.**
- **Shader compile hitches, the first time:** shaders compile on the console
  the first time they're used, a few tenths of a second each. gx2gl keeps
  them in `sd:/wiiu/gx2gl/shadercache/<title id>/` and reads them from there
  afterwards. Under Aroma every homebrew app reports the same title ID, so
  call `GX2GL_SetShaderCacheDirectory()` from `<gx2gl/shader_cache.h>` with a
  folder of your own app (the cache can also be turned off there).
- **`textureGather()` with a component argument** returns wrong results on
  the console (found by N3koSempai while porting upscalers). Neither port
  uses it; avoid it or gather with four `texelFetch` calls.
- Performance is what a 2012 GPU at 1080p gives: the LearnOpenGL deferred
  shading example (32 lights per pixel) runs at about 7 fps. Quake II runs at
  full speed; Taisei's 3D stage backgrounds are pixel-bound and drop it to
  20-30 frames a second in busy scenes.

## Closing from the HOME Menu

Once the system takes the foreground away (HOME Menu -> Close), the GX2 calls
that wait for or flush the GPU can block forever. gx2gl skips them while it
doesn't have the foreground, so GL calls an app makes while closing (a last
frame, its cleanup) can't hang the console. This needs the ProcUI callbacks
that `GX2GL_SDL_*` registers; apps with their own loop should register the
same. Test HOME -> Close with a level running, not only quitting from the
game's menu.

## Debugging

- `GX2GL_GetLastErrorSite()` (`<gx2gl/stats.h>`) names the gx2gl function that
  raised the last GL error; `GX2GL_GetFrameStats()` gives draws, GPU waits and
  the slowest call of each frame. The LearnOpenGL shim logs both.
- The LearnOpenGL port has a **texture viewer**: MINUS shows the example's
  textures one by one, which shows which pass of a multi-pass effect goes
  wrong.
- The [`shader-probe`](https://github.com/vbarros22/gx2gl/tree/shader-probe)
  branch has a CI workflow that compiles shaders with CafeGLSL on Linux and
  prints the R600 disassembly and registers, without a console.
- When something renders wrong, please open an issue with a screenshot and
  your app's log.

## Building from source

Needs the devkitPro Wii U toolchain, CMake, Ninja, and a CafeGLSL build for
the Wii U (`libcafeglsl.a`, see
[CafeGLSL's BUILDING.md](https://github.com/vbarros22/CafeGLSL/blob/main/BUILDING.md)):

```sh
cmake -S . -B build -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/WiiU.cmake" \
    -DGX2GL_CAFEGLSL_ROOT=/path/to/CafeGLSL
cmake --build build
```

Output: `build/libgl33_gx2_core.a`. The CI workflow
(`.github/workflows/build.yml`) builds CafeGLSL, gx2gl and the test apps, and
publishes the SDK for each `sdk-*` tag.

## License

gx2gl is MIT (`LICENSE`). CafeGLSL is built from Mesa; its licenses come
with the SDK in `licenses/cafeglsl/`.
