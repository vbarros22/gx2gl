# Compatibility

What has been checked on a console, and with what. The LearnOpenGL examples
are the test suite: each one exercises a few features in a small program, so
a failing example points at a feature.

## LearnOpenGL

The [Wii U port](https://github.com/vbarros22/LearnOpenGL-wiiu/tree/wiiu) runs the
examples unmodified (a GLFW shim replaces the window and input). All of them
render at 1080p. Tested on a retail Wii U with Aroma, December 2026.

| Example | Features | Result |
|---|---|---|
| 3.model_loading/1.model_loading | textured model, many meshes | ✅ |
| 4.advanced_opengl/2.stencil_testing | stencil test, outlines | ✅ |
| 4.advanced_opengl/3.2.blending_sort | alpha blending | ✅ |
| 4.advanced_opengl/5.1.framebuffers | render to texture, post-processing | ✅ |
| 4.advanced_opengl/6.1.cubemaps_skybox | cube maps | ✅ |
| 4.advanced_opengl/8.advanced_glsl_ubo | uniform blocks | ✅ |
| 4.advanced_opengl/9.1.geometry_shader_houses | geometry shaders | ✅ |
| 4.advanced_opengl/10.1.instancing_quads | instancing, divisors | ✅ |
| 4.advanced_opengl/10.3.asteroids_instanced | 100,000 instances | ✅ about 6 fps: the GPU's triangle rate |
| 4.advanced_opengl/11.2.anti_aliasing_offscreen | MSAA framebuffer, resolve blit | ✅ |
| 5.advanced_lighting/2.gamma_correction | sRGB textures, `bool` uniforms | ✅ |
| 5.advanced_lighting/3.1.3.shadow_mapping | depth textures | ✅ |
| 5.advanced_lighting/3.2.1.point_shadows | depth cube map in one pass (`gl_Layer`) | ❌ shadows come out as stripes: [gl_layer.md](gl_layer.md) |
| 5.advanced_lighting/4.normal_mapping | normal maps, tangent space | ✅ |
| 5.advanced_lighting/5.3.parallax_occlusion_mapping | loops with texture reads | ✅ |
| 5.advanced_lighting/6.hdr | 16-bit float render target, tone mapping | ✅ |
| 5.advanced_lighting/7.bloom | 2 render targets, ping-pong blur, uniform arrays | ✅ slow (about 7 fps): 10 blur passes at 1080p |
| 5.advanced_lighting/8.1.deferred_shading | 3 render targets, struct arrays, depth blit to the screen | ✅ about 7 fps: 32 lights per pixel |
| 5.advanced_lighting/8.2.deferred_shading_volumes | the same, with light volumes | ✅ |
| 5.advanced_lighting/9.ssao | 3 render targets, 1-channel targets, 64-sample kernel | ✅ |
| 6.pbr/1.1.lighting | PBR | ✅ |
| 6.pbr/1.2.lighting_textured | PBR with texture maps | ✅ |
| 6.pbr/2.2.1.ibl_specular | HDR environment, cube map mips, BRDF LUT | ✅ |
| 6.pbr/2.2.2.ibl_specular_textured | the same, textured | ⚠️ the gold sphere has black specks |
| 7.in_practice/2.text_rendering | FreeType glyphs, a buffer rewritten for each glyph | ✅ |

23 of 25 render correctly, one has a small artifact, one needs a missing
feature.

## Games

| Game | Renderer | Result |
|---|---|---|
| [Quake II (yquake2)](https://github.com/vbarros22/yquake2-wiiu/tree/wiiu) | GL3 | ✅ full speed, with The Reckoning and Ground Zero. |
| [Taisei](https://github.com/vbarros22/taisei-wiiu/tree/wiiu) | GL 3.3 | ✅ full speed, with BC-compressed textures and the shader cache. |

## Test apps (`examples/`)

Small apps for one feature each, built by CI with the library:
`gl-features-test`, `gl-fbo-test`, `gl-mip-test`, `gl-alpha-test`,
`gl-matrix-test`, `gl-gs-test` and `gl-gs-demo` (geometry shaders). Each
writes a log to the SD card.

## Fixed along the way

Bugs that these programs found in gx2gl or CafeGLSL, in case one looks
familiar:

- A fragment shader with 3 or more outputs only wrote the first two (CafeGLSL
  enabled render targets 0 and 1 only).
- `glBufferSubData` overwrote data that queued draws still had to read
  (text drawn one glyph at a time showed the last glyph).
- Uniform arrays and `bool` uniforms were written in the wrong layout and
  value.
- MSAA resolves into linear textures stayed black.
- Fragment output 0 was copied to every render target.
- `GL_DEPTH_COMPONENT` renderbuffers didn't match the screen's depth format,
  so depth blits to the screen failed.
