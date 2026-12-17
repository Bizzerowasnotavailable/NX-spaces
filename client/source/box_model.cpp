#include "box_model.hpp"

#include <cmath>
#include <sstream>

namespace {

bool parseFloat(std::istringstream& ss, float* out) {
    float v = 0.0f;
    if (!(ss >> v)) return false;
    if (!std::isfinite(v)) return false;
    *out = v;
    return true;
}

} // namespace

bool parseModelText(const uint8_t* data, size_t size, std::vector<ModelBox>* boxes,
                    Vec3* boundsCenter, Vec3* half, std::string* err) {
    if (!data || !boxes || !boundsCenter || !half) {
        if (err) *err = "invalid model arguments";
        return false;
    }
    boxes->clear();

    std::string text(reinterpret_cast<const char*>(data), size);
    std::istringstream input(text);
    std::string line;
    int lineNo = 0;

    Vec3 mn{1e30f, 1e30f, 1e30f};
    Vec3 mx{-1e30f, -1e30f, -1e30f};

    while (std::getline(input, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') continue;

        std::istringstream ss(line);
        std::string cmd;
        ss >> cmd;
        if (cmd != "box") {
            if (err) {
                std::ostringstream os;
                os << "model line " << lineNo << ": unknown command: " << cmd;
                *err = os.str();
            }
            return false;
        }
        if (static_cast<int>(boxes->size()) >= MAX_MODEL_BOXES) {
            if (err) {
                std::ostringstream os;
                os << "model line " << lineNo << ": too many boxes (max " << MAX_MODEL_BOXES << ")";
                *err = os.str();
            }
            return false;
        }

        ModelBox box;
        float sx, sy, sz;
        if (!parseFloat(ss, &box.pos.x) || !parseFloat(ss, &box.pos.y) || !parseFloat(ss, &box.pos.z) ||
            !parseFloat(ss, &sx) || !parseFloat(ss, &sy) || !parseFloat(ss, &sz) ||
            !parseFloat(ss, &box.color.x) || !parseFloat(ss, &box.color.y) || !parseFloat(ss, &box.color.z)) {
            if (err) {
                std::ostringstream os;
                os << "model line " << lineNo << ": box needs x y z sx sy sz r g b";
                *err = os.str();
            }
            return false;
        }
        int texIndex = 0;
        std::string extra;
        if (ss >> extra) {
            std::istringstream es(extra);
            if (!(es >> texIndex)) {
                if (err) {
                    std::ostringstream os;
                    os << "model line " << lineNo << ": textureIndex must be an integer";
                    *err = os.str();
                }
                return false;
            }
            std::string more;
            if (ss >> more) {
                if (err) {
                    std::ostringstream os;
                    os << "model line " << lineNo << ": too many values on box line";
                    *err = os.str();
                }
                return false;
            }
            if (texIndex < 0) {
                if (err) {
                    std::ostringstream os;
                    os << "model line " << lineNo << ": textureIndex must be >= 0";
                    *err = os.str();
                }
                return false;
            }
            // 0 = no texture; N (>=1) = texture N-1.
            box.textureIndex = (texIndex > 0) ? (texIndex - 1) : -1;
        }
        if (sx <= 0.0f || sy <= 0.0f || sz <= 0.0f) {
            if (err) {
                std::ostringstream os;
                os << "model line " << lineNo << ": box sizes must be positive";
                *err = os.str();
            }
            return false;
        }
        if (box.color.x < 0.0f || box.color.x > 1.0f || box.color.y < 0.0f || box.color.y > 1.0f ||
            box.color.z < 0.0f || box.color.z > 1.0f) {
            if (err) {
                std::ostringstream os;
                os << "model line " << lineNo << ": colors must be 0..1";
                *err = os.str();
            }
            return false;
        }
        box.half = {sx * 0.5f, sy * 0.5f, sz * 0.5f};
        boxes->push_back(box);

        if (box.pos.x - box.half.x < mn.x) mn.x = box.pos.x - box.half.x;
        if (box.pos.y - box.half.y < mn.y) mn.y = box.pos.y - box.half.y;
        if (box.pos.z - box.half.z < mn.z) mn.z = box.pos.z - box.half.z;
        if (box.pos.x + box.half.x > mx.x) mx.x = box.pos.x + box.half.x;
        if (box.pos.y + box.half.y > mx.y) mx.y = box.pos.y + box.half.y;
        if (box.pos.z + box.half.z > mx.z) mx.z = box.pos.z + box.half.z;
    }

    if (boxes->empty()) {
        if (err) *err = "model.nxmodel has no boxes";
        return false;
    }
    *boundsCenter = {(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f};
    *half = {(mx.x - mn.x) * 0.5f, (mx.y - mn.y) * 0.5f, (mx.z - mn.z) * 0.5f};
    return true;
}
