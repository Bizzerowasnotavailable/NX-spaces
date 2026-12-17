#pragma once

#include <cstdint>
#include <vector>

#include <switch.h>
#include <deko3d.h>

#include "math.hpp"
#include "simulation.hpp"
#include "ui_font.hpp"

struct UiVertex {
    float x, y;       // clip space (-1..1)
    float u, v;       // texture coordinates
    float r, g, b, a; // color tint
};

struct UiIconBatch {
    uint32_t textureIndex = 0;
    std::vector<UiVertex> verts;
};

// 2D frame built by the hub. Back uses the font atlas white pixel for panels,
// icons are drawn with pack textures, front uses the font atlas glyphs.
struct UiFrame {
    std::vector<UiVertex> back;
    std::vector<UiIconBatch> icons;
    std::vector<UiVertex> front;
};

struct TextureUpload {
    const uint8_t* rgba = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
};

// deko3d renderer for the NX-spaces client.
// Draws either a running game (3D world) or the 2D content hub.
class Renderer {
public:
    static constexpr int kMaxTextures = 192;

    Renderer() = default;
    ~Renderer();

    bool init(Vec3 skyColor);
    void shutdown();
    bool ready() const { return ready_; }

    void setSky(Vec3 skyColor) { sky_ = skyColor; }
    void render(const Snapshot& snap, const UiFrame* overlay = nullptr);
    void renderHub(const UiFrame& frame, Vec3 clearColor);

    // Replaces icon textures 1..N. Texture 0 is always the UI font atlas.
    bool setHubIcons(const std::vector<TextureUpload>& icons);

    // Sets the skin texture (Minecraft-style atlas) used for player skin boxes.
    // Pass nullptr to clear.
    void setSkinTexture(const TextureUpload* upload);

private:
    struct Uniforms {
        float viewProj[16];
        float model[16];
        float color[4];
        float params[4];
    };

    struct TextureSlot {
        DkMemBlock mem = nullptr;
        DkImage image{};
        bool valid = false;
    };

    bool createFramebufferResources();
    bool loadShader(DkShader* shader, const char* path);
    bool initUiResources();
    bool loadFontTexture();
    bool uploadTextures(int firstSlot, const TextureUpload* uploads, int count);
    void destroyTextureSlot(int slot);
    void drawBox(const Mat4& viewProj, const Mat4& model, Vec3 color, float glow, float tiles, uint32_t* drawIndex, uint32_t textureHandle = 0);
    void drawUiFrame(const UiFrame& frame);

    DkDevice device_ = nullptr;
    DkQueue queue_ = nullptr;
    DkCmdBuf cmdbuf_ = nullptr;
    DkMemBlock cmdbufMem_ = nullptr;

    DkMemBlock framebufferMem_ = nullptr;
    DkImage framebuffers_[2]{};
    DkSwapchain swapchain_ = nullptr;

    DkMemBlock depthMem_ = nullptr;
    DkImage depthImage_{};

    DkMemBlock codeMem_ = nullptr;
    uint32_t codeOffset_ = 0;
    DkShader vsh_{};
    DkShader fsh_{};
    DkShader uiVsh_{};
    DkShader uiFsh_{};

    DkMemBlock uboMem_ = nullptr;
    DkGpuAddr uboGpu_ = 0;

    DkMemBlock vtxMem_ = nullptr;
    DkGpuAddr vtxGpu_ = 0;
    DkMemBlock idxMem_ = nullptr;
    DkGpuAddr idxGpu_ = 0;

    // UI resources.
    DkMemBlock uiVboMem_ = nullptr;
    DkGpuAddr uiVboGpu_ = 0;
    DkMemBlock imageDescMem_ = nullptr;
    DkGpuAddr imageDescGpu_ = 0;
    DkMemBlock samplerDescMem_ = nullptr;
    DkGpuAddr samplerDescGpu_ = 0;
    TextureSlot textures_[kMaxTextures]{};
    TextureSlot skinTex_{};
    uint32_t skinTexHandle_ = 0;
    int iconCount_ = 0;
    bool fontReady_ = false;
    bool uiNeedsBarrier_ = true;

    Vec3 sky_{0.36f, 0.62f, 0.90f};
    bool ready_ = false;
};
