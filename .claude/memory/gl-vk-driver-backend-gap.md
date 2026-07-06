# The ~2% fragment-ALU gap vs rlgl is the NVIDIA driver's separate Vulkan compiler backend; every app-side theory was tested and disproven

Chain of experiments on the Mandelbulb raymarch shader (RTX 4090, driver 595.97), each
interleaved-block measured with GPU timer queries: (1) GL GLSL front-end vs GL SPIR-V
front-end (GL_ARB_gl_spirv): identical (0.9963) - SPIR-V input is not the problem;
(2) loose uniforms vs std140 UBO in GL: identical (0.9989) - relaxed-mode uniform blocks
are not the problem; (3) intermediate image usage flags: no effect (a broken-build data
point mid-experiment - the exe linked a lib whose blit source lacked TRANSFER_SRC and
free-ran at 26k fps rendering nothing; always confirm utilization/power during GPU runs);
(4) clocks/utilization identical under both APIs (2925 MHz, 100%). GL GPU span 16.48 ms,
Vulkan 16.78 ms, outputs bit-identical, present chain 0.06 ms. Conclusion: NVIDIA ships
different compiler backends in its GL and Vulkan stacks; the Vulkan one schedules such
shaders ~2% worse. Affects only fragment-ALU-saturated scenes (2 of 19 in the perf suite).

**How to apply:** app-side remedies are exhausted; recheck after driver updates. When a GPU
measurement looks impossible (122 W at "full load"), the workload probably is not running -
verify utilization and frame counts before trusting spans.
