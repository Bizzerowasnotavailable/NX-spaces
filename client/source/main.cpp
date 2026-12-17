#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <switch.h>

#include "catalog.hpp"
#include "hub.hpp"
#include "logger.hpp"
#include "online.hpp"
#include "renderer.hpp"
#include "simulation.hpp"
#include "ui_font.hpp"

namespace {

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

    // Scan installed content: bundled base game + SD card packs.
    Catalog catalog;
    catalog.scan();

    Renderer renderer;
    Vec3 hubClear{0.054f, 0.071f, 0.110f};
    if (!renderer.init(hubClear)) {
        LOG_ERROR("renderer failed to start");
        romfsExit();
        logShutdown();
        return 1;
    }

    // Upload pack icons into UI texture slots 1..N.
    auto uploadHubIcons = [&]() {
        std::vector<TextureUpload> icons;
        icons.reserve(catalog.entries.size());
        for (const CatalogEntry& entry : catalog.entries) {
            TextureUpload up;
            up.rgba = entry.pack.iconRgba.data();
            up.width = kPackIconSize;
            up.height = kPackIconSize;
            icons.push_back(up);
        }
        if (!renderer.setHubIcons(icons)) {
            LOG_WARN("hub icons failed to upload; hub will show empty icon boxes");
        }
    };
    uploadHubIcons();

    // Online catalog: checks the public content repo on the worker thread.
    bool socketOk = R_SUCCEEDED(socketInitializeDefault());
    if (!socketOk) {
        LOG_WARN("online: socketInitializeDefault failed; online features are off");
    }
    OnlineCatalog online;
    if (socketOk) {
        if (!online.start()) {
            LOG_WARN("online: worker did not start; online features are off");
        } else {
            online.refreshIndex();
        }
    }
    OnlineCatalog::Status onlineStatus;

    Hub hub;
    hub.reset(catalog);

    SharedState shared{};
    mutexInit(&shared.mutex);
    Simulation* sim = nullptr;
    int sessionCount = 0;

    enum class Mode { Hub, Playing };
    Mode mode = Mode::Hub;
    bool running = true;

    LOG_INFO("hub controls: D-pad/stick select, A launch/download, Y search, X check online, L/R page, ZL/ZR tab, + exit");
    LOG_INFO("game controls: L-stick move, R-stick look, B jump, ZR sprint, A interact, X respawn, Minus hub, Plus exit");

    uint32_t frameCount = 0;
    u64 fpsTick = armGetSystemTick();
    bool loggedHubFrame = false;
    bool loggedGameFrame = false;

    while (running && appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);

        if (mode == Mode::Hub) {
            online.poll(&onlineStatus);
            if (onlineStatus.downloadDone) {
                if (onlineStatus.downloadOk) {
                    LOG_INFO("hub: pack download finished, rescanning library");
                    catalog.scan();
                    uploadHubIcons();
                    hub.reset(catalog);
                    hub.focusPack(onlineStatus.downloadId, catalog, onlineStatus);
                } else {
                    LOG_ERROR("hub: pack download failed: %s", onlineStatus.downloadMessage.c_str());
                }
            }

            HubAction action = hub.update(pad, catalog, onlineStatus);
            if (action.quit) {
                LOG_INFO("exit button pressed on hub");
                break;
            }
            if (action.refreshOnline) {
                online.refreshIndex();
            }
            if (action.download) {
                if (action.remoteIndex < 0 || action.remoteIndex >= static_cast<int>(onlineStatus.games.size())) {
                    LOG_ERROR("hub: bad remote index %d", action.remoteIndex);
                } else if (onlineStatus.downloading) {
                    LOG_INFO("hub: download already running");
                } else {
                    online.download(onlineStatus.games[action.remoteIndex]);
                }
                continue;
            }
            if (action.launch) {
                if (action.packIndex < 0 || action.packIndex >= static_cast<int>(catalog.entries.size())) {
                    LOG_ERROR("hub: bad launch index %d", action.packIndex);
                } else {
                    const CatalogEntry& entry = catalog.entries[action.packIndex];
                    mutexLock(&shared.mutex);
                    shared.input = InputState{};
                    shared.hasSnapshot = false;
                    mutexUnlock(&shared.mutex);

                    renderer.setSky(entry.map.sky);
                    sim = new Simulation(&shared, entry.map, entry.pack.luaText);
                    if (!sim->start()) {
                        LOG_ERROR("hub: simulation failed to start for '%s'", entry.pack.name.c_str());
                        delete sim;
                        sim = nullptr;
                    } else {
                        ++sessionCount;
                        mode = Mode::Playing;
                        frameCount = 0;
                        fpsTick = armGetSystemTick();
                        loggedGameFrame = false;
                        LOG_INFO("hub: launching pack '%s' (%s), session %d", entry.pack.title.c_str(),
                                 entry.pack.name.c_str(), sessionCount);
                        LOG_INFO("game controls: L-stick move, R-stick look, B jump, ZR sprint, A interact, X respawn, Minus hub, Plus exit");
                    }
                }
                continue;
            }

            UiFrame frame;
            hub.buildFrame(catalog, onlineStatus, &frame);
            renderer.renderHub(frame, hubClear);
            if (!loggedHubFrame) {
                LOG_INFO("hub: first frame presented");
                loggedHubFrame = true;
            }
            continue;
        }

        // Playing mode.
        if (down & HidNpadButton_Plus) {
            LOG_INFO("exit button pressed in game");
            break;
        }
        if (down & HidNpadButton_Minus) {
            LOG_INFO("hub button pressed; returning to content hub");
            if (sim) {
                sim->stop();
                delete sim;
                sim = nullptr;
            }
            mode = Mode::Hub;
            loggedHubFrame = false;
            hub.reset(catalog);
            continue;
        }

        HidAnalogStickState left = padGetStickPos(&pad, 0);
        HidAnalogStickState right = padGetStickPos(&pad, 1);
        float moveX, moveY, lookX, lookY;
        computeStick(left.x, left.y, &moveX, &moveY);
        computeStick(right.x, right.y, &lookX, &lookY);

        bool hasSnap = false;
        Snapshot snap;
        mutexLock(&shared.mutex);
        shared.input.moveX = moveX;
        shared.input.moveY = moveY;
        shared.input.lookX = lookX;
        shared.input.lookY = lookY;
        shared.input.sprint = (padGetButtons(&pad) & HidNpadButton_ZR) != 0;
        if (down & HidNpadButton_B) shared.input.jump = true;
        if (down & HidNpadButton_A) shared.input.interact = true;
        if (down & HidNpadButton_X) shared.input.reset = true;
        hasSnap = shared.hasSnapshot;
        if (hasSnap) {
            snap = shared.snapshot;
        }
        mutexUnlock(&shared.mutex);

        if (!hasSnap) {
            svcSleepThread(1000000LL);
            continue;
        }

        renderer.render(snap);
        if (!loggedGameFrame) {
            LOG_INFO("game: first frame presented");
            loggedGameFrame = true;
        }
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
    online.shutdown();
    if (socketOk) {
        socketExit();
    }
    if (sim) {
        sim->stop();
        delete sim;
        sim = nullptr;
    }
    renderer.shutdown();
    romfsExit();
    logShutdown();
    return 0;
}
