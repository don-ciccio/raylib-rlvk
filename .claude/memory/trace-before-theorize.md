# Settle validator-versus-code disagreements with a temporary env-gated trace, not hypotheses

The unfed-location-3 error was misattributed to plausible shaders by source reading; a
one-line RLVK_DEBUG_PIPE trace correlating pipeline builds with the error found the real
culprit (fullscreen quad with the default shader) in one run. The GPU-Assisted-Validation
false flag was likewise settled by the RLVK_DEBUG_UBO trace, not argument.
Apply: add a getenv-gated TRACELOG at the suspect site and correlate with the failure,
then remove or keep it gated.
