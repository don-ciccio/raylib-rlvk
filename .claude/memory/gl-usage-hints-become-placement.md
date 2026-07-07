# GL usage hints are performance-neutral suggestions; in a Vulkan backend they become hard memory-placement decisions - audit them

rlvk places static buffers (dynamic=false) in DEVICE_LOCAL memory and dynamic ones in
host-cached mapped memory. Two consequences seen the same day: a 96k-vertex terrain drawn
from host memory cost more than the rest of its frame (heightmap 0.114 -> 0.030 ms once
device-local); and rmodels labelled its per-call instance-transform buffer "static", which
GL shrugged at (STREAM vs STATIC hint) but cost rlvk a per-frame staged upload with a
rendering-scope suspend (0.08 -> 0.45 ms) until the one-line mislabel was fixed.
**How to apply:** when a scene loses only under the Vulkan backend, check where its
buffers live and which dynamic flags created them; treat every rl*Load call's usage flag
as a placement contract, and remember updates to device-local buffers must record copies
OUTSIDE the rendering scope (suspend/resume, same as texture updates).
