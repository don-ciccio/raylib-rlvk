# Commit WIP frequently on topic branches with intent AND evidence in the message

A crashed session's work was reconstructed in minutes because it left small wip() commits
whose messages stated design intent and the motivating measurement. Its one gap: the
measurement's context (isolated encode cost, pre-dedup) was recorded nowhere, and the
number later proved misleading end-to-end.
Apply: record not just the decision but the conditions of the evidence behind it; a future
session cannot re-derive a benchmark's methodology from its conclusion.
