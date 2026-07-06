# Pixel equivalence and API validity are independent axes; test both after structural changes

After the pipeline cutover the 646-frame image suite was fully green, yet a four-example
validation spot-check (multiple render targets, stereo, bones, MSAA) surfaced two real bugs:
a missing extension dependency and unfed vertex-attribute locations.
Apply: after any structural rendering change, run the pixel suite AND a validation-enabled
pass over examples chosen to cover distinct feature paths.
