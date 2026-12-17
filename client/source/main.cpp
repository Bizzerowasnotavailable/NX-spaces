#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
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

// Edge-triggered direction input with hold repeat (for menus and lists).
bool repeatPulse(bool held, bool* prev, int* holdFrames) {
    bool fire = false;
    if (held) {
        if (!*prev) {
            fire = true;
            *holdFrames = 0;
        } else {
            ++(*holdFrames);
            if (*holdFrames >= 20 && ((*holdFrames - 20) % 5) == 0) {
                fire = true;
            }
        }
    } else {
        *holdFrames = 0;
    }
    *prev = held;
    return fire;
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    logInit();
    LOG_INFO("NX-spaces client starting (v0.5.2)");
    LOG_INFO("built with deko3d; stock clocks are not changed");

    Result rc = romfsInit();
    if (R_FAILED(rc)) {
        LOG_WARN("romfsInit failed: 0x%x", rc);
    }

    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    // Scan installed content: bundled base game + maps + add-ons + skins, then SD card.
    Catalog catalog;
    catalog.scan();

    // Resolve the equipped player skin (saved name, then "default", then the first skin).
    auto findSkinIndex = [&](const std::string& name) -> int {
        if (name.empty()) return -1;
        for (int i = 0; i < static_cast<int>(catalog.skins.size()); ++i) {
            const std::string& skinName = catalog.skins[static_cast<size_t>(i)].def.name;
            if (skinName.size() != name.size()) continue;
            bool same = true;
            for (size_t j = 0; j < name.size(); ++j) {
                if (std::tolower(static_cast<unsigned char>(skinName[j])) !=
                    std::tolower(static_cast<unsigned char>(name[j]))) {
                    same = false;
                    break;
                }
            }
            if (same) return i;
        }
        return -1;
    };
    std::string equippedSkinName = loadEquippedSkinName();
    int equippedSkinIndex = findSkinIndex(equippedSkinName);
    if (equippedSkinIndex < 0 && !catalog.skins.empty()) {
        equippedSkinIndex = findSkinIndex("default");
        if (equippedSkinIndex < 0) equippedSkinIndex = 0;
        equippedSkinName = catalog.skins[static_cast<size_t>(equippedSkinIndex)].def.name;
        saveEquippedSkinName(equippedSkinName);
    }
    if (equippedSkinIndex < 0) equippedSkinName.clear();
    LOG_INFO("equipped skin: %s", equippedSkinName.empty() ? "none" : equippedSkinName.c_str());

    Renderer renderer;
    Vec3 hubClear{0.054f, 0.071f, 0.110f};
    if (!renderer.init(hubClear)) {
        LOG_ERROR("renderer failed to start");
        romfsExit();
        logShutdown();
        return 1;
    }

    // Upload pack, add-on, and skin icons into UI texture slots 1..N.
    auto uploadHubIcons = [&]() {
        std::vector<TextureUpload> icons;
        icons.reserve(catalog.entries.size() + catalog.addons.size() + catalog.skins.size());
        for (const CatalogEntry& entry : catalog.entries) {
            TextureUpload up;
            up.rgba = entry.pack.iconRgba.data();
            up.width = kPackIconSize;
            up.height = kPackIconSize;
            icons.push_back(up);
        }
        for (AddonEntry& addon : catalog.addons) {
            addon.iconSlot = 0;
            if (!addon.def.hasIcon || addon.def.iconRgba.empty()) continue;
            TextureUpload up;
            up.rgba = addon.def.iconRgba.data();
            up.width = kAddonIconSize;
            up.height = kAddonIconSize;
            addon.iconSlot = static_cast<int>(icons.size()) + 1;
            icons.push_back(up);
        }
        for (SkinEntry& skin : catalog.skins) {
            skin.iconSlot = 0;
            if (!skin.def.hasIcon || skin.def.iconRgba.empty()) continue;
            TextureUpload up;
            up.rgba = skin.def.iconRgba.data();
            up.width = kSkinIconSize;
            up.height = kSkinIconSize;
            skin.iconSlot = static_cast<int>(icons.size()) + 1;
            icons.push_back(up);
        }
        if (!renderer.setHubIcons(icons)) {
            LOG_WARN("hub icons failed to upload; hub will show placeholder tiles");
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
            online.checkAppUpdate();
        }
    }
    OnlineCatalog::Status onlineStatus;

    Hub hub;
    hub.setEquippedSkin(equippedSkinName);
    hub.reset(catalog);

    SharedState shared{};
    mutexInit(&shared.mutex);
    Simulation* sim = nullptr;
    int sessionCount = 0;

    enum class Mode { Hub, Playing };
    Mode mode = Mode::Hub;
    bool running = true;

    HudState hud;
    std::unique_ptr<Snapshot> snapBuf(new Snapshot());
    UiFrame hubFrame;
    UiFrame overlay;
    int toastFrames = 0;
    bool menuPrevUp = false;
    bool menuPrevDown = false;
    int menuHoldUp = 0;
    int menuHoldDown = 0;
    bool gameThirdPerson = false;

    auto setToast = [&](const std::string& msg, bool error) {
        hud.toast = msg;
        hud.toastError = error;
        toastFrames = 180;
    };

    LOG_INFO("hub controls: D-pad/stick select, A launch/download/equip skin, Y search, X check online, L/R page, ZL/ZR tab, + exit");
    LOG_INFO("game controls: L-stick move, R-stick look, B jump, ZR sprint, A interact/grab, X respawn, Y spawn menu (maps), R3 toggle 1st/3rd person, Minus hub, Plus exit");
    LOG_INFO("spawn menu controls (sandbox maps only): Y open/close, Up/Down select, A spawn, B close, X clear all");
    LOG_INFO("map object controls (sandbox maps only): A grab/drop the object you look at, X respawn");

    uint32_t frameCount = 0;
    u64 fpsTick = armGetSystemTick();
    bool loggedHubFrame = false;
    bool loggedGameFrame = false;
    bool appUpdateNotified = false;

    while (running && appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad);

        if (mode == Mode::Hub) {
            online.poll(&onlineStatus);
            if (onlineStatus.appUpdateChecked && onlineStatus.appUpdateAvailable && !appUpdateNotified) {
                appUpdateNotified = true;
                std::string msg = "Update available: " + onlineStatus.appLatestVersion;
                setToast(msg, false);
                LOG_INFO("hub: %s", msg.c_str());
            }
            if (onlineStatus.downloadDone) {
                if (onlineStatus.downloadOk) {
                    LOG_INFO("hub: download finished, rescanning library");
                    catalog.scan();
                    uploadHubIcons();
                    hub.setEquippedSkin(equippedSkinName);
                    hub.reset(catalog);
                    hub.focusDownload(onlineStatus.downloadKind, onlineStatus.downloadId, catalog, onlineStatus);
                } else {
                    LOG_ERROR("hub: download failed: %s", onlineStatus.downloadMessage.c_str());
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
                const std::vector<RemoteItem>* remote = &onlineStatus.games;
                if (action.remoteKind == RemoteKind::Map) remote = &onlineStatus.maps;
                else if (action.remoteKind == RemoteKind::Addon) remote = &onlineStatus.addons;
                if (action.remoteIndex < 0 || action.remoteIndex >= static_cast<int>(remote->size())) {
                    LOG_ERROR("hub: bad remote index %d", action.remoteIndex);
                } else if (onlineStatus.downloading) {
                    LOG_INFO("hub: download already running");
                } else {
                    online.download((*remote)[static_cast<size_t>(action.remoteIndex)]);
                }
                continue;
            }
            if (action.equipSkin) {
                if (action.skinIndex >= 0 && action.skinIndex < static_cast<int>(catalog.skins.size())) {
                    equippedSkinName = catalog.skins[static_cast<size_t>(action.skinIndex)].def.name;
                    saveEquippedSkinName(equippedSkinName);
                    hub.setEquippedSkin(equippedSkinName);
                    LOG_INFO("hub: equipped skin '%s'", equippedSkinName.c_str());
                } else {
                    LOG_ERROR("hub: bad skin index %d", action.skinIndex);
                }
                continue;
            }
            if (action.launch) {
                const MapDef* mapDef = nullptr;
                std::string luaSource;
                bool sandbox = false;
                std::vector<AddonDef> addons;
                std::string launchTitle;
                std::string launchId;

                if (action.launchMap) {
                    if (action.mapIndex < 0 || action.mapIndex >= static_cast<int>(catalog.maps.size())) {
                        LOG_ERROR("hub: bad map launch index %d", action.mapIndex);
                    } else {
                        const MapEntry& entry = catalog.maps[action.mapIndex];
                        mapDef = &entry.map;
                        sandbox = true;
                        launchTitle = entry.title;
                        launchId = entry.name;
                        addons.reserve(catalog.addons.size());
                        for (const AddonEntry& addonEntry : catalog.addons) {
                            AddonDef def = addonEntry.def;
                            std::vector<uint8_t>().swap(def.iconRgba);
                            def.hasIcon = false;
                            addons.push_back(std::move(def));
                        }
                    }
                } else {
                    if (action.packIndex < 0 || action.packIndex >= static_cast<int>(catalog.entries.size())) {
                        LOG_ERROR("hub: bad launch index %d", action.packIndex);
                    } else {
                        const CatalogEntry& entry = catalog.entries[action.packIndex];
                        mapDef = &entry.map;
                        luaSource = entry.pack.luaText;
                        sandbox = false;
                        launchTitle = entry.pack.title;
                        launchId = entry.pack.name;
                    }
                }

                if (mapDef) {
                    const SkinDef* skinDef = nullptr;
                    for (const SkinEntry& skinEntry : catalog.skins) {
                        if (skinEntry.def.name == equippedSkinName) {
                            skinDef = &skinEntry.def;
                            break;
                        }
                    }
                    if (!skinDef && !catalog.skins.empty()) skinDef = &catalog.skins[0].def;

                    mutexLock(&shared.mutex);
                    shared.input = InputState{};
                    shared.spawnRequest = -1;
                    shared.clearRequest = false;
                    shared.hasSnapshot = false;
                    mutexUnlock(&shared.mutex);

                    renderer.setSky(mapDef->sky);
                    if (skinDef) {
                        std::vector<TextureUpload> tu;
                        for (const SkinDef::SkinTexture& t : skinDef->textures) {
                            TextureUpload u;
                            u.rgba = t.rgba.data();
                            u.width = t.w;
                            u.height = t.h;
                            tu.push_back(u);
                        }
                        renderer.setSkinTextures(tu);
                    } else {
                        renderer.setSkinTextures({});
                    }
                    sim = new Simulation(&shared, *mapDef, luaSource, sandbox, addons, skinDef);
                    if (!sim->start()) {
                        LOG_ERROR("hub: simulation failed to start for '%s'", launchId.c_str());
                        delete sim;
                        sim = nullptr;
                    } else {
                        ++sessionCount;
                        mode = Mode::Playing;
                        frameCount = 0;
                        fpsTick = armGetSystemTick();
                        loggedGameFrame = false;
                        hud = HudState{};
                        hud.sandbox = sandbox;
                        snapBuf.reset(new Snapshot());
                        toastFrames = 0;
                        gameThirdPerson = false;
                        menuPrevUp = menuPrevDown = false;
                        menuHoldUp = menuHoldDown = 0;
                        if (sandbox) {
                            setToast("Press Y for spawn menu, A to grab objects", false);
                            toastFrames = 300;
                        }
                        LOG_INFO("hub: launching %s '%s' (%s), session %d, skin '%s'",
                                 sandbox ? "map" : "pack", launchTitle.c_str(), launchId.c_str(), sessionCount,
                                 skinDef ? skinDef->name.c_str() : "none");
                        LOG_INFO("game controls: L-stick move, R-stick look, B jump, ZR sprint, A interact/grab, X respawn, Y spawn menu (maps), R3 toggle 1st/3rd person, Minus hub, Plus exit");
                    }
                }
                continue;
            }

            hub.buildFrame(catalog, onlineStatus, &hubFrame);
            renderer.renderHub(hubFrame, hubClear);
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
            hud = HudState{};
            toastFrames = 0;
            hub.setEquippedSkin(equippedSkinName);
            hub.reset(catalog);
            continue;
        }
        if (down & HidNpadButton_StickR) {
            mutexLock(&shared.mutex);
            shared.input.toggleCamera = true;
            mutexUnlock(&shared.mutex);
        }

        if (toastFrames > 0) {
            --toastFrames;
            if (toastFrames == 0) {
                hud.toast.clear();
                hud.toastError = false;
            }
        }

        HidAnalogStickState left = padGetStickPos(&pad, 0);
        HidAnalogStickState right = padGetStickPos(&pad, 1);
        float moveX, moveY, lookX, lookY;
        computeStick(left.x, left.y, &moveX, &moveY);
        computeStick(right.x, right.y, &lookX, &lookY);

        Snapshot& snap = *snapBuf;
        bool hasSnap = false;
        mutexLock(&shared.mutex);
        hasSnap = shared.hasSnapshot;
        if (hasSnap) {
            snap = shared.snapshot;
        }
        mutexUnlock(&shared.mutex);

        // Spawn menu (sandbox maps only).
        const int addonCount = static_cast<int>(catalog.addons.size());
        if (hud.selectedAddon >= addonCount) hud.selectedAddon = addonCount > 0 ? addonCount - 1 : 0;
        if (hud.selectedAddon < 0) hud.selectedAddon = 0;
        bool menuWasOpen = hud.sandbox && hud.menuOpen;

        if (down & HidNpadButton_Y) {
            if (!hud.sandbox) {
                setToast("Add-ons are off in Activities", true);
                LOG_INFO("spawn menu: rejected (add-ons are off in activities)");
            } else {
                hud.menuOpen = !hud.menuOpen;
                menuPrevUp = menuPrevDown = false;
                menuHoldUp = menuHoldDown = 0;
            }
        }

        bool menuOpen = hud.sandbox && hud.menuOpen;
        bool spawnReq = false;
        int spawnIndex = -1;
        bool clearReq = false;

        if (menuOpen) {
            bool upHeld = (held & HidNpadButton_Up) != 0 || static_cast<float>(left.y) / 32767.0f > 0.55f;
            bool downHeld = (held & HidNpadButton_Down) != 0 || static_cast<float>(left.y) / 32767.0f < -0.55f;
            bool upPulse = repeatPulse(upHeld, &menuPrevUp, &menuHoldUp);
            bool downPulse = repeatPulse(downHeld, &menuPrevDown, &menuHoldDown);
            if (addonCount > 0) {
                if (upPulse) hud.selectedAddon = (hud.selectedAddon + addonCount - 1) % addonCount;
                if (downPulse) hud.selectedAddon = (hud.selectedAddon + 1) % addonCount;
            }

            if (down & HidNpadButton_A) {
                if (addonCount == 0) {
                    setToast("No add-ons installed - copy .nxaddon files to SD card", true);
                } else if (snap.spawnedTotal >= MAX_SPAWNED_ADDONS) {
                    setToast("Spawn limit reached", true);
                } else {
                    spawnReq = true;
                    spawnIndex = hud.selectedAddon;
                    const std::string& title = catalog.addons[static_cast<size_t>(spawnIndex)].def.title;
                    setToast("Spawned " + (title.empty() ? std::string("add-on") : title), false);
                }
            }
            if (down & HidNpadButton_X) {
                clearReq = true;
                setToast("Cleared spawned add-ons", false);
            }
            if (down & HidNpadButton_B) {
                hud.menuOpen = false;
                menuOpen = false;
                menuPrevUp = menuPrevDown = false;
                menuHoldUp = menuHoldDown = 0;
            }
        } else {
            menuPrevUp = menuPrevDown = false;
            menuHoldUp = menuHoldDown = 0;
        }

        // While the spawn menu is open (or just closing on this frame), the
        // game buttons do not leak into movement, jump, interact, or respawn.
        bool gameInput = !menuOpen && !menuWasOpen;
        mutexLock(&shared.mutex);
        shared.input.moveX = gameInput ? moveX : 0.0f;
        shared.input.moveY = gameInput ? moveY : 0.0f;
        shared.input.lookX = gameInput ? lookX : 0.0f;
        shared.input.lookY = gameInput ? lookY : 0.0f;
        shared.input.sprint = gameInput && (held & HidNpadButton_ZR) != 0;
        if (gameInput) {
            if (down & HidNpadButton_B) shared.input.jump = true;
            if (down & HidNpadButton_A) shared.input.interact = true;
            if (down & HidNpadButton_X) shared.input.reset = true;
        }
        if (spawnReq) shared.spawnRequest = spawnIndex;
        if (clearReq) shared.clearRequest = true;
        hasSnap = shared.hasSnapshot;
        mutexUnlock(&shared.mutex);

        if (!hasSnap) {
            svcSleepThread(1000000LL);
            continue;
        }

        if (spawnReq || clearReq) {
            // Copy the newest snapshot if the simulation already processed our
            // request; otherwise the previous copy is still a valid frame.
            mutexLock(&shared.mutex);
            snap = shared.snapshot;
            mutexUnlock(&shared.mutex);
        }

        hud.spawnedTotal = snap.spawnedTotal;
        hud.holding = snap.holding;
        memcpy(hud.spawnedByAddon, snap.spawnedByAddon, sizeof(hud.spawnedByAddon));

        if (snap.thirdPerson != gameThirdPerson) {
            gameThirdPerson = snap.thirdPerson;
            setToast(gameThirdPerson ? "Third person" : "First person", false);
            LOG_INFO("camera: %s person", gameThirdPerson ? "third" : "first");
        }

        buildGameHudFrame(catalog, hud, &overlay);
        renderer.render(snap, &overlay);
        if (!loggedGameFrame) {
            LOG_INFO("game: first frame presented");
            loggedGameFrame = true;
        }
        ++frameCount;

        u64 now = armGetSystemTick();
        double elapsed = static_cast<double>(armTicksToNs(now - fpsTick)) / 1000000000.0;
        if (elapsed >= 2.0) {
            LOG_INFO("fps %.1f, sim tick %u, sim time %.2fs, player %.2f %.2f %.2f, grounded %d, spawned %d",
                     static_cast<double>(frameCount) / elapsed, snap.tick, snap.timeSec,
                     snap.playerPos.x, snap.playerPos.y, snap.playerPos.z, snap.grounded ? 1 : 0,
                     snap.spawnedTotal);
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
