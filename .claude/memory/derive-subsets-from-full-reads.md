# Read the ENTIRE source file before deriving a subset config from it

When creating the image-equivalence regression-subset config, the allowance list was copied
from `image_comparison_rlvk.ini` after reading only its first 60 lines (`head -60`). Three
allow entries past line 60 (`shaders_shadowmap_rendering`, `shaders_fog_rendering`,
`core_vr_simulator`) were silently missed, so the subset run reported those scenes as FAIL.

Cost: a five-build bisect across the branch history (retarget, eviction, code-review,
pipeline-pivot commits) plus pipeline-cache experiments chasing a "regression" that was
actually a hole in the derived config. The bisect only paid off incidentally (it proved the
1-2 px ULP diffs are byte-stable across all those builds).

**Why:** a derived artifact (subset config, allowlist copy, script parameterization) is only
as complete as the read that produced it; a truncated read produces a silently wrong artifact
that later masquerades as a product regression.

**How to apply:** before copying entries out of any config/list, read the file to the end
(or grep for the full key class, e.g. `grep '^allow'`); when a derived subset then fails,
FIRST diff the derived file against its source for missing entries before bisecting code.
Related: [[empirical-bisection-first]] (still correct, but config-vs-source comes first).
