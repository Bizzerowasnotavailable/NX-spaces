#pragma once

#include <atomic>
#include <string>
#include <vector>

#include <switch.h>

#include "addon.hpp"
#include "lua_script.hpp"
#include "map.hpp"
#include "math.hpp"
#include "skin.hpp"

constexpr int MAX_SPAWNED_ADDONS = 32;
constexpr int MAX_ADDON_RENDER_BOXES = MAX_SPAWNED_ADDONS * MAX_ADDON_BOXES;
constexpr int MAX_SKIN_RENDER_BOXES = MAX_SKIN_BOXES;

struct InputState {
    float moveX = 0.0f;
    float moveY = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    bool jump = false;
    bool sprint = false;
    bool interact = false;
    bool reset = false;
    bool toggleCamera = false;
};

struct RenderEntity {
    Vec3 pos;
    Vec3 half;
    Vec3 color;
    float yaw = 0.0f;
    bool visible = true;
    bool spin = false;
    bool bob = false;
    bool tiles = false;
    bool glow = false;
    bool useTexture = false;
};

struct Snapshot {
    Vec3 playerPos;
    Vec3 playerVel;
    float playerYaw = 0.0f;
    float camYaw = 0.0f;
    float camPitch = 0.0f;
    bool grounded = false;
    bool holding = false;
    bool thirdPerson = false;
    uint32_t tick = 0;
    float timeSec = 0.0f;
    int entityCount = 0;
    RenderEntity entities[MAX_ENTITIES];

    // Spawned add-ons (sandbox maps only).
    int addonBoxCount = 0;
    RenderEntity addonBoxes[MAX_ADDON_RENDER_BOXES];
    int spawnedTotal = 0;
    int spawnedByAddon[MAX_ADDONS] = {};

    // First-person player skin boxes (cosmetic, all modes).
    int playerBoxCount = 0;
    RenderEntity playerBoxes[MAX_SKIN_RENDER_BOXES];
};

struct SharedState {
    Mutex mutex;
    InputState input;
    Snapshot snapshot;
    bool hasSnapshot = false;

    // Requests from the main thread, consumed by the simulation thread.
    int spawnRequest = -1;  // add-on index, -1 = none
    bool clearRequest = false;
};

// Fixed-step game simulation. Runs on its own thread so rendering and input
// never wait for physics or Lua scripting.
class Simulation {
public:
    Simulation(SharedState* shared, const MapDef& map, const std::string& luaSource,
               bool sandbox, const std::vector<AddonDef>& addons, const SkinDef* skin = nullptr);
    ~Simulation();

    bool start();
    void stop();

    // ---- Called by Lua bindings (simulation thread only) ----
    void luaLog(const std::string& msg);
    bool luaPlayerGetPos(Vec3* feet);
    void luaPlayerSetPos(Vec3 feet, bool keepVelocity);
    bool luaPlayerGetVel(Vec3* vel);
    void luaPlayerSetVel(Vec3 vel);
    bool luaPlayerOnGround();
    bool luaEntityExists(const char* name) const;
    bool luaEntityGetPos(const char* name, Vec3* center) const;
    bool luaEntitySetPos(const char* name, Vec3 center);
    bool luaEntitySetColor(const char* name, Vec3 color);
    bool luaEntitySetVisible(const char* name, bool visible);
    bool luaEntityIsVisible(const char* name) const;
    bool luaEntitySetSolid(const char* name, bool solid);
    bool luaEntitySetSpin(const char* name, bool spin);
    bool luaEntityDistance(const char* name, float* outDist) const;
    float luaGetTime() const;

private:
    struct RtEntity {
        Entity def;
        Vec3 pos;
        Vec3 color;
        Vec3 vel;
        bool visible = true;
        bool solid = true;
        bool spin = false;
        bool bob = false;
        bool movable = false;
        bool held = false;
        bool inZone = false;
    };

    struct SpawnedAddon {
        int addonIndex = -1;
        Vec3 pos;         // world center of the add-on bounds
        Vec3 half;        // axis-aligned half extents after yaw
        Vec3 vel;
        float yaw = 0.0f;
        bool solid = true;
        bool held = false;
    };

    static void threadProc(void* arg);
    void run();
    void publish();
    void respawn(bool logIt);
    RtEntity* findEntity(const char* name);
    const RtEntity* findEntity(const char* name) const;
    void step(const InputState& in, float dt);
    void updateTriggers();
    void doInteract();
    bool overlapsSolid(Vec3 pos, const RtEntity& e) const;
    bool overlapsAddon(Vec3 pos, const SpawnedAddon& s) const;
    bool positionFree(Vec3 pos) const;
    bool processRequests();
    void spawnAddon(int addonIndex);
    void updateSpawnedAddons(float dt);
    void updateMovableEntities(float dt);
    void resolveBodyAxis(Vec3& pos, Vec3& vel, Vec3 half, Vec3 otherPos, Vec3 otherHalf, int axis,
                         float delta);
    void moveBodyAxis(Vec3* pos, Vec3* vel, Vec3 half, int selfAddon, int selfEntity, int axis,
                      float delta);
    bool depenetrateBody(Vec3* pos, Vec3* vel, Vec3 half, int selfAddon, int selfEntity);
    void resolveDynamicOverlaps();
    void doGrabOrDrop();
    void releaseHeld(bool logIt);
    void clearHeldState();
    bool carryPositionFree(Vec3 pos, Vec3 half, int ignoreAddon, int ignoreEntity) const;
    Vec3 carryTarget(Vec3 half, int ignoreAddon, int ignoreEntity, Vec3 fallback) const;
    void updateHeld();

    SharedState* shared_ = nullptr;
    MapDef map_;
    std::vector<RtEntity> entities_;
    std::string luaSource_;
    LuaScript lua_;
    bool sandbox_ = false;
    bool hasScript_ = false;
    std::vector<AddonDef> addons_;
    std::vector<SpawnedAddon> spawned_;
    std::vector<ModelBox> skinBoxes_;

    // Player state. pos is the center of the player's collision box.
    Vec3 playerPos_;
    Vec3 playerVel_;
    float playerYaw_ = 0.0f;
    float camYaw_ = 0.0f;
    float camPitch_ = 0.0f;
    bool thirdPerson_ = false;
    bool grounded_ = false;

    bool holding_ = false;
    bool heldIsAddon_ = false;
    int heldEntity_ = -1;
    int heldAddon_ = -1;

    uint32_t tick_ = 0;
    float timeSec_ = 0.0f;

    Thread thread_{};
    bool threadStarted_ = false;
    std::atomic<bool> stop_{false};
};
