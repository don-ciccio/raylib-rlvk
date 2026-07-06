# Per-draw micro-measurements mislead; always A/B end-to-end with the perf harness before pivoting

The "~20x cheaper per draw" figure that motivated the VkPipeline pivot was the isolated
command-encode cost measured before the ApplyDrawState/binding dedup landed. The end-to-end
A/B (bench_drawcalls, 8000 DrawModel/frame) showed parity: 19.11 ms pipeline vs 19.13 ms
shader-object, because raylib's per-DrawModel CPU work dominates both. Only the instanced
bench, where encode actually matters, showed a real ~8-10% win.

**Why:** dedup had already banked most of the dynamic-state savings; a pivot justified by a
stale micro-number can land at parity. The pivot was still right (warm-start disk cache,
1-vs-25 commands, shader-object independence), but the claim had to be re-measured.

**How to apply:**
- Build both sides with `-DPERFORMANCE_CAPTURE` (rcore) + `rcore_performance_capture.c` as
  its own TU in the archive; link benches with `-ldxgi -lole32`.
- `RAYLIB_PERF_DIR` must be a **Windows-style path** (`C:/...`, the native exe fopen()s it)
  and must **already exist** (the module does not mkdir; it fails silently).
- Run with `VK_LOADER_LAYERS_DISABLE='~all~'` so vkconfig overrides don't skew either side.
- 3 runs per side minimum; compare medians (`frame_median_ms`), not fps.
- A/B via `git stash push src/rlvk.h` -> bench -> `git stash pop` -> bench.
