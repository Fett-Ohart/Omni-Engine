#include "villagestarter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "history.hpp"
#include "modernview.hpp"
#include "project.hpp"

namespace fs = std::filesystem;

namespace {

constexpr float kWater = 0.35f;
constexpr float kBridgeZ = 6.0f;
constexpr int kSize = 256;  // metres, and ground corners, a side

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float mix(float a, float b, float t) { return a + (b - a) * t; }
float hash(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}
float noise(float x, float y) {
    const int i = (int)std::floor(x), j = (int)std::floor(y);
    const float u = smooth(0, 1, x - (float)i), v = smooth(0, 1, y - (float)j);
    return mix(mix(hash(i, j), hash(i + 1, j), u), mix(hash(i, j + 1), hash(i + 1, j + 1), u), v);
}
float hills(float x, float y) {
    float a = 0.5f, r = 0.0f;
    for (int k = 0; k < 4; ++k, a *= 0.5f) {
        r += a * noise(x, y);
        const float nx = 1.6f * x + 1.2f * y;
        y = -1.2f * x + 1.6f * y, x = nx;
    }
    return r;
}

float riverX(float z) { return 46.0f + 14.0f * std::sin(z * 0.021f) + 5.0f * std::sin(z * 0.057f + 1.0f); }
float laneZ(float x) {
    return kBridgeZ + 7.0f * std::sin((x - 46.0f) * 0.045f) * smooth(8, 40, std::fabs(x - 46.0f));
}
float laneAway(float x, float z) {
    float d = std::fabs(z - laneZ(x));
    if (z > 0 && z < 48) d = std::min(d, std::fabs(x - (26.0f - 0.05f * (z - 6.0f))) + (z > 44 ? z - 44 : 0.0f));
    return d;
}
float ground(float x, float z) {
    float h = 2.2f + 5.0f * (hills(x * 0.013f + 5, z * 0.013f + 9) - 0.35f);
    h += 34.0f * smooth(70, 128, std::sqrt(x * x + z * z)) * hills(x * 0.02f + 31, z * 0.02f + 7);
    h = mix(2.0f, h, smooth(26, 62, std::hypot(x - 6, z - 8)));  // level for the village
    const float d = std::fabs(x - riverX(z));
    h = mix(h, std::min(h, 1.6f + (d - 13.0f) * 0.12f), 1.0f - smooth(13, 60, d));
    h = std::max(h, 1.25f);
    return mix(-1.9f, h, smooth(6.5f, 13.0f, d));
}

struct Dice {
    uint32_t s;
    float operator()(float a = 0, float b = 1) {
        s = s * 1664525u + 1013904223u;
        return a + (b - a) * (float)((s >> 8) & 0xFFFF) / 65535.0f;
    }
};

}  // namespace

std::string makeVillageProject(const std::string& name, const std::string& parentDir, const std::string& pieces) {
    TerrainConfig t;
    t.width = t.depth = kSize;
    // Looked at before anything is made: a folder left half done would refuse
    // the next try.
    for (const char* need : {"house-small", "house-medium", "house-large", "bridge", "dock", "lamp-post", "fence", "barrel",
                             "tree-green", "tree-dark", "tree-autumn", "rock", "bush"}) {
        std::error_code none;
        if (!fs::exists(fs::path(pieces) / (std::string(need) + ".obj"), none))
            return std::string("No ") + need + ".obj in " + pieces + " (make the pieces with tyra-pc-makepieces)";
    }
    Project p;
    if (std::string e = project::create(p, name, parentDir, t, "empty", 1.0f); !e.empty()) return e;

    // The pieces, and the three ground paints.
    const fs::path res = fs::path(p.dir) / "res";
    const fs::path models = res / "models" / "village";
    std::error_code ec;
    fs::create_directories(models, ec);
    for (const auto& f : fs::directory_iterator(pieces, ec)) {
        fs::copy_file(f.path(), models / f.path().filename(), fs::copy_options::overwrite_existing, ec);
        if (ec) return "Could not copy " + f.path().string();
    }
    if (ec) return "Could not read " + pieces;
    fs::create_directories(res / "ground", ec);
    const struct {
        const char* name;
        float kd[3];
    } paints[] = {{"grass", {0.32f, 0.44f, 0.18f}}, {"path", {0.52f, 0.40f, 0.26f}}, {"rock", {0.47f, 0.45f, 0.40f}}};
    for (const auto& q : paints) {
        std::ofstream f(res / "ground" / (std::string(q.name) + ".mtl"));
        f << "newmtl " << q.name << "\nKd " << q.kd[0] << " " << q.kd[1] << " " << q.kd[2] << "\n";
        if (!f) return "Could not write the ground paints";
    }
    p.settings.terrainMaterial = "res/ground/grass.mtl";
    p.settings.terrainDetail = kSize;
    SceneData& s = p.active();
    for (const char* n : {"Path", "Rock", "Grass"}) {
        TerrainLayer l;
        l.name = n;
        std::string file = n;
        file[0] = (char)std::tolower((unsigned char)file[0]);
        l.material = "res/ground/" + file + ".mtl";
        s.terrainLayers.push_back(l);
    }
    project::ensureHeightmap(p);
    project::ensureSplatmap(p);
    const size_t layers = s.terrainLayers.size();
    if (s.hmW < 2 || s.splat.size() != (size_t)s.hmW * (size_t)s.hmD * layers) return "The ground did not come out as expected";
    for (int j = 0; j < s.hmD; ++j)
        for (int i = 0; i < s.hmW; ++i) {
            const float x = ((float)i / (float)(s.hmW - 1) - 0.5f) * kSize, z = ((float)j / (float)(s.hmD - 1) - 0.5f) * kSize;
            const size_t k = (size_t)j * (size_t)s.hmW + (size_t)i;
            s.heights[k] = ground(x, z);
            const float lane = (1.0f - smooth(1.0f, 2.6f, laneAway(x, z))) * smooth(1.2f, 1.6f, s.heights[k]);
            s.splat[k * layers] = (uint8_t)(255.0f * lane);
        }

    int count = 0;
    auto put = [&](const char* what, float x, float y, float z, float turn, float size = 1.0f) {
        SceneObject o;
        o.type = PrimitiveType::Model;
        o.name = std::string(what) + "-" + std::to_string(++count);
        o.modelPath = std::string("res/models/village/") + what + ".obj";
        o.position[0] = x, o.position[1] = y, o.position[2] = z;
        o.rotation[1] = turn * 57.29578f;
        for (float& f : o.scale) f = size;
        for (float& f : o.color) f = 1.0f;
        s.objects.push_back(o);
    };
    const struct {
        const char* what;
        float x, z, turn;
    } houses[] = {{"house-medium", 4, -5, 0.15f}, {"house-small", 16, -7, -0.35f}, {"house-large", -8, -4, 0.35f},
                  {"house-small", 2, 21, 2.95f},  {"house-medium", 14, 23, 3.45f}, {"house-small", -11, 21, 2.6f}};
    for (const auto& h : houses) put(h.what, h.x, ground(h.x, h.z), h.z, h.turn);
    put("bridge", riverX(kBridgeZ), 0, kBridgeZ, 0);
    put("dock", 27, 0, 43.3f, 0);
    auto clear = [&](float x, float z, float room) {
        for (const auto& h : houses)
            if (std::hypot(h.x - x, h.z - z) < room) return false;
        return true;
    };
    for (float x : {-16.0f, -2.0f, 10.0f, 25.0f}) put("lamp-post", x, ground(x, laneZ(x) - 3), laneZ(x) - 3, -1.57f);
    for (float x = -34; x < -13; x += 4) {
        const float z = laneZ(x) + 3.6f, slope = std::atan2(laneZ(x + 1) - laneZ(x - 1), 2.0f);
        put("fence", x, ground(x, z), z, -slope);
    }
    put("barrel", 20.2f, 2, -1.6f, 0), put("barrel", 21, 2, -1.2f, 1), put("barrel", 29, 1.55f, 42.8f, 0);
    Dice d{4242};
    const char* trees[] = {"tree-green", "tree-dark", "tree-green", "tree-dark", "tree-autumn"};
    for (int made = 0, tries = 0; made < 90 && tries < 4000; ++tries) {
        const float x = d(-118, 118), z = d(-118, 118), y = ground(x, z);
        if (y < 1.4f || y > 26 || laneAway(x, z) < 5 || !clear(x, z, 9) || std::fabs(x - riverX(z)) < 12 ||
            hills(x * 0.03f + 50, z * 0.03f) < 0.44f)
            continue;
        put(trees[(int)d(0, 4.99f)], x, y - 0.05f, z, d(0, 6.28f), d(0.85f, 1.45f));
        ++made;
    }
    for (int made = 0, tries = 0; made < 40 && tries < 2000; ++tries) {
        const float x = d(-90, 90), z = d(-90, 90), y = ground(x, z);
        if (y < 0.9f || laneAway(x, z) < 3.5f || !clear(x, z, 7)) continue;
        put(made % 3 ? "rock" : "bush", x, y, z, d(0, 6.28f), d(0.5f, 1.3f));
        ++made;
    }
    project::ensureObjectIds(p);

    // Open on the village.
    p.viewCamYaw = 2.2f, p.viewCamPitch = 0.42f, p.viewCamDist = 48;
    p.viewCamTarget[0] = 8, p.viewCamTarget[1] = 2, p.viewCamTarget[2] = 6;

    for (auto write : {project::saveHeights, project::saveSplat, project::save})
        if (std::string e = write(p); !e.empty()) return e;
    History h;
    h.reset({p.scenes});
    if (std::string e = project::saveHistory(p, h); !e.empty()) return e;
    ModernView look;
    look.look.modern = look.look.on = true;
    look.look.water = kWater;
    look.saveLook(p.dir);
    std::printf("created: %s (%zu things)\n", p.dir.c_str(), s.objects.size());
    return "";
}
