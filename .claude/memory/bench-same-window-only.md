# Never compare backend captures from different machine-state windows

The same rlvk build measured idle at 0.028 ms in one window and 0.047 ms an hour later
(verified with both the old binary and a fresh build - the machine state itself had drifted
~18%, likely GPU power/thermal state after hours of benchmarking). A comparison where rlgl
was captured in the fast window and rlvk in the slow one showed false regressions on every
scene. Absolute numbers drift; ratios within one back-to-back window are stable.
Apply: capture ALL backends in one uninterrupted session (the perf_rerun script does both);
when a scene regresses vs an OLD capture, first re-measure a known-stable scene (bench_idle)
to detect window drift before touching code.
