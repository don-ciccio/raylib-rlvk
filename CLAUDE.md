# CLAUDE.md - raylib

## Project Overview

raylib v6.0 — A simple, easy-to-use C99 library for video games programming. No external dependencies. Licensed under zlib/libpng.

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
- `src/rlgl.h` — OpenGL abstraction layer (header-only, standalone-capable). NEVER modify this header — the Vulkan backend (`rlvk.h`) implements the same API.
- `src/rlvk.h` — Vulkan 1.4 backend implementation of `rlgl.h` (single-header library, `RLVK_IMPLEMENTATION` toggle). See "Vulkan Backend" section below.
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

A Vulkan 1.4 backend that implements the **exact same `rlgl.h` API** as the OpenGL backend. The header is included verbatim — `rlgl.h` is **never modified**. `rlvk.h` provides function bodies for every `RLAPI` symbol declared there.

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

Initial skeleton. Real implementations: matrix stack, vertex submission hot path, render-batch allocation with persistent-mapped GPU buffer, Vulkan instance/device/queue creation, bindless descriptor set, frame ring. Stubbed (with TODO markers and design notes): texture upload, shader-object creation, framebuffer rendering scope management, the actual draw flush in `rlDrawRenderBatch`.

### Hard requirements — Vulkan 1.4 minimum

Required device extensions:
- `VK_EXT_shader_object` — replaces all `VkPipeline` objects with `VkShaderEXT`. There are NO pipelines in this backend.
- `VK_EXT_host_image_copy` — direct CPU→VkImage upload, no staging buffer dance.
- `VK_EXT_depth_clip_control` — GL-style [-1,1] clip-z accepted natively (`vkCmdSetDepthClipNegativeOneToOneEXT`), so shaders (including user shaders) need no clip-z remap.
- `VK_EXT_sample_locations` — MSAA scopes set GL's reported 4x sample positions (the Y-mirror of Vulkan's standard pattern) so edge coverage matches the GL backend bit-for-bit under unmirrored rendering.

Required 1.4-core features (`VkPhysicalDeviceVulkan14Features`): `dynamicRenderingLocalRead`, `pushDescriptor`, `maintenance5`, `maintenance6`.

Required 1.3-core features: `dynamicRendering`, `synchronization2`.

Required 1.2-core features: `bufferDeviceAddress`, `descriptorIndexing`, `runtimeDescriptorArray`, `shaderSampledImageArrayNonUniformIndexing`, `descriptorBindingPartiallyBound`, `descriptorBindingSampledImageUpdateAfterBind`, `descriptorBindingVariableDescriptorCount`, `timelineSemaphore`.

Required 1.1-core features: `multiview`.

### Architecture commitments

- **No `VkPipeline` objects.** Shader objects are bound via `vkCmdBindShadersEXT`. Linked stages use `VK_SHADER_CREATE_LINK_STAGE_BIT_EXT` for performance. `vkGetShaderBinaryDataEXT` persists per-shader binaries to disk for warm starts.
- **No `VkRenderPass` / `VkFramebuffer` objects.** All rendering uses `vkCmdBeginRendering` / `vkCmdEndRendering`. `rlEnableFramebuffer` is bookkeeping; the rendering scope opens lazily at next draw.
- **Per-unit push-descriptor textures.** (ARCHITECTURE PIVOT 2026-07-03, replaces the original bindless design.) Set 0 is a push-descriptor layout of combined image samplers, one binding per GL texture unit (binding 0 = `texture0`). Each draw pushes the textures its shader consumes via `vkCmdPushDescriptorSet`, matching rlgl's texture-unit model exactly; draws split per texture like rlgl (which the batch logic always did anyway).
- **Real vertex input.** (PIVOT.) Batch and mesh vertex data are bound as actual vertex buffers via `vkCmdSetVertexInputEXT` at raylib's canonical attribute locations (0=position, 1=texcoord, 2=normal, 3=color), so stock raylib GLSL vertex shaders (`in vec3 vertexPosition;` …) compile unmodified. Missing mesh attributes are satisfied with the instance-rate divisor-0 broadcast trick (`vertexAttributeInstanceRateZeroDivisor`, 1.4 core).
- **BDA for non-vertex buffer data.** Bone matrices (`rlSetUniformMatrices`) and SSBOs (`rlBindShaderBuffer`) remain `VkDeviceAddress`-based (`GL_EXT_buffer_reference`).
- **Persistent-mapped vertex buffer.** `rlVertexBuffer.vertices/texcoords/normals/colors/indices` pointers point into a `HOST_VISIBLE | HOST_COHERENT` mapped buffer; each flush copies the used range into a per-frame bump arena that is bound as the vertex/index buffer (fence-gated reuse).
- **Runtime GLSL via glslang relaxed rules.** (PIVOT.) `rlLoadShaderCode` compiles raylib's GLSL 330 with `GLSLANG_SHADER_VULKAN_RULES_RELAXED + AUTO_MAP_BINDINGS + AUTO_MAP_LOCATIONS`: loose `uniform`s are gathered into an implicit default uniform block backed by a per-shader host-mapped UBO (SPIR-V reflection provides name→offset for `rlGetLocationUniform`/`rlSetUniform*`); `sampler2D`s auto-bind to the push-descriptor set. The stock raylib default shader compiles at init through this same path.
- **Synchronization2 only.** Every barrier is `VkDependencyInfo` consumed by `vkCmdPipelineBarrier2`. Every submit is `vkQueueSubmit2`. Timeline semaphores throughout.
- **Stereo = rlgl's per-eye flush loop.** (PIVOT 2026-07-04, replaces multiview.) The batch flush repeats per eye with half-width viewports and per-eye view-offset/projection matrices, exactly like `rlgl.h` — required for pixel-equivalence with the GL backend's output.
- **Unmirrored rendering + flip at present.** (PIVOT 2026-07-04, replaces the negative-height viewport.) Every scope — swapchain included — rasterizes with a POSITIVE viewport into a per-frame intermediate (or MSAA) image in GL's memory orientation, so rasterizer boundary tie-breaks (fill rule, Bresenham rows), `gl_FragCoord`, winding, and MSAA sample positions match GL natively. The frame is Y-flipped into the swapchain at present/readback: an exact row-swap blit, or the MSAA resolve pass. MSAA resolve is a manual fullscreen pass doing the sRGB-correct average (decode → linear mean → encode) that NVIDIA GL's resolve performs; `VK_RESOLVE_MODE_AVERAGE` averages raw bytes and cannot match. GL's 4x sample positions apply verbatim via `VK_EXT_sample_locations`.

### API compliance with `rlgl.h`

- `rlGetVersion()` returns `RL_OPENGL_43` (closest capability tier in the existing enum; no header change).
- `rlGetGlTextureFormats()` preserves a GL-enum lookup table for caller compatibility but is never consumed internally.
- `rlGetProcAddress()` returns NULL.
- `rlSetBlendFactors()` accepts GL enums; translated to `VkBlendFactor`/`VkBlendOp` via switch table.
- `rlVertexBuffer` struct layout is binary-stable (32-bit indices via `GRAPHICS_API_OPENGL_33` define). `vaoId` and `vboId[5]` are zeroed (no GL VBO concept here).
- Shader handles, texture handles, FB handles are slot indices into internal tables (not Vulkan handles directly). `unsigned int 0` = invalid slot.
- The compile barrier: `rlvk.h` defines `GRAPHICS_API_VULKAN_14` and `GRAPHICS_API_OPENGL_33` (the latter solely to fix `rlVertexBuffer`'s struct layout). It does NOT define `RLGL_IMPLEMENTATION`. An `#error` triggers if `RLGL_IMPLEMENTATION` is also defined in the same build.

### Coding conventions (mandatory in this file)

**Compound literals for all Vulkan struct construction.** `sType` is the first positional value (no `.sType =`). `pNext` is the second positional value when non-NULL — when NULL, omit it entirely. All other fields use designated initializers, and ONLY when non-default. Default-zero fields are omitted.

```c
VK_CHECK(vkCreateSemaphore(VKRL.device,
    &(VkSemaphoreCreateInfo){
        VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
        &(VkSemaphoreTypeCreateInfo){
            VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
            .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
        },
    }, VK_ALLOC, &VKRL.timelineSemaphore));
```

**Anonymous enums with `_COUNT`** for fixed lookup tables and array sizes:

```c
enum {
    VKRL_QUEUE_GRAPHICS,
    VKRL_QUEUE_TRANSFER,
    VKRL_QUEUE_COUNT,
};
```

**Array designated initializers with bracket-enum indices:**

```c
static const char *deviceExtensions[VKRL_DEV_EXT_COUNT] = {
    [VKRL_DEV_EXT_SHADER_OBJECT  ] = VK_EXT_SHADER_OBJECT_EXTENSION_NAME,
    [VKRL_DEV_EXT_HOST_IMAGE_COPY] = VK_EXT_HOST_IMAGE_COPY_EXTENSION_NAME,
    [VKRL_DEV_EXT_SWAPCHAIN      ] = VK_KHR_SWAPCHAIN_EXTENSION_NAME,
};
```

**`PFN_FUNCS` X-macro** for declaring and loading Vulkan function pointers (one definition list, used twice):

```c
#define PFN_FUNCS                       \
    PFN_FUNC(CreateShadersEXT)          \
    PFN_FUNC(CmdBindShadersEXT)         \
    /* ... */

#define PFN_FUNC(_func) static PFN_vk##_func vk##_func;
PFN_FUNCS
#undef PFN_FUNC

// Inside vkLoadEntrypoints():
#define PFN_FUNC(_func) vk##_func = (PFN_vk##_func)vkGetDeviceProcAddr(VKRL.device, "vk" #_func);
PFN_FUNCS
#undef PFN_FUNC
```

**Naming.** `vk` prefix (no underscore) for Vulkan-specific helpers that don't collide with the API: `vkPixelDataSize`, `vkFormatFromRlFormat`, `vkAllocTextureSlot`, `vkFindMemoryType`. Where collision would occur (e.g. `vkCreateInstance`), use `vkInit*` instead: `vkInitInstance`, `vkInitLogicalDevice`, `vkInitBindless`, `vkInitFrameRing`. Matrix helpers stay lower-camelCase: `matrixIdentity`, `matrixMultiply`. Internal `RLAPI` function bodies use the same `PascalCase` as the public API by definition.

**Macros.** `VK_ALLOC` (= `NULL`), `COUNT(arr)`, `VK_CHECK(expr)` (logs on non-`VK_SUCCESS`), `CHECK(cond, msg)` (logs on truthy condition).

**Struct field ordering — descending size, bools at the bottom.** Inside any `typedef struct` (or anonymous nested struct), order fields from largest alignment to smallest:

1. 8B-aligned: pointers, handles (`VkInstance`/`VkDevice`/etc. are dispatchable handles, `VkBuffer`/`VkImage`/etc. are non-dispatchable but still 64-bit on 64-bit platforms), `uint64_t`, structs/arrays whose largest member is 8B-aligned.
2. 4B-aligned: `int`, `uint32_t`, `float`, enums (`VkFormat`, `VkImageLayout`, etc.), arrays of 4B types, `Matrix` (which is 4B-aligned floats).
3. 1B-aligned: `bool`, `unsigned char`, arrays of these.

Within a tier, prefer larger total bytes first (large arrays before small fields of the same alignment) for readability.

This applies to ALL structs in the file including the global `rlvkData` and its nested `State` and `Caps` substructs. The global `rlvkData` ordering puts the big slot tables first, then `State`, then smaller arrays/handles, then 4B and Caps, then bool-free 4B scalars.

### Tunables

Defined at the top of the file with `#ifndef` guards (override at build time):
- `VKRL_BINDLESS_MAX_TEXTURES` (default 16384)
- `VKRL_MAX_SHADER_SLOTS` (default 256)
- `VKRL_MAX_FRAMEBUFFER_SLOTS` (default 64)
- `VKRL_MAX_BUFFER_SLOTS` (default 4096)

### Platform integration (out of scope of `rlgl.h`)

The Vulkan instance/device are created in `rlglInit`. The platform layer (`platforms/*.c`) is expected to create the `VkSurfaceKHR` and call `rlvkAttachSurface(VkSurfaceKHR)`. This hook is declared in `rlvk.h` (the public section, before the implementation block) and is **not** part of `rlgl.h`'s public API. Swapchain creation, frame submission, and per-frame command-buffer recording are stubbed for the initial.

### What's deliberately NOT used

- `VK_EXT_descriptor_buffer` — push descriptors + BDA cover everything needed; descriptor buffer would refactor without simplifying.
- **Bindless texture array** — the original design; abandoned in the 2026-07-03 pivot. Draws were already split per texture (rlgl semantics), so bindless bought nothing and forced a `texIndex` dialect into every shader, breaking stock-GLSL compatibility.
- `VK_EXT_graphics_pipeline_library` — obsoleted by shader objects.
- `VkPipelineCache` — replaced by per-shader binary caching via `vkGetShaderBinaryDataEXT`.
- Mesh shaders, descriptor buffer, fragment shading rate, ray tracing — out of scope for raylib's immediate-mode batched workload.

### Build integration (TODO)

`CMakeLists.txt` and `Makefile` have not yet been updated to wire in `rlvk.h`. When doing so, the build option should be exclusive: either the GL backend (current default, via `#define RLGL_IMPLEMENTATION` in `rcore.c`) OR the Vulkan backend (via `#define RLVK_IMPLEMENTATION` in one TU and a corresponding `rlvk.h` include) — never both. Linking the Vulkan backend requires `vulkan-1.dll`/`libvulkan.so` (Vulkan loader) and eventually `glslang`/`shaderc` for runtime GLSL→SPIR-V compilation.

### See also

- `claude-consistency-audit.md` — the public API consistency audit driving any potential rlgl.h changes (none allowed for the Vulkan backend).
- The header comment of `rlvk.h` — concise design summary mirrored from this section.
