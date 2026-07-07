# Cite the local Vulkan spec repos (the "vulkan" skill) for any Vulkan claim; training data goes stale

C:\Users\Ryan\.claude\skills\vulkan\references\ holds Vulkan-Docs (spec chapters +
appendices), Vulkan-Headers, Vulkan-Guide, MoltenVK and Vulkan-ValidationLayers. The user
directed that Vulkan conclusions reference the spec through this skill. It paid off
immediately: appendices/spirvenv.adoc settled the fast-math-default question (Vulkan is
already permissive absent execution modes) with a citation instead of a guess, and
vulkan_core.h confirmed flag/feature names exactly. There is a sibling "opengl" skill.
**How to apply:** before asserting what Vulkan does or does not allow, grep
references/Vulkan-Docs/chapters|appendices and the headers; cite file paths in
conclusions and code comments.
