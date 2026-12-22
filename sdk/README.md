# gx2gl SDK (experimental geometry shader build)

Prebuilt gx2gl (OpenGL 3.3 Core on GX2) and CafeGLSL (runtime GLSL compiler)
for Wii U homebrew, with geometry shader support.

- `include/`: gx2gl headers (`<gl/gl.h>`, `<gx2gl/present.h>`, ...)
- `lib/`: `libgl33_gx2_core.a` and `libcafeglsl.a`
- `template/`: a minimal app with a geometry shader; build it with
  `cmake -S template -B build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake`
- `docs/geometry-shaders.md`: how to use geometry shaders and what works
- `docs/compatibility.md`: what has been tested on a console, and the results
- `docs/gl_layer.md`: layered rendering, which isn't implemented yet

Needs devkitPro with the Wii U toolchain (wut) and CMake.

## Writing an app

The template already does all of this; keep it when you start from scratch.

- **Read input every frame** with `VPADRead`, and also `KPADReadEx` if you
  support Wii Remotes, even if the app ignores the result. Aroma plugins
  (screenshots, the plugin menu, other button combos) see the buttons by
  hooking those calls. An app that never reads input makes them look broken.
- **Keep the standard loop**: `while (WHBProcIsRunning()) { ...;
  GX2GL_Present(); }`, then `GX2GL_DeleteContext()`. When the app is closed
  from the HOME Menu, gx2gl notices that the GPU buffers were released and
  skips GPU work in that cleanup. Before v0.5.1-gs the console could freeze on
  exit.
- **Don't hard-code 1280x720.** The TV buffer follows the console's video
  setting (480p, 720p or 1080p). The default viewport already covers it. If
  you set one yourself, read the size from `WHBGfxGetTVColourBuffer()`.

This is an experimental build of work in progress on both projects:
gx2gl is mid-rewrite and not conformant yet, and geometry shader support has
only been run with small shaders. Report problems with the log your app writes.

Licenses: gx2gl is MIT (`licenses/gx2gl.txt`); CafeGLSL is built from Mesa,
whose licenses are in `licenses/cafeglsl/`.
