# AGENTS.md — raylib (Vulkan backend work)

Active effort: **`src/rlvk.h`, a Vulkan 1.4 backend for raylib**, driven to pixel-for-pixel
image-equivalence with the OpenGL backend across all examples.

**Read [`rlvk-plan.md`](rlvk-plan.md) first** — it has the architecture decisions, build/test
process, bug log, and the diagnosed remaining work. This file is the short tracker.

## Current status (2026-07-02)

Branch `vulkan-backend`. The backend **builds, initializes, and renders 2D + 3D**: clear → geometry
→ textures → text → depth/3D all match the GL baseline. `core_basic_window` is byte-identical; 3D
scenes render correctly and are stable across frames.

Image-equivalence: **298 / 646 frames pass** (frames 0/10/30 per example), up from 9 pre-textures.

Done (committed, `[rlvk]`): device init (7eec5357) → cleared frame (5d90d249) → 2D geometry
(5adcc5cd) → textures+text+readback (f7decf1a) → Bresenham lines + docs (07267da9) → 3D depth +
clip-z + matrix-stack fix + per-frame bump arena (854976c5) → RGB→RGBA texture expansion / crash
fix (b7898b90) → **mesh rendering / loaded models** (08e0da4f). Crashed examples: 29 → 4.

**ARCHITECTURE PIVOT (2026-07-03, user-approved):** converging on rlgl/stock-GLSL compatibility —
real vertex input (`CmdSetVertexInputEXT`) instead of BDA pull, push-descriptor per-unit textures
instead of bindless, glslang relaxed-rules runtime GLSL with implicit-UBO reflection, and
`VK_EXT_depth_clip_control` instead of the shader clip-z remap. See rlvk-plan.md "ARCHITECTURE
PIVOT" for details and order.

## Remaining buckets (see rlvk-plan.md for the fix per bucket)

- [ ] **Custom shaders (~34, biggest)** — `rlLoadShader` stub; needs runtime GLSL→SPIR-V (shaderc)
      AND GL-dialect→Vulkan translation (vertex `in` attribs vs the BDA-pull design; `uniform`s →
      push/UBO; sampler bindings). Large. Some remaining crashers die here (basic_pbr, deferred).
- [ ] Textures (~10) — blend modes, non-point filtering, NPOT, `rlReadTexturePixels` (to_image), mipmaps
- [ ] Line-rasterization residual (~20 shapes + models grids) — Bresenham matches most diagonals,
      but curved outlines (circle rings → line segments) differ ~1px, and horizontal 1px lines land
      one row above GL. NOTE: a global/per-line +0.5px Y viewport bias fixes horizontal lines but
      REGRESSES the matching diagonal/grid lines (net −30), so it was reverted (99b71959). Needs a
      smarter approach (or a small pixel-count tolerance in the diff tool).
- [ ] Framebuffers / render textures (a few crashers) — `rlLoadFramebuffer` stub
- [ ] Compute / SSBO / instancing
- [x] Mesh rendering (loaded models) — done (08e0da4f)
- [x] 3D depth/perspective/cull — done (854976c5)
- [x] RGB texture crash — done (b7898b90)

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
