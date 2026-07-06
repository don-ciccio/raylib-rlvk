# When a path is mysteriously slow, add accumulating counters/stamps before hypothesizing

Three superlinear mysteries in the perf campaign all fell in ONE iteration once
instrumented, after multiple wrong theories each: section timers in the mesh draw found
95% of cost in the uniform push block (led to the getenv discovery); pool counters
found vboReuse=0 (the slot recycler evicted pooled buffers); warning counting found 14k
arena-overflow console prints per 10 s. QueryPerformanceCounter stamps + per-4096-draw
TRACELOG totals cost minutes to add and settle arguments instantly. Remove them after
(a leftover per-draw getenv gate on the trace itself cost measurable time). For
GPU-side splits, use vkCmdWriteTimestamp2 query pools (user-suggested; not yet needed -
every gap so far profiled CPU-side).
