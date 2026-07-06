# NVIDIA Vulkan RAM floor: the driver's pipeline compiler costs ~23 MB; GL cannot be beaten on process RAM for trivial scenes

Control probes (scratch floor_*.c, RTX 4090, driver 595.97): minimal GL app = 71.6 MB RAM /
19.4 MB VRAM; minimal Vulkan clear-only loop = 71.2 / 21.9 (runtimes equal); adding ONE
trivial graphics pipeline = 94.3 MB RAM. Device features and API version are memory-free.
So any pipeline-using Vulkan process starts 16 MB above GL raylib's ENTIRE idle footprint
(78.4 MB). VRAM likewise: floor 21.9 vs GL total 23.0 leaves 1.1 MB headroom, while the
pixel-equivalence architecture requires a 7.4 MB intermediate+depth set.

**Why:** distinguishes addressable memory (application allocations, attributable via
RLVK_MEM_REPORT: ~15 MB local, ~9 MB host) from unavoidable runtime cost. Prevents future
sessions from burning time re-attacking a proven floor - and records HOW to prove such a
floor: minimal-app controls on both sides, feature-staged, one variable at a time.

**How to apply:** when a resource target looks unreachable, build the control before
concluding; when reporting, separate "our overhead above floor" from process totals.
