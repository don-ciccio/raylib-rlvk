/**********************************************************************************************
*
*   rlvk.h v0.1 — Vulkan 1.4 backend implementation of rlgl.h
*
*   USAGE:
*       This is a single-header library. Include it normally everywhere you need its
*       declarations, and define RLVK_IMPLEMENTATION in EXACTLY ONE translation unit
*       before including it to compile the implementation.
*
*           // In one .c file:
*           #define RLVK_IMPLEMENTATION
*           #include "rlvk.h"
*
*           // Elsewhere (e.g. platform glue):
*           #include "rlvk.h"
*
*       Including this header automatically:
*           - defines GRAPHICS_API_VULKAN_14 (so consumers can detect the active backend)
*           - defines GRAPHICS_API_OPENGL_33 (purely to fix rlgl.h's rlVertexBuffer struct
*             layout to use 32-bit indices; rlgl.h itself is unmodified)
*           - includes rlgl.h
*
*       NEVER define RLGL_IMPLEMENTATION in the same build as RLVK_IMPLEMENTATION — the GL
*       implementation in rlgl.h conflicts with this one. An #error guards this case.
*
*   DESIGN COMMITMENTS (do not relitigate without reading the discussion):
*       - Vulkan 1.4 minimum (dynamicRendering, synchronization2, dynamicRenderingLocalRead,
*         pushDescriptor, maintenance5/6 all core).
*       - Required device extensions: VK_EXT_shader_object, VK_EXT_host_image_copy.
*       - Required 1.2 features: bufferDeviceAddress, descriptorIndexing, runtimeDescriptorArray,
*         shaderSampledImageArrayNonUniformIndexing, descriptorBindingPartiallyBound,
*         descriptorBindingSampledImageUpdateAfterBind.
*       - NO VkPipeline anywhere. Shader objects (VkShaderEXT) bound via vkCmdBindShadersEXT.
*       - NO render pass / framebuffer objects. vkCmdBeginRendering only.
*       - Bindless texture array (one persistent VkDescriptorSet, set=0) sized at limit.
*       - Buffer data via BDA (push GPU pointers in push constants, dereference via
*         GL_EXT_buffer_reference in shaders). No descriptor sets for buffers.
*       - rlVertexBuffer's public pointers (vertices/texcoords/normals/colors/indices) point
*         into a persistently-mapped HOST_VISIBLE buffer with SHADER_DEVICE_ADDRESS_BIT usage.
*       - Vertex shaders pull attributes from BDA pointers (gl_VertexIndex). No vertex input
*         fixed function, no vkCmdSetVertexInputEXT for the default batch path.
*       - All sync via vkCmdPipelineBarrier2 / vkQueueSubmit2.
*       - Multiview for stereo (viewMask = 0b11). No per-eye recording loop.
*       - Negative-height viewport for GL-compatible Y-up clip space.
*
*   STYLE:
*       - Vulkan struct construction uses compound literals with positional sType (and pNext
*         when non-NULL). Designated initializers only for non-default fields.
*       - Anonymous enums with _COUNT for fixed lookup tables and array sizes.
*       - PFN_FUNCS X-macro to declare and load device entry points.
*       - Struct fields ordered descending by type alignment; bools at the bottom.
*       - C99-compatible.
*
*   API COMPLIANCE:
*       rlgl.h is included verbatim and not modified. Every RLAPI function is implemented.
*       rlGetVersion() returns RL_OPENGL_43. rlGetGlTextureFormats() preserves GL-enum
*       compatibility lookup. rlGetProcAddress() returns NULL.
*
*   PLATFORM INTEGRATION:
*       Instance/device created in rlglInit. Surface attached by platform layer through the
*       hook rlvkAttachSurface(VkSurfaceKHR), declared in the public section below. This is
*       NOT part of rlgl.h's public API — it lives only in this header.
*       Swapchain creation and frame submission are stubbed for the initial.
*
**********************************************************************************************/

#ifndef RLVK_H
#define RLVK_H

// Mark the Vulkan backend active. Other modules can detect this with #if defined.
#ifndef GRAPHICS_API_VULKAN_14
    #define GRAPHICS_API_VULKAN_14
#endif

// rlVertexBuffer struct layout in rlgl.h is conditional on GRAPHICS_API_OPENGL_*.
// We force the 32-bit-indices layout here so the struct comes out with `unsigned int *indices`.
// rlgl.h itself is NOT modified.
#ifndef GRAPHICS_API_OPENGL_33
    #define GRAPHICS_API_OPENGL_33
#endif

#if defined(RLGL_IMPLEMENTATION)
    #error "rlvk.h is the Vulkan backend implementation; do not also define RLGL_IMPLEMENTATION in this build"
#endif

// rlgl.h gates these default shader-name string macros behind #if defined(RLGL_IMPLEMENTATION).
// rcore.c / rmodels.c use them OUTSIDE that guard, so we pre-define them here. The matching
// #ifndef guards inside rlgl.h see they're already set and skip — values stay public.
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_POSITION
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_POSITION          "vertexPosition"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_TEXCOORD
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_TEXCOORD          "vertexTexCoord"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_NORMAL
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_NORMAL            "vertexNormal"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_COLOR
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_COLOR             "vertexColor"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_TANGENT
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_TANGENT           "vertexTangent"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_TEXCOORD2
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_TEXCOORD2         "vertexTexCoord2"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_BONEINDICES
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_BONEINDICES       "vertexBoneIndices"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_BONEWEIGHTS
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_BONEWEIGHTS       "vertexBoneWeights"
#endif
#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_INSTANCETRANSFORM
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_INSTANCETRANSFORM "instanceTransform"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_MVP
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_MVP              "mvp"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_VIEW
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_VIEW             "matView"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_PROJECTION
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_PROJECTION       "matProjection"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_MODEL
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_MODEL            "matModel"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_NORMAL
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_NORMAL           "matNormal"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_COLOR
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_COLOR            "colDiffuse"
#endif
#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_BONEMATRICES
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_BONEMATRICES     "boneMatrices"
#endif
#ifndef RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE0
    #define RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE0       "texture0"
#endif
#ifndef RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE1
    #define RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE1       "texture1"
#endif
#ifndef RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE2
    #define RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE2       "texture2"
#endif

#include "rlgl.h"
#include <vulkan/vulkan.h>

#if defined(__cplusplus)
extern "C" {
#endif

// Platform-layer hooks (intentionally NOT in rlgl.h):
//  - rlvkGetInstance: the platform needs the VkInstance to create a surface (glfwCreateWindowSurface).
//  - rlvkAttachSurface: the platform passes the created VkSurfaceKHR here; the swapchain is built.
//  - rlvkPresent: the platform calls this from SwapScreenBuffer to acquire/clear/submit/present a frame.
RLAPI VkInstance rlvkGetInstance(void);
RLAPI void rlvkAttachSurface(VkSurfaceKHR surface);
RLAPI void rlvkPresent(void);

#if defined(__cplusplus)
}
#endif

#endif // RLVK_H

//==================================================================================
//
//   RLVK IMPLEMENTATION
//
//==================================================================================
#if defined(RLVK_IMPLEMENTATION)

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdint.h>

#include "rlvk_shaders.h"       // Embedded SPIR-V for the default shader

//----------------------------------------------------------------------------------
// Convenience macros
//----------------------------------------------------------------------------------
#define VK_ALLOC        NULL
#define COUNT(arr)      ((uint32_t)(sizeof(arr)/sizeof((arr)[0])))

#define VK_CHECK(expr) do {                                              \
    VkResult _r = (expr);                                                \
    if (_r != VK_SUCCESS) TRACELOG(RL_LOG_ERROR, "VK: " #expr " => %d", (int)_r); \
} while (0)

#define CHECK(cond, msg) do {                                            \
    if (cond) TRACELOG(RL_LOG_ERROR, "VK: " msg);                        \
} while (0)

//----------------------------------------------------------------------------------
// Tunables
//----------------------------------------------------------------------------------
#ifndef VKRL_BINDLESS_MAX_TEXTURES
    #define VKRL_BINDLESS_MAX_TEXTURES   16384
#endif
#ifndef VKRL_MAX_TEXTURE_SLOTS
    #define VKRL_MAX_TEXTURE_SLOTS       VKRL_BINDLESS_MAX_TEXTURES
#endif
#ifndef VKRL_MAX_SHADER_SLOTS
    #define VKRL_MAX_SHADER_SLOTS        256
#endif
#ifndef VKRL_MAX_FRAMEBUFFER_SLOTS
    #define VKRL_MAX_FRAMEBUFFER_SLOTS   64
#endif
#ifndef VKRL_MAX_BUFFER_SLOTS
    #define VKRL_MAX_BUFFER_SLOTS        4096
#endif
#ifndef VKRL_MAX_SWAPCHAIN_IMAGES
    #define VKRL_MAX_SWAPCHAIN_IMAGES    8
#endif
// Per-frame flush arena capacity, as a multiple of one batch buffer (covers many flushes per frame)
#ifndef VKRL_ARENA_SLOTS
    #define VKRL_ARENA_SLOTS             8
#endif
#ifndef VKRL_MAX_VAO_SLOTS
    #define VKRL_MAX_VAO_SLOTS           2048
#endif
// GL texture units exposed as push-descriptor bindings in set 0 (binding N = texture unit N)
#ifndef VKRL_MAX_TEXTURE_UNITS
    #define VKRL_MAX_TEXTURE_UNITS       16
#endif

// Fixed uniform/attribute "locations" for the default (mesh) shader. DrawMesh reads these out of
// material.shader.locs[] (which rlvk fills from defaultShaderLocs) and passes them back to
// rlSetUniform*/rlSetVertexAttribute, where they are decoded. Non-zero, distinct values.
enum {
    VKRL_ALOC_POSITION = 0,
    VKRL_ALOC_TEXCOORD = 1,
    VKRL_ALOC_NORMAL   = 2,
    VKRL_ALOC_COLOR    = 3,
    VKRL_ULOC_MVP        = 100,
    VKRL_ULOC_COLDIFFUSE = 101,
    VKRL_ULOC_TEXTURE0   = 102,
};

#define VKRL_INVALID_SLOT 0u

//----------------------------------------------------------------------------------
// Anonymous enums (with _COUNT)
//----------------------------------------------------------------------------------
enum {
    VKRL_FRAME_INDEX_0,
    VKRL_FRAME_INDEX_1,
    VKRL_FRAME_INDEX_COUNT,
};

enum {
    VKRL_QUEUE_GRAPHICS,
    VKRL_QUEUE_TRANSFER,
    VKRL_QUEUE_COUNT,
};

enum {
    VKRL_DEV_EXT_SHADER_OBJECT,
    VKRL_DEV_EXT_HOST_IMAGE_COPY,
    VKRL_DEV_EXT_DEPTH_CLIP_CONTROL,
    VKRL_DEV_EXT_SWAPCHAIN,
    VKRL_DEV_EXT_COUNT,
};

enum {
    VKRL_BINDLESS_BINDING_TEXTURES,
    VKRL_BINDLESS_BINDING_COUNT,
};

//----------------------------------------------------------------------------------
// PFN function pointer table — declared and loaded via X-macro.
// Hot-path command-buffer entry points and EXT functions go through this; init-time
// API funcs (vkCreateInstance, vkCreateDevice, etc.) are called via the loader directly.
//----------------------------------------------------------------------------------
#define PFN_FUNCS                                       \
    /* shader_object */                                 \
    PFN_FUNC(CreateShadersEXT)                          \
    PFN_FUNC(DestroyShaderEXT)                          \
    PFN_FUNC(GetShaderBinaryDataEXT)                    \
    PFN_FUNC(CmdBindShadersEXT)                         \
    /* host_image_copy */                               \
    PFN_FUNC(CopyMemoryToImageEXT)                      \
    PFN_FUNC(CopyImageToMemoryEXT)                      \
    PFN_FUNC(TransitionImageLayoutEXT)                  \
    /* dynamic rendering / sync2 (1.3 core, loaded for hot path) */ \
    PFN_FUNC(CmdBeginRendering)                         \
    PFN_FUNC(CmdEndRendering)                           \
    PFN_FUNC(CmdPipelineBarrier2)                       \
    PFN_FUNC(QueueSubmit2)                              \
    /* dynamic_rendering_local_read (1.4 core, un-suffixed names) */ \
    PFN_FUNC(CmdSetRenderingAttachmentLocations)        \
    PFN_FUNC(CmdSetRenderingInputAttachmentIndices)     \
    /* extended dynamic state (1.3 core, used heavily) */\
    PFN_FUNC(CmdSetCullMode)                            \
    PFN_FUNC(CmdSetFrontFace)                           \
    PFN_FUNC(CmdSetDepthTestEnable)                     \
    PFN_FUNC(CmdSetDepthWriteEnable)                    \
    PFN_FUNC(CmdSetDepthCompareOp)                      \
    PFN_FUNC(CmdSetPrimitiveTopology)                   \
    PFN_FUNC(CmdSetPrimitiveRestartEnable)              \
    PFN_FUNC(CmdSetRasterizerDiscardEnable)             \
    PFN_FUNC(CmdSetStencilTestEnable)                   \
    PFN_FUNC(CmdSetDepthBiasEnable)                     \
    PFN_FUNC(CmdSetViewportWithCount)                   \
    PFN_FUNC(CmdSetScissorWithCount)                    \
    /* EDS3 (pulled in by shader_object) */             \
    PFN_FUNC(CmdSetPolygonModeEXT)                      \
    PFN_FUNC(CmdSetRasterizationSamplesEXT)             \
    PFN_FUNC(CmdSetSampleMaskEXT)                       \
    PFN_FUNC(CmdSetAlphaToCoverageEnableEXT)            \
    PFN_FUNC(CmdSetColorBlendEnableEXT)                 \
    PFN_FUNC(CmdSetColorBlendEquationEXT)               \
    PFN_FUNC(CmdSetColorWriteMaskEXT)                   \
    PFN_FUNC(CmdSetVertexInputEXT)                      \
    PFN_FUNC(CmdSetLineRasterizationModeEXT)            \
    PFN_FUNC(CmdSetLineStippleEnableEXT)                \
    PFN_FUNC(CmdSetLineWidth)                           \
    PFN_FUNC(CmdSetDepthClipNegativeOneToOneEXT)        \
    /* maintenance5 (1.4 core) */                       \
    PFN_FUNC(CmdBindIndexBuffer2)                       \
    /* push descriptors (1.4 core) */                   \
    PFN_FUNC(CmdPushDescriptorSet)                      \
    /* general hot path */                              \
    PFN_FUNC(BeginCommandBuffer)                        \
    PFN_FUNC(EndCommandBuffer)                          \
    PFN_FUNC(ResetCommandBuffer)                        \
    PFN_FUNC(CmdPushConstants)                          \
    PFN_FUNC(CmdBindDescriptorSets)                     \
    PFN_FUNC(CmdBindVertexBuffers)                      \
    PFN_FUNC(CmdDraw)                                   \
    PFN_FUNC(CmdDrawIndexed)                            \
    PFN_FUNC(CmdDispatch)                               \
    PFN_FUNC(CmdBlitImage)                              \
    PFN_FUNC(CmdCopyImageToBuffer)                      \
    PFN_FUNC(UpdateDescriptorSets)                      \
    PFN_FUNC(WaitSemaphores)                            \
    PFN_FUNC(SignalSemaphore)                           \
    PFN_FUNC(GetSemaphoreCounterValue)                  \
    /* swapchain (loaded once surface is attached) */   \
    PFN_FUNC(AcquireNextImageKHR)                       \
    PFN_FUNC(QueuePresentKHR)                           \

// Function pointers live inside a struct so their names don't collide with the actual
// Vulkan API symbols declared in vulkan.h. Call as `vk.CmdBindShadersEXT(...)`.
static struct {
#define PFN_FUNC(_func) PFN_vk##_func _func;
    PFN_FUNCS
#undef PFN_FUNC
} vk;

//----------------------------------------------------------------------------------
// Internal slot types
//----------------------------------------------------------------------------------

// One persistently-mapped buffer per frame-in-flight that backs ALL rlVertexBuffers in a
// render batch for that frame. Public rlVertexBuffer.{vertices,texcoords,normals,colors,
// indices} pointers point into mapped slices. User's rlVertex3f writes land directly in
// GPU-visible memory; no transcode at flush.
typedef struct VkRlBatchBackingBuffer {
    VkBuffer            buffer;
    VkDeviceMemory      memory;
    void               *mapped;
    VkDeviceAddress     baseAddr;
    uint32_t            sizeBytes;
} VkRlBatchBackingBuffer;

typedef struct VkRlTextureSlot {
    VkImage             image;
    VkImageView         view;
    VkSampler           sampler;
    VkDeviceMemory      memory;
    VkFormat            format;
    int                 width, height;
    int                 mipCount;
    int                 rlFormat;
    VkImageLayout       currentLayout;
    uint32_t            bindlessIndex;
    bool                inUse;
} VkRlTextureSlot;

typedef struct VkRlShaderSlot {
    VkShaderEXT         vert;
    VkShaderEXT         frag;
    VkShaderEXT         comp;
    int                 locs[RL_MAX_SHADER_LOCATIONS];
    VkPushConstantRange pcRange;
    bool                inUse;
} VkRlShaderSlot;

typedef struct VkRlFramebufferSlot {
    uint32_t            width, height;
    uint32_t            colorCount;
    uint32_t            colorTextures[8];
    uint32_t            depthTexture;
    uint32_t            stencilTexture;
    bool                hasDepth, hasStencil;
    bool                inUse;
} VkRlFramebufferSlot;

typedef struct VkRlBufferSlot {
    VkBuffer            buffer;
    VkDeviceMemory      memory;
    void               *mapped;
    VkDeviceAddress     addr;
    uint32_t            sizeBytes;
    int                 usageHint;
    bool                isIndex;
    bool                inUse;
} VkRlBufferSlot;

// Push-constant block, byte-for-byte matching the default shader's push_constant layout:
// mat4 (64) + three GL_EXT_buffer_reference addresses (24) + texIndex (4) + pad (4) = 96 bytes.
// One push-constant block serves both the batch and DrawMesh (same default shader, like rlgl).
// Layout must match src/shaders/rlvk_default.vert/.frag.
typedef struct VkRlPushConstants {
    float               mvp[16];        // 0
    float               colDiffuse[4];  // 64
} VkRlPushConstants;                    // 80

// A "VAO": records buffer slot + byte offset per vertex attribute plus the index buffer slot.
// Built by rlLoadVertexArray + rlLoadVertexBuffer + rlSetVertexAttribute at model-load time;
// consumed by vkDrawMesh as real vertex-buffer bindings (vkCmdSetVertexInputEXT).
typedef struct VkRlVertexArray {
    uint32_t            posSlot,   posOffset;
    uint32_t            uvSlot,    uvOffset;
    uint32_t            colorSlot, colorOffset;
    uint32_t            indexSlot;      // bufferSlots[] id holding the index buffer (0 = none)
    bool                inUse;
} VkRlVertexArray;

//----------------------------------------------------------------------------------
// rlglData equivalent — internal global state
//----------------------------------------------------------------------------------
typedef struct rlvkData {
    // 8B-aligned tier — slot tables holding 8B handles, descending by total size
    VkRlTextureSlot         textureSlots[VKRL_MAX_TEXTURE_SLOTS];
    VkRlBufferSlot          bufferSlots [VKRL_MAX_BUFFER_SLOTS];
    VkRlShaderSlot          shaderSlots [VKRL_MAX_SHADER_SLOTS];
    VkRlVertexArray         vertexArrays[VKRL_MAX_VAO_SLOTS];

    // 8B-aligned nested struct (contains pointers + matrix arrays)
    struct {
        // Pointers (8B)
        Matrix         *currentMatrix;
        int            *currentShaderLocs;

        // 4B-aligned, large Matrix arrays
        Matrix          stack[RL_MAX_MATRIX_STACK_SIZE];
        Matrix          projectionStereo[2];
        Matrix          viewOffsetStereo[2];
        Matrix          modelview;
        Matrix          projection;
        Matrix          transform;
        Matrix          meshMVP;                    // captured from rlSetUniformMatrix(MVP) by DrawMesh

        // 4B scalars and 4B-aligned arrays
        uint32_t        activeTextureSlots[RL_DEFAULT_BATCH_MAX_TEXTURE_UNITS];
        int             scissorX, scissorY, scissorW, scissorH;
        int             viewportX, viewportY, viewportW, viewportH;
        int             framebufferWidth, framebufferHeight;
        int             blendSrcRGB, blendDstRGB, blendSrcA, blendDstA, blendEqRGB, blendEqA;
        int             blendSrc, blendDst, blendEq;
        int             blendMode;
        int             cullMode;
        int             stackCounter;
        int             vertexCounter;
        int             currentMatrixMode;
        uint32_t        currentTextureSlot;
        uint32_t        currentShaderSlot;
        uint32_t        currentFramebufferSlot;     // 0 = swapchain
        uint32_t        currentVAO;                 // mesh path: bound vertex array (0 = none)
        uint32_t        currentVBO;                 // last bound vertex buffer (for rlSetVertexAttribute)
        float           meshColDiffuse[4];          // captured from rlSetUniform(COLOR_DIFFUSE) by DrawMesh
        float           texcoordx, texcoordy;
        float           normalx, normaly, normalz;
        float           pointSize;
        float           lineWidth;

        // 1B (chars and bools)
        unsigned char   colorr, colorg, colorb, colora;
        unsigned char   clearR, clearG, clearB, clearA;
        bool            colorMask[4];
        bool            transformRequired;
        bool            stereoRender;
        bool            depthTest, depthWrite;
        bool            cullEnabled;
        bool            scissorEnabled;
        bool            colorBlendEnabled;
        bool            customBlendModified;
        bool            wireMode;
        bool            pointMode;
        bool            smoothLines;
    } State;

    bool                    frameActive;        // a swapchain image is acquired and the render scope is open
    bool                    frameConsumed;      // rlReadScreenPixels already ended+presented this frame

    // 8B-aligned smaller arrays
    VkRlBatchBackingBuffer  batchBacking[VKRL_FRAME_INDEX_COUNT];
    VkRlBatchBackingBuffer  arena       [VKRL_FRAME_INDEX_COUNT];   // per-frame bump arena for flush data
    VkDeviceSize            arenaOffset [VKRL_FRAME_INDEX_COUNT];   // reset each frame in vkBeginFrame
    VkCommandPool           cmdPools    [VKRL_FRAME_INDEX_COUNT];
    VkCommandBuffer         cmdBufs     [VKRL_FRAME_INDEX_COUNT];

    // 8B-aligned struct (contains pointers internally)
    rlRenderBatch           defaultBatch;

    // 8B handles
    VkInstance              instance;
    VkPhysicalDevice        physicalDevice;
    VkDevice                device;
    VkQueue                 graphicsQueue;
    VkQueue                 transferQueue;
    VkSurfaceKHR            surface;
    VkDescriptorSetLayout   bindlessLayout;
    VkDescriptorPool        bindlessPool;
    VkDescriptorSet         bindlessSet;
    VkPipelineLayout        pipelineLayout;     // for push constants + descriptor binding with shader objects
    VkSemaphore             timelineSemaphore;

    // Swapchain + per-frame present synchronization
    VkSwapchainKHR          swapchain;
    VkImage                 swapchainImages   [VKRL_MAX_SWAPCHAIN_IMAGES];
    VkImageView             swapchainViews    [VKRL_MAX_SWAPCHAIN_IMAGES];
    VkSemaphore             renderSemaphores  [VKRL_MAX_SWAPCHAIN_IMAGES]; // signaled by submit, waited by present (per image)
    VkSemaphore             acquireSemaphores [VKRL_FRAME_INDEX_COUNT];    // signaled by acquire (per frame-in-flight)
    VkFence                 frameFences       [VKRL_FRAME_INDEX_COUNT];    // CPU wait before reusing a frame's resources
    VkImage                 depthImage [VKRL_FRAME_INDEX_COUNT];   // one depth buffer per frame-in-flight
    VkImageView             depthView  [VKRL_FRAME_INDEX_COUNT];
    VkDeviceMemory          depthMemory[VKRL_FRAME_INDEX_COUNT];
    VkExtent2D              swapchainExtent;
    VkFormat                swapchainFormat;
    VkFormat                depthFormat;
    uint32_t                swapchainImageCount;
    uint32_t                currentImageIndex;

    // 8B pointers
    rlRenderBatch          *currentBatch;
    int                    *defaultShaderLocs;

    // 8B scalar
    uint64_t                frameCounter;

    // 4B-aligned tier — fbSlots (4B inner alignment)
    VkRlFramebufferSlot     fbSlots[VKRL_MAX_FRAMEBUFFER_SLOTS];

    // 4B-aligned nested struct
    struct {
        float       maxAnisotropy;
        uint32_t    maxBindlessTextures;
        bool        shaderObject;
        bool        hostImageCopy;
        bool        dynamicRenderingLocalRead;
    } Caps;

    // 4B scalars
    uint32_t                graphicsFamily;
    uint32_t                transferFamily;
    uint32_t                bindlessNextSlot;
    uint32_t                frameIndex;
    uint32_t                defaultTextureSlot;
    uint32_t                defaultShaderSlot;
    uint32_t                dummyAttribSlot;    // divisor-0 broadcast buffer: [0]=vec2(0,0) uv, [8]=white color
} rlvkData;

static rlvkData     VKRL = { 0 };
static bool         isGpuReady = false;
static double       rlCullDistanceNear = RL_CULL_DISTANCE_NEAR;
static double       rlCullDistanceFar  = RL_CULL_DISTANCE_FAR;

//----------------------------------------------------------------------------------
// Forward declarations — internal helpers
//----------------------------------------------------------------------------------
static Matrix       matrixIdentity (void);
static Matrix       matrixMultiply (Matrix left, Matrix right);
static Matrix       matrixTranspose(Matrix mat);
static Matrix       matrixInvert   (Matrix mat);

static int          vkPixelDataSize     (int width, int height, int format);
static VkFormat     vkFormatFromRlFormat(int rlFormat);

static bool         vkInitInstance      (void);
static bool         vkPickPhysicalDevice(void);
static bool         vkInitLogicalDevice (void);
static bool         vkInitDefaultShader (void);
static void         vkBeginFrame        (void);
static void         vkApplyDrawState    (VkCommandBuffer cb);
static void         vkPushTexture       (VkCommandBuffer cb, uint32_t binding, uint32_t textureSlot);
static uint32_t     vkCreateVBO         (const void *data, int size, bool isIndex);
static void         vkLoadEntrypoints   (void);
static bool         vkInitBindless      (void);
static bool         vkInitFrameRing     (void);
static bool         vkCreateBatchBacking (int bufferElements, VkRlBatchBackingBuffer *out);
static void         vkDestroyBatchBacking(VkRlBatchBackingBuffer *b);
static uint32_t     vkAllocTextureSlot     (void);
static uint32_t     vkAllocShaderSlot      (void);
static uint32_t     vkAllocFramebufferSlot (void);
static uint32_t     vkAllocBufferSlot      (void);
static uint32_t     vkFindMemoryType       (uint32_t typeBits, VkMemoryPropertyFlags wanted);

// rlvkAttachSurface is declared in the public section above (rlvk.h, not rlgl.h).

//==================================================================================
// Module Functions Definition - Matrix operations
//==================================================================================

void rlMatrixMode(int mode)
{
    switch (mode)
    {
        case RL_PROJECTION: VKRL.State.currentMatrix = &VKRL.State.projection; break;
        case RL_MODELVIEW:  VKRL.State.currentMatrix = &VKRL.State.modelview;  break;
        // RL_TEXTURE intentionally unimplemented under shader-object pipeline.
        default: break;
    }
    VKRL.State.currentMatrixMode = mode;
}

void rlPushMatrix(void)
{
    if (VKRL.State.stackCounter >= RL_MAX_MATRIX_STACK_SIZE)
    {
        TRACELOG(RL_LOG_ERROR, "VKRL: Matrix stack overflow (RL_MAX_MATRIX_STACK_SIZE)");
        return;
    }

    // Only the MODELVIEW stack redirects to the software 'transform' matrix; PROJECTION pushes
    // must keep operating on the projection matrix (so BeginMode3D's rlFrustum lands there).
    if (VKRL.State.currentMatrixMode == RL_MODELVIEW)
    {
        VKRL.State.transformRequired = true;
        VKRL.State.currentMatrix = &VKRL.State.transform;
    }

    VKRL.State.stack[VKRL.State.stackCounter] = *VKRL.State.currentMatrix;
    VKRL.State.stackCounter++;
}

void rlPopMatrix(void)
{
    if (VKRL.State.stackCounter > 0)
    {
        Matrix mat = VKRL.State.stack[VKRL.State.stackCounter - 1];
        *VKRL.State.currentMatrix = mat;
        VKRL.State.stackCounter--;
    }

    if ((VKRL.State.stackCounter == 0) && (VKRL.State.currentMatrixMode == RL_MODELVIEW))
    {
        VKRL.State.currentMatrix = &VKRL.State.modelview;
        VKRL.State.transformRequired = false;
    }
}

void rlLoadIdentity(void)
{
    *VKRL.State.currentMatrix = matrixIdentity();
}

void rlTranslatef(float x, float y, float z)
{
    Matrix t = { 1,0,0,x,  0,1,0,y,  0,0,1,z,  0,0,0,1 };
    *VKRL.State.currentMatrix = matrixMultiply(t, *VKRL.State.currentMatrix);
}

void rlRotatef(float angleDeg, float x, float y, float z)
{
    float a = angleDeg*DEG2RAD;
    float c = cosf(a), s = sinf(a);
    float len = sqrtf(x*x + y*y + z*z);
    if (len > 1e-6f) { float il = 1.0f/len; x*=il; y*=il; z*=il; }
    float t = 1.0f - c;
    Matrix r = {
        c + x*x*t,    x*y*t - z*s,  x*z*t + y*s,  0,
        y*x*t + z*s,  c + y*y*t,    y*z*t - x*s,  0,
        z*x*t - y*s,  z*y*t + x*s,  c + z*z*t,    0,
        0, 0, 0, 1
    };
    *VKRL.State.currentMatrix = matrixMultiply(r, *VKRL.State.currentMatrix);
}

void rlScalef(float x, float y, float z)
{
    Matrix s = { x,0,0,0,  0,y,0,0,  0,0,z,0,  0,0,0,1 };
    *VKRL.State.currentMatrix = matrixMultiply(s, *VKRL.State.currentMatrix);
}

void rlMultMatrixf(const float *matf)
{
    Matrix m = {
        matf[0], matf[4], matf[ 8], matf[12],
        matf[1], matf[5], matf[ 9], matf[13],
        matf[2], matf[6], matf[10], matf[14],
        matf[3], matf[7], matf[11], matf[15]
    };
    *VKRL.State.currentMatrix = matrixMultiply(m, *VKRL.State.currentMatrix);
}

void rlFrustum(double left, double right, double bottom, double top, double znear, double zfar)
{
    float rl = (float)(right - left), tb = (float)(top - bottom), fn = (float)(zfar - znear);
    Matrix m = {
        (float)(2*znear)/rl, 0, (float)(right + left)/rl, 0,
        0, (float)(2*znear)/tb, (float)(top + bottom)/tb, 0,
        0, 0, -(float)(zfar + znear)/fn, -(float)(2*zfar*znear)/fn,
        0, 0, -1, 0
    };
    *VKRL.State.currentMatrix = matrixMultiply(m, *VKRL.State.currentMatrix);
}

void rlOrtho(double left, double right, double bottom, double top, double znear, double zfar)
{
    float rl = (float)(right - left), tb = (float)(top - bottom), fn = (float)(zfar - znear);
    Matrix m = {
        2.0f/rl, 0, 0, -(float)(right + left)/rl,
        0, 2.0f/tb, 0, -(float)(top + bottom)/tb,
        0, 0, -2.0f/fn, -(float)(zfar + znear)/fn,
        0, 0, 0, 1
    };
    *VKRL.State.currentMatrix = matrixMultiply(m, *VKRL.State.currentMatrix);
}

void rlViewport(int x, int y, int width, int height)
{
    VKRL.State.viewportX = x; VKRL.State.viewportY = y;
    VKRL.State.viewportW = width; VKRL.State.viewportH = height;
    // vkCmdSetViewportWithCount happens at draw flush; Y is flipped via negative-height
    // viewport so GL-style up-Y conventions hold.
}

void rlSetClipPlanes(double n, double f) { rlCullDistanceNear = n; rlCullDistanceFar = f; }
double rlGetCullDistanceNear(void)        { return rlCullDistanceNear; }
double rlGetCullDistanceFar(void)         { return rlCullDistanceFar; }

//==================================================================================
// Module Functions Definition - Vertex level operations
//==================================================================================

void rlBegin(int mode)
{
    rlRenderBatch *batch = VKRL.currentBatch;
    if (!batch) return;
    rlDrawCall *cur = &batch->draws[batch->drawCounter - 1];

    if (cur->mode != mode)
    {
        if (cur->vertexCount > 0)
        {
            if (cur->mode == RL_LINES)
                cur->vertexAlignment = (cur->vertexCount < 4) ? cur->vertexCount : (cur->vertexCount % 4);
            else if (cur->mode == RL_TRIANGLES)
                cur->vertexAlignment = (cur->vertexCount < 4) ? 1 : (4 - (cur->vertexCount % 4));
            else
                cur->vertexAlignment = 0;

            if (!rlCheckRenderBatchLimit(cur->vertexAlignment))
            {
                VKRL.State.vertexCounter += cur->vertexAlignment;
                batch->drawCounter++;
            }
        }
        if (batch->drawCounter >= RL_DEFAULT_BATCH_DRAWCALLS) rlDrawRenderBatch(batch);

        cur = &batch->draws[batch->drawCounter - 1];
        cur->mode = mode;
        cur->textureId = VKRL.State.currentTextureSlot;
        VKRL.State.currentTextureSlot = VKRL.defaultTextureSlot;
    }
}

void rlEnd(void)
{
    if (VKRL.currentBatch) VKRL.currentBatch->currentDepth += (1.0f/20000.0f);
}

// Hot path: writes go directly into the persistently-mapped GPU buffer behind rlVertexBuffer.
// The vertex shader will pull these via BDA pointers at draw time — no intermediate copy.
void rlVertex3f(float x, float y, float z)
{
    rlRenderBatch *batch = VKRL.currentBatch;
    if (!batch) return;
    rlVertexBuffer *vb = &batch->vertexBuffer[batch->currentBuffer];
    rlDrawCall *cur = &batch->draws[batch->drawCounter - 1];

    float tx = x, ty = y, tz = z;
    if (VKRL.State.transformRequired)
    {
        // OPTIMIZATION TODO: lift to vertex shader once per-vertex draw-range index lands.
        tx = VKRL.State.transform.m0*x + VKRL.State.transform.m4*y + VKRL.State.transform.m8 *z + VKRL.State.transform.m12;
        ty = VKRL.State.transform.m1*x + VKRL.State.transform.m5*y + VKRL.State.transform.m9 *z + VKRL.State.transform.m13;
        tz = VKRL.State.transform.m2*x + VKRL.State.transform.m6*y + VKRL.State.transform.m10*z + VKRL.State.transform.m14;
    }

    if (VKRL.State.vertexCounter > (vb->elementCount*4 - 4))
    {
        if      (cur->mode == RL_LINES     && cur->vertexCount % 2 == 0) rlCheckRenderBatchLimit(2 + 1);
        else if (cur->mode == RL_TRIANGLES && cur->vertexCount % 3 == 0) rlCheckRenderBatchLimit(3 + 1);
        else if (cur->mode == RL_QUADS     && cur->vertexCount % 4 == 0) rlCheckRenderBatchLimit(4 + 1);
    }

    int i = VKRL.State.vertexCounter;
    vb->vertices [3*i + 0] = tx;
    vb->vertices [3*i + 1] = ty;
    vb->vertices [3*i + 2] = tz;
    vb->texcoords[2*i + 0] = VKRL.State.texcoordx;
    vb->texcoords[2*i + 1] = VKRL.State.texcoordy;
    vb->normals  [3*i + 0] = VKRL.State.normalx;
    vb->normals  [3*i + 1] = VKRL.State.normaly;
    vb->normals  [3*i + 2] = VKRL.State.normalz;
    vb->colors   [4*i + 0] = VKRL.State.colorr;
    vb->colors   [4*i + 1] = VKRL.State.colorg;
    vb->colors   [4*i + 2] = VKRL.State.colorb;
    vb->colors   [4*i + 3] = VKRL.State.colora;

    VKRL.State.vertexCounter++;
    cur->vertexCount++;
}

void rlVertex2f(float x, float y) { rlVertex3f(x, y, VKRL.currentBatch ? VKRL.currentBatch->currentDepth : 0.0f); }
void rlVertex2i(int x, int y)     { rlVertex3f((float)x, (float)y, VKRL.currentBatch ? VKRL.currentBatch->currentDepth : 0.0f); }

void rlTexCoord2f(float x, float y) { VKRL.State.texcoordx = x; VKRL.State.texcoordy = y; }
void rlNormal3f(float x, float y, float z)
{
    if (VKRL.State.transformRequired)
    {
        VKRL.State.normalx = VKRL.State.transform.m0*x + VKRL.State.transform.m4*y + VKRL.State.transform.m8 *z;
        VKRL.State.normaly = VKRL.State.transform.m1*x + VKRL.State.transform.m5*y + VKRL.State.transform.m9 *z;
        VKRL.State.normalz = VKRL.State.transform.m2*x + VKRL.State.transform.m6*y + VKRL.State.transform.m10*z;
    }
    else { VKRL.State.normalx = x; VKRL.State.normaly = y; VKRL.State.normalz = z; }
}
void rlColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{ VKRL.State.colorr = r; VKRL.State.colorg = g; VKRL.State.colorb = b; VKRL.State.colora = a; }
void rlColor3f(float x, float y, float z)            { rlColor4ub((unsigned char)(x*255), (unsigned char)(y*255), (unsigned char)(z*255), 255); }
void rlColor4f(float r, float g, float b, float a)   { rlColor4ub((unsigned char)(r*255), (unsigned char)(g*255), (unsigned char)(b*255), (unsigned char)(a*255)); }

//==================================================================================
// Module Functions Definition - GL-style state setters
//==================================================================================

bool rlEnableVertexArray(unsigned int v)
{
    if (v == 0 || v >= VKRL_MAX_VAO_SLOTS || !VKRL.vertexArrays[v].inUse) return false;
    VKRL.State.currentVAO = v;   // true => DrawMesh reuses the VAO's recorded attributes
    return true;
}
void rlDisableVertexArray(void)                  { VKRL.State.currentVAO = 0; }
void rlEnableVertexBuffer(unsigned int id)       { VKRL.State.currentVBO = id; }
void rlDisableVertexBuffer(void)                 {}
void rlEnableVertexBufferElement(unsigned int id)
{
    if (VKRL.State.currentVAO && VKRL.State.currentVAO < VKRL_MAX_VAO_SLOTS && id < VKRL_MAX_BUFFER_SLOTS)
        VKRL.vertexArrays[VKRL.State.currentVAO].indexSlot = id;
}
void rlDisableVertexBufferElement(void)          {}
void rlEnableVertexAttribute(unsigned int idx)   { (void)idx; }
void rlDisableVertexAttribute(unsigned int idx)  { (void)idx; }
void rlEnableStatePointer(int t, void *b)        { (void)t; (void)b; }
void rlDisableStatePointer(int t)                { (void)t; }

void rlActiveTextureSlot(int slot)               { (void)slot; }

void rlEnableTexture(unsigned int id)            { VKRL.State.currentTextureSlot = (id == 0) ? VKRL.defaultTextureSlot : id; }
void rlDisableTexture(void)                      { VKRL.State.currentTextureSlot = VKRL.defaultTextureSlot; }
void rlEnableTextureCubemap(unsigned int id)     { VKRL.State.currentTextureSlot = (id == 0) ? VKRL.defaultTextureSlot : id; }
void rlDisableTextureCubemap(void)               { VKRL.State.currentTextureSlot = VKRL.defaultTextureSlot; }

void rlTextureParameters(unsigned int id, int param, int value)
{
    // TODO(vk): rebuild VkSampler for slot keyed on (param, value); refresh bindless descriptor.
    (void)id; (void)param; (void)value;
}
void rlCubemapParameters(unsigned int id, int param, int value) { rlTextureParameters(id, param, value); }

void rlEnableShader(unsigned int id)
{
    VKRL.State.currentShaderSlot = (id == 0) ? VKRL.defaultShaderSlot : id;
    if (id != 0 && id < VKRL_MAX_SHADER_SLOTS) VKRL.State.currentShaderLocs = VKRL.shaderSlots[id].locs;
}
void rlDisableShader(void) { VKRL.State.currentShaderSlot = VKRL.defaultShaderSlot; VKRL.State.currentShaderLocs = VKRL.defaultShaderLocs; }

void rlEnableFramebuffer(unsigned int id)        { VKRL.State.currentFramebufferSlot = id; }
void rlDisableFramebuffer(void)                  { VKRL.State.currentFramebufferSlot = 0; }
unsigned int rlGetActiveFramebuffer(void)        { return VKRL.State.currentFramebufferSlot; }
void rlActiveDrawBuffers(int count)              { (void)count; }
void rlBlitFramebuffer(int sx,int sy,int sw,int sh,int dx,int dy,int dw,int dh,int mask) { (void)sx;(void)sy;(void)sw;(void)sh;(void)dx;(void)dy;(void)dw;(void)dh;(void)mask; }
void rlBindFramebuffer(unsigned int target, unsigned int fb) { (void)target; rlEnableFramebuffer(fb); }

void rlEnableColorBlend(void)         { VKRL.State.colorBlendEnabled = true; }
void rlDisableColorBlend(void)        { VKRL.State.colorBlendEnabled = false; }
void rlEnableDepthTest(void)          { VKRL.State.depthTest = true; }
void rlDisableDepthTest(void)         { VKRL.State.depthTest = false; }
void rlEnableDepthMask(void)          { VKRL.State.depthWrite = true; }
void rlDisableDepthMask(void)         { VKRL.State.depthWrite = false; }
void rlEnableBackfaceCulling(void)    { VKRL.State.cullEnabled = true; }
void rlDisableBackfaceCulling(void)   { VKRL.State.cullEnabled = false; }
void rlColorMask(bool r, bool g, bool b, bool a) { VKRL.State.colorMask[0]=r; VKRL.State.colorMask[1]=g; VKRL.State.colorMask[2]=b; VKRL.State.colorMask[3]=a; }
void rlSetCullFace(int mode)          { VKRL.State.cullMode = mode; }
void rlEnableScissorTest(void)        { VKRL.State.scissorEnabled = true; }
void rlDisableScissorTest(void)       { VKRL.State.scissorEnabled = false; }
void rlScissor(int x, int y, int w, int h) { VKRL.State.scissorX=x; VKRL.State.scissorY=y; VKRL.State.scissorW=w; VKRL.State.scissorH=h; }
void rlEnablePointMode(void)          { VKRL.State.pointMode = true; }
void rlDisablePointMode(void)         { VKRL.State.pointMode = false; }
void rlSetPointSize(float s)          { VKRL.State.pointSize = s; }
float rlGetPointSize(void)            { return VKRL.State.pointSize; }
void rlEnableWireMode(void)           { VKRL.State.wireMode = true; }
void rlDisableWireMode(void)          { VKRL.State.wireMode = false; }
void rlSetLineWidth(float w)          { VKRL.State.lineWidth = w; }
float rlGetLineWidth(void)            { return VKRL.State.lineWidth; }
void rlEnableSmoothLines(void)        { VKRL.State.smoothLines = true; }
void rlDisableSmoothLines(void)       { VKRL.State.smoothLines = false; }
void rlEnableStereoRender(void)       { VKRL.State.stereoRender = true; }
void rlDisableStereoRender(void)      { VKRL.State.stereoRender = false; }
bool rlIsStereoRenderEnabled(void)    { return VKRL.State.stereoRender; }

void rlClearColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{ VKRL.State.clearR=r; VKRL.State.clearG=g; VKRL.State.clearB=b; VKRL.State.clearA=a; }

void rlClearScreenBuffers(void)
{
    // TODO(vk): set per-attachment "needs clear" flag for next BeginRendering loadOp.
}

void rlCheckErrors(void)
{
    // TODO(vk): drain VK_DEBUG_UTILS messenger callbacks.
}

void rlSetBlendMode(int mode)         { VKRL.State.blendMode = mode; }
void rlSetBlendFactors(int srcF, int dstF, int eq)
{
    VKRL.State.blendSrc = srcF; VKRL.State.blendDst = dstF; VKRL.State.blendEq = eq;
    VKRL.State.customBlendModified = true;
}
void rlSetBlendFactorsSeparate(int srcRGB, int dstRGB, int srcA, int dstA, int eqRGB, int eqA)
{
    VKRL.State.blendSrcRGB = srcRGB; VKRL.State.blendDstRGB = dstRGB;
    VKRL.State.blendSrcA   = srcA;   VKRL.State.blendDstA   = dstA;
    VKRL.State.blendEqRGB  = eqRGB;  VKRL.State.blendEqA    = eqA;
    VKRL.State.customBlendModified = true;
}

//==================================================================================
// Module Functions Definition - Init / version
//==================================================================================

void rlglInit(int width, int height)
{
    VKRL.State.framebufferWidth  = width;
    VKRL.State.framebufferHeight = height;
    VKRL.State.viewportW = width;
    VKRL.State.viewportH = height;

    // Defaults match GL backend
    VKRL.State.depthTest         = false;
    VKRL.State.depthWrite        = true;
    VKRL.State.cullEnabled       = false;
    VKRL.State.cullMode          = RL_CULL_FACE_BACK;
    VKRL.State.colorBlendEnabled = true;
    VKRL.State.colorMask[0] = VKRL.State.colorMask[1] = VKRL.State.colorMask[2] = VKRL.State.colorMask[3] = true;
    VKRL.State.blendMode         = RL_BLEND_ALPHA;
    VKRL.State.pointSize         = 1.0f;
    VKRL.State.lineWidth         = 1.0f;
    VKRL.State.modelview         = matrixIdentity();
    VKRL.State.projection        = matrixIdentity();
    VKRL.State.transform         = matrixIdentity();
    VKRL.State.meshMVP           = matrixIdentity();
    VKRL.State.meshColDiffuse[0] = VKRL.State.meshColDiffuse[1] = VKRL.State.meshColDiffuse[2] = VKRL.State.meshColDiffuse[3] = 1.0f;
    VKRL.State.currentMatrix     = &VKRL.State.modelview;

    if (!vkInitInstance())       { TRACELOG(RL_LOG_FATAL, "VKRL: instance creation failed");        return; }
    if (!vkPickPhysicalDevice()) { TRACELOG(RL_LOG_FATAL, "VKRL: no suitable physical device");     return; }
    if (!vkInitLogicalDevice())  { TRACELOG(RL_LOG_FATAL, "VKRL: logical device creation failed");  return; }
    vkLoadEntrypoints();
    if (!vkInitBindless())       { TRACELOG(RL_LOG_FATAL, "VKRL: bindless set creation failed");    return; }
    if (!vkInitFrameRing())      { TRACELOG(RL_LOG_FATAL, "VKRL: frame ring creation failed");      return; }

    isGpuReady = true;

    // Default shader (linked VkShaderEXT VS+FS) + pipeline layout for push constants / descriptors
    if (!vkInitDefaultShader()) { TRACELOG(RL_LOG_FATAL, "VKRL: default shader creation failed"); isGpuReady = false; return; }

    // Default 1x1 white texture: untextured draws (shapes) sample it, so white*vertexColor = vertexColor
    unsigned char whitePixel[4] = { 255, 255, 255, 255 };
    VKRL.defaultTextureSlot = rlLoadTexture(whitePixel, 1, 1, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);

    // Dummy attribute buffer for the divisor-0 broadcast trick: vec2(0,0) uv at offset 0,
    // opaque-white color at offset 8 (missing mesh attributes read these constants)
    struct { float uv[2]; unsigned int white; } dummyData = { { 0.0f, 0.0f }, 0xFFFFFFFFu };
    VKRL.dummyAttribSlot = vkCreateVBO(&dummyData, sizeof(dummyData), false);

    VKRL.defaultShaderLocs       = VKRL.shaderSlots[VKRL.defaultShaderSlot].locs;
    VKRL.State.currentShaderSlot = VKRL.defaultShaderSlot;
    VKRL.State.currentShaderLocs = VKRL.defaultShaderLocs;
    VKRL.State.currentTextureSlot = VKRL.defaultTextureSlot;

    // Default render batch (one backing buffer per frame-in-flight)
    VKRL.defaultBatch = rlLoadRenderBatch(VKRL_FRAME_INDEX_COUNT, RL_DEFAULT_BATCH_BUFFER_ELEMENTS);
    VKRL.currentBatch = &VKRL.defaultBatch;

    TRACELOG(RL_LOG_INFO, "VKRL: Vulkan 1.4 backend initialized (%dx%d)", width, height);
}

void rlglClose(void)
{
    if (!isGpuReady) return;
    if (VKRL.device) vkDeviceWaitIdle(VKRL.device);

    // TODO(vk): release slot tables, frame ring, bindless set, surface, device, instance.
    isGpuReady = false;
}

void rlLoadExtensions(void *loader) { (void)loader; }
void *rlGetProcAddress(const char *name) { (void)name; return NULL; }

int rlGetVersion(void) { return RL_OPENGL_43; }

void rlSetFramebufferWidth (int w) { VKRL.State.framebufferWidth  = w; }
int  rlGetFramebufferWidth (void)  { return VKRL.State.framebufferWidth; }
void rlSetFramebufferHeight(int h) { VKRL.State.framebufferHeight = h; }
int  rlGetFramebufferHeight(void)  { return VKRL.State.framebufferHeight; }

unsigned int rlGetTextureIdDefault(void) { return VKRL.defaultTextureSlot; }
unsigned int rlGetShaderIdDefault (void) { return VKRL.defaultShaderSlot; }
int *rlGetShaderLocsDefault       (void) { return VKRL.defaultShaderLocs; }

//==================================================================================
// Module Functions Definition - Render batch
//==================================================================================

rlRenderBatch rlLoadRenderBatch(int numBuffers, int bufferElements)
{
    rlRenderBatch batch = { 0 };
    if (!isGpuReady) { TRACELOG(RL_LOG_WARNING, "VKRL: rlLoadRenderBatch called before rlglInit"); return batch; }

    batch.vertexBuffer = (rlVertexBuffer *)RL_CALLOC(numBuffers, sizeof(rlVertexBuffer));

    for (int i = 0; i < numBuffers; i++)
    {
        if (!vkCreateBatchBacking(bufferElements, &VKRL.batchBacking[i % VKRL_FRAME_INDEX_COUNT]))
        {
            TRACELOG(RL_LOG_ERROR, "VKRL: failed to create batch backing buffer #%d", i);
            return batch;
        }

        VkRlBatchBackingBuffer *bk = &VKRL.batchBacking[i % VKRL_FRAME_INDEX_COUNT];
        char *base = (char *)bk->mapped;
        size_t off = 0;

        size_t posBytes = (size_t)bufferElements*3*4*sizeof(float);
        size_t uvBytes  = (size_t)bufferElements*2*4*sizeof(float);
        size_t nrmBytes = (size_t)bufferElements*3*4*sizeof(float);
        size_t colBytes = (size_t)bufferElements*4*4*sizeof(unsigned char);
        size_t idxBytes = (size_t)bufferElements*6*sizeof(unsigned int);

        batch.vertexBuffer[i].elementCount = bufferElements;
        batch.vertexBuffer[i].vertices  = (float *)         (base + off); off += posBytes;
        batch.vertexBuffer[i].texcoords = (float *)         (base + off); off += uvBytes;
        batch.vertexBuffer[i].normals   = (float *)         (base + off); off += nrmBytes;
        batch.vertexBuffer[i].colors    = (unsigned char *) (base + off); off += colBytes;
        batch.vertexBuffer[i].indices   = (unsigned int *)  (base + off); off += idxBytes;

        unsigned int *idx = batch.vertexBuffer[i].indices;
        for (int j = 0, k = 0; j < bufferElements*6; j += 6, k++)
        {
            idx[j+0] = 4*k+0; idx[j+1] = 4*k+1; idx[j+2] = 4*k+2;
            idx[j+3] = 4*k+0; idx[j+4] = 4*k+2; idx[j+5] = 4*k+3;
        }

        batch.vertexBuffer[i].vaoId    = 0;
        batch.vertexBuffer[i].vboId[0] = 0;
        batch.vertexBuffer[i].vboId[1] = 0;
        batch.vertexBuffer[i].vboId[2] = 0;
        batch.vertexBuffer[i].vboId[3] = 0;
        batch.vertexBuffer[i].vboId[4] = 0;
    }

    batch.draws = (rlDrawCall *)RL_CALLOC(RL_DEFAULT_BATCH_DRAWCALLS, sizeof(rlDrawCall));
    for (int i = 0; i < RL_DEFAULT_BATCH_DRAWCALLS; i++)
    {
        batch.draws[i].mode      = RL_QUADS;
        batch.draws[i].textureId = VKRL.defaultTextureSlot;
    }
    batch.bufferCount  = numBuffers;
    batch.drawCounter  = 1;
    batch.currentDepth = -1.0f;

    // Per-frame bump arenas: each flush copies its used vertices here (fence-gated by the frame),
    // decoupling GPU reads from the batch's host-write buffer (which every flush overwrites).
    for (int i = 0; i < VKRL_FRAME_INDEX_COUNT; i++)
    {
        if (!vkCreateBatchBacking(bufferElements*VKRL_ARENA_SLOTS, &VKRL.arena[i]))
        {
            TRACELOG(RL_LOG_ERROR, "VKRL: failed to create flush arena #%d", i);
            return batch;
        }
        VKRL.arenaOffset[i] = 0;
    }

    VKRL.State.vertexCounter = 0;
    return batch;
}

void rlUnloadRenderBatch(rlRenderBatch batch)
{
    if (!isGpuReady) return;
    vkDeviceWaitIdle(VKRL.device);

    for (int i = 0; i < batch.bufferCount; i++)
    {
        // CPU pointers belong to backing buffer; freeing them individually would be wrong.
        batch.vertexBuffer[i].vertices  = NULL;
        batch.vertexBuffer[i].texcoords = NULL;
        batch.vertexBuffer[i].normals   = NULL;
        batch.vertexBuffer[i].colors    = NULL;
        batch.vertexBuffer[i].indices   = NULL;
    }
    RL_FREE(batch.vertexBuffer);
    RL_FREE(batch.draws);
}

void rlDrawRenderBatch(rlRenderBatch *batch)
{
    if (!batch || VKRL.State.vertexCounter == 0)
    {
        if (batch) batch->currentDepth = -1.0f;
        VKRL.State.vertexCounter = 0;
        if (batch) batch->drawCounter = 1;
        return;
    }

    vkBeginFrame();
    if (VKRL.frameActive)
    {
        uint32_t fi = (uint32_t)(VKRL.frameCounter % VKRL_FRAME_INDEX_COUNT);
        VkCommandBuffer cb = VKRL.cmdBufs[fi];

        // Copy just this flush's used vertices into the per-frame bump arena (tightly packed
        // pos | uv | colors | indices) and address them via BDA there. Normals are not read by the
        // default shader, so they are not copied. This is what lets multiple flushes coexist in a
        // frame and decouples the GPU reads (fence-gated arena) from the host-write backing buffer.
        rlVertexBuffer *srcvb = &batch->vertexBuffer[batch->currentBuffer];
        VkRlBatchBackingBuffer *ar = &VKRL.arena[fi];
        uint32_t vcount = (uint32_t)VKRL.State.vertexCounter;   // vertices written this flush
        uint32_t icount = (vcount/4)*6;                         // quad indices (only RL_QUADS uses them)

        VkDeviceSize posBytes = (VkDeviceSize)vcount*3*sizeof(float);
        VkDeviceSize uvBytes  = (VkDeviceSize)vcount*2*sizeof(float);
        VkDeviceSize colBytes = (VkDeviceSize)vcount*4*sizeof(unsigned char);
        VkDeviceSize idxBytes = (VkDeviceSize)icount*sizeof(unsigned int);

        VkDeviceSize posOff = (VKRL.arenaOffset[fi] + 15) & ~(VkDeviceSize)15;   // 16-byte align
        VkDeviceSize uvOff  = posOff + posBytes;
        VkDeviceSize colOff = uvOff + uvBytes;
        VkDeviceSize idxOff = colOff + colBytes;
        if (idxOff + idxBytes > ar->sizeBytes)
        {
            TRACELOG(RL_LOG_WARNING, "VKRL: flush arena overflow (need %llu, have %u) — raise VKRL_ARENA_SLOTS",
                (unsigned long long)(idxOff + idxBytes), ar->sizeBytes);
            batch->currentDepth = -1.0f; VKRL.State.vertexCounter = 0; batch->drawCounter = 1;
            return;
        }
        VKRL.arenaOffset[fi] = idxOff + idxBytes;

        char *dst = (char *)ar->mapped;
        memcpy(dst + posOff, srcvb->vertices,  (size_t)posBytes);
        memcpy(dst + uvOff,  srcvb->texcoords, (size_t)uvBytes);
        memcpy(dst + colOff, srcvb->colors,    (size_t)colBytes);
        if (idxBytes) memcpy(dst + idxOff, srcvb->indices, (size_t)idxBytes);

        VkRlPushConstants pc = { 0 };
        Matrix matMVP = matrixMultiply(VKRL.State.modelview, VKRL.State.projection);
        // Fill the MVP in rlMatrixToFloat order (column-major floats), exactly as the GL backend
        // passes it to glUniformMatrix4fv. NOTE: this is NOT raylib's struct memory order (its transpose).
        pc.mvp[0]  = matMVP.m0;  pc.mvp[1]  = matMVP.m1;  pc.mvp[2]  = matMVP.m2;  pc.mvp[3]  = matMVP.m3;
        pc.mvp[4]  = matMVP.m4;  pc.mvp[5]  = matMVP.m5;  pc.mvp[6]  = matMVP.m6;  pc.mvp[7]  = matMVP.m7;
        pc.mvp[8]  = matMVP.m8;  pc.mvp[9]  = matMVP.m9;  pc.mvp[10] = matMVP.m10; pc.mvp[11] = matMVP.m11;
        pc.mvp[12] = matMVP.m12; pc.mvp[13] = matMVP.m13; pc.mvp[14] = matMVP.m14; pc.mvp[15] = matMVP.m15;
        pc.colDiffuse[0] = pc.colDiffuse[1] = pc.colDiffuse[2] = pc.colDiffuse[3] = 1.0f;

        vkApplyDrawState(cb);

        VkRlShaderSlot *sh = &VKRL.shaderSlots[VKRL.State.currentShaderSlot];
        vk.CmdBindShadersEXT(cb, 2,
            (VkShaderStageFlagBits[]){ VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT },
            (VkShaderEXT[]){ sh->vert, sh->frag });

        // Real vertex input: pos/uv/color streams bound from the arena at this flush's offsets,
        // at raylib's canonical attribute locations (0=position, 1=texcoord, 3=color)
        vk.CmdSetVertexInputEXT(cb,
            3, (VkVertexInputBindingDescription2EXT[]){
                { VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .binding = 0, .stride = 3*sizeof(float),         .inputRate = VK_VERTEX_INPUT_RATE_VERTEX, .divisor = 1 },
                { VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .binding = 1, .stride = 2*sizeof(float),         .inputRate = VK_VERTEX_INPUT_RATE_VERTEX, .divisor = 1 },
                { VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .binding = 2, .stride = 4*sizeof(unsigned char), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX, .divisor = 1 },
            },
            3, (VkVertexInputAttributeDescription2EXT[]){
                { VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT, .location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT },
                { VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT, .location = 1, .binding = 1, .format = VK_FORMAT_R32G32_SFLOAT },
                { VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT, .location = 3, .binding = 2, .format = VK_FORMAT_R8G8B8A8_UNORM },
            });
        vkCmdBindVertexBuffers(cb, 0, 3,
            (VkBuffer[]){ ar->buffer, ar->buffer, ar->buffer },
            (VkDeviceSize[]){ posOff, uvOff, colOff });
        vk.CmdBindIndexBuffer2(cb, ar->buffer, idxOff, VK_WHOLE_SIZE, VK_INDEX_TYPE_UINT32);
        vk.CmdPushConstants(cb, VKRL.pipelineLayout,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);

        // Same per-draw structure as the GL backend: LINES/TRIANGLES non-indexed, QUADS indexed.
        // The draw's texture is pushed at unit 0 (rlgl texture-unit semantics).
        for (int i = 0, vertexOffset = 0; i < batch->drawCounter; i++)
        {
            rlDrawCall *dc = &batch->draws[i];
            if (dc->vertexCount > 0)
            {
                vkPushTexture(cb, 0, dc->textureId);
                vk.CmdSetPrimitiveTopology(cb, (dc->mode == RL_LINES) ?
                    VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
                if ((dc->mode == RL_LINES) || (dc->mode == RL_TRIANGLES))
                    vk.CmdDraw(cb, dc->vertexCount, 1, vertexOffset, 0);
                else // RL_QUADS -> 2 triangles per quad via the index buffer
                    vk.CmdDrawIndexed(cb, dc->vertexCount/4*6, 1, vertexOffset/4*6, 0, 0);
            }
            vertexOffset += dc->vertexCount + dc->vertexAlignment;
        }

        // Cycle to the next backing buffer so the next frame doesn't overwrite in-flight data
        batch->currentBuffer++;
        if (batch->currentBuffer >= batch->bufferCount) batch->currentBuffer = 0;
    }

    VKRL.State.vertexCounter = 0;
    batch->currentDepth = -1.0f;
    for (int i = 0; i < RL_DEFAULT_BATCH_DRAWCALLS; i++)
    {
        batch->draws[i].mode        = RL_QUADS;
        batch->draws[i].vertexCount = 0;
        batch->draws[i].textureId   = VKRL.defaultTextureSlot;
    }
    for (int i = 0; i < RL_DEFAULT_BATCH_MAX_TEXTURE_UNITS; i++) VKRL.State.activeTextureSlots[i] = 0;
    batch->drawCounter = 1;
}

void rlSetRenderBatchActive(rlRenderBatch *batch) { VKRL.currentBatch = (batch != NULL) ? batch : &VKRL.defaultBatch; }
void rlDrawRenderBatchActive(void)                { rlDrawRenderBatch(VKRL.currentBatch); }

bool rlCheckRenderBatchLimit(int vCount)
{
    if (!VKRL.currentBatch) return false;
    rlVertexBuffer *vb = &VKRL.currentBatch->vertexBuffer[VKRL.currentBatch->currentBuffer];
    if ((VKRL.State.vertexCounter + vCount) >= (vb->elementCount*4))
    {
        int currentMode    = VKRL.currentBatch->draws[VKRL.currentBatch->drawCounter - 1].mode;
        unsigned int curTx = VKRL.currentBatch->draws[VKRL.currentBatch->drawCounter - 1].textureId;
        rlDrawRenderBatch(VKRL.currentBatch);
        VKRL.currentBatch->draws[VKRL.currentBatch->drawCounter - 1].mode      = currentMode;
        VKRL.currentBatch->draws[VKRL.currentBatch->drawCounter - 1].textureId = curTx;
        return true;
    }
    return false;
}

void rlSetTexture(unsigned int id)
{
    rlRenderBatch *batch = VKRL.currentBatch;
    if (!batch) return;

    if (id == 0)
    {
        if (VKRL.State.vertexCounter >= batch->vertexBuffer[batch->currentBuffer].elementCount*4)
            rlDrawRenderBatch(batch);
        VKRL.State.currentTextureSlot = VKRL.defaultTextureSlot;
        return;
    }

    VKRL.State.currentTextureSlot = id;

    rlDrawCall *cur = &batch->draws[batch->drawCounter - 1];
    if (cur->textureId != id)
    {
        if (cur->vertexCount > 0)
        {
            if (cur->mode == RL_LINES)
                cur->vertexAlignment = (cur->vertexCount < 4) ? cur->vertexCount : (cur->vertexCount % 4);
            else if (cur->mode == RL_TRIANGLES)
                cur->vertexAlignment = (cur->vertexCount < 4) ? 1 : (4 - (cur->vertexCount % 4));
            else
                cur->vertexAlignment = 0;

            if (!rlCheckRenderBatchLimit(cur->vertexAlignment))
            {
                VKRL.State.vertexCounter += cur->vertexAlignment;
                batch->drawCounter++;
                batch->draws[batch->drawCounter - 1].mode = batch->draws[batch->drawCounter - 2].mode;
            }
        }
        if (batch->drawCounter >= RL_DEFAULT_BATCH_DRAWCALLS) rlDrawRenderBatch(batch);

        batch->draws[batch->drawCounter - 1].textureId   = id;
        batch->draws[batch->drawCounter - 1].vertexCount = 0;
    }
}

//==================================================================================
// Module Functions Definition - Vertex buffers (raw)
//==================================================================================

// Create a persistent-mapped, BDA-addressable buffer holding a copy of `data` (vertex or index).
static uint32_t vkCreateVBO(const void *data, int size, bool isIndex)
{
    uint32_t slot = vkAllocBufferSlot();
    if (slot == VKRL_INVALID_SLOT) return VKRL_INVALID_SLOT;
    VkRlBufferSlot *b = &VKRL.bufferSlots[slot];
    b->sizeBytes = (uint32_t)size;
    b->isIndex   = isIndex;
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
        (isIndex ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT
                 : (VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT));
    VK_CHECK(vkCreateBuffer(VKRL.device,
        &(VkBufferCreateInfo){ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = (VkDeviceSize)size, .usage = usage, .sharingMode = VK_SHARING_MODE_EXCLUSIVE },
        VK_ALLOC, &b->buffer));
    VkMemoryRequirements req; vkGetBufferMemoryRequirements(VKRL.device, b->buffer, &req);
    VK_CHECK(vkAllocateMemory(VKRL.device,
        &(VkMemoryAllocateInfo){ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            &(VkMemoryAllocateFlagsInfo){ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT },
            .allocationSize  = req.size,
            .memoryTypeIndex = vkFindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) },
        VK_ALLOC, &b->memory));
    vkBindBufferMemory(VKRL.device, b->buffer, b->memory, 0);
    vkMapMemory(VKRL.device, b->memory, 0, (VkDeviceSize)size, 0, &b->mapped);
    if (data) memcpy(b->mapped, data, (size_t)size);
    b->addr = vkGetBufferDeviceAddress(VKRL.device,
        &(VkBufferDeviceAddressInfo){ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = b->buffer });
    return slot;
}

unsigned int rlLoadVertexArray(void)
{
    if (!isGpuReady) return 0;
    for (uint32_t i = 1; i < VKRL_MAX_VAO_SLOTS; i++)
    {
        if (!VKRL.vertexArrays[i].inUse)
        {
            memset(&VKRL.vertexArrays[i], 0, sizeof(VkRlVertexArray));
            VKRL.vertexArrays[i].inUse = true;
            VKRL.State.currentVAO = i;
            return i;
        }
    }
    return 0;
}
unsigned int rlLoadVertexBuffer(const void *data, int size, bool dynamic)
{
    (void)dynamic;
    uint32_t slot = vkCreateVBO(data, size, false);
    if (slot == VKRL_INVALID_SLOT) return 0;
    VKRL.State.currentVBO = slot;
    return slot;
}
unsigned int rlLoadVertexBufferElement(const void *data, int size, bool dynamic)
{
    (void)dynamic;
    uint32_t slot = vkCreateVBO(data, size, true);
    if (slot == VKRL_INVALID_SLOT) return 0;
    if (VKRL.State.currentVAO && VKRL.State.currentVAO < VKRL_MAX_VAO_SLOTS)
        VKRL.vertexArrays[VKRL.State.currentVAO].indexSlot = slot;
    return slot;
}
void rlUpdateVertexBuffer(unsigned int id, const void *d, int s, int o)
{
    if (id && id < VKRL_MAX_BUFFER_SLOTS && VKRL.bufferSlots[id].mapped && d)
        memcpy((char *)VKRL.bufferSlots[id].mapped + o, d, (size_t)s);
}
void rlUpdateVertexBufferElements(unsigned int id, const void *d, int s, int o) { rlUpdateVertexBuffer(id, d, s, o); }
void rlUnloadVertexArray (unsigned int id) { if (id && id < VKRL_MAX_VAO_SLOTS) VKRL.vertexArrays[id].inUse = false; }
void rlUnloadVertexBuffer(unsigned int id) { if (id && id < VKRL_MAX_BUFFER_SLOTS) VKRL.bufferSlots[id].inUse = false; }
void rlSetVertexAttribute(unsigned int idx, int compCount, int type, bool norm, int stride, int offset)
{
    (void)compCount; (void)type; (void)norm; (void)stride;
    uint32_t vao = VKRL.State.currentVAO;
    if (!vao || vao >= VKRL_MAX_VAO_SLOTS) return;
    VkRlVertexArray *a = &VKRL.vertexArrays[vao];
    uint32_t vbo = (VKRL.State.currentVBO < VKRL_MAX_BUFFER_SLOTS) ? VKRL.State.currentVBO : 0;
    switch (idx)   // idx is raylib's canonical attribute location
    {
        case VKRL_ALOC_POSITION: a->posSlot   = vbo; a->posOffset   = (uint32_t)offset; break;
        case VKRL_ALOC_TEXCOORD: a->uvSlot    = vbo; a->uvOffset    = (uint32_t)offset; break;
        case VKRL_ALOC_COLOR:    a->colorSlot = vbo; a->colorOffset = (uint32_t)offset; break;
        default: break;   // NORMAL etc. unused by the default material shader
    }
}
void rlSetVertexAttributeDivisor(unsigned int idx, int d) { (void)idx;(void)d; }
void rlSetVertexAttributeDefault(int loc, const void *v, int t, int c) { (void)loc;(void)v;(void)t;(void)c; }

// Record a mesh draw (DrawMesh path): the VAO's buffers are bound as REAL vertex buffers at
// raylib's canonical locations; mvp/colDiffuse come from the uniforms captured by rlSetUniform*.
// Missing uv/color attributes are satisfied by the divisor-0 broadcast trick (instance-rate
// binding that never advances, reading a constant from the dummy attribute buffer).
static void vkDrawMesh(int offset, int count, bool indexed)
{
    if (!isGpuReady) return;
    uint32_t vao = VKRL.State.currentVAO;
    if (!vao || vao >= VKRL_MAX_VAO_SLOTS || !VKRL.vertexArrays[vao].inUse) return;
    VkRlVertexArray *a = &VKRL.vertexArrays[vao];
    if (a->posSlot == 0) return;

    vkBeginFrame();
    if (!VKRL.frameActive) return;
    uint32_t fi = (uint32_t)(VKRL.frameCounter % VKRL_FRAME_INDEX_COUNT);
    VkCommandBuffer cb = VKRL.cmdBufs[fi];

    VkRlPushConstants pc = { 0 };
    Matrix m = VKRL.State.meshMVP;
    pc.mvp[0]=m.m0;  pc.mvp[1]=m.m1;  pc.mvp[2]=m.m2;  pc.mvp[3]=m.m3;
    pc.mvp[4]=m.m4;  pc.mvp[5]=m.m5;  pc.mvp[6]=m.m6;  pc.mvp[7]=m.m7;
    pc.mvp[8]=m.m8;  pc.mvp[9]=m.m9;  pc.mvp[10]=m.m10; pc.mvp[11]=m.m11;
    pc.mvp[12]=m.m12; pc.mvp[13]=m.m13; pc.mvp[14]=m.m14; pc.mvp[15]=m.m15;
    memcpy(pc.colDiffuse, VKRL.State.meshColDiffuse, sizeof(float)*4);

    bool hasUV    = (a->uvSlot != 0);
    bool hasColor = (a->colorSlot != 0);
    VkBuffer dummy = VKRL.bufferSlots[VKRL.dummyAttribSlot].buffer;

    vkApplyDrawState(cb);
    VkRlShaderSlot *sh = &VKRL.shaderSlots[VKRL.State.currentShaderSlot];
    vk.CmdBindShadersEXT(cb, 2,
        (VkShaderStageFlagBits[]){ VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT },
        (VkShaderEXT[]){ sh->vert, sh->frag });

    vk.CmdSetVertexInputEXT(cb,
        3, (VkVertexInputBindingDescription2EXT[]){
            { VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .binding = 0, .stride = 3*sizeof(float), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX, .divisor = 1 },
            { VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .binding = 1,
              .stride    = hasUV ? 2*sizeof(float) : 0,
              .inputRate = hasUV ? VK_VERTEX_INPUT_RATE_VERTEX : VK_VERTEX_INPUT_RATE_INSTANCE,
              .divisor   = hasUV ? 1u : 0u },
            { VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .binding = 2,
              .stride    = hasColor ? 4*(uint32_t)sizeof(unsigned char) : 0,
              .inputRate = hasColor ? VK_VERTEX_INPUT_RATE_VERTEX : VK_VERTEX_INPUT_RATE_INSTANCE,
              .divisor   = hasColor ? 1u : 0u },
        },
        3, (VkVertexInputAttributeDescription2EXT[]){
            { VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT, .location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT },
            { VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT, .location = 1, .binding = 1, .format = VK_FORMAT_R32G32_SFLOAT },
            { VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT, .location = 3, .binding = 2, .format = VK_FORMAT_R8G8B8A8_UNORM },
        });
    vkCmdBindVertexBuffers(cb, 0, 3,
        (VkBuffer[]){
            VKRL.bufferSlots[a->posSlot].buffer,
            hasUV    ? VKRL.bufferSlots[a->uvSlot].buffer    : dummy,
            hasColor ? VKRL.bufferSlots[a->colorSlot].buffer : dummy,
        },
        (VkDeviceSize[]){
            a->posOffset,
            hasUV    ? a->uvOffset    : 0,   // dummy offset 0 = vec2(0,0)
            hasColor ? a->colorOffset : 8,   // dummy offset 8 = opaque white
        });
    vk.CmdPushConstants(cb, VKRL.pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkPushTexture(cb, 0, VKRL.State.currentTextureSlot);
    vk.CmdSetPrimitiveTopology(cb, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

    if (indexed && a->indexSlot && a->indexSlot < VKRL_MAX_BUFFER_SLOTS)
    {
        vk.CmdBindIndexBuffer2(cb, VKRL.bufferSlots[a->indexSlot].buffer, 0, VK_WHOLE_SIZE, VK_INDEX_TYPE_UINT16);
        vk.CmdDrawIndexed(cb, count, 1, offset, 0, 0);
    }
    else vk.CmdDraw(cb, count, 1, offset, 0);
}
void rlDrawVertexArray(int offset, int count)                        { vkDrawMesh(offset, count, false); }
void rlDrawVertexArrayElements(int offset, int count, const void *b)  { (void)b; vkDrawMesh(offset, count, true); }
void rlDrawVertexArrayInstanced(int o, int c, int i)                  { (void)o;(void)c;(void)i; }
void rlDrawVertexArrayElementsInstanced(int o, int c, const void *b, int i) { (void)o;(void)c;(void)b;(void)i; }

//==================================================================================
// Module Functions Definition - Textures
//==================================================================================

unsigned int rlLoadTexture(const void *data, int width, int height, int format, int mipmapCount)
{
    if (!isGpuReady) return VKRL_INVALID_SLOT;

    uint32_t slot = vkAllocTextureSlot();
    if (slot == VKRL_INVALID_SLOT) return VKRL_INVALID_SLOT;

    VkRlTextureSlot *t = &VKRL.textureSlots[slot];
    t->width    = width;
    t->height   = height;
    t->mipCount = (mipmapCount > 0) ? mipmapCount : 1;
    t->rlFormat = format;
    VkFormat vkfmt = vkFormatFromRlFormat(format);
    t->format   = vkfmt;

    // Component swizzle so 1/2-channel formats sample like the GL backend: (L,L,L,1) / (L,L,L,A)
    VkComponentMapping swizzle = { 0 };   // all IDENTITY
    if (format == RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE)
        swizzle = (VkComponentMapping){ VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE };
    else if (format == RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA)
        swizzle = (VkComponentMapping){ VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G };

    // Vulkan optimal-tiling sampled images don't support 3-channel (RGB) formats — expand to
    // 4-channel with opaque alpha. (PNGs without alpha load as R8G8B8, so this is very common.)
    const void *uploadData = data;
    void *converted = NULL;
    size_t pixels = (size_t)width*height;
    if (data != NULL)
    {
        if (format == RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8)
        {
            vkfmt = VK_FORMAT_R8G8B8A8_UNORM;
            const unsigned char *s = (const unsigned char *)data;
            unsigned char *d = (unsigned char *)RL_MALLOC(pixels*4);
            for (size_t i = 0; i < pixels; i++) { d[i*4+0]=s[i*3+0]; d[i*4+1]=s[i*3+1]; d[i*4+2]=s[i*3+2]; d[i*4+3]=255; }
            converted = d; uploadData = d;
        }
        else if (format == RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16)
        {
            vkfmt = VK_FORMAT_R16G16B16A16_SFLOAT;
            const unsigned short *s = (const unsigned short *)data;
            unsigned short *d = (unsigned short *)RL_MALLOC(pixels*4*sizeof(unsigned short));
            for (size_t i = 0; i < pixels; i++) { d[i*4+0]=s[i*3+0]; d[i*4+1]=s[i*3+1]; d[i*4+2]=s[i*3+2]; d[i*4+3]=0x3C00; } // half 1.0
            converted = d; uploadData = d;
        }
        else if (format == RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32)
        {
            vkfmt = VK_FORMAT_R32G32B32A32_SFLOAT;
            const float *s = (const float *)data;
            float *d = (float *)RL_MALLOC(pixels*4*sizeof(float));
            for (size_t i = 0; i < pixels; i++) { d[i*4+0]=s[i*3+0]; d[i*4+1]=s[i*3+1]; d[i*4+2]=s[i*3+2]; d[i*4+3]=1.0f; }
            converted = d; uploadData = d;
        }
    }
    t->format = vkfmt;

    // Device-local image, sampled + host-transfer (VK_EXT_host_image_copy: no staging buffer)
    VK_CHECK(vkCreateImage(VKRL.device,
        &(VkImageCreateInfo){
            VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .imageType     = VK_IMAGE_TYPE_2D,
            .format        = vkfmt,
            .extent        = { (uint32_t)width, (uint32_t)height, 1 },
            .mipLevels     = 1,
            .arrayLayers   = 1,
            .samples       = VK_SAMPLE_COUNT_1_BIT,
            .tiling        = VK_IMAGE_TILING_OPTIMAL,
            .usage         = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_HOST_TRANSFER_BIT_EXT,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        }, VK_ALLOC, &t->image));

    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(VKRL.device, t->image, &req);
    VK_CHECK(vkAllocateMemory(VKRL.device,
        &(VkMemoryAllocateInfo){
            VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize  = req.size,
            .memoryTypeIndex = vkFindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
        }, VK_ALLOC, &t->memory));
    VK_CHECK(vkBindImageMemory(VKRL.device, t->image, t->memory, 0));

    // Host-side layout transition, then host->image copy (no command buffer, no staging)
    vk.TransitionImageLayoutEXT(VKRL.device, 1,
        &(VkHostImageLayoutTransitionInfoEXT){
            VK_STRUCTURE_TYPE_HOST_IMAGE_LAYOUT_TRANSITION_INFO_EXT,
            .image            = t->image,
            .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        });

    if (uploadData != NULL)
    {
        vk.CopyMemoryToImageEXT(VKRL.device,
            &(VkCopyMemoryToImageInfoEXT){
                VK_STRUCTURE_TYPE_COPY_MEMORY_TO_IMAGE_INFO_EXT,
                .dstImage       = t->image,
                .dstImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                .regionCount    = 1,
                .pRegions       = &(VkMemoryToImageCopyEXT){
                    VK_STRUCTURE_TYPE_MEMORY_TO_IMAGE_COPY_EXT,
                    .pHostPointer     = uploadData,
                    .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
                    .imageExtent      = { (uint32_t)width, (uint32_t)height, 1 },
                },
            });
    }
    if (converted) RL_FREE(converted);
    t->currentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VK_CHECK(vkCreateImageView(VKRL.device,
        &(VkImageViewCreateInfo){
            VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image            = t->image,
            .viewType         = VK_IMAGE_VIEW_TYPE_2D,
            .format           = vkfmt,
            .components       = swizzle,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        }, VK_ALLOC, &t->view));

    // Default filter is point/clamp (matches the GL backend's default texture parameters)
    VK_CHECK(vkCreateSampler(VKRL.device,
        &(VkSamplerCreateInfo){
            VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter    = VK_FILTER_NEAREST,
            .minFilter    = VK_FILTER_NEAREST,
            .mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST,
            .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .maxLod       = 1.0f,
        }, VK_ALLOC, &t->sampler));

    // PIVOT: no persistent descriptor set — textures are pushed per draw (vkPushTexture)

    return slot;
}

unsigned int rlLoadTextureDepth(int width, int height, bool useRenderBuffer)
{
    if (!isGpuReady) return VKRL_INVALID_SLOT;
    uint32_t slot = vkAllocTextureSlot();
    if (slot == VKRL_INVALID_SLOT) return VKRL_INVALID_SLOT;
    VkRlTextureSlot *t = &VKRL.textureSlots[slot];
    t->width = width; t->height = height; t->mipCount = 1;
    t->format = VK_FORMAT_D24_UNORM_S8_UINT;
    (void)useRenderBuffer;
    return slot;
}

unsigned int rlLoadTextureCubemap(const void *d, int s, int f, int m) { (void)d;(void)s;(void)f;(void)m; return VKRL_INVALID_SLOT; }
void rlUpdateTexture(unsigned int id, int x, int y, int w, int h, int f, const void *d)
{ (void)id;(void)x;(void)y;(void)w;(void)h;(void)f;(void)d; }

void rlGetGlTextureFormats(int format, unsigned int *glInternal, unsigned int *glFormat, unsigned int *glType)
{
    // Compatibility lookup. Internally never consumed; preserved so callers inspecting these
    // values for documentation/logging continue to work.
    *glInternal = 0; *glFormat = 0; *glType = 0;
    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:    *glInternal = 0x8229; *glFormat = 0x1903; *glType = 0x1401; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:   *glInternal = 0x822B; *glFormat = 0x8227; *glType = 0x1401; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:       *glInternal = 0x8D62; *glFormat = 0x1907; *glType = 0x8363; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:       *glInternal = 0x8051; *glFormat = 0x1907; *glType = 0x1401; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:     *glInternal = 0x8058; *glFormat = 0x1908; *glType = 0x1401; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32:          *glInternal = 0x822E; *glFormat = 0x1903; *glType = 0x1406; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32: *glInternal = 0x8814; *glFormat = 0x1908; *glType = 0x1406; break;
        default: break;
    }
}

const char *rlGetPixelFormatName(unsigned int format)
{
    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:    return "GRAYSCALE";
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:   return "GRAY_ALPHA";
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:       return "R5G6B5";
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:       return "R8G8B8";
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:     return "R5G5B5A1";
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:     return "R4G4B4A4";
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:     return "R8G8B8A8";
        case RL_PIXELFORMAT_UNCOMPRESSED_R32:          return "R32";
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32:    return "R32G32B32";
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32: return "R32G32B32A32";
        case RL_PIXELFORMAT_UNCOMPRESSED_R16:          return "R16";
        case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16:    return "R16G16B16";
        case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16: return "R16G16B16A16";
        case RL_PIXELFORMAT_COMPRESSED_DXT1_RGB:       return "DXT1_RGB";
        case RL_PIXELFORMAT_COMPRESSED_DXT1_RGBA:      return "DXT1_RGBA";
        case RL_PIXELFORMAT_COMPRESSED_DXT3_RGBA:      return "DXT3_RGBA";
        case RL_PIXELFORMAT_COMPRESSED_DXT5_RGBA:      return "DXT5_RGBA";
        case RL_PIXELFORMAT_COMPRESSED_ETC1_RGB:       return "ETC1_RGB";
        case RL_PIXELFORMAT_COMPRESSED_ETC2_RGB:       return "ETC2_RGB";
        case RL_PIXELFORMAT_COMPRESSED_ETC2_EAC_RGBA:  return "ETC2_EAC_RGBA";
        case RL_PIXELFORMAT_COMPRESSED_PVRT_RGB:       return "PVRT_RGB";
        case RL_PIXELFORMAT_COMPRESSED_PVRT_RGBA:      return "PVRT_RGBA";
        case RL_PIXELFORMAT_COMPRESSED_ASTC_4x4_RGBA:  return "ASTC_4x4_RGBA";
        case RL_PIXELFORMAT_COMPRESSED_ASTC_8x8_RGBA:  return "ASTC_8x8_RGBA";
        default: return "UNKNOWN";
    }
}

void rlUnloadTexture(unsigned int id)
{
    if (id == 0 || id >= VKRL_MAX_TEXTURE_SLOTS) return;
    VkRlTextureSlot *t = &VKRL.textureSlots[id];
    if (!t->inUse) return;
    // TODO(vk): vkDeviceWaitIdle (or per-texture timeline wait), destroy view/sampler/image,
    //           free memory, write bindless slot back to default-white view.
    t->inUse = false;
}

void rlGenTextureMipmaps(unsigned int id, int w, int h, int f, int *mipmaps)
{ (void)id;(void)w;(void)h;(void)f; if (mipmaps) *mipmaps = 1; }

void *rlReadTexturePixels(unsigned int id, int w, int h, int f) { (void)id;(void)w;(void)h;(void)f; return NULL; }

// Read the current color image back to CPU (used by TakeScreenshot / the deterministic capture hook).
// Called mid-frame (after the batch flush, before SwapScreenBuffer): ends the render scope, copies the
// swapchain image to a host buffer, presents, waits, and returns RGBA pixels. Marks the frame consumed
// so rlvkPresent (via SwapScreenBuffer) does not submit it again.
unsigned char *rlReadScreenPixels(int width, int height)
{
    (void)width; (void)height;
    if (!isGpuReady || !VKRL.swapchain || !VKRL.frameActive) return NULL;

    uint32_t fi         = (uint32_t)(VKRL.frameCounter % VKRL_FRAME_INDEX_COUNT);
    VkCommandBuffer cb  = VKRL.cmdBufs[fi];
    uint32_t imageIndex = VKRL.currentImageIndex;
    VkImage img         = VKRL.swapchainImages[imageIndex];
    uint32_t w = VKRL.swapchainExtent.width, h = VKRL.swapchainExtent.height;
    VkDeviceSize sizeBytes = (VkDeviceSize)w*h*4;

    // Transient host-visible readback buffer
    VkBuffer rbBuf = VK_NULL_HANDLE; VkDeviceMemory rbMem = VK_NULL_HANDLE; void *rbMapped = NULL;
    VK_CHECK(vkCreateBuffer(VKRL.device, &(VkBufferCreateInfo){
        VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sizeBytes, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT, .sharingMode = VK_SHARING_MODE_EXCLUSIVE },
        VK_ALLOC, &rbBuf));
    VkMemoryRequirements req; vkGetBufferMemoryRequirements(VKRL.device, rbBuf, &req);
    VK_CHECK(vkAllocateMemory(VKRL.device, &(VkMemoryAllocateInfo){
        VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
        .memoryTypeIndex = vkFindMemoryType(req.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) },
        VK_ALLOC, &rbMem));
    vkBindBufferMemory(VKRL.device, rbBuf, rbMem, 0);
    vkMapMemory(VKRL.device, rbMem, 0, sizeBytes, 0, &rbMapped);

    vk.CmdEndRendering(cb);

    // COLOR_ATTACHMENT_OPTIMAL -> TRANSFER_SRC_OPTIMAL
    vk.CmdPipelineBarrier2(cb, &(VkDependencyInfo){
        VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &(VkImageMemoryBarrier2){
            VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, .srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            .image = img, .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } } });

    vk.CmdCopyImageToBuffer(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rbBuf, 1, &(VkBufferImageCopy){
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, .imageExtent = { w, h, 1 } });

    // copy write -> host read ; image TRANSFER_SRC -> PRESENT_SRC
    vk.CmdPipelineBarrier2(cb, &(VkDependencyInfo){
        VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .memoryBarrierCount = 1, .pMemoryBarriers = &(VkMemoryBarrier2){
            VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT, .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT },
        .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &(VkImageMemoryBarrier2){
            VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            .image = img, .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } } });

    vk.EndCommandBuffer(cb);

    vk.QueueSubmit2(VKRL.graphicsQueue, 1, &(VkSubmitInfo2){
        VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount   = 1, .pWaitSemaphoreInfos = &(VkSemaphoreSubmitInfo){
            VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = VKRL.acquireSemaphores[fi],
            .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT },
        .commandBufferInfoCount   = 1, .pCommandBufferInfos = &(VkCommandBufferSubmitInfo){
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = cb },
        .signalSemaphoreInfoCount = 1, .pSignalSemaphoreInfos = &(VkSemaphoreSubmitInfo){
            VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = VKRL.renderSemaphores[imageIndex],
            .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT } },
        VKRL.frameFences[fi]);

    vk.QueuePresentKHR(VKRL.graphicsQueue, &(VkPresentInfoKHR){
        VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1, .pWaitSemaphores = &VKRL.renderSemaphores[imageIndex],
        .swapchainCount = 1, .pSwapchains = &VKRL.swapchain, .pImageIndices = &imageIndex });

    vkWaitForFences(VKRL.device, 1, &VKRL.frameFences[fi], VK_TRUE, UINT64_MAX);

    // Return RGBA (raylib PIXELFORMAT_UNCOMPRESSED_R8G8B8A8). Swap R/B if the swapchain is BGRA.
    unsigned char *out = (unsigned char *)RL_MALLOC((size_t)w*h*4);
    const unsigned char *src = (const unsigned char *)rbMapped;
    bool bgra = (VKRL.swapchainFormat == VK_FORMAT_B8G8R8A8_UNORM) || (VKRL.swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB);
    for (size_t i = 0; i < (size_t)w*h; i++)
    {
        out[i*4 + 0] = bgra ? src[i*4 + 2] : src[i*4 + 0];
        out[i*4 + 1] = src[i*4 + 1];
        out[i*4 + 2] = bgra ? src[i*4 + 0] : src[i*4 + 2];
        out[i*4 + 3] = src[i*4 + 3];
    }

    vkUnmapMemory(VKRL.device, rbMem);
    vkDestroyBuffer(VKRL.device, rbBuf, VK_ALLOC);
    vkFreeMemory(VKRL.device, rbMem, VK_ALLOC);

    VKRL.frameActive   = false;
    VKRL.frameConsumed = true;
    return out;
}

//==================================================================================
// Module Functions Definition - Framebuffers
//==================================================================================

unsigned int rlLoadFramebuffer(void)
{
    uint32_t slot = vkAllocFramebufferSlot();
    if (slot == VKRL_INVALID_SLOT) return VKRL_INVALID_SLOT;
    return slot;
}

void rlFramebufferAttach(unsigned int fb, unsigned int texId, int attachType, int texType, int mipLevel)
{
    if (fb == 0 || fb >= VKRL_MAX_FRAMEBUFFER_SLOTS) return;
    VkRlFramebufferSlot *f = &VKRL.fbSlots[fb];
    (void)texType; (void)mipLevel;

    if (attachType >= RL_ATTACHMENT_COLOR_CHANNEL0 && attachType <= RL_ATTACHMENT_COLOR_CHANNEL7)
    {
        f->colorTextures[attachType] = texId;
        if ((uint32_t)(attachType + 1) > f->colorCount) f->colorCount = attachType + 1;
    }
    else if (attachType == RL_ATTACHMENT_DEPTH)   { f->depthTexture   = texId; f->hasDepth   = true; }
    else if (attachType == RL_ATTACHMENT_STENCIL) { f->stencilTexture = texId; f->hasStencil = true; }
    // No VkFramebuffer object created; everything is inferred at vkCmdBeginRendering time.
}

bool rlFramebufferComplete(unsigned int fb)
{
    if (fb == 0 || fb >= VKRL_MAX_FRAMEBUFFER_SLOTS) return false;
    VkRlFramebufferSlot *f = &VKRL.fbSlots[fb];
    return f->inUse && (f->colorCount > 0 || f->hasDepth);
}

void rlUnloadFramebuffer(unsigned int fb)
{
    if (fb == 0 || fb >= VKRL_MAX_FRAMEBUFFER_SLOTS) return;
    memset(&VKRL.fbSlots[fb], 0, sizeof(VkRlFramebufferSlot));
}

void rlCopyFramebuffer(int x, int y, int w, int h, int f, void *p) { (void)x;(void)y;(void)w;(void)h;(void)f;(void)p; }
void rlResizeFramebuffer(int w, int h)                              { (void)w;(void)h; }

//==================================================================================
// Module Functions Definition - Shaders (VkShaderEXT, no VkPipeline)
//==================================================================================

unsigned int rlLoadShader(const char *code, int type)
{
    if (!isGpuReady || !code) return VKRL_INVALID_SLOT;
    uint32_t slot = vkAllocShaderSlot();
    if (slot == VKRL_INVALID_SLOT) return VKRL_INVALID_SLOT;

    // Detect SPIR-V vs GLSL by magic number. GLSL compilation needs glslang/shaderc;
    // the initial accepts SPIR-V only.
    bool isSpirv = (code[0] == 0x03 && code[1] == 0x02 && code[2] == 0x23 && code[3] == 0x07);
    if (!isSpirv)
    {
        TRACELOG(RL_LOG_ERROR, "VKRL: rlLoadShader received GLSL but glslang is not yet integrated");
        VKRL.shaderSlots[slot].inUse = false;
        return VKRL_INVALID_SLOT;
    }

    // TODO(vk): vkCreateShadersEXT, single-stage, unlinked. Linked variants are constructed
    //           lazily by rlLoadShaderProgramEx with VK_SHADER_CREATE_LINK_STAGE_BIT_EXT.
    (void)type;
    return slot;
}

unsigned int rlLoadShaderProgram(const char *vsCode, const char *fsCode)
{
    (void)vsCode; (void)fsCode;
    // TODO(vk): two VkShaderCreateInfoEXT in one vkCreateShadersEXT call, both flagged
    //           VK_SHADER_CREATE_LINK_STAGE_BIT_EXT. Persist binary via vkGetShaderBinaryDataEXT.
    return VKRL_INVALID_SLOT;
}

unsigned int rlLoadShaderProgramEx(unsigned int vsId, unsigned int fsId)        { (void)vsId;(void)fsId; return VKRL_INVALID_SLOT; }
unsigned int rlLoadShaderProgramCompute(unsigned int csId)                       { (void)csId; return VKRL_INVALID_SLOT; }

void rlUnloadShader(unsigned int id)
{
    if (id == 0 || id >= VKRL_MAX_SHADER_SLOTS) return;
    VkRlShaderSlot *s = &VKRL.shaderSlots[id];
    if (!s->inUse) return;
    if (s->vert && vk.DestroyShaderEXT) vk.DestroyShaderEXT(VKRL.device, s->vert, VK_ALLOC);
    if (s->frag && vk.DestroyShaderEXT) vk.DestroyShaderEXT(VKRL.device, s->frag, VK_ALLOC);
    if (s->comp && vk.DestroyShaderEXT) vk.DestroyShaderEXT(VKRL.device, s->comp, VK_ALLOC);
    s->vert = s->frag = s->comp = VK_NULL_HANDLE;
    s->inUse = false;
}
void rlUnloadShaderProgram(unsigned int id) { rlUnloadShader(id); }

int rlGetLocationUniform(unsigned int id, const char *name)
{
    (void)id; (void)name;
    // TODO(vk): SPIR-V reflection at shader-load time builds a name->loc map. High-bit-set
    // signals push-constant offset (decoded by rlSetUniform). -1 = unknown.
    return -1;
}
int rlGetLocationAttrib(unsigned int id, const char *name) { (void)id;(void)name; return -1; }

void rlSetUniform(int loc, const void *v, int t, int c)
{
    (void)t; (void)c;
    // DrawMesh sends the material tint here; captured for the mesh shader's colDiffuse.
    if (loc == VKRL_ULOC_COLDIFFUSE && v) memcpy(VKRL.State.meshColDiffuse, v, sizeof(float)*4);
}
void rlSetUniformMatrix(int loc, Matrix m)
{
    if (loc == VKRL_ULOC_MVP) VKRL.State.meshMVP = m;   // combined MVP from DrawMesh
}
void rlSetUniformMatrices(int loc, const Matrix *m, int c)          { (void)loc;(void)m;(void)c; }
void rlSetUniformSampler(int loc, unsigned int textureId)           { (void)loc;(void)textureId; }

void rlSetShader(unsigned int id, int *locs)
{
    rlEnableShader(id);
    if (locs && id < VKRL_MAX_SHADER_SLOTS)
        memcpy(VKRL.shaderSlots[id].locs, locs, sizeof(int)*RL_MAX_SHADER_LOCATIONS);
}

//==================================================================================
// Module Functions Definition - Compute / SSBO
//==================================================================================

void rlComputeShaderDispatch(unsigned int gx, unsigned int gy, unsigned int gz)
{ (void)gx;(void)gy;(void)gz; }

unsigned int rlLoadShaderBuffer(unsigned int size, const void *data, int usageHint)
{
    if (!isGpuReady) return VKRL_INVALID_SLOT;
    uint32_t slot = vkAllocBufferSlot();
    if (slot == VKRL_INVALID_SLOT) return VKRL_INVALID_SLOT;
    VkRlBufferSlot *b = &VKRL.bufferSlots[slot];
    b->sizeBytes = size;
    b->usageHint = usageHint;
    // TODO(vk): vkCreateBuffer(STORAGE_BUFFER_BIT | SHADER_DEVICE_ADDRESS_BIT),
    //           memory type chosen from usageHint, vkGetBufferDeviceAddress -> b->addr.
    (void)data;
    return slot;
}

void rlUnloadShaderBuffer(unsigned int id)                                                { if (id != 0 && id < VKRL_MAX_BUFFER_SLOTS) VKRL.bufferSlots[id].inUse = false; }
void rlUpdateShaderBuffer(unsigned int id, const void *d, unsigned int s, unsigned int o) { (void)id;(void)d;(void)s;(void)o; }
void rlBindShaderBuffer  (unsigned int id, unsigned int index)                             { (void)id;(void)index; }
void rlReadShaderBuffer  (unsigned int id, void *d, unsigned int c, unsigned int o)       { (void)id;(void)d;(void)c;(void)o; }
void rlCopyShaderBuffer  (unsigned int dst, unsigned int src, unsigned int dOff, unsigned int sOff, unsigned int c)
{ (void)dst;(void)src;(void)dOff;(void)sOff;(void)c; }
unsigned int rlGetShaderBufferSize(unsigned int id) { return (id < VKRL_MAX_BUFFER_SLOTS) ? VKRL.bufferSlots[id].sizeBytes : 0; }

void rlBindImageTexture(unsigned int id, unsigned int idx, int f, bool ro) { (void)id;(void)idx;(void)f;(void)ro; }

//==================================================================================
// Module Functions Definition - Matrix state getters/setters
//==================================================================================

Matrix rlGetMatrixModelview(void)               { return VKRL.State.modelview; }
Matrix rlGetMatrixProjection(void)              { return VKRL.State.projection; }
Matrix rlGetMatrixTransform(void)               { return VKRL.State.transform; }
Matrix rlGetMatrixProjectionStereo(int eye)     { return VKRL.State.projectionStereo[eye & 1]; }
Matrix rlGetMatrixViewOffsetStereo(int eye)     { return VKRL.State.viewOffsetStereo[eye & 1]; }

void rlSetMatrixProjection(Matrix p)            { VKRL.State.projection = p; }
void rlSetMatrixModelview (Matrix v)            { VKRL.State.modelview  = v; }
void rlSetMatrixProjectionStereo(Matrix r, Matrix l) { VKRL.State.projectionStereo[0] = r; VKRL.State.projectionStereo[1] = l; }
void rlSetMatrixViewOffsetStereo(Matrix r, Matrix l) { VKRL.State.viewOffsetStereo[0] = r; VKRL.State.viewOffsetStereo[1] = l; }

//==================================================================================
// Module Functions Definition - Builtins
//==================================================================================

void rlLoadDrawCube(void) {}
void rlLoadDrawQuad(void) {}

//==================================================================================
// Internal helpers — Vulkan setup
//==================================================================================

static bool vkInitInstance(void)
{
    // Surface extensions so the platform layer can create a VkSurfaceKHR (via glfwCreateWindowSurface).
    static const char *instanceExtensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
#if defined(_WIN32)
        "VK_KHR_win32_surface",
#elif defined(__APPLE__)
        "VK_EXT_metal_surface",
#else
        "VK_KHR_xcb_surface",
#endif
    };

    return vkCreateInstance(
        &(VkInstanceCreateInfo){
            VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
            .pApplicationInfo = &(VkApplicationInfo){
                VK_STRUCTURE_TYPE_APPLICATION_INFO,
                .pApplicationName = "raylib",
                .apiVersion       = VK_API_VERSION_1_4,
            },
            .enabledExtensionCount   = COUNT(instanceExtensions),
            .ppEnabledExtensionNames = instanceExtensions,
        }, VK_ALLOC, &VKRL.instance) == VK_SUCCESS;
}

static bool vkPickPhysicalDevice(void)
{
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(VKRL.instance, &count, NULL);
    if (count == 0) return false;

    VkPhysicalDevice *devs = (VkPhysicalDevice *)RL_MALLOC(count*sizeof(VkPhysicalDevice));
    vkEnumeratePhysicalDevices(VKRL.instance, &count, devs);

    int bestScore = -1;
    VkPhysicalDevice best = VK_NULL_HANDLE;
    for (uint32_t i = 0; i < count; i++)
    {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(devs[i], &props);
        if (props.apiVersion < VK_API_VERSION_1_4) continue;

        int score = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ? 100 : 50;
        if (score > bestScore) { bestScore = score; best = devs[i]; }
    }
    RL_FREE(devs);
    if (!best) return false;
    VKRL.physicalDevice = best;

    // Log the selected device (mirrors the GL backend's device info output)
    VkPhysicalDeviceDriverProperties driverProps = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
    VkPhysicalDeviceProperties2 props2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driverProps };
    vkGetPhysicalDeviceProperties2(best, &props2);
    TRACELOG(RL_LOG_INFO, "VKRL: Vulkan device information:");
    TRACELOG(RL_LOG_INFO, "    > Device:   %s", props2.properties.deviceName);
    TRACELOG(RL_LOG_INFO, "    > Driver:   %s %s", driverProps.driverName, driverProps.driverInfo);
    TRACELOG(RL_LOG_INFO, "    > API:      %u.%u.%u",
             VK_API_VERSION_MAJOR(props2.properties.apiVersion),
             VK_API_VERSION_MINOR(props2.properties.apiVersion),
             VK_API_VERSION_PATCH(props2.properties.apiVersion));

    // TODO(vk): real queries via vkEnumerateDeviceExtensionProperties + vkGetPhysicalDeviceFeatures2.
    VKRL.Caps.shaderObject              = true;
    VKRL.Caps.hostImageCopy             = true;
    VKRL.Caps.dynamicRenderingLocalRead = true;
    VKRL.Caps.maxBindlessTextures       = VKRL_BINDLESS_MAX_TEXTURES;

    uint32_t qfCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(best, &qfCount, NULL);
    VkQueueFamilyProperties *qfs = (VkQueueFamilyProperties *)RL_MALLOC(qfCount*sizeof(VkQueueFamilyProperties));
    vkGetPhysicalDeviceQueueFamilyProperties(best, &qfCount, qfs);
    VKRL.graphicsFamily = UINT32_MAX;
    VKRL.transferFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qfCount; i++)
    {
        if ((qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && VKRL.graphicsFamily == UINT32_MAX) VKRL.graphicsFamily = i;
        if ((qfs[i].queueFlags & VK_QUEUE_TRANSFER_BIT) && !(qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && VKRL.transferFamily == UINT32_MAX) VKRL.transferFamily = i;
    }
    if (VKRL.transferFamily == UINT32_MAX) VKRL.transferFamily = VKRL.graphicsFamily;
    RL_FREE(qfs);
    return VKRL.graphicsFamily != UINT32_MAX;
}

static bool vkInitLogicalDevice(void)
{
    static const char *deviceExtensions[VKRL_DEV_EXT_COUNT] = {
        [VKRL_DEV_EXT_SHADER_OBJECT     ] = VK_EXT_SHADER_OBJECT_EXTENSION_NAME,
        [VKRL_DEV_EXT_HOST_IMAGE_COPY   ] = VK_EXT_HOST_IMAGE_COPY_EXTENSION_NAME,
        [VKRL_DEV_EXT_DEPTH_CLIP_CONTROL] = VK_EXT_DEPTH_CLIP_CONTROL_EXTENSION_NAME,
        [VKRL_DEV_EXT_SWAPCHAIN         ] = VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    };

    float prio = 1.0f;
    VkDeviceQueueCreateInfo queues[VKRL_QUEUE_COUNT] = {
        [VKRL_QUEUE_GRAPHICS] = {
            VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .queueFamilyIndex = VKRL.graphicsFamily,
            .queueCount       = 1,
            .pQueuePriorities = &prio,
        },
        [VKRL_QUEUE_TRANSFER] = {
            VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .queueFamilyIndex = VKRL.transferFamily,
            .queueCount       = 1,
            .pQueuePriorities = &prio,
        },
    };
    uint32_t queueCount = (VKRL.transferFamily != VKRL.graphicsFamily) ? VKRL_QUEUE_COUNT : 1;

    // Requested features, declared as a stack chain (innermost first) and linked via pNext.
    // shaderObject is not promoted to 1.4 core, so its feature struct stays in the chain; hostImageCopy
    // IS 1.4 core, so it is set on VkPhysicalDeviceVulkan14Features (VUID-VkDeviceCreateInfo-pNext-10360).
    VkPhysicalDeviceDepthClipControlFeaturesEXT depthClipControlFeatures = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_CONTROL_FEATURES_EXT,
        .depthClipControl = VK_TRUE,    // GL-style [-1,1] clip-z, no shader remap
    };
    VkPhysicalDeviceShaderObjectFeaturesEXT shaderObjectFeatures = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_OBJECT_FEATURES_EXT,
        &depthClipControlFeatures,
        .shaderObject = VK_TRUE,
    };
    VkPhysicalDeviceVulkan14Features vulkan14Features = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES,
        &shaderObjectFeatures,
        .dynamicRenderingLocalRead              = VK_TRUE,
        .pushDescriptor                         = VK_TRUE,
        .maintenance5                           = VK_TRUE,
        .maintenance6                           = VK_TRUE,
        .hostImageCopy                          = VK_TRUE,
        .bresenhamLines                         = VK_TRUE,   // match GL's 1px line pixel coverage
        .vertexAttributeInstanceRateDivisor     = VK_TRUE,
        .vertexAttributeInstanceRateZeroDivisor = VK_TRUE,   // divisor-0 broadcast for missing mesh attributes
    };
    VkPhysicalDeviceVulkan13Features vulkan13Features = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        &vulkan14Features,
        .dynamicRendering = VK_TRUE,
        .synchronization2 = VK_TRUE,
    };
    VkPhysicalDeviceVulkan12Features vulkan12Features = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        &vulkan13Features,
        .bufferDeviceAddress                          = VK_TRUE,
        .descriptorIndexing                           = VK_TRUE,
        .runtimeDescriptorArray                       = VK_TRUE,
        .shaderSampledImageArrayNonUniformIndexing    = VK_TRUE,
        .descriptorBindingPartiallyBound              = VK_TRUE,
        .descriptorBindingSampledImageUpdateAfterBind = VK_TRUE,
        .descriptorBindingVariableDescriptorCount     = VK_TRUE,
        .timelineSemaphore                            = VK_TRUE,
    };
    VkPhysicalDeviceVulkan11Features vulkan11Features = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
        &vulkan12Features,
        .multiview = VK_TRUE,
    };
    VkPhysicalDeviceFeatures2 features2 = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        &vulkan11Features,
        .features = {
            .wideLines        = VK_TRUE,
            .fillModeNonSolid = VK_TRUE,
        },
    };

    return vkCreateDevice(VKRL.physicalDevice,
        &(VkDeviceCreateInfo){
            VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
            &features2,
            .queueCreateInfoCount    = queueCount,
            .pQueueCreateInfos       = queues,
            .enabledExtensionCount   = COUNT(deviceExtensions),
            .ppEnabledExtensionNames = deviceExtensions,
        }, VK_ALLOC, &VKRL.device) == VK_SUCCESS
        && (vkGetDeviceQueue(VKRL.device, VKRL.graphicsFamily, 0, &VKRL.graphicsQueue), 1)
        && (vkGetDeviceQueue(VKRL.device, VKRL.transferFamily, 0, &VKRL.transferQueue), 1);
}

static void vkLoadEntrypoints(void)
{
#define PFN_FUNC(_func)                                                                  \
    vk._func = (PFN_vk##_func)vkGetDeviceProcAddr(VKRL.device, "vk" #_func);             \
    CHECK(vk._func == NULL, "Couldn't load vk" #_func);
    PFN_FUNCS
#undef PFN_FUNC
}

// PIVOT: set 0 is a push-descriptor layout of combined image samplers, one binding per GL texture
// unit (binding 0 = texture0). Each draw pushes the textures it consumes via vkCmdPushDescriptorSet
// — no descriptor pool, no persistent set, exact rlgl texture-unit semantics.
static bool vkInitBindless(void)
{
    VkDescriptorSetLayoutBinding bindings[VKRL_MAX_TEXTURE_UNITS];
    for (uint32_t i = 0; i < VKRL_MAX_TEXTURE_UNITS; i++)
    {
        bindings[i] = (VkDescriptorSetLayoutBinding){
            .binding         = i,
            .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .descriptorCount = 1,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
        };
    }
    VK_CHECK(vkCreateDescriptorSetLayout(VKRL.device,
        &(VkDescriptorSetLayoutCreateInfo){
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .flags        = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT,
            .bindingCount = VKRL_MAX_TEXTURE_UNITS,
            .pBindings    = bindings,
        }, VK_ALLOC, &VKRL.bindlessLayout));
    return true;
}

// Push one texture at a GL-texture-unit binding of set 0
static void vkPushTexture(VkCommandBuffer cb, uint32_t binding, uint32_t textureSlot)
{
    VkRlTextureSlot *t = &VKRL.textureSlots[textureSlot];
    vk.CmdPushDescriptorSet(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, VKRL.pipelineLayout, 0, 1,
        &(VkWriteDescriptorSet){
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstBinding      = binding,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo      = &(VkDescriptorImageInfo){
                .sampler     = t->sampler,
                .imageView   = t->view,
                .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            },
        });
}

static bool vkInitDefaultShader(void)
{
    VkPushConstantRange pcRange = {
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(VkRlPushConstants) };

    // Pipeline layout: shader objects have no VkPipeline, but push constants / descriptor binding
    // still require a compatible VkPipelineLayout.
    VK_CHECK(vkCreatePipelineLayout(VKRL.device,
        &(VkPipelineLayoutCreateInfo){
            VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .setLayoutCount         = 1, .pSetLayouts            = &VKRL.bindlessLayout,
            .pushConstantRangeCount = 1, .pPushConstantRanges    = &pcRange,
        }, VK_ALLOC, &VKRL.pipelineLayout));

    // Linked VS + FS shader objects created in one call for best performance
    VkShaderCreateInfoEXT infos[2] = {
        { VK_STRUCTURE_TYPE_SHADER_CREATE_INFO_EXT,
          .stage                  = VK_SHADER_STAGE_VERTEX_BIT,
          .nextStage              = VK_SHADER_STAGE_FRAGMENT_BIT,
          .codeType               = VK_SHADER_CODE_TYPE_SPIRV_EXT,
          .codeSize               = sizeof(rlvkDefaultVertSpv),
          .pCode                  = rlvkDefaultVertSpv,
          .pName                  = "main",
          .setLayoutCount         = 1, .pSetLayouts         = &VKRL.bindlessLayout,
          .pushConstantRangeCount = 1, .pPushConstantRanges = &pcRange },
        { VK_STRUCTURE_TYPE_SHADER_CREATE_INFO_EXT,
          .stage                  = VK_SHADER_STAGE_FRAGMENT_BIT,
          .codeType               = VK_SHADER_CODE_TYPE_SPIRV_EXT,
          .codeSize               = sizeof(rlvkDefaultFragSpv),
          .pCode                  = rlvkDefaultFragSpv,
          .pName                  = "main",
          .setLayoutCount         = 1, .pSetLayouts         = &VKRL.bindlessLayout,
          .pushConstantRangeCount = 1, .pPushConstantRanges = &pcRange },
    };

    VkShaderEXT shaders[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkResult r = vk.CreateShadersEXT(VKRL.device, 2, infos, VK_ALLOC, shaders);
    if (r != VK_SUCCESS) { TRACELOG(RL_LOG_ERROR, "VKRL: vkCreateShadersEXT => %d", (int)r); return false; }

    uint32_t slot = vkAllocShaderSlot();
    if (slot == VKRL_INVALID_SLOT) return false;
    VKRL.shaderSlots[slot].vert = shaders[0];
    VKRL.shaderSlots[slot].frag = shaders[1];
    for (int i = 0; i < RL_MAX_SHADER_LOCATIONS; i++) VKRL.shaderSlots[slot].locs[i] = -1;

    // Default shader locations DrawMesh reads (decoded back in rlSetUniform*/rlSetVertexAttribute).
    // Everything left at -1 makes DrawMesh skip that uniform (matView/matModel/matNormal/etc.).
    int *L = VKRL.shaderSlots[slot].locs;
    L[SHADER_LOC_VERTEX_POSITION]   = VKRL_ALOC_POSITION;
    L[SHADER_LOC_VERTEX_TEXCOORD01] = VKRL_ALOC_TEXCOORD;
    L[SHADER_LOC_VERTEX_NORMAL]     = VKRL_ALOC_NORMAL;
    L[SHADER_LOC_VERTEX_COLOR]      = VKRL_ALOC_COLOR;
    L[SHADER_LOC_MATRIX_MVP]        = VKRL_ULOC_MVP;
    L[SHADER_LOC_COLOR_DIFFUSE]     = VKRL_ULOC_COLDIFFUSE;
    L[SHADER_LOC_MAP_DIFFUSE]       = VKRL_ULOC_TEXTURE0;
    VKRL.defaultShaderSlot = slot;
    return true;
}

// Set every dynamic state a shader-object draw requires (no VkPipeline to bake defaults into)
static void vkApplyDrawState(VkCommandBuffer cb)
{
    // Negative-height viewport flips Y so GL-authored clip space (Y up) presents correctly
    float w = (float)VKRL.swapchainExtent.width, h = (float)VKRL.swapchainExtent.height;
    vk.CmdSetViewportWithCount(cb, 1, &(VkViewport){ 0.0f, h, w, -h, 0.0f, 1.0f });
    vk.CmdSetScissorWithCount (cb, 1, &(VkRect2D){ { 0, 0 }, VKRL.swapchainExtent });

    vk.CmdSetRasterizerDiscardEnable(cb, VK_FALSE);
    VkCullModeFlags cullMode = VK_CULL_MODE_NONE;
    if (VKRL.State.cullEnabled) cullMode = (VKRL.State.cullMode == RL_CULL_FACE_FRONT) ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT;
    vk.CmdSetCullMode          (cb, cullMode);
    // Negative-height viewport flips Y (reversing winding), so CW keeps GL's CCW-front as front-facing
    vk.CmdSetFrontFace         (cb, VK_FRONT_FACE_CLOCKWISE);
    vk.CmdSetDepthTestEnable   (cb, VKRL.State.depthTest  ? VK_TRUE : VK_FALSE);
    vk.CmdSetDepthWriteEnable  (cb, VKRL.State.depthWrite ? VK_TRUE : VK_FALSE);
    vk.CmdSetDepthCompareOp    (cb, VK_COMPARE_OP_LESS_OR_EQUAL);
    vk.CmdSetDepthBiasEnable   (cb, VK_FALSE);
    vk.CmdSetStencilTestEnable (cb, VK_FALSE);
    vk.CmdSetPrimitiveRestartEnable(cb, VK_FALSE);
    vk.CmdSetPolygonModeEXT        (cb, VK_POLYGON_MODE_FILL);
    vk.CmdSetRasterizationSamplesEXT(cb, VK_SAMPLE_COUNT_1_BIT);
    vk.CmdSetSampleMaskEXT     (cb, VK_SAMPLE_COUNT_1_BIT, (VkSampleMask[]){ 0xFFFFFFFFu });
    vk.CmdSetAlphaToCoverageEnableEXT(cb, VK_FALSE);

    // raylib default RL_BLEND_ALPHA
    vk.CmdSetColorBlendEnableEXT(cb, 0, 1, (VkBool32[]){ VK_TRUE });
    vk.CmdSetColorBlendEquationEXT(cb, 0, 1, &(VkColorBlendEquationEXT){
        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp        = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp        = VK_BLEND_OP_ADD });
    vk.CmdSetColorWriteMaskEXT(cb, 0, 1, (VkColorComponentFlags[]){
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT });

    // GL-style [-1,1] clip-z accepted natively — user gl_Position code needs no remap
    vk.CmdSetDepthClipNegativeOneToOneEXT(cb, VK_TRUE);
    // Vertex input state is set by each draw path (batch flush / vkDrawMesh) — real vertex buffers

    // Bresenham line rasterization (width 1, no stipple) to match GL's 1px line pixel coverage
    vk.CmdSetLineWidth(cb, 1.0f);
    vk.CmdSetLineStippleEnableEXT(cb, VK_FALSE);
    vk.CmdSetLineRasterizationModeEXT(cb, VK_LINE_RASTERIZATION_MODE_BRESENHAM);
}

static bool vkInitFrameRing(void)
{
    for (int i = 0; i < VKRL_FRAME_INDEX_COUNT; i++)
    {
        VK_CHECK(vkCreateCommandPool(VKRL.device,
            &(VkCommandPoolCreateInfo){
                VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                .flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                .queueFamilyIndex = VKRL.graphicsFamily,
            }, VK_ALLOC, &VKRL.cmdPools[i]));

        VK_CHECK(vkAllocateCommandBuffers(VKRL.device,
            &(VkCommandBufferAllocateInfo){
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                .commandPool        = VKRL.cmdPools[i],
                .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                .commandBufferCount = 1,
            }, &VKRL.cmdBufs[i]));
    }

    return vkCreateSemaphore(VKRL.device,
        &(VkSemaphoreCreateInfo){
            VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            &(VkSemaphoreTypeCreateInfo){
                VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
                .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
            },
        }, VK_ALLOC, &VKRL.timelineSemaphore) == VK_SUCCESS;
}

static bool vkCreateBatchBacking(int bufferElements, VkRlBatchBackingBuffer *out)
{
    size_t posBytes = (size_t)bufferElements*3*4*sizeof(float);
    size_t uvBytes  = (size_t)bufferElements*2*4*sizeof(float);
    size_t nrmBytes = (size_t)bufferElements*3*4*sizeof(float);
    size_t colBytes = (size_t)bufferElements*4*4*sizeof(unsigned char);
    size_t idxBytes = (size_t)bufferElements*6*sizeof(unsigned int);
    VkDeviceSize total = (VkDeviceSize)(posBytes + uvBytes + nrmBytes + colBytes + idxBytes);

    VK_CHECK(vkCreateBuffer(VKRL.device,
        &(VkBufferCreateInfo){
            VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size  = total,
            .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                   | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
                   | VK_BUFFER_USAGE_INDEX_BUFFER_BIT
                   | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        }, VK_ALLOC, &out->buffer));

    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(VKRL.device, out->buffer, &req);

    VK_CHECK(vkAllocateMemory(VKRL.device,
        &(VkMemoryAllocateInfo){
            VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            &(VkMemoryAllocateFlagsInfo){
                VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,
                .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT,
            },
            .allocationSize  = req.size,
            .memoryTypeIndex = vkFindMemoryType(req.memoryTypeBits,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                  VK_MEMORY_PROPERTY_HOST_COHERENT_BIT),
        }, VK_ALLOC, &out->memory));

    VK_CHECK(vkBindBufferMemory(VKRL.device, out->buffer, out->memory, 0));
    VK_CHECK(vkMapMemory(VKRL.device, out->memory, 0, total, 0, &out->mapped));

    out->baseAddr = vkGetBufferDeviceAddress(VKRL.device,
        &(VkBufferDeviceAddressInfo){
            VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
            .buffer = out->buffer,
        });
    out->sizeBytes = (uint32_t)total;
    return true;
}

static void vkDestroyBatchBacking(VkRlBatchBackingBuffer *b)
{
    if (b->memory) { vkUnmapMemory(VKRL.device, b->memory); vkFreeMemory(VKRL.device, b->memory, VK_ALLOC); }
    if (b->buffer) vkDestroyBuffer(VKRL.device, b->buffer, VK_ALLOC);
    memset(b, 0, sizeof(*b));
}

static uint32_t vkFindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags wanted)
{
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(VKRL.physicalDevice, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; i++)
        if ((typeBits & (1u << i)) && (props.memoryTypes[i].propertyFlags & wanted) == wanted)
            return i;
    return UINT32_MAX;
}

static uint32_t vkAllocTextureSlot(void)
{
    for (uint32_t i = 1; i < VKRL_MAX_TEXTURE_SLOTS; i++)
        if (!VKRL.textureSlots[i].inUse)
        {
            VKRL.textureSlots[i].inUse         = true;
            VKRL.textureSlots[i].bindlessIndex = VKRL.bindlessNextSlot++;
            return i;
        }
    return VKRL_INVALID_SLOT;
}
static uint32_t vkAllocShaderSlot(void)
{
    for (uint32_t i = 1; i < VKRL_MAX_SHADER_SLOTS; i++)
        if (!VKRL.shaderSlots[i].inUse) { VKRL.shaderSlots[i].inUse = true; return i; }
    return VKRL_INVALID_SLOT;
}
static uint32_t vkAllocFramebufferSlot(void)
{
    for (uint32_t i = 1; i < VKRL_MAX_FRAMEBUFFER_SLOTS; i++)
        if (!VKRL.fbSlots[i].inUse) { VKRL.fbSlots[i].inUse = true; return i; }
    return VKRL_INVALID_SLOT;
}
static uint32_t vkAllocBufferSlot(void)
{
    for (uint32_t i = 1; i < VKRL_MAX_BUFFER_SLOTS; i++)
        if (!VKRL.bufferSlots[i].inUse) { VKRL.bufferSlots[i].inUse = true; return i; }
    return VKRL_INVALID_SLOT;
}

//----------------------------------------------------------------------------------
// Platform-layer hook (declared in rlvk.h, not rlgl.h).
//----------------------------------------------------------------------------------
VkInstance rlvkGetInstance(void) { return VKRL.instance; }

void rlvkAttachSurface(VkSurfaceKHR surface)
{
    VKRL.surface = surface;
    if (!isGpuReady) return;

    // Confirm the graphics queue family can present to this surface
    VkBool32 presentSupport = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(VKRL.physicalDevice, VKRL.graphicsFamily, surface, &presentSupport);
    CHECK(!presentSupport, "graphics queue family cannot present to surface");

    // Surface capabilities -> extent + image count
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(VKRL.physicalDevice, surface, &caps);

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)
    {
        extent.width  = (uint32_t)VKRL.State.framebufferWidth;
        extent.height = (uint32_t)VKRL.State.framebufferHeight;
    }
    if (extent.width  < caps.minImageExtent.width)  extent.width  = caps.minImageExtent.width;
    if (extent.height < caps.minImageExtent.height) extent.height = caps.minImageExtent.height;

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) imageCount = caps.maxImageCount;
    if (imageCount > VKRL_MAX_SWAPCHAIN_IMAGES) imageCount = VKRL_MAX_SWAPCHAIN_IMAGES;

    // Pick a UNORM (non-sRGB) BGRA format so stored bytes match the GL default framebuffer
    uint32_t fmtCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(VKRL.physicalDevice, surface, &fmtCount, NULL);
    VkSurfaceFormatKHR *fmts = (VkSurfaceFormatKHR *)RL_MALLOC(fmtCount*sizeof(VkSurfaceFormatKHR));
    vkGetPhysicalDeviceSurfaceFormatsKHR(VKRL.physicalDevice, surface, &fmtCount, fmts);
    VkSurfaceFormatKHR chosen = fmts[0];
    for (uint32_t i = 0; i < fmtCount; i++)
        if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM) { chosen = fmts[i]; break; }
    RL_FREE(fmts);

    VKRL.swapchainFormat = chosen.format;
    VKRL.swapchainExtent = extent;

    VK_CHECK(vkCreateSwapchainKHR(VKRL.device,
        &(VkSwapchainCreateInfoKHR){
            VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
            .surface          = surface,
            .minImageCount    = imageCount,
            .imageFormat      = chosen.format,
            .imageColorSpace  = chosen.colorSpace,
            .imageExtent      = extent,
            .imageArrayLayers = 1,
            .imageUsage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .preTransform     = caps.currentTransform,
            .compositeAlpha   = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
            .presentMode      = VK_PRESENT_MODE_FIFO_KHR,   // always supported
            .clipped          = VK_TRUE,
        }, VK_ALLOC, &VKRL.swapchain));

    vkGetSwapchainImagesKHR(VKRL.device, VKRL.swapchain, &VKRL.swapchainImageCount, NULL);
    if (VKRL.swapchainImageCount > VKRL_MAX_SWAPCHAIN_IMAGES) VKRL.swapchainImageCount = VKRL_MAX_SWAPCHAIN_IMAGES;
    vkGetSwapchainImagesKHR(VKRL.device, VKRL.swapchain, &VKRL.swapchainImageCount, VKRL.swapchainImages);

    for (uint32_t i = 0; i < VKRL.swapchainImageCount; i++)
    {
        VK_CHECK(vkCreateImageView(VKRL.device,
            &(VkImageViewCreateInfo){
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image            = VKRL.swapchainImages[i],
                .viewType         = VK_IMAGE_VIEW_TYPE_2D,
                .format           = chosen.format,
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
            }, VK_ALLOC, &VKRL.swapchainViews[i]));

        VK_CHECK(vkCreateSemaphore(VKRL.device,
            &(VkSemaphoreCreateInfo){ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO },
            VK_ALLOC, &VKRL.renderSemaphores[i]));
    }

    for (int i = 0; i < VKRL_FRAME_INDEX_COUNT; i++)
    {
        VK_CHECK(vkCreateSemaphore(VKRL.device,
            &(VkSemaphoreCreateInfo){ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO },
            VK_ALLOC, &VKRL.acquireSemaphores[i]));
        VK_CHECK(vkCreateFence(VKRL.device,
            &(VkFenceCreateInfo){ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT },
            VK_ALLOC, &VKRL.frameFences[i]));
    }

    // One depth buffer per frame-in-flight (sized to the swapchain, cleared each frame)
    VKRL.depthFormat = VK_FORMAT_D32_SFLOAT;
    for (int i = 0; i < VKRL_FRAME_INDEX_COUNT; i++)
    {
        VK_CHECK(vkCreateImage(VKRL.device,
            &(VkImageCreateInfo){
                VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                .imageType     = VK_IMAGE_TYPE_2D,
                .format        = VKRL.depthFormat,
                .extent        = { extent.width, extent.height, 1 },
                .mipLevels     = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
                .tiling        = VK_IMAGE_TILING_OPTIMAL,
                .usage         = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            }, VK_ALLOC, &VKRL.depthImage[i]));

        VkMemoryRequirements dreq;
        vkGetImageMemoryRequirements(VKRL.device, VKRL.depthImage[i], &dreq);
        VK_CHECK(vkAllocateMemory(VKRL.device,
            &(VkMemoryAllocateInfo){
                VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                .allocationSize  = dreq.size,
                .memoryTypeIndex = vkFindMemoryType(dreq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
            }, VK_ALLOC, &VKRL.depthMemory[i]));
        VK_CHECK(vkBindImageMemory(VKRL.device, VKRL.depthImage[i], VKRL.depthMemory[i], 0));

        VK_CHECK(vkCreateImageView(VKRL.device,
            &(VkImageViewCreateInfo){
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image            = VKRL.depthImage[i],
                .viewType         = VK_IMAGE_VIEW_TYPE_2D,
                .format           = VKRL.depthFormat,
                .subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 },
            }, VK_ALLOC, &VKRL.depthView[i]));
    }

    TRACELOG(RL_LOG_INFO, "VKRL: swapchain created (%ux%u, %u images)", extent.width, extent.height, VKRL.swapchainImageCount);
}

// Begin a frame: acquire a swapchain image, open the command buffer, transition the image to
// COLOR_ATTACHMENT_OPTIMAL, and begin the dynamic-rendering scope with loadOp=CLEAR (the render
// batch flush records draws into this scope; rlvkPresent closes and presents it).
static void vkBeginFrame(void)
{
    if (VKRL.frameActive || !isGpuReady || !VKRL.swapchain) return;

    uint32_t fi = (uint32_t)(VKRL.frameCounter % VKRL_FRAME_INDEX_COUNT);
    vkWaitForFences(VKRL.device, 1, &VKRL.frameFences[fi], VK_TRUE, UINT64_MAX);

    uint32_t imageIndex = 0;
    VkResult acq = vk.AcquireNextImageKHR(VKRL.device, VKRL.swapchain, UINT64_MAX,
                       VKRL.acquireSemaphores[fi], VK_NULL_HANDLE, &imageIndex);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) return;    // TODO(vk): recreate swapchain on resize
    VKRL.currentImageIndex = imageIndex;

    vkResetFences(VKRL.device, 1, &VKRL.frameFences[fi]);

    VkCommandBuffer cb = VKRL.cmdBufs[fi];
    vk.ResetCommandBuffer(cb, 0);
    vk.BeginCommandBuffer(cb, &(VkCommandBufferBeginInfo){
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT });

    VKRL.arenaOffset[fi] = 0;   // reset this frame's bump arena (the frame fence gates reuse)

    // Make host writes to the persistent-mapped vertex buffers visible to the vertex shader (BDA reads)
    vk.CmdPipelineBarrier2(cb, &(VkDependencyInfo){
        VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .memoryBarrierCount = 1,
        .pMemoryBarriers = &(VkMemoryBarrier2){
            VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
            .srcStageMask  = VK_PIPELINE_STAGE_2_HOST_BIT,
            .srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT,
            .dstStageMask  = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT,
            .dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT,
        },
    });

    // Transition color -> COLOR_ATTACHMENT_OPTIMAL and depth -> DEPTH_ATTACHMENT_OPTIMAL (cleared each frame)
    vk.CmdPipelineBarrier2(cb, &(VkDependencyInfo){
        VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 2,
        .pImageMemoryBarriers = (VkImageMemoryBarrier2[]){
            {   VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                // srcStage matches the acquire-semaphore wait stage so the transition happens-after acquire
                .srcStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                .dstStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                .dstAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                .image            = VKRL.swapchainImages[imageIndex],
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
            },
            {   VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                .srcStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                .dstStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                .dstAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                .newLayout        = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                .image            = VKRL.depthImage[fi],
                .subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 },
            },
        },
    });

    vk.CmdBeginRendering(cb, &(VkRenderingInfo){
        VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea           = { { 0, 0 }, VKRL.swapchainExtent },
        .layerCount           = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments    = &(VkRenderingAttachmentInfo){
            VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView   = VKRL.swapchainViews[imageIndex],
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue  = { .color = { .float32 = {
                VKRL.State.clearR/255.0f, VKRL.State.clearG/255.0f,
                VKRL.State.clearB/255.0f, VKRL.State.clearA/255.0f } } },
        },
        .pDepthAttachment     = &(VkRenderingAttachmentInfo){
            VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView   = VKRL.depthView[fi],
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp     = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .clearValue  = { .depthStencil = { 1.0f, 0 } },
        },
    });

    VKRL.frameActive = true;
}

// Close the render scope, transition to PRESENT_SRC, submit and present. Called from the platform's
// SwapScreenBuffer. If nothing drew this frame, still present a cleared frame.
void rlvkPresent(void)
{
    if (!isGpuReady || !VKRL.swapchain) return;
    if (VKRL.frameConsumed) { VKRL.frameConsumed = false; VKRL.frameCounter++; return; }  // rlReadScreenPixels already presented
    if (!VKRL.frameActive) vkBeginFrame();
    if (!VKRL.frameActive) return;                  // acquire failed (e.g. out-of-date)

    uint32_t fi         = (uint32_t)(VKRL.frameCounter % VKRL_FRAME_INDEX_COUNT);
    uint32_t imageIndex = VKRL.currentImageIndex;
    VkCommandBuffer cb  = VKRL.cmdBufs[fi];

    vk.CmdEndRendering(cb);

    // COLOR_ATTACHMENT_OPTIMAL -> PRESENT_SRC
    vk.CmdPipelineBarrier2(cb, &(VkDependencyInfo){
        VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &(VkImageMemoryBarrier2){
            VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .srcAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .dstStageMask     = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
            .oldLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .newLayout        = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            .image            = VKRL.swapchainImages[imageIndex],
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        },
    });

    vk.EndCommandBuffer(cb);

    vk.QueueSubmit2(VKRL.graphicsQueue, 1, &(VkSubmitInfo2){
        VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount   = 1,
        .pWaitSemaphoreInfos      = &(VkSemaphoreSubmitInfo){
            VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = VKRL.acquireSemaphores[fi],
            .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT },
        .commandBufferInfoCount   = 1,
        .pCommandBufferInfos      = &(VkCommandBufferSubmitInfo){
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = cb },
        .signalSemaphoreInfoCount = 1,
        .pSignalSemaphoreInfos    = &(VkSemaphoreSubmitInfo){
            VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = VKRL.renderSemaphores[imageIndex],
            // Signal after all work (incl. the ->PRESENT_SRC transition) so the present waits for it
            .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT },
    }, VKRL.frameFences[fi]);

    vk.QueuePresentKHR(VKRL.graphicsQueue, &(VkPresentInfoKHR){
        VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores    = &VKRL.renderSemaphores[imageIndex],
        .swapchainCount     = 1,
        .pSwapchains        = &VKRL.swapchain,
        .pImageIndices      = &imageIndex,
    });

    VKRL.frameActive = false;
    VKRL.frameCounter++;
}

//----------------------------------------------------------------------------------
// Internal helpers — math & format mapping
//----------------------------------------------------------------------------------

static Matrix matrixIdentity(void)
{
    return (Matrix){ 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
}

static Matrix matrixMultiply(Matrix l, Matrix r)
{
    Matrix m;
    m.m0  = l.m0 *r.m0  + l.m1 *r.m4  + l.m2 *r.m8   + l.m3 *r.m12;
    m.m1  = l.m0 *r.m1  + l.m1 *r.m5  + l.m2 *r.m9   + l.m3 *r.m13;
    m.m2  = l.m0 *r.m2  + l.m1 *r.m6  + l.m2 *r.m10  + l.m3 *r.m14;
    m.m3  = l.m0 *r.m3  + l.m1 *r.m7  + l.m2 *r.m11  + l.m3 *r.m15;
    m.m4  = l.m4 *r.m0  + l.m5 *r.m4  + l.m6 *r.m8   + l.m7 *r.m12;
    m.m5  = l.m4 *r.m1  + l.m5 *r.m5  + l.m6 *r.m9   + l.m7 *r.m13;
    m.m6  = l.m4 *r.m2  + l.m5 *r.m6  + l.m6 *r.m10  + l.m7 *r.m14;
    m.m7  = l.m4 *r.m3  + l.m5 *r.m7  + l.m6 *r.m11  + l.m7 *r.m15;
    m.m8  = l.m8 *r.m0  + l.m9 *r.m4  + l.m10*r.m8   + l.m11*r.m12;
    m.m9  = l.m8 *r.m1  + l.m9 *r.m5  + l.m10*r.m9   + l.m11*r.m13;
    m.m10 = l.m8 *r.m2  + l.m9 *r.m6  + l.m10*r.m10  + l.m11*r.m14;
    m.m11 = l.m8 *r.m3  + l.m9 *r.m7  + l.m10*r.m11  + l.m11*r.m15;
    m.m12 = l.m12*r.m0  + l.m13*r.m4  + l.m14*r.m8   + l.m15*r.m12;
    m.m13 = l.m12*r.m1  + l.m13*r.m5  + l.m14*r.m9   + l.m15*r.m13;
    m.m14 = l.m12*r.m2  + l.m13*r.m6  + l.m14*r.m10  + l.m15*r.m14;
    m.m15 = l.m12*r.m3  + l.m13*r.m7  + l.m14*r.m11  + l.m15*r.m15;
    return m;
}

static Matrix matrixTranspose(Matrix m)
{
    return (Matrix){
        m.m0,  m.m4,  m.m8,  m.m12,
        m.m1,  m.m5,  m.m9,  m.m13,
        m.m2,  m.m6,  m.m10, m.m14,
        m.m3,  m.m7,  m.m11, m.m15
    };
}

static Matrix matrixInvert(Matrix m)
{
    float a00=m.m0, a01=m.m1, a02=m.m2, a03=m.m3;
    float a10=m.m4, a11=m.m5, a12=m.m6, a13=m.m7;
    float a20=m.m8, a21=m.m9, a22=m.m10, a23=m.m11;
    float a30=m.m12, a31=m.m13, a32=m.m14, a33=m.m15;
    float b00=a00*a11-a01*a10, b01=a00*a12-a02*a10, b02=a00*a13-a03*a10;
    float b03=a01*a12-a02*a11, b04=a01*a13-a03*a11, b05=a02*a13-a03*a12;
    float b06=a20*a31-a21*a30, b07=a20*a32-a22*a30, b08=a20*a33-a23*a30;
    float b09=a21*a32-a22*a31, b10=a21*a33-a23*a31, b11=a22*a33-a23*a32;
    float det = b00*b11 - b01*b10 + b02*b09 + b03*b08 - b04*b07 + b05*b06;
    if (fabsf(det) < 1e-8f) return matrixIdentity();
    float inv = 1.0f/det;
    Matrix r;
    r.m0 =( a11*b11-a12*b10+a13*b09)*inv;
    r.m1 =(-a01*b11+a02*b10-a03*b09)*inv;
    r.m2 =( a31*b05-a32*b04+a33*b03)*inv;
    r.m3 =(-a21*b05+a22*b04-a23*b03)*inv;
    r.m4 =(-a10*b11+a12*b08-a13*b07)*inv;
    r.m5 =( a00*b11-a02*b08+a03*b07)*inv;
    r.m6 =(-a30*b05+a32*b02-a33*b01)*inv;
    r.m7 =( a20*b05-a22*b02+a23*b01)*inv;
    r.m8 =( a10*b10-a11*b08+a13*b06)*inv;
    r.m9 =(-a00*b10+a01*b08-a03*b06)*inv;
    r.m10=( a30*b04-a31*b02+a33*b00)*inv;
    r.m11=(-a20*b04+a21*b02-a23*b00)*inv;
    r.m12=(-a10*b09+a11*b07-a12*b06)*inv;
    r.m13=( a00*b09-a01*b07+a02*b06)*inv;
    r.m14=(-a30*b03+a31*b01-a32*b00)*inv;
    r.m15=( a20*b03-a21*b01+a22*b00)*inv;
    return r;
}

static int vkPixelDataSize(int width, int height, int format)
{
    int bpp = 0;
    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:    bpp = 8;   break;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:     bpp = 16;  break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:       bpp = 24;  break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:
        case RL_PIXELFORMAT_UNCOMPRESSED_R32:          bpp = 32;  break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32:    bpp = 96;  break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32: bpp = 128; break;
        default: bpp = 32; break;
    }
    return (width*height*bpp)/8;
}

static VkFormat vkFormatFromRlFormat(int format)
{
    switch (format)
    {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:    return VK_FORMAT_R8_UNORM;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:   return VK_FORMAT_R8G8_UNORM;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:       return VK_FORMAT_R5G6B5_UNORM_PACK16;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:       return VK_FORMAT_R8G8B8_UNORM;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:     return VK_FORMAT_R5G5B5A1_UNORM_PACK16;
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:     return VK_FORMAT_R4G4B4A4_UNORM_PACK16;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:     return VK_FORMAT_R8G8B8A8_UNORM;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32:          return VK_FORMAT_R32_SFLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32:    return VK_FORMAT_R32G32B32_SFLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32: return VK_FORMAT_R32G32B32A32_SFLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R16:          return VK_FORMAT_R16_SFLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16:    return VK_FORMAT_R16G16B16_SFLOAT;
        case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16: return VK_FORMAT_R16G16B16A16_SFLOAT;
        case RL_PIXELFORMAT_COMPRESSED_DXT1_RGB:       return VK_FORMAT_BC1_RGB_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_DXT1_RGBA:      return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_DXT3_RGBA:      return VK_FORMAT_BC2_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_DXT5_RGBA:      return VK_FORMAT_BC3_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_ETC1_RGB:
        case RL_PIXELFORMAT_COMPRESSED_ETC2_RGB:       return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_ETC2_EAC_RGBA:  return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_ASTC_4x4_RGBA:  return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
        case RL_PIXELFORMAT_COMPRESSED_ASTC_8x8_RGBA:  return VK_FORMAT_ASTC_8x8_UNORM_BLOCK;
        default: return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

#endif // RLVK_IMPLEMENTATION
