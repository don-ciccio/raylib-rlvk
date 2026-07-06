# Windows getenv scans the environment block; never call it in a per-draw or per-frame path

A getenv-gated debug TRACELOG in the uniform-push path cost ~2 us per draw (two calls),
dominating a 3.8 us total and making the stress bench 2x slower than GL. Resolve debug
flags once into statics (rlvkDebugFlag helper in rlvk.h) and reference the cached int.
The same mistake was then repeated in the temporary profiling scaffold itself.
