#pragma once

#include <cstddef>
#include <string>

struct lua_State;

class Simulation;

// Runs a game's main.lua in a small sandbox.
// Only base, table, string, math, utf8 and coroutine Lua libraries are open.
// There is no file, OS, package or debug access.
class LuaScript {
public:
    explicit LuaScript(Simulation* sim);
    ~LuaScript();

    bool init();
    bool load(const std::string& source, const char* chunkName);
    void callStart();
    void callUpdate(float dt);
    void callInteract(const char* entityName);
    void callZone(const char* zoneName, bool entered);
    void shutdown();

    bool ready() const { return L_ != nullptr; }

private:
    struct AllocState {
        size_t used = 0;
        size_t limit = 24 * 1024 * 1024;
    };

    static void* allocator(void* ud, void* ptr, size_t osize, size_t nsize);

    lua_State* L_ = nullptr;
    Simulation* sim_ = nullptr;
    AllocState alloc_;
};
