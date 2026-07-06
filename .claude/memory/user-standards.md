# The user's bar: bit-exact against the GL baseline, zero validation findings, policy decisions are theirs

Standing standards evidenced across sessions: "close enough" is not accepted (root causes
pursued to rasterizer tie-breaks and 1-ULP shifts); tolerance/allowance policy changes are
the user's call and must stay visible in reports, never silent; experiments that measure
worse get reverted, not kept; performance claims must be re-verified end-to-end before
being repeated; the working environment is respected (no focus stealing, machine-specific
build flags recorded so runs work first time).
Apply: escalate policy, verify empirically, revert losers, and keep every concession visible.
