#pragma once

// Native Vulkan 1.1+ core runtime for TTTRecomp.
// Dynamically loads libvulkan.so (Android/Linux/Termux) or vulkan-1.dll (Windows) with zero
// link-time dependency on the Vulkan loader or OpenGL.
// One translation unit defines TTT_VK_IMPL before including this file (window.cpp / window_sdl.inc).

#include "platform.h"
#if TTT_HAS_GL

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif

#ifdef _WIN32
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <windows.h>
#include "third_party/vulkan/vulkan.h"
typedef HWND TttVkWindow;
#else
#include "third_party/vulkan/vulkan.h"
#include <SDL.h>
#include <SDL_vulkan.h>
#include <dlfcn.h>
#ifdef __linux__
#include <sys/resource.h>
#endif
typedef SDL_Window* TttVkWindow;
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <vector>
#include <string>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <unordered_map>
#include <thread>
#include "perf.h"

// ---- Function dispatch namespace (avoids ELF symbol collision with libvulkan.so) ----
#define TTT_VK_GLOBAL_FUNCS \
    X(vkCreateInstance) \
    X(vkEnumerateInstanceExtensionProperties) \
    X(vkEnumerateInstanceLayerProperties)

#define TTT_VK_INST_FUNCS \
    X(vkDestroyInstance) \
    X(vkEnumeratePhysicalDevices) \
    X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceFeatures) \
    X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkGetPhysicalDeviceFormatProperties) \
    X(vkEnumerateDeviceExtensionProperties) \
    X(vkCreateDevice) \
    X(vkGetDeviceProcAddr) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    X(vkDestroySurfaceKHR)

#define TTT_VK_DEV_FUNCS \
    X(vkDestroyDevice) \
    X(vkGetDeviceQueue) \
    X(vkDeviceWaitIdle) \
    X(vkQueueSubmit) \
    X(vkQueueWaitIdle) \
    X(vkQueuePresentKHR) \
    X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) \
    X(vkAllocateMemory) \
    X(vkFreeMemory) \
    X(vkMapMemory) \
    X(vkUnmapMemory) \
    X(vkCreateBuffer) \
    X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) \
    X(vkCreateImage) \
    X(vkDestroyImage) \
    X(vkGetImageMemoryRequirements) \
    X(vkBindImageMemory) \
    X(vkCreateImageView) \
    X(vkDestroyImageView) \
    X(vkCreateSampler) \
    X(vkDestroySampler) \
    X(vkCreateShaderModule) \
    X(vkDestroyShaderModule) \
    X(vkCreateDescriptorSetLayout) \
    X(vkDestroyDescriptorSetLayout) \
    X(vkCreatePipelineLayout) \
    X(vkDestroyPipelineLayout) \
    X(vkCreatePipelineCache) \
    X(vkDestroyPipelineCache) \
    X(vkGetPipelineCacheData) \
    X(vkCreateRenderPass) \
    X(vkDestroyRenderPass) \
    X(vkCreateFramebuffer) \
    X(vkDestroyFramebuffer) \
    X(vkCreateGraphicsPipelines) \
    X(vkCreateComputePipelines) \
    X(vkDestroyPipeline) \
    X(vkCreateDescriptorPool) \
    X(vkDestroyDescriptorPool) \
    X(vkResetDescriptorPool) \
    X(vkAllocateDescriptorSets) \
    X(vkUpdateDescriptorSets) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkResetCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkFreeCommandBuffers) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) \
    X(vkCreateFence) \
    X(vkDestroyFence) \
    X(vkWaitForFences) \
    X(vkResetFences) \
    X(vkGetFenceStatus) \
    X(vkCreateSemaphore) \
    X(vkDestroySemaphore) \
    X(vkCmdBeginRenderPass) \
    X(vkCmdEndRenderPass) \
    X(vkCmdBindPipeline) \
    X(vkCmdSetViewport) \
    X(vkCmdSetScissor) \
    X(vkCmdSetBlendConstants) \
    X(vkCmdSetDepthBias) \
    X(vkCmdSetStencilCompareMask) \
    X(vkCmdSetStencilWriteMask) \
    X(vkCmdSetStencilReference) \
    X(vkCmdBindDescriptorSets) \
    X(vkCmdPushConstants) \
    X(vkCmdBindVertexBuffers) \
    X(vkCmdBindIndexBuffer) \
    X(vkCmdDraw) \
    X(vkCmdDrawIndexed) \
    X(vkCmdDispatch) \
    X(vkCmdClearAttachments) \
    X(vkCmdClearColorImage) \
    X(vkCmdClearDepthStencilImage) \
    X(vkCmdCopyBuffer) \
    X(vkCmdCopyBufferToImage) \
    X(vkCmdCopyImageToBuffer) \
    X(vkCmdCopyImage) \
    X(vkCmdBlitImage) \
    X(vkCmdResolveImage) \
    X(vkCmdPipelineBarrier)

namespace vkf {
extern PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
extern PFN_vkEnumerateInstanceVersion EnumerateInstanceVersion;
#ifdef _WIN32
extern PFN_vkCreateWin32SurfaceKHR CreateWin32SurfaceKHR;
#endif
#define X(n) extern PFN_##n n;
TTT_VK_GLOBAL_FUNCS
TTT_VK_INST_FUNCS
TTT_VK_DEV_FUNCS
#undef X
}

// Compact format IDs used in pipeline & render pass keys
enum VkFmtId : uint8_t {
    VKF_NONE = 0,
    VKF_RGBA8 = 1,
    VKF_BGRA8 = 2,
    VKF_R8 = 3,
    VKF_R16F = 4,
    VKF_RG16F = 5,
    VKF_RGBA16F = 6,
    VKF_R11G11B10F = 7,
    VKF_DEPTH = 8
};

enum VkVtxType : uint8_t {
    VKV_NONE = 0,
    VKV_GE = 1,          // VtxGL (88 bytes, 11 attrs)
    VKV_WSE = 2,         // water splash particle (40 bytes)
    VKV_SM = 3,          // smooth motion (40 bytes)
    VKV_PB = 4,          // planet burst (36 bytes)
    VKV_GE_FAST = 5,     // VtxGL (88 bytes, 3 attrs: pos, uv, col)
    VKV_GE_FAST_MT = 6,  // VtxGL (88 bytes, 4 attrs: pos, uv, col, wat)
    VKV_GE_KI = 7,       // VtxGL (88 bytes, 4 attrs: pos, uv, col, vps)
    VKV_GE_POS_UV = 8    // VtxGL (88 bytes, 2 attrs: pos, uv)
};

// Shader program IDs (each backed by embedded SPIR-V in vk_spv.inc)
enum VkProgId : uint16_t {
    VKP_NONE = 0,
    VKP_GLR_FULL,
    VKP_GLR_LITE,
    VKP_GLR_LITEC,
    VKP_GLR_FAST0,
    VKP_GLR_FAST_NOOP,
    VKP_GLR_FAST_AT,
    VKP_GLR_FAST_MT,
    VKP_GLR_KI0,
    VKP_GLR_KI_AT,
    VKP_GLR_CEL0,
    VKP_GLR_CEL_AT,
    VKP_GLR_LITEC_FAST,
    VKP_OL_FUSE1,
    VKP_OL_FUSE2,
    VKP_RS,
    VKP_RS_DEP,
    VKP_OCC,
    VKP_PF,
    VKP_COPY,
    VKP_MZO,
    VKP_FXC,
    VKP_WAT,
    VKP_FX_BLOOM,
    VKP_ATM,
    VKP_WSE,
    VKP_CDK,
    VKP_AFX,
    VKP_AFX_CAP,
    VKP_OL,
    VKP_KK,
    VKP_BARS0,
    VKP_BARS1,
    VKP_FXAA,
    VKP_SM_MOT,
    VKP_SM_WARP,
    VKP_SM_WARP_MS,
    VKP_PB,
    VKP_PRES,
    VKP_PRES_CR0,
    VKP_PRES_CR1,
    VKP_PRES_BIL,
    VKP_TOUCH,
    VKP_UI,
    VKP_COUNT
};

struct VkMemAlloc {
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceSize size = 0;
    uint32_t poolIdx = 0xFFFFFFFFu;
    void* mapped = nullptr;
};

struct VkTexObj {
    VkImage img = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkMemAlloc mem{};
    VkFormat fmt = VK_FORMAT_UNDEFINED;
    VkFmtId fmtId = VKF_NONE;
    int w = 0, h = 0, mips = 1, samples = 1;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    bool isTarget = false;
    bool alive = false;
    uint8_t minFilter = 1, magFilter = 1, mipMode = 0; // 0=nearest, 1=linear; mip: 0=none, 1=nearest, 2=linear
    uint8_t wrapU = 0, wrapV = 0;                      // 0=clamp, 1=repeat
    float aniso = 1.0f, lodBias = 0.0f;
    int maxLevel = 15;
    mutable VkSampler cachedSmp = VK_NULL_HANDLE;
    uint64_t gen = 0; // incremented on image recreate (invalidates FBs/caches)
};

#define VK_MAX_TEX 16384
#define VK_INFLIGHT 3

struct VkRpKey {
    uint8_t colorFmt = 0;
    uint8_t depthFmt = 0;
    uint8_t samples = 1;
    uint8_t loadCol = 0;     // 0=LOAD, 1=CLEAR, 2=DONT_CARE
    uint8_t storeCol = 0;    // 0=STORE, 1=DONT_CARE
    uint8_t loadDep = 0;     // 0=LOAD, 1=CLEAR, 2=DONT_CARE
    uint8_t storeDep = 0;    // 0=STORE, 1=DONT_CARE
    uint8_t loadSt = 0;      // 0=LOAD, 1=CLEAR, 2=DONT_CARE
    uint8_t storeSt = 0;     // 0=STORE, 1=DONT_CARE
    uint8_t colFinal = 0;    // 0=COLOR_ATT, 1=PRESENT, 2=SHADER_READ
    bool operator==(const VkRpKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};

struct VkPipeKey {
    uint16_t prog = 0;
    uint8_t  vtxType = 0;
    uint8_t  topology = 0;   // 0=TRI_LIST, 1=TRI_STRIP
    uint8_t  colorFmt = 0;
    uint8_t  depthFmt = 0;
    uint8_t  samples = 1;
    uint8_t  colorMask = 0xF;
    uint8_t  blendEn = 0;
    uint8_t  srcCol = 1, dstCol = 0, colOp = 0;
    uint8_t  srcAlp = 1, dstAlp = 0, alpOp = 0;
    uint8_t  depthTest = 0, depthWrite = 0, depthCmp = 1, depthClamp = 0, depthBias = 0;
    uint8_t  stencilTest = 0, stCmp = 7, stFail = 0, stZFail = 0, stPass = 0;
    uint8_t  pad[3] = {0, 0, 0};
    uint32_t specMask = 0;
    bool operator==(const VkPipeKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};

struct VkRingBuf {
    VkBuffer buf = VK_NULL_HANDLE;
    VkMemAlloc mem{};
    uint8_t* ptr = nullptr;
    size_t cap = 0;
    size_t pos = 0;
};

struct VkRecSlot {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkRingBuf ubo{};
    VkRingBuf vbo{};
    VkRingBuf stg{};
    std::vector<VkDescriptorPool> dpools;
    int dpoolCur = 0;
    uint64_t serial = 0;
    bool submitted = false;
    size_t grGpPos = 0;
    size_t grOutVtxPos = 0;
    uint64_t ord = 0;   // which buffer of its recorder this is (see VkRec::nBegun)
};

struct VkDsCacheEnt {
    uint64_t h1 = 0, h2 = 0;
    VkBuffer uboBuf = VK_NULL_HANDLE;
    uint32_t uboSize = 0;
    uint32_t gen = 0;
    uint16_t prog = 0;
    VkDescriptorSet ds = VK_NULL_HANDLE;
};
struct VkPipeCacheEnt {
    VkPipeKey key{};
    VkPipeline pipe = VK_NULL_HANDLE;
    bool valid = false;
};
static constexpr int VK_DS_CACHE_N = 1024;
static constexpr int VK_PIPE_CACHE_N = 256;

struct VkRec {
    VkRecSlot slots[VK_INFLIGHT];
    int slotIdx = 0;
    bool recording = false;
    bool inPass = false;
    uint32_t curColTex = 0;
    uint32_t curDepTex = 0;
    VkImage curSwapImg = VK_NULL_HANDLE;
    VkImageView curSwapView = VK_NULL_HANDLE;
    VkFormat curColVkFmt = VK_FORMAT_UNDEFINED;
    VkFmtId curColFmtId = VKF_NONE;
    VkFmtId curDepFmtId = VKF_NONE;
    int curW = 0, curH = 0, curSamples = 1;
    int curAreaW = 0, curAreaH = 0;
    VkRenderPass curRp = VK_NULL_HANDLE;
    VkPipeline curPipe = VK_NULL_HANDLE;
    uint16_t curProg = 0;
    // Per-slot descriptor set hash cache + bound descriptor/pipeline/buffer dedup
    VkDsCacheEnt dsCache[VK_DS_CACHE_N];
    uint32_t dsCacheGen = 1;
    VkDescriptorSet boundDs = VK_NULL_HANDLE;
    VkPipelineLayout boundPl = VK_NULL_HANDLE;
    uint32_t boundDynOff = 0xFFFFFFFFu;
    bool boundHasUbo = false;
    // Lock-free per-recorder pipeline cache
    VkPipeCacheEnt pipeCache[VK_PIPE_CACHE_N];
    // Dynamic state & VBO/IBO bind dedup
    uint8_t dynValid = 0;
    float dvx = 0, dvy = 0, dvw = 0, dvh = 0;
    int dsx = 0, dsy = 0, dsw = 0, dsh = 0;
    float dBlend[4] = {};
    float dBiasC = 0, dBiasS = 0;
    uint32_t dStCmp = 0, dStWr = 0, dStRef = 0;
    VkBuffer boundVbo = VK_NULL_HANDLE, boundIbo = VK_NULL_HANDLE;
    VkDeviceSize boundVboOff = 0, boundIboOff = 0;
    // Cached CPU-RAM copy of last UBO upload for fast L1 dedup (avoids WC readback)
    VkBuffer lastUboBuf = VK_NULL_HANDLE;
    uint32_t lastUboOff = 0;
    size_t lastUboSz = 0;
    uint8_t lastUboData[1024] = {};
    std::atomic<uint64_t> nBegun{0}, nSent{0}, nDone{0};   // command buffers started, handed to the queue and finished
};

// GPU resident mesh compute helpers (Vulkan counterpart to GL transform feedback gr_*)
struct VkPushGr {
    int32_t tmv, np, cbase, bbase;
    uint32_t nv, gpBase, outBase, pad2;
    float tu[24];
};
struct VkGrCopyRegion { uint32_t slot, n, off; };
bool vk_gr_init(uint32_t* outMcap, uint32_t* outPcap);
bool vk_gr_upload_gm(VkRec& r, const float* mstage, size_t mstageFloats, const VkGrCopyRegion* ups, size_t nUps, size_t mtVec4);
void vk_gr_ensure_slot(VkRec& r, size_t gpBytes, uint32_t nv);
VkBuffer vk_gr_dispatch(VkRec& r, const float* gpData, size_t gpBytes, VkPushGr& pc, VkDeviceSize* outVboOff);
bool vk_gr_readback(VkRec& r, VkBuffer srcBuf, VkDeviceSize srcOff, size_t bytes, void* dst);

// Public Vulkan core API
bool vk_wanted();
bool vk_ready();
bool vk_native_headless();
bool vk_init(TttVkWindow win);
void vk_shutdown();
void vk_drawable(TttVkWindow win, int* w, int* h);
void vk_surface_suspend();
bool vk_surface_resume(TttVkWindow win);
const char* vk_device_name();
const char* vk_driver_info();
float vk_max_aniso();
bool vk_has_dual_src();
bool vk_has_depth_clamp();
bool vk_has_r11g11b10();
VkFormat vk_fmt_to_vk(VkFmtId id);
VkFmtId vk_swapchain_fmt_id();

// Texture management
uint32_t vk_tex_alloc_id();
void vk_tex_free(uint32_t id);
VkTexObj* vk_tex_get(uint32_t id);
uint32_t vk_dummy_white();
uint32_t vk_dummy_black();
uint32_t vk_dummy_depth();
bool vk_tex_create(uint32_t id, int w, int h, int mips, VkFmtId fmtId, VkImageUsageFlags usage, int samples = 1, bool isTarget = false);
void vk_tex_transition(VkCommandBuffer cmd, VkTexObj& t, VkImageLayout newLayout);
void vk_tex_upload(VkRec& rec, uint32_t id, int level, int x, int y, int w, int h, const void* data, int rowPixels, bool genMips = false, bool finalRead = true);
void vk_tex_gen_mips(VkRec& rec, uint32_t id);
void vk_tex_sampler_set(uint32_t id, uint8_t minF, uint8_t magF, uint8_t mipM, uint8_t wrapU, uint8_t wrapV, float aniso = 1.0f, float lodBias = 0.0f, int maxLvl = 15);
void vk_prepare_sampled(VkRec& r, const uint32_t* texIds, int nTex);
VkSampler vk_sampler_for(const VkTexObj& t);

// Command recording, submission, memory & sync
VkRec& vk_rec_gpu();
VkRec& vk_rec_win();
void vk_rec_begin(VkRec& r);
void vk_rec_end_pass(VkRec& r);
uint64_t vk_rec_submit(VkRec& r, VkSemaphore waitSem = VK_NULL_HANDLE, VkPipelineStageFlags waitStage = 0, VkSemaphore sigSem = VK_NULL_HANDLE, bool waitFinish = false);
void vk_wait_serial(uint64_t serial);
void vk_wait_idle();
void vk_gc_deferred();
void* vk_ring_alloc(VkRec& r, VkRingBuf& rb, size_t bytes, size_t align, VkBuffer* outBuf, VkDeviceSize* outOff);
bool vk_upload_ubo(VkRec& r, const void* data, size_t sz, VkBuffer* outBuf, uint32_t* outOff);
bool vk_upload_ubo_dedup(VkRec& r, const void* data, size_t sz, VkBuffer* outBuf, uint32_t* outOff);
bool vk_upload_vbo(VkRec& r, const void* data, size_t sz, VkBuffer* outBuf, VkDeviceSize* outOff);

// Render passes, framebuffers, shaders & pipelines
VkRenderPass vk_rp_get(const VkRpKey& k);
VkFramebuffer vk_fb_get(VkRenderPass rp, VkImageView col, uint64_t colGen, VkImageView dep, uint64_t depGen, int w, int h);
void vk_begin_pass_tex_ex(VkRec& r, uint32_t colId, uint32_t depId, uint8_t loadColOp, const float clearRgba[4], uint8_t loadDepOp, uint8_t loadStOp, float clearD, uint32_t clearS, int overrideH = 0, int areaW = 0, int areaH = 0, uint8_t storeDepOp = 0, uint8_t storeStOp = 0);
void vk_begin_pass_tex(VkRec& r, uint32_t colId, uint32_t depId, bool clearCol, const float clearRgba[4], bool clearDep, float clearD, uint32_t clearS, int overrideH = 0);
void vk_ensure_pass_tex_ex(VkRec& r, uint32_t colId, uint32_t depId, int overrideH = 0, int needW = 0, int needH = 0, int defAreaW = 0, int defAreaH = 0);
void vk_ensure_pass_tex(VkRec& r, uint32_t colId, uint32_t depId, int overrideH = 0);
void vk_ensure_pass_swap(VkRec& r);
VkPipeline vk_pipe_get(const VkPipeKey& k, VkRenderPass rp);
VkPipeline vk_pipe_get_rec(VkRec& r, const VkPipeKey& k, VkRenderPass rp);
VkPipelineLayout vk_prog_layout(VkProgId id);
VkDescriptorSet vk_desc_bind(VkRec& r, VkProgId prog, const uint32_t* texIds, int nTex, VkDeviceSize uboSize, uint32_t uboDynOff, VkBuffer uboBuf);
void vk_bind_dyn_state(VkCommandBuffer cmd, float vx, float vy, float vw, float vh, int sx, int sy, int sw, int sh, const float blendConst[4] = nullptr, float biasConst = 0.0f, float biasSlope = 0.0f, uint32_t stRef = 0, uint32_t stCmpMask = 0xFF, uint32_t stWriteMask = 0xFF);
void vk_bind_dyn_state_rec(VkRec& r, float vx, float vy, float vw, float vh, int sx, int sy, int sw, int sh, const float blendConst[4] = nullptr, float biasConst = 0.0f, float biasSlope = 0.0f, uint32_t stRef = 0, uint32_t stCmpMask = 0xFF, uint32_t stWriteMask = 0xFF);
void vk_bind_vbo_rec(VkRec& r, VkBuffer vbo, VkDeviceSize off);
void vk_bind_ibo_rec(VkRec& r, VkBuffer ibo, VkDeviceSize off);

// Swapchain frame lifecycle (window thread)
bool vk_frame_begin(int* outW, int* outH, bool clearBlack = true);
uint64_t vk_frame_submit();
void vk_frame_present();
uint64_t vk_frame_end_and_present();
uint32_t vk_headless_tex();
void vk_copy_img_to_buf(VkRec& r, uint32_t texId, int x, int y, int w, int h, void* dstRgba);
void vk_copy_depth_to_buf(VkRec& r, uint32_t texId, int x, int y, int w, int h, float* dstDepth);
void vk_copy_tex_rect(VkRec& r, uint32_t srcId, uint32_t dstId, int sx, int sy, int dx, int dy, int w, int h);
void vk_blit_tex(VkRec& r, uint32_t srcId, uint32_t dstId, int sx0, int sy0, int sx1, int sy1, int dx0, int dy0, int dx1, int dy1, bool linear, bool depth = false);

// ============================================================================================================
// IMPLEMENTATION (compiled once in window.cpp / window_sdl.inc via #define TTT_VK_IMPL)
// ============================================================================================================
#ifdef TTT_VK_IMPL

#include "gpu/vk_spv.inc"

namespace vkf {
PFN_vkGetInstanceProcAddr GetInstanceProcAddr = nullptr;
PFN_vkEnumerateInstanceVersion EnumerateInstanceVersion = nullptr;
#ifdef _WIN32
PFN_vkCreateWin32SurfaceKHR CreateWin32SurfaceKHR = nullptr;
#endif
#define X(n) PFN_##n n = nullptr;
TTT_VK_GLOBAL_FUNCS
TTT_VK_INST_FUNCS
TTT_VK_DEV_FUNCS
#undef X
}

namespace {

struct VkHashKey {
    template <class T>
    size_t operator()(const T& k) const {
        const uint8_t* p = (const uint8_t*)&k;
        uint64_t h = 14695981039346656037ull;
        for (size_t i = 0; i < sizeof(T); i++) { h ^= p[i]; h *= 1099511628211ull; }
        return (size_t)h;
    }
};

struct VkSamplerKey {
    uint8_t minF, magF, mipM, wrapU, wrapV, maxLvl, anisoI, pad;
    int16_t biasQ;
    uint16_t pad2;
    bool operator==(const VkSamplerKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};

struct VkFbKey {
    VkRenderPass rp;
    VkImageView col, dep;
    uint64_t colGen, depGen;
    int w, h;
    bool operator==(const VkFbKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};

struct VkMemRange { VkDeviceSize off, size; };
struct VkMemPool {
    uint32_t memType = 0;
    bool isImage = false;
    bool hostVis = false;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkDeviceSize cap = 0;
    void* mapped = nullptr;
    std::vector<VkMemRange> freeList;
};

struct VkDeferItem {
    uint64_t needGpu = 0, needWin = 0;   // filled by vk_defer_push
    VkImage img = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageView view2 = VK_NULL_HANDLE;
    VkBuffer buf = VK_NULL_HANDLE;
    VkFramebuffer fb = VK_NULL_HANDLE;
    VkMemAlloc mem{};
};

struct VkProgObj {
    VkShaderModule vs = VK_NULL_HANDLE;
    VkShaderModule fs = VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkPipelineLayout pl = VK_NULL_HANDLE;
    bool hasUbo = false;
    int numSamplers = 0; // total combined image sampler bindings (counts array elements)
    int samplerBindings[16] = {};
    int samplerCounts[16] = {};
    int numBindings = 0;
    uint32_t pushSize = 0;
};

static bool g_vk_ok = false;
static bool g_vk_headless = false;
static void* g_vk_lib = nullptr;
static TttVkWindow g_vk_win = nullptr;
static VkInstance g_vk_inst = VK_NULL_HANDLE;
static VkSurfaceKHR g_vk_surf = VK_NULL_HANDLE;
static VkPhysicalDevice g_vk_pd = VK_NULL_HANDLE;
static VkDevice g_vk_dev = VK_NULL_HANDLE;
static VkQueue g_vk_queue = VK_NULL_HANDLE;
static uint32_t g_vk_qfam = 0;
static VkPhysicalDeviceProperties g_vk_props{};
static VkPhysicalDeviceFeatures g_vk_feats{};
static VkPhysicalDeviceMemoryProperties g_vk_mprops{};
static VkFormat g_vk_depth_fmt = VK_FORMAT_D24_UNORM_S8_UINT;
static bool g_vk_has_r11g11b10 = false;
static char g_vk_devname[256] = "Vulkan";
static char g_vk_drvinfo[256] = "";
static VkPipelineCache g_vk_pcache = VK_NULL_HANDLE;

// Shaders are compiled ahead of time and kept on disk. Measured on an Adreno 830: a new ATM_FS variant takes 65-100 ms to
// compile and GLR_FS 350 ms; from a loaded VkPipelineCache, under 1 ms. Without this every launch stalled on each effect's
// first use (OpenGL does not: it precompiles its passes and Android keeps the driver's binaries).
static uint64_t g_vk_spv_hash = 0xCBF29CE484222325ull;   // FNV-1a of every SPIR-V module: other shaders drop the old file
static std::condition_variable g_vk_pipe_cv;
static std::vector<uint64_t> g_vk_pipe_busy;              // shaders (program, spec constants) being compiled right now
static std::atomic<uint32_t> g_vk_pipe_unsaved{0};
static std::mutex g_vk_pc_mx;                             // one save at a time (not function-local: it must outlive atexit)
static size_t g_vk_pc_disk = 0;                           // bytes of driver data in the file: it grows with each new shader
static std::atomic<bool> g_vk_pc_stopping{false};
static std::thread* g_vk_pc_thread = nullptr;             // on the heap: a joinable static std::thread aborts at exit
static thread_local bool g_vk_pc_bg = false;              // set on the prewarm thread

// Swapchain state
static VkSwapchainKHR g_vk_sc = VK_NULL_HANDLE;
static VkFormat g_vk_sc_fmt = VK_FORMAT_B8G8R8A8_UNORM;
static VkFmtId g_vk_sc_fmt_id = VKF_BGRA8;
static int g_vk_sc_w = 0, g_vk_sc_h = 0;
static int g_vk_sc_rw = 0, g_vk_sc_rh = 0;   // drawable size the swapchain was made for (the surface may answer another one)
static std::vector<VkImage> g_vk_sc_imgs;
static std::vector<VkImageView> g_vk_sc_views;
static std::vector<VkImageLayout> g_vk_sc_layouts;
static uint32_t g_vk_sc_cur = 0;
static bool g_vk_sc_acquired = false;
static bool g_vk_sc_suspended = false;
static VkSemaphore g_vk_sem_avail[VK_INFLIGHT] = {};
static VkSemaphore g_vk_sem_done[VK_INFLIGHT] = {};
static int g_vk_sync_idx = 0;
static uint32_t g_vk_headless_img = 0;

// Thread safety
static std::mutex g_vk_qmx;
static std::mutex g_vk_mem_mx;
static std::mutex g_vk_tex_mx;
static std::mutex g_vk_cache_mx;
static std::mutex g_vk_defer_mx;

static std::vector<VkMemPool> g_vk_pools;
static std::vector<VkDeferItem> g_vk_defer;
static std::atomic<uint64_t> g_vk_serial{1};
static std::atomic<uint64_t> g_vk_done_serial{0};
static std::atomic<uint64_t> g_vk_tex_gen{1};

static VkTexObj g_vk_texs[VK_MAX_TEX];
static uint32_t g_vk_tex_next = 1;
static std::vector<uint32_t> g_vk_tex_free_ids;

static uint32_t g_vk_white = 0, g_vk_black = 0, g_vk_ddepth = 0;

static VkProgObj g_vk_progs[VKP_COUNT];
static std::unordered_map<VkSamplerKey, VkSampler, VkHashKey> g_vk_samplers;
static std::unordered_map<VkRpKey, VkRenderPass, VkHashKey> g_vk_rps;
static std::unordered_map<VkFbKey, VkFramebuffer, VkHashKey> g_vk_fbs;
static std::unordered_map<VkPipeKey, VkPipeline, VkHashKey> g_vk_pipes;

static VkRec g_vk_rec_gpu;
static VkRec g_vk_rec_win;

static int vk_find_mem_type(uint32_t typeBits, VkMemoryPropertyFlags req, VkMemoryPropertyFlags pref = 0) {
    for (uint32_t i = 0; i < g_vk_mprops.memoryTypeCount; i++) {
        if ((typeBits & (1u << i)) && (g_vk_mprops.memoryTypes[i].propertyFlags & (req | pref)) == (req | pref))
            return (int)i;
    }
    for (uint32_t i = 0; i < g_vk_mprops.memoryTypeCount; i++) {
        if ((typeBits & (1u << i)) && (g_vk_mprops.memoryTypes[i].propertyFlags & req) == req)
            return (int)i;
    }
    return -1;
}

static VkDeviceSize vk_align_up(VkDeviceSize v, VkDeviceSize a) {
    return a > 1 ? (v + a - 1) & ~(a - 1) : v;
}

static VkMemAlloc vk_mem_alloc(const VkMemoryRequirements& req, VkMemoryPropertyFlags flags, bool isImage) {
    std::lock_guard<std::mutex> lk(g_vk_mem_mx);
    int mt = vk_find_mem_type(req.memoryTypeBits, flags);
    if (mt < 0) mt = vk_find_mem_type(req.memoryTypeBits, flags & ~VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt < 0) return {};
    bool hostVis = (g_vk_mprops.memoryTypes[mt].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
    VkDeviceSize align = std::max<VkDeviceSize>(req.alignment, 256);
    VkDeviceSize sz = vk_align_up(req.size, align);

    // Dedicated allocation for very large buffers/images
    const VkDeviceSize POOL_SZ = isImage ? (32ull << 20) : (16ull << 20);
    if (sz >= (POOL_SZ / 2)) {
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = sz;
        ai.memoryTypeIndex = (uint32_t)mt;
        VkDeviceMemory m = VK_NULL_HANDLE;
        if (vkf::vkAllocateMemory(g_vk_dev, &ai, nullptr, &m) != VK_SUCCESS) return {};
        void* mp = nullptr;
        if (hostVis) vkf::vkMapMemory(g_vk_dev, m, 0, sz, 0, &mp);
        return {m, 0, sz, 0xFFFFFFFFu, mp};
    }

    auto try_pool = [&](uint32_t pi) -> VkMemAlloc {
        VkMemPool& p = g_vk_pools[pi];
        for (size_t i = 0; i < p.freeList.size(); i++) {
            VkDeviceSize off = vk_align_up(p.freeList[i].off, align);
            VkDeviceSize pad = off - p.freeList[i].off;
            if (p.freeList[i].size >= pad + sz) {
                VkDeviceSize remOff = off + sz;
                VkDeviceSize remSz = (p.freeList[i].off + p.freeList[i].size) - remOff;
                if (pad > 0) {
                    p.freeList[i].size = pad;
                    if (remSz > 0) p.freeList.insert(p.freeList.begin() + (ptrdiff_t)i + 1, {remOff, remSz});
                } else if (remSz > 0) {
                    p.freeList[i] = {remOff, remSz};
                } else {
                    p.freeList.erase(p.freeList.begin() + (ptrdiff_t)i);
                }
                return {p.mem, off, sz, pi, p.mapped ? (uint8_t*)p.mapped + off : nullptr};
            }
        }
        return {};
    };

    for (uint32_t pi = 0; pi < (uint32_t)g_vk_pools.size(); pi++) {
        if (g_vk_pools[pi].memType == (uint32_t)mt && g_vk_pools[pi].isImage == isImage) {
            VkMemAlloc a = try_pool(pi);
            if (a.mem) return a;
        }
    }

    // Allocate a new pool block
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = POOL_SZ;
    ai.memoryTypeIndex = (uint32_t)mt;
    VkDeviceMemory m = VK_NULL_HANDLE;
    if (vkf::vkAllocateMemory(g_vk_dev, &ai, nullptr, &m) != VK_SUCCESS) return {};
    void* mp = nullptr;
    if (hostVis) vkf::vkMapMemory(g_vk_dev, m, 0, POOL_SZ, 0, &mp);
    VkMemPool np;
    np.memType = (uint32_t)mt;
    np.isImage = isImage;
    np.hostVis = hostVis;
    np.mem = m;
    np.cap = POOL_SZ;
    np.mapped = mp;
    np.freeList.push_back({0, POOL_SZ});
    uint32_t pi = (uint32_t)g_vk_pools.size();
    g_vk_pools.push_back(std::move(np));
    return try_pool(pi);
}

static void vk_mem_free(const VkMemAlloc& a) {
    if (!a.mem) return;
    std::lock_guard<std::mutex> lk(g_vk_mem_mx);
    if (a.poolIdx == 0xFFFFFFFFu) {
        vkf::vkFreeMemory(g_vk_dev, a.mem, nullptr);
        return;
    }
    if (a.poolIdx >= g_vk_pools.size()) return;
    VkMemPool& p = g_vk_pools[a.poolIdx];
    auto& fl = p.freeList;
    auto it = std::lower_bound(fl.begin(), fl.end(), a.offset, [](const VkMemRange& r, VkDeviceSize o) { return r.off < o; });
    it = fl.insert(it, {a.offset, a.size});
    if (it + 1 != fl.end() && it->off + it->size == (it + 1)->off) {
        it->size += (it + 1)->size;
        fl.erase(it + 1);
    }
    if (it != fl.begin() && (it - 1)->off + (it - 1)->size == it->off) {
        (it - 1)->size += it->size;
        fl.erase(it);
    }
}

// An object is destroyed only when every command buffer started so far, by either recorder, has finished. The queue serial
// is not enough: it is given at submit time, so a buffer still being recorded gets a later one than the other recorder's.
static void vk_defer_push(const VkDeferItem& it) {
    std::lock_guard<std::mutex> lk(g_vk_defer_mx);
    g_vk_defer.push_back(it);
    g_vk_defer.back().needGpu = g_vk_rec_gpu.nBegun.load();
    g_vk_defer.back().needWin = g_vk_rec_win.nBegun.load();
}
static void vk_rec_done(VkRec& r, uint64_t ord) {
    uint64_t prev = r.nDone.load();
    while (ord > prev && !r.nDone.compare_exchange_weak(prev, ord)) {}
}

static bool vk_ring_create(VkRingBuf& rb, size_t cap, VkBufferUsageFlags usage) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = cap;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkf::vkCreateBuffer(g_vk_dev, &bi, nullptr, &rb.buf) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkf::vkGetBufferMemoryRequirements(g_vk_dev, rb.buf, &mr);
    rb.mem = vk_mem_alloc(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, false);
    if (!rb.mem.mem) return false;
    vkf::vkBindBufferMemory(g_vk_dev, rb.buf, rb.mem.mem, rb.mem.offset);
    rb.ptr = (uint8_t*)rb.mem.mapped;
    rb.cap = cap;
    rb.pos = 0;
    return true;
}

static VkDescriptorPool vk_make_dpool() {
    VkDescriptorPoolSize ps[3] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 8192},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 32768},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 32}
    };
    VkDescriptorPoolCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    ci.maxSets = 8192;
    ci.poolSizeCount = 3;
    ci.pPoolSizes = ps;
    VkDescriptorPool dp = VK_NULL_HANDLE;
    vkf::vkCreateDescriptorPool(g_vk_dev, &ci, nullptr, &dp);
    return dp;
}

static bool vk_rec_init(VkRec& r, size_t uboSz, size_t vboSz, size_t stgSz) {
    for (int i = 0; i < VK_INFLIGHT; i++) {
        VkRecSlot& s = r.slots[i];
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.queueFamilyIndex = g_vk_qfam;
        pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        if (vkf::vkCreateCommandPool(g_vk_dev, &pci, nullptr, &s.pool) != VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = s.pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        if (vkf::vkAllocateCommandBuffers(g_vk_dev, &cai, &s.cmd) != VK_SUCCESS) return false;
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vkf::vkCreateFence(g_vk_dev, &fci, nullptr, &s.fence) != VK_SUCCESS) return false;
        if (!vk_ring_create(s.ubo, uboSz, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT)) return false;
        if (!vk_ring_create(s.vbo, vboSz, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) return false;
        if (!vk_ring_create(s.stg, stgSz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT)) return false;
        s.dpools.push_back(vk_make_dpool());
        s.dpoolCur = 0;
        s.submitted = false;
        s.serial = 0;
    }
    return true;
}

static VkShaderModule vk_make_sm(const uint32_t* words, size_t byteLen) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = byteLen;
    ci.pCode = words;
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkf::vkCreateShaderModule(g_vk_dev, &ci, nullptr, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    return m;
}

static bool vk_build_progs() {
    auto add = [&](VkProgId id, const uint32_t* vs, size_t vsSz, const uint32_t* fs, size_t fsSz, bool hasUbo, std::initializer_list<int> sampCounts) -> bool {
        VkProgObj& p = g_vk_progs[id];
        p.vs = vk_make_sm(vs, vsSz);
        p.fs = vk_make_sm(fs, fsSz);
        for (size_t i = 0; i < vsSz / 4; i++) g_vk_spv_hash = (g_vk_spv_hash ^ vs[i]) * 0x100000001B3ull;
        for (size_t i = 0; i < fsSz / 4; i++) g_vk_spv_hash = (g_vk_spv_hash ^ fs[i]) * 0x100000001B3ull;
        if (!p.vs || !p.fs) { printf("vk: fallo creando modulo shader %d\n", (int)id); return false; }
        p.hasUbo = hasUbo;
        std::vector<VkDescriptorSetLayoutBinding> b;
        if (hasUbo) {
            VkDescriptorSetLayoutBinding u{};
            u.binding = 0;
            u.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            u.descriptorCount = 1;
            u.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            b.push_back(u);
        }
        int bind = 1;
        p.numBindings = 0;
        p.numSamplers = 0;
        for (int cnt : sampCounts) {
            VkDescriptorSetLayoutBinding sb{};
            sb.binding = (uint32_t)bind;
            sb.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            sb.descriptorCount = (uint32_t)cnt;
            sb.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            b.push_back(sb);
            p.samplerBindings[p.numBindings] = bind;
            p.samplerCounts[p.numBindings] = cnt;
            p.numBindings++;
            p.numSamplers += cnt;
            bind++;
        }
        VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dci.bindingCount = (uint32_t)b.size();
        dci.pBindings = b.data();
        if (vkf::vkCreateDescriptorSetLayout(g_vk_dev, &dci, nullptr, &p.dsl) != VK_SUCCESS) return false;
        VkPipelineLayoutCreateInfo pci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pci.setLayoutCount = 1;
        pci.pSetLayouts = &p.dsl;
        if (vkf::vkCreatePipelineLayout(g_vk_dev, &pci, nullptr, &p.pl) != VK_SUCCESS) return false;
        return true;
    };

    bool ok = true;
    // Main GE shaders:
    // GLR_FULL: UBO(0), tex0(1), texm[7](2), pal0(3), ramp0(4), metal0(5), dst0(6), occ0(7) -> 13 samplers
    ok &= add(VKP_GLR_FULL,      VKSPV_GLR_VS,         sizeof(VKSPV_GLR_VS),         VKSPV_GLR_FS,            sizeof(VKSPV_GLR_FS),            true,  {1, 7, 1, 1, 1, 1, 1});
    // GLR_LITE: UBO(0), tex0(1), texm[7](2), pal0(3) -> 9 samplers
    ok &= add(VKP_GLR_LITE,      VKSPV_GLR_VS,         sizeof(VKSPV_GLR_VS),         VKSPV_GLR_LITE_FS,       sizeof(VKSPV_GLR_LITE_FS),       true,  {1, 7, 1});
    // GLR_LITEC: UBO(0), tex0(1), pal0(2), dst0(3) -> 3 samplers
    ok &= add(VKP_GLR_LITEC,     VKSPV_GLR_VS,         sizeof(VKSPV_GLR_VS),         VKSPV_GLR_LITEC_FS,      sizeof(VKSPV_GLR_LITEC_FS),      true,  {1, 1, 1});
    // Specialized FP16 GE shaders (1-3 samplers, lean vertex inputs)
    ok &= add(VKP_GLR_FAST0,     VKSPV_GLR_VS_FAST,    sizeof(VKSPV_GLR_VS_FAST),    VKSPV_GLR_FS_FAST0,      sizeof(VKSPV_GLR_FS_FAST0),      true,  {1});
    ok &= add(VKP_GLR_FAST_NOOP, VKSPV_GLR_VS_FAST,    sizeof(VKSPV_GLR_VS_FAST),    VKSPV_GLR_FS_FAST_NOOP,  sizeof(VKSPV_GLR_FS_FAST_NOOP),  true,  {1});
    ok &= add(VKP_GLR_FAST_AT,   VKSPV_GLR_VS_FAST,    sizeof(VKSPV_GLR_VS_FAST),    VKSPV_GLR_FS_FAST_AT,    sizeof(VKSPV_GLR_FS_FAST_AT),    true,  {1});
    ok &= add(VKP_GLR_FAST_MT,   VKSPV_GLR_VS_FAST_MT, sizeof(VKSPV_GLR_VS_FAST_MT), VKSPV_GLR_FS_FAST_MT,    sizeof(VKSPV_GLR_FS_FAST_MT),    true,  {1, 7});
    ok &= add(VKP_GLR_KI0,       VKSPV_GLR_VS_KI,      sizeof(VKSPV_GLR_VS_KI),      VKSPV_GLR_FS_KI0,        sizeof(VKSPV_GLR_FS_KI0),        true,  {1});
    ok &= add(VKP_GLR_KI_AT,     VKSPV_GLR_VS_KI,      sizeof(VKSPV_GLR_VS_KI),      VKSPV_GLR_FS_KI_AT,      sizeof(VKSPV_GLR_FS_KI_AT),      true,  {1});
    ok &= add(VKP_GLR_CEL0,      VKSPV_GLR_VS,         sizeof(VKSPV_GLR_VS),         VKSPV_GLR_FS_CEL0,       sizeof(VKSPV_GLR_FS_CEL0),       true,  {1, 1, 1});
    ok &= add(VKP_GLR_CEL_AT,    VKSPV_GLR_VS,         sizeof(VKSPV_GLR_VS),         VKSPV_GLR_FS_CEL_AT,     sizeof(VKSPV_GLR_FS_CEL_AT),     true,  {1, 1, 1});
    ok &= add(VKP_GLR_LITEC_FAST,VKSPV_GLR_VS_FAST,    sizeof(VKSPV_GLR_VS_FAST),    VKSPV_GLR_FS_LITEC_FAST, sizeof(VKSPV_GLR_FS_LITEC_FAST), true,  {1, 1, 1});
    ok &= add(VKP_OL_FUSE1,      VKSPV_OL_FUSE1_VS,    sizeof(VKSPV_OL_FUSE1_VS),    VKSPV_OL_FUSE1_FS,       sizeof(VKSPV_OL_FUSE1_FS),       false, {1, 1});
    ok &= add(VKP_OL_FUSE2,      VKSPV_FS_TRI_VS,      sizeof(VKSPV_FS_TRI_VS),      VKSPV_OL_FUSE2_FS,       sizeof(VKSPV_OL_FUSE2_FS),       true,  {1, 1});
    // Utility / post-processing passes:
    ok &= add(VKP_RS,        VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_RS_FS, sizeof(VKSPV_RS_FS), true, {1});
    ok &= add(VKP_RS_DEP,    VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_RS_DEP_FS, sizeof(VKSPV_RS_DEP_FS), false, {1});
    ok &= add(VKP_OCC,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_OCC_FS, sizeof(VKSPV_OCC_FS), true, {1});
    ok &= add(VKP_PF,        VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_PF_FS, sizeof(VKSPV_PF_FS), true, {1});
    ok &= add(VKP_COPY,      VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_COPY_FS, sizeof(VKSPV_COPY_FS), false, {1});
    ok &= add(VKP_MZO,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_MZO_FS, sizeof(VKSPV_MZO_FS), true, {1});
    ok &= add(VKP_FXC,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_FXC_FS, sizeof(VKSPV_FXC_FS), true, {1});
    ok &= add(VKP_WAT,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_WAT_FS, sizeof(VKSPV_WAT_FS), true, {1, 1});
    ok &= add(VKP_FX_BLOOM,  VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_FX_BLOOM_FS, sizeof(VKSPV_FX_BLOOM_FS), true, {1});
    ok &= add(VKP_ATM,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_ATM_FS, sizeof(VKSPV_ATM_FS), true, {1, 1, 1, 1, 1, 1, 1, 1});
    ok &= add(VKP_WSE,       VKSPV_WSE_VS, sizeof(VKSPV_WSE_VS), VKSPV_WSE_FS, sizeof(VKSPV_WSE_FS), true, {1});
    ok &= add(VKP_CDK,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_CDK_FS, sizeof(VKSPV_CDK_FS), true, {1, 1, 1});
    ok &= add(VKP_AFX,       VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_AFX_FS, sizeof(VKSPV_AFX_FS), true, {1, 1, 1, 1, 1, 1});
    ok &= add(VKP_AFX_CAP,   VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_AFX_CAP_FS, sizeof(VKSPV_AFX_CAP_FS), true, {1});
    ok &= add(VKP_OL,        VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_OL_FS, sizeof(VKSPV_OL_FS), true, {1, 1, 1});
    ok &= add(VKP_KK,        VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_KK_FS, sizeof(VKSPV_KK_FS), false, {1});
    ok &= add(VKP_BARS0,     VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_BARS0_FS, sizeof(VKSPV_BARS0_FS), false, {1, 1, 1, 1});
    ok &= add(VKP_BARS1,     VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_BARS1_FS, sizeof(VKSPV_BARS1_FS), true, {1, 1, 1, 1, 1});
    ok &= add(VKP_FXAA,      VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_FXAA_FS, sizeof(VKSPV_FXAA_FS), true, {1});
    ok &= add(VKP_SM_MOT,    VKSPV_SM_MOT_VS, sizeof(VKSPV_SM_MOT_VS), VKSPV_SM_MOT_FS, sizeof(VKSPV_SM_MOT_FS), true, {});
    ok &= add(VKP_SM_WARP,   VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_SM_WARP_FS, sizeof(VKSPV_SM_WARP_FS), true, {1, 1, 1, 1});
    ok &= add(VKP_SM_WARP_MS,VKSPV_FS_TRI_VS, sizeof(VKSPV_FS_TRI_VS), VKSPV_SM_WARP_MS_FS, sizeof(VKSPV_SM_WARP_MS_FS), true, {1, 1, 1, 1});
    ok &= add(VKP_PB,        VKSPV_PB_VS, sizeof(VKSPV_PB_VS), VKSPV_PB_FS, sizeof(VKSPV_PB_FS), true, {1});
    // Presentation, touch controls, F1 menu UI:
    ok &= add(VKP_PRES,      VKSPV_PRES_VS, sizeof(VKSPV_PRES_VS), VKSPV_PRES_FS,     sizeof(VKSPV_PRES_FS),     true, {1});
    ok &= add(VKP_PRES_CR0,  VKSPV_PRES_VS, sizeof(VKSPV_PRES_VS), VKSPV_PRES_CR0_FS, sizeof(VKSPV_PRES_CR0_FS), true, {1});
    ok &= add(VKP_PRES_CR1,  VKSPV_PRES_VS, sizeof(VKSPV_PRES_VS), VKSPV_PRES_CR1_FS, sizeof(VKSPV_PRES_CR1_FS), true, {1});
    ok &= add(VKP_PRES_BIL,  VKSPV_PRES_VS, sizeof(VKSPV_PRES_VS), VKSPV_PRES_BIL_FS, sizeof(VKSPV_PRES_BIL_FS), true, {1});
    ok &= add(VKP_TOUCH,     VKSPV_PRES_VS, sizeof(VKSPV_PRES_VS), VKSPV_TOUCH_FS,    sizeof(VKSPV_TOUCH_FS),    true, {});
    ok &= add(VKP_UI,        VKSPV_UI_VS,   sizeof(VKSPV_UI_VS),   VKSPV_UI_FS,       sizeof(VKSPV_UI_FS),       true, {1});
    return ok;
}

static void vk_destroy_swapchain() {
    for (auto v : g_vk_sc_views) {
        if (!v) continue;
        // Destroy any cached framebuffers referencing this swapchain view
        std::lock_guard<std::mutex> lk(g_vk_cache_mx);
        for (auto it = g_vk_fbs.begin(); it != g_vk_fbs.end();) {
            if (it->first.col == v) { vkf::vkDestroyFramebuffer(g_vk_dev, it->second, nullptr); it = g_vk_fbs.erase(it); }
            else ++it;
        }
        vkf::vkDestroyImageView(g_vk_dev, v, nullptr);
    }
    g_vk_sc_views.clear();
    g_vk_sc_imgs.clear();
    g_vk_sc_layouts.clear();
    if (g_vk_sc) { vkf::vkDestroySwapchainKHR(g_vk_dev, g_vk_sc, nullptr); g_vk_sc = VK_NULL_HANDLE; }
    g_vk_sc_acquired = false;
}

static bool vk_create_swapchain(int reqW, int reqH) {
    if (g_vk_headless) {
        g_vk_sc_w = std::max(64, reqW);
        g_vk_sc_h = std::max(64, reqH);
        g_vk_sc_fmt = VK_FORMAT_R8G8B8A8_UNORM;
        g_vk_sc_fmt_id = VKF_RGBA8;
        if (!g_vk_headless_img) g_vk_headless_img = vk_tex_alloc_id();
        vk_tex_create(g_vk_headless_img, g_vk_sc_w, g_vk_sc_h, 1, VKF_RGBA8,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, true);
        return true;
    }
    if (!g_vk_surf) return false;
    VkSurfaceCapabilitiesKHR caps{};
    if (vkf::vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_vk_pd, g_vk_surf, &caps) != VK_SUCCESS) return false;
    uint32_t nw = caps.currentExtent.width, nh = caps.currentExtent.height;
    if (nw == 0xFFFFFFFFu) {
        nw = std::clamp((uint32_t)std::max(1, reqW), caps.minImageExtent.width, caps.maxImageExtent.width);
        nh = std::clamp((uint32_t)std::max(1, reqH), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (nw < 1 || nh < 1) return false;

    uint32_t nf = 0;
    vkf::vkGetPhysicalDeviceSurfaceFormatsKHR(g_vk_pd, g_vk_surf, &nf, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(nf);
    vkf::vkGetPhysicalDeviceSurfaceFormatsKHR(g_vk_pd, g_vk_surf, &nf, fmts.data());
    VkSurfaceFormatKHR chosen = fmts.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR} : fmts[0];
    for (auto& f : fmts) {
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen = f;
            break;
        }
    }
    g_vk_sc_fmt = chosen.format;
    g_vk_sc_fmt_id = (chosen.format == VK_FORMAT_R8G8B8A8_UNORM) ? VKF_RGBA8 : VKF_BGRA8;

    uint32_t npm = 0;
    vkf::vkGetPhysicalDeviceSurfacePresentModesKHR(g_vk_pd, g_vk_surf, &npm, nullptr);
    std::vector<VkPresentModeKHR> pms(npm);
    vkf::vkGetPhysicalDeviceSurfacePresentModesKHR(g_vk_pd, g_vk_surf, &npm, pms.data());
    const char* ve = getenv("TTT_VSYNC");
    int vsync = ve ? atoi(ve) : 0;
    VkPresentModeKHR pm = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync) {
        for (auto m : pms) if (m == VK_PRESENT_MODE_MAILBOX_KHR) { pm = m; break; }
        if (pm == VK_PRESENT_MODE_FIFO_KHR) {
            for (auto m : pms) if (m == VK_PRESENT_MODE_IMMEDIATE_KHR) { pm = m; break; }
        }
    }

    uint32_t imgCount = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) imgCount = caps.maxImageCount;

    VkCompositeAlphaFlagBitsKHR comp = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & comp)) {
        if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) comp = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) comp = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
        else comp = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    }

    // Prefer IDENTITY preTransform on Android so SurfaceFlinger handles display rotation cleanly
    VkSurfaceTransformFlagBitsKHR preXform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
        ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;

    VkSwapchainKHR oldSc = g_vk_sc;
    VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    sci.surface = g_vk_surf;
    sci.minImageCount = imgCount;
    sci.imageFormat = chosen.format;
    sci.imageColorSpace = chosen.colorSpace;
    sci.imageExtent = {nw, nh};
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = preXform;
    sci.compositeAlpha = comp;
    sci.presentMode = pm;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = oldSc;

    VkSwapchainKHR newSc = VK_NULL_HANDLE;
    VkResult r = vkf::vkCreateSwapchainKHR(g_vk_dev, &sci, nullptr, &newSc);
    if (oldSc) {
        vk_wait_idle();
        vk_destroy_swapchain();
    }
    if (r != VK_SUCCESS) {
        printf("vk: vkCreateSwapchainKHR fallo (%d)\n", (int)r);
        return false;
    }
    g_vk_sc = newSc;
    g_vk_sc_w = (int)nw;
    g_vk_sc_h = (int)nh;
    g_vk_sc_rw = reqW;
    g_vk_sc_rh = reqH;

    uint32_t ni = 0;
    vkf::vkGetSwapchainImagesKHR(g_vk_dev, g_vk_sc, &ni, nullptr);
    g_vk_sc_imgs.resize(ni);
    vkf::vkGetSwapchainImagesKHR(g_vk_dev, g_vk_sc, &ni, g_vk_sc_imgs.data());
    g_vk_sc_views.resize(ni, VK_NULL_HANDLE);
    g_vk_sc_layouts.assign(ni, VK_IMAGE_LAYOUT_UNDEFINED);
    for (uint32_t i = 0; i < ni; i++) {
        VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        iv.image = g_vk_sc_imgs[i];
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = chosen.format;
        iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkf::vkCreateImageView(g_vk_dev, &iv, nullptr, &g_vk_sc_views[i]);
    }
    return true;
}

static bool vk_load_library(TttVkWindow win) {
#ifdef _WIN32
    HMODULE m = LoadLibraryA("vulkan-1.dll");
    if (!m) { printf("vk: no encuentro vulkan-1.dll\n"); return false; }
    g_vk_lib = (void*)m;
    vkf::GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)GetProcAddress(m, "vkGetInstanceProcAddr");
    (void)win;
#else
    if (g_vk_headless) {
        g_vk_lib = dlopen("/system/lib64/libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (!g_vk_lib) g_vk_lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (!g_vk_lib) g_vk_lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!g_vk_lib) { printf("vk: dlopen libvulkan fallo: %s\n", dlerror()); return false; }
        vkf::GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(g_vk_lib, "vkGetInstanceProcAddr");
    } else {
        if (SDL_Vulkan_LoadLibrary(nullptr) != 0) {
            printf("vk: SDL_Vulkan_LoadLibrary fallo: %s\n", SDL_GetError());
            return false;
        }
        vkf::GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
    }
    (void)win;
#endif
    if (!vkf::GetInstanceProcAddr) { printf("vk: sin vkGetInstanceProcAddr\n"); return false; }
    vkf::EnumerateInstanceVersion = (PFN_vkEnumerateInstanceVersion)vkf::GetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
#define X(n) vkf::n = (PFN_##n)vkf::GetInstanceProcAddr(VK_NULL_HANDLE, #n); if (!vkf::n) { printf("vk: falta %s\n", #n); return false; }
    TTT_VK_GLOBAL_FUNCS
#undef X
    return true;
}

static void vk_make_dummies() {
    uint32_t wpx = 0xFFFFFFFFu, bpx = 0x00000000u;
    g_vk_white = vk_tex_alloc_id();
    vk_tex_create(g_vk_white, 1, 1, 1, VKF_RGBA8, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    g_vk_black = vk_tex_alloc_id();
    vk_tex_create(g_vk_black, 1, 1, 1, VKF_RGBA8, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    g_vk_ddepth = vk_tex_alloc_id();
    vk_tex_create(g_vk_ddepth, 1, 1, 1, VKF_DEPTH, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);

    vk_rec_begin(g_vk_rec_win);
    vk_tex_upload(g_vk_rec_win, g_vk_white, 0, 0, 0, 1, 1, &wpx, 1);
    vk_tex_upload(g_vk_rec_win, g_vk_black, 0, 0, 0, 1, 1, &bpx, 1);
    VkTexObj* dp = vk_tex_get(g_vk_ddepth);
    vk_tex_transition(g_vk_rec_win.slots[g_vk_rec_win.slotIdx].cmd, *dp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearDepthStencilValue cdv{1.0f, 0};
    VkImageSubresourceRange rng{dp->aspect, 0, 1, 0, 1};
    vkf::vkCmdClearDepthStencilImage(g_vk_rec_win.slots[g_vk_rec_win.slotIdx].cmd, dp->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cdv, 1, &rng);
    vk_tex_transition(g_vk_rec_win.slots[g_vk_rec_win.slotIdx].cmd, *dp, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_rec_submit(g_vk_rec_win, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, true);
}

static VkPipelineStageFlags vk_layout_stage(VkImageLayout l) {
    switch (l) {
    case VK_IMAGE_LAYOUT_UNDEFINED: return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: return VK_PIPELINE_STAGE_TRANSFER_BIT;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL: return VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR: return VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    default: return VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    }
}

static VkAccessFlags vk_layout_access(VkImageLayout l) {
    switch (l) {
    case VK_IMAGE_LAYOUT_UNDEFINED: return 0;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: return VK_ACCESS_TRANSFER_READ_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: return VK_ACCESS_TRANSFER_WRITE_BIT;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL: return VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: return VK_ACCESS_SHADER_READ_BIT;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR: return 0;
    default: return VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    }
}

static void vk_img_barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags asp, int mips, VkImageLayout oldL, VkImageLayout newL) {
    if (oldL == newL && oldL != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && oldL != VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) return;
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = vk_layout_access(oldL);
    b.dstAccessMask = vk_layout_access(newL);
    b.oldLayout = oldL;
    b.newLayout = newL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {asp, 0, (uint32_t)mips, 0, 1};
    vkf::vkCmdPipelineBarrier(cmd, vk_layout_stage(oldL), vk_layout_stage(newL), 0, 0, nullptr, 0, nullptr, 1, &b);
}

} // anonymous namespace

bool vk_wanted() {
    static int v = -1;
    if (v < 0) {
        const char* api = getenv("TTT_GFX_API");
        if (api && *api) v = (api[0] == 'v' || api[0] == 'V' || api[0] == '1') ? 1 : 0;
        else {
            const char* e = getenv("TTT_VULKAN");
            v = (e && *e && atoi(e) != 0) ? 1 : 0;
        }
    }
    return v > 0;
}
bool vk_ready() { return g_vk_ok; }
bool vk_native_headless() {
    static int v = -1;
    if (v < 0) { const char* e = getenv("TTT_NATIVE_VK"); v = (e && *e == '1') ? 1 : 0; }
    return v > 0;
}
const char* vk_device_name() { return g_vk_devname; }
const char* vk_driver_info() { return g_vk_drvinfo; }
float vk_max_aniso() { return g_vk_feats.samplerAnisotropy ? g_vk_props.limits.maxSamplerAnisotropy : 1.0f; }
bool vk_has_dual_src() { return g_vk_feats.dualSrcBlend != 0; }
bool vk_has_depth_clamp() { return g_vk_feats.depthClamp != 0; }
bool vk_has_r11g11b10() { return g_vk_has_r11g11b10; }
VkFmtId vk_swapchain_fmt_id() { return g_vk_sc_fmt_id; }

VkFormat vk_fmt_to_vk(VkFmtId id) {
    switch (id) {
    case VKF_RGBA8:      return VK_FORMAT_R8G8B8A8_UNORM;
    case VKF_BGRA8:      return VK_FORMAT_B8G8R8A8_UNORM;
    case VKF_R8:         return VK_FORMAT_R8_UNORM;
    case VKF_R16F:       return VK_FORMAT_R16_SFLOAT;
    case VKF_RG16F:      return VK_FORMAT_R16G16_SFLOAT;
    case VKF_RGBA16F:    return VK_FORMAT_R16G16B16A16_SFLOAT;
    case VKF_R11G11B10F: return g_vk_has_r11g11b10 ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;
    case VKF_DEPTH:      return g_vk_depth_fmt;
    default:             return VK_FORMAT_UNDEFINED;
    }
}

void vk_drawable(TttVkWindow win, int* w, int* h) {
    if (g_vk_headless) { *w = g_vk_sc_w; *h = g_vk_sc_h; return; }
#ifdef _WIN32
    RECT rc{};
    if (win && GetClientRect(win, &rc)) { *w = std::max(1, (int)(rc.right - rc.left)); *h = std::max(1, (int)(rc.bottom - rc.top)); }
    else { *w = g_vk_sc_w; *h = g_vk_sc_h; }
#else
    if (win) SDL_Vulkan_GetDrawableSize(win, w, h);
    else { *w = g_vk_sc_w; *h = g_vk_sc_h; }
#endif
}

// ---- Pipeline cache file: our header (size, shader hash, checksum) and the driver's data ----
static const uint32_t VK_PC_MAGIC = 0x31435054u;   // "TPC1"
struct VkPcHead { uint32_t magic, size; uint64_t spv, sum; };

static uint64_t vk_pc_sum(const uint8_t* p, size_t n) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

static const char* vk_pc_path() {   // TTT_VK_PCACHE=0: no file; =path: another one
    const char* e = getenv("TTT_VK_PCACHE");
    if (e && !strcmp(e, "0")) return nullptr;
    return e && *e ? e : "vk_pipeline_cache.bin";   // in the game's working folder, next to graphics.cfg
}

static void vk_pc_load() {
    std::vector<uint8_t> d;
    const char* path = vk_pc_path();
    if (FILE* f = path ? fopen(path, "rb") : nullptr) {
        VkPcHead h{};
        if (fread(&h, 1, sizeof h, f) == sizeof h && h.magic == VK_PC_MAGIC && h.spv == g_vk_spv_hash && h.size >= 32 && h.size < (64u << 20)) {
            d.resize(h.size);
            if (fread(d.data(), 1, h.size, f) != h.size || vk_pc_sum(d.data(), d.size()) != h.sum) d.clear();
        }
        fclose(f);
    }
    if (d.size() >= 32) {   // the driver's header: data from another GPU or driver version is left out
        uint32_t v[4];
        memcpy(v, d.data(), 16);
        if (v[1] != 1u || v[2] != g_vk_props.vendorID || v[3] != g_vk_props.deviceID || memcmp(d.data() + 16, g_vk_props.pipelineCacheUUID, 16)) d.clear();
    }
    VkPipelineCacheCreateInfo pcci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    pcci.initialDataSize = d.size();
    pcci.pInitialData = d.empty() ? nullptr : d.data();
    if (vkf::vkCreatePipelineCache(g_vk_dev, &pcci, nullptr, &g_vk_pcache) != VK_SUCCESS) {
        pcci.initialDataSize = 0; pcci.pInitialData = nullptr; d.clear();
        vkf::vkCreatePipelineCache(g_vk_dev, &pcci, nullptr, &g_vk_pcache);
    }
    g_vk_pc_disk = d.size();
    if (d.empty()) printf("vk: cache de pipelines nueva\n");
    else printf("vk: cache de pipelines cargada (%zu KB)\n", d.size() / 1024);
}

static void vk_pc_save() {
    std::lock_guard<std::mutex> lk(g_vk_pc_mx);
    const char* path = vk_pc_path();
    uint32_t n = g_vk_pipe_unsaved.exchange(0);
    if (!path || !n || !g_vk_pcache) return;
    size_t sz = 0;
    if (vkf::vkGetPipelineCacheData(g_vk_dev, g_vk_pcache, &sz, nullptr) != VK_SUCCESS || !sz) return;
    if (sz == g_vk_pc_disk) return;   // only new states of shaders already in the file
    std::vector<uint8_t> d(sz);
    if (vkf::vkGetPipelineCacheData(g_vk_dev, g_vk_pcache, &sz, d.data()) != VK_SUCCESS) { g_vk_pipe_unsaved += n; return; }   // it grew meanwhile
    VkPcHead h{VK_PC_MAGIC, (uint32_t)sz, g_vk_spv_hash, vk_pc_sum(d.data(), sz)};
    std::string tmp = std::string(path) + ".tmp";   // whole file or none: the app can be killed at any time
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return;
    bool ok = fwrite(&h, 1, sizeof h, f) == sizeof h && fwrite(d.data(), 1, sz, f) == sz;
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    if (ok) remove(path);
#endif
    if (ok && rename(tmp.c_str(), path) == 0) { g_vk_pc_disk = sz; printf("vk: cache de pipelines guardada (%zu KB)\n", sz / 1024); }
}

static void vk_pc_start();
static void vk_pc_stop();

bool vk_init(TttVkWindow win) {
    g_vk_win = win;
    g_vk_headless = vk_native_headless();
    printf("vk: runtime compilado %s %s%s\n", __DATE__, __TIME__, g_vk_headless ? " (nativo fuera de pantalla)" : "");
    if (!vk_load_library(win)) return false;

    uint32_t instVer = VK_API_VERSION_1_0;
    if (vkf::EnumerateInstanceVersion) vkf::EnumerateInstanceVersion(&instVer);
    uint32_t reqVer = (instVer >= VK_API_VERSION_1_1) ? VK_API_VERSION_1_1 : VK_API_VERSION_1_0;

    std::vector<const char*> exts;
    if (!g_vk_headless) {
#ifdef _WIN32
        exts.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
        exts.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#else
        unsigned cnt = 0;
        if (!SDL_Vulkan_GetInstanceExtensions(win, &cnt, nullptr)) {
            printf("vk: SDL_Vulkan_GetInstanceExtensions fallo: %s\n", SDL_GetError());
            return false;
        }
        exts.resize(cnt);
        if (!SDL_Vulkan_GetInstanceExtensions(win, &cnt, exts.data())) return false;
#endif
    }

    std::vector<const char*> layers;
    const char* valEnv = getenv("TTT_VK_VALIDATION");
    if (valEnv && *valEnv == '1') {
        uint32_t nl = 0;
        vkf::vkEnumerateInstanceLayerProperties(&nl, nullptr);
        std::vector<VkLayerProperties> lp(nl);
        vkf::vkEnumerateInstanceLayerProperties(&nl, lp.data());
        for (auto& l : lp) {
            if (!strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) { layers.push_back("VK_LAYER_KHRONOS_validation"); break; }
        }
    }

    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.pApplicationName = "TTTRecomp";
    ai.applicationVersion = 1;
    ai.pEngineName = "TTTRecomp-VK";
    ai.engineVersion = 1;
    ai.apiVersion = reqVer;

    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &ai;
    ici.enabledLayerCount = (uint32_t)layers.size();
    ici.ppEnabledLayerNames = layers.data();
    ici.enabledExtensionCount = (uint32_t)exts.size();
    ici.ppEnabledExtensionNames = exts.data();

    if (vkf::vkCreateInstance(&ici, nullptr, &g_vk_inst) != VK_SUCCESS) {
        printf("vk: vkCreateInstance fallo\n");
        return false;
    }

#define X(n) vkf::n = (PFN_##n)vkf::GetInstanceProcAddr(g_vk_inst, #n);
    TTT_VK_INST_FUNCS
#undef X
#ifdef _WIN32
    vkf::CreateWin32SurfaceKHR = (PFN_vkCreateWin32SurfaceKHR)vkf::GetInstanceProcAddr(g_vk_inst, "vkCreateWin32SurfaceKHR");
#endif

    // Create window surface
    if (!g_vk_headless) {
#ifdef _WIN32
        VkWin32SurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        sci.hinstance = GetModuleHandleA(nullptr);
        sci.hwnd = win;
        if (!vkf::CreateWin32SurfaceKHR || vkf::CreateWin32SurfaceKHR(g_vk_inst, &sci, nullptr, &g_vk_surf) != VK_SUCCESS) {
            printf("vk: vkCreateWin32SurfaceKHR fallo\n");
            return false;
        }
#else
        if (!SDL_Vulkan_CreateSurface(win, g_vk_inst, &g_vk_surf)) {
            printf("vk: SDL_Vulkan_CreateSurface fallo: %s\n", SDL_GetError());
            return false;
        }
#endif
    }

    // Pick best physical device
    uint32_t npd = 0;
    vkf::vkEnumeratePhysicalDevices(g_vk_inst, &npd, nullptr);
    if (!npd) { printf("vk: sin dispositivos Vulkan\n"); return false; }
    std::vector<VkPhysicalDevice> pds(npd);
    vkf::vkEnumeratePhysicalDevices(g_vk_inst, &npd, pds.data());

    const char* swEnv = getenv("TTT_VK_SW");
    bool wantSw = swEnv && *swEnv == '1';
    int bestScore = -1;
    uint32_t bestQfam = 0;
    VkPhysicalDevice bestPd = VK_NULL_HANDLE;
    for (auto pd : pds) {
        VkPhysicalDeviceProperties pr{};
        vkf::vkGetPhysicalDeviceProperties(pd, &pr);
        uint32_t nq = 0;
        vkf::vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, nullptr);
        std::vector<VkQueueFamilyProperties> qps(nq);
        vkf::vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qps.data());
        int qf = -1;
        for (uint32_t i = 0; i < nq; i++) {
            if (!(qps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            VkBool32 pres = VK_TRUE;
            if (!g_vk_headless && vkf::vkGetPhysicalDeviceSurfaceSupportKHR)
                vkf::vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, g_vk_surf, &pres);
            if (pres) { qf = (int)i; break; }
        }
        if (qf < 0) continue;
        int score = 10;
        if (wantSw) {
            score = (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) ? 1000 : 10;
        } else {
            if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score = 1000;
            else if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score = 500;
            else if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) score = 200;
            else if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) score = 50;
        }
        if (score > bestScore) { bestScore = score; bestPd = pd; bestQfam = (uint32_t)qf; }
    }
    if (!bestPd) { printf("vk: ningun dispositivo con cola grafica\n"); return false; }
    g_vk_pd = bestPd;
    g_vk_qfam = bestQfam;
    vkf::vkGetPhysicalDeviceProperties(g_vk_pd, &g_vk_props);
    VkPhysicalDeviceFeatures availFeats{};
    vkf::vkGetPhysicalDeviceFeatures(g_vk_pd, &availFeats);
    vkf::vkGetPhysicalDeviceMemoryProperties(g_vk_pd, &g_vk_mprops);

    // Enable only the features we use and the device supports
    memset(&g_vk_feats, 0, sizeof(g_vk_feats));
    if (availFeats.dualSrcBlend) g_vk_feats.dualSrcBlend = VK_TRUE;
    if (availFeats.depthClamp) g_vk_feats.depthClamp = VK_TRUE;
    if (availFeats.samplerAnisotropy) g_vk_feats.samplerAnisotropy = VK_TRUE;
    if (availFeats.independentBlend) g_vk_feats.independentBlend = VK_TRUE;
    if (availFeats.depthBiasClamp) g_vk_feats.depthBiasClamp = VK_TRUE;
    if (availFeats.sampleRateShading) g_vk_feats.sampleRateShading = VK_TRUE;
    if (availFeats.shaderImageGatherExtended) g_vk_feats.shaderImageGatherExtended = VK_TRUE;

    // Pick depth+stencil format supporting attachment + sampling
    auto fmt_ok = [](VkFormat f, VkFormatFeatureFlags req) {
        VkFormatProperties fp{};
        vkf::vkGetPhysicalDeviceFormatProperties(g_vk_pd, f, &fp);
        return (fp.optimalTilingFeatures & req) == req;
    };
    const VkFormatFeatureFlags dsReq = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if (fmt_ok(VK_FORMAT_D24_UNORM_S8_UINT, dsReq)) g_vk_depth_fmt = VK_FORMAT_D24_UNORM_S8_UINT;
    else if (fmt_ok(VK_FORMAT_D32_SFLOAT_S8_UINT, dsReq)) g_vk_depth_fmt = VK_FORMAT_D32_SFLOAT_S8_UINT;
    else g_vk_depth_fmt = VK_FORMAT_D24_UNORM_S8_UINT;

    g_vk_has_r11g11b10 = fmt_ok(VK_FORMAT_B10G11R11_UFLOAT_PACK32,
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);

    std::vector<const char*> devExts;
    if (!g_vk_headless) devExts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

    float qPrio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = g_vk_qfam;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qPrio;

    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)devExts.size();
    dci.ppEnabledExtensionNames = devExts.data();
    dci.pEnabledFeatures = &g_vk_feats;

    if (vkf::vkCreateDevice(g_vk_pd, &dci, nullptr, &g_vk_dev) != VK_SUCCESS) {
        printf("vk: vkCreateDevice fallo\n");
        return false;
    }

#define X(n) vkf::n = (PFN_##n)vkf::vkGetDeviceProcAddr(g_vk_dev, #n);
    TTT_VK_DEV_FUNCS
#undef X

    vkf::vkGetDeviceQueue(g_vk_dev, g_vk_qfam, 0, &g_vk_queue);

    // Semaphores for swapchain sync
    for (int i = 0; i < VK_INFLIGHT; i++) {
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkf::vkCreateSemaphore(g_vk_dev, &sci, nullptr, &g_vk_sem_avail[i]);
        vkf::vkCreateSemaphore(g_vk_dev, &sci, nullptr, &g_vk_sem_done[i]);
    }

    // Per-thread command recording contexts (GPU render thread & main window thread)
    if (!vk_rec_init(g_vk_rec_gpu, 12ull << 20, 24ull << 20, 32ull << 20)) return false;
    if (!vk_rec_init(g_vk_rec_win,  4ull << 20,  4ull << 20, 16ull << 20)) return false;

    g_vk_spv_hash = 0xCBF29CE484222325ull;
    if (!vk_build_progs()) return false;
    vk_pc_load();   // after the shader modules: the file is tied to their hash
    vk_make_dummies();

    int dw = 1280, dh = 720;
    if (g_vk_headless) {
        const char* se = getenv("TTT_NATIVE_VK_SIZE");
        if (!se) se = getenv("TTT_NATIVE_EGL_SIZE");
        int a = 0, b = 0;
        if (se && sscanf(se, "%dx%d", &a, &b) == 2 && a > 63 && b > 63) { dw = a; dh = b; }
    } else {
        vk_drawable(win, &dw, &dh);
    }
    if (!vk_create_swapchain(dw, dh)) return false;

    snprintf(g_vk_devname, sizeof(g_vk_devname), "%s", g_vk_props.deviceName);
    snprintf(g_vk_drvinfo, sizeof(g_vk_drvinfo), "Vulkan %u.%u.%u",
        VK_API_VERSION_MAJOR(g_vk_props.apiVersion), VK_API_VERSION_MINOR(g_vk_props.apiVersion), VK_API_VERSION_PATCH(g_vk_props.apiVersion));
    printf("vk: %s | %s | swapchain %dx%d | dualSrc=%d depthClamp=%d aniso=%.0fx | depth=%s\n",
        g_vk_devname, g_vk_drvinfo, g_vk_sc_w, g_vk_sc_h,
        (int)g_vk_feats.dualSrcBlend, (int)g_vk_feats.depthClamp, vk_max_aniso(),
        g_vk_depth_fmt == VK_FORMAT_D24_UNORM_S8_UINT ? "D24S8" : "D32S8");
    fflush(stdout);
    g_vk_ok = true;
    vk_pc_start();
    return true;
}

void vk_shutdown() {
    if (!g_vk_ok) return;
    g_vk_ok = false;
    vk_pc_stop();
    vk_wait_idle();
    vk_destroy_swapchain();
    if (g_vk_surf) { vkf::vkDestroySurfaceKHR(g_vk_inst, g_vk_surf, nullptr); g_vk_surf = VK_NULL_HANDLE; }
    // Process exits shortly after shutdown; OS reclaims remaining device handles cleanly
}

void vk_surface_suspend() {
    if (!g_vk_ok || g_vk_headless) return;
    vk_pc_save();   // Android may kill the app while it is in the background
    vk_wait_idle();
    vk_destroy_swapchain();
    if (g_vk_surf) { vkf::vkDestroySurfaceKHR(g_vk_inst, g_vk_surf, nullptr); g_vk_surf = VK_NULL_HANDLE; }
    g_vk_sc_suspended = true;
}

bool vk_surface_resume(TttVkWindow win) {
    if (!g_vk_ok || g_vk_headless) return true;
    g_vk_win = win;
    g_vk_sc_suspended = false;
    if (!g_vk_surf) {
#ifdef _WIN32
        VkWin32SurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        sci.hinstance = GetModuleHandleA(nullptr);
        sci.hwnd = win;
        if (!vkf::CreateWin32SurfaceKHR || vkf::CreateWin32SurfaceKHR(g_vk_inst, &sci, nullptr, &g_vk_surf) != VK_SUCCESS) return false;
#else
        if (!SDL_Vulkan_CreateSurface(win, g_vk_inst, &g_vk_surf)) {
            printf("vk: no pude recrear superficie al volver: %s\n", SDL_GetError());
            return false;
        }
#endif
    }
    int dw = 0, dh = 0;
    vk_drawable(win, &dw, &dh);
    return vk_create_swapchain(dw, dh);
}

uint32_t vk_dummy_white() { return g_vk_white; }
uint32_t vk_dummy_black() { return g_vk_black; }
uint32_t vk_dummy_depth() { return g_vk_ddepth; }
VkRec& vk_rec_gpu() { return g_vk_rec_gpu; }
VkRec& vk_rec_win() { return g_vk_rec_win; }
VkPipelineLayout vk_prog_layout(VkProgId id) { return g_vk_progs[id].pl; }

// ---- Native Vulkan Compute Resident Mesh Pipeline (gr_*) ----
struct VkGrBuf {
    VkBuffer buf = VK_NULL_HANDLE;
    VkMemAlloc mem{};
    size_t cap = 0;
};
static bool g_vk_gr_ready = false;
static uint32_t g_vk_gr_mcap = 0;
static VkBuffer g_vk_gr_gm = VK_NULL_HANDLE;
static VkMemAlloc g_vk_gr_gm_mem{};
static size_t g_vk_gr_gm_cap = 0;
static VkGrBuf g_vk_gr_gp[VK_INFLIGHT];
static VkGrBuf g_vk_gr_out[VK_INFLIGHT];
static VkDescriptorPool g_vk_gr_dpool = VK_NULL_HANDLE;
static VkDescriptorSetLayout g_vk_gr_dsl = VK_NULL_HANDLE;
static VkPipelineLayout g_vk_gr_pl = VK_NULL_HANDLE;
static VkPipeline g_vk_gr_pipe = VK_NULL_HANDLE;
static VkDescriptorSet g_vk_gr_ds[VK_INFLIGHT]{};
static bool g_vk_gr_gm_written = false;

static bool vk_gr_buf_make(VkGrBuf& b, size_t cap, VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = cap;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkf::vkCreateBuffer(g_vk_dev, &bi, nullptr, &b.buf) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkf::vkGetBufferMemoryRequirements(g_vk_dev, b.buf, &mr);
    b.mem = vk_mem_alloc(mr, props, false);
    if (!b.mem.mem) { vkf::vkDestroyBuffer(g_vk_dev, b.buf, nullptr); b.buf = VK_NULL_HANDLE; return false; }
    vkf::vkBindBufferMemory(g_vk_dev, b.buf, b.mem.mem, b.mem.offset);
    b.cap = cap;
    return true;
}

static void vk_gr_buf_free_defer(VkGrBuf& b) {
    if (!b.buf && !b.mem.mem) return;
    VkDeferItem it{}; it.buf = b.buf; it.mem = b.mem;
    vk_defer_push(it);
    b.buf = VK_NULL_HANDLE; b.mem = {}; b.cap = 0;
}

static void vk_gr_ds_update(int slot) {
    VkDescriptorBufferInfo bi[3]{};
    bi[0] = {g_vk_gr_gm, 0, g_vk_gr_gm_cap};
    bi[1] = {g_vk_gr_gp[slot].buf, 0, g_vk_gr_gp[slot].cap};
    bi[2] = {g_vk_gr_out[slot].buf, 0, g_vk_gr_out[slot].cap};
    VkWriteDescriptorSet ws[3]{};
    for (int i = 0; i < 3; i++) {
        ws[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[i].dstSet = g_vk_gr_ds[slot];
        ws[i].dstBinding = (uint32_t)i;
        ws[i].descriptorCount = 1;
        ws[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        ws[i].pBufferInfo = &bi[i];
    }
    vkf::vkUpdateDescriptorSets(g_vk_dev, 3, ws, 0, nullptr);
}

bool vk_gr_init(uint32_t* outMcap, uint32_t* outPcap) {
    if (g_vk_gr_ready) {
        if (outMcap) *outMcap = g_vk_gr_mcap;
        if (outPcap) *outPcap = 4096;
        return true;
    }
    if (!g_vk_dev || !vkf::vkCreateComputePipelines || !vkf::vkCmdDispatch) return false;
    uint64_t maxSsbo = g_vk_props.limits.maxStorageBufferRange;
    if (maxSsbo < (16ull << 20)) return false;
    // GR_MT = 7 vec4s = 112 bytes per vertex; cap at 262144 verts (~28 MB)
    uint32_t mcap = (uint32_t)std::min<uint64_t>(1u << 18, maxSsbo / 112ull);
    size_t gmCap = (size_t)mcap * 112ull;

    VkGrBuf gmTmp{};
    if (!vk_gr_buf_make(gmTmp, gmCap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
        printf("vk: gr_init fallo creando buffer gm (%zu MB)\n", gmCap >> 20);
        return false;
    }
    g_vk_gr_gm = gmTmp.buf; g_vk_gr_gm_mem = gmTmp.mem; g_vk_gr_gm_cap = gmTmp.cap;

    for (int i = 0; i < VK_INFLIGHT; i++) {
        if (!vk_gr_buf_make(g_vk_gr_gp[i], 8ull << 20, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) return false;
        if (!vk_gr_buf_make(g_vk_gr_out[i], 24ull << 20, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return false;
    }

    VkDescriptorSetLayoutBinding b[3]{};
    for (uint32_t i = 0; i < 3; i++) {
        b[i].binding = i;
        b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dci.bindingCount = 3; dci.pBindings = b;
    if (vkf::vkCreateDescriptorSetLayout(g_vk_dev, &dci, nullptr, &g_vk_gr_dsl) != VK_SUCCESS) return false;

    VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(VkPushGr)};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 1; plci.pSetLayouts = &g_vk_gr_dsl;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkf::vkCreatePipelineLayout(g_vk_dev, &plci, nullptr, &g_vk_gr_pl) != VK_SUCCESS) return false;

    VkShaderModule sm = vk_make_sm(VKSPV_GR_CS, sizeof(VKSPV_GR_CS));
    if (!sm) return false;
    VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cpci.stage.module = sm;
    cpci.stage.pName = "main";
    cpci.layout = g_vk_gr_pl;
    VkResult res = vkf::vkCreateComputePipelines(g_vk_dev, g_vk_pcache, 1, &cpci, nullptr, &g_vk_gr_pipe);
    vkf::vkDestroyShaderModule(g_vk_dev, sm, nullptr);
    if (res != VK_SUCCESS || !g_vk_gr_pipe) {
        printf("vk: gr_init fallo creando pipeline de computo (%d)\n", (int)res);
        return false;
    }

    VkDescriptorPoolSize dps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 * VK_INFLIGHT};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = VK_INFLIGHT; dpci.poolSizeCount = 1; dpci.pPoolSizes = &dps;
    if (vkf::vkCreateDescriptorPool(g_vk_dev, &dpci, nullptr, &g_vk_gr_dpool) != VK_SUCCESS) return false;
    VkDescriptorSetLayout dsls[VK_INFLIGHT];
    for (int i = 0; i < VK_INFLIGHT; i++) dsls[i] = g_vk_gr_dsl;
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool = g_vk_gr_dpool; dsai.descriptorSetCount = VK_INFLIGHT; dsai.pSetLayouts = dsls;
    if (vkf::vkAllocateDescriptorSets(g_vk_dev, &dsai, g_vk_gr_ds) != VK_SUCCESS) return false;
    for (int i = 0; i < VK_INFLIGHT; i++) vk_gr_ds_update(i);

    g_vk_gr_mcap = mcap;
    g_vk_gr_ready = true;
    g_vk_gr_gm_written = false;
    if (outMcap) *outMcap = mcap;
    if (outPcap) *outPcap = 4096;
    printf("vk: gpu_res por computo listo (mallas hasta %u vertices, 4096 prims/vaciado, gm %zu MB)\n", mcap, gmCap >> 20);
    fflush(stdout);
    return true;
}

bool vk_gr_upload_gm(VkRec& r, const float* mstage, size_t mstageFloats, const VkGrCopyRegion* ups, size_t nUps, size_t mtVec4) {
    if (!g_vk_gr_ready || !nUps || !mstageFloats) return true;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    size_t nb = mstageFloats * 4;
    VkBuffer sb = VK_NULL_HANDLE; VkDeviceSize soff = 0;
    void* dst = vk_ring_alloc(r, r.slots[r.slotIdx].stg, nb, 16, &sb, &soff);
    if (!dst) return false;
    memcpy(dst, mstage, nb);
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;

    if (g_vk_gr_gm_written) {
        VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        bb.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        bb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bb.buffer = g_vk_gr_gm; bb.offset = 0; bb.size = VK_WHOLE_SIZE;
        vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &bb, 0, nullptr);
    }
    static thread_local std::vector<VkBufferCopy> regs;
    regs.resize(nUps);
    size_t stride = mtVec4 * 16;
    for (size_t i = 0; i < nUps; i++) {
        regs[i].srcOffset = soff + (VkDeviceSize)ups[i].off * 4;
        regs[i].dstOffset = (VkDeviceSize)ups[i].slot * stride;
        regs[i].size = (VkDeviceSize)ups[i].n * stride;
    }
    vkf::vkCmdCopyBuffer(cmd, sb, g_vk_gr_gm, (uint32_t)regs.size(), regs.data());
    VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    bb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    bb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.buffer = g_vk_gr_gm; bb.offset = 0; bb.size = VK_WHOLE_SIZE;
    vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 1, &bb, 0, nullptr);
    g_vk_gr_gm_written = true;
    return true;
}

void vk_gr_ensure_slot(VkRec& r, size_t gpBytes, uint32_t nv) {
    if (!g_vk_gr_ready || !r.recording) return;
    VkRecSlot& sl = r.slots[r.slotIdx];
    size_t gpOff = (sl.grGpPos + 255u) & ~255ull;
    size_t outVtx = (sl.grOutVtxPos + 15u) & ~15ull;
    if ((gpOff + gpBytes > g_vk_gr_gp[r.slotIdx].cap && sl.grGpPos > 0) ||
        ((outVtx + nv) * 88ull > g_vk_gr_out[r.slotIdx].cap && sl.grOutVtxPos > 0)) {
        vk_rec_submit(r);
        vk_rec_begin(r);
    }
}

VkBuffer vk_gr_dispatch(VkRec& r, const float* gpData, size_t gpBytes, VkPushGr& pc, VkDeviceSize* outVboOff) {
    if (!g_vk_gr_ready || !pc.nv || !pc.np) return VK_NULL_HANDLE;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    int s = r.slotIdx;
    VkRecSlot& sl = r.slots[s];
    size_t gpOff = (sl.grGpPos + 255u) & ~255ull;
    size_t outVtx = (sl.grOutVtxPos + 15u) & ~15ull;
    size_t outNeed = (size_t)pc.nv * 88ull;
    bool dsDirty = false;
    if (gpOff + gpBytes > g_vk_gr_gp[s].cap) {
        if (sl.grGpPos == 0) {
            size_t ncap = std::max<size_t>(gpBytes + gpBytes / 2, 8u << 20);
            vk_gr_buf_free_defer(g_vk_gr_gp[s]);
            if (!vk_gr_buf_make(g_vk_gr_gp[s], ncap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) return VK_NULL_HANDLE;
            dsDirty = true;
        } else {
            vk_rec_submit(r);
            vk_rec_begin(r);
            return vk_gr_dispatch(r, gpData, gpBytes, pc, outVboOff);
        }
    }
    if ((outVtx + pc.nv) * 88ull > g_vk_gr_out[s].cap) {
        if (sl.grOutVtxPos == 0) {
            size_t ncap = std::max<size_t>(outNeed + outNeed / 2, 24u << 20);
            vk_gr_buf_free_defer(g_vk_gr_out[s]);
            if (!vk_gr_buf_make(g_vk_gr_out[s], ncap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return VK_NULL_HANDLE;
            dsDirty = true;
        } else {
            vk_rec_submit(r);
            vk_rec_begin(r);
            return vk_gr_dispatch(r, gpData, gpBytes, pc, outVboOff);
        }
    }
    if (dsDirty) vk_gr_ds_update(s);
    memcpy((uint8_t*)g_vk_gr_gp[s].mem.mapped + gpOff, gpData, gpBytes);
    pc.gpBase = (uint32_t)(gpOff >> 4);
    pc.outBase = (uint32_t)outVtx;
    VkDeviceSize outOff = (VkDeviceSize)outVtx * 88ull;
    if (outVboOff) *outVboOff = outOff;
    sl.grGpPos = gpOff + gpBytes;
    sl.grOutVtxPos = outVtx + pc.nv;

    VkCommandBuffer cmd = r.slots[s].cmd;
    vkf::vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_vk_gr_pipe);
    vkf::vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_vk_gr_pl, 0, 1, &g_vk_gr_ds[s], 0, nullptr);
    vkf::vkCmdPushConstants(cmd, g_vk_gr_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(VkPushGr), &pc);
    vkf::vkCmdDispatch(cmd, (pc.nv + 63u) >> 6, 1, 1);

    VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    bb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    bb.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.buffer = g_vk_gr_out[s].buf; bb.offset = outOff; bb.size = outNeed;
    vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 0, nullptr, 1, &bb, 0, nullptr);
    return g_vk_gr_out[s].buf;
}

bool vk_gr_readback(VkRec& r, VkBuffer srcBuf, VkDeviceSize srcOff, size_t bytes, void* dst) {
    if (!g_vk_gr_ready || !srcBuf || !bytes || !dst) return false;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    VkBuffer sb = VK_NULL_HANDLE; VkDeviceSize soff = 0;
    void* mapped = vk_ring_alloc(r, r.slots[r.slotIdx].stg, bytes, 16, &sb, &soff);
    if (!mapped) return false;
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    bb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    bb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    bb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.buffer = srcBuf; bb.offset = srcOff; bb.size = bytes;
    vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &bb, 0, nullptr);
    VkBufferCopy reg{srcOff, soff, bytes};
    vkf::vkCmdCopyBuffer(cmd, srcBuf, sb, 1, &reg);
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    vk_rec_submit(r, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, true);
    memcpy(dst, mapped, bytes);
    vk_rec_begin(r);
    return true;
}

uint32_t vk_tex_alloc_id() {
    std::lock_guard<std::mutex> lk(g_vk_tex_mx);
    uint32_t id = 0;
    if (!g_vk_tex_free_ids.empty()) {
        id = g_vk_tex_free_ids.back();
        g_vk_tex_free_ids.pop_back();
    } else if (g_vk_tex_next < VK_MAX_TEX) {
        id = g_vk_tex_next++;
    }
    if (id) {
        g_vk_texs[id] = VkTexObj{};
        g_vk_texs[id].alive = true;
    }
    return id;
}

VkTexObj* vk_tex_get(uint32_t id) {
    if (id == 0 || id >= VK_MAX_TEX) return nullptr;
    return &g_vk_texs[id];
}

static void vk_tex_release_gpu(VkTexObj& t) {
    if (!t.img) return;
    // Purge cached framebuffers referencing this texture's views
    {
        std::lock_guard<std::mutex> lk(g_vk_cache_mx);
        for (auto it = g_vk_fbs.begin(); it != g_vk_fbs.end();) {
            if ((t.view && (it->first.col == t.view || it->first.dep == t.view)) ||
                (t.depthView && it->first.dep == t.depthView)) {
                VkDeferItem df{};
                df.fb = it->second;
                vk_defer_push(df);
                it = g_vk_fbs.erase(it);
            } else ++it;
        }
    }
    VkDeferItem df{};
    df.img = t.img;
    df.view = t.view;
    df.view2 = t.depthView;
    df.mem = t.mem;
    vk_defer_push(df);
    t.img = VK_NULL_HANDLE;
    t.view = VK_NULL_HANDLE;
    t.depthView = VK_NULL_HANDLE;
    t.mem = {};
    t.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    t.w = t.h = 0;
}

void vk_tex_free(uint32_t id) {
    if (id == 0 || id >= VK_MAX_TEX) return;
    std::lock_guard<std::mutex> lk(g_vk_tex_mx);
    VkTexObj& t = g_vk_texs[id];
    if (!t.alive) return;
    vk_tex_release_gpu(t);
    t.alive = false;
    g_vk_tex_free_ids.push_back(id);
}

bool vk_tex_create(uint32_t id, int w, int h, int mips, VkFmtId fmtId, VkImageUsageFlags usage, int samples, bool isTarget) {
    VkTexObj* tp = vk_tex_get(id);
    if (!tp || w < 1 || h < 1) return false;
    if (mips < 1) mips = 1;
    VkFormat vkfmt = vk_fmt_to_vk(fmtId);
    if (tp->img && tp->w == w && tp->h == h && tp->mips == mips && tp->fmt == vkfmt && tp->samples == samples)
        return true;
    vk_tex_release_gpu(*tp);

    VkSampleCountFlagBits sc = samples >= 8 ? VK_SAMPLE_COUNT_8_BIT : samples >= 4 ? VK_SAMPLE_COUNT_4_BIT : samples >= 2 ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = vkfmt;
    ici.extent = {(uint32_t)w, (uint32_t)h, 1};
    ici.mipLevels = (uint32_t)mips;
    ici.arrayLayers = 1;
    ici.samples = sc;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkf::vkCreateImage(g_vk_dev, &ici, nullptr, &tp->img) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkf::vkGetImageMemoryRequirements(g_vk_dev, tp->img, &mr);
    tp->mem = vk_mem_alloc(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
    if (!tp->mem.mem) { vkf::vkDestroyImage(g_vk_dev, tp->img, nullptr); tp->img = VK_NULL_HANDLE; return false; }
    vkf::vkBindImageMemory(g_vk_dev, tp->img, tp->mem.mem, tp->mem.offset);

    bool isDepth = (fmtId == VKF_DEPTH);
    tp->aspect = isDepth ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    iv.image = tp->img;
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = vkfmt;
    iv.subresourceRange = {tp->aspect, 0, (uint32_t)mips, 0, 1};
    vkf::vkCreateImageView(g_vk_dev, &iv, nullptr, &tp->view);
    if (isDepth) {
        iv.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        vkf::vkCreateImageView(g_vk_dev, &iv, nullptr, &tp->depthView);
    }
    tp->fmt = vkfmt;
    tp->fmtId = fmtId;
    tp->w = w; tp->h = h; tp->mips = mips; tp->samples = samples;
    tp->isTarget = isTarget;
    tp->layout = VK_IMAGE_LAYOUT_UNDEFINED;
    tp->gen = g_vk_tex_gen.fetch_add(1);
    return true;
}

void vk_tex_transition(VkCommandBuffer cmd, VkTexObj& t, VkImageLayout newLayout) {
    if (!t.img || t.layout == newLayout) return;
    // A new image may sit on the memory of a freed one: zero it on first use, or whatever is only partly written shows old pixels
    if (t.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
        vk_img_barrier(cmd, t.img, t.aspect, t.mips, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        t.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        VkImageSubresourceRange rg{t.aspect, 0, (uint32_t)t.mips, 0, 1};
        if (t.aspect & VK_IMAGE_ASPECT_COLOR_BIT) { VkClearColorValue z{}; vkf::vkCmdClearColorImage(cmd, t.img, t.layout, &z, 1, &rg); }
        else { VkClearDepthStencilValue z{}; vkf::vkCmdClearDepthStencilImage(cmd, t.img, t.layout, &z, 1, &rg); }
        if (newLayout == t.layout) {   // the caller writes next: order the two transfers
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
            return;
        }
    }
    vk_img_barrier(cmd, t.img, t.aspect, t.mips, t.layout, newLayout);
    t.layout = newLayout;
}

VkSampler vk_sampler_for(const VkTexObj& t) {
    VkSamplerKey k{};
    k.minF = t.minFilter;
    k.magF = t.magFilter;
    k.mipM = t.mipMode;
    k.wrapU = t.wrapU;
    k.wrapV = t.wrapV;
    k.maxLvl = (uint8_t)std::clamp(t.maxLevel, 0, 15);
    k.anisoI = (uint8_t)std::clamp((int)(t.aniso + 0.5f), 1, (int)vk_max_aniso());
    k.biasQ = (int16_t)std::clamp((int)(t.lodBias * 16.0f), -256, 256);

    std::lock_guard<std::mutex> lk(g_vk_cache_mx);
    auto it = g_vk_samplers.find(k);
    if (it != g_vk_samplers.end()) return it->second;

    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.magFilter = k.magF ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    ci.minFilter = k.minF ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    ci.mipmapMode = (k.mipM >= 2) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ci.addressModeU = k.wrapU ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.addressModeV = k.wrapV ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.mipLodBias = k.mipM ? (float)k.biasQ / 16.0f : 0.0f;
    ci.anisotropyEnable = (g_vk_feats.samplerAnisotropy && k.anisoI > 1 && k.mipM > 0) ? VK_TRUE : VK_FALSE;
    ci.maxAnisotropy = (float)k.anisoI;
    ci.minLod = 0.0f;
    ci.maxLod = k.mipM ? (float)k.maxLvl : 0.0f;
    ci.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    VkSampler s = VK_NULL_HANDLE;
    vkf::vkCreateSampler(g_vk_dev, &ci, nullptr, &s);
    g_vk_samplers[k] = s;
    return s;
}

void vk_gc_deferred() {
    std::lock_guard<std::mutex> lk(g_vk_defer_mx);
    uint64_t doneGpu = g_vk_rec_gpu.nDone.load(), doneWin = g_vk_rec_win.nDone.load();
    size_t w = 0;
    for (size_t i = 0; i < g_vk_defer.size(); i++) {
        auto& d = g_vk_defer[i];
        if (d.needGpu <= doneGpu && d.needWin <= doneWin) {
            if (d.fb) vkf::vkDestroyFramebuffer(g_vk_dev, d.fb, nullptr);
            if (d.view) vkf::vkDestroyImageView(g_vk_dev, d.view, nullptr);
            if (d.view2) vkf::vkDestroyImageView(g_vk_dev, d.view2, nullptr);
            if (d.img) vkf::vkDestroyImage(g_vk_dev, d.img, nullptr);
            if (d.buf) vkf::vkDestroyBuffer(g_vk_dev, d.buf, nullptr);
            if (d.mem.mem) vk_mem_free(d.mem);
        } else {
            if (w != i) g_vk_defer[w] = d;
            w++;
        }
    }
    g_vk_defer.resize(w);
}

void vk_rec_begin(VkRec& r) {
    if (r.recording) return;
    VkRecSlot& s = r.slots[r.slotIdx];
    if (s.submitted) {
        vkf::vkWaitForFences(g_vk_dev, 1, &s.fence, VK_TRUE, UINT64_MAX);
        uint64_t prev = g_vk_done_serial.load();
        while (s.serial > prev && !g_vk_done_serial.compare_exchange_weak(prev, s.serial)) {}
        vk_rec_done(r, s.ord);
        s.submitted = false;
    }
    vk_gc_deferred();
    s.ord = r.nBegun.fetch_add(1) + 1;
    vkf::vkResetFences(g_vk_dev, 1, &s.fence);
    vkf::vkResetCommandPool(g_vk_dev, s.pool, 0);
    for (auto dp : s.dpools) vkf::vkResetDescriptorPool(g_vk_dev, dp, 0);
    s.dpoolCur = 0;
    s.ubo.pos = 0;
    s.vbo.pos = 0;
    s.stg.pos = 0;
    s.grGpPos = 0;
    s.grOutVtxPos = 0;
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkf::vkBeginCommandBuffer(s.cmd, &bi);
    r.recording = true;
    r.inPass = false;
    r.curPipe = VK_NULL_HANDLE;
    r.curProg = 0;
    r.dsCacheGen++;
    if (r.dsCacheGen == 0) { memset(r.dsCache, 0, sizeof(r.dsCache)); r.dsCacheGen = 1; }
    r.boundDs = VK_NULL_HANDLE;
    r.boundPl = VK_NULL_HANDLE;
    r.boundDynOff = 0xFFFFFFFFu;
    r.boundHasUbo = false;
    r.dynValid = 0;
    r.boundVbo = VK_NULL_HANDLE;
    r.boundIbo = VK_NULL_HANDLE;
    r.lastUboBuf = VK_NULL_HANDLE;
    r.lastUboSz = 0;
}

void vk_rec_end_pass(VkRec& r) {
    if (!r.inPass) return;
    VkRecSlot& s = r.slots[r.slotIdx];
    vkf::vkCmdEndRenderPass(s.cmd);
    r.inPass = false;
    r.curPipe = VK_NULL_HANDLE;
    r.curProg = 0;
    r.curRp = VK_NULL_HANDLE;
    r.curAreaW = 0;
    r.curAreaH = 0;
    r.boundDs = VK_NULL_HANDLE;
    r.boundPl = VK_NULL_HANDLE;
    r.boundDynOff = 0xFFFFFFFFu;
}

uint64_t vk_rec_submit(VkRec& r, VkSemaphore waitSem, VkPipelineStageFlags waitStage, VkSemaphore sigSem, bool waitFinish) {
    if (!r.recording) return g_vk_serial.load();
    vk_rec_end_pass(r);
    VkRecSlot& s = r.slots[r.slotIdx];
    vkf::vkEndCommandBuffer(s.cmd);
    r.recording = false;

    uint64_t ser = g_vk_serial.fetch_add(1);
    s.serial = ser;
    s.submitted = true;

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    if (waitSem) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &waitSem; si.pWaitDstStageMask = &waitStage; }
    si.commandBufferCount = 1;
    si.pCommandBuffers = &s.cmd;
    if (sigSem) { si.signalSemaphoreCount = 1; si.pSignalSemaphores = &sigSem; }

    {
        std::lock_guard<std::mutex> lk(g_vk_qmx);
        vkf::vkQueueSubmit(g_vk_queue, 1, &si, s.fence);
        r.nSent.store(s.ord);
    }
    if (waitFinish) {
        vkf::vkWaitForFences(g_vk_dev, 1, &s.fence, VK_TRUE, UINT64_MAX);
        uint64_t prev = g_vk_done_serial.load();
        while (ser > prev && !g_vk_done_serial.compare_exchange_weak(prev, ser)) {}
        vk_rec_done(r, s.ord);
        s.submitted = false;
        vk_gc_deferred();
    }
    r.slotIdx = (r.slotIdx + 1) % VK_INFLIGHT;
    return ser;
}

void vk_wait_serial(uint64_t serial) {
    if (!serial || serial <= g_vk_done_serial.load()) return;
    // Prefer exact serial match in win/gpu recs, else earliest submitted serial >= target
    VkFence bestF = VK_NULL_HANDLE;
    uint64_t bestSer = UINT64_MAX, bestOrd = 0;
    VkRec* bestRec = nullptr;
    for (VkRec* rp : {&g_vk_rec_win, &g_vk_rec_gpu}) {
        for (int i = 0; i < VK_INFLIGHT; i++) {
            auto& s = rp->slots[i];
            if (s.submitted && s.serial >= serial && s.serial < bestSer) {
                bestSer = s.serial;
                bestF = s.fence;
                bestOrd = s.ord;
                bestRec = rp;
            }
        }
    }
    if (bestF) {
        vkf::vkWaitForFences(g_vk_dev, 1, &bestF, VK_TRUE, UINT64_MAX);
        uint64_t prev = g_vk_done_serial.load();
        while (bestSer > prev && !g_vk_done_serial.compare_exchange_weak(prev, bestSer)) {}
        vk_rec_done(*bestRec, bestOrd);
    }
}

void vk_wait_idle() {
    if (!g_vk_dev) return;
    std::lock_guard<std::mutex> lk(g_vk_qmx);
    vkf::vkDeviceWaitIdle(g_vk_dev);
    g_vk_done_serial.store(g_vk_serial.load() + 10);
    for (VkRec* r : {&g_vk_rec_gpu, &g_vk_rec_win}) vk_rec_done(*r, r->nSent.load());   // the queue lock is held: nothing else gets sent
    vk_gc_deferred();
}

void* vk_ring_alloc(VkRec& r, VkRingBuf& rb, size_t bytes, size_t align, VkBuffer* outBuf, VkDeviceSize* outOff) {
    size_t a = std::max(align, (size_t)g_vk_props.limits.minUniformBufferOffsetAlignment);
    size_t off = (rb.pos + a - 1) & ~(a - 1);
    if (off + bytes > rb.cap) {
        // Flush current command buffer and switch to next slot (preserve pass if needed)
        bool wasPass = r.inPass;
        uint32_t col = r.curColTex, dep = r.curDepTex;
        int oh = r.curH, aw = r.curAreaW, ah = r.curAreaH;
        vk_rec_submit(r);
        vk_rec_begin(r);
        if (wasPass && col) vk_ensure_pass_tex_ex(r, col, dep, oh, aw, ah, aw, ah);
        VkRingBuf& nrb = (&rb == &r.slots[(r.slotIdx + VK_INFLIGHT - 1) % VK_INFLIGHT].ubo) ? r.slots[r.slotIdx].ubo
                       : (&rb == &r.slots[(r.slotIdx + VK_INFLIGHT - 1) % VK_INFLIGHT].vbo) ? r.slots[r.slotIdx].vbo
                       : r.slots[r.slotIdx].stg;
        if (bytes > nrb.cap) return nullptr;
        *outBuf = nrb.buf;
        *outOff = 0;
        nrb.pos = bytes;
        return nrb.ptr;
    }
    *outBuf = rb.buf;
    *outOff = off;
    rb.pos = off + bytes;
    return rb.ptr + off;
}

bool vk_upload_ubo(VkRec& r, const void* data, size_t sz, VkBuffer* outBuf, uint32_t* outOff) {
    vk_rec_begin(r);
    VkDeviceSize off = 0;
    void* p = vk_ring_alloc(r, r.slots[r.slotIdx].ubo, sz, 256, outBuf, &off);
    if (!p) return false;
    memcpy(p, data, sz);
    *outOff = (uint32_t)off;
    if (sz <= sizeof(r.lastUboData)) {
        memcpy(r.lastUboData, data, sz);
        r.lastUboBuf = *outBuf;
        r.lastUboOff = *outOff;
        r.lastUboSz = sz;
    } else {
        r.lastUboBuf = VK_NULL_HANDLE;
        r.lastUboSz = 0;
    }
    return true;
}

bool vk_upload_ubo_dedup(VkRec& r, const void* data, size_t sz, VkBuffer* outBuf, uint32_t* outOff) {
    vk_rec_begin(r);
    VkRecSlot& s = r.slots[r.slotIdx];
    if (sz <= sizeof(r.lastUboData) && r.lastUboBuf == s.ubo.buf && r.lastUboSz == sz && memcmp(r.lastUboData, data, sz) == 0) {
        *outBuf = r.lastUboBuf;
        *outOff = r.lastUboOff;
        return true;
    }
    return vk_upload_ubo(r, data, sz, outBuf, outOff);
}

bool vk_upload_vbo(VkRec& r, const void* data, size_t sz, VkBuffer* outBuf, VkDeviceSize* outOff) {
    vk_rec_begin(r);
    void* p = vk_ring_alloc(r, r.slots[r.slotIdx].vbo, sz, 16, outBuf, outOff);
    if (!p) return false;
    memcpy(p, data, sz);
    return true;
}

void vk_tex_upload(VkRec& rec, uint32_t id, int level, int x, int y, int w, int h, const void* data, int rowPixels, bool genMips, bool finalRead) {
    VkTexObj* t = vk_tex_get(id);
    if (!t || !t->img || !data || w < 1 || h < 1) return;
    vk_rec_begin(rec);
    vk_rec_end_pass(rec);

    int bpp = (t->fmtId == VKF_R8) ? 1 : (t->fmtId == VKF_R16F) ? 2 : (t->fmtId == VKF_RGBA16F) ? 8 : 4;
    size_t rowBytes = (size_t)w * bpp;
    size_t total = rowBytes * (size_t)h;

    VkBuffer sb = VK_NULL_HANDLE;
    VkDeviceSize soff = 0;
    void* dst = vk_ring_alloc(rec, rec.slots[rec.slotIdx].stg, total, 16, &sb, &soff);
    if (!dst) return;
    if (rowPixels <= 0 || rowPixels == w) {
        memcpy(dst, data, total);
    } else {
        const uint8_t* sp = (const uint8_t*)data;
        uint8_t* dp = (uint8_t*)dst;
        size_t stride = (size_t)rowPixels * bpp;
        for (int r = 0; r < h; r++) memcpy(dp + r * rowBytes, sp + r * stride, rowBytes);
    }

    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;
    vk_tex_transition(cmd, *t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.bufferOffset = soff;
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)level, 0, 1};
    reg.imageOffset = {x, y, 0};
    reg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkf::vkCmdCopyBufferToImage(cmd, sb, t->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);

    if (genMips && t->mips > 1) {
        vk_tex_gen_mips(rec, id);
    } else if (finalRead) {
        vk_tex_transition(cmd, *t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
}

void vk_tex_gen_mips(VkRec& rec, uint32_t id) {
    VkTexObj* t = vk_tex_get(id);
    if (!t || !t->img || t->mips <= 1) return;
    vk_rec_begin(rec);
    vk_rec_end_pass(rec);
    VkCommandBuffer cmd = rec.slots[rec.slotIdx].cmd;
    vk_tex_transition(cmd, *t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    int mw = t->w, mh = t->h;
    for (int i = 1; i < t->mips; i++) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = t->img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)(i - 1), 1, 0, 1};
        vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);

        int nw = std::max(1, mw >> 1), nh = std::max(1, mh >> 1);
        VkImageBlit bl{};
        bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)(i - 1), 0, 1};
        bl.srcOffsets[1] = {mw, mh, 1};
        bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)i, 0, 1};
        bl.dstOffsets[1] = {nw, nh, 1};
        vkf::vkCmdBlitImage(cmd, t->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);

        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        mw = nw; mh = nh;
    }
    // Transition last mip level
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = t->img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)(t->mips - 1), 1, 0, 1};
    vkf::vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    t->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}

VkRenderPass vk_rp_get(const VkRpKey& k) {
    std::lock_guard<std::mutex> lk(g_vk_cache_mx);
    auto it = g_vk_rps.find(k);
    if (it != g_vk_rps.end()) return it->second;

    VkAttachmentDescription atts[2]{};
    VkAttachmentReference colRef{VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depRef{VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    uint32_t nAtt = 0;
    VkSampleCountFlagBits sc = k.samples >= 8 ? VK_SAMPLE_COUNT_8_BIT : k.samples >= 4 ? VK_SAMPLE_COUNT_4_BIT : k.samples >= 2 ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    auto toLoad = [](uint8_t v) { return v == 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : v == 2 ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD; };
    auto toStore = [](uint8_t v) { return v == 1 ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE; };

    if (k.colorFmt != VKF_NONE) {
        VkAttachmentDescription& c = atts[nAtt];
        c.format = vk_fmt_to_vk((VkFmtId)k.colorFmt);
        c.samples = sc;
        c.loadOp = toLoad(k.loadCol);
        c.storeOp = toStore(k.storeCol);
        c.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        c.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        c.initialLayout = (k.loadCol == 0) ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
        c.finalLayout = k.colFinal == 1 ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : k.colFinal == 2 ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colRef.attachment = nAtt++;
    }
    if (k.depthFmt != VKF_NONE) {
        VkAttachmentDescription& d = atts[nAtt];
        d.format = vk_fmt_to_vk((VkFmtId)k.depthFmt);
        d.samples = sc;
        d.loadOp = toLoad(k.loadDep);
        d.storeOp = toStore(k.storeDep);
        d.stencilLoadOp = toLoad(k.loadSt);
        d.stencilStoreOp = toStore(k.storeSt);
        d.initialLayout = (k.loadDep == 0 || k.loadSt == 0) ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
        d.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depRef.attachment = nAtt++;
    }

    VkSubpassDescription sp{};
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    if (colRef.attachment != VK_ATTACHMENT_UNUSED) { sp.colorAttachmentCount = 1; sp.pColorAttachments = &colRef; }
    if (depRef.attachment != VK_ATTACHMENT_UNUSED) { sp.pDepthStencilAttachment = &depRef; }

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rci.attachmentCount = nAtt;
    rci.pAttachments = atts;
    rci.subpassCount = 1;
    rci.pSubpasses = &sp;
    rci.dependencyCount = 1;
    rci.pDependencies = &dep;

    VkRenderPass rp = VK_NULL_HANDLE;
    vkf::vkCreateRenderPass(g_vk_dev, &rci, nullptr, &rp);
    g_vk_rps[k] = rp;
    return rp;
}

VkFramebuffer vk_fb_get(VkRenderPass rp, VkImageView col, uint64_t colGen, VkImageView dep, uint64_t depGen, int w, int h) {
    VkFbKey k{rp, col, dep, colGen, depGen, w, h};
    std::lock_guard<std::mutex> lk(g_vk_cache_mx);
    auto it = g_vk_fbs.find(k);
    if (it != g_vk_fbs.end()) return it->second;
    VkImageView views[2];
    uint32_t n = 0;
    if (col) views[n++] = col;
    if (dep) views[n++] = dep;
    VkFramebufferCreateInfo fci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fci.renderPass = rp;
    fci.attachmentCount = n;
    fci.pAttachments = views;
    fci.width = (uint32_t)w;
    fci.height = (uint32_t)h;
    fci.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    vkf::vkCreateFramebuffer(g_vk_dev, &fci, nullptr, &fb);
    g_vk_fbs[k] = fb;
    return fb;
}

void vk_begin_pass_tex_ex(VkRec& r, uint32_t colId, uint32_t depId,
                          uint8_t loadColOp, const float clearRgba[4],
                          uint8_t loadDepOp, uint8_t loadStOp, float clearD, uint32_t clearS,
                          int overrideH, int areaW, int areaH,
                          uint8_t storeDepOp, uint8_t storeStOp) {
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    VkTexObj* ct = colId ? vk_tex_get(colId) : nullptr;
    VkTexObj* dt = depId ? vk_tex_get(depId) : nullptr;
    if (!ct && !dt) return;
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    int w = ct ? ct->w : dt->w;
    int h = overrideH > 0 ? std::min(overrideH, ct ? ct->h : dt->h) : (ct ? ct->h : dt->h);
    int aw = (areaW > 0) ? std::min(areaW, w) : w;
    int ah = (areaH > 0) ? std::min(areaH, h) : h;
    int samples = ct ? ct->samples : dt->samples;

    // Transition attachments to attachment optimal when loading (or on first-ever partial renderArea use to zero margins)
    if (ct && (loadColOp == 0 || (ct->layout == VK_IMAGE_LAYOUT_UNDEFINED && (aw < ct->w || ah < ct->h))))
        vk_tex_transition(cmd, *ct, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (dt && (loadDepOp == 0 || loadStOp == 0 || (dt->layout == VK_IMAGE_LAYOUT_UNDEFINED && (aw < dt->w || ah < dt->h))))
        vk_tex_transition(cmd, *dt, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

    VkRpKey rk{};
    rk.colorFmt = ct ? (uint8_t)ct->fmtId : VKF_NONE;
    rk.depthFmt = dt ? (uint8_t)dt->fmtId : VKF_NONE;
    rk.samples = (uint8_t)samples;
    rk.loadCol = loadColOp;
    rk.storeCol = 0;
    rk.loadDep = loadDepOp;
    rk.storeDep = storeDepOp;
    rk.loadSt = loadStOp;
    rk.storeSt = storeStOp;
    rk.colFinal = 0;

    VkRenderPass rp = vk_rp_get(rk);
    VkFramebuffer fb = vk_fb_get(rp, ct ? ct->view : VK_NULL_HANDLE, ct ? ct->gen : 0, dt ? dt->view : VK_NULL_HANDLE, dt ? dt->gen : 0, w, h);

    VkClearValue cvs[2]{};
    uint32_t ncv = 0;
    if (ct) {
        if (clearRgba) memcpy(cvs[ncv].color.float32, clearRgba, 16);
        ncv++;
    }
    if (dt) {
        cvs[ncv].depthStencil = {clearD, clearS};
        ncv++;
    }
    VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rbi.renderPass = rp;
    rbi.framebuffer = fb;
    rbi.renderArea = {{0, 0}, {(uint32_t)aw, (uint32_t)ah}};
    rbi.clearValueCount = ncv;
    rbi.pClearValues = cvs;
    vkf::vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);

    if (ct) ct->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    if (dt) dt->layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    r.inPass = true;
    r.curColTex = colId;
    r.curDepTex = depId;
    r.curSwapImg = VK_NULL_HANDLE;
    r.curSwapView = VK_NULL_HANDLE;
    r.curColFmtId = ct ? ct->fmtId : VKF_NONE;
    r.curDepFmtId = dt ? dt->fmtId : VKF_NONE;
    r.curW = w; r.curH = h; r.curSamples = samples;
    r.curAreaW = aw; r.curAreaH = ah;
    r.curRp = rp;
    r.curPipe = VK_NULL_HANDLE;
    r.curProg = 0;
}

void vk_begin_pass_tex(VkRec& r, uint32_t colId, uint32_t depId, bool clearCol, const float clearRgba[4], bool clearDep, float clearD, uint32_t clearS, int overrideH) {
    uint8_t lc = clearCol ? 1 : 0, ld = clearDep ? 1 : 0;
    vk_begin_pass_tex_ex(r, colId, depId, lc, clearRgba, ld, ld, clearD, clearS, overrideH, 0, 0);
}

void vk_ensure_pass_tex_ex(VkRec& r, uint32_t colId, uint32_t depId, int overrideH, int needW, int needH, int defAreaW, int defAreaH) {
    VkTexObj* ct = colId ? vk_tex_get(colId) : nullptr;
    VkTexObj* dt = depId ? vk_tex_get(depId) : nullptr;
    if (!ct && !dt) return;
    int w = ct ? ct->w : dt->w;
    int h = overrideH > 0 ? std::min(overrideH, ct ? ct->h : dt->h) : (ct ? ct->h : dt->h);
    int nw = needW > 0 ? std::min(needW, w) : w;
    int nh = needH > 0 ? std::min(needH, h) : h;
    if (r.inPass && r.curColTex == colId && r.curDepTex == depId && r.curSwapImg == VK_NULL_HANDLE &&
        r.curH == h && nw <= r.curAreaW && nh <= r.curAreaH)
        return;
    int aw = std::min(w, std::max(nw, defAreaW > 0 ? defAreaW : nw));
    int ah = std::min(h, std::max(nh, defAreaH > 0 ? defAreaH : nh));
    if (r.inPass && r.curColTex == colId && r.curDepTex == depId && r.curSwapImg == VK_NULL_HANDLE && r.curH == h) {
        aw = std::max(aw, r.curAreaW);
        ah = std::max(ah, r.curAreaH);
    }
    vk_begin_pass_tex_ex(r, colId, depId, 0, nullptr, 0, 0, 1.0f, 0, overrideH, aw, ah);
}

void vk_ensure_pass_tex(VkRec& r, uint32_t colId, uint32_t depId, int overrideH) {
    vk_ensure_pass_tex_ex(r, colId, depId, overrideH, 0, 0, 0, 0);
}

void vk_ensure_pass_swap(VkRec& r) {
    if (g_vk_headless) {
        vk_ensure_pass_tex(r, g_vk_headless_img, 0);
        return;
    }
    if (!g_vk_sc_acquired) return;
    if (r.inPass && r.curSwapImg == g_vk_sc_imgs[g_vk_sc_cur]) return;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    VkRpKey rk{};
    rk.colorFmt = (uint8_t)g_vk_sc_fmt_id;
    rk.depthFmt = VKF_NONE;
    rk.samples = 1;
    rk.loadCol = 0; // LOAD existing swapchain contents
    rk.storeCol = 0;
    rk.colFinal = 0; // keep COLOR_ATTACHMENT_OPTIMAL until vk_frame_end_and_present
    VkRenderPass rp = vk_rp_get(rk);
    VkFramebuffer fb = vk_fb_get(rp, g_vk_sc_views[g_vk_sc_cur], 1, VK_NULL_HANDLE, 0, g_vk_sc_w, g_vk_sc_h);
    VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rbi.renderPass = rp;
    rbi.framebuffer = fb;
    rbi.renderArea = {{0, 0}, {(uint32_t)g_vk_sc_w, (uint32_t)g_vk_sc_h}};
    vkf::vkCmdBeginRenderPass(r.slots[r.slotIdx].cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    r.inPass = true;
    r.curColTex = 0;
    r.curDepTex = 0;
    r.curSwapImg = g_vk_sc_imgs[g_vk_sc_cur];
    r.curSwapView = g_vk_sc_views[g_vk_sc_cur];
    r.curColFmtId = g_vk_sc_fmt_id;
    r.curDepFmtId = VKF_NONE;
    r.curW = g_vk_sc_w;
    r.curH = g_vk_sc_h;
    r.curAreaW = g_vk_sc_w;
    r.curAreaH = g_vk_sc_h;
    r.curSamples = 1;
    r.curRp = rp;
    r.curPipe = VK_NULL_HANDLE;
    r.curProg = 0;
}

static VkBlendFactor vk_safe_bf(uint8_t f) {
    VkBlendFactor bf = (VkBlendFactor)f;
    if (!g_vk_feats.dualSrcBlend) {
        if (bf == VK_BLEND_FACTOR_SRC1_COLOR || bf == VK_BLEND_FACTOR_SRC1_ALPHA) return VK_BLEND_FACTOR_SRC_ALPHA;
        if (bf == VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR || bf == VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA) return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }
    return bf;
}

static VkPipeline vk_pipe_build(const VkPipeKey& k, VkRenderPass rp) {
    const VkProgObj& prog = g_vk_progs[k.prog];
    // Specialization constants (up to 8 bool constants for ATM_FS bits 0..7)
    VkSpecializationMapEntry specEntries[8];
    VkBool32 specData[8];
    VkSpecializationInfo specInfo{};
    if (k.prog == VKP_ATM) {
        for (int i = 0; i < 8; i++) {
            specEntries[i] = {(uint32_t)i, (uint32_t)(i * sizeof(VkBool32)), sizeof(VkBool32)};
            specData[i] = (k.specMask & (1u << i)) ? VK_TRUE : VK_FALSE;
        }
        specInfo.mapEntryCount = 8;
        specInfo.pMapEntries = specEntries;
        specInfo.dataSize = sizeof(specData);
        specInfo.pData = specData;
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, prog.vs, "main", nullptr};
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, prog.fs, "main", k.prog == VKP_ATM ? &specInfo : nullptr};

    VkVertexInputBindingDescription vbind{};
    VkVertexInputAttributeDescription vattrs[11]{};
    uint32_t nBind = 0, nAttr = 0;
    if (k.vtxType == VKV_GE) {
        nBind = 1; vbind = {0, 88, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 11;
        vattrs[0]  = {0,  0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        vattrs[1]  = {1,  0, VK_FORMAT_R32G32_SFLOAT,       16};
        vattrs[2]  = {2,  0, VK_FORMAT_R8G8B8A8_UNORM,      24};
        vattrs[3]  = {3,  0, VK_FORMAT_R32G32_SFLOAT,       28};
        vattrs[4]  = {4,  0, VK_FORMAT_R8G8B8A8_UNORM,      36};
        vattrs[5]  = {5,  0, VK_FORMAT_R8G8B8A8_UNORM,      40};
        vattrs[6]  = {6,  0, VK_FORMAT_R8G8B8A8_UNORM,      44};
        vattrs[7]  = {7,  0, VK_FORMAT_R32G32B32A32_SFLOAT, 48};
        vattrs[8]  = {8,  0, VK_FORMAT_R8G8B8A8_SNORM,      64};
        vattrs[9]  = {9,  0, VK_FORMAT_R8G8B8A8_SNORM,      68};
        vattrs[10] = {10, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 72};
    } else if (k.vtxType == VKV_GE_FAST) {
        nBind = 1; vbind = {0, 88, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 3;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,       16};
        vattrs[2] = {2, 0, VK_FORMAT_R8G8B8A8_UNORM,      24};
    } else if (k.vtxType == VKV_GE_FAST_MT) {
        nBind = 1; vbind = {0, 88, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 4;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,       16};
        vattrs[2] = {2, 0, VK_FORMAT_R8G8B8A8_UNORM,      24};
        vattrs[3] = {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48};
    } else if (k.vtxType == VKV_GE_KI) {
        nBind = 1; vbind = {0, 88, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 4;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,       16};
        vattrs[2] = {2, 0, VK_FORMAT_R8G8B8A8_UNORM,      24};
        vattrs[3] = {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 72};
    } else if (k.vtxType == VKV_GE_POS_UV) {
        nBind = 1; vbind = {0, 88, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 2;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,       16};
    } else if (k.vtxType == VKV_WSE) {
        nBind = 1; vbind = {0, 40, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 3;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12};
        vattrs[2] = {2, 0, VK_FORMAT_R32G32B32_SFLOAT,    28};
    } else if (k.vtxType == VKV_SM) {
        nBind = 1; vbind = {0, 40, VK_VERTEX_INPUT_RATE_VERTEX}; // sizeof(SmV) = 40
        nAttr = 2;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16};
    } else if (k.vtxType == VKV_PB) {
        nBind = 1; vbind = {0, 36, VK_VERTEX_INPUT_RATE_VERTEX};
        nAttr = 3;
        vattrs[0] = {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    0};
        vattrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,       12};
        vattrs[2] = {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 20};
    }

    VkPipelineVertexInputStateCreateInfo vis{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vis.vertexBindingDescriptionCount = nBind;
    vis.pVertexBindingDescriptions = nBind ? &vbind : nullptr;
    vis.vertexAttributeDescriptionCount = nAttr;
    vis.pVertexAttributeDescriptions = nAttr ? vattrs : nullptr;

    VkPipelineInputAssemblyStateCreateInfo ias{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ias.topology = k.topology ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vps.viewportCount = 1;
    vps.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.depthClampEnable = (k.depthClamp && g_vk_feats.depthClamp) ? VK_TRUE : VK_FALSE;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.depthBiasEnable = k.depthBias ? VK_TRUE : VK_FALSE;
    rs.lineWidth = 1.0f;

    VkSampleCountFlagBits sc = k.samples >= 8 ? VK_SAMPLE_COUNT_8_BIT : k.samples >= 4 ? VK_SAMPLE_COUNT_4_BIT : k.samples >= 2 ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = sc;

    VkStencilOpState sop{};
    sop.failOp = (VkStencilOp)k.stFail;
    sop.passOp = (VkStencilOp)k.stPass;
    sop.depthFailOp = (VkStencilOp)k.stZFail;
    sop.compareOp = (VkCompareOp)k.stCmp;
    sop.compareMask = 0xFF;
    sop.writeMask = 0xFF;
    sop.reference = 0;

    VkPipelineDepthStencilStateCreateInfo dss{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    dss.depthTestEnable = (k.depthFmt != VKF_NONE && k.depthTest) ? VK_TRUE : VK_FALSE;
    dss.depthWriteEnable = (k.depthFmt != VKF_NONE && k.depthWrite) ? VK_TRUE : VK_FALSE;
    dss.depthCompareOp = (VkCompareOp)k.depthCmp;
    dss.stencilTestEnable = (k.depthFmt != VKF_NONE && k.stencilTest) ? VK_TRUE : VK_FALSE;
    dss.front = sop;
    dss.back = sop;

    VkPipelineColorBlendAttachmentState cba{};
    cba.blendEnable = k.blendEn ? VK_TRUE : VK_FALSE;
    cba.srcColorBlendFactor = vk_safe_bf(k.srcCol);
    cba.dstColorBlendFactor = vk_safe_bf(k.dstCol);
    cba.colorBlendOp = (VkBlendOp)k.colOp;
    cba.srcAlphaBlendFactor = vk_safe_bf(k.srcAlp);
    cba.dstAlphaBlendFactor = vk_safe_bf(k.dstAlp);
    cba.alphaBlendOp = (VkBlendOp)k.alpOp;
    cba.colorWriteMask = (VkColorComponentFlags)k.colorMask;

    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = (k.colorFmt != VKF_NONE) ? 1 : 0;
    cbs.pAttachments = (k.colorFmt != VKF_NONE) ? &cba : nullptr;

    static const VkDynamicState DYN[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_BLEND_CONSTANTS,
        VK_DYNAMIC_STATE_DEPTH_BIAS,
        VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
        VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
        VK_DYNAMIC_STATE_STENCIL_REFERENCE
    };
    VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = (uint32_t)(sizeof(DYN) / sizeof(DYN[0]));
    ds.pDynamicStates = DYN;

    VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pci.stageCount = 2;
    pci.pStages = stages;
    pci.pVertexInputState = &vis;
    pci.pInputAssemblyState = &ias;
    pci.pViewportState = &vps;
    pci.pRasterizationState = &rs;
    pci.pMultisampleState = &ms;
    pci.pDepthStencilState = &dss;
    pci.pColorBlendState = &cbs;
    pci.pDynamicState = &ds;
    pci.layout = prog.pl;
    pci.renderPass = rp;
    pci.subpass = 0;

    VkPipeline pipe = VK_NULL_HANDLE;
    VkResult res = vkf::vkCreateGraphicsPipelines(g_vk_dev, g_vk_pcache, 1, &pci, nullptr, &pipe);
    if (res != VK_SUCCESS) { printf("vk: vkCreateGraphicsPipelines fallo (%d) prog=%d\n", (int)res, (int)k.prog); return VK_NULL_HANDLE; }
    return pipe;
}

VkPipeline vk_pipe_get(const VkPipeKey& k, VkRenderPass rp) {
    const uint64_t shader = ((uint64_t)k.prog << 32) | k.specMask;
    std::chrono::steady_clock::time_point t0;
    {
        std::unique_lock<std::mutex> lk(g_vk_cache_mx);
        auto it = g_vk_pipes.find(k);
        if (it != g_vk_pipes.end()) return it->second;
        t0 = std::chrono::steady_clock::now();
        // another thread is compiling this shader: wait for it, the driver then builds this state from the cache
        while (std::find(g_vk_pipe_busy.begin(), g_vk_pipe_busy.end(), shader) != g_vk_pipe_busy.end()) {
            g_vk_pipe_cv.wait(lk);
            it = g_vk_pipes.find(k);
            if (it != g_vk_pipes.end()) return it->second;
        }
        g_vk_pipe_busy.push_back(shader);
    }
    // without the lock: the other threads keep drawing with the pipelines they already have
    VkPipeline pipe;
    if (g_vk_pc_bg) pipe = vk_pipe_build(k, rp);
    else { PERF_SUB("vk: compilar shader"); pipe = vk_pipe_build(k, rp); }
    {
        std::lock_guard<std::mutex> lk(g_vk_cache_mx);
        g_vk_pipe_busy.erase(std::find(g_vk_pipe_busy.begin(), g_vk_pipe_busy.end(), shader));
        if (pipe) g_vk_pipes[k] = pipe;
    }
    g_vk_pipe_cv.notify_all();
    if (pipe) g_vk_pipe_unsaved++;
    if (!g_vk_pc_bg) {
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        static std::atomic<int> logs{0};
        if (ms > 4.0 && logs++ < 60) printf("vk: shader compilado durante el juego en %.0f ms (programa %d, variante %u)\n", ms, (int)k.prog, k.specMask);
    }
    return pipe;
}

VkPipeline vk_pipe_get_rec(VkRec& r, const VkPipeKey& k, VkRenderPass rp) {
    // Fast lock-free per-recorder 4-probe cache (avoids g_vk_cache_mx + std::unordered_map on hot draws)
    const uint64_t* w = (const uint64_t*)&k;
    uint64_t h = w[0] ^ (w[1] * 0x9e3779b97f4a7c15ull) ^ (w[2] * 0xbf58476d1ce4e5b9ull) ^ (w[3] * 0x94d049bb133111ebull);
    h ^= h >> 30; h *= 0xbf58476d1ce4e5b9ull; h ^= h >> 27;
    uint32_t base = (uint32_t)h & (VK_PIPE_CACHE_N - 1);
    for (uint32_t p = 0; p < 4; p++) {
        VkPipeCacheEnt& e = r.pipeCache[(base + p) & (VK_PIPE_CACHE_N - 1)];
        if (e.valid && e.key == k) return e.pipe;
        if (!e.valid) {
            VkPipeline pipe = vk_pipe_get(k, rp);
            if (pipe) { e.key = k; e.pipe = pipe; e.valid = true; }
            return pipe;
        }
    }
    VkPipeline pipe = vk_pipe_get(k, rp);
    if (pipe) {
        VkPipeCacheEnt& e = r.pipeCache[base];
        e.key = k; e.pipe = pipe; e.valid = true;
    }
    return pipe;
}

// ---- Background prewarm: active shaders + common ATM variants at low priority, saving once when done ----
static void vk_pc_run() {
    g_vk_pc_bg = true;
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
    setpriority(PRIO_PROCESS, 0, 10);
#endif
    struct P { VkProgId prog; uint8_t vtx, col, dep; uint32_t spec; };
    std::vector<P> list;
    auto add = [&](VkProgId p, uint8_t col, uint8_t dep = VKF_NONE, uint8_t vtx = VKV_NONE, uint32_t spec = 0) { list.push_back({p, vtx, col, dep, spec}); };
    // Essential startup / menus first (no throttling)
    for (VkProgId p : {VKP_GLR_FAST0, VKP_GLR_FAST_NOOP, VKP_GLR_FAST_AT, VKP_GLR_LITEC_FAST}) add(p, VKF_RGBA8, VKF_DEPTH, VKV_GE_FAST);
    for (VkProgId p : {VKP_PRES_CR0, VKP_PRES_CR1, VKP_PRES_BIL, VKP_PRES, VKP_UI, VKP_TOUCH}) add(p, (uint8_t)g_vk_sc_fmt_id);
    int nEssential = (int)list.size();
    // Combat GE shaders & fused outlines
    for (VkProgId p : {VKP_GLR_KI0, VKP_GLR_KI_AT}) add(p, VKF_RGBA8, VKF_DEPTH, VKV_GE_KI);
    for (VkProgId p : {VKP_GLR_CEL0, VKP_GLR_CEL_AT}) add(p, VKF_RGBA8, VKF_DEPTH, VKV_GE);
    add(VKP_GLR_FAST_MT, VKF_RGBA8, VKF_DEPTH, VKV_GE_FAST_MT);
    for (VkProgId p : {VKP_GLR_FULL, VKP_GLR_LITE, VKP_GLR_LITEC}) add(p, VKF_RGBA8, VKF_DEPTH, VKV_GE);
    add(VKP_OL_FUSE1, VKF_RGBA8, VKF_NONE, VKV_GE_POS_UV);
    add(VKP_OL_FUSE2, VKF_RGBA8, VKF_DEPTH, VKV_NONE);
    // Atmosphere: 1 aux pipeline covers all md=0,1,2,4,5,6 + 8 common main combat variants
    add(VKP_ATM, VKF_RGBA16F, VKF_NONE, VKV_NONE, 128u);
    add(VKP_ATM, VKF_RGBA8, VKF_NONE, VKV_NONE, 128u);
    for (uint32_t m : {0u, 32u, 16u, 48u, 4u, 36u, 1u, 8u})
        add(VKP_ATM, VKF_RGBA8, VKF_NONE, VKV_NONE, 64u | m);
    // Common post-processing passes
    add(VKP_FX_BLOOM, VKF_RGBA8);
    add(VKP_FX_BLOOM, vk_has_r11g11b10() ? VKF_R11G11B10F : VKF_RGBA16F);
    for (VkProgId p : {VKP_FXC, VKP_WAT, VKP_COPY, VKP_OL, VKP_AFX, VKP_CDK}) add(p, VKF_RGBA8);
    add(VKP_PF, VKF_R8);
    add(VKP_OCC, VKF_R8);

    const char* e = getenv("TTT_VK_PREWARM");
    if (!(e && *e == '0')) {
        auto t0 = std::chrono::steady_clock::now();
        int n = 0;
        for (size_t idx = 0; idx < list.size(); idx++) {
            if (g_vk_pc_stopping.load()) return;
            const P& p = list[idx];
            VkRpKey r{};
            r.colorFmt = p.col; r.depthFmt = p.dep; r.samples = 1;
            VkPipeKey k{};
            k.prog = (uint16_t)p.prog; k.vtxType = p.vtx; k.colorFmt = p.col; k.depthFmt = p.dep; k.specMask = p.spec;
            if (vk_pipe_get(k, vk_rp_get(r))) n++;
            if ((int)idx >= nEssential) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        printf("vk: %d shaders preparados en segundo plano en %.0f ms\n", n, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        vk_pc_save();
        fflush(stdout);
    }
    while (!g_vk_pc_stopping.load()) {
        uint32_t seen = g_vk_pipe_unsaved.load();
        for (int i = 0; i < 80 && !g_vk_pc_stopping.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (seen && seen == g_vk_pipe_unsaved.load()) vk_pc_save();   // 8 seconds without new ones
    }
}

static void vk_pc_stop() {
    g_vk_pc_stopping = true;
    if (g_vk_pc_thread && g_vk_pc_thread->joinable()) g_vk_pc_thread->join();
    g_vk_pc_thread = nullptr;
    vk_pc_save();
}

static void vk_pc_start() {
    g_vk_pc_stopping = false;
    g_vk_pc_thread = new std::thread(vk_pc_run);
    atexit(vk_pc_stop);   // before the static maps the thread uses are destroyed
}

VkDescriptorSet vk_desc_bind(VkRec& r, VkProgId progId, const uint32_t* texIds, int nTex, VkDeviceSize uboSize, uint32_t uboDynOff, VkBuffer uboBuf) {
    const VkProgObj& p = g_vk_progs[progId];
    VkRecSlot& s = r.slots[r.slotIdx];
    VkBuffer ub = p.hasUbo ? (uboBuf ? uboBuf : s.ubo.buf) : VK_NULL_HANDLE;
    uint32_t usz = p.hasUbo ? (uint32_t)(uboSize ? uboSize : 256) : 0u;

    // Two independent 64-bit hashes over (progId, uboBuf, uboSize, views[], cached samplers[])
    uint64_t h1 = (uint64_t)progId * 0x100000001B3ull ^ (uint64_t)(uintptr_t)ub ^ ((uint64_t)usz << 17);
    uint64_t h2 = (uint64_t)progId * 0x9E3779B97F4A7C15ull ^ ((uint64_t)(uintptr_t)ub * 0xBF58476D1CE4E5B9ull) ^ (uint64_t)usz;
    VkDescriptorImageInfo iis[16]{};
    int ni = 0;
    VkTexObj* blackT = nullptr;
    for (int i = 0; i < p.numSamplers && ni < 16; i++) {
        uint32_t tid = (i < nTex && texIds && texIds[i]) ? texIds[i] : g_vk_black;
        VkTexObj* t = vk_tex_get(tid);
        if (!t || !t->img) { if (!blackT) blackT = vk_tex_get(g_vk_black); t = blackT; }
        VkImageView vw = (t->fmtId == VKF_DEPTH && t->depthView) ? t->depthView : t->view;
        VkSampler smp = t->cachedSmp ? t->cachedSmp : (t->cachedSmp = vk_sampler_for(*t));
        iis[ni] = {smp, vw, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        uint64_t kv = (uint64_t)(uintptr_t)vw, ks = (uint64_t)(uintptr_t)smp;
        h1 ^= kv + 0x9e3779b97f4a7c15ull + (h1 << 6) + (h1 >> 2);
        h1 ^= ks + 0x9e3779b97f4a7c15ull + (h1 << 6) + (h1 >> 2);
        h2 = (h2 ^ kv) * 0x100000001B3ull;
        h2 = (h2 ^ ks) * 0x100000001B3ull;
        ni++;
    }

    uint32_t gen = r.dsCacheGen;
    uint32_t slot = (uint32_t)(h1 ^ (h1 >> 32)) & (VK_DS_CACHE_N - 1);
    VkDescriptorSet ds = VK_NULL_HANDLE;
    int emptySlot = -1;
    for (uint32_t pr = 0; pr < 4; pr++) {
        uint32_t idx = (slot + pr) & (VK_DS_CACHE_N - 1);
        VkDsCacheEnt& e = r.dsCache[idx];
        if (e.gen == gen) {
            if (e.h1 == h1 && e.h2 == h2 && e.prog == (uint16_t)progId && e.uboBuf == ub && e.uboSize == usz) {
                ds = e.ds;
                break;
            }
        } else if (emptySlot < 0) {
            emptySlot = (int)idx;
        }
    }

    if (!ds) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = s.dpools[s.dpoolCur];
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &p.dsl;
        if (vkf::vkAllocateDescriptorSets(g_vk_dev, &ai, &ds) != VK_SUCCESS) {
            if (s.dpoolCur + 1 >= (int)s.dpools.size()) s.dpools.push_back(vk_make_dpool());
            s.dpoolCur++;
            ai.descriptorPool = s.dpools[s.dpoolCur];
            if (vkf::vkAllocateDescriptorSets(g_vk_dev, &ai, &ds) != VK_SUCCESS) return VK_NULL_HANDLE;
        }
        VkWriteDescriptorSet wrs[16]{};
        uint32_t nw = 0;
        VkDescriptorBufferInfo bi{};
        if (p.hasUbo) {
            bi = {ub, 0, usz};
            wrs[nw] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            wrs[nw].dstSet = ds;
            wrs[nw].dstBinding = 0;
            wrs[nw].descriptorCount = 1;
            wrs[nw].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            wrs[nw].pBufferInfo = &bi;
            nw++;
        }
        int off = 0;
        for (int b = 0; b < p.numBindings; b++) {
            wrs[nw] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            wrs[nw].dstSet = ds;
            wrs[nw].dstBinding = (uint32_t)p.samplerBindings[b];
            wrs[nw].descriptorCount = (uint32_t)p.samplerCounts[b];
            wrs[nw].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            wrs[nw].pImageInfo = &iis[off];
            off += p.samplerCounts[b];
            nw++;
        }
        if (nw) vkf::vkUpdateDescriptorSets(g_vk_dev, nw, wrs, 0, nullptr);
        uint32_t ins = (emptySlot >= 0) ? (uint32_t)emptySlot : slot;
        r.dsCache[ins] = {h1, h2, ub, usz, gen, (uint16_t)progId, ds};
    }

    uint32_t dynOff = uboDynOff;
    if (r.boundDs != ds || r.boundPl != p.pl || r.boundHasUbo != p.hasUbo || (p.hasUbo && r.boundDynOff != dynOff)) {
        vkf::vkCmdBindDescriptorSets(s.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.pl, 0, 1, &ds, p.hasUbo ? 1u : 0u, p.hasUbo ? &dynOff : nullptr);
        r.boundDs = ds;
        r.boundPl = p.pl;
        r.boundHasUbo = p.hasUbo;
        r.boundDynOff = dynOff;
    }
    return ds;
}

void vk_bind_dyn_state(VkCommandBuffer cmd, float vx, float vy, float vw, float vh, int sx, int sy, int sw, int sh, const float blendConst[4], float biasConst, float biasSlope, uint32_t stRef, uint32_t stCmpMask, uint32_t stWriteMask) {
    VkViewport vp{vx, vy, std::max(1.0f, vw), std::max(1.0f, vh), 0.0f, 1.0f};
    vkf::vkCmdSetViewport(cmd, 0, 1, &vp);
    int cx = std::max(0, sx), cy = std::max(0, sy);
    int cw = std::max(0, sx + sw - cx), ch = std::max(0, sy + sh - cy);
    VkRect2D sc{{cx, cy}, {(uint32_t)cw, (uint32_t)ch}};
    vkf::vkCmdSetScissor(cmd, 0, 1, &sc);
    static const float ZERO4[4] = {0, 0, 0, 0};
    vkf::vkCmdSetBlendConstants(cmd, blendConst ? blendConst : ZERO4);
    vkf::vkCmdSetDepthBias(cmd, biasConst, 0.0f, biasSlope);
    vkf::vkCmdSetStencilCompareMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stCmpMask);
    vkf::vkCmdSetStencilWriteMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stWriteMask);
    vkf::vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stRef);
}

void vk_bind_dyn_state_rec(VkRec& r, float vx, float vy, float vw, float vh, int sx, int sy, int sw, int sh, const float blendConst[4], float biasConst, float biasSlope, uint32_t stRef, uint32_t stCmpMask, uint32_t stWriteMask) {
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    float avw = std::max(1.0f, vw), avh = std::max(1.0f, vh);
    if (!(r.dynValid & 1) || r.dvx != vx || r.dvy != vy || r.dvw != avw || r.dvh != avh) {
        VkViewport vp{vx, vy, avw, avh, 0.0f, 1.0f};
        vkf::vkCmdSetViewport(cmd, 0, 1, &vp);
        r.dvx = vx; r.dvy = vy; r.dvw = avw; r.dvh = avh;
        r.dynValid |= 1;
    }
    int cx = std::max(0, sx), cy = std::max(0, sy);
    int cw = std::max(0, sx + sw - cx), ch = std::max(0, sy + sh - cy);
    if (!(r.dynValid & 2) || r.dsx != cx || r.dsy != cy || r.dsw != cw || r.dsh != ch) {
        VkRect2D sc{{cx, cy}, {(uint32_t)cw, (uint32_t)ch}};
        vkf::vkCmdSetScissor(cmd, 0, 1, &sc);
        r.dsx = cx; r.dsy = cy; r.dsw = cw; r.dsh = ch;
        r.dynValid |= 2;
    }
    static const float ZERO4[4] = {0, 0, 0, 0};
    const float* bc = blendConst ? blendConst : ZERO4;
    if (!(r.dynValid & 4) || memcmp(r.dBlend, bc, 16) != 0) {
        vkf::vkCmdSetBlendConstants(cmd, bc);
        memcpy(r.dBlend, bc, 16);
        r.dynValid |= 4;
    }
    if (!(r.dynValid & 8) || r.dBiasC != biasConst || r.dBiasS != biasSlope) {
        vkf::vkCmdSetDepthBias(cmd, biasConst, 0.0f, biasSlope);
        r.dBiasC = biasConst; r.dBiasS = biasSlope;
        r.dynValid |= 8;
    }
    if (!(r.dynValid & 16) || r.dStCmp != stCmpMask) {
        vkf::vkCmdSetStencilCompareMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stCmpMask);
        r.dStCmp = stCmpMask;
        r.dynValid |= 16;
    }
    if (!(r.dynValid & 32) || r.dStWr != stWriteMask) {
        vkf::vkCmdSetStencilWriteMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stWriteMask);
        r.dStWr = stWriteMask;
        r.dynValid |= 32;
    }
    if (!(r.dynValid & 64) || r.dStRef != stRef) {
        vkf::vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stRef);
        r.dStRef = stRef;
        r.dynValid |= 64;
    }
}

void vk_bind_vbo_rec(VkRec& r, VkBuffer vbo, VkDeviceSize off) {
    if (r.boundVbo != vbo || r.boundVboOff != off) {
        vkf::vkCmdBindVertexBuffers(r.slots[r.slotIdx].cmd, 0, 1, &vbo, &off);
        r.boundVbo = vbo;
        r.boundVboOff = off;
    }
}

void vk_bind_ibo_rec(VkRec& r, VkBuffer ibo, VkDeviceSize off) {
    if (r.boundIbo != ibo || r.boundIboOff != off) {
        vkf::vkCmdBindIndexBuffer(r.slots[r.slotIdx].cmd, ibo, off, VK_INDEX_TYPE_UINT32);
        r.boundIbo = ibo;
        r.boundIboOff = off;
    }
}

void vk_tex_sampler_set(uint32_t id, uint8_t minF, uint8_t magF, uint8_t mipM, uint8_t wrapU, uint8_t wrapV, float aniso, float lodBias, int maxLvl) {
    VkTexObj* t = vk_tex_get(id);
    if (!t) return;
    if (t->minFilter == minF && t->magFilter == magF && t->mipMode == mipM &&
        t->wrapU == wrapU && t->wrapV == wrapV && t->aniso == aniso &&
        t->lodBias == lodBias && t->maxLevel == maxLvl)
        return;
    t->minFilter = minF; t->magFilter = magF; t->mipMode = mipM;
    t->wrapU = wrapU; t->wrapV = wrapV;
    t->aniso = aniso; t->lodBias = lodBias; t->maxLevel = maxLvl;
    t->cachedSmp = VK_NULL_HANDLE;
}

void vk_prepare_sampled(VkRec& r, const uint32_t* texIds, int nTex) {
    bool need = false;
    for (int i = 0; i < nTex; i++) {
        uint32_t id = texIds[i];
        if (!id) continue;
        VkTexObj* t = vk_tex_get(id);
        if (t && t->img && t->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) { need = true; break; }
    }
    if (!need) return;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    for (int i = 0; i < nTex; i++) {
        uint32_t id = texIds[i];
        if (!id) continue;
        VkTexObj* t = vk_tex_get(id);
        if (t && t->img && t->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            vk_tex_transition(cmd, *t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
}

bool vk_frame_begin(int* outW, int* outH, bool clearBlack) {
    if (!g_vk_ok || g_vk_sc_suspended) return false;
    int dw = 0, dh = 0;
    vk_drawable(g_vk_win, &dw, &dh);
    if (dw < 1 || dh < 1) return false;

    if (g_vk_headless) {
        if (dw != g_vk_sc_w || dh != g_vk_sc_h) vk_create_swapchain(dw, dh);
        vk_rec_begin(g_vk_rec_win);
        float blk[4] = {0, 0, 0, 1};
        vk_begin_pass_tex(g_vk_rec_win, g_vk_headless_img, 0, clearBlack, blk, false, 1.0f, 0);
        *outW = g_vk_sc_w; *outH = g_vk_sc_h;
        return true;
    }

    if (!g_vk_sc || dw != g_vk_sc_rw || dh != g_vk_sc_rh) {
        if (!vk_create_swapchain(dw, dh)) return false;
    }

    // Wait on this slot's fence FIRST so its semaphores are guaranteed idle before reuse
    vk_rec_begin(g_vk_rec_win);
    g_vk_sync_idx = g_vk_rec_win.slotIdx;
    VkSemaphore semA = g_vk_sem_avail[g_vk_sync_idx];
    uint32_t idx = 0;
    VkResult ar = vkf::vkAcquireNextImageKHR(g_vk_dev, g_vk_sc, UINT64_MAX, semA, VK_NULL_HANDLE, &idx);
    // SUBOPTIMAL is a success: Android reports it every frame in landscape, as preTransform stays IDENTITY
    if (ar == VK_ERROR_OUT_OF_DATE_KHR) {
        vk_drawable(g_vk_win, &dw, &dh);
        if (!vk_create_swapchain(dw, dh)) return false;
        ar = vkf::vkAcquireNextImageKHR(g_vk_dev, g_vk_sc, UINT64_MAX, semA, VK_NULL_HANDLE, &idx);
    }
    if (ar != VK_SUCCESS && ar != VK_SUBOPTIMAL_KHR) return false;

    g_vk_sc_cur = idx;
    g_vk_sc_acquired = true;

    VkRpKey rk{};
    rk.colorFmt = (uint8_t)g_vk_sc_fmt_id;
    rk.depthFmt = VKF_NONE;
    rk.samples = 1;
    rk.loadCol = clearBlack ? 1 : 2;
    rk.storeCol = 0;
    rk.colFinal = 0; // COLOR_ATTACHMENT_OPTIMAL (allows mid-frame UI uploads & resume via vk_ensure_pass_swap)
    VkRenderPass rp = vk_rp_get(rk);
    VkFramebuffer fb = vk_fb_get(rp, g_vk_sc_views[idx], 1, VK_NULL_HANDLE, 0, g_vk_sc_w, g_vk_sc_h);

    VkClearValue cv{};
    cv.color.float32[3] = 1.0f;
    VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rbi.renderPass = rp;
    rbi.framebuffer = fb;
    rbi.renderArea = {{0, 0}, {(uint32_t)g_vk_sc_w, (uint32_t)g_vk_sc_h}};
    rbi.clearValueCount = 1;
    rbi.pClearValues = &cv;
    vkf::vkCmdBeginRenderPass(g_vk_rec_win.slots[g_vk_rec_win.slotIdx].cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);

    g_vk_rec_win.inPass = true;
    g_vk_rec_win.curColTex = 0;
    g_vk_rec_win.curDepTex = 0;
    g_vk_rec_win.curSwapImg = g_vk_sc_imgs[idx];
    g_vk_rec_win.curSwapView = g_vk_sc_views[idx];
    g_vk_rec_win.curColFmtId = g_vk_sc_fmt_id;
    g_vk_rec_win.curDepFmtId = VKF_NONE;
    g_vk_rec_win.curW = g_vk_sc_w;
    g_vk_rec_win.curH = g_vk_sc_h;
    g_vk_rec_win.curAreaW = g_vk_sc_w;
    g_vk_rec_win.curAreaH = g_vk_sc_h;
    g_vk_rec_win.curSamples = 1;
    g_vk_rec_win.curRp = rp;
    g_vk_rec_win.curPipe = VK_NULL_HANDLE;
    g_vk_rec_win.curProg = 0;

    *outW = g_vk_sc_w; *outH = g_vk_sc_h;
    return true;
}

uint64_t vk_frame_submit() {
    if (!g_vk_ok) return 0;
    if (g_vk_headless) {
        vk_rec_end_pass(g_vk_rec_win);
        static int sync = -1;
        if (sync < 0) { const char* e = getenv("TTT_NATIVE_SYNC"); sync = (e && *e == '1') ? 1 : 0; }
        return vk_rec_submit(g_vk_rec_win, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, sync != 0);
    }
    if (!g_vk_sc_acquired) return 0;
    vk_rec_end_pass(g_vk_rec_win);
    vk_img_barrier(g_vk_rec_win.slots[g_vk_rec_win.slotIdx].cmd, g_vk_sc_imgs[g_vk_sc_cur], VK_IMAGE_ASPECT_COLOR_BIT, 1,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    VkSemaphore semA = g_vk_sem_avail[g_vk_sync_idx];
    VkSemaphore semD = g_vk_sem_done[g_vk_sync_idx];
    return vk_rec_submit(g_vk_rec_win, semA, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, semD, false);
}

void vk_frame_present() {
    if (!g_vk_ok || g_vk_headless || !g_vk_sc_acquired) return;
    VkSemaphore semD = g_vk_sem_done[g_vk_sync_idx];
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &semD;
    pi.swapchainCount = 1;
    pi.pSwapchains = &g_vk_sc;
    pi.pImageIndices = &g_vk_sc_cur;
    VkResult pr;
    {
        std::lock_guard<std::mutex> lk(g_vk_qmx);
        pr = vkf::vkQueuePresentKHR(g_vk_queue, &pi);
    }
    g_vk_sc_acquired = false;
    if (pr == VK_ERROR_OUT_OF_DATE_KHR) {   // size changes without it are caught by vk_frame_begin
        int dw = 0, dh = 0;
        vk_drawable(g_vk_win, &dw, &dh);
        if (dw > 0 && dh > 0) vk_create_swapchain(dw, dh);
    }
}

uint64_t vk_frame_end_and_present() {
    uint64_t ser = vk_frame_submit();
    vk_frame_present();
    return ser;
}

uint32_t vk_headless_tex() { return g_vk_headless_img; }

void vk_copy_img_to_buf(VkRec& r, uint32_t texId, int x, int y, int w, int h, void* dstRgba) {
    VkTexObj* t = vk_tex_get(texId);
    if (!t || !t->img || !dstRgba || w < 1 || h < 1) return;
    vk_rec_begin(r);
    vk_rec_end_pass(r);

    size_t sz = (size_t)w * (size_t)h * 4;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = sz;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer rb = VK_NULL_HANDLE;
    if (vkf::vkCreateBuffer(g_vk_dev, &bi, nullptr, &rb) != VK_SUCCESS) return;
    VkMemoryRequirements mr{};
    vkf::vkGetBufferMemoryRequirements(g_vk_dev, rb, &mr);
    VkMemAlloc ma = vk_mem_alloc(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, false);
    if (!ma.mem) { vkf::vkDestroyBuffer(g_vk_dev, rb, nullptr); return; }
    vkf::vkBindBufferMemory(g_vk_dev, rb, ma.mem, ma.offset);

    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    VkImageLayout prevL = t->layout;
    vk_tex_transition(cmd, *t, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    reg.imageOffset = {x, y, 0};
    reg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkf::vkCmdCopyImageToBuffer(cmd, t->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb, 1, &reg);
    if (prevL != VK_IMAGE_LAYOUT_UNDEFINED) vk_tex_transition(cmd, *t, prevL);
    vk_rec_submit(r, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, true);
    memcpy(dstRgba, ma.mapped, sz);
    vkf::vkDestroyBuffer(g_vk_dev, rb, nullptr);
    vk_mem_free(ma);
}

void vk_copy_depth_to_buf(VkRec& r, uint32_t texId, int x, int y, int w, int h, float* dstDepth) {
    VkTexObj* t = vk_tex_get(texId);
    if (!t || !t->img || !dstDepth || w < 1 || h < 1) return;
    vk_rec_begin(r);
    vk_rec_end_pass(r);

    size_t np = (size_t)w * (size_t)h;
    size_t sz = np * 4;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = sz;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer rb = VK_NULL_HANDLE;
    if (vkf::vkCreateBuffer(g_vk_dev, &bi, nullptr, &rb) != VK_SUCCESS) return;
    VkMemoryRequirements mr{};
    vkf::vkGetBufferMemoryRequirements(g_vk_dev, rb, &mr);
    VkMemAlloc ma = vk_mem_alloc(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, false);
    if (!ma.mem) { vkf::vkDestroyBuffer(g_vk_dev, rb, nullptr); return; }
    vkf::vkBindBufferMemory(g_vk_dev, rb, ma.mem, ma.offset);

    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    VkImageLayout prevL = t->layout;
    vk_tex_transition(cmd, *t, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
    reg.imageOffset = {x, y, 0};
    reg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkf::vkCmdCopyImageToBuffer(cmd, t->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb, 1, &reg);
    if (prevL != VK_IMAGE_LAYOUT_UNDEFINED) vk_tex_transition(cmd, *t, prevL);
    vk_rec_submit(r, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, true);
    if (t->fmt == VK_FORMAT_D32_SFLOAT_S8_UINT || t->fmt == VK_FORMAT_D32_SFLOAT) {
        memcpy(dstDepth, ma.mapped, sz);
    } else {
        const uint32_t* s = (const uint32_t*)ma.mapped;
        for (size_t i = 0; i < np; i++) dstDepth[i] = (float)(s[i] & 0xFFFFFFu) / 16777215.0f;
    }
    vkf::vkDestroyBuffer(g_vk_dev, rb, nullptr);
    vk_mem_free(ma);
}

void vk_copy_tex_rect(VkRec& r, uint32_t srcId, uint32_t dstId, int sx, int sy, int dx, int dy, int w, int h) {
    VkTexObj* s = vk_tex_get(srcId);
    VkTexObj* d = vk_tex_get(dstId);
    if (!s || !d || !s->img || !d->img || w < 1 || h < 1) return;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    vk_tex_transition(cmd, *s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_tex_transition(cmd, *d, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy ic{};
    ic.srcSubresource = {s->aspect & VK_IMAGE_ASPECT_COLOR_BIT ? (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT : s->aspect, 0, 0, 1};
    ic.srcOffset = {sx, sy, 0};
    ic.dstSubresource = {d->aspect & VK_IMAGE_ASPECT_COLOR_BIT ? (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT : d->aspect, 0, 0, 1};
    ic.dstOffset = {dx, dy, 0};
    ic.extent = {(uint32_t)w, (uint32_t)h, 1};
    vkf::vkCmdCopyImage(cmd, s->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ic);
    vk_tex_transition(cmd, *d, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void vk_blit_tex(VkRec& r, uint32_t srcId, uint32_t dstId, int sx0, int sy0, int sx1, int sy1, int dx0, int dy0, int dx1, int dy1, bool linear, bool depth) {
    VkTexObj* s = vk_tex_get(srcId);
    VkTexObj* d = vk_tex_get(dstId);
    if (!s || !d || !s->img || !d->img) return;
    vk_rec_begin(r);
    vk_rec_end_pass(r);
    VkCommandBuffer cmd = r.slots[r.slotIdx].cmd;
    vk_tex_transition(cmd, *s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_tex_transition(cmd, *d, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageAspectFlags asp = depth ? (VkImageAspectFlags)VK_IMAGE_ASPECT_DEPTH_BIT : (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT;
    if (depth && (sx1 - sx0 == dx1 - dx0) && (sy1 - sy0 == dy1 - dy0) && s->fmt == d->fmt) {
        // Depth copy is exact and universally supported (depth blit is optional on some drivers)
        VkImageCopy ic{};
        ic.srcSubresource = {s->aspect, 0, 0, 1};
        ic.srcOffset = {sx0, sy0, 0};
        ic.dstSubresource = {d->aspect, 0, 0, 1};
        ic.dstOffset = {dx0, dy0, 0};
        ic.extent = {(uint32_t)(sx1 - sx0), (uint32_t)(sy1 - sy0), 1};
        vkf::vkCmdCopyImage(cmd, s->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ic);
    } else {
        VkImageBlit bl{};
        bl.srcSubresource = {asp, 0, 0, 1};
        bl.srcOffsets[0] = {sx0, sy0, 0};
        bl.srcOffsets[1] = {sx1, sy1, 1};
        bl.dstSubresource = {asp, 0, 0, 1};
        bl.dstOffsets[0] = {dx0, dy0, 0};
        bl.dstOffsets[1] = {dx1, dy1, 1};
        vkf::vkCmdBlitImage(cmd, s->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, (linear && !depth) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    }
    vk_tex_transition(cmd, *d, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

#endif // TTT_VK_IMPL
#endif // TTT_HAS_GL
