# CLAUDE.md - raylib

## Project Overview

raylib v6.0 — A simple, easy-to-use C99 library for video games programming. No external dependencies. Licensed under zlib/libpng.

## Session lessons — read first

`.claude/memory/` holds one lesson per file (one-line summary on the first line). Read the
summary lines at the start of every session before substantive work. Record new corrections
and confirmed approaches there, including why they mattered; update existing notes rather
than creating duplicates; delete notes proven incorrect; do not save what this file, the
tracker, or git history already records.

## Build

- **CMake** (primary, v3.25+): `cmake -B build && cmake --build build`
- **Makefile**: `cd src && make`
- **Zig**: `zig build`

## Source Structure

- `src/raylib.h` — Public API (~500+ functions, all `RLAPI` prefixed)
- `src/rcore.c` — Window management, input, timing. Includes platform backend at compile time.
- `src/rshapes.c` — 2D shape drawing primitives
- `src/rtextures.c` — Image/texture loading, processing, drawing
- `src/rtext.c` — Text rendering, font loading (TTF, FNT, BDF)
- `src/rmodels.c` — 3D models, animation, mesh generation, collision
- `src/raudio.c` — Audio loading, playback, streaming (WAV, OGG, MP3, FLAC, XM, MOD, QOA)
- `src/rlgl.h` — OpenGL abstraction layer (header-only, standalone-capable). NEVER modify this header — the Vulkan backend (`rlvk.h`) implements the same API. Three interchangeable graphics backends sit behind the `rl*` API: OpenGL drivers (rlgl's own GL paths), software (`rlsw.h`), and Vulkan (`rlvk.h`) — selected at compile time via `GRAPHICS=GRAPHICS_API_*`.
- `src/rlvk.h` — Vulkan 1.3 backend implementation of `rlgl.h` (single-header library, `RLVK_IMPLEMENTATION` toggle, same integration role as `rlsw.h`). See "Vulkan Backend" section below.
- `src/external/rlsw.h` — software rasterizer backend (`GRAPHICS_API_OPENGL_SOFTWARE`): implements the GL-1.1 subset that rlgl's GL-1.1 path consumes; CPU-deterministic (tested bit-exact against its own baseline).
- `src/raymath.h` — Vector/matrix/quaternion math (header-only, standalone-capable)
- `src/rcamera.h` — Camera systems (header-only, standalone-capable)
- `src/rgestures.h` — Gesture detection (header-only, standalone-capable)
- `src/config.h` — Compile-time feature flags per module
- `src/platforms/` — Platform backends (GLFW, SDL, RGFW, Win32, Emscripten, DRM, Android, Memory)
- `src/external/` — All bundled third-party libraries (stb, miniaudio, glad, cgltf, par_shapes, etc.)
- `examples/` — 218 examples across 8 categories
- `tools/rexm/` — Example manager for testing/validation

## API Conventions

- **PascalCase** for functions and types, **camelCase** for parameters
- **Load/Unload** pairs for resource lifecycle
- **Is*Valid** checks for every resource type (except Mesh — identified as a gap)
- **Begin/End** pairs for scoped rendering modes
- **V suffix** = Vector2/Vector3 parameter variant (e.g., `DrawCircle` vs `DrawCircleV`)
- **Ex suffix** = Extended parameters (more control)
- **Pro suffix** = Full control (origin, rotation)
- **Rec suffix** = Rectangle parameter variant
- **Lines/Wires suffix** = Outline variant (Lines for 2D, Wires for 3D)
- Color last parameter convention for Draw functions

## Known API Inconsistencies

A comprehensive audit has been performed and documented in `claude-consistency-audit.md`. Key findings:

- V suffix is overloaded: means "Vector" (DrawCircleV), "Vertical" (DrawRectangleGradientV), and "vector/array" (SetShaderValueV)
- Parameter type mismatches between Draw* and ImageDraw* (float radius vs int radius, float thick vs int thick)
- Brightness/contrast have different value ranges between Image* and Color* functions
- Missing const qualifiers on hash functions and SaveFileData
- rings/slices parameter order reversed between DrawSphereEx and DrawCapsule
- Comment verb tense inconsistencies (End vs Ends, Check vs Checks)
- Several modality gaps (e.g., DrawSphereWires has no simple form, IsMeshValid missing, no DrawTriangleLines3D)
- Full gap analysis with prioritized fix plan in sections 7-9 of the audit

## Testing

No unit test framework. Testing is done through:
- Example compilation across all platforms (GitHub Actions CI)
- `rexm` tool for example validation
- Manual testing

## Vulkan Backend (`src/rlvk.h`)

A Vulkan 1.3 backend that implements the **exact same `rlgl.h` API** as the OpenGL backend. The header is included verbatim — `rlgl.h` is **never modified**. `rlvk.h` provides function bodies for every `RLAPI` symbol declared there.

### Single-header usage

```c
// In ONE translation unit (typically rcore.c or a dedicated rlvk_glue.c):
#define RLVK_IMPLEMENTATION
#include "rlvk.h"

// Anywhere else (platform code that needs the surface hook):
#include "rlvk.h"
```

Including `rlvk.h` automatically:
- defines `GRAPHICS_API_VULKAN_14` (so other modules can detect the active backend with `#if defined`)
- defines `GRAPHICS_API_OPENGL_33` solely to fix `rlgl.h`'s `rlVertexBuffer` struct layout to use 32-bit indices (`rlgl.h` itself is unmodified)
- includes `rlgl.h`

NEVER define `RLGL_IMPLEMENTATION` and `RLVK_IMPLEMENTATION` in the same build — the Vulkan and GL implementations conflict. `rlvk.h` enforces this with an `#error` guard.

### Status

Feature-complete against the image-equivalence suite (raylib_tests: 539 bit-exact + 86 tolerated + 21 skipped vs the GL baseline as of the 2026-07-07 standard-MSAA policy, zero Vulkan validation findings under full layer settings). Aliased rendering stays bit-exact; MSAA scenes carry measured AA-edge allowances by design. Remaining known gap: compute dispatch / SSBO binding (`shaders_rlgl_compute` excluded).

### Hard requirements — Vulkan 1.3 minimum (retargeted 2026-07-07 from the original 1.4 floor)

Required device extensions (each checked individually before `vkCreateDevice` with a precise missing-X fatal log; the first four are 1.4-core-promoted, so every 1.4 driver also ships them):
- `VK_KHR_push_descriptor` — set-0 per-draw texture pushes (`vkCmdPushDescriptorSetKHR`).
- `VK_EXT_host_image_copy` (feature `hostImageCopy`) — direct CPU→VkImage upload, no staging buffer dance (`vkCopyMemoryToImageEXT`/`vkTransitionImageLayoutEXT`).
- `VK_EXT_line_rasterization` (feature `bresenhamLines`) — match GL's 1px line pixel coverage.
- `VK_EXT_vertex_attribute_divisor` (features `vertexAttributeInstanceRateDivisor` + `ZeroDivisor`) — divisor-0 broadcast for missing mesh attributes.
- `VK_EXT_depth_clip_control` — GL-style [-1,1] clip-z accepted natively, so shaders (including user shaders) need no clip-z remap.
- `VK_KHR_swapchain`.

Required 1.3-core features: `dynamicRendering`, `synchronization2`. (SPIR-V 1.6 from shaderc's `vulkan_1_3` target is the hard floor: going below 1.3 would need KHR dynamic-rendering/sync2 extensions AND a SPIR-V retarget.)

Required 1.0 features: `wideLines`, `fillModeNonSolid`; plus `VK_EXT_depth_clip_control`'s `depthClipControl`.

The 2026-07-05/06 feature diet REMOVED former requirements: `VK_EXT_shader_object` (dead code deleted with the pipeline pivot), `bufferDeviceAddress` and all six descriptor-indexing features (zero consumers after the push-descriptor pivot), `timelineSemaphore` (binary semaphores + fences suffice), `multiview` and `dynamicRenderingLocalRead` (stereo is rlgl's per-eye flush loop). The 2026-07-07 retarget to 1.3 additionally dropped `maintenance5` (only consumer was a cosmetic `vkCmdBindIndexBuffer2`) and `maintenance6` (zero consumers). Do not reintroduce any of them without a consumer.

NOTE: the compile-time backend selector stays `GRAPHICS_API_VULKAN_14` (a build-system identifier wired through scripts and docs); the runtime device minimum is 1.3. `VK_EXT_sample_locations` was REMOVED as a requirement with the 2026-07-07 standard-MSAA policy (see Architecture commitments).

### Architecture commitments

- **Cached `VkPipeline` draw path.** (ARCHITECTURE PIVOT 2026-07-05, reverses the original "no pipelines" commitment after draw-cost measurements.) GL-equivalent state is baked into monolithic pipelines keyed by `rlvkPipelineKey` (shader slot, topology, vertex layout, blend, cull/polygon, depth, samples + GL sample locations, attachment formats) and bound once per state combo; only viewport and scissor stay dynamic (`VK_DYNAMIC_STATE_*_WITH_COUNT`), both dedup-gated. The `VkPipelineCache` is persisted to disk (`%TEMP%/raylib_rlvk.pipelinecache`) so warm runs create every pipeline instantly. raylib workloads use a small bounded key set (`RLVK_MAX_PIPELINES` 256). `VK_EXT_graphics_pipeline_library` fast-linking is detected (`Caps.graphicsPipelineLibrary`) but not yet wired (`RLVK_FASTLINK` reserved).
- **No `VkRenderPass` / `VkFramebuffer` objects.** All rendering uses `vkCmdBeginRendering` / `vkCmdEndRendering`. `rlEnableFramebuffer` is bookkeeping; the rendering scope opens lazily at next draw.
- **Per-unit push-descriptor textures.** (ARCHITECTURE PIVOT 2026-07-03, replaces the original bindless design.) Set 0 is a push-descriptor layout of combined image samplers, one binding per GL texture unit (binding 0 = `texture0`). Each draw pushes the textures its shader consumes via `vkCmdPushDescriptorSetKHR`, matching rlgl's texture-unit model exactly; draws split per texture like rlgl (which the batch logic always did anyway).
- **Real vertex input, baked into pipelines.** Batch and mesh vertex data are bound as actual vertex buffers at raylib's canonical attribute locations (0=position, 1=texcoord, 2=normal, 3=color), so stock raylib GLSL vertex shaders (`in vec3 vertexPosition;` …) compile unmodified; the vertex layout is part of `rlvkPipelineKey` (a 16-bit attribute mask), not dynamic state. Missing mesh attributes are satisfied with the instance-rate divisor-0 broadcast trick (`vertexAttributeInstanceRateZeroDivisor`, 1.4 core).
- **Static vs dynamic buffer placement.** `rlLoadVertexBuffer(..., dynamic=false)` puts data in DEVICE_LOCAL memory via a staged upload (`rlvkUploadBuffer`: in-frame arena copy recorded outside the rendering scope, or a one-shot fenced submission at load time before the swapchain exists); dynamic buffers stay host-cached, persistently mapped, and pooled with fence-gated reuse. `rlUpdateVertexBuffer` on a static buffer does a staged copy (GL `glBufferSubData` semantics, used by CPU-animated models). Treat the `dynamic` flag as a placement contract, not a hint.
- **Persistent-mapped vertex buffer.** `rlVertexBuffer.vertices/texcoords/normals/colors/indices` pointers point into a `HOST_VISIBLE | HOST_COHERENT` mapped buffer; each flush copies the used range into a per-frame bump arena that is bound as the vertex/index buffer (fence-gated reuse).
- **Runtime GLSL via glslang relaxed rules.** (PIVOT.) `rlLoadShaderCode` compiles raylib's GLSL 330 with `GLSLANG_SHADER_VULKAN_RULES_RELAXED + AUTO_MAP_BINDINGS + AUTO_MAP_LOCATIONS`: loose `uniform`s are gathered into an implicit default uniform block backed by a per-shader host-mapped UBO (SPIR-V reflection provides name→offset for `rlGetLocationUniform`/`rlSetUniform*`); `sampler2D`s auto-bind to the push-descriptor set. The stock raylib default shader compiles at init through this same path.
- **Synchronization2 only.** Every barrier is `VkDependencyInfo` consumed by `vkCmdPipelineBarrier2`. Every submit is `vkQueueSubmit2`. Frame pacing is binary-semaphore + fence based (per-frame fences gate resource reuse; `rlvkWaitInFlightFrames` replaces `vkDeviceWaitIdle` everywhere except final shutdown).
- **Stereo = rlgl's per-eye flush loop.** (PIVOT 2026-07-04, replaces multiview.) The batch flush repeats per eye with half-width viewports and per-eye view-offset/projection matrices, exactly like `rlgl.h` — required for pixel-equivalence with the GL backend's output.
- **Unmirrored rendering + flip at present.** (PIVOT 2026-07-04, replaces the negative-height viewport.) Every scope — swapchain included — rasterizes with a POSITIVE viewport into a per-frame intermediate (or MSAA) image in GL's memory orientation, so rasterizer boundary tie-breaks (fill rule, Bresenham rows), `gl_FragCoord`, and winding match GL natively. The frame is Y-flipped into the swapchain at present/readback with an exact row-swap blit.
- **Standard Vulkan MSAA.** (POLICY 2026-07-07, user decision — reverses the earlier GL-exact MSAA.) MSAA uses the implementation's sample pattern and the fixed-function `VK_RESOLVE_MODE_AVERAGE` resolve into the 1x intermediate at every scope close; the flip blit then presents it like the non-MSAA path. GL-exact MSAA (VK_EXT_sample_locations pattern baking + a manual sRGB-correct resolve pass) was implemented and worked, but was removed as not worth the machinery: AA edge differences vs the GL baseline are ACCEPTED and absorbed by measured per-scene allowances in the image-equivalence configs. Do not reintroduce the exact-match machinery without an explicit user request.

### API compliance with `rlgl.h`

- `rlGetVersion()` returns `RL_OPENGL_43` (closest capability tier in the existing enum; no header change).
- `rlGetGlTextureFormats()` preserves a GL-enum lookup table for caller compatibility but is never consumed internally.
- `rlGetProcAddress()` returns NULL.
- `rlSetBlendFactors()` accepts GL enums; translated to `VkBlendFactor`/`VkBlendOp` via switch table.
- `rlVertexBuffer` struct layout is binary-stable (32-bit indices via `GRAPHICS_API_OPENGL_33` define). `vaoId` and `vboId[5]` are zeroed (no GL VBO concept here).
- Shader handles, texture handles, FB handles are slot indices into internal tables (not Vulkan handles directly). `unsigned int 0` = invalid slot.
- The compile barrier: `rlvk.h` defines `GRAPHICS_API_VULKAN_14` and `GRAPHICS_API_OPENGL_33` (the latter solely to fix `rlVertexBuffer`'s struct layout). It does NOT define `RLGL_IMPLEMENTATION`. An `#error` triggers if `RLGL_IMPLEMENTATION` is also defined in the same build.

### Coding conventions (mandatory in this file — rlsw-aligned, 2026-07-04)

`rlvk.h` follows the same house patterns as `rlgl.h`/`rlsw.h` so it reads as a sibling backend: raylib banner format (DESCRIPTION/FEATURES/CONFIGURATION/DEPENDENCIES/zlib), `RLVK_VERSION`, `RLVKAPI` function specifier, `#undef RLVK_IMPLEMENTATION` inside the implementation block, and rlgl.h's exact section skeleton (`Defines and Macros` / `Types and Structures Definition` / `Global Variables Definition` / `Module Functions Declaration` / `Module Functions Definition - Matrix operations | Vertex level operations | OpenGL style functions | rlgl functionality` with rlgl's subsection headers / `Internal Functions Definition`). No em-dashes in comments. Banner sections include CONFIGURATION (integration pattern) and ARCHITECTURE (design decisions + why). Comments (2026-07-07, user standard): quick direct summaries in rlgl.h tone and density; 1-3 dense lines max inline, design rationale lives in the banner ARCHITECTURE section; validation suppressions keep their justification + verified SDK version.

**Naming (mirrors rlgl.h: `rl*` camelCase functions, `rlVertexBuffer`-style types, `RLGL` context):**
- Public hooks AND internal statics: `rlvk`-prefixed camelCase, exactly like rlgl's `rlLoadShaderDefault`/`rlMatrixMultiply` statics coexisting with its public API (`rlvkAttachSurface` public with `RLVKAPI`; `rlvkBeginFrame`, `rlvkApplyDrawState`, `rlvkAllocMemory`, `rlvkMatrixMultiply` static). rlgl-parallel names where an analog exists: `rlvkGetPixelDataSize` ≙ `rlGetPixelDataSize`, `rlvkGetVkTextureFormat` ≙ `rlGetGlTextureFormats`.
- Internal types: unsuffixed camelCase like `rlVertexBuffer`/`rlglData`: `rlvkTextureSlot`, `rlvkShaderSlot`, `rlvkDeadResource`, `rlvkData` (the context type), `rlvkScope`.
- Macros/constants/tunables: `RLVK_*` (`RLVK_CHECK`, `RLVK_ALLOC` = NULL, `RLVK_COUNTOF`, `RLVK_CHECK_LOG`).
- Global context: `RLVK` (type `rlvkData`, mirroring `RLGL`/`rlglData`). The `vk` prefix therefore means ONLY the real Vulkan API; `vk.*` is the runtime-loaded entry-point dispatch table (`RLVK_PFN_FUNCS` X-macro).
- Locals: full-word camelCase in raylib voice (`queuePriority`, `cmdBuffer`, `frameIndex`, `memReq`, `shader`, `arena`, `drawCall`); public-API parameter names copied from rlgl.h's own declarations (`srcX`/`srcWidth`/`bufferMask` on `rlBlitFramebuffer`). Domain abbreviations rlgl itself uses (`vboId`, `fboId`, `cmd*`) are fine.
- Base types (2026-07-07, user standard): the implementation uses the short fixed-width aliases from the `Base Types` block at the top of the implementation (`i8/u8..i64/u64`, `ill/ull`, `f16/f32/f64`) instead of `uint32_t`/`float`/etc. `f16` is guarded on `__FLT16_MANT_DIG__` (no MSVC support). Public rl* signatures keep rlgl.h's spellings only where rlgl.h itself declares them (typedef-compatible either way).
- Alignment (2026-07-07, user standard): within a block, line-continuation backslashes share one column, `#define` value columns align, struct member names/comments align per struct, enum `=` values align.

**Compound literals for all Vulkan struct construction.** `sType` is the first positional value (no `.sType =`). `pNext` is the second positional value when non-NULL — when NULL, omit it entirely. All other fields use designated initializers, and ONLY when non-default:

```c
RLVK_CHECK(vkCreateFence(RLVK.device,
    &(VkFenceCreateInfo){
        VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
    }, RLVK_ALLOC, &RLVK.frameFences[i]));
```

**Anonymous enums with `_COUNT`** for fixed tables (`RLVK_QUEUE_*`, `RLVK_DEV_EXT_*`), array designated initializers with bracket-enum indices for the corresponding tables. pNext chains: max one level of literal nesting; longer chains use sequential stack declarations.

**Struct field ordering — descending alignment, bools at the bottom** (8B handles/pointers/8B-arrays, then 4B ints/floats/enums, then 1B), larger arrays first within a tier. Applies to every struct including `rlvkData` and its `State`/`Caps` substructs.

**Resource lifetime.** GPU objects released while a command buffer may still reference them (recorded OR executing) go through `rlvkDeferDestroy` — destroyed when their frame slot's fence is next waited. Never destroy directly mid-frame; `vkDeviceWaitIdle` does NOT protect a still-recording command buffer.

**Validation.** The suite is expected to run clean under full `VK_LAYER_KHRONOS_validation` settings (including GPU-AV and best practices). Verified false flags and accepted-by-design vendor advisories are suppressed IN CODE via the `VK_EXT_layer_settings` `message_id_filter` list in `rlvkInitInstance`, each entry with a justification comment and the layer version it was verified against. Never suppress without that documentation.

### Tunables

Defined near the top with `#ifndef` guards (override at build time): `RLVK_MAX_TEXTURE_SLOTS` (16384), `RLVK_MAX_SHADER_SLOTS` (256), `RLVK_MAX_FRAMEBUFFER_SLOTS` (64), `RLVK_MAX_BUFFER_SLOTS` (4096), `RLVK_MAX_DEAD_RESOURCES` (256), `RLVK_ARENA_SLOTS` (8).

### Platform integration (out of scope of `rlgl.h`)

The Vulkan instance/device are created in `rlglInit`. The platform layer (`platforms/*.c`) is expected to create the `VkSurfaceKHR` and call `rlvkAttachSurface(VkSurfaceKHR)`. This hook is declared in `rlvk.h` (the public section, before the implementation block) and is **not** part of `rlgl.h`'s public API. Swapchain creation, frame submission, and per-frame command-buffer recording are stubbed for the initial.

### What's deliberately NOT used

- `VK_EXT_shader_object` — the original draw-path design; the 2026-07-05 pivot reversed it after cached `VkPipeline`s measured faster on real workloads. All `VkShaderEXT` code is deleted.
- `VK_KHR_buffer_device_address` / timeline semaphores — removed in the feature diet: zero consumers after the push-descriptor pivot; binary semaphores + per-frame fences cover the frame ring.
- `VK_EXT_descriptor_buffer` — push descriptors cover everything needed; descriptor buffer would refactor without simplifying.
- **Bindless texture array** — the original design; abandoned in the 2026-07-03 pivot. Draws were already split per texture (rlgl semantics), so bindless bought nothing and forced a `texIndex` dialect into every shader, breaking stock-GLSL compatibility.
- `VK_EXT_graphics_pipeline_library` — detected and feature-enabled when present (`Caps.graphicsPipelineLibrary`), reserved for `RLVK_FASTLINK` fast-linked pipeline builds; not yet consumed.
- `vkGetShaderBinaryDataEXT` per-shader binary caching — the originally planned warm-start story; superseded by the 2026-07-05 pipeline pivot's disk-persisted `VkPipelineCache` (never implemented).
- Mesh shaders, descriptor buffer, fragment shading rate, ray tracing — out of scope for raylib's immediate-mode batched workload.

### Build integration (TODO)

`CMakeLists.txt` and `Makefile` have not yet been updated to wire in `rlvk.h`. When doing so, the build option should be exclusive: either the GL backend (current default, via `#define RLGL_IMPLEMENTATION` in `rcore.c`) OR the Vulkan backend (via `#define RLVK_IMPLEMENTATION` in one TU and a corresponding `rlvk.h` include) — never both. Linking the Vulkan backend requires `vulkan-1.dll`/`libvulkan.so` (Vulkan loader) and eventually `glslang`/`shaderc` for runtime GLSL→SPIR-V compilation.

### See also

- `claude-consistency-audit.md` — the public API consistency audit driving any potential rlgl.h changes (none allowed for the Vulkan backend).
- The header comment of `rlvk.h` — concise design summary mirrored from this section.
