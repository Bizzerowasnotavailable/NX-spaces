#include "renderer.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "logger.hpp"
#include "png_decode.hpp"

namespace {

constexpr uint32_t kFbWidth = 1280;
constexpr uint32_t kFbHeight = 720;
constexpr uint32_t kFbNum = 2;

constexpr uint32_t kCodeMemSize = 64 * 1024;
constexpr uint32_t kCmdMemSize = 1024 * 1024;
constexpr uint32_t kUboStride = DK_UNIFORM_BUF_ALIGNMENT; // 256
constexpr uint32_t kMaxDraws = MAX_ENTITIES + MAX_ADDON_RENDER_BOXES + MAX_SKIN_RENDER_BOXES + 8;
constexpr uint32_t kUboMemSize = ((kUboStride * kMaxDraws) + 4095) & ~4095u;
constexpr uint32_t kVertexMemSize = 4096;
constexpr uint32_t kIndexMemSize = 4096;
constexpr uint32_t kUiVboSize = 1024 * 1024;
constexpr uint32_t kMaxUiVerts = kUiVboSize / 32;

struct Vertex {
    float pos[3];
    float normal[3];
    float uv[2];
};

constexpr Vertex kCubeVertices[24] = {
    // +Z
    {{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
    {{0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
    {{0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
    {{-0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    // -Z
    {{0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {1.0f, 0.0f}},
    {{-0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f}},
    {{-0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f}},
    {{0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {1.0f, 1.0f}},
    // +X
    {{0.5f, -0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
    {{0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{0.5f, 0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
    {{0.5f, 0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}},
    // -X
    {{-0.5f, -0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
    {{-0.5f, -0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{-0.5f, 0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, 0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}},
    // +Y
    {{-0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
    {{0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
    {{0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}},
    // -Y
    {{-0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f}},
    {{0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}, {1.0f, 0.0f}},
    {{0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}, {0.0f, 1.0f}},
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
    {0, 0, offsetof(Vertex, uv), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0},
};

constexpr DkVtxBufferState kVertexBufferState[] = {
    {sizeof(Vertex), 0},
};

static_assert(kMaxDraws <= (1u << 16), "draw slot index overflow");
static_assert(sizeof(UiVertex) == 32, "UiVertex must be tightly packed for the UI VBO");
static_assert(sizeof(DkImageDescriptor) == 32 && sizeof(DkSamplerDescriptor) == 32, "descriptor size mismatch");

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
        !loadShader(&fsh_, "romfs:/shaders/world_fsh.dksh") ||
        !loadShader(&uiVsh_, "romfs:/shaders/ui_vsh.dksh") ||
        !loadShader(&uiFsh_, "romfs:/shaders/ui_fsh.dksh")) {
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

    if (!initUiResources()) {
        LOG_ERROR("renderer: could not create hub UI resources");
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
    for (int i = 0; i < kMaxTextures; ++i) {
        destroyTextureSlot(i);
    }
    fontReady_ = false;
    iconCount_ = 0;
    if (uiVboMem_) { dkMemBlockDestroy(uiVboMem_); uiVboMem_ = nullptr; }
    if (imageDescMem_) { dkMemBlockDestroy(imageDescMem_); imageDescMem_ = nullptr; }
    if (samplerDescMem_) { dkMemBlockDestroy(samplerDescMem_); samplerDescMem_ = nullptr; }
    if (codeMem_) { dkMemBlockDestroy(codeMem_); codeMem_ = nullptr; }
    if (device_) {
        dkDeviceDestroy(device_);
        device_ = nullptr;
    }
}

void Renderer::drawBox(const Mat4& viewProj, const Mat4& model, Vec3 color, float glow, float tiles, uint32_t* drawIndex, uint32_t textureHandle) {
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
    u.params[2] = textureHandle != 0 ? 1.0f : 0.0f;
    u.params[3] = 0.0f;

    dkCmdBufPushConstants(cmdbuf_, addr, kUboStride, 0, sizeof(Uniforms), &u);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Vertex, 0, addr, kUboStride);
    dkCmdBufBindUniformBuffer(cmdbuf_, DkStage_Fragment, 0, addr, kUboStride);
    if (textureHandle != 0) {
        dkCmdBufBindTexture(cmdbuf_, DkStage_Fragment, 0, textureHandle);
    }
    dkCmdBufDrawIndexed(cmdbuf_, DkPrimitive_Triangles, 36, 1, 0, 0, 0);
}

bool Renderer::initUiResources() {
    DkMemBlockMaker memMaker;

    dkMemBlockMakerDefaults(&memMaker, device_, kUiVboSize);
    uiVboMem_ = dkMemBlockCreate(&memMaker);
    if (!uiVboMem_) {
        LOG_ERROR("renderer: could not create UI vertex buffer");
        return false;
    }
    uiVboGpu_ = dkMemBlockGetGpuAddr(uiVboMem_);

    dkMemBlockMakerDefaults(&memMaker, device_, 8192);
    imageDescMem_ = dkMemBlockCreate(&memMaker);
    dkMemBlockMakerDefaults(&memMaker, device_, 4096);
    samplerDescMem_ = dkMemBlockCreate(&memMaker);
    if (!imageDescMem_ || !samplerDescMem_) {
        LOG_ERROR("renderer: could not create descriptor memory");
        return false;
    }
    imageDescGpu_ = dkMemBlockGetGpuAddr(imageDescMem_);
    samplerDescGpu_ = dkMemBlockGetGpuAddr(samplerDescMem_);

    // One linear clamp sampler for the whole UI, written by the CPU into
    // the GPU-visible descriptor memory.
    DkSampler sampler;
    dkSamplerDefaults(&sampler);
    sampler.minFilter = DkFilter_Linear;
    sampler.magFilter = DkFilter_Linear;
    sampler.wrapMode[0] = DkWrapMode_ClampToEdge;
    sampler.wrapMode[1] = DkWrapMode_ClampToEdge;
    sampler.wrapMode[2] = DkWrapMode_ClampToEdge;
    DkSamplerDescriptor* samplerDesc = static_cast<DkSamplerDescriptor*>(dkMemBlockGetCpuAddr(samplerDescMem_));
    dkSamplerDescriptorInitialize(samplerDesc, &sampler);

    if (!loadFontTexture()) {
        return false;
    }
    LOG_INFO("renderer: UI pipeline ready (%d texture slots)", kMaxTextures);
    return true;
}

bool Renderer::loadFontTexture() {
    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    std::string err;
    if (!loadPngFile("romfs:/fonts/ui_font.png", &rgba, &w, &h, &err)) {
        LOG_ERROR("renderer: could not load UI font: %s", err.c_str());
        return false;
    }
    if (w != static_cast<uint32_t>(ui_font::kAtlasW) || h != static_cast<uint32_t>(ui_font::kAtlasH)) {
        LOG_ERROR("renderer: UI font has wrong size %ux%u (expected %dx%d)", w, h, ui_font::kAtlasW, ui_font::kAtlasH);
        return false;
    }
    TextureUpload up{rgba.data(), w, h};
    if (!uploadTextures(0, &up, 1)) {
        return false;
    }
    fontReady_ = true;
    LOG_INFO("renderer: UI font atlas %ux%u loaded", w, h);
    return true;
}

void Renderer::destroyTextureSlot(int slot) {
    if (slot < 0 || slot >= kMaxTextures) return;
    if (textures_[slot].mem) {
        dkMemBlockDestroy(textures_[slot].mem);
        textures_[slot].mem = nullptr;
    }
    textures_[slot].valid = false;
}

bool Renderer::uploadTextures(int firstSlot, const TextureUpload* uploads, int count) {
    if (count <= 0) return true;
    if (firstSlot < 0 || firstSlot + count > kMaxTextures || !uploads) {
        LOG_ERROR("renderer: bad texture upload range");
        return false;
    }
    if (!device_ || !queue_ || !imageDescMem_) {
        return false;
    }

    // Wait until no frame uses the old texture memory or descriptors.
    dkQueueWaitIdle(queue_);
    for (int i = 0; i < count; ++i) {
        destroyTextureSlot(firstSlot + i);
    }

    DkImageDescriptor* descBase = static_cast<DkImageDescriptor*>(dkMemBlockGetCpuAddr(imageDescMem_));
    for (int i = 0; i < count; ++i) {
        const TextureUpload& up = uploads[i];
        int slot = firstSlot + i;
        if (!up.rgba || up.width == 0 || up.height == 0 || up.width > 2048 || up.height > 2048) {
            LOG_ERROR("renderer: invalid texture upload at slot %d", slot);
            for (int j = 0; j < i; ++j) destroyTextureSlot(firstSlot + j);
            uiNeedsBarrier_ = true;
            return false;
        }
        if ((up.width * 4u) % DK_IMAGE_LINEAR_STRIDE_ALIGNMENT != 0) {
            LOG_ERROR("renderer: texture width %u is not row-aligned", up.width);
            for (int j = 0; j < i; ++j) destroyTextureSlot(firstSlot + j);
            uiNeedsBarrier_ = true;
            return false;
        }

        // Pitch-linear image in CPU-visible memory. The CPU writes pixels
        // directly where the GPU samples them: no staging buffer and no
        // copy command are needed.
        uint32_t pitch = up.width * 4u;
        uint64_t bytes = static_cast<uint64_t>(pitch) * up.height;
        if (bytes + 4095u > 0xFFFFFFFFull) {
            LOG_ERROR("renderer: texture %ux%u is too large", up.width, up.height);
            for (int j = 0; j < i; ++j) destroyTextureSlot(firstSlot + j);
            uiNeedsBarrier_ = true;
            return false;
        }
        uint32_t memSize = static_cast<uint32_t>((bytes + 4095u) & ~4095ull);

        DkMemBlockMaker memMaker;
        dkMemBlockMakerDefaults(&memMaker, device_, memSize);
        memMaker.flags = DkMemBlockFlags_CpuCached | DkMemBlockFlags_GpuCached;
        DkMemBlock mem = dkMemBlockCreate(&memMaker);
        if (!mem) {
            LOG_ERROR("renderer: could not create texture memory for slot %d", slot);
            for (int j = 0; j < i; ++j) destroyTextureSlot(firstSlot + j);
            uiNeedsBarrier_ = true;
            return false;
        }

        uint8_t* dst = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(mem));
        const uint8_t* src = up.rgba;
        for (uint32_t y = 0; y < up.height; ++y) {
            memcpy(dst + static_cast<size_t>(y) * pitch, src + static_cast<size_t>(y) * pitch, pitch);
        }
        dkMemBlockFlushCpuCache(mem, 0, static_cast<uint32_t>(bytes));

        DkImageLayoutMaker layoutMaker;
        dkImageLayoutMakerDefaults(&layoutMaker, device_);
        layoutMaker.flags = DkImageFlags_PitchLinear;
        layoutMaker.format = DkImageFormat_RGBA8_Unorm;
        layoutMaker.dimensions[0] = up.width;
        layoutMaker.dimensions[1] = up.height;
        layoutMaker.pitchStride = pitch;
        DkImageLayout layout;
        dkImageLayoutInitialize(&layout, &layoutMaker);

        textures_[slot].mem = mem;
        dkImageInitialize(&textures_[slot].image, &layout, mem, 0);
        textures_[slot].valid = true;

        DkImageView view;
        dkImageViewDefaults(&view, &textures_[slot].image);
        dkImageDescriptorInitialize(&descBase[slot], &view, false, false);
    }

    // The descriptor table was written by the CPU. The next UI frame
    // invalidates the texture and descriptor caches before it samples.
    uiNeedsBarrier_ = true;
    return true;
}

bool Renderer::setHubIcons(const std::vector<TextureUpload>& icons) {
    if (!queue_) return false;
    int count = static_cast<int>(icons.size());
    if (count > kMaxTextures - 1) count = kMaxTextures - 1;
    if (count < 0) count = 0;

    dkQueueWaitIdle(queue_);
    bool removed = false;
    for (int i = count; i < iconCount_; ++i) {
        destroyTextureSlot(1 + i);
        removed = true;
    }
    if (removed) {
        uiNeedsBarrier_ = true;
    }
    iconCount_ = count;
    if (count == 0) {
        return true;
    }
    if (!uploadTextures(1, icons.data(), count)) {
        iconCount_ = 0;
        return false;
    }
    LOG_INFO("renderer: uploaded %d hub icon texture(s)", count);
    return true;
}

void Renderer::setSkinTexture(const TextureUpload* upload) {
    if (!queue_) return;
    dkQueueWaitIdle(queue_);
    if (textures_[191].valid) {
        destroyTextureSlot(191);
        uiNeedsBarrier_ = true;
    }
    skinTexHandle_ = 0;
    if (!upload || !upload->rgba || upload->width == 0 || upload->height == 0) {
        return;
    }
    TextureUpload u = *upload;
    if (!uploadTextures(191, &u, 1)) {
        LOG_ERROR("renderer: could not upload skin texture");
        return;
    }
    skinTexHandle_ = dkMakeTextureHandle(191, 0);
    uiNeedsBarrier_ = true;
    LOG_INFO("renderer: uploaded skin texture %ux%u", upload->width, upload->height);
}

void Renderer::drawUiFrame(const UiFrame& frame) {
    struct Range {
        uint32_t texture;
        uint32_t first;
        uint32_t count;
    };
    Range ranges[2 + kMaxTextures];
    int rangeCount = 0;
    uint32_t cursor = 0;
    uint8_t* vbo = static_cast<uint8_t*>(dkMemBlockGetCpuAddr(uiVboMem_));

    auto addRange = [&](uint32_t texture, const std::vector<UiVertex>& verts) {
        if (verts.empty() || cursor >= kMaxUiVerts || rangeCount >= 2 + kMaxTextures) return;
        uint32_t count = static_cast<uint32_t>(verts.size());
        if (cursor + count > kMaxUiVerts) count = kMaxUiVerts - cursor;
        if (count == 0) return;
        memcpy(vbo + static_cast<size_t>(cursor) * sizeof(UiVertex), verts.data(), static_cast<size_t>(count) * sizeof(UiVertex));
        ranges[rangeCount++] = {texture, cursor, count};
        cursor += count;
    };

    addRange(0, frame.back);
    for (const UiIconBatch& batch : frame.icons) {
        if (batch.textureIndex >= 1 && static_cast<int>(batch.textureIndex) <= iconCount_) {
            addRange(batch.textureIndex, batch.verts);
        }
    }
    addRange(0, frame.front);

    DkRasterizerState rasterizer;
    DkColorState colorState;
    DkBlendState blendState;
    DkColorWriteState colorWriteState;
    DkDepthStencilState depthState;
    DkMultisampleState msState;
    dkRasterizerStateDefaults(&rasterizer);
    rasterizer.cullMode = DkFace_None;
    dkColorStateDefaults(&colorState);
    dkColorStateSetBlendEnable(&colorState, 0, true);
    dkBlendStateDefaults(&blendState);
    dkBlendStateSetFactors(&blendState, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha);
    dkColorWriteStateDefaults(&colorWriteState);
    dkDepthStencilStateDefaults(&depthState);
    depthState.depthTestEnable = false;
    depthState.depthWriteEnable = false;
    dkMultisampleStateDefaults(&msState);

    DkShader const* shaders[] = {&uiVsh_, &uiFsh_};
    dkCmdBufBindShaders(cmdbuf_, DkStageFlag_GraphicsMask, shaders, 2);
    dkCmdBufBindRasterizerState(cmdbuf_, &rasterizer);
    dkCmdBufBindMultisampleState(cmdbuf_, &msState);
    dkCmdBufBindColorState(cmdbuf_, &colorState);
    dkCmdBufBindBlendState(cmdbuf_, 0, &blendState);
    dkCmdBufBindColorWriteState(cmdbuf_, &colorWriteState);
    dkCmdBufBindDepthStencilState(cmdbuf_, &depthState);

    const DkVtxAttribState attribs[] = {
        {0, 0, offsetof(UiVertex, x), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0},
        {0, 0, offsetof(UiVertex, u), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0},
        {0, 0, offsetof(UiVertex, r), DkVtxAttribSize_4x32, DkVtxAttribType_Float, 0},
    };
    const DkVtxBufferState vbState[] = {{sizeof(UiVertex), 0}};
    dkCmdBufBindVtxAttribState(cmdbuf_, attribs, 3);
    dkCmdBufBindVtxBufferState(cmdbuf_, vbState, 1);
    dkCmdBufBindImageDescriptorSet(cmdbuf_, imageDescGpu_, kMaxTextures);
    dkCmdBufBindSamplerDescriptorSet(cmdbuf_, samplerDescGpu_, 1);

    if (uiNeedsBarrier_) {
        // New image descriptors or texture pixels were written by the CPU.
        // Make the GPU caches see them before the first draw.
        dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors);
        uiNeedsBarrier_ = false;
    }

    for (int i = 0; i < rangeCount; ++i) {
        const Range& r = ranges[i];
        uint32_t byteOffset = r.first * static_cast<uint32_t>(sizeof(UiVertex));
        uint32_t byteSize = r.count * static_cast<uint32_t>(sizeof(UiVertex));
        dkCmdBufBindVtxBuffer(cmdbuf_, 0, uiVboGpu_ + byteOffset, byteSize);
        dkCmdBufBindTexture(cmdbuf_, DkStage_Fragment, 0, dkMakeTextureHandle(r.texture, 0));
        dkCmdBufDraw(cmdbuf_, DkPrimitive_Triangles, r.count, 1, 0, 0);
    }
}

void Renderer::renderHub(const UiFrame& frame, Vec3 clearColor) {
    if (!ready_ || !fontReady_) {
        return;
    }

    // Keep at most one frame in flight before touching the UI vertex buffer.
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
    dkCmdBufClearColorFloat(cmdbuf_, 0, DkColorMask_RGBA, clearColor.x, clearColor.y, clearColor.z, 1.0f);
    dkCmdBufClearDepthStencil(cmdbuf_, true, 1.0f, 0xFF, 0);

    drawUiFrame(frame);

    DkCmdList list = dkCmdBufFinishList(cmdbuf_);
    dkQueueSubmitCommands(queue_, list);
    dkQueuePresentImage(queue_, swapchain_, slot);
}

void Renderer::render(const Snapshot& snap, const UiFrame* overlay) {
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

    // Make newly uploaded UI textures/descriptors visible before world draws.
    if (overlay && uiNeedsBarrier_ && fontReady_) {
        dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors);
        uiNeedsBarrier_ = false;
    }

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
    dkCmdBufBindVtxAttribState(cmdbuf_, kVertexAttribState, 3);
    dkCmdBufBindVtxBufferState(cmdbuf_, kVertexBufferState, 1);
    dkCmdBufBindIdxBuffer(cmdbuf_, DkIdxFormat_Uint16, idxGpu_);
    dkCmdBufBindImageDescriptorSet(cmdbuf_, imageDescGpu_, kMaxTextures);
    dkCmdBufBindSamplerDescriptorSet(cmdbuf_, samplerDescGpu_, 1);

    // Camera setup. First person: eye at player's eye position, looking where
    // the player faces. Third person: camera behind and above the player,
    // looking at the player's back.
    Vec3 eye;
    Vec3 lookAt;
    Mat4 viewProj;
    if (snap.thirdPerson) {
        // Third person: camera behind player, looking at their back.
        const float kCamDist = 3.0f;
        const float kCamHeight = 1.2f;
        float cp = cosf(snap.camPitch);
        float sp = sinf(snap.camPitch);
        Vec3 forward{-sinf(snap.camYaw) * cp, -sp, -cosf(snap.camYaw) * cp};
        // Camera sits behind the player (opposite of forward) and above.
        eye = snap.playerPos + Vec3{0.0f, kCamHeight, 0.0f} - forward * kCamDist;
        // Look at the player's head/upper body.
        lookAt = snap.playerPos + Vec3{0.0f, 0.9f, 0.0f};
        Mat4 view = matLookAtRH(eye, lookAt, Vec3{0.0f, 1.0f, 0.0f});
        Mat4 proj = matPerspectiveRH_ZO(60.0f * 0.0174532925f, static_cast<float>(kFbWidth) / static_cast<float>(kFbHeight), 0.1f, 200.0f);
        viewProj = proj * view;
    } else {
        // First-person camera at the player's eye position. camPitch is positive
        // looking down, clamped to -1.45..+1.45 radians by the simulation.
        eye = snap.playerPos + Vec3{0.0f, 0.72f, 0.0f};
        float cp = cosf(snap.camPitch);
        float sp = sinf(snap.camPitch);
        Vec3 lookDir{-sinf(snap.camYaw) * cp, -sp, -cosf(snap.camYaw) * cp};
        Mat4 view = matLookAtRH(eye, eye + lookDir, Vec3{0.0f, 1.0f, 0.0f});
        Mat4 proj = matPerspectiveRH_ZO(60.0f * 0.0174532925f, static_cast<float>(kFbWidth) / static_cast<float>(kFbHeight), 0.1f, 200.0f);
        viewProj = proj * view;
    }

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
        float yaw = e.yaw + (e.spin ? (t * 1.9f + e.pos.x * 0.4f + e.pos.z * 0.25f) : 0.0f);
        Mat4 model = matTranslate(center) * matRotateY(yaw) * matScale(e.half * 2.0f);
        drawBox(viewProj, model, e.color, e.glow ? 0.65f : 0.0f, e.tiles ? 1.0f : 0.0f, &drawIndex);
    }

    // Spawned add-on boxes (sandbox maps only).
    for (int i = 0; i < snap.addonBoxCount && i < MAX_ADDON_RENDER_BOXES; ++i) {
        const RenderEntity& e = snap.addonBoxes[i];
        if (!e.visible) continue;
        Mat4 model = matTranslate(e.pos) * matRotateY(e.yaw) * matScale(e.half * 2.0f);
        drawBox(viewProj, model, e.color, 0.0f, 0.0f, &drawIndex);
    }

    // First-person player skin boxes (all modes).
    for (int i = 0; i < snap.playerBoxCount && i < MAX_SKIN_RENDER_BOXES; ++i) {
        const RenderEntity& e = snap.playerBoxes[i];
        if (!e.visible) continue;
        Mat4 model = matTranslate(e.pos) * matRotateY(e.yaw) * matScale(e.half * 2.0f);
        drawBox(viewProj, model, e.color, 0.0f, 0.0f, &drawIndex, skinTexHandle_);
    }

    // HUD overlay (crosshair, spawn menu, toast) on top of the 3D view.
    if (overlay && fontReady_) {
        drawUiFrame(*overlay);
    }

    DkCmdList list = dkCmdBufFinishList(cmdbuf_);
    dkQueueSubmitCommands(queue_, list);
    dkQueuePresentImage(queue_, swapchain_, slot);
}
