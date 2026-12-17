#include "simulation.hpp"

#include <cmath>
#include <cstring>

#include "logger.hpp"

namespace {

constexpr float kFixedDt = 1.0f / 120.0f;
constexpr float kPlayerHalfX = 0.38f;
constexpr float kPlayerHalfY = 0.90f;
constexpr float kPlayerHalfZ = 0.38f;
constexpr float kGravity = 19.6f;
constexpr float kJumpSpeed = 8.4f;
constexpr float kWalkSpeed = 5.6f;
constexpr float kSprintSpeed = 8.2f;
constexpr float kLookYawSpeed = 2.9f;
constexpr float kLookPitchSpeed = 1.7f;
constexpr float kMinPitch = 0.06f;
constexpr float kMaxPitch = 0.95f;
constexpr float kInteractRange = 3.0f;
constexpr float kEps = 0.001f;

float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

} // namespace

Simulation::Simulation(SharedState* shared, const MapDef& map, const std::string& luaSource)
    : shared_(shared), map_(map), luaSource_(luaSource), lua_(this) {
    entities_.reserve(map_.entities.size());
    for (const Entity& def : map_.entities) {
        RtEntity e;
        e.def = def;
        e.pos = def.pos;
        e.color = def.color;
        e.visible = def.visible;
        e.solid = def.solid;
        e.spin = def.spin;
        e.bob = def.bob;
        e.inZone = false;
        entities_.push_back(e);
    }

    playerPos_ = {map_.spawnFeet.x, map_.spawnFeet.y + kPlayerHalfY, map_.spawnFeet.z};
    playerVel_ = {0.0f, 0.0f, 0.0f};
    playerYaw_ = map_.spawnYaw;
    camYaw_ = map_.spawnYaw;
    camPitch_ = 0.32f;
    grounded_ = false;
}

Simulation::~Simulation() {
    stop();
}

bool Simulation::start() {
    if (threadStarted_) {
        return true;
    }
    if (!lua_.load(luaSource_, "main.lua")) {
        LOG_WARN("lua script did not load; game runs without script logic");
    }

    stop_ = false;
    Result rc = threadCreate(&thread_, &Simulation::threadProc, this, nullptr, 512 * 1024, 0x2C, -2);
    if (R_FAILED(rc)) {
        LOG_ERROR("could not create simulation thread: 0x%x", rc);
        return false;
    }
    rc = threadStart(&thread_);
    if (R_FAILED(rc)) {
        LOG_ERROR("could not start simulation thread: 0x%x", rc);
        threadClose(&thread_);
        return false;
    }
    threadStarted_ = true;
    LOG_INFO("simulation thread started (%d entities, fixed step %.2f ms)",
             static_cast<int>(entities_.size()), kFixedDt * 1000.0f);
    return true;
}

void Simulation::stop() {
    if (threadStarted_) {
        stop_ = true;
        threadWaitForExit(&thread_);
        threadClose(&thread_);
        threadStarted_ = false;
        LOG_INFO("simulation thread stopped");
    }
    lua_.shutdown();
}

void Simulation::threadProc(void* arg) {
    static_cast<Simulation*>(arg)->run();
}

void Simulation::run() {
    LOG_INFO("sim thread: entering main loop");
    lua_.callStart();
    publish();

    InputState pending;
    float accum = 0.0f;
    u64 lastTick = armGetSystemTick();

    while (!stop_.load()) {
        u64 now = armGetSystemTick();
        float realDt = static_cast<float>(armTicksToNs(now - lastTick)) / 1000000000.0f;
        lastTick = now;
        accum += clampf(realDt, 0.0f, 0.05f);

        // Pull new input from the render thread. One-shot buttons are kept
        // until at least one fixed step can consume them.
        mutexLock(&shared_->mutex);
        pending.moveX = shared_->input.moveX;
        pending.moveY = shared_->input.moveY;
        pending.lookX = shared_->input.lookX;
        pending.lookY = shared_->input.lookY;
        pending.sprint = shared_->input.sprint;
        pending.jump = pending.jump || shared_->input.jump;
        pending.interact = pending.interact || shared_->input.interact;
        pending.reset = pending.reset || shared_->input.reset;
        shared_->input.jump = false;
        shared_->input.interact = false;
        shared_->input.reset = false;
        mutexUnlock(&shared_->mutex);

        int steps = 0;
        while (accum >= kFixedDt && steps < 8 && !stop_.load()) {
            step(pending, kFixedDt);
            pending.jump = false;
            pending.interact = false;
            pending.reset = false;
            accum -= kFixedDt;
            ++steps;
        }
        if (steps > 0) {
            publish();
        }
        if (accum > kFixedDt * 8.0f) {
            accum = 0.0f;
        }

        svcSleepThread(1500000LL); // 1.5 ms
    }
    LOG_INFO("sim thread: leaving main loop");
}

bool Simulation::overlapsSolid(Vec3 pos, const RtEntity& e) const {
    return fabsf(pos.x - e.pos.x) < kPlayerHalfX + e.def.half.x &&
           fabsf(pos.y - e.pos.y) < kPlayerHalfY + e.def.half.y &&
           fabsf(pos.z - e.pos.z) < kPlayerHalfZ + e.def.half.z;
}

void Simulation::respawn(bool logIt) {
    playerPos_ = {map_.spawnFeet.x, map_.spawnFeet.y + kPlayerHalfY, map_.spawnFeet.z};
    playerVel_ = {0.0f, 0.0f, 0.0f};
    playerYaw_ = map_.spawnYaw;
    camYaw_ = map_.spawnYaw;
    camPitch_ = 0.32f;
    grounded_ = false;
    if (logIt) {
        LOG_INFO("player respawned at %.2f %.2f %.2f", map_.spawnFeet.x, map_.spawnFeet.y, map_.spawnFeet.z);
    }
}

void Simulation::step(const InputState& in, float dt) {
    ++tick_;
    timeSec_ += dt;

    // Camera look.
    camYaw_ -= in.lookX * kLookYawSpeed * dt;
    camPitch_ -= in.lookY * kLookPitchSpeed * dt;
    camPitch_ = clampf(camPitch_, kMinPitch, kMaxPitch);

    if (in.reset) {
        respawn(true);
    }

    // Movement relative to the camera.
    Vec3 forward{-sinf(camYaw_), 0.0f, -cosf(camYaw_)};
    Vec3 right{cosf(camYaw_), 0.0f, -sinf(camYaw_)};

    float moveLen = sqrtf(in.moveX * in.moveX + in.moveY * in.moveY);
    Vec3 wish{0.0f, 0.0f, 0.0f};
    if (moveLen > 1.0f) {
        moveLen = 1.0f;
    }
    if (moveLen > 0.08f) {
        Vec3 dir = (forward * in.moveY + right * in.moveX) * (1.0f / sqrtf(in.moveX * in.moveX + in.moveY * in.moveY));
        float speed = in.sprint ? kSprintSpeed : kWalkSpeed;
        wish = dir * (speed * moveLen);
    }

    float accel = grounded_ ? 14.0f : 4.5f;
    float blend = fminf(1.0f, accel * dt);
    playerVel_.x += (wish.x - playerVel_.x) * blend;
    playerVel_.z += (wish.z - playerVel_.z) * blend;

    if (in.jump && grounded_) {
        playerVel_.y = kJumpSpeed;
        grounded_ = false;
    }

    // Face the direction of travel.
    float horizSpeed = sqrtf(playerVel_.x * playerVel_.x + playerVel_.z * playerVel_.z);
    if (horizSpeed > 0.35f) {
        float targetYaw = atan2f(-playerVel_.x, -playerVel_.z);
        float delta = wrapAngle(targetYaw - playerYaw_);
        playerYaw_ += delta * fminf(1.0f, 12.0f * dt);
    }

    // Horizontal move and collision, one axis at a time.
    playerPos_.x += playerVel_.x * dt;
    for (const RtEntity& e : entities_) {
        if (!e.solid || !e.visible || e.def.trigger) continue;
        if (overlapsSolid(playerPos_, e)) {
            if (playerVel_.x > 0.0f) {
                playerPos_.x = e.pos.x - e.def.half.x - kPlayerHalfX - kEps;
            } else if (playerVel_.x < 0.0f) {
                playerPos_.x = e.pos.x + e.def.half.x + kPlayerHalfX + kEps;
            }
            playerVel_.x = 0.0f;
        }
    }

    playerPos_.z += playerVel_.z * dt;
    for (const RtEntity& e : entities_) {
        if (!e.solid || !e.visible || e.def.trigger) continue;
        if (overlapsSolid(playerPos_, e)) {
            if (playerVel_.z > 0.0f) {
                playerPos_.z = e.pos.z - e.def.half.z - kPlayerHalfZ - kEps;
            } else if (playerVel_.z < 0.0f) {
                playerPos_.z = e.pos.z + e.def.half.z + kPlayerHalfZ + kEps;
            }
            playerVel_.z = 0.0f;
        }
    }

    // Vertical move, gravity and landing.
    playerVel_.y -= kGravity * dt;
    playerVel_.y = clampf(playerVel_.y, -35.0f, 35.0f);
    playerPos_.y += playerVel_.y * dt;
    grounded_ = false;
    for (const RtEntity& e : entities_) {
        if (!e.solid || !e.visible || e.def.trigger) continue;
        if (overlapsSolid(playerPos_, e)) {
            if (playerVel_.y <= 0.0f) {
                playerPos_.y = e.pos.y + e.def.half.y + kPlayerHalfY;
                playerVel_.y = 0.0f;
                grounded_ = true;
            } else {
                playerPos_.y = e.pos.y - e.def.half.y - kPlayerHalfY - kEps;
                playerVel_.y = 0.0f;
            }
        }
    }

    if (playerPos_.y < -20.0f) {
        respawn(true);
    }

    updateTriggers();

    if (in.interact) {
        doInteract();
    }

    lua_.callUpdate(dt);
}

void Simulation::updateTriggers() {
    for (RtEntity& e : entities_) {
        if (!e.def.trigger) continue;
        bool inside = fabsf(playerPos_.x - e.pos.x) < kPlayerHalfX + e.def.half.x &&
                      fabsf(playerPos_.y - e.pos.y) < kPlayerHalfY + e.def.half.y &&
                      fabsf(playerPos_.z - e.pos.z) < kPlayerHalfZ + e.def.half.z;
        if (inside != e.inZone) {
            e.inZone = inside;
            LOG_INFO("zone %s: %s", e.def.name.c_str(), inside ? "enter" : "leave");
            lua_.callZone(e.def.name.c_str(), inside);
        }
    }
}

void Simulation::doInteract() {
    RtEntity* best = nullptr;
    float bestDist = kInteractRange;
    for (RtEntity& e : entities_) {
        if (e.def.trigger || !e.def.usable || !e.visible) continue;
        float d = length(e.pos - playerPos_);
        if (d <= bestDist) {
            bestDist = d;
            best = &e;
        }
    }
    if (best) {
        LOG_INFO("interact: %s", best->def.name.c_str());
        lua_.callInteract(best->def.name.c_str());
    }
}

void Simulation::publish() {
    Snapshot snap;
    snap.playerPos = playerPos_;
    snap.playerVel = playerVel_;
    snap.playerYaw = playerYaw_;
    snap.camYaw = camYaw_;
    snap.camPitch = camPitch_;
    snap.grounded = grounded_;
    snap.tick = tick_;
    snap.timeSec = timeSec_;
    snap.entityCount = static_cast<int>(entities_.size());
    for (size_t i = 0; i < entities_.size() && i < MAX_ENTITIES; ++i) {
        const RtEntity& e = entities_[i];
        RenderEntity& r = snap.entities[i];
        r.pos = e.pos;
        r.half = e.def.half;
        r.color = e.color;
        r.visible = e.visible && !e.def.trigger;
        r.spin = e.spin;
        r.bob = e.bob;
        r.tiles = e.def.tiles;
        r.glow = e.def.glow;
    }

    mutexLock(&shared_->mutex);
    shared_->snapshot = snap;
    shared_->hasSnapshot = true;
    mutexUnlock(&shared_->mutex);
}

// ---- Lua-facing helpers -------------------------------------------------

void Simulation::luaLog(const std::string& msg) {
    LOG_INFO("lua: %s", msg.c_str());
}

bool Simulation::luaPlayerGetPos(Vec3* feet) {
    if (!feet) return false;
    *feet = {playerPos_.x, playerPos_.y - kPlayerHalfY, playerPos_.z};
    return true;
}

void Simulation::luaPlayerSetPos(Vec3 feet, bool keepVelocity) {
    playerPos_ = {feet.x, feet.y + kPlayerHalfY, feet.z};
    if (!keepVelocity) {
        playerVel_ = {0.0f, 0.0f, 0.0f};
        grounded_ = false;
    }
}

bool Simulation::luaPlayerGetVel(Vec3* vel) {
    if (!vel) return false;
    *vel = playerVel_;
    return true;
}

void Simulation::luaPlayerSetVel(Vec3 vel) {
    playerVel_ = vel;
    if (vel.y > 0.0f) grounded_ = false;
}

bool Simulation::luaPlayerOnGround() {
    return grounded_;
}

Simulation::RtEntity* Simulation::findEntity(const char* name) {
    if (!name) return nullptr;
    for (RtEntity& e : entities_) {
        if (e.def.name == name) return &e;
    }
    return nullptr;
}

const Simulation::RtEntity* Simulation::findEntity(const char* name) const {
    if (!name) return nullptr;
    for (const RtEntity& e : entities_) {
        if (e.def.name == name) return &e;
    }
    return nullptr;
}

bool Simulation::luaEntityExists(const char* name) const {
    return findEntity(name) != nullptr;
}

bool Simulation::luaEntityGetPos(const char* name, Vec3* center) const {
    const RtEntity* e = findEntity(name);
    if (!e || !center) return false;
    *center = e->pos;
    return true;
}

bool Simulation::luaEntitySetPos(const char* name, Vec3 center) {
    RtEntity* e = findEntity(name);
    if (!e) return false;
    e->pos = center;
    return true;
}

bool Simulation::luaEntitySetColor(const char* name, Vec3 color) {
    RtEntity* e = findEntity(name);
    if (!e) return false;
    e->color = {clampf(color.x, 0.0f, 1.0f), clampf(color.y, 0.0f, 1.0f), clampf(color.z, 0.0f, 1.0f)};
    return true;
}

bool Simulation::luaEntitySetVisible(const char* name, bool visible) {
    RtEntity* e = findEntity(name);
    if (!e) return false;
    e->visible = visible;
    return true;
}

bool Simulation::luaEntityIsVisible(const char* name) const {
    const RtEntity* e = findEntity(name);
    if (!e) return false;
    return e->visible;
}

bool Simulation::luaEntitySetSolid(const char* name, bool solid) {
    RtEntity* e = findEntity(name);
    if (!e) return false;
    e->solid = solid;
    return true;
}

bool Simulation::luaEntitySetSpin(const char* name, bool spin) {
    RtEntity* e = findEntity(name);
    if (!e) return false;
    e->spin = spin;
    return true;
}

bool Simulation::luaEntityDistance(const char* name, float* outDist) const {
    const RtEntity* e = findEntity(name);
    if (!e || !outDist) return false;
    *outDist = length(e->pos - playerPos_);
    return true;
}

float Simulation::luaGetTime() const {
    return timeSec_;
}
