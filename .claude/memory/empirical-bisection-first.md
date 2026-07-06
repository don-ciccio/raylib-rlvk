# When a green suite regresses broadly, re-test a small sample on the current build before theorizing

Run 32 failed 117 frames and theorizing about the most recent commit produced only wrong
hypotheses; a three-example quicktest on the identical code proved it pixel-perfect in one
step, exposing the corruption as environmental (forced GPU-Assisted Validation).
Apply: rerun 2-3 failing examples directly first; only read diffs after the sample confirms
the code actually changed behavior.
