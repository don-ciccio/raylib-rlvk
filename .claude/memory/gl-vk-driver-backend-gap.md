# The ~2% fragment-ALU gap vs rlgl follows the API STACK, not the shader representation; every app-side and spec-level lever is exhausted

Three-way matrix (Mandelbulb raymarch, RTX 4090, driver 595.97, GPU timer queries,
interleaved blocks): GL+GLSL 16.489 ms, GL+SPIR-V via GL_ARB_gl_spirv 16.428 ms
(identical - input format irrelevant), Vulkan+SPIR-V ~16.78 ms. UBO-backed uniforms equal
loose uniforms (0.9989). Clocks and utilization identical under both APIs (2925 MHz, 100%).
Present chain 0.06 ms. Outputs bit-identical. Conclusion: NVIDIA ships separate compiler
backends in its GL and Vulkan stacks and the Vulkan one schedules such shaders ~2% worse.
Converting SPIR-V back to GLSL cannot help: Vulkan only accepts SPIR-V, and GL compiles
both representations equally fast anyway.

Spec audit (local Vulkan-Docs, appendices/spirvenv.adoc): absent explicit FP execution
modes, Vulkan already assumes AllowContract/AllowReassoc/AllowRecip/AllowTransform +
NSZ/NotInf/NotNaN - no unset fast-math flag exists. robustBufferAccess off, no
DISABLE_OPTIMIZATION flag, VK_NV_glsl_shader not exposed by modern drivers. spirv-opt
(with generate_debug_info so reflection survives) gains 0.15%.

**Measurement trap that nearly corrupted this:** one "experiment" data point came from a
stale binary linked against a broken lib (blit source lacked TRANSFER_SRC); the device
died and frames free-ran at 26k fps rendering nothing - it showed as 122 W / dropping
utilization at "full load". Verify utilization, power and frame counts before trusting
any GPU span. Affects 2 of 19 perf scenes; recheck after driver updates.
