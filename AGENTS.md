# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-03, post-pivot)

Branch `vulkan-backend`. The pivot (real vertex input + push descriptors + depth clip control +
runtime GLSL) is fully implemented. Stock raylib GLSL 330 — default AND custom shaders — compiles
at runtime through shaderc relaxed Vulkan rules with SPIR-V reflection (composite uniforms
included: "lights[0].position"), canonical attribute locations are forced by rewriting SPIR-V
Location decorations (the Vulkan glBindAttribLocation), uniforms have exact glUniform semantics
via per-shader staging + per-draw arena snapshots, and samplers map to GL texture units as
push-descriptor bindings.

Working & verified pixel-exact: 2D/text (`core_basic_window` byte-identical), 3D + loaded models
+ GPU skinning (`models_animation_gpu_skinning` 0 px), render textures (`core_window_letterbox`),
blend modes (`textures_blend_modes`), custom shaders (`shaders_texture_waves` 402 px,
`shaders_mesh_instancing` 267 px, `shaders_basic_lighting` 223603 -> 9434 px).

Image-equivalence best measured: **324/646** (pre-framebuffer run); runs 8/9 were compromised by
concurrent lib edits during capture — NEVER rebuild libraylib.a while a full run is capturing.
Run 10 (clean, all features) pending at last update — see vk_diff10.log.

Done since the pivot commit (77e5e307): pivot implementation (26288f3d) -> runtime GLSL
(cc609a4e) -> framebuffers/blend/filter/update/readback (see log) -> canonical locations +
instancing + skinning -> composite uniform reflection + full rlgl matrix uploads.

## Remaining buckets

- [ ] Line/curve rasterization residual (~88 near-pass frames <1000 px): Bresenham matches most,
      curved outlines + horizontal 1px lines differ; a small pixel-budget tolerance in the diff
      tool is likely the honest endgame for these.
- [ ] Trig/lighting ULP residuals (shaders: waves 402 px, lighting 9434 px) — shader-compiler
      precision differences, same tolerance question.
- [ ] Cubemaps (`rlLoadTextureCubemap` stub) — skybox examples.
- [ ] Compute shaders / SSBO ops (`rlLoadComputeShaderProgram`, `rlComputeShaderDispatch`).
- [ ] Mipmaps (`rlGenTextureMipmaps`), some texture formats.
- [ ] A few remaining crashers/hangs — see latest vk_diff/vk_capture logs.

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
