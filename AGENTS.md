# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-04)

Branch `vulkan-backend`. **410 / 646 image-equivalence frames pass** (9 at project start; run 20).
Of the 218 failing frames: ~108 are <1000 px near-passes (line/curve rasterization + shader-math
ULP tail), ~6 are crashes (2 examples), the rest are mid-range diffs under investigation.

The full post-pivot stack works: runtime GLSL 330 (stock default AND custom shaders via shaderc
relaxed rules + SPIR-V reflection with composite/struct-array uniforms + canonical attribute
locations via SPIR-V rewrite + VS->FS interface matching BY NAME + gl_FragCoord Y-flip injection +
reserved-word sanitizer), real vertex input, push-descriptor texture units (16), UBO uniforms with
glUniform semantics, render textures (color and DEPTH-ONLY/shadowmap), sampleable depth textures,
cubemaps/skybox, mipmaps (CPU box filter + trilinear samplers), blend modes, scissor (clamped),
point/wire polygon modes, instancing, GPU skinning, backface culling with per-scope winding
(swapchain CCW / FBO CW), texture filter/wrap params, texture update/readback.

Big recent fixes: stale draw-call pointer on mid-vertex flush (sheared ALL multi-flush frames),
screenshot alpha=255 (rlgl parity), sampler unit-aliasing (rlSetUniformSampler(loc, UNIT)),
16-unit table (MATERIAL_MAP_EMISSION at unit 5 was dropped), plain-array UBO sizing.
Capture windows no longer steal focus (FLAG_WINDOW_UNFOCUSED under the capture define).

## Remaining work

- [ ] ~108 near-pass frames: 1px Bresenham/curve tessellation + shader ULP — likely needs a
      small pixel-budget tolerance policy decision rather than code
- [ ] shaders_deferred_rendering: multiple render targets (gbuffer) — rlActiveDrawBuffers + MRT
      scopes not implemented (renders, 183k off)
- [ ] core_vr_simulator: stereo rendering (multiview) not implemented
- [ ] shaders_spotlight_rendering (~35k): textured smileys render black — unexplained, parked
- [ ] models_animation_blend_custom (~21k): custom bone-blend shader path
- [ ] 2 crashers: shapes_logo_raylib_anim/textures_sprite_explosion fixed locally? verify vs run20
      missing list; remainder in vk_diff20.log
- [ ] Mid-range tail: work vk_diff20.log worst-first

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
