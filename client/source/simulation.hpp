#pragma once

#include <atomic>
#include <string>
#include <vector>

#include <switch.h>

#include "lua_script.hpp"
#include "map.hpp"
#include "math.hpp"

struct InputState {
    float moveX = 0.0f;
    float moveY = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    bool jump = false;
    bool sprint = false;
    bool interact = false;
    bool reset = false;
};

struct RenderEntity {
    Vec3 pos;
    Vec3 half;
    Vec3 color;
    bool visible = true;
    bool spin = false;
    bool bob = false;
    bool tiles = false;
    bool glow = false;
};

struct Snapshot {
    Vec3 playerPos;
    Vec3 playerVel;
    float playerYaw = 0.0f;
    float camYaw = 0.0f;
    float camPitch = 0.32f;
    bool grounded = false;
    uint32_t tick = 0;
    float timeSec = 0.0f;
    int entityCount = 0;
    RenderEntity entities[MAX_ENTITIES];
};

struct SharedState {
    Mutex mutex;
    InputState input;
    Snapshot snapshot;
    bool hasSnapshot = false;
};

// Fixed-step game simulation. Runs on its own thread so rendering and input
// never wait for physics or Lua scripting.
class Simulation {
public:
    Simulation(SharedState* shared, const MapDef& map, const std::string& luaSource);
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
        bool visible = true;
        bool solid = true;
        bool spin = false;
        bool bob = false;
        bool inZone = false;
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

    SharedState* shared_ = nullptr;
    MapDef map_;
    std::vector<RtEntity> entities_;
    std::string luaSource_;
    LuaScript lua_;

    // Player state. pos is the center of the player's collision box.
    Vec3 playerPos_;
    Vec3 playerVel_;
    float playerYaw_ = 0.0f;
    float camYaw_ = 0.0f;
    float camPitch_ = 0.32f;
    bool grounded_ = false;

    uint32_t tick_ = 0;
    float timeSec_ = 0.0f;

    Thread thread_{};
    bool threadStarted_ = false;
    std::atomic<bool> stop_{false};
};
