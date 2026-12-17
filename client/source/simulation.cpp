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
constexpr float kMinPitch = -1.45f;
constexpr float kMaxPitch = 1.45f;
constexpr float kInteractRange = 3.0f;
constexpr float kHoldRange = 3.6f;
constexpr float kEyeOffset = 0.72f;
constexpr float kEps = 0.001f;
constexpr float kStepHeight = 0.26f; // small step-up height (map stairs use 0.25)

float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

Vec3 rotateY(Vec3 v, float angle) {
    float c = cosf(angle);
    float s = sinf(angle);
    return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}

Vec3 rotatedHalf(Vec3 h, float yaw) {
    float c = fabsf(cosf(yaw));
    float s = fabsf(sinf(yaw));
    return {h.x * c + h.z * s, h.y, h.x * s + h.z * c};
}

bool boxesOverlap(Vec3 posA, Vec3 halfA, Vec3 posB, Vec3 halfB) {
    return fabsf(posA.x - posB.x) < halfA.x + halfB.x &&
           fabsf(posA.y - posB.y) < halfA.y + halfB.y &&
           fabsf(posA.z - posB.z) < halfA.z + halfB.z;
}

float axisValue(Vec3 v, int axis) {
    if (axis == 0) return v.x;
    if (axis == 1) return v.y;
    return v.z;
}

} // namespace

Simulation::Simulation(SharedState* shared, const MapDef& map, const std::string& luaSource,
                       bool sandbox, const std::vector<AddonDef>& addons, const SkinDef* skin)
    : shared_(shared), map_(map), luaSource_(luaSource), lua_(this), sandbox_(sandbox),
      hasScript_(!luaSource.empty()) {
    if (sandbox_) {
        addons_ = addons;
    }
    if (skin) {
        skinBoxes_ = skin->boxes;
    }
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
        e.movable = def.movable;
        e.held = false;
        e.vel = {0.0f, 0.0f, 0.0f};
        e.inZone = false;
        entities_.push_back(e);
    }

    playerPos_ = {map_.spawnFeet.x, map_.spawnFeet.y + kPlayerHalfY, map_.spawnFeet.z};
    playerVel_ = {0.0f, 0.0f, 0.0f};
    playerYaw_ = map_.spawnYaw;
    camYaw_ = map_.spawnYaw;
    camPitch_ = 0.0f;
    grounded_ = false;
}

Simulation::~Simulation() {
    stop();
}

bool Simulation::start() {
    if (threadStarted_) {
        return true;
    }
    if (hasScript_) {
        if (!lua_.load(luaSource_, "main.lua")) {
            LOG_WARN("lua script did not load; game runs without script logic");
        }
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
    LOG_INFO("simulation thread started (%d entities, fixed step %.2f ms, %s, %d add-on%s, %d skin box(es))",
             static_cast<int>(entities_.size()), kFixedDt * 1000.0f,
             sandbox_ ? "sandbox map, add-ons on" : "activity, add-ons off",
             static_cast<int>(addons_.size()), addons_.size() == 1 ? "" : "s",
             static_cast<int>(skinBoxes_.size()));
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

bool Simulation::processRequests() {
    int spawnReq = -1;
    bool clearReq = false;
    mutexLock(&shared_->mutex);
    spawnReq = shared_->spawnRequest;
    shared_->spawnRequest = -1;
    clearReq = shared_->clearRequest;
    shared_->clearRequest = false;
    mutexUnlock(&shared_->mutex);

    bool changed = false;
    if (clearReq) {
        if (!sandbox_) {
            LOG_WARN("sim: add-on clear rejected: add-ons are off in activities");
        } else {
            LOG_INFO("sim: cleared %d spawned add-on(s)", static_cast<int>(spawned_.size()));
            if (heldIsAddon_) clearHeldState();
            spawned_.clear();
        }
        changed = true;
    }
    if (spawnReq >= 0) {
        if (!sandbox_) {
            LOG_WARN("sim: add-on spawn rejected: add-ons are off in activities");
        } else {
            spawnAddon(spawnReq);
            changed = true;
        }
    }
    return changed;
}

void Simulation::spawnAddon(int addonIndex) {
    // Hard rule: activities never allow add-ons.
    if (!sandbox_) {
        LOG_WARN("sim: add-on spawn rejected: add-ons are off in activities");
        return;
    }
    if (addonIndex < 0 || addonIndex >= static_cast<int>(addons_.size())) {
        LOG_WARN("sim: bad add-on spawn index %d", addonIndex);
        return;
    }
    if (static_cast<int>(spawned_.size()) >= MAX_SPAWNED_ADDONS) {
        LOG_WARN("sim: spawn limit reached (%d)", MAX_SPAWNED_ADDONS);
        return;
    }

    const AddonDef& def = addons_[static_cast<size_t>(addonIndex)];
    SpawnedAddon s;
    s.addonIndex = addonIndex;
    s.yaw = camYaw_;
    s.half = rotatedHalf(def.half, s.yaw);
    s.solid = def.solid;
    s.vel = {0.0f, 0.0f, 0.0f};

    Vec3 fwd{-sinf(camYaw_), 0.0f, -cosf(camYaw_)};
    Vec3 target = playerPos_ + fwd * 2.6f;
    if (s.solid) {
        float targetFeet = playerPos_.y - kPlayerHalfY + 0.15f;
        s.pos = {target.x, targetFeet + s.half.y, target.z};
    } else {
        // Ghost add-ons float in place instead of falling.
        s.pos = {target.x, playerPos_.y, target.z};
    }
    spawned_.push_back(s);
    LOG_INFO("sim: spawned add-on '%s' at %.2f %.2f %.2f", def.title.c_str(), s.pos.x, s.pos.y, s.pos.z);
}

void Simulation::clearHeldState() {
    holding_ = false;
    heldIsAddon_ = false;
    heldEntity_ = -1;
    heldAddon_ = -1;
}

void Simulation::releaseHeld(bool logIt) {
    if (!holding_) return;
    if (heldIsAddon_) {
        if (heldAddon_ >= 0 && heldAddon_ < static_cast<int>(spawned_.size())) {
            SpawnedAddon& s = spawned_[static_cast<size_t>(heldAddon_)];
            s.held = false;
            // Give the dropped add-on a throw velocity so it can be tossed.
            s.vel = { -sinf(camYaw_) * 6.0f, playerVel_.y + 2.0f, -cosf(camYaw_) * 6.0f };
            if (logIt) {
                const char* title = "add-on";
                if (s.addonIndex >= 0 && s.addonIndex < static_cast<int>(addons_.size())) {
                    title = addons_[static_cast<size_t>(s.addonIndex)].title.c_str();
                }
                LOG_INFO("sim: dropped add-on '%s' at %.2f %.2f %.2f", title, s.pos.x, s.pos.y, s.pos.z);
            }
        }
    } else if (heldEntity_ >= 0 && heldEntity_ < static_cast<int>(entities_.size())) {
        RtEntity& e = entities_[static_cast<size_t>(heldEntity_)];
        e.held = false;
        e.vel = {0.0f, 0.0f, 0.0f};
        if (logIt) {
            LOG_INFO("sim: dropped map object '%s' at %.2f %.2f %.2f", e.def.name.c_str(), e.pos.x, e.pos.y,
                     e.pos.z);
        }
    }
    clearHeldState();
}

void Simulation::resolveBodyAxis(Vec3& pos, Vec3& vel, Vec3 half, Vec3 otherPos, Vec3 otherHalf,
                                 int axis, float delta) {
    const float posAxis = axisValue(pos, axis);
    const float otherAxis = axisValue(otherPos, axis);
    const float halfAxis = axisValue(half, axis);
    const float otherHalfAxis = axisValue(otherHalf, axis);

    // delta > 0 means moving toward +axis, so we stop on the negative side of the
    // other box. delta < 0 stops on the positive side. With no motion (spawn
    // overlap), push away from the other box's center.
    int outDir = 0;
    if (delta > 0.0f) outDir = -1;
    else if (delta < 0.0f) outDir = 1;
    else outDir = (posAxis >= otherAxis) ? 1 : -1;

    const float newAxis = otherAxis + static_cast<float>(outDir) * (otherHalfAxis + halfAxis + kEps);
    if (axis == 0) {
        pos.x = newAxis;
        vel.x = 0.0f;
    } else if (axis == 1) {
        pos.y = newAxis;
        vel.y = 0.0f;
    } else {
        pos.z = newAxis;
        vel.z = 0.0f;
    }
}

void Simulation::moveBodyAxis(Vec3* pos, Vec3* vel, Vec3 half, int selfAddon, int selfEntity, int axis,
                              float delta) {
    if (axis == 0) pos->x += delta;
    else if (axis == 1) pos->y += delta;
    else pos->z += delta;

    for (size_t j = 0; j < entities_.size(); ++j) {
        if (static_cast<int>(j) == selfEntity) continue;
        const RtEntity& e = entities_[j];
        if (!e.solid || !e.visible || e.def.trigger || e.held) continue;
        if (!boxesOverlap(*pos, half, e.pos, e.def.half)) continue;
        resolveBodyAxis(*pos, *vel, half, e.pos, e.def.half, axis, delta);
    }
    for (size_t j = 0; j < spawned_.size(); ++j) {
        if (static_cast<int>(j) == selfAddon) continue;
        const SpawnedAddon& s = spawned_[j];
        if (!s.solid || s.held) continue;
        if (!boxesOverlap(*pos, half, s.pos, s.half)) continue;
        resolveBodyAxis(*pos, *vel, half, s.pos, s.half, axis, delta);
    }
}

bool Simulation::depenetrateBody(Vec3* pos, Vec3* vel, Vec3 half, int selfAddon, int selfEntity) {
    bool movedAny = false;
    auto resolveOverlap = [&](Vec3 otherPos, Vec3 otherHalf) {
        if (!boxesOverlap(*pos, half, otherPos, otherHalf)) return;
        const float px = half.x + otherHalf.x - fabsf(pos->x - otherPos.x);
        const float py = half.y + otherHalf.y - fabsf(pos->y - otherPos.y);
        const float pz = half.z + otherHalf.z - fabsf(pos->z - otherPos.z);
        // Push out along the axis of least penetration. Walls and sides (x/z)
        // win ties over vertical so an add-on spawned inside a wall pops out
        // sideways instead of being pushed into the floor.
        if (py < px && py <= pz) {
            if (pos->y >= otherPos.y) pos->y = otherPos.y + otherHalf.y + half.y + kEps;
            else pos->y = otherPos.y - otherHalf.y - half.y - kEps;
            vel->y = 0.0f;
        } else if (px <= pz) {
            if (pos->x >= otherPos.x) pos->x = otherPos.x + otherHalf.x + half.x + kEps;
            else pos->x = otherPos.x - otherHalf.x - half.x - kEps;
            vel->x = 0.0f;
        } else {
            if (pos->z >= otherPos.z) pos->z = otherPos.z + otherHalf.z + half.z + kEps;
            else pos->z = otherPos.z - otherHalf.z - half.z - kEps;
            vel->z = 0.0f;
        }
        movedAny = true;
    };

    for (size_t j = 0; j < entities_.size(); ++j) {
        if (static_cast<int>(j) == selfEntity) continue;
        const RtEntity& e = entities_[j];
        if (!e.solid || !e.visible || e.def.trigger || e.held) continue;
        resolveOverlap(e.pos, e.def.half);
    }
    for (size_t j = 0; j < spawned_.size(); ++j) {
        if (static_cast<int>(j) == selfAddon) continue;
        const SpawnedAddon& s = spawned_[j];
        if (!s.solid || s.held) continue;
        resolveOverlap(s.pos, s.half);
    }
    return movedAny;
}

void Simulation::resolveDynamicOverlaps() {
    // Iterate a few times so stacks and tight clusters settle without clipping.
    for (int pass = 0; pass < 4; ++pass) {
        bool moved = false;
        for (size_t i = 0; i < spawned_.size(); ++i) {
            SpawnedAddon& s = spawned_[i];
            if (!s.solid || s.held) continue;
            if (depenetrateBody(&s.pos, &s.vel, s.half, static_cast<int>(i), -1)) moved = true;
        }
        for (size_t i = 0; i < entities_.size(); ++i) {
            RtEntity& e = entities_[i];
            if (!e.movable || e.held || !e.visible || e.def.trigger) continue;
            if (depenetrateBody(&e.pos, &e.vel, e.def.half, -1, static_cast<int>(i))) moved = true;
        }
        if (!moved) break;
    }
}

void Simulation::updateSpawnedAddons(float dt) {
    for (size_t i = 0; i < spawned_.size(); ++i) {
        SpawnedAddon& s = spawned_[i];
        if (!s.solid || s.held) continue;
        s.vel.y -= kGravity * dt;
        s.vel.y = clampf(s.vel.y, -35.0f, 35.0f);
        moveBodyAxis(&s.pos, &s.vel, s.half, static_cast<int>(i), -1, 1, s.vel.y * dt);
        if (s.vel.x != 0.0f) {
            moveBodyAxis(&s.pos, &s.vel, s.half, static_cast<int>(i), -1, 0, s.vel.x * dt);
        }
        if (s.vel.z != 0.0f) {
            moveBodyAxis(&s.pos, &s.vel, s.half, static_cast<int>(i), -1, 2, s.vel.z * dt);
        }
    }

    for (size_t i = 0; i < spawned_.size();) {
        SpawnedAddon& s = spawned_[i];
        if (s.solid && !s.held && s.pos.y < -20.0f) {
            LOG_INFO("sim: spawned add-on fell out of the map; removed");
            if (heldIsAddon_) {
                if (heldAddon_ == static_cast<int>(i)) clearHeldState();
                else if (heldAddon_ > static_cast<int>(i)) --heldAddon_;
            }
            spawned_.erase(spawned_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

void Simulation::updateMovableEntities(float dt) {
    for (size_t i = 0; i < entities_.size(); ++i) {
        RtEntity& e = entities_[i];
        if (!e.movable || e.held || !e.visible || e.def.trigger) continue;
        e.vel.y -= kGravity * dt;
        e.vel.y = clampf(e.vel.y, -35.0f, 35.0f);
        moveBodyAxis(&e.pos, &e.vel, e.def.half, -1, static_cast<int>(i), 1, e.vel.y * dt);
        if (e.vel.x != 0.0f) {
            moveBodyAxis(&e.pos, &e.vel, e.def.half, -1, static_cast<int>(i), 0, e.vel.x * dt);
        }
        if (e.vel.z != 0.0f) {
            moveBodyAxis(&e.pos, &e.vel, e.def.half, -1, static_cast<int>(i), 2, e.vel.z * dt);
        }
        if (e.pos.y < -20.0f) {
            LOG_INFO("sim: movable map object '%s' fell out of the map; reset", e.def.name.c_str());
            e.pos = e.def.pos;
            e.vel = {0.0f, 0.0f, 0.0f};
        }
    }
    resolveDynamicOverlaps();
}

bool Simulation::carryPositionFree(Vec3 pos, Vec3 half, int ignoreAddon, int ignoreEntity) const {
    // Do not clip into the player's own collision box.
    if (fabsf(pos.x - playerPos_.x) < half.x + kPlayerHalfX &&
        fabsf(pos.y - playerPos_.y) < half.y + kPlayerHalfY &&
        fabsf(pos.z - playerPos_.z) < half.z + kPlayerHalfZ) {
        return false;
    }
    for (size_t i = 0; i < entities_.size(); ++i) {
        if (static_cast<int>(i) == ignoreEntity) continue;
        const RtEntity& e = entities_[i];
        if (!e.solid || !e.visible || e.def.trigger || e.held) continue;
        if (boxesOverlap(pos, half, e.pos, e.def.half)) return false;
    }
    for (size_t i = 0; i < spawned_.size(); ++i) {
        if (static_cast<int>(i) == ignoreAddon) continue;
        const SpawnedAddon& s = spawned_[i];
        if (!s.solid || s.held) continue;
        if (boxesOverlap(pos, half, s.pos, s.half)) return false;
    }
    return true;
}

Vec3 Simulation::carryTarget(Vec3 half, int ignoreAddon, int ignoreEntity, Vec3 fallback) const {
    Vec3 eye = playerPos_ + Vec3{0.0f, kEyeOffset, 0.0f};
    float cp = cosf(camPitch_);
    float sp = sinf(camPitch_);
    Vec3 dir{-sinf(camYaw_) * cp, -sp, -cosf(camYaw_) * cp};
    float maxHalf = fmaxf(half.x, fmaxf(half.y, half.z));
    float baseDist = clampf(1.25f + maxHalf * 0.8f, 1.3f, 2.6f);
    for (float d = baseDist; d >= 0.65f; d -= 0.15f) {
        Vec3 candidate = eye + dir * d;
        if (carryPositionFree(candidate, half, ignoreAddon, ignoreEntity)) return candidate;
    }
    Vec3 horiz{-sinf(camYaw_), 0.0f, -cosf(camYaw_)};
    for (float d = baseDist; d >= 0.55f; d -= 0.15f) {
        Vec3 candidate = eye + horiz * d;
        if (carryPositionFree(candidate, half, ignoreAddon, ignoreEntity)) return candidate;
    }
    // Keep the last free position rather than letting the held object clip.
    return fallback;
}

void Simulation::updateHeld() {
    if (!holding_) return;
    if (heldIsAddon_) {
        if (heldAddon_ < 0 || heldAddon_ >= static_cast<int>(spawned_.size())) {
            clearHeldState();
            return;
        }
        SpawnedAddon& s = spawned_[static_cast<size_t>(heldAddon_)];
        if (!s.held) {
            clearHeldState();
            return;
        }
        s.pos = carryTarget(s.half, heldAddon_, -1, s.pos);
        s.vel = {0.0f, 0.0f, 0.0f};
    } else {
        if (heldEntity_ < 0 || heldEntity_ >= static_cast<int>(entities_.size())) {
            clearHeldState();
            return;
        }
        RtEntity& e = entities_[static_cast<size_t>(heldEntity_)];
        if (!e.held) {
            clearHeldState();
            return;
        }
        e.pos = carryTarget(e.def.half, -1, heldEntity_, e.pos);
        e.vel = {0.0f, 0.0f, 0.0f};
    }
}

void Simulation::doGrabOrDrop() {
    if (!sandbox_) return;
    if (holding_) {
        releaseHeld(true);
        return;
    }

    Vec3 eye = playerPos_ + Vec3{0.0f, kEyeOffset, 0.0f};
    float cp = cosf(camPitch_);
    float sp = sinf(camPitch_);
    Vec3 lookDir{-sinf(camYaw_) * cp, -sp, -cosf(camYaw_) * cp};

    float bestScore = 1e9f;
    bool bestIsAddon = false;
    int bestIndex = -1;

    auto consider = [&](Vec3 pos, Vec3 half, bool isAddon, int index) {
        Vec3 delta = pos - eye;
        float dist = length(delta);
        float maxHalf = fmaxf(half.x, fmaxf(half.y, half.z));
        if (dist > kHoldRange + maxHalf) return;
        float align = 1.0f;
        if (dist > 1e-4f) align = dot(delta * (1.0f / dist), lookDir);
        if (align < 0.35f && dist > 1.4f) return;
        float score = dist * (1.6f - align);
        if (score < bestScore) {
            bestScore = score;
            bestIsAddon = isAddon;
            bestIndex = index;
        }
    };

    for (size_t i = 0; i < entities_.size(); ++i) {
        const RtEntity& e = entities_[i];
        if (!e.movable || !e.visible || e.def.trigger) continue;
        consider(e.pos, e.def.half, false, static_cast<int>(i));
    }
    for (size_t i = 0; i < spawned_.size(); ++i) {
        const SpawnedAddon& s = spawned_[i];
        consider(s.pos, s.half, true, static_cast<int>(i));
    }

    if (bestIndex < 0) return;
    holding_ = true;
    heldIsAddon_ = bestIsAddon;
    if (bestIsAddon) {
        heldAddon_ = bestIndex;
        heldEntity_ = -1;
        SpawnedAddon& s = spawned_[static_cast<size_t>(bestIndex)];
        s.held = true;
        s.vel = {0.0f, 0.0f, 0.0f};
        const char* title = "add-on";
        if (s.addonIndex >= 0 && s.addonIndex < static_cast<int>(addons_.size())) {
            title = addons_[static_cast<size_t>(s.addonIndex)].title.c_str();
        }
        LOG_INFO("sim: picked up add-on '%s'", title);
    } else {
        heldEntity_ = bestIndex;
        heldAddon_ = -1;
        RtEntity& e = entities_[static_cast<size_t>(bestIndex)];
        e.held = true;
        e.vel = {0.0f, 0.0f, 0.0f};
        LOG_INFO("sim: picked up map object '%s'", e.def.name.c_str());
    }
    updateHeld();
}

void Simulation::run() {
    LOG_INFO("sim thread: entering main loop");
    if (hasScript_) {
        lua_.callStart();
    }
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
        pending.toggleCamera = pending.toggleCamera || shared_->input.toggleCamera;
        shared_->input.jump = false;
        shared_->input.interact = false;
        shared_->input.reset = false;
        shared_->input.toggleCamera = false;
        mutexUnlock(&shared_->mutex);

        bool changed = processRequests();

        int steps = 0;
        while (accum >= kFixedDt && steps < 8 && !stop_.load()) {
            step(pending, kFixedDt);
            pending.jump = false;
            pending.interact = false;
            pending.reset = false;
            pending.toggleCamera = false;
            accum -= kFixedDt;
            ++steps;
        }
        if (steps > 0 || changed) {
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
    if (e.held) return false;
    return fabsf(pos.x - e.pos.x) < kPlayerHalfX + e.def.half.x &&
           fabsf(pos.y - e.pos.y) < kPlayerHalfY + e.def.half.y &&
           fabsf(pos.z - e.pos.z) < kPlayerHalfZ + e.def.half.z;
}

bool Simulation::overlapsAddon(Vec3 pos, const SpawnedAddon& s) const {
    if (!s.solid || s.held) return false;
    return fabsf(pos.x - s.pos.x) < kPlayerHalfX + s.half.x &&
           fabsf(pos.y - s.pos.y) < kPlayerHalfY + s.half.y &&
           fabsf(pos.z - s.pos.z) < kPlayerHalfZ + s.half.z;
}

bool Simulation::positionFree(Vec3 pos) const {
    for (const RtEntity& e : entities_) {
        if (!e.solid || !e.visible || e.def.trigger) continue;
        if (overlapsSolid(pos, e)) return false;
    }
    for (const SpawnedAddon& s : spawned_) {
        if (overlapsAddon(pos, s)) return false;
    }
    return true;
}

void Simulation::respawn(bool logIt) {
    releaseHeld(false);
    playerPos_ = {map_.spawnFeet.x, map_.spawnFeet.y + kPlayerHalfY, map_.spawnFeet.z};
    playerVel_ = {0.0f, 0.0f, 0.0f};
    playerYaw_ = map_.spawnYaw;
    camYaw_ = map_.spawnYaw;
    camPitch_ = 0.0f;
    grounded_ = false;
    if (logIt) {
        LOG_INFO("player respawned at %.2f %.2f %.2f", map_.spawnFeet.x, map_.spawnFeet.y, map_.spawnFeet.z);
    }
}

void Simulation::step(const InputState& in, float dt) {
    ++tick_;
    timeSec_ += dt;

    // Camera look. Pitch is positive looking down; -1.45..+1.45 radians.
    camYaw_ -= in.lookX * kLookYawSpeed * dt;
    camPitch_ -= in.lookY * kLookPitchSpeed * dt;
    camPitch_ = clampf(camPitch_, kMinPitch, kMaxPitch);

    if (in.toggleCamera) {
        thirdPerson_ = !thirdPerson_;
        LOG_INFO("camera: %s person", thirdPerson_ ? "third" : "first");
    }

    if (in.reset) {
        respawn(true);
    }

    // Spawned add-ons and movable map objects fall and land on boxes.
    if (sandbox_) {
        updateSpawnedAddons(dt);
        updateMovableEntities(dt);
    }

    // Movement relative to the camera (horizontal only).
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

    // Face the direction of travel (kept for Lua state).
    float horizSpeed = sqrtf(playerVel_.x * playerVel_.x + playerVel_.z * playerVel_.z);
    if (horizSpeed > 0.35f) {
        float targetYaw = atan2f(-playerVel_.x, -playerVel_.z);
        float delta = wrapAngle(targetYaw - playerYaw_);
        playerYaw_ += delta * fminf(1.0f, 12.0f * dt);
    }

    // Horizontal move and collision, one axis at a time. Small steps can be
    // climbed automatically while grounded; taller boxes block movement.
    playerPos_.x += playerVel_.x * dt;
    for (const RtEntity& e : entities_) {
        if (!e.solid || !e.visible || e.def.trigger) continue;
        if (overlapsSolid(playerPos_, e)) {
            if (grounded_ && positionFree({playerPos_.x, playerPos_.y + kStepHeight, playerPos_.z})) {
                playerPos_.y += kStepHeight;
                continue;
            }
            if (playerVel_.x > 0.0f) {
                playerPos_.x = e.pos.x - e.def.half.x - kPlayerHalfX - kEps;
            } else if (playerVel_.x < 0.0f) {
                playerPos_.x = e.pos.x + e.def.half.x + kPlayerHalfX + kEps;
            }
            playerVel_.x = 0.0f;
        }
    }
    for (SpawnedAddon& s : spawned_) {
        if (!overlapsAddon(playerPos_, s)) continue;
        if (grounded_ && positionFree({playerPos_.x, playerPos_.y + kStepHeight, playerPos_.z})) {
            playerPos_.y += kStepHeight;
            continue;
        }
        // Push the add-on in the player's travel direction.
        s.vel.x = clampf(s.vel.x + playerVel_.x * 0.6f, -12.0f, 12.0f);
        if (playerVel_.x > 0.0f) {
            playerPos_.x = s.pos.x - s.half.x - kPlayerHalfX - kEps;
        } else if (playerVel_.x < 0.0f) {
            playerPos_.x = s.pos.x + s.half.x + kPlayerHalfX + kEps;
        }
        playerVel_.x = 0.0f;
    }

    playerPos_.z += playerVel_.z * dt;
    for (const RtEntity& e : entities_) {
        if (!e.solid || !e.visible || e.def.trigger) continue;
        if (overlapsSolid(playerPos_, e)) {
            if (grounded_ && positionFree({playerPos_.x, playerPos_.y + kStepHeight, playerPos_.z})) {
                playerPos_.y += kStepHeight;
                continue;
            }
            if (playerVel_.z > 0.0f) {
                playerPos_.z = e.pos.z - e.def.half.z - kPlayerHalfZ - kEps;
            } else if (playerVel_.z < 0.0f) {
                playerPos_.z = e.pos.z + e.def.half.z + kPlayerHalfZ + kEps;
            }
            playerVel_.z = 0.0f;
        }
    }
    for (SpawnedAddon& s : spawned_) {
        if (!overlapsAddon(playerPos_, s)) continue;
        if (grounded_ && positionFree({playerPos_.x, playerPos_.y + kStepHeight, playerPos_.z})) {
            playerPos_.y += kStepHeight;
            continue;
        }
        // Push the add-on in the player's travel direction.
        s.vel.z = clampf(s.vel.z + playerVel_.z * 0.6f, -12.0f, 12.0f);
        if (playerVel_.z > 0.0f) {
            playerPos_.z = s.pos.z - s.half.z - kPlayerHalfZ - kEps;
        } else if (playerVel_.z < 0.0f) {
            playerPos_.z = s.pos.z + s.half.z + kPlayerHalfZ + kEps;
        }
        playerVel_.z = 0.0f;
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
    for (const SpawnedAddon& s : spawned_) {
        if (!overlapsAddon(playerPos_, s)) continue;
        if (playerVel_.y <= 0.0f) {
            playerPos_.y = s.pos.y + s.half.y + kPlayerHalfY;
            playerVel_.y = 0.0f;
            grounded_ = true;
        } else {
            playerPos_.y = s.pos.y - s.half.y - kPlayerHalfY - kEps;
            playerVel_.y = 0.0f;
        }
    }

    if (playerPos_.y < -20.0f) {
        respawn(true);
    }

    updateTriggers();

    if (in.interact) {
        if (sandbox_) doGrabOrDrop();
        else doInteract();
    }
    if (sandbox_) updateHeld();

    if (hasScript_) {
        lua_.callUpdate(dt);
    }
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
            if (hasScript_) {
                lua_.callZone(e.def.name.c_str(), inside);
            }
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
        if (hasScript_) {
            lua_.callInteract(best->def.name.c_str());
        }
    }
}

void Simulation::publish() {
    Snapshot snap{};
    snap.playerPos = playerPos_;
    snap.playerVel = playerVel_;
    snap.playerYaw = playerYaw_;
    snap.camYaw = camYaw_;
    snap.camPitch = camPitch_;
    snap.grounded = grounded_;
    snap.holding = holding_;
    snap.thirdPerson = thirdPerson_;
    snap.tick = tick_;
    snap.timeSec = timeSec_;
    snap.entityCount = static_cast<int>(entities_.size());
    for (size_t i = 0; i < entities_.size() && i < MAX_ENTITIES; ++i) {
        const RtEntity& e = entities_[i];
        RenderEntity& r = snap.entities[i];
        r.pos = e.pos;
        r.half = e.def.half;
        r.color = e.color;
        r.yaw = 0.0f;
        r.visible = e.visible && !e.def.trigger;
        r.spin = e.spin;
        r.bob = e.bob;
        r.tiles = e.def.tiles;
        r.glow = e.def.glow;
    }

    snap.spawnedTotal = static_cast<int>(spawned_.size());
    for (const SpawnedAddon& s : spawned_) {
        if (s.addonIndex >= 0 && s.addonIndex < MAX_ADDONS) {
            ++snap.spawnedByAddon[s.addonIndex];
        }
        if (s.addonIndex < 0 || s.addonIndex >= static_cast<int>(addons_.size())) continue;
        const AddonDef& def = addons_[static_cast<size_t>(s.addonIndex)];
        for (const ModelBox& b : def.boxes) {
            if (snap.addonBoxCount >= MAX_ADDON_RENDER_BOXES) break;
            Vec3 local = b.pos - def.boundsCenter;
            Vec3 rel = rotateY(local, s.yaw);
            RenderEntity& r = snap.addonBoxes[snap.addonBoxCount++];
            r.pos = s.pos + rel;
            r.half = b.half;
            r.color = b.color;
            r.yaw = s.yaw;
            r.visible = true;
            r.spin = false;
            r.bob = false;
            r.tiles = false;
            r.glow = false;
        }
    }

    // Player skin: local origin is at the feet, +Y up, facing -Z.
    // In first person, boxes that contain the eye point are skipped so the
    // camera is never blocked. In third person, all boxes are rendered.
    Vec3 feet = playerPos_ - Vec3{0.0f, kPlayerHalfY, 0.0f};
    for (const ModelBox& b : skinBoxes_) {
        if (snap.playerBoxCount >= MAX_SKIN_RENDER_BOXES) break;
        if (!thirdPerson_) {
            const float margin = 0.02f;
            if (fabsf(b.pos.x) < b.half.x + margin &&
                fabsf(b.pos.y - kSkinEyeHeight) < b.half.y + margin &&
                fabsf(b.pos.z) < b.half.z + margin) {
                continue;
            }
        }
        Vec3 rel = rotateY(b.pos, playerYaw_);
        RenderEntity& r = snap.playerBoxes[snap.playerBoxCount++];
        r.pos = feet + rel;
        r.half = b.half;
        r.color = b.color;
        r.yaw = playerYaw_;
        r.visible = true;
        r.spin = false;
        r.bob = false;
        r.tiles = false;
        r.glow = false;
        r.textureIndex = b.textureIndex;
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
