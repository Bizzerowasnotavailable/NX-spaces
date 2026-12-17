#include "lua_script.hpp"

#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include "logger.hpp"
#include "simulation.hpp"

namespace {

constexpr int kInstructionLimit = 200000;

void instructionHook(lua_State* L, lua_Debug*) {
    luaL_error(L, "script instruction limit reached");
}

int messageHandler(lua_State* L) {
    const char* msg = lua_tostring(L, 1);
    if (!msg) {
        msg = "(non-string Lua error)";
    }
    luaL_traceback(L, L, msg, 1);
    return 1;
}

int l_print(lua_State* L) {
    int n = lua_gettop(L);
    std::string out;
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (s) {
            if (i > 1) out += ' ';
            out.append(s, len);
        }
        lua_pop(L, 1);
    }
    if (out.size() > 900) out.resize(900);
    LOG_INFO("lua print: %s", out.c_str());
    return 0;
}

int l_game_log(lua_State* L) {
    int n = lua_gettop(L);
    std::string out;
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (s) {
            if (i > 1) out += ' ';
            out.append(s, len);
        }
        lua_pop(L, 1);
    }
    if (out.size() > 900) out.resize(900);
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    if (sim) {
        sim->luaLog(out);
    }
    return 0;
}

float checkNumber(lua_State* L, int idx, const char* name) {
    lua_Number v = luaL_checknumber(L, idx);
    if (!std::isfinite(static_cast<double>(v))) {
        luaL_argerror(L, idx, (std::string(name) + " must be a finite number").c_str());
    }
    return static_cast<float>(v);
}

// ---- player.* ----------------------------------------------------------

int l_player_get_position(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    Vec3 p;
    if (!sim || !sim->luaPlayerGetPos(&p)) {
        return luaL_error(L, "player position is not available");
    }
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    lua_pushnumber(L, p.z);
    return 3;
}

int l_player_set_position(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    Vec3 p{checkNumber(L, 1, "x"), checkNumber(L, 2, "y"), checkNumber(L, 3, "z")};
    if (!sim) return 0;
    sim->luaPlayerSetPos(p, true);
    return 0;
}

int l_player_teleport(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    Vec3 p{checkNumber(L, 1, "x"), checkNumber(L, 2, "y"), checkNumber(L, 3, "z")};
    if (!sim) return 0;
    sim->luaPlayerSetPos(p, false);
    return 0;
}

int l_player_get_velocity(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    Vec3 v;
    if (!sim || !sim->luaPlayerGetVel(&v)) {
        return luaL_error(L, "player velocity is not available");
    }
    lua_pushnumber(L, v.x);
    lua_pushnumber(L, v.y);
    lua_pushnumber(L, v.z);
    return 3;
}

int l_player_set_velocity(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    Vec3 v{checkNumber(L, 1, "vx"), checkNumber(L, 2, "vy"), checkNumber(L, 3, "vz")};
    if (sim) sim->luaPlayerSetVel(v);
    return 0;
}

int l_player_on_ground(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    lua_pushboolean(L, sim && sim->luaPlayerOnGround());
    return 1;
}

// ---- world.* -----------------------------------------------------------

const char* checkName(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    return name;
}

int l_world_exists(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    lua_pushboolean(L, sim && sim->luaEntityExists(checkName(L)));
    return 1;
}

int l_world_get_position(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    Vec3 p;
    if (!sim || !sim->luaEntityGetPos(checkName(L), &p)) {
        return luaL_error(L, "unknown entity: %s", luaL_checkstring(L, 1));
    }
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    lua_pushnumber(L, p.z);
    return 3;
}

int l_world_set_position(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    const char* name = checkName(L);
    Vec3 p{checkNumber(L, 2, "x"), checkNumber(L, 3, "y"), checkNumber(L, 4, "z")};
    lua_pushboolean(L, sim && sim->luaEntitySetPos(name, p));
    return 1;
}

int l_world_set_color(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    const char* name = checkName(L);
    Vec3 c{checkNumber(L, 2, "r"), checkNumber(L, 3, "g"), checkNumber(L, 4, "b")};
    lua_pushboolean(L, sim && sim->luaEntitySetColor(name, c));
    return 1;
}

int l_world_set_visible(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    const char* name = checkName(L);
    bool visible = lua_toboolean(L, 2) != 0;
    lua_pushboolean(L, sim && sim->luaEntitySetVisible(name, visible));
    return 1;
}

int l_world_is_visible(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    lua_pushboolean(L, sim && sim->luaEntityIsVisible(checkName(L)));
    return 1;
}

int l_world_set_solid(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    const char* name = checkName(L);
    bool solid = lua_toboolean(L, 2) != 0;
    lua_pushboolean(L, sim && sim->luaEntitySetSolid(name, solid));
    return 1;
}

int l_world_set_spin(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    const char* name = checkName(L);
    bool spin = lua_toboolean(L, 2) != 0;
    lua_pushboolean(L, sim && sim->luaEntitySetSpin(name, spin));
    return 1;
}

int l_world_distance(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    float d = -1.0f;
    if (!sim || !sim->luaEntityDistance(checkName(L), &d)) {
        return luaL_error(L, "unknown entity: %s", luaL_checkstring(L, 1));
    }
    lua_pushnumber(L, d);
    return 1;
}

int l_world_get_time(lua_State* L) {
    Simulation* sim = *static_cast<Simulation**>(lua_getextraspace(L));
    lua_pushnumber(L, sim ? sim->luaGetTime() : 0.0f);
    return 1;
}

const luaL_Reg kGameFuncs[] = {
    {"log", l_game_log},
    {nullptr, nullptr},
};

const luaL_Reg kPlayerFuncs[] = {
    {"get_position", l_player_get_position},
    {"set_position", l_player_set_position},
    {"teleport", l_player_teleport},
    {"get_velocity", l_player_get_velocity},
    {"set_velocity", l_player_set_velocity},
    {"on_ground", l_player_on_ground},
    {nullptr, nullptr},
};

const luaL_Reg kWorldFuncs[] = {
    {"exists", l_world_exists},
    {"get_position", l_world_get_position},
    {"set_position", l_world_set_position},
    {"set_color", l_world_set_color},
    {"set_visible", l_world_set_visible},
    {"is_visible", l_world_is_visible},
    {"set_solid", l_world_set_solid},
    {"set_spin", l_world_set_spin},
    {"distance", l_world_distance},
    {"get_time", l_world_get_time},
    {nullptr, nullptr},
};

void registerTable(lua_State* L, const char* name, const luaL_Reg* funcs) {
    lua_newtable(L);
    luaL_setfuncs(L, funcs, 0);
    lua_setglobal(L, name);
}

} // namespace

LuaScript::LuaScript(Simulation* sim) : sim_(sim) {}

LuaScript::~LuaScript() {
    shutdown();
}

void* LuaScript::allocator(void* ud, void* ptr, size_t osize, size_t nsize) {
    AllocState* st = static_cast<AllocState*>(ud);
    if (nsize == 0) {
        if (ptr) {
            st->used = (st->used >= osize) ? st->used - osize : 0;
        }
        free(ptr);
        return nullptr;
    }
    size_t old = ptr ? osize : 0;
    if (st->used - old + nsize > st->limit) {
        return nullptr;
    }
    void* np = realloc(ptr, nsize);
    if (!np) {
        return nullptr;
    }
    st->used = st->used - old + nsize;
    return np;
}

bool LuaScript::init() {
    if (L_) return true;
    alloc_.used = 0;
    L_ = lua_newstate(allocator, &alloc_);
    if (!L_) {
        LOG_ERROR("lua: could not create state (out of memory)");
        return false;
    }

    // Store the Simulation pointer in the Lua state's extra space.
    *static_cast<Simulation**>(lua_getextraspace(L_)) = sim_;
    lua_atpanic(L_, [](lua_State* L) -> int {
        LOG_ERROR("lua panic: %s", lua_tostring(L, -1) ? lua_tostring(L, -1) : "(unknown)");
        return 0;
    });

    static const luaL_Reg libs[] = {
        {LUA_GNAME, luaopen_base},
        {LUA_TABLIBNAME, luaopen_table},
        {LUA_STRLIBNAME, luaopen_string},
        {LUA_MATHLIBNAME, luaopen_math},
        {LUA_UTF8LIBNAME, luaopen_utf8},
        {LUA_COLIBNAME, luaopen_coroutine},
        {nullptr, nullptr},
    };
    for (const luaL_Reg* lib = libs; lib->func; ++lib) {
        luaL_requiref(L_, lib->name, lib->func, 1);
        lua_pop(L_, 1);
    }

    // Close the parts of the base library that touch the host.
    static const char* blocked[] = {"dofile", "loadfile", "load", "require", "package", nullptr};
    for (int i = 0; blocked[i]; ++i) {
        lua_pushnil(L_);
        lua_setglobal(L_, blocked[i]);
    }
    lua_pushnil(L_);
    lua_setglobal(L_, "io");
    lua_pushnil(L_);
    lua_setglobal(L_, "os");
    lua_pushnil(L_);
    lua_setglobal(L_, "debug");

    lua_pushcfunction(L_, l_print);
    lua_setglobal(L_, "print");

    registerTable(L_, "game", kGameFuncs);
    registerTable(L_, "player", kPlayerFuncs);
    registerTable(L_, "world", kWorldFuncs);

    LOG_INFO("lua: sandbox ready (memory limit %u MB)", static_cast<unsigned>(alloc_.limit / (1024 * 1024)));
    return true;
}

bool LuaScript::load(const std::string& source, const char* chunkName) {
    if (!init()) {
        return false;
    }
    lua_sethook(L_, instructionHook, LUA_MASKCOUNT, kInstructionLimit);
    lua_pushcfunction(L_, messageHandler);
    int base = lua_gettop(L_);
    if (luaL_loadbufferx(L_, source.data(), source.size(), chunkName ? chunkName : "main.lua", "t") != LUA_OK) {
        LOG_ERROR("lua load error: %s", lua_tostring(L_, -1));
        lua_settop(L_, base - 1);
        return false;
    }
    if (lua_pcall(L_, 0, 0, base) != LUA_OK) {
        LOG_ERROR("lua run error: %s", lua_tostring(L_, -1));
        lua_settop(L_, base - 1);
        return false;
    }
    lua_settop(L_, base - 1);
    return true;
}

void LuaScript::callStart() {
    if (!L_) return;
    lua_sethook(L_, instructionHook, LUA_MASKCOUNT, kInstructionLimit);
    lua_pushcfunction(L_, messageHandler);
    int base = lua_gettop(L_);
    lua_getglobal(L_, "on_start");
    if (lua_isfunction(L_, -1)) {
        if (lua_pcall(L_, 0, 0, base) != LUA_OK) {
            LOG_ERROR("lua on_start error: %s", lua_tostring(L_, -1));
        }
    }
    lua_settop(L_, base - 1);
}

void LuaScript::callUpdate(float dt) {
    if (!L_) return;
    lua_sethook(L_, instructionHook, LUA_MASKCOUNT, kInstructionLimit);
    lua_pushcfunction(L_, messageHandler);
    int base = lua_gettop(L_);
    lua_getglobal(L_, "on_update");
    if (lua_isfunction(L_, -1)) {
        lua_pushnumber(L_, dt);
        if (lua_pcall(L_, 1, 0, base) != LUA_OK) {
            LOG_ERROR("lua on_update error: %s", lua_tostring(L_, -1));
        }
    }
    lua_settop(L_, base - 1);
}

void LuaScript::callInteract(const char* entityName) {
    if (!L_ || !entityName) return;
    lua_sethook(L_, instructionHook, LUA_MASKCOUNT, kInstructionLimit);
    lua_pushcfunction(L_, messageHandler);
    int base = lua_gettop(L_);
    lua_getglobal(L_, "on_interact");
    if (lua_isfunction(L_, -1)) {
        lua_pushstring(L_, entityName);
        if (lua_pcall(L_, 1, 0, base) != LUA_OK) {
            LOG_ERROR("lua on_interact error: %s", lua_tostring(L_, -1));
        }
    }
    lua_settop(L_, base - 1);
}

void LuaScript::callZone(const char* zoneName, bool entered) {
    if (!L_ || !zoneName) return;
    lua_sethook(L_, instructionHook, LUA_MASKCOUNT, kInstructionLimit);
    lua_pushcfunction(L_, messageHandler);
    int base = lua_gettop(L_);
    lua_getglobal(L_, entered ? "on_enter_zone" : "on_leave_zone");
    if (lua_isfunction(L_, -1)) {
        lua_pushstring(L_, zoneName);
        if (lua_pcall(L_, 1, 0, base) != LUA_OK) {
            LOG_ERROR("lua zone callback error: %s", lua_tostring(L_, -1));
        }
    }
    lua_settop(L_, base - 1);
}

void LuaScript::shutdown() {
    if (L_) {
        lua_close(L_);
        L_ = nullptr;
        LOG_INFO("lua: closed");
    }
}
