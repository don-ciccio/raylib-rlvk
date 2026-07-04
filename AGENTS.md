# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-05, run 25)

Branch `vulkan-backend`. **504 / 646 frames pass** (project started at 9), **zero crashers**,
with `spatial_tolerance 1` in the diff (absorbs 1px rasterization tie-break shifts; user-approved).

Root causes fixed this stretch: float-attachment blending (deferred gbuffer erased by undefined
vec3 alpha; NVIDIA GL acts as alpha=1 -> blend disabled for 16F/32F attachments), ACTIVE vs BATCH
shader split (rlgl's rlEnableShader is bare glUseProgram; SetShaderValue before drawing hijacked
the whole batch -> spotlight 39104->0), bone attributes fall back to GL's generic default (0,0,0,1)
when SUPPORT_GPU_SKINNING=0 leaves them unbound (blend_custom 25251->0), MRT + rlLoadDrawQuad +
depth blit + scope-keyed FBO binding, vertexBoneIndices spelling.

## Remaining (124 frames, ~42 examples)

- core_vr_simulator (52.9k): stereo rendering (multiview) — unimplemented feature
- 3D perspective grid/wireframe lines (text_3d 15.4k, models tail): the tie-break class in
  perspective, beyond the ortho-only +0.5px nudge and the 1px spatial tolerance
- Shader-math precision (sieve 17.3k integer pattern, cel_shading, model_shader mip rounding,
  basic_lighting 9.4k specular pow): visually identical, not bit-matchable
- deferred 11.5k (frames 10/30 with orbiting lights — precision-class residual)
- audio visualizations (module_playing 6.2k), misc small tail — see vk_diff25.log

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
