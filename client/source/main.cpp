#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include <switch.h>

#include "game_pack.hpp"
#include "logger.hpp"
#include "map.hpp"
#include "renderer.hpp"
#include "simulation.hpp"

namespace {

bool fileExists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

// Prefer a game installed on the SD card, then fall back to the bundled game.
bool loadBestGamePack(GamePack* pack) {
    static const char* kCandidates[] = {
        "sdmc:/switch/NX-spaces/games/active.nxgame",
        "sdmc:/switch/NX-spaces/games/base_sandbox.nxgame",
        "romfs:/games/base_sandbox.nxgame",
    };

    for (const char* path : kCandidates) {
        if (!fileExists(path)) {
            LOG_INFO("game pack not found: %s", path);
            continue;
        }
        std::string err;
        GamePack candidate;
        if (loadGamePack(path, &candidate, &err)) {
            LOG_INFO("using game pack: %s", path);
            *pack = candidate;
            return true;
        }
        LOG_ERROR("game pack failed (%s): %s", path, err.c_str());
    }
    return false;
}

const char* kFallbackMap =
    "sky 0.20 0.34 0.52\n"
    "spawn 0 0.1 4\n"
    "box ground 0 -0.5 0 24 1 24 0.25 0.40 0.34 tiles\n";

void computeStick(s32 rawX, s32 rawY, float* outX, float* outY) {
    float x = static_cast<float>(rawX) / 32767.0f;
    float y = static_cast<float>(rawY) / 32767.0f;
    float len = sqrtf(x * x + y * y);
    const float deadzone = 0.18f;
    if (len < deadzone) {
        *outX = 0.0f;
        *outY = 0.0f;
        return;
    }
    float scale = (len - deadzone) / (1.0f - deadzone);
    if (scale > 1.0f) scale = 1.0f;
    *outX = (x / len) * scale;
    *outY = (y / len) * scale;
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    logInit();
    LOG_INFO("NX-spaces client starting");
    LOG_INFO("built with deko3d; stock clocks are not changed");

    Result rc = romfsInit();
    if (R_FAILED(rc)) {
        LOG_WARN("romfsInit failed: 0x%x", rc);
    }

    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    GamePack pack;
    if (!loadBestGamePack(&pack)) {
        LOG_ERROR("no game pack could be loaded");
        romfsExit();
        logShutdown();
        return 1;
    }

    MapDef map;
    std::string mapErr;
    if (!map.parse(pack.mapText.c_str(), &mapErr)) {
        LOG_ERROR("pack '%s' has a bad map: %s; using fallback map", pack.name.c_str(), mapErr.c_str());
        mapErr.clear();
        if (!map.parse(kFallbackMap, &mapErr)) {
            LOG_ERROR("fallback map failed: %s", mapErr.c_str());
            romfsExit();
            logShutdown();
            return 1;
        }
        pack.luaText.clear();
    }
    LOG_INFO("map loaded: %d entities, sky %.2f %.2f %.2f, spawn %.2f %.2f %.2f",
             static_cast<int>(map.entities.size()), map.sky.x, map.sky.y, map.sky.z,
             map.spawnFeet.x, map.spawnFeet.y, map.spawnFeet.z);

    SharedState shared{};
    mutexInit(&shared.mutex);
    Simulation sim(&shared, map, pack.luaText);
    if (!sim.start()) {
        LOG_ERROR("simulation failed to start");
        romfsExit();
        logShutdown();
        return 1;
    }

    Renderer renderer;
    if (!renderer.init(map.sky)) {
        LOG_ERROR("renderer failed to start");
        sim.stop();
        romfsExit();
        logShutdown();
        return 1;
    }

    LOG_INFO("controls: L-stick move, R-stick look, B jump, ZR sprint, A interact, X respawn, + exit");

    uint32_t frameCount = 0;
    u64 fpsTick = armGetSystemTick();
    bool running = true;

    while (running && appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad);
        if (down & HidNpadButton_Plus) {
            LOG_INFO("exit button pressed");
            break;
        }

        HidAnalogStickState left = padGetStickPos(&pad, 0);
        HidAnalogStickState right = padGetStickPos(&pad, 1);
        float moveX, moveY, lookX, lookY;
        computeStick(left.x, left.y, &moveX, &moveY);
        computeStick(right.x, right.y, &lookX, &lookY);

        mutexLock(&shared.mutex);
        shared.input.moveX = moveX;
        shared.input.moveY = moveY;
        shared.input.lookX = lookX;
        shared.input.lookY = lookY;
        shared.input.sprint = (held & HidNpadButton_ZR) != 0;
        if (down & HidNpadButton_B) shared.input.jump = true;
        if (down & HidNpadButton_A) shared.input.interact = true;
        if (down & HidNpadButton_X) shared.input.reset = true;
        bool hasSnap = shared.hasSnapshot;
        Snapshot snap;
        if (hasSnap) {
            snap = shared.snapshot;
        }
        mutexUnlock(&shared.mutex);

        if (!hasSnap) {
            svcSleepThread(1000000LL);
            continue;
        }

        renderer.render(snap);
        ++frameCount;

        u64 now = armGetSystemTick();
        double elapsed = static_cast<double>(armTicksToNs(now - fpsTick)) / 1000000000.0;
        if (elapsed >= 2.0) {
            LOG_INFO("fps %.1f, sim tick %u, sim time %.2fs, player %.2f %.2f %.2f, grounded %d",
                     static_cast<double>(frameCount) / elapsed, snap.tick, snap.timeSec,
                     snap.playerPos.x, snap.playerPos.y, snap.playerPos.z, snap.grounded ? 1 : 0);
            frameCount = 0;
            fpsTick = now;
        }
    }

    LOG_INFO("shutting down");
    sim.stop();
    renderer.shutdown();
    romfsExit();
    logShutdown();
    return 0;
}
