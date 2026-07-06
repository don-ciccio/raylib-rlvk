# When replacing a code path that had dedup logic, port the dedup and benchmark before declaring parity

The first pipeline-path benchmark ran 3% slower than the path it replaced because the new
bind function re-issued viewport and scissor on every draw - redundancy the old path's
signature cache had eliminated. Caught only because the A/B ran before committing.
Apply: inventory the old path's caching/skip logic explicitly and reproduce it, then A/B
end-to-end with the perf harness (see perf-bench-methodology.md).
