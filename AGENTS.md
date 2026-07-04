# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-04, run 23)

Branch `vulkan-backend`. **438 / 646 image-equivalence frames pass bit-exact** (project started
at 9). **Zero crashing examples.** All major subsystems work: runtime GLSL (default + custom
shaders), MRT framebuffers, depth-only shadowmap FBOs + depth blit, fullscreen-quad passes,
cubemaps, mipmaps, instancing, GPU skinning, blend modes, scissor, point/wire modes.

The remaining 190 failing frames decompose as:
- ~104 frames <1k px + most of the 1k-10k band + several >10k (e.g. shaders_model_shader, visually
  identical): **cross-driver rasterization/precision differences** — curve/diagonal line
  tie-breaks, mipmap box-filter rounding vs NVIDIA GL, pow()/exp() ULP in lighting shaders.
  These are NOT bit-matchable from a different API against NVIDIA's GL rasterizer. Closing them
  requires a tolerance POLICY (e.g. pass if <0.5% px differ and mean delta small), not code.
- Real remaining work: deferred lighting contribution (gbuffer float sampling — geometry+albedo
  composite works), core_vr_simulator (stereo/multiview unimplemented), shaders_spotlight
  (textures render black — unexplained), models_animation_blend_custom, core_2d_camera_split_screen,
  text_3d_drawing, shaders_ascii/cel_shading (likely mip/precision class).

## Remaining work
- [ ] Decide the tolerance policy with the user (pixel-budget pass criteria) for the
      rasterization/ULP tail — the honest endgame for cross-API comparison
- [ ] Deferred lighting: lights land in the UBO but contribute black — suspect gbuffer
      position/normal sampling (RGBA16F attachments)
- [ ] Stereo rendering (multiview) for core_vr_simulator
- [ ] spotlight/blend_custom/split_screen-2d/text_3d individual diagnoses

## Build & test (quick)

```sh
# Vulkan + deterministic-capture lib
cd src && mingw32-make GRAPHICS=GRAPHICS_API_VULKAN_14 RAYLIB_LIBTYPE=STATIC \
    CC='gcc -pipe -DDETERMINISTIC_IMAGE_COMPARISON_CAPTURE'
# Example: link -lvulkan-1 (NOT -lopengl32). Run with validation:
#   VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation ./example.exe
```

Image-equivalence tests live in the sibling repo `../raylib_tests` (baseline vs rlvk, per-frame
PASS/FAIL + report.html). Comparison tools link GL raylib; examples link Vulkan raylib.

## Rules
- NEVER modify `rlgl.h`. Match its patterns in `rlvk.h`.
- pNext: max one level of nesting; 1.4-core features go on `VkPhysicalDeviceVulkan14Features`.
- Verify with a **screen-region grab or readback** — `PrintWindow` returns blank on Vulkan windows.
- Iterate one example at a time: build → capture → diff → fix → next.
