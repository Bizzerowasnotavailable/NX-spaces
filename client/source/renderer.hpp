#pragma once

#include <cstdint>

#include <switch.h>
#include <deko3d.h>

#include "math.hpp"
#include "simulation.hpp"

// deko3d renderer for the NX-spaces client.
// The render thread records one command list per frame, using one uniform
// slice per draw. It does not touch the simulation state except for the
// snapshot it is given.
class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    bool init(Vec3 skyColor);
    void shutdown();
    void render(const Snapshot& snap);
    bool ready() const { return ready_; }

private:
    struct Uniforms {
        float viewProj[16];
        float model[16];
        float color[4];
        float params[4];
    };

    bool createFramebufferResources();
    bool loadShader(DkShader* shader, const char* path);
    void drawBox(const Mat4& viewProj, const Mat4& model, Vec3 color, float glow, float tiles, uint32_t* drawIndex);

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

    DkMemBlock uboMem_ = nullptr;
    DkGpuAddr uboGpu_ = 0;

    DkMemBlock vtxMem_ = nullptr;
    DkGpuAddr vtxGpu_ = 0;
    DkMemBlock idxMem_ = nullptr;
    DkGpuAddr idxGpu_ = 0;

    Vec3 sky_{0.36f, 0.62f, 0.90f};
    bool ready_ = false;
};
