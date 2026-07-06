# rlvk beats rlgl on every speed benchmark; RAM/VRAM totals floor-limited by the Vulkan ICD

Final numbers (medians, RTX 4090, commit e537d5ee): idle 0.045 vs 0.048 ms, 8000 draws
0.92 vs 9.70 ms (10.5x), instanced 0.101 vs 0.136 ms, stress 6.49 vs 10.46 ms. The big
levers in order of measured impact: push-constant default shader (drawcalls 19->0.96 ms),
getenv purged from per-draw paths (mesh draw 3.8 us -> 0.05 us), HOST_CACHED memory
preference (stress halved), buffer-pool reuse fix (instanced upload 187 -> 58 us),
UBO dirty-stage tracking, frames-in-flight 2.

**Why it matters:** three of the six were not "Vulkan" work at all - they were CPU
hygiene (environment scans, write-combined memory, allocator eviction). Profile before
assuming the graphics API is the cost.

**Floor evidence:** RLVK_MEM_REPORT shows our device-local at 15.4 MB and host at 9 MB;
the NVIDIA Vulkan runtime adds ~11 MB VRAM / ~25 MB RAM per process over GL's floor,
so process totals cannot beat GL on trivial scenes (38 vs 23 MB VRAM idle). Report the
attribution, not just the totals.
