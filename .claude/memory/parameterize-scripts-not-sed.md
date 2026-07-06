# Never derive a numbered script by numeric find-replace; make the number a parameter

Chained "sed s/32/33/g" regeneration mutated an SDK path (1.4.313.1 became 1.4.333.1) and
linker flags (-luser32 became -luser33), which deleted all 214 example binaries in one run.
The fix was vk_suite.sh taking the run number as an argument.
Apply: the moment a script needs a second numbered copy, parameterize it instead.
