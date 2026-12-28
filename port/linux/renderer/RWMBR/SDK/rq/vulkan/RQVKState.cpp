// PC: the Vulkan backend's render states (#4687), rq/es2/RQES2State.cpp's commands: GL's state kept as GL has it, and
// at each draw the pipeline for the shader, the vertex layout, the topology, the blend and the target's attachments
// (made once, then cached), with the rest (depth, stencil, culling, winding, depth bias, viewport, scissor) as
// Vulkan 1.3's dynamic state
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "RQVK.h"
#include "../../../../../platform/portlog.h"  // PortLog: the ports' log, written by its own thread (#5733)

// defined in rq/RenderQueue.cpp
unsigned long long RQ_Nanoseconds();

namespace {

// GL's state, as RQES2State.cpp sets it, from GL's defaults
struct GLState
{
    bool blend = false;
    VkBlendFactor src = VK_BLEND_FACTOR_ONE, dst = VK_BLEND_FACTOR_ZERO;
    VkBlendFactor srcAlpha = VK_BLEND_FACTOR_ONE, dstAlpha = VK_BLEND_FACTOR_ZERO;
    // rqColorWriteMask's channels: D3D9's bits are Vulkan's (red 1, green 2, blue 4, alpha 8)
    VkColorComponentFlags colorWriteMask = 0xf;
    bool alphaToCoverage = false;  // #5749: rqAlphaToCoverage
    bool depthTest = false, depthWrite = true;
    VkCompareOp depthOp = VK_COMPARE_OP_LESS;
    bool stencil = false;
    VkCompareOp stencilOp = VK_COMPARE_OP_ALWAYS;
    uint32_t stencilRef = 0, stencilMask = 0xffffffff, stencilWriteMask = 0xffffffff;
    VkStencilOp fail = VK_STENCIL_OP_KEEP, depthFail = VK_STENCIL_OP_KEEP, pass = VK_STENCIL_OP_KEEP;
    bool cullEnabled = false, cullDisabled = false;
    RQCullMode cullMode = RCM_None;
    RQWindingOrder winding = WO_CCW;
    bool depthBias = false;
    int viewport[4] = {0, 0, 640, 480};
    bool scissor = false;
    int scissorRect[4] = {0, 0, 0, 0};
};

GLState state;
bool dynamicDirty = true;
VkPipeline boundPipeline;
std::map<std::string, VkPipeline> pipelines;

VkBlendFactor FactorFromRQ(RQBlendFactor factor)
{
    switch (factor)
    {
    case RBF_Zero:
        return VK_BLEND_FACTOR_ZERO;
    case RBF_One:
        return VK_BLEND_FACTOR_ONE;
    case RBF_SrcColor:
        return VK_BLEND_FACTOR_SRC_COLOR;
    case RBF_InvSrcColor:
        return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case RBF_SrcAlpha:
        return VK_BLEND_FACTOR_SRC_ALPHA;
    case RBF_InvSrcAlpha:
        return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case RBF_DstAlpha:
        return VK_BLEND_FACTOR_DST_ALPHA;
    case RBF_InvDstAlpha:
        return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case RBF_DstColor:
        return VK_BLEND_FACTOR_DST_COLOR;
    case RBF_InvDstColor:
        return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    }
    return VK_BLEND_FACTOR_ZERO;
}

VkCompareOp CompareFromRQ(RQDepthFunc func)
{
    switch (func)
    {
    case RDF_Never:
        return VK_COMPARE_OP_NEVER;
    case RDF_Less:
        return VK_COMPARE_OP_LESS;
    case RDF_Equal:
        return VK_COMPARE_OP_EQUAL;
    case RDF_LEqual:
        return VK_COMPARE_OP_LESS_OR_EQUAL;
    case RDF_Greater:
        return VK_COMPARE_OP_GREATER;
    case RDF_NEqual:
        return VK_COMPARE_OP_NOT_EQUAL;
    case RDF_GEqual:
        return VK_COMPARE_OP_GREATER_OR_EQUAL;
    case RDF_Always:
        return VK_COMPARE_OP_ALWAYS;
    }
    return VK_COMPARE_OP_ALWAYS;
}

VkStencilOp StencilOpFromRQ(RQStencilOp op)
{
    switch (op)
    {
    case RSO_Keep:
        return VK_STENCIL_OP_KEEP;
    case RSO_Zero:
        return VK_STENCIL_OP_ZERO;
    case RSO_Replace:
        return VK_STENCIL_OP_REPLACE;
    case RSO_IncrSat:
        return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case RSO_DecrSat:
        return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case RSO_Invert:
        return VK_STENCIL_OP_INVERT;
    case RSO_Incr:
        return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case RSO_Decr:
        return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    }
    return VK_STENCIL_OP_KEEP;
}

// what a pipeline is made of apart from its shader: its key's and MakePipeline's, so a pipeline can be made away from
// the draw (the warm-up's, below)
struct PipelineState
{
    VkPrimitiveTopology topology;
    bool hasDepth;
    VkSampleCountFlagBits samples;
    VkFormat colorFormat;  // the attachment's: Smooth Gradients' 16 bits (#5614) or PC's 8 (vk::ColourFormat)
    bool blend;
    VkBlendFactor src, dst, srcAlpha, dstAlpha;
    VkColorComponentFlags colorWriteMask;
    bool alphaToCoverage;  // #5749: with more than one sample only
    VkFormat formats[VAT_MAX];
    uint32_t strides[VAT_MAX];
};

// the pipelines' map's key: the shader's (its modules', RQVKShader.cpp's id), then the state
std::string PipelineKey(unsigned shaderId, const PipelineState &st)
{
    std::string key;
    key.reserve(64);
    key.append((const char *)&shaderId, sizeof(shaderId));
    key.append((const char *)&st.topology, sizeof(st.topology));
    key.push_back((char)st.hasDepth);
    key.push_back((char)st.samples);
    key.append((const char *)&st.colorFormat, sizeof(st.colorFormat));
    key.push_back((char)st.blend);
    if (st.blend)
    {
        key.push_back((char)st.src);
        key.push_back((char)st.dst);
        key.push_back((char)st.srcAlpha);
        key.push_back((char)st.dstAlpha);
    }
    key.push_back((char)st.colorWriteMask);
    key.push_back((char)st.alphaToCoverage);
    for (int i = 0; i < VAT_MAX; i++)
    {
        key.append((const char *)&st.formats[i], sizeof(st.formats[i]));
        if (st.formats[i] != VK_FORMAT_UNDEFINED)
            key.append((const char *)&st.strides[i], sizeof(st.strides[i]));
    }
    return key;
}

// #5827: the pipelines the draws found lately, by their shader and state, so that a draw whose pipeline is one of them
// doesn't build its key (a string of some 70 bytes, made on the heap) and look it up in the map (string compares at
// each of its levels). Over a city in clear weather with DrawDistanceToFog (#5729) a frame draws 2,000-odd entities one
// by one, and those keys and lookups were a fifth of the render queue's thread, the frame's critical path then (the
// main thread waited for it). A slot is the hash of the shader and the state; an entry is used only when both are the
// same (byte for byte: the state is cleared before it's filled), and the cache is emptied whenever the map's pipeline
// for a key is replaced (WarmDrain), so a draw binds the pipeline the map has, as before
struct DrawPipelineEntry
{
    unsigned shaderId;
    PipelineState st;
    VkPipeline pipeline;  // VK_NULL_HANDLE: empty
};
const unsigned kDrawPipelineSlots = 64;
DrawPipelineEntry drawPipelines[kDrawPipelineSlots];

void ClearDrawPipelines()
{
    for (unsigned i = 0; i < kDrawPipelineSlots; i++)
        drawPipelines[i].pipeline = VK_NULL_HANDLE;
}

DrawPipelineEntry &DrawPipelineSlot(unsigned shaderId, const PipelineState &st)
{
    // FNV-1a over the shader's id and the state's bytes
    unsigned hash = 2166136261u;
    const unsigned char *bytes = (const unsigned char *)&shaderId;
    for (size_t i = 0; i < sizeof(shaderId); i++)
        hash = (hash ^ bytes[i]) * 16777619u;
    bytes = (const unsigned char *)&st;
    for (size_t i = 0; i < sizeof(st); i++)
        hash = (hash ^ bytes[i]) * 16777619u;
    return drawPipelines[(hash ^ (hash >> 16)) % kDrawPipelineSlots];
}

// a pipeline's create info and the states it points at, for a state (FillParts), filled in place: a whole pipeline's
// (MakePipeline), or a part's (MakeLibrary, #5785)
struct PipelineParts
{
    VkPipelineShaderStageCreateInfo stages[2];
    VkVertexInputBindingDescription bindings[VAT_MAX];
    VkVertexInputAttributeDescription attributes[VAT_MAX];
    VkPipelineVertexInputStateCreateInfo input;
    VkPipelineInputAssemblyStateCreateInfo assembly;
    VkPipelineViewportStateCreateInfo viewport;
    VkPipelineRasterizationStateCreateInfo raster;
    VkPipelineMultisampleStateCreateInfo multisample;
    VkPipelineDepthStencilStateCreateInfo depth;
    VkPipelineColorBlendAttachmentState attachment;
    VkPipelineColorBlendStateCreateInfo blend;
    VkPipelineDynamicStateCreateInfo dynamic;
    VkFormat colorFormat;
    VkPipelineRenderingCreateInfo rendering;
    VkGraphicsPipelineCreateInfo info;
};

// the dynamic states: a whole pipeline's (in main's order, which the driver's cache keys on), and those of the parts
// they belong to (VK_EXT_graphics_pipeline_library's, #5785): the pre-rasterization shaders' and the fragment shader's
const VkDynamicState kDynamics[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                    VK_DYNAMIC_STATE_SCISSOR,
                                    VK_DYNAMIC_STATE_DEPTH_BIAS,
                                    VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
                                    VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
                                    VK_DYNAMIC_STATE_STENCIL_REFERENCE,
                                    VK_DYNAMIC_STATE_CULL_MODE,
                                    VK_DYNAMIC_STATE_FRONT_FACE,
                                    VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                                    VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
                                    VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
                                    VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
                                    VK_DYNAMIC_STATE_STENCIL_OP,
                                    VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE};
const VkDynamicState kPreRasterDynamics[] = {VK_DYNAMIC_STATE_VIEWPORT,  VK_DYNAMIC_STATE_SCISSOR,
                                             VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_CULL_MODE,
                                             VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE};
const VkDynamicState kFragmentDynamics[] = {
    VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE,
    VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,    VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
    VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,  VK_DYNAMIC_STATE_STENCIL_OP};
const uint32_t kDynamicCount = sizeof(kDynamics) / sizeof(kDynamics[0]);

// reads nothing of the render queue's thread's (the device's handles only), so the warm-up's thread fills them too
void FillParts(PipelineParts &p, VkShaderModule vertexModule, VkShaderModule pixelModule, const PipelineState &st)
{
    memset(&p, 0, sizeof(p));
    p.stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    p.stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    p.stages[0].module = vertexModule;
    p.stages[0].pName = "main";
    p.stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    p.stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    p.stages[1].module = pixelModule;
    p.stages[1].pName = "main";
    // each attribute its own binding: the draw binds each at its buffer and offset (a disabled one the shader reads
    // at a constant, with no stride)
    uint32_t count = 0;
    for (uint32_t i = 0; i < VAT_MAX; i++)
    {
        if (st.formats[i] == VK_FORMAT_UNDEFINED)
            continue;
        p.bindings[count].binding = i;
        p.bindings[count].stride = st.strides[i];
        p.bindings[count].inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        p.attributes[count].location = i;
        p.attributes[count].binding = i;
        p.attributes[count].format = st.formats[i];
        p.attributes[count].offset = 0;
        count++;
    }
    p.input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    p.input.vertexBindingDescriptionCount = count;
    p.input.pVertexBindingDescriptions = p.bindings;
    p.input.vertexAttributeDescriptionCount = count;
    p.input.pVertexAttributeDescriptions = p.attributes;
    p.assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    p.assembly.topology = st.topology;
    p.viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    p.viewport.viewportCount = 1;
    p.viewport.scissorCount = 1;
    p.raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    p.raster.polygonMode = VK_POLYGON_MODE_FILL;
    p.raster.lineWidth = 1.0f;
    p.multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    p.multisample.rasterizationSamples = st.samples;
    p.multisample.alphaToCoverageEnable = st.alphaToCoverage && st.samples != VK_SAMPLE_COUNT_1_BIT;
    p.depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    p.attachment.blendEnable = st.blend;
    p.attachment.srcColorBlendFactor = st.src;
    p.attachment.dstColorBlendFactor = st.dst;
    p.attachment.colorBlendOp = VK_BLEND_OP_ADD;
    p.attachment.srcAlphaBlendFactor = st.srcAlpha;
    p.attachment.dstAlphaBlendFactor = st.dstAlpha;
    p.attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    p.attachment.colorWriteMask = st.colorWriteMask;
    p.blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    p.blend.attachmentCount = 1;
    p.blend.pAttachments = &p.attachment;
    p.dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    p.dynamic.dynamicStateCount = kDynamicCount;
    p.dynamic.pDynamicStates = kDynamics;
    p.colorFormat = st.colorFormat;
    p.rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    p.rendering.colorAttachmentCount = 1;
    p.rendering.pColorAttachmentFormats = &p.colorFormat;
    p.rendering.depthAttachmentFormat = st.hasDepth ? vk::depthFormat : VK_FORMAT_UNDEFINED;
    p.rendering.stencilAttachmentFormat = st.hasDepth ? vk::depthFormat : VK_FORMAT_UNDEFINED;
    p.info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    p.info.pNext = &p.rendering;
    p.info.stageCount = 2;
    p.info.pStages = p.stages;
    p.info.pVertexInputState = &p.input;
    p.info.pInputAssemblyState = &p.assembly;
    p.info.pViewportState = &p.viewport;
    p.info.pRasterizationState = &p.raster;
    p.info.pMultisampleState = &p.multisample;
    p.info.pDepthStencilState = &p.depth;
    p.info.pColorBlendState = &p.blend;
    p.info.pDynamicState = &p.dynamic;
    p.info.layout = vk::pipelineLayout;
}

VkPipeline MakePipeline(VkShaderModule vertexModule, VkShaderModule pixelModule, unsigned shaderId,
                        const PipelineState &st)
{
    PipelineParts p;
    FillParts(p, vertexModule, pixelModule, st);
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(vk::device, vk::pipelineCache, 1, &p.info, NULL, &pipeline) != VK_SUCCESS)
    {
        PortLogWarn("renderer: Vulkan: a pipeline of shader %u doesn't build\n", shaderId);
        pipeline = VK_NULL_HANDLE;
    }
    return pipeline;
}

// ---- pipelines linked from their parts (#5785, VK_EXT_graphics_pipeline_library) ----
//
// Where the device has the extension with fast linking (vk::pipelineLibrary), the warm-up's thread also makes each
// shader's parts: its vertex shader's (the pre-rasterization shaders) and its pixel shader's (the fragment shader, for
// the samples, alpha to coverage and depth it's drawn with), the shaders' compiles that make a pipeline slow. A draw
// whose whole pipeline isn't made yet then links one from those parts and two without shaders (the vertex input's
// and the fragment output's, quick to make where they're met), in a fraction of a millisecond, and the warm-up's
// thread makes the whole one, which takes its place when it's done (a linked pipeline may run a little slower on the
// GPU: the stages aren't optimised together)

enum LibraryPart
{
    LIBRARY_INPUT,
    LIBRARY_PRERASTER,
    LIBRARY_FRAGMENT,
    LIBRARY_OUTPUT,
    LIBRARY_NONE,  // a whole pipeline's job
};

// a part's key, in the warm-up's set of queued keys and its parts' map: what the part is made of
std::string LibraryKey(LibraryPart part, VkShaderModule vertexModule, VkShaderModule pixelModule,
                       const PipelineState &st)
{
    std::string key("lib");
    key.push_back((char)part);
    switch (part)
    {
    case LIBRARY_INPUT:
        key.append((const char *)&st.topology, sizeof(st.topology));
        for (int i = 0; i < VAT_MAX; i++)
        {
            key.append((const char *)&st.formats[i], sizeof(st.formats[i]));
            if (st.formats[i] != VK_FORMAT_UNDEFINED)
                key.append((const char *)&st.strides[i], sizeof(st.strides[i]));
        }
        break;
    case LIBRARY_PRERASTER:
        key.append((const char *)&vertexModule, sizeof(vertexModule));
        break;
    case LIBRARY_FRAGMENT:
        key.append((const char *)&pixelModule, sizeof(pixelModule));
        key.push_back((char)st.samples);
        key.push_back((char)(st.alphaToCoverage && st.samples != VK_SAMPLE_COUNT_1_BIT));
        key.push_back((char)st.hasDepth);
        break;
    default:
        key.push_back((char)st.samples);
        key.push_back((char)(st.alphaToCoverage && st.samples != VK_SAMPLE_COUNT_1_BIT));
        key.push_back((char)st.hasDepth);
        key.append((const char *)&st.colorFormat, sizeof(st.colorFormat));
        key.push_back((char)st.blend);
        if (st.blend)
        {
            key.push_back((char)st.src);
            key.push_back((char)st.dst);
            key.push_back((char)st.srcAlpha);
            key.push_back((char)st.dstAlpha);
        }
        key.push_back((char)st.colorWriteMask);
        break;
    }
    return key;
}

// a part of a pipeline, for linking (the warm-up's thread's, or a draw's for the parts without shaders)
VkPipeline MakeLibrary(LibraryPart part, VkShaderModule vertexModule, VkShaderModule pixelModule,
                       const PipelineState &st)
{
    PipelineParts p;
    FillParts(p, vertexModule, pixelModule, st);
    VkGraphicsPipelineLibraryCreateInfoEXT library = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT};
    library.pNext = &p.rendering;
    p.info.pNext = &library;
    p.info.flags = VK_PIPELINE_CREATE_LIBRARY_BIT_KHR;
    // each part with its own states only
    p.info.stageCount = 0;
    p.info.pStages = NULL;
    p.info.pVertexInputState = NULL;
    p.info.pInputAssemblyState = NULL;
    p.info.pViewportState = NULL;
    p.info.pRasterizationState = NULL;
    p.info.pMultisampleState = NULL;
    p.info.pDepthStencilState = NULL;
    p.info.pColorBlendState = NULL;
    p.info.pDynamicState = NULL;
    p.info.layout = VK_NULL_HANDLE;
    switch (part)
    {
    case LIBRARY_INPUT:
        library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT;
        p.info.pVertexInputState = &p.input;
        p.info.pInputAssemblyState = &p.assembly;
        break;
    case LIBRARY_PRERASTER:
        library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT;
        p.info.stageCount = 1;
        p.info.pStages = &p.stages[0];
        p.info.pViewportState = &p.viewport;
        p.info.pRasterizationState = &p.raster;
        p.dynamic.dynamicStateCount = sizeof(kPreRasterDynamics) / sizeof(kPreRasterDynamics[0]);
        p.dynamic.pDynamicStates = kPreRasterDynamics;
        p.info.pDynamicState = &p.dynamic;
        p.info.layout = vk::pipelineLayout;
        break;
    case LIBRARY_FRAGMENT:
        library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT;
        p.info.stageCount = 1;
        p.info.pStages = &p.stages[1];
        p.info.pMultisampleState = &p.multisample;
        p.info.pDepthStencilState = &p.depth;
        p.dynamic.dynamicStateCount = sizeof(kFragmentDynamics) / sizeof(kFragmentDynamics[0]);
        p.dynamic.pDynamicStates = kFragmentDynamics;
        p.info.pDynamicState = &p.dynamic;
        p.info.layout = vk::pipelineLayout;
        break;
    default:
        library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT;
        p.info.pMultisampleState = &p.multisample;
        p.info.pColorBlendState = &p.blend;
        break;
    }
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(vk::device, vk::pipelineCache, 1, &p.info, NULL, &pipeline) != VK_SUCCESS)
        pipeline = VK_NULL_HANDLE;
    return pipeline;
}

// a pipeline linked from its four parts, without the optimisation across them (fast linking)
VkPipeline LinkPipeline(const VkPipeline *parts)
{
    VkPipelineLibraryCreateInfoKHR libraries = {VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR};
    libraries.libraryCount = 4;
    libraries.pLibraries = parts;
    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &libraries;
    info.layout = vk::pipelineLayout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(vk::device, vk::pipelineCache, 1, &info, NULL, &pipeline) != VK_SUCCESS)
        pipeline = VK_NULL_HANDLE;
    return pipeline;
}

// ---- the pipelines made before play (#4427, pipeA) ----
//
// A pipeline was made at the first draw that needed it, on the render queue's thread: on a cold start (an empty
// VkPipelineCache: the first start, or one after a driver update) 3-9 ms each on RADV, in bunches where the game first
// meets a kind of scene, frames of 25-53 ms in play and 100 ms on its first frame. So each pipeline the draws make is
// noted in the cache folder's list (RQVKCache.cpp's CacheNotePipeline: its shader's flags and modules' SPIR-V keys and
// PipelineState, in words that don't change between starts), and when a shader is built (rqBuildShader, which the
// shader list's prebuild runs for every set as the renderer opens: gl2toes2/ImplShaderCache.cpp) the list's pipelines
// of that shader, and the compiled-in ones (RQVKPipelineDefaults.h, a play-through's), are made by a thread of their
// own. Vulkan lets any thread make pipelines, with the same pipeline cache (it's synchronised inside); the thread
// touches nothing else of the backend's. Its pipelines are taken into the map by the render queue's thread, at a draw
// whose pipeline isn't in it (a draw that comes before its pipeline is ready makes its own, as before: the second one
// made is destroyed unused) and when the cache is saved. A list entry whose shader is another sample count's back
// buffer is left out. $GTASA_PORT_VULKAN_CACHE=0 turns the list off with the caches.

struct WarmJob
{
    std::string key;
    VkShaderModule vertexModule, pixelModule;
    unsigned shaderId;
    PipelineState st;
    LibraryPart part;  // a part's (#5785), or LIBRARY_NONE: the whole pipeline
};

// what the thread shares, made once and never destroyed: an exit() without the renderer's shutdown (the thread then
// still waits on the condition) runs the static destructors, and a condition variable destroyed under its waiter hangs
// the exit (seen: a run's exit(0) waited until it was killed)
struct WarmShared
{
    std::mutex mutex;
    std::condition_variable wake;
    // to make, last first (#5785): a draw's first, then the parts (with them a draw links what isn't made yet), then
    // the whole pipelines
    std::vector<WarmJob> urgent, parts, jobs;
    std::vector<std::pair<std::string, VkPipeline> > made;  // made, for the map
    std::set<std::string> done;  // the keys made, so a job queued again for a draw (WarmForDraw) is made once
    std::map<std::string, VkPipeline> libraries;  // the parts made (#5785), by LibraryKey; never destroyed
    bool stop;
    unsigned count;  // made by the thread (the stats' line), and its time
    unsigned long long ns;
    WarmShared() : stop(false), count(0), ns(0) {}
};
WarmShared &warm = *new WarmShared;
std::thread *warmThread;
std::set<std::string> warmQueued;  // the render queue's thread's: the keys queued, never queued twice
unsigned warmJobsQueued;  // and how many ($GTASA_PORT_VULKAN_STATS)
std::set<std::string> linkedPipelines;  // PC (#5785): the map's pipelines that draws linked from parts

void WarmThread()
{
    std::unique_lock<std::mutex> lock(warm.mutex);
    while (true)
    {
        while (!warm.stop && warm.urgent.empty() && warm.parts.empty() && warm.jobs.empty())
            warm.wake.wait(lock);
        if (warm.stop)
            return;
        std::vector<WarmJob> &from = !warm.urgent.empty() ? warm.urgent : !warm.parts.empty() ? warm.parts : warm.jobs;
        WarmJob job = from.back();
        from.pop_back();
        if (!warm.done.insert(job.key).second)
            continue;
        lock.unlock();
        unsigned long long start = RQ_Nanoseconds();
        VkPipeline pipeline = job.part == LIBRARY_NONE
                                  ? MakePipeline(job.vertexModule, job.pixelModule, job.shaderId, job.st)
                                  : MakeLibrary(job.part, job.vertexModule, job.pixelModule, job.st);
        unsigned long long took = RQ_Nanoseconds() - start;
        lock.lock();
        warm.count++;
        warm.ns += took;
        if (pipeline && job.part != LIBRARY_NONE)
            warm.libraries[job.key] = pipeline;
        else if (pipeline)
            warm.made.push_back(std::make_pair(job.key, pipeline));
    }
}

// a pipeline list's entry: "flags vertex-key pixel-key topology depth samples blend src dst src-alpha dst-alpha mask",
// then each attribute's "format:stride"
struct PipelineEntry
{
    unsigned flags;
    unsigned long long vertexKey, pixelKey;
    PipelineState st;
};

// the vertex formats BindForDraw gives an attribute (RQVKBuffer.cpp's AttributeFormat, and a disabled one's constant)
bool VertexFormat(int format)
{
    static const VkFormat formats[] = {
        VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT,
        VK_FORMAT_R8_SSCALED, VK_FORMAT_R8G8_SSCALED, VK_FORMAT_R8G8B8_SSCALED, VK_FORMAT_R8G8B8A8_SSCALED,
        VK_FORMAT_R8_SNORM, VK_FORMAT_R8G8_SNORM, VK_FORMAT_R8G8B8_SNORM, VK_FORMAT_R8G8B8A8_SNORM,
        VK_FORMAT_R8_USCALED, VK_FORMAT_R8G8_USCALED, VK_FORMAT_R8G8B8_USCALED, VK_FORMAT_R8G8B8A8_USCALED,
        VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM,
        VK_FORMAT_R16_SSCALED, VK_FORMAT_R16G16_SSCALED, VK_FORMAT_R16G16B16_SSCALED, VK_FORMAT_R16G16B16A16_SSCALED,
        VK_FORMAT_R16_SNORM, VK_FORMAT_R16G16_SNORM, VK_FORMAT_R16G16B16_SNORM, VK_FORMAT_R16G16B16A16_SNORM,
        VK_FORMAT_R16_USCALED, VK_FORMAT_R16G16_USCALED, VK_FORMAT_R16G16B16_USCALED, VK_FORMAT_R16G16B16A16_USCALED,
        VK_FORMAT_R16_UNORM, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16B16_UNORM, VK_FORMAT_R16G16B16A16_UNORM};
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
        if (format == (int)formats[i])
            return true;
    return false;
}

// a line of the list, with only the values EntryText can write (fuzzA, #4427: a damaged line's went into
// vkCreateGraphicsPipelines unchecked); false for anything else
bool ParseEntry(const char *line, PipelineEntry &entry)
{
    unsigned topology, depth, samples, blend, src, dst, srcAlpha, dstAlpha, mask;
    int used = 0;
    if (sscanf(line, "%8x %16llx %16llx %u %u %u %u %u %u %u %u %u%n", &entry.flags, &entry.vertexKey, &entry.pixelKey,
               &topology, &depth, &samples, &blend, &src, &dst, &srcAlpha, &dstAlpha, &mask, &used) != 12)
        return false;
    line += used;
    // RQVKBuffer.cpp's topologies; PC's Antialiasing's sample counts; FactorFromRQ's factors, ZERO to
    // ONE_MINUS_DST_ALPHA; rqColorWriteMask's four bits, and 0x10 for alpha to coverage (#5749)
    if (topology < VK_PRIMITIVE_TOPOLOGY_LINE_LIST || topology > VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN || depth > 1 ||
        blend > 1 || samples < VK_SAMPLE_COUNT_1_BIT || samples > VK_SAMPLE_COUNT_64_BIT || (samples & (samples - 1)) ||
        src > VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA || dst > VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA ||
        srcAlpha > VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA || dstAlpha > VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA || mask > 0x1f)
        return false;
    entry.st.topology = (VkPrimitiveTopology)topology;
    entry.st.hasDepth = depth != 0;
    entry.st.samples = (VkSampleCountFlagBits)samples;
    entry.st.colorFormat = VK_FORMAT_R8G8B8A8_UNORM;  // not in the list: Warm makes it the targets' at the time
    entry.st.blend = blend != 0;
    entry.st.src = (VkBlendFactor)src;
    entry.st.dst = (VkBlendFactor)dst;
    entry.st.srcAlpha = (VkBlendFactor)srcAlpha;
    entry.st.dstAlpha = (VkBlendFactor)dstAlpha;
    entry.st.colorWriteMask = mask & 0xf;
    entry.st.alphaToCoverage = (mask & 0x10) != 0;
    for (int i = 0; i < VAT_MAX; i++)
    {
        int format;
        unsigned stride;
        if (sscanf(line, " %d:%u%n", &format, &stride, &used) != 2)
            return false;
        line += used;
        // an unused attribute's stride is 0; 2048 is every device's maxVertexInputBindingStride at least
        if (format == VK_FORMAT_UNDEFINED ? stride != 0 : !VertexFormat(format) || stride > 2048)
            return false;
        entry.st.formats[i] = (VkFormat)format;
        entry.st.strides[i] = stride;
    }
    return *line == '\0';
}

std::string EntryText(const VKShader *shader, const PipelineState &st)
{
    char text[512];
    int at = snprintf(text, sizeof(text), "%08x %016llx %016llx %u %u %u %u %u %u %u %u %u", shader->flags,
                      shader->vertexKey, shader->pixelKey, (unsigned)st.topology, (unsigned)st.hasDepth,
                      (unsigned)st.samples, (unsigned)st.blend, (unsigned)st.src, (unsigned)st.dst,
                      (unsigned)st.srcAlpha, (unsigned)st.dstAlpha,
                      (unsigned)st.colorWriteMask | (st.alphaToCoverage ? 0x10u : 0u));
    for (int i = 0; i < VAT_MAX && at > 0 && at < (int)sizeof(text); i++)
        at += snprintf(text + at, sizeof(text) - at, " %d:%u", (int)st.formats[i],
                       st.formats[i] == VK_FORMAT_UNDEFINED ? 0u : st.strides[i]);
    return text;
}

// the list's entries by shader: a builder's set by its flags (its sources may have changed since), a custom shader's
// (flags 0xffffffff, the post effects') by its modules' keys
bool entriesRead;
std::multimap<unsigned, PipelineEntry> entriesByFlags;
std::multimap<std::pair<unsigned long long, unsigned long long>, PipelineEntry> entriesByModules;

void ReadEntries()
{
    entriesRead = true;
    const std::vector<std::string> &lines = vk::CachePipelineList();
    for (size_t i = 0; i < lines.size(); i++)
    {
        PipelineEntry entry;
        if (!ParseEntry(lines[i].c_str(), entry))
            continue;
        if (entry.flags != 0xffffffff)
            entriesByFlags.insert(std::make_pair(entry.flags, entry));
        else
            entriesByModules.insert(std::make_pair(std::make_pair(entry.vertexKey, entry.pixelKey), entry));
    }
}

// whether this device reads the format from a vertex buffer (each asked once)
bool VertexBufferFormat(VkFormat format)
{
    static std::map<VkFormat, bool> known;
    std::map<VkFormat, bool>::iterator found = known.find(format);
    if (found != known.end())
        return found->second;
    VkFormatProperties properties;
    vkGetPhysicalDeviceFormatProperties(vk::physicalDevice, format, &properties);
    bool reads = (properties.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) != 0;
    known[format] = reads;
    return reads;
}

// the parts with shaders of a pipeline's job (#5785), queued once each, where pipelines are linked from parts
void WarmParts(const WarmJob &whole, std::vector<WarmJob> &jobs)
{
    if (!vk::pipelineLibrary)
        return;
    const LibraryPart parts[2] = {LIBRARY_PRERASTER, LIBRARY_FRAGMENT};
    for (int i = 0; i < 2; i++)
    {
        WarmJob job = whole;
        job.part = parts[i];
        job.key = LibraryKey(job.part, job.vertexModule, job.pixelModule, job.st);
        if (warmQueued.insert(job.key).second)
            jobs.push_back(job);
    }
}

// a built shader as the warm-up needs it (#5785): its modules (never destroyed before the device: RQVKDevice.cpp's
// Module) and what picks its list entries, so its pipelines can be made again for other targets after the VKShader is
// gone
struct WarmShader
{
    unsigned id, flags, attributeMask;
    unsigned long long vertexKey, pixelKey;
    VkShaderModule vertexModule, pixelModule;
};
std::map<unsigned, WarmShader> warmShaders;  // by id: every shader built, for WarmTargetsChanged

void Warm(const WarmShader *shader, const PipelineEntry &entry, bool targetsNow, std::vector<WarmJob> &jobs)
{
    WarmJob job;
    job.st = entry.st;
    // PC (#5785): an entry of more than one sample is a draw into the back buffer, made with the back buffer's samples
    // now (PC's Antialiasing, which may have changed since: the shaders' prebuild runs before the video mode, at one
    // sample); one sample is a render target's (or a back buffer's without antialiasing). Main left out the entries
    // of other counts than the back buffer's, so a list made with antialiasing made none of its back-buffer pipelines
    // at the start
    VkSampleCountFlagBits wantedSamples;
    VkFormat wantedFormat;
    vk::WantedTargets(wantedSamples, wantedFormat);
    if (job.st.samples != VK_SAMPLE_COUNT_1_BIT)
        job.st.samples = targetsNow ? vk::BackSamples() : wantedSamples;
    // a draw gives a format to the attributes the shader reads and to no other; and the list may be another device's,
    // whose formats this one may not read from a vertex buffer
    for (int i = 0; i < VAT_MAX; i++)
    {
        bool read = (shader->attributeMask & (1u << i)) != 0;
        if ((entry.st.formats[i] != VK_FORMAT_UNDEFINED) != read)
            return;
        if (read && !VertexBufferFormat(entry.st.formats[i]))
            return;
    }
    // the targets' colour format (Smooth Gradients', #5614): the list's entries are the same in both. PC (#5785): the
    // settings', before the back buffer has it (see above), else the targets' now
    job.st.colorFormat = targetsNow ? vk::ColourFormat() : wantedFormat;
    job.key = PipelineKey(shader->id, job.st);
    job.vertexModule = shader->vertexModule;
    job.pixelModule = shader->pixelModule;
    job.shaderId = shader->id;
    // the shader's parts first (#5785): a draw that comes before the whole pipeline links one from them
    WarmParts(job, jobs);
    if (pipelines.count(job.key) || !warmQueued.insert(job.key).second)
        return;
    job.part = LIBRARY_NONE;
    jobs.push_back(job);
}

void SetDynamicState(VkCommandBuffer cmd)
{
    unsigned width, height;
    vk::TargetSize(vk::currentTarget, width, height);
    VkViewport viewport = {(float)state.viewport[0], (float)state.viewport[1], (float)state.viewport[2],
                           (float)state.viewport[3], 0.0f, 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    // the scissor's rectangle, or the target's when it's off, inside the target
    int x0 = 0, y0 = 0, x1 = width, y1 = height;
    if (state.scissor)
    {
        x0 = state.scissorRect[0] > 0 ? state.scissorRect[0] : 0;
        y0 = state.scissorRect[1] > 0 ? state.scissorRect[1] : 0;
        x1 = state.scissorRect[0] + state.scissorRect[2];
        y1 = state.scissorRect[1] + state.scissorRect[3];
        if (x1 > (int)width)
            x1 = width;
        if (y1 > (int)height)
            y1 = height;
        if (x1 < x0)
            x1 = x0;
        if (y1 < y0)
            y1 = y0;
    }
    VkRect2D scissor = {{x0, y0}, {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)}};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    // glPolygonOffset(-0.15625, -0.015625) (RQES2Misc.cpp's rqInit): factor, then units
    vkCmdSetDepthBiasEnable(cmd, state.depthBias);
    vkCmdSetDepthBias(cmd, -0.015625f, 0.0f, -0.15625f);
    vkCmdSetDepthTestEnable(cmd, state.depthTest);
    vkCmdSetDepthWriteEnable(cmd, state.depthWrite);
    vkCmdSetDepthCompareOp(cmd, state.depthOp);
    vkCmdSetStencilTestEnable(cmd, state.stencil);
    vkCmdSetStencilOp(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, state.fail, state.pass, state.depthFail, state.stencilOp);
    vkCmdSetStencilCompareMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, state.stencilMask);
    vkCmdSetStencilWriteMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, state.stencilWriteMask);
    vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, state.stencilRef);
    // RQES2State.cpp's es2SetCull: on while the mode isn't RCM_None and rqDisableCull hasn't turned it off
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    if (state.cullMode != RCM_None && !state.cullDisabled)
    {
        switch (state.cullMode)
        {
        case RCM_Front:
            cull = VK_CULL_MODE_FRONT_BIT;
            break;
        case RCM_Back:
            cull = VK_CULL_MODE_BACK_BIT;
            break;
        case RCM_All:
            cull = VK_CULL_MODE_FRONT_AND_BACK;
            break;
        default:
            break;
        }
    }
    vkCmdSetCullMode(cmd, cull);
    // GL's counter-clockwise is Vulkan's clockwise here (RQVK.h: nothing is flipped)
    vkCmdSetFrontFace(cmd, state.winding == WO_CCW ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE);
}

}  // namespace

namespace vk {

bool PipelineEntryValid(const char *line)
{
    PipelineEntry entry;
    return ParseEntry(line, entry);
}

// jobs for the warm-up's thread, which makes them before those of their kind queued earlier, the first of them first
// (last first: a shader built later, in play, comes before the start's that are left). A draw's come before every
// other, and the parts before the whole pipelines (#5785)
void QueueJobs(const std::vector<WarmJob> &jobs, bool forDraw = false)
{
    if (jobs.empty())
        return;
    if (statsEnabled)
        warmJobsQueued += jobs.size();
    std::lock_guard<std::mutex> lock(warm.mutex);
    for (std::vector<WarmJob>::const_reverse_iterator i = jobs.rbegin(); i != jobs.rend(); ++i)
        (forDraw ? warm.urgent : i->part != LIBRARY_NONE ? warm.parts : warm.jobs).push_back(*i);
    if (!warmThread)
        warmThread = new std::thread(WarmThread);
    warm.wake.notify_one();
}

// the list's pipelines of a shader, for the targets as they are now (targetsNow) or as the settings want them
void WarmShaderNow(const WarmShader *shader, bool targetsNow)
{
    if (!entriesRead)
        ReadEntries();
    std::vector<WarmJob> jobs;
    if (shader->flags != 0xffffffff)
    {
        std::pair<std::multimap<unsigned, PipelineEntry>::iterator, std::multimap<unsigned, PipelineEntry>::iterator>
            range = entriesByFlags.equal_range(shader->flags);
        for (std::multimap<unsigned, PipelineEntry>::iterator i = range.first; i != range.second; ++i)
            Warm(shader, i->second, targetsNow, jobs);
    }
    else
    {
        typedef std::multimap<std::pair<unsigned long long, unsigned long long>, PipelineEntry> ByModules;
        std::pair<ByModules::iterator, ByModules::iterator> range =
            entriesByModules.equal_range(std::make_pair(shader->vertexKey, shader->pixelKey));
        for (ByModules::iterator i = range.first; i != range.second; ++i)
            Warm(shader, i->second, targetsNow, jobs);
    }
    QueueJobs(jobs);
}

void WarmPipelines(VKShader *shader)
{
    if (!shader->vertexModule || !shader->pixelModule)
        return;
    WarmShader &record = warmShaders[shader->id];
    record.id = shader->id;
    record.flags = shader->flags;
    record.attributeMask = shader->attributeMask;
    record.vertexKey = shader->vertexKey;
    record.pixelKey = shader->pixelKey;
    record.vertexModule = shader->vertexModule;
    record.pixelModule = shader->pixelModule;
    // the back buffer's targets when they differ from the settings' (a draw before the video mode's), and the
    // settings', which the thread makes first (last first)
    WarmShaderNow(&record, true);
    WarmShaderNow(&record, false);
    // and its parts (#5785) for the settings' back buffer and for a render target, whatever the lists hold, so a
    // draw of a state neither list has still links its pipeline
    if (vk::pipelineLibrary)
    {
        std::vector<WarmJob> jobs;
        WarmJob job;
        memset(&job.st, 0, sizeof(job.st));
        job.st.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        job.st.hasDepth = true;
        vk::WantedTargets(job.st.samples, job.st.colorFormat);
        job.vertexModule = record.vertexModule;
        job.pixelModule = record.pixelModule;
        job.shaderId = record.id;
        WarmParts(job, jobs);
        job.st.samples = VK_SAMPLE_COUNT_1_BIT;
        WarmParts(job, jobs);
        QueueJobs(jobs);
    }
}

// PC (#5785): a draw's pipeline that isn't made: linked from the shader's parts when they're made (the parts without
// shaders made here), else VK_NULL_HANDLE
VkPipeline LinkForDraw(VKShader *shader, const PipelineState &st)
{
    VkPipeline parts[4] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
    std::string keys[4];
    for (int i = 0; i < 4; i++)
        keys[i] = LibraryKey((LibraryPart)i, shader->vertexModule, shader->pixelModule, st);
    {
        std::lock_guard<std::mutex> lock(warm.mutex);
        for (int i = 0; i < 4; i++)
        {
            std::map<std::string, VkPipeline>::iterator found = warm.libraries.find(keys[i]);
            if (found != warm.libraries.end())
                parts[i] = found->second;
        }
    }
    if (!parts[LIBRARY_PRERASTER] || !parts[LIBRARY_FRAGMENT])
        return VK_NULL_HANDLE;
    const LibraryPart quick[2] = {LIBRARY_INPUT, LIBRARY_OUTPUT};
    for (int i = 0; i < 2; i++)
    {
        if (parts[quick[i]])
            continue;
        parts[quick[i]] = MakeLibrary(quick[i], shader->vertexModule, shader->pixelModule, st);
        if (!parts[quick[i]])
            return VK_NULL_HANDLE;
        std::lock_guard<std::mutex> lock(warm.mutex);
        warm.libraries[keys[quick[i]]] = parts[quick[i]];
        warm.done.insert(keys[quick[i]]);
    }
    return LinkPipeline(parts);
}

// PC (#5785): a draw's pipeline (and its parts) for the warm-up's thread, before everything queued, and in the list
// for the next start
void WarmForDraw(VKShader *shader, const PipelineState &st, const std::string &key)
{
    WarmJob job;
    job.st = st;
    job.key = key;
    job.vertexModule = shader->vertexModule;
    job.pixelModule = shader->pixelModule;
    job.shaderId = shader->id;
    std::vector<WarmJob> jobs;
    WarmParts(job, jobs);
    job.part = LIBRARY_NONE;
    warmQueued.insert(key);
    jobs.push_back(job);  // again if it's queued already: the thread makes it once (warm.done)
    QueueJobs(jobs, true);
}

// PC (#5785): the back buffer has other samples or the targets another colour format (MakeBackBuffer): every built
// shader's list pipelines made again for them. The shaders' prebuild runs as the renderer opens, at 640x480 with one
// sample and 8-bit targets, before the game's video mode, Antialiasing and Smooth Gradients' 16 bits: main made its
// pipelines for those only, and the draws then made theirs (a cold start: about 150, up to 67 ms a frame)
void WarmTargetsChanged()
{
    for (std::map<unsigned, WarmShader>::iterator i = warmShaders.begin(); i != warmShaders.end(); ++i)
        WarmShaderNow(&i->second, true);
}

void WarmDrain()
{
    std::vector<std::pair<std::string, VkPipeline> > made;
    {
        std::lock_guard<std::mutex> lock(warm.mutex);
        if (warm.made.empty())
            return;
        made.swap(warm.made);
    }
    for (size_t i = 0; i < made.size(); i++)
    {
        std::pair<std::map<std::string, VkPipeline>::iterator, bool> in = pipelines.insert(made[i]);
        if (in.second)
            continue;
        if (linkedPipelines.erase(made[i].first))
        {
            // PC (#5785): the whole pipeline in place of the one a draw linked, which a frame in flight may still
            // use
            VkPipeline linked = in.first->second;
            in.first->second = made[i].second;
            ClearDrawPipelines();  // #5827: no draw keeps the linked one
            Defer([linked]() { vkDestroyPipeline(device, linked, NULL); });
        }
        else
            vkDestroyPipeline(device, made[i].second, NULL);  // a draw made it first; this one was never bound
    }
    CachePipelineMade();
}

void WarmStop()
{
    if (!warmThread)
        return;
    {
        std::lock_guard<std::mutex> lock(warm.mutex);
        warm.stop = true;
        warm.urgent.clear();
        warm.parts.clear();
        warm.jobs.clear();
        warm.wake.notify_one();
    }
    warmThread->join();
    delete warmThread;
    warmThread = NULL;
    WarmDrain();
    if (statsEnabled)
        PortLogInfo("vkstats: %u pipelines made before their draws (%u queued), %.1f ms on the warm-up's thread\n",
                    warm.count, warmJobsQueued, warm.ns / 1e6);
}

void InvalidateState()
{
    dynamicDirty = true;
    boundPipeline = VK_NULL_HANDLE;
}

// PC (#5785): the keys of draws left out until their pipelines are made (noted once each); and whether every pipeline
// is made at its draw as main's were ($GTASA_PORT_VULKAN_WARM_AT_DRAW=1, a test's)
std::set<std::string> warmWaiting;
bool warmAtDraw = getenv("GTASA_PORT_VULKAN_WARM_AT_DRAW") && atoi(getenv("GTASA_PORT_VULKAN_WARM_AT_DRAW")) != 0;

bool PrepareDraw(VKShader *shader, VkPrimitiveTopology topology, const uint32_t *strides, const VkFormat *formats)
{
    if (!shader || !shader->vertexModule || !shader->pixelModule || state.viewport[2] <= 0 || state.viewport[3] <= 0)
        return false;
    VkCommandBuffer cmd = Cmd();
    bool hasDepth = TargetDepth(currentTarget) != NULL;
    // the back buffer's samples (PC's Antialiasing), a render target's one
    VkSampleCountFlagBits samples = currentTarget ? VK_SAMPLE_COUNT_1_BIT : BackSamples();
    PipelineState st;
    memset(&st, 0, sizeof(st));  // #5827: the padding too, for DrawPipelineSlot's hash and compare
    st.topology = topology;
    st.hasDepth = hasDepth;
    st.samples = samples;
    st.colorFormat = ColourFormat();
    st.blend = state.blend;
    st.src = state.src;
    st.dst = state.dst;
    st.srcAlpha = state.srcAlpha;
    st.dstAlpha = state.dstAlpha;
    st.colorWriteMask = state.colorWriteMask;
    st.alphaToCoverage = state.alphaToCoverage;
    for (int i = 0; i < VAT_MAX; i++)
    {
        st.formats[i] = formats[i];
        st.strides[i] = formats[i] == VK_FORMAT_UNDEFINED ? 0 : strides[i];
    }
    // #5827: a pipeline a draw found lately, else the map's (made or linked if it has none), as before
    DrawPipelineEntry &cached = DrawPipelineSlot(shader->id, st);
    VkPipeline pipeline;
    if (cached.pipeline && cached.shaderId == shader->id && memcmp(&cached.st, &st, sizeof(st)) == 0)
        pipeline = cached.pipeline;
    else
    {
        std::string key = PipelineKey(shader->id, st);
        std::map<std::string, VkPipeline>::iterator found = pipelines.find(key);
        if (found == pipelines.end())
        {
            // the warm-up thread's, if it has made it; else made here, and noted in the list for the next start
            WarmDrain();
            found = pipelines.find(key);
        }
        if (found == pipelines.end())
        {
            // PC (#5785): main made it here, the frame waiting for it (3-9 ms each on RADV without the driver's cache,
            // up to 67 ms frames). Now it's linked from the shader's parts where the device can (a fraction of a
            // millisecond) and made whole by the warm-up's thread; with no parts yet, a draw into the back buffer is
            // left out until the thread has made it (a frame or two: the back buffer is drawn again every frame), and
            // a render target's, which may be kept, still waits for its pipeline here
            unsigned long long start = RQ_Nanoseconds();
            bool warming = warmQueued.count(key) != 0;
            std::string entry = EntryText(shader, st);
            VkPipeline made = vk::pipelineLibrary ? LinkForDraw(shader, st) : VK_NULL_HANDLE;
            const char *how = "linked";
            if (made)
            {
                stats.pipelinesLinked++;
                linkedPipelines.insert(key);
                WarmForDraw(shader, st, key);
            }
            else if (!currentTarget && !warmAtDraw)
            {
                stats.drawsWaiting++;
                if (!warmWaiting.count(key))
                {
                    warmWaiting.insert(key);
                    WarmForDraw(shader, st, key);
                    CacheNotePipeline(entry);
                    if (statsEnabled)
                        PortLogInfo("vkstats: pipeline for a draw (%s): left to the warm-up's thread: %s\n",
                                    warming ? "warming" : "not listed", entry.c_str());
                }
                stats.pipelineNs += RQ_Nanoseconds() - start;
                return false;
            }
            else
            {
                made = MakePipeline(shader->vertexModule, shader->pixelModule, shader->id, st);
                stats.pipelines++;
                how = "made";
            }
            stats.pipelineNs += RQ_Nanoseconds() - start;
            CachePipelineMade();
            found = pipelines.insert(std::make_pair(key, made)).first;
            // $GTASA_PORT_VULKAN_STATS names each pipeline a draw linked or made, and why it wasn't there: the
            // warm-up's thread hadn't made it yet, or neither list has it
            if (statsEnabled)
                PortLogInfo("vkstats: pipeline %s at its draw (%s, %.2f ms): %s\n", how,
                            warming ? "warming" : "not listed", (RQ_Nanoseconds() - start) / 1e6, entry.c_str());
            CacheNotePipeline(entry);
        }
        pipeline = found->second;
        if (!pipeline)
            return false;
        cached.shaderId = shader->id;
        memcpy(&cached.st, &st, sizeof(st));
        cached.pipeline = pipeline;
    }
    if (pipeline != boundPipeline)
    {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        boundPipeline = pipeline;
    }
    if (dynamicDirty)
    {
        SetDynamicState(cmd);
        dynamicDirty = false;
    }

    // the shader's uniforms (copied into the frame's ring when they've changed) and its textures
    VkDescriptorBufferInfo uniforms = {};
    VkDescriptorImageInfo images[3];
    VkWriteDescriptorSet writes[4];
    uint32_t numWrites = 0;
    if (!shader->block.empty())
    {
        if (shader->blockDirty || shader->blockFrame != vkFrameSerial)
        {
            VKSlice slice = Allocate(shader->block.size(), properties.limits.minUniformBufferOffsetAlignment);
            memcpy(slice.mapped, Data(shader->block), shader->block.size());
            shader->blockBuffer = slice.buffer;
            shader->blockOffset = slice.offset;
            shader->blockFrame = vkFrameSerial;
            shader->blockDirty = false;
        }
        uniforms.buffer = shader->blockBuffer;
        uniforms.offset = shader->blockOffset;
        uniforms.range = shader->block.size();
        VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &uniforms;
        writes[numWrites++] = write;
    }
    for (unsigned slot = 0; slot < 3; slot++)
    {
        if (!(shader->samplerMask & (1u << slot)))
            continue;
        TextureDescriptor(slot, images[slot]);
        VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstBinding = 1 + slot;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &images[slot];
        writes[numWrites++] = write;
    }
    if (numWrites)
        cmdPushDescriptorSet(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, numWrites, writes);
    return true;
}

// ---- what the target commands (RQVKTexture.cpp) set of GL's state ----

void SetViewport(int x, int y, int width, int height)
{
    state.viewport[0] = x;
    state.viewport[1] = y;
    state.viewport[2] = width;
    state.viewport[3] = height;
    dynamicDirty = true;
}

void SetScissor(bool enabled, int x, int y, int width, int height)
{
    state.scissor = enabled;
    state.scissorRect[0] = x;
    state.scissorRect[1] = y;
    state.scissorRect[2] = width;
    state.scissorRect[3] = height;
    dynamicDirty = true;
}

// glClear's: the scissor's rectangle when it's on, and the depth and stencil write masks
bool ClearRect(int &x, int &y, int &width, int &height)
{
    if (!state.scissor)
        return false;
    x = state.scissorRect[0];
    y = state.scissorRect[1];
    width = state.scissorRect[2];
    height = state.scissorRect[3];
    return true;
}

bool DepthWriteEnabled() { return state.depthWrite; }
uint32_t StencilWriteMask() { return state.stencilWriteMask; }

void TargetChanged() { dynamicDirty = true; }

}  // namespace vk

// ---- the commands ----

void RQ_Command_rqSetWindingOrder(char *&qData)
{
    state.winding = (RQWindingOrder)RQ_PopFromQueue<unsigned int>(qData);
    dynamicDirty = true;
}

void RQ_Command_rqEnableBlend(char *&qData) { state.blend = RQ_PopFromQueue<unsigned int>(qData) != 0; }

void RQ_Command_rqEnableDepthRead(char *&qData)
{
    state.depthTest = RQ_PopFromQueue<unsigned int>(qData) != 0;
    dynamicDirty = true;
}

void RQ_Command_rqEnableDepthWrite(char *&qData)
{
    state.depthWrite = RQ_PopFromQueue<unsigned int>(qData) != 0;
    dynamicDirty = true;
}

void RQ_Command_rqSetZBias(char *&qData)
{
    state.depthBias = RQ_PopFromQueue<unsigned int>(qData) != 0;
    dynamicDirty = true;
}

void RQ_Command_rqBlendFunc(char *&qData)
{
    state.src = FactorFromRQ((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
    state.dst = FactorFromRQ((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
    // RQES2State.cpp's: the multiplicative blend (zero, 1 - source colour) blends alpha with (one, one) instead
    if (state.src == VK_BLEND_FACTOR_ZERO && state.dst == VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR)
    {
        state.srcAlpha = VK_BLEND_FACTOR_ONE;
        state.dstAlpha = VK_BLEND_FACTOR_ONE;
    }
    else
    {
        state.srcAlpha = state.src;
        state.dstAlpha = state.dst;
    }
}

void RQ_Command_rqDepthFunc(char *&qData)
{
    state.depthOp = CompareFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
    dynamicDirty = true;
}

void RQ_Command_rqEnableStencil(char *&qData)
{
    state.stencil = RQ_PopFromQueue<unsigned int>(qData) != 0;
    dynamicDirty = true;
}

void RQ_Command_rqStencilFunc(char *&qData)
{
    state.stencilOp = CompareFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
    state.stencilRef = RQ_PopFromQueue<unsigned int>(qData);
    state.stencilMask = RQ_PopFromQueue<unsigned int>(qData);
    dynamicDirty = true;
}

void RQ_Command_rqStencilOp(char *&qData)
{
    state.fail = StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
    state.depthFail = StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
    state.pass = StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
    dynamicDirty = true;
}

void RQ_Command_rqStencilWriteMask(char *&qData)
{
    state.stencilWriteMask = RQ_PopFromQueue<unsigned int>(qData);
    dynamicDirty = true;
}

// a part of the pipeline, as the blend is
void RQ_Command_rqColorWriteMask(char *&qData) { state.colorWriteMask = RQ_PopFromQueue<unsigned int>(qData) & 0xf; }

// #5749: alpha to coverage, a pipeline's (PipelineState): on only where there's more than one sample
void RQ_Command_rqAlphaToCoverage(char *&qData) { state.alphaToCoverage = RQ_PopFromQueue<unsigned int>(qData) != 0; }

void RQ_Command_rqSetCull(char *&qData)
{
    state.cullMode = (RQCullMode)RQ_PopFromQueue<unsigned int>(qData);
    dynamicDirty = true;
}

void RQ_Command_rqDisableCull(char *&qData)
{
    state.cullDisabled = RQ_PopFromQueue<unsigned int>(qData) != 0;
    dynamicDirty = true;
}

// Qualcomm's fixed-function alpha test, which RQES2State.cpp sets where the GPU has it: the shaders test alpha
// themselves (AlphaTestRef), as on a desktop GL
void RQ_Command_rqSetAlphaTest(char *&qData)
{
    RQ_PopFromQueue<unsigned int>(qData);
    RQ_PopFromQueue<float>(qData);
}
