#include "renderer.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "logger.hpp"

namespace {

constexpr uint32_t kFbWidth = 1280;
constexpr uint32_t kFbHeight = 720;
constexpr uint32_t kFbNum = 2;

constexpr uint32_t kCodeMemSize = 64 * 1024;
constexpr uint32_t kCmdMemSize = 512 * 1024;
constexpr uint32_t kUboStride = DK_UNIFORM_BUF_ALIGNMENT; // 256
constexpr uint32_t kMaxDraws = MAX_ENTITIES + 8;
constexpr uint32_t kUboMemSize = ((kUboStride * kMaxDraws) + 4095) & ~4095u;
constexpr uint32_t kVertexMemSize = 4096;
constexpr uint32_t kIndexMemSize = 4096;

struct Vertex {
    float pos[3];
    float normal[3];
};

constexpr Vertex kCubeVertices[24] = {
    // +Z
    {{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
    {{0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
    {{0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
    {{-0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
    // -Z
    {{0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}},
    {{-0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}},
    {{-0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}},
    {{0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}},
    // +X
    {{0.5f, -0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}},
    {{0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},
    {{0.5f, 0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},
    {{0.5f, 0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}},
    // -X
    {{-0.5f, -0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}},
    {{-0.5f, -0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}},
    {{-0.5f, 0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}},
    {{-0.5f, 0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}},
    // +Y
    {{-0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}},
    {{0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}},
    {{0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}},
    {{-0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}},
    // -Y
    {{-0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}},
    {{0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}},
    {{0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}},
    {{-0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}},
};

constexpr uint16_t kCubeIndices[36] = {
    0, 1, 2, 0, 2, 3,
    4, 5, 6, 4, 6, 7,
    8, 9, 10, 8, 10, 11,
    12, 13, 14, 12, 14, 15,
    16, 17, 18, 16, 18, 19,
    20, 21, 22, 20, 22, 23,
};

constexpr DkVtxAttribState kVertexAttribState[] = {
    {0, 0, offsetof(Vertex, pos), DkVtxAttribSize_3x32, DkVtxAttribType_Float, 0},
    {0, 0, offsetof(Vertex, normal), DkVtxAttribSize_3x32, DkVtxAttribType_Float, 0},
};

constexpr DkVtxBufferState kVertexBufferState[] = {
    {sizeof(Vertex), 0},
};

static_assert(kMaxDraws <= (1u << 16), "draw slot index overflow");

} // namespace

Renderer::~Renderer() {
    shutdown();
}

bool Renderer::loadShader(DkShader* shader, const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        LOG_ERROR("renderer: could not open shader %s", path);
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sizeL = ftell(f);
    rewind(f);
    if (sizeL <= 0) {
        LOG_ERROR("renderer: shader is empty: %s", path);
        fclose(f);
        return false;
    }
    uint32_t size = static_cast<uint32_t>(sizeL);
    codeOffset_ = (codeOffset_ + (DK_SHADER_CODE_ALIGNMENT - 1)) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    if (codeOffset_ + size > kCodeMemSize) {
        LOG_ERROR("renderer: shader code memory is full");
        fclose(f);
        return false;
    }
    size_t got = fread(static_cast<uint8_t*>(dkMemBlockGetCpuAddr(codeMem_)) + codeOffset_, 1, size, f);
    fclose(f);
    if (got != size) {
        LOG_ERROR("renderer: short read on shader %s", path);
        return false;
    }

    DkShaderMaker maker;
    dkShaderMakerDefaults(&maker, codeMem_, codeOffset_);
    dkShaderInitialize(shader, &maker);
    codeOffset_ += size;
    if (!dkShaderIsValid(shader)) {
        LOG_ERROR("renderer: shader is not valid: %s", path);
        return false;
    }
    return true;
}

bool Renderer::init(Vec3 skyColor) {
    sky_ = skyColor;

    DkDeviceMaker deviceMaker;
    dkDeviceMakerDefaults(&deviceMaker);
    device_ = dkDeviceCreate(&deviceMaker);
    if (!device_) {
        LOG_ERROR("renderer: could not create deko3d device");
        return false;
    }

    DkMemBlockMaker memMaker;

    // Shader code.
    dkMemBlockMakerDefaults(&memMaker, device_, kCodeMemSize);
    memMaker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    codeMem_ = dkMemBlockCreate(&memMaker);
    codeOffset_ = 0;
    if (!codeMem_ || !loadShader(&vsh_, "romfs:/shaders/world_vsh.dksh") ||
        !loadShader(&fsh_, "romfs:/shaders/world_fsh.dksh")) {
        return false;
    }

    // Cube vertex and index buffers.
    dkMemBlockMakerDefaults(&memMaker, device_, kVertexMemSize);
    vtxMem_ = dkMemBlockCreate(&memMaker);
    dkMemBlockMakerDefaults(&memMaker, device_, kIndexMemSize);
    idxMem_ = dkMemBlockCreate(&memMaker);
    if (!vtxMem_ || !idxMem_) {
        LOG_ERROR("renderer: could not create geometry buffers");
        return false;
    }
    memcpy(dkMemBlockGetCpuAddr(vtxMem_), kCubeVertices, sizeof(kCubeVertices));
    memcpy(dkMemBlockGetCpuAddr(idxMem_), kCubeIndices, sizeof(kCubeIndices));
    vtxGpu_ = dkMemBlockGetGpuAddr(vtxMem_);
    idxGpu_ = dkMemBlockGetGpuAddr(idxMem_);

    // Uniform buffer: one 256-byte slice per draw.
    dkMemBlockMakerDefaults(&memMaker, device_, kUboMemSize);
    uboMem_ = dkMemBlockCreate(&memMaker);
    if (!uboMem_) {
        LOG_ERROR("renderer: could not create uniform buffer");
        return false;
    }
    uboGpu_ = dkMemBlockGetGpuAddr(uboMem_);

    // Command buffer memory.
    dkMemBlockMakerDefaults(&memMaker, device_, kCmdMemSize);
    cmdbufMem_ = dkMemBlockCreate(&memMaker);
    if (!cmdbufMem_) {
        LOG_ERROR("renderer: could not create command buffer memory");
        return false;
    }

    if (!createFramebufferResources()) {
        return false;
    }

    DkCmdBufMaker cmdbufMaker;
    dkCmdBufMakerDefaults(&cmdbufMaker, device_);
    cmdbuf_ = dkCmdBufCreate(&cmdbufMaker);
    if (!cmdbuf_) {
        LOG_ERROR("renderer: could not create command buffer");
        return false;
    }

    DkQueueMaker queueMaker;
    dkQueueMakerDefaults(&queueMaker, device_);
    queueMaker.flags = DkQueueFlags_Graphics;
    queue_ = dkQueueCreate(&queueMaker);
    if (!queue_) {
        LOG_ERROR("renderer: could not create graphics queue");
        return false;
    }

    ready_ = true;
    LOG_INFO("renderer: deko3d ready, %ux%u, %u framebuffers, stock clocks", kFbWidth, kFbHeight, kFbNum);
    return true;
}

bool Renderer::createFramebufferResources() {
    DkImageLayoutMaker layoutMaker;
    DkMemBlockMaker memMaker;

    // Depth buffer.
    dkImageLayoutMakerDefaults(&layoutMaker, device_);
    layoutMaker.flags = DkImageFlags_UsageRender | DkImageFlags_HwCompression;
    layoutMaker.format = DkImageFormat_Z24S8;
    layoutMaker.dimensions[0] = kFbWidth;
    layoutMaker.dimensions[1] = kFbHeight;
    DkImageLayout depthLayout;
    dkImageLayoutInitialize(&depthLayout, &layoutMaker);
    uint32_t depthSize = static_cast<uint32_t>(dkImageLayoutGetSize(&depthLayout));
    uint32_t depthAlign = dkImageLayoutGetAlignment(&depthLayout);
    depthSize = (depthSize + depthAlign - 1) & ~(depthAlign - 1);

    dkMemBlockMakerDefaults(&memMaker, device_, depthSize);
    memMaker.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    depthMem_ = dkMemBlockCreate(&memMaker);
    if (!depthMem_) {
        LOG_ERROR("renderer: could not create depth memory");
        return false;
    }
    dkImageInitialize(&depthImage_, &depthLayout, depthMem_, 0);

    // Color framebuffers.
    dkImageLayoutMakerDefaults(&layoutMaker, device_);
    layoutMaker.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    layoutMaker.format = DkImageFormat_RGBA8_Unorm;
    layoutMaker.dimensions[0] = kFbWidth;
    layoutMaker.dimensions[1] = kFbHeight;
    DkImageLayout fbLayout;
    dkImageLayoutInitialize(&fbLayout, &layoutMaker);
    uint32_t fbSize = static_cast<uint32_t>(dkImageLayoutGetSize(&fbLayout));
    uint32_t fbAlign = dkImageLayoutGetAlignment(&fbLayout);
    fbSize = (fbSize + fbAlign - 1) & ~(fbAlign - 1);

    dkMemBlockMakerDefaults(&memMaker, device_, fbSize * kFbNum);
    memMaker.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    framebufferMem_ = dkMemBlockCreate(&memMaker);
    if (!framebufferMem_) {
        LOG_ERROR("renderer: could not create framebuffer memory");
        return false;
    }

    DkImage const* images[kFbNum];
    for (uint32_t i = 0; i < kFbNum; ++i) {
        dkImageInitialize(&framebuffers_[i], &fbLayout, framebufferMem_, i * fbSize);
        images[i] = &framebuffers_[i];
    }

    DkSwapchainMaker swapMaker;
    dkSwapchainMakerDefaults(&swapMaker, device_, nwindowGetDefault(), images, kFbNum);
    swapchain_ = dkSwapchainCreate(&swapMaker);
    if (!swapchain_) {
        LOG_ERROR("renderer: could not create swapchain");
        return false;
    }
    return true;
}

void Renderer::shutdown() {
    ready_ = false;
    if (queue_) {
        dkQueueWaitIdle(queue_);
        dkQueueDestroy(queue_);
        queue_ = nullptr;
    }
    if (cmdbuf_) {
        dkCmdBufDestroy(cmdbuf_);
        cmdbuf_ = nullptr;
    }
    if (swapchain_) {
        dkSwapchainDestroy(swapchain_);
        swapchain_ = nullptr;
    }
    if (cmdbufMem_) { dkMemBlockDestroy(cmdbufMem_); cmdbufMem_ = nullptr; }
    if (uboMem_) { dkMemBlockDestroy(uboMem_); uboMem_ = nullptr; }
    if (vtxMem_) { dkMemBlockDestroy(vtxMem_); vtxMem_ = nullptr; }
    if (idxMem_) { dkMemBlockDestroy(idxMem_); idxMem_ = nullptr; }
    if (depthMem_) { dkMemBlockDestroy(depthMem_); depthMem_ = nullptr; }
    if (framebufferMem_) { dkMemBlockDestroy(framebufferMem_); framebufferMem_ = nullptr; }
    if (codeMem_) { dkMemBlockDestroy(codeMem_); codeMem_ = nullptr; }
    if (device_) {
        dkDeviceDestroy(device_);
        device_ = nullptr;
    }
}

void Renderer::drawBox(const Mat4& viewProj, const Mat4& model, Vec3 color, float glow, float tiles, uint32_t* drawIndex) {
    if (*drawIndex >= kMaxDraws) {
        return;
    }
    uint32_t slot = *drawIndex;
    ++(*drawIndex);
    DkGpuAddr addr = uboGpu_ + static_cast<DkGpuAddr>(slot) * kUboStride;

    Uniforms u;
    memcpy(u.viewProj, viewProj.m, sizeof(u.viewProj));
    memcpy(u.model, model.m, sizeof(u.model));
    u.color[0] = color.x;
    u.color[1] = color.y;
    u.color[2] = color.z;
    u.color[3] = 1.0f;
    u.params[0] = glow;
    u.params[1] = tiles;
    u.params[2] = 0.0f;
    u.params[3] = 0.0f;

    dkCmdBufPushConstants(cmdbuf_, addr, kUboStride, 0, sizeof(Uniforms), &u);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, 0, addr, kUboStride);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, 0, addr, kUboStride);
    dkCmdBufDrawIndexed(cmdbuf_, DkPrimitive_Triangles, 36, 1, 0, 0, 0);
}

void Renderer::render(const Snapshot& snap) {
    if (!ready_) {
        return;
    }

    // Keep at most one frame in flight. This avoids overwriting the uniform
    // and command buffers while the GPU still reads them.
    dkQueueWaitIdle(queue_);

    int slot = dkQueueAcquireImage(queue_, swapchain_);
    if (slot < 0 || slot >= static_cast<int>(kFbNum)) {
        return;
    }

    dkCmdBufClear(cmdbuf_);
    dkCmdBufAddMemory(cmdbuf_, cmdbufMem_, 0, kCmdMemSize);

    DkImageView colorView;
    dkImageViewDefaults(&colorView, &framebuffers_[slot]);
    DkImageView depthView;
    dkImageViewDefaults(&depthView, &depthImage_);
    dkCmdBufBindRenderTarget(cmdbuf_, &colorView, &depthView);

    DkViewport viewport = {0.0f, 0.0f, static_cast<float>(kFbWidth), static_cast<float>(kFbHeight), 0.0f, 1.0f};
    DkScissor scissor = {0, 0, kFbWidth, kFbHeight};
    dkCmdBufSetViewports(cmdbuf_, 0, &viewport, 1);
    dkCmdBufSetScissors(cmdbuf_, 0, &scissor, 1);

    dkCmdBufClearColorFloat(cmdbuf_, 0, DkColorMask_RGBA, sky_.x, sky_.y, sky_.z, 1.0f);
    dkCmdBufClearDepthStencil(cmdbuf_, true, 1.0f, 0xFF, 0);

    DkRasterizerState rasterizer;
    DkColorState colorState;
    DkColorWriteState colorWriteState;
    DkDepthStencilState depthState;
    DkMultisampleState msState;
    dkRasterizerStateDefaults(&rasterizer);
    rasterizer.cullMode = DkFace_None;
    dkColorStateDefaults(&colorState);
    dkColorWriteStateDefaults(&colorWriteState);
    dkDepthStencilStateDefaults(&depthState);
    dkMultisampleStateDefaults(&msState);

    DkShader const* shaders[] = {&vsh_, &fsh_};
    dkCmdBufBindShaders(cmdbuf_, DkStageFlag_GraphicsMask, shaders, 2);
    dkCmdBufBindRasterizerState(cmdbuf_, &rasterizer);
    dkCmdBufBindMultisampleState(cmdbuf_, &msState);
    dkCmdBufBindColorState(cmdbuf_, &colorState);
    dkCmdBufBindColorWriteState(cmdbuf_, &colorWriteState);
    dkCmdBufBindDepthStencilState(cmdbuf_, &depthState);

    dkCmdBufBindVtxBuffer(cmdbuf_, 0, vtxGpu_, kVertexMemSize);
    dkCmdBufBindVtxAttribState(cmdbuf_, kVertexAttribState, 2);
    dkCmdBufBindVtxBufferState(cmdbuf_, kVertexBufferState, 1);
    dkCmdBufBindIdxBuffer(cmdbuf_, DkIdxFormat_Uint16, idxGpu_);

    // Camera follows the player from behind.
    Vec3 target = snap.playerPos + Vec3{0.0f, 0.45f, 0.0f};
    Vec3 camForward{-sinf(snap.camYaw), 0.0f, -cosf(snap.camYaw)};
    float dist = 6.8f;
    float pitch = snap.camPitch;
    float horiz = cosf(pitch) * dist;
    float height = sinf(pitch) * dist + 0.7f;
    Vec3 eye = target - camForward * horiz + Vec3{0.0f, height, 0.0f};

    Mat4 view = matLookAtRH(eye, target, Vec3{0.0f, 1.0f, 0.0f});
    Mat4 proj = matPerspectiveRH_ZO(60.0f * 0.0174532925f, static_cast<float>(kFbWidth) / static_cast<float>(kFbHeight), 0.1f, 200.0f);
    Mat4 viewProj = proj * view;

    uint32_t drawIndex = 0;
    float t = snap.timeSec;

    // Map entities.
    for (int i = 0; i < snap.entityCount && i < MAX_ENTITIES; ++i) {
        const RenderEntity& e = snap.entities[i];
        if (!e.visible) continue;
        Vec3 center = e.pos;
        if (e.bob) {
            center.y += sinf(t * 2.2f + e.pos.x * 0.6f + e.pos.z * 0.35f) * 0.16f;
        }
        float yaw = e.spin ? (t * 1.9f + e.pos.x * 0.4f + e.pos.z * 0.25f) : 0.0f;
        Mat4 model = matTranslate(center) * matRotateY(yaw) * matScale(e.half * 2.0f);
        drawBox(viewProj, model, e.color, e.glow ? 0.65f : 0.0f, e.tiles ? 1.0f : 0.0f, &drawIndex);
    }

    // Player: body, head and a small facing marker.
    Mat4 playerRot = matRotateY(snap.playerYaw);
    drawBox(viewProj, matTranslate(snap.playerPos + Vec3{0.0f, -0.33f, 0.0f}) * playerRot * matScale(Vec3{0.76f, 1.08f, 0.58f}),
            Vec3{0.16f, 0.55f, 0.95f}, 0.05f, 0.0f, &drawIndex);
    drawBox(viewProj, matTranslate(snap.playerPos + Vec3{0.0f, 0.53f, 0.0f}) * playerRot * matScale(Vec3{0.62f, 0.62f, 0.62f}),
            Vec3{0.96f, 0.78f, 0.56f}, 0.02f, 0.0f, &drawIndex);
    Vec3 faceDir{-sinf(snap.playerYaw), 0.0f, -cosf(snap.playerYaw)};
    Vec3 facePos = snap.playerPos + faceDir * 0.33f + Vec3{0.0f, 0.53f, 0.0f};
    drawBox(viewProj, matTranslate(facePos) * playerRot * matScale(Vec3{0.16f, 0.20f, 0.12f}),
            Vec3{0.98f, 0.82f, 0.25f}, 0.25f, 0.0f, &drawIndex);

    DkCmdList list = dkCmdBufFinishList(cmdbuf_);
    dkQueueSubmitCommands(queue_, list);
    dkQueuePresentImage(queue_, swapchain_, slot);
}
