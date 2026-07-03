# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-02)

Branch `vulkan-backend`. The backend **builds, initializes, and renders 2D pixel-perfectly**:
clear → geometry → textures → text all match the GL baseline. `core_basic_window` is byte-identical.

Image-equivalence: **185 / 646 frames pass** (frames 0/10/30 per example).

Done (committed, `[rlvk]`): device init (7eec5357) → cleared frame (5d90d249) → 2D geometry
(5adcc5cd) → textures+text+readback (f7decf1a) → Bresenham lines (partial, in progress).

## Remaining buckets (see rlvk-plan.md for the fix per bucket)

- [ ] 2D lines — horizontal 1px lines still off by one row (Bresenham fixed curves/diagonals)
- [ ] Textures — blend modes, non-point filtering, NPOT, updates, mipmaps
- [ ] 3D / models — depth buffer + depth test + GL/VK clip-z remap + culling
- [ ] Custom shaders — runtime GLSL→SPIR-V (shaderc), uniform reflection, `rlSetUniform*`
- [ ] Framebuffers / render textures
- [ ] Compute / SSBO / instancing
- [ ] 87 "missing" examples crash/hang on the above stubs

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
