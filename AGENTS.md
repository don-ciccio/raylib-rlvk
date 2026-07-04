# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-05, run 26)

Branch `vulkan-backend`. **504 / 646 frames pass** (from 9 at project start), **zero crashers**,
`spatial_tolerance 1` active. MSAA 4x implemented (FLAG_MSAA_4X_HINT): per-frame multisampled
color+depth resolved into the swapchain, per-scope sample state, rectangular lines under MSAA.
The 20 MSAA-baseline examples dropped 3-5x in diff (basic_lighting 9440->2034, text_3d 15388->3319)
but their AA edge gradients still differ at sample-coverage granularity (max delta ~71).

## Remaining (124 frames) — decomposition

- **MSAA edge gradients** (~40 frames, 1k-10k band): VK vs GL sample coverage on antialiased
  edges. Y-mirrored VK_EXT_sample_locations was tried and measured WORSE (committed disabled).
  Driver-level; needs tolerance policy (color tolerance ~8 or percent budget) if desired.
- core_vr_simulator (52.9k): stereo/multiview — unimplemented feature.
- shaders_eratosthenes_sieve (17.3k): per-pixel integer-math ULP, patterns visually identical.
- deferred f10/f30 (11.5k): orbiting-light precision residual (f0 = 1363).
- audio_module_playing (8.9k): uninvestigated.
- Tail of 46 frames <100px + 24 at 100-1k: curve/AA remnants.

Recent root-cause fixes: float-attachment blend-off, active/batch shader split, bone attribute
GL defaults (0,0,0,1), MSAA, spatial tolerance, horizontal-line tie-break nudge, empty-frame
readback, depth-only FBOs, MRT, rlLoadDrawQuad, GLSL sanitizer, mipmaps, cubemaps.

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
