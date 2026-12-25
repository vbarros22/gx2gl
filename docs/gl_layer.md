# Layered rendering (`gl_Layer`): not implemented

A geometry shader can pick, per primitive, which layer of a layered
framebuffer attachment it draws to: one face of a cube map, or one slice of
a 2D array or 3D texture. OpenGL calls it layered rendering. gx2gl doesn't
implement it yet. Programs whose geometry shader writes `gl_Layer` (or
`gl_ViewportIndex`) link and draw, but every primitive lands in layer 0.
The link puts a warning in the program info log, and the first such link
prints one line on stdout.

What uses it: point-light shadows drawn in one pass (all 6 cube faces),
cascaded shadow maps drawn in one pass, and voxelization. LearnOpenGL's
`5.advanced_lighting/3.2.1.point_shadows`, `3.2.2.point_shadows_soft` and
`3.3.csm` show it: the depth cube map has one face drawn (with all the
geometry of the six) and five faces of whatever memory held, so the shadows
come out as stripes. Most games of the Wii U's era draw each face in its
own pass and don't need it.

## What's there already

- `glFramebufferTexture()` on a cube map or array attaches it as layered:
  `GLAttachmentRef::layered` is set, and `attachment_view_count()` reports
  every layer (`src/core/gl_framebuffer.cpp`).
- `glCheckFramebufferStatus()` checks layered and non-layered attachments
  (`GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS`).
- The color and depth buffers of a layered attachment are views of all the
  layers. The hardware writes one of them, the first, since nothing sets the
  render target array index.

## A way to do it: one pass per layer

The Latte can take a render target index from the geometry shader, but
CafeGLSL doesn't export `gl_Layer`, and gx2gl's geometry path would need to
program that output. A simpler route works with what exists:

1. **Rewrite the geometry shader** before it goes to CafeGLSL, in
   `gx2gl_prepare_shader_source_for_cafeglsl_ex()` for `GL_GEOMETRY_SHADER`:
   - declare `int _gx2gl_layer;` and `uniform int _gx2gl_layer_pass;`;
   - replace every `gl_Layer` with `_gx2gl_layer`;
   - replace `EmitVertex()` with
     `if (_gx2gl_layer == _gx2gl_layer_pass) EmitVertex()`, and the same for
     `EndPrimitive()`.

   A primitive is then only emitted in the pass for its layer. Note that
   `gl_Layer` is usually set once per primitive, before its vertices.
2. **Remember** at link time that the program writes `gl_Layer` (a flag
   next to `geometry_set`), and the location of `_gx2gl_layer_pass`.
3. **At draw time** (`src/core/gl_draw.cpp`), when the bound program has the
   flag and the draw framebuffer has a layered attachment, repeat the draw
   once per layer. For each pass:
   - point the color and depth buffers at that layer
     (`init_color_buffer_from_surface_view()` /
     `init_depth_buffer_from_surface_view()` with a slice and a count of 1);
   - set `_gx2gl_layer_pass` to the layer;
   - draw.

   Afterwards, restore the full views and mark the attachments dirty, as a
   normal draw does.
4. **Clears** of a layered attachment must clear every layer. Check
   `_gl_Clear()` with a cube-map depth attachment.

The cost is N draws instead of 1 (6 for a cube map), which is what a game
that draws each face itself pays anyway.

## How to test

LearnOpenGL's `3.2.1.point_shadows` in the Wii U port
(github.com/vbarros22/LearnOpenGL-wiiu, branch `wiiu`):

- **Shadows off:** a wooden room with cubes, which is right already.
- **Shadows on:** the same with the cubes' shadows on the walls. Today it
  shows stripes.

The A button toggles shadows. The example's log
(`sd:/wiiu/apps/learnopengl/3.2.1.point_shadows/3.2.1.point_shadows.log`)
shows gx2gl's warning while the feature is missing.
