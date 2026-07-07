# Re-verify validation suppressions after architecture pivots; force GPU-AV with VK_LAYER_SETTINGS_PATH

A suppression justified against removed machinery may hide real bugs in its replacement.
The 08612 pair was justified by a GPU-AV bug specific to VkShaderEXT shader objects; after
the cached-pipeline pivot it could no longer be justified, and retesting showed it indeed
no longer fires (deleted). 02721 still reproduced (kept, re-justified with retest date).
Retest method that does not depend on vkconfig GUI state: write a settings file
(khronos_validation.validate_gpu_based = GPU_BASED_GPU_ASSISTED, plus best_practices/sync)
and point VK_LAYER_SETTINGS_PATH at it with VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation.
**How to apply:** every suppression comment names the machinery it blames; when that
machinery changes, remove the entry, force GPU-AV, run the exercising examples, and either
delete or re-justify with the new date and method.
