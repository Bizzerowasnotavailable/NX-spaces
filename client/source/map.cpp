#include "map.hpp"

#include <cmath>
#include <set>
#include <sstream>

namespace {

bool readFloat(std::istringstream& ss, float* out) {
    float v = 0.0f;
    if (!(ss >> v)) {
        return false;
    }
    if (!std::isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}

std::string lineError(int line, const std::string& msg) {
    std::ostringstream os;
    os << "map line " << line << ": " << msg;
    return os.str();
}

} // namespace

bool MapDef::parse(const char* text, std::string* err) {
    if (!text) {
        if (err) *err = "map text is null";
        return false;
    }

    entities.clear();
    sky = {0.36f, 0.62f, 0.90f};
    spawnFeet = {0.0f, 0.1f, 6.0f};
    spawnYaw = 0.0f;

    std::set<std::string> names;
    bool hasSpawn = false;
    int lineNo = 0;
    std::istringstream input(text);
    std::string line;

    while (std::getline(input, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') {
            continue;
        }

        std::istringstream ss(line);
        std::string cmd;
        ss >> cmd;

        if (cmd == "sky") {
            float r, g, b;
            if (!readFloat(ss, &r) || !readFloat(ss, &g) || !readFloat(ss, &b)) {
                if (err) *err = lineError(lineNo, "sky needs r g b");
                return false;
            }
            sky = {r, g, b};
        } else if (cmd == "spawn") {
            float x, y, z;
            if (!readFloat(ss, &x) || !readFloat(ss, &y) || !readFloat(ss, &z)) {
                if (err) *err = lineError(lineNo, "spawn needs x y z [yaw]");
                return false;
            }
            float yaw = 0.0f;
            if (ss >> yaw) {
                spawnYaw = yaw;
            }
            spawnFeet = {x, y, z};
            hasSpawn = true;
        } else if (cmd == "box") {
            if (static_cast<int>(entities.size()) >= MAX_ENTITIES) {
                if (err) *err = lineError(lineNo, "too many entities (max 256)");
                return false;
            }
            Entity e;
            float sx, sy, sz, r, g, b;
            if (!(ss >> e.name)) {
                if (err) *err = lineError(lineNo, "box needs a name");
                return false;
            }
            if (e.name.size() > 31) {
                if (err) *err = lineError(lineNo, "entity name is too long (max 31)");
                return false;
            }
            if (!names.insert(e.name).second) {
                if (err) *err = lineError(lineNo, "duplicate entity name: " + e.name);
                return false;
            }
            if (!readFloat(ss, &e.pos.x) || !readFloat(ss, &e.pos.y) || !readFloat(ss, &e.pos.z) ||
                !readFloat(ss, &sx) || !readFloat(ss, &sy) || !readFloat(ss, &sz) ||
                !readFloat(ss, &r) || !readFloat(ss, &g) || !readFloat(ss, &b)) {
                if (err) *err = lineError(lineNo, "box needs name x y z sx sy sz r g b");
                return false;
            }
            if (sx <= 0.0f || sy <= 0.0f || sz <= 0.0f) {
                if (err) *err = lineError(lineNo, "box sizes must be positive");
                return false;
            }
            e.half = {sx * 0.5f, sy * 0.5f, sz * 0.5f};
            e.color = {r, g, b};
            e.solid = true;
            e.trigger = false;

            std::string flag;
            while (ss >> flag) {
                if (flag == "ghost") {
                    e.solid = false;
                } else if (flag == "solid") {
                    e.solid = true;
                } else if (flag == "spin") {
                    e.spin = true;
                } else if (flag == "bob") {
                    e.bob = true;
                } else if (flag == "hidden") {
                    e.visible = false;
                } else if (flag == "tiles") {
                    e.tiles = true;
                } else if (flag == "glow") {
                    e.glow = true;
                } else if (flag == "use") {
                    e.usable = true;
                } else if (flag == "move") {
                    e.movable = true;
                } else {
                    if (err) *err = lineError(lineNo, "unknown box flag: " + flag);
                    return false;
                }
            }
            entities.push_back(e);
        } else if (cmd == "trigger") {
            if (static_cast<int>(entities.size()) >= MAX_ENTITIES) {
                if (err) *err = lineError(lineNo, "too many entities (max 256)");
                return false;
            }
            Entity e;
            float sx, sy, sz;
            if (!(ss >> e.name)) {
                if (err) *err = lineError(lineNo, "trigger needs a name");
                return false;
            }
            if (e.name.size() > 31) {
                if (err) *err = lineError(lineNo, "entity name is too long (max 31)");
                return false;
            }
            if (!names.insert(e.name).second) {
                if (err) *err = lineError(lineNo, "duplicate entity name: " + e.name);
                return false;
            }
            if (!readFloat(ss, &e.pos.x) || !readFloat(ss, &e.pos.y) || !readFloat(ss, &e.pos.z) ||
                !readFloat(ss, &sx) || !readFloat(ss, &sy) || !readFloat(ss, &sz)) {
                if (err) *err = lineError(lineNo, "trigger needs name x y z sx sy sz");
                return false;
            }
            if (sx <= 0.0f || sy <= 0.0f || sz <= 0.0f) {
                if (err) *err = lineError(lineNo, "trigger sizes must be positive");
                return false;
            }
            e.half = {sx * 0.5f, sy * 0.5f, sz * 0.5f};
            e.solid = false;
            e.trigger = true;
            e.visible = false;
            entities.push_back(e);
        } else {
            if (err) *err = lineError(lineNo, "unknown command: " + cmd);
            return false;
        }
    }

    if (!hasSpawn) {
        if (err) *err = "map has no spawn line";
        return false;
    }
    if (entities.empty()) {
        if (err) *err = "map has no entities";
        return false;
    }
    return true;
}
