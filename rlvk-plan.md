# rlvk — Vulkan 1.4 backend for raylib: plan, decisions, process, status

This is the working plan and running log for `src/rlvk.h`, the Vulkan 1.4 backend that implements
the exact same `rlgl.h` API as the OpenGL backend.

> **HISTORICAL RECORD.** Entries below describe the design as it stood when written and are NOT
> updated retroactively. Where this file conflicts with `CLAUDE.md`, `CLAUDE.md` is the current
> truth. The largest divergences: shader objects (`VkShaderEXT`) were REPLACED by cached
> `VkPipeline`s (2026-07-05 pivot; measured faster), and buffer-device-address, timeline
> semaphores, multiview, and the descriptor-indexing features were REMOVED in the feature diet
> (zero consumers). Do not reintroduce architecture from this file without checking `CLAUDE.md`.

## Goal

Bring the Vulkan backend to **pixel-for-pixel image-equivalence with the OpenGL backend** across all
raylib examples. "Done" = every example's captured frames (0, 10, 30) are byte-identical (within a
small tolerance) to the committed GL baseline.

## Where things live

- `src/rlvk.h` — the backend (single header, `RLVK_IMPLEMENTATION`). NEVER modify `rlgl.h`.
- `src/rlvk_shaders.h` — embedded SPIR-V for the default shader (generated).
- `src/shaders/rlvk_default.{vert,frag}` — GLSL sources for the default shader.
- `src/rcore.c` — selects the backend under `GRAPHICS_API_VULKAN_14`; calls `InitVulkanSurface()`
  after `rlglInit`; contains the `DETERMINISTIC_IMAGE_COMPARISON_CAPTURE` capture hook.
- `src/platforms/rcore_desktop_glfw.c` — `GLFW_NO_API` window, `InitVulkanSurface()`, present in
  `SwapScreenBuffer`.
- `CLAUDE.md` — the original architecture spec (design commitments — do not relitigate).
- `../raylib_tests/` — the separate image-equivalence test repo (see "Testing" below).

Branch: `vulkan-backend` (off `deterministic-capture` off `master`). Commits are prefixed `[rlvk]`.

## Architecture commitments (from CLAUDE.md — keep)

- **No VkPipeline** — `VK_EXT_shader_object` (`VkShaderEXT`) bound via `vkCmdBindShadersEXT`, all
  state via dynamic state.
- **No render pass / framebuffer objects** — `vkCmdBeginRendering` (dynamic rendering) only.
- **Bindless textures** — one persistent descriptor set (set=0, binding=0) = array of
  `COMBINED_IMAGE_SAMPLER`; every texture gets a slot; per-draw `texIndex` in a push constant.
- **BDA for vertex data** — the persistent-mapped batch buffer is read in the vertex shader via
  `GL_EXT_buffer_reference`; addresses pushed in push constants. No vertex input state.
- **Host image copy** (`VK_EXT_host_image_copy`) — CPU→image upload, no staging buffer.
- **synchronization2** everywhere; **timeline** + binary semaphores.
- **Negative-height viewport** so GL-authored (Y-up) clip space presents correctly.
- Feature enablement: 1.4-core features go on `VkPhysicalDeviceVulkan14Features` (NOT separate
  structs — VUID-VkDeviceCreateInfo-pNext-10360). `shaderObject` is NOT 1.4-core, so its struct
  stays chained. `bresenhamLines`, `hostImageCopy`, `pushDescriptor`, `maintenance5/6`,
  `dynamicRenderingLocalRead` ARE 1.4-core → set on the V14 struct.
- Style: pNext nesting **max one level** — declare feature structs sequentially on the stack and
  link via pNext.

## Build

```sh
# UCRT64 toolchain on PATH; Vulkan SDK at $VULKAN_SDK (C:/VulkanSDK/1.4.313.1)
cd src
# Vulkan backend, optionally + deterministic capture flag:
mingw32-make GRAPHICS=GRAPHICS_API_VULKAN_14 RAYLIB_LIBTYPE=STATIC \
    CC='gcc -pipe -DDETERMINISTIC_IMAGE_COMPARISON_CAPTURE'
```

Link an example (note: `-lvulkan-1`, NOT `-lopengl32`):

```sh
gcc -pipe -o demo.exe core/core_basic_window.c -I../src -DPLATFORM_DESKTOP_GLFW \
  -DGRAPHICS_API_VULKAN_14 -L../src -lraylib \
  -L"$VULKAN_SDK/Lib" -lvulkan-1 -lgdi32 -lwinmm -luser32 -lkernel32
```

Regenerate the default shader SPIR-V after editing `src/shaders/rlvk_default.*`:

```sh
glslc --target-env=vulkan1.3 -O src/shaders/rlvk_default.vert -o v.spv
glslc --target-env=vulkan1.3 -O src/shaders/rlvk_default.frag -o f.spv
# then emit uint32 arrays rlvkDefaultVertSpv / rlvkDefaultFragSpv into src/rlvk_shaders.h
```

## Testing = image equivalence (../raylib_tests)

The deterministic capture flag `DETERMINISTIC_IMAGE_COMPARISON_CAPTURE` makes rendering a pure
function of the frame counter (fixed 60fps clock, fixed RNG seed, neutralized mouse, `GetFPS`
fixed), and `EndDrawing` screenshots frames `RAYLIB_SHOT_FRAMES` (default `0,10,30`) to
`RAYLIB_SHOT_DIR`, then `exit(0)`.

- Baseline (GL reference): `raylib_tests/image_equivalence/rlgl_baseline/<example>/frame_00NN.png`.
- Candidate (Vulkan): `.../rlvk/<example>/...`. Config `image_comparison.ini` sets `cmp_dir rlvk`.
- Tools (C99, in `raylib_tests/src/`): `image_comparison_capture`, `image_comparison_diff`
  (prints PASS/FAIL per frame + writes `report.html` with ref/candidate/amplified-diff images).

**IMPORTANT build separation**: the comparison TOOLS must link a **normal GL** raylib (their
env probe calls `glGetString`); the EXAMPLES must link the **Vulkan+deterministic** raylib. Same
lib path (`../../raylib/src/libraylib.a`), so build order matters: build GL lib → build tools;
then build Vulkan lib → build examples.

### Fast single-example loop (preferred while iterating)

```sh
# 1. build vulkan+det lib (above), then the one example (link vulkan)
# 2. capture 3 frames:
( cd examples/<cat> && RAYLIB_SHOT_DIR=/tmp/x RAYLIB_SHOT_FRAMES=0,10,30 timeout 12 ./the_example.exe )
# 3. mini-diff vs baseline: put rlgl_baseline/<ex> and rlvk/<ex> under a temp dir with a tiny
#    image_comparison.ini (ref_dir rlgl_baseline, cmp_dir rlvk, tolerance 2) and run image_comparison_diff.
```

### Verifying pixels
- **PrintWindow / normal screenshot tools return BLANK on a Vulkan window.** Use a screen-region
  grab (`CopyFromScreen`) or the readback (`rlReadScreenPixels`) which is what the capture uses.
- Run with `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` (add
  `VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT` for BDA/OOB faults). Keep it
  clean; only benign BestPractices notes are acceptable.

## Status (frame pass count out of 646; frames 0/10/30 per example)

| Milestone | State | Commit |
|---|---|---|
| Builds + device init (RTX 4090) | done | 7eec5357 |
| Cleared-color frame (surface+swapchain+present) | done | 5d90d249 |
| 2D geometry (shader objects + BDA) | done | 5adcc5cd |
| Textures + text + `rlReadScreenPixels` | done | f7decf1a |
| Bresenham lines (curved/diagonal outlines) | partial | (pending) |
| **Image-equivalence: 185 / 646 frames pass** | in progress | — |

`core_basic_window` and many 2D examples are **byte-identical** to baseline.

## Remaining buckets (diagnosed) and the fix for each

1. **2D lines (shapes ~21)** — Bresenham (`bresenhamLines` + `CmdSetLineRasterizationModeEXT`)
   fixed curved/diagonal outlines. RESIDUAL: **horizontal 1px lines are off by one row** (title
   underlines). Suspect pixel-center / negative-viewport rounding for horizontal lines. Next:
   investigate line vertex Y coords vs GL, or a half-pixel offset.
2. **Textures (~22)** — blend modes (`rlSetBlendMode`/`rlSetBlendFactorsSeparate` not wired to
   `CmdSetColorBlendEquationEXT`), non-point filtering (`rlTextureParameters` → sampler create is
   fixed at NEAREST/CLAMP; need per-texture filter/wrap + mip), NPOT, `rlUpdateTexture`,
   `rlGenTextureMipmaps`.
3. **3D / models (~56, models+core)** — depth buffer + depth test + clip-z remap + cull are now
   wired (per-frame depth images, `bresenhamLines`, `CmdSetDepthTestEnable` from state, shader
   `clip.z = (clip.z+clip.w)*0.5`, `frontFace = CW` for the negative viewport). Two bugs fixed:
   (a) `rlPushMatrix`/`rlPopMatrix` must only redirect to `transform` for `RL_MODELVIEW` (they were
   doing it unconditionally, so `BeginMode3D`'s projection push sent `rlFrustum` into `transform`
   and 3D got a 2D-ortho MVP — nothing on screen). Now matches rlgl. 3D frame 0 is near-exact.
   **REMAINING (blocker for animated/multi-flush frames):** cross-frame vertex-buffer race — with
   >1 flush per frame the 2 backing buffers are reused across frames without per-buffer fencing
   (currentBuffer advances per flush, fence is per frame), so frames 10/30 corrupt while frame 0 is
   fine. FIX: a **per-frame-in-flight bump arena** — at each flush, copy the used (pos|uv|nrm|col|idx,
   tightly packed for `vertexCounter` verts) into `arena[fi]` at a bump offset and point BDA there;
   reset the bump in `vkBeginFrame`; the frame fence then correctly gates reuse. This also fixes any
   multi-flush 2D example.
4. **Custom shaders (~34, biggest remaining)** — `rlLoadShader`/`rlLoadShaderProgram` are stubs.
   See the dedicated plan below.
5. **Framebuffers / render textures (~part of the 87 "missing")** — `rlLoadFramebuffer`,
   `rlFramebufferAttach`, `rlFramebufferComplete` are stubs; `rlEnableFramebuffer` must switch the
   dynamic-rendering target to an offscreen color(+depth) image.
6. **Compute / SSBO / instancing** — `rlLoadShaderBuffer`, `rlComputeShaderDispatch`,
   `rlDrawVertexArrayInstanced`, `rlBindShaderBuffer` are stubs.
7. **"missing"** = examples that crashed/hung hitting one of the above stubs. Now down to ~4 after
   the RGB→RGBA texture-format fix; each remaining one unlocks as its feature lands.

## ARCHITECTURE PIVOT (2026-07-03) — converge on rlgl/GLSL compatibility

User-approved revision of the original commitments, so stock raylib GLSL 330 (default AND custom
shaders) runs essentially unmodified:

1. **Real vertex input** replaces BDA vertex pull: bind the arena / mesh VBOs as actual vertex
   buffers via `vkCmdSetVertexInputEXT` at raylib's canonical locations (0=pos, 1=uv, 2=normal,
   3=color). Stock `default.vs` compiles as-is; `rlSetVertexAttribute` becomes literal
   `VkVertexInputAttributeDescription2EXT`; instancing (locations 5–8 + divisor) falls out
   naturally. Missing mesh attributes → instance-rate divisor-0 broadcast
   (`vertexAttributeInstanceRateZeroDivisor`, 1.4 core).
2. **Push-descriptor per-unit textures** replace bindless: set 0 = push-descriptor combined image
   samplers, binding N = GL texture unit N (`texture0` → 0). `vkCmdPushDescriptorSet` per draw.
   Rationale: rlSetTexture already split draws per texture (rlgl semantics), so bindless bought
   nothing and its `texIndex` dialect broke stock-GLSL compatibility.
3. **glslang relaxed Vulkan rules** for runtime compilation: `GLSLANG_SHADER_VULKAN_RULES_RELAXED +
   AUTO_MAP_BINDINGS + AUTO_MAP_LOCATIONS` (confirmed present in the SDK's glslang C API; link
   glslang from the SDK). Loose uniforms → implicit `gl_DefaultUniformBlock` (compile VS+FS as one
   linked glslang *program* so the block merges across stages); SPIR-V reflection → name→offset for
   `rlGetLocationUniform`; `rlSetUniform*` writes a per-shader host-mapped UBO, bump-versioned per
   flush (glUniform semantics). Default shader compiles from stock raylib GLSL at init
   (`rlvk_shaders.h` becomes fallback only).
4. **`VK_EXT_depth_clip_control`** (`vkCmdSetDepthClipNegativeOneToOneEXT(cb, VK_TRUE)`) replaces
   the shader clip-z remap, so user `gl_Position` code needs no modification. Y-flip stays at the
   viewport level.

Unchanged: shader objects, dynamic rendering, host image copy, sync2, per-frame bump arena, matrix
state, readback, deterministic capture. BDA remains for SSBOs/bone matrices.

Implementation order: vertex input + push descriptors + depth clip control (internal shaders
rewritten to `in`-attribute style) → verify no regressions → glslang + reflection + UBO → custom
shaders → full-suite iteration.

## Custom shaders — implementation plan (the ~34-example bucket)

raylib custom shaders are GLSL 330 (OpenGL dialect) and follow strict conventions (fixed attribute
names `vertexPosition/vertexTexCoord/vertexNormal/vertexColor`, standard uniforms `mvp`,
`colDiffuse`, `texture0`, out `finalColor`). **Most examples override only the FRAGMENT shader**
(post-processing / color grading / SDF) and reuse the default vertex shader — so the hard part
(vertex attributes) usually isn't needed.

Prerequisite for the whole bucket: **link shaderc (or glslang) from the Vulkan SDK** for runtime
GLSL→SPIR-V, and build a **SPIR-V reflection → uniform-buffer** path so `rlGetLocationUniform` /
`rlSetUniform*` work.

### Conversion (GL-dialect → Vulkan/BDA), per piece
1. **Vertex `in` attributes → BDA pulls.** Strip the `in` decls; inject the same
   `buffer_reference` + push-constant preamble the mesh shader uses; rewrite each *known* attribute
   name to a BDA read indexed by `gl_VertexIndex` (`vertexPosition` → `vec3(posBuf.v[3*gvi+0],…)`).
   Mechanical because the names are fixed — no general GLSL parsing needed.
2. **Global `uniform`s → one UBO block.** Vulkan GLSL forbids loose global uniforms, so wrap all
   scalar/vec/mat uniforms into a single `layout(set=1,binding=0) uniform U { … }` block. After
   compiling, **reflect the SPIR-V** to build `name → byte offset`; `rlGetLocationUniform(name)`
   returns that (encoded), `rlSetUniform(loc,…)` writes into a per-shader HOST_VISIBLE UBO bound at
   draw time. (This uniform-buffer path is the main new machinery.)
3. **`sampler2D` → bindless.** Replace `uniform sampler2D texture0` with a read from the existing
   bindless array using an index uniform: `texture(textures[texIndex0], uv)`; `SetShaderValueTexture`
   sets the index.
4. **Boilerplate + compile.** Prepend `#version 460` + extensions, compile → SPIR-V → `VkShaderEXT`
   into a shader slot; persist binary via `vkGetShaderBinaryDataEXT` for warm starts (optional).

### Alternative for vertex-replacing shaders
Instead of BDA-converting the vertex stage, give custom shaders **traditional Vulkan vertex input**
(bind the mesh VBOs as real vertex buffers via `CmdSetVertexInputEXT`; `layout(location=0) in
vec3 vertexPosition` then works unmodified). Shader objects allow per-draw vertex-input state, so
BDA (default shaders) and traditional input (custom shaders) coexist. Still needs steps 2–4.

### Recommended order
1. Build the shaderc link + SPIR-V-reflection + per-shader UBO + `rlSetUniform*` write path.
2. Do **fragment-only** shaders first (VS stays the BDA default; only steps 2–3) — targets:
   `shaders_texture_waves`, `shaders_color_correction`, `shaders_simple_mask`.
3. Then vertex-replacing shaders via either route above.
4. Framebuffers (`rlLoadFramebuffer`) unblocks the render-texture post-processing shaders.

## Key bugs already found (don't re-hit these)

- **MVP order**: push it in `rlMatrixToFloat` order (m0,m1,m2,...,m15 = column-major), NOT a raw
  `memcpy` of the raylib `Matrix` struct (that is its transpose → translation dropped).
- **Color buffer offset**: batch layout is `pos | uv | normals | colors | indices`; colorAddr =
  base + posBytes + uvBytes + **nrmBytes**.
- **Host-write→shader-read barrier**: needed in `vkBeginFrame` (HOST→VERTEX_SHADER) or BDA reads of
  the persistent-mapped vertex buffer return zeros.
- **Swapchain must be created eagerly** (InitVulkanSurface from InitWindow), not lazily at first
  present, or frame 0 has no swapchain to render/capture.
- **1.4-core feature structs** must not be separately chained with V14Features (VUID-…-10360).
- Sync2 present hazards: acquire→transition dep uses `COLOR_ATTACHMENT_OUTPUT` srcStage; present
  semaphore signalled at `ALL_COMMANDS`.

## Process / conventions
- Match `rlgl.h` patterns closely (the flush loop mirrors `rlDrawRenderBatch`).
- Compound-literal Vulkan structs, positional sType/pNext, designated non-default fields.
- Commit each milestone with `[rlvk]`, author `Claude Opus 4.8 (1M context)`.
- Iterate one example at a time: build → capture → mini-diff → fix → repeat → next example.
