# Return shared artifacts to the user's expected configuration as the final step

Suite runs and benchmarks rebuild examples/ and libraylib.a in deterministic or
perf-capture flavors, but the user runs those binaries interactively. Every verification
cycle must end by rebuilding the interactive Vulkan configuration (no deterministic flag),
and any binaries intentionally left in a special flavor must be named to the user.
Apply: track what a workflow mutates; restore it unprompted when the task completes.
