# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-02)

Branch `vulkan-backend`. The backend **builds, initializes, and renders 2D + 3D**: clear → geometry
→ textures → text → depth/3D all match the GL baseline. `core_basic_window` is byte-identical; 3D
scenes render correctly and are stable across frames.

Image-equivalence: **253 / 646 frames pass** (frames 0/10/30 per example), up from 9 pre-textures.

Done (committed, `[rlvk]`): device init (7eec5357) → cleared frame (5d90d249) → 2D geometry
(5adcc5cd) → textures+text+readback (f7decf1a) → Bresenham lines + docs (07267da9) → 3D depth +
clip-z + matrix-stack fix + per-frame bump arena (854976c5).

## Remaining buckets (see rlvk-plan.md for the fix per bucket)

- [ ] **Custom shaders (~35, biggest)** — `rlLoadShader` stub; needs runtime GLSL→SPIR-V (shaderc),
      uniform reflection, `rlSetUniform*`. Several of the ~29 crashed examples die here too.
- [ ] **Mesh rendering / loaded models** — `rlLoadVertexArray`/`rlDrawVertexArray*` stubbed; 3D
      models loaded from files (not immediate-mode DrawCube/etc.) don't draw or crash.
- [ ] Textures (~18) — blend modes, non-point filtering, NPOT, updates, mipmaps
- [ ] 2D lines (~15 shapes + grids) — Bresenham fixed curves/diagonals; **horizontal 1px lines
      still off by one row** (the main residual for shapes/grid near-passes)
- [ ] Framebuffers / render textures (crashers)
- [ ] Compute / SSBO / instancing (crashers)
- [x] 3D depth/perspective/cull — done (854976c5)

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
