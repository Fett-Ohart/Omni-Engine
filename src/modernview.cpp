#include "modernview.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

#include "gl_loader.h"

#include "glbparser.hpp"
#include "objparser.hpp"
#include "placement.hpp"
#include "platform.hpp"
#include "primmesh.hpp"
#include "project.hpp"

#if defined(__linux__)
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#include "../vendor/tyra/pc/samples/modernview/modern_link.hpp"

namespace fs = std::filesystem;
namespace L = modernlink;

void modernObjectMatrix(const SceneObject& o, float m[16]) {
    const float r = 3.14159265f / 180.0f;
    const float cx = std::cos(o.rotation[0] * r), sx = std::sin(o.rotation[0] * r);
    const float cy = std::cos(o.rotation[1] * r), sy = std::sin(o.rotation[1] * r);
    const float cz = std::cos(o.rotation[2] * r), sz = std::sin(o.rotation[2] * r);
    const float a[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx},
                           {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx},
                           {-sy, cy * sx, cy * cx}};
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < 3; ++k) m[c * 4 + k] = a[k][c] * o.scale[c];
        m[c * 4 + 3] = 0.0f;
        m[12 + c] = o.position[c];
    }
    m[15] = 1.0f;
}

namespace {

// What a ground layer is made of, from its names: the modern look paints its
// own grass, earth and rock instead of the layer's texture.
enum class Soil { Grass, Earth, Rock };
Soil soilOf(const std::string& name, const std::string& material, Soil otherwise) {
    std::string s = name + " " + fs::path(material).stem().string();
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    auto has = [&](std::initializer_list<const char*> words) {
        for (const char* w : words)
            if (s.find(w) != std::string::npos) return true;
        return false;
    };
    if (has({"grass", "meadow", "moss", "lawn", "leaf"})) return Soil::Grass;
    if (has({"rock", "stone", "cliff", "gravel"})) return Soil::Rock;
    if (has({"path", "dirt", "mud", "road", "earth", "soil", "sand", "track"})) return Soil::Earth;
    return otherwise;
}

bool sameThings(const L::Things& a, const L::Things& b) {
    if (a.list.size() != b.list.size() || a.lamps.size() != b.lamps.size()) return false;
    if (!a.lamps.empty() && std::memcmp(a.lamps.data(), b.lamps.data(), a.lamps.size() * sizeof(L::Lamp)) != 0)
        return false;
    for (size_t i = 0; i < a.list.size(); ++i) {
        const L::Thing &x = a.list[i], &y = b.list[i];
        if (x.solid != y.solid || std::memcmp(x.m, y.m, sizeof(x.m)) != 0 ||
            std::memcmp(x.tint, y.tint, sizeof(x.tint)) != 0 || x.file != y.file)
            return false;
    }
    return true;
}

L::Vertex corner(const float* v) {
    L::Vertex o{};
    std::memcpy(o.pos, v, 32);  // position, normal, uv
    std::memset(o.color, 255, 4);
    o.weights[0] = 255;
    return o;
}
void tint(L::Vertex& v, const float kd[3]) {
    for (int k = 0; k < 3; ++k) v.color[k] = (uint8_t)(std::clamp(kd[k], 0.0f, 1.0f) * 255.0f + 0.5f);
}

}  // namespace

struct ModernView::Impl {
    std::string folder;
    L::Control* control = nullptr;
    std::unique_ptr<platform::Process> viewer, walker;
    std::string log;

    L::Land land;
    std::vector<uint8_t> landKey;  // what `land` was made from
    std::vector<float> heights;
    L::Things things;
    std::string names;  // the things' names, a line each
    bool sentLand = false, sentThings = false;

    struct Made {
        std::string file;
        float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
        bool ok = false;
    };
    std::unordered_map<std::string, Made> made;  // by what the object shows

    uint32_t texture = 0;
    int texW = 0, texH = 0;
    uint32_t shown = 0;
    int idle = 0;

    bool open(std::string& problem);
    void close();
    std::string keyOf(const std::string& projectDir, const SceneObject& o) const;
    const Made& make(const std::string& projectDir, const SceneObject& o, const std::string& key);
    void sendLand(const Project& p, bool force);
    void sendThings(const Project& p, const std::vector<SceneObject>& objects, const std::vector<char>& hidden,
                    bool force);
};

std::string ModernView::viewerPath() {
#if defined(__linux__)
    static const std::string found = [] {
        if (const char* s = std::getenv("TYRAX_MODERN_VIEWER")) return std::string(s);
        const fs::path beside = fs::path(platform::exePath()).parent_path() / "tyra-pc-modernview";
        std::error_code ec;
        return fs::exists(beside, ec) ? beside.string() : std::string();
    }();
    return found;
#else
    return std::string();
#endif
}

ModernView::ModernView() : d_(new Impl) {}
ModernView::~ModernView() {
    stop();
    d_->close();
}

bool ModernView::Impl::open(std::string& problem) {
#if defined(__linux__)
    if (control) return true;
    std::error_code ec;
    fs::path base = "/dev/shm";  // a folder in memory
    if (::access(base.c_str(), W_OK) != 0) base = fs::temp_directory_path(ec);
    // What a crashed editor left behind.
    for (const auto& e : fs::directory_iterator(base, ec)) {
        const std::string n = e.path().filename().string();
        const long pid = n.rfind("tyrax-modern-", 0) == 0 ? std::atol(n.c_str() + 13) : 0;
        if (pid > 0 && !fs::exists("/proc/" + std::to_string(pid), ec)) fs::remove_all(e.path(), ec);
    }
    folder = (base / ("tyrax-modern-" + std::to_string(::getpid()))).string();
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    fs::permissions(folder, fs::perms::owner_all, ec);
    const int fd = ::open((folder + "/control").c_str(), O_RDWR | O_CREAT | O_TRUNC, 0600);
    void* p = MAP_FAILED;
    if (fd >= 0 && ::ftruncate(fd, (off_t)L::kControlBytes) == 0)
        p = ::mmap(nullptr, L::kControlBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fd >= 0) ::close(fd);
    if (p == MAP_FAILED) {
        problem = "Could not make room in memory for the modern look (" + folder + ").";
        return false;
    }
    control = new (p) L::Control{};
    control->version = L::kVersion;
    return true;
#else
    problem = "The modern look only works on Linux for now.";
    return false;
#endif
}

void ModernView::Impl::close() {
#if defined(__linux__)
    if (control) ::munmap(control, L::kControlBytes);
    control = nullptr;
    std::error_code ec;
    if (!folder.empty()) fs::remove_all(folder, ec);
#endif
}

void ModernView::stop() {
    if (d_->control) d_->control->quit = 1;
    if (d_->viewer) {
        // It leaves by itself within milliseconds; a hung one is ended.
        d_->viewer->kill();
        d_->viewer->wait();
        d_->viewer.reset();
    }
    if (d_->walker) {
        d_->walker->kill();
        d_->walker->wait();
        d_->walker.reset();
    }
    if (d_->control) d_->control->quit = 0;
    problem_.clear();
}

bool ModernView::running() const { return d_->viewer && d_->viewer->running(); }
bool ModernView::walking() { return d_->walker && d_->walker->running(); }
float ModernView::cardMs() const { return d_->control ? d_->control->cardMs : 0.0f; }

void ModernView::loadLook(const std::string& projectDir) {
    // Another project: nothing made from the last one counts any more.
    stop();
    d_->made.clear();
    d_->sentLand = d_->sentThings = false;
    look = Look{};
    std::ifstream f(fs::path(projectDir) / "modern-look.txt");
    std::string name;
    float v;
    bool said = false;
    while (f >> name >> v) {
        if (name == "engine") look.modern = v != 0.0f, said = true;
        if (name == "on") look.on = v != 0.0f;
        if (name == "hour") look.hour = std::clamp(v, 0.0f, 24.0f);
        if (name == "water") look.water = std::clamp(v, -1000.0f, 1000.0f);
        if (name == "pceffects") look.pcEffects = v != 0.0f;
        if (name == "grass") look.grass = std::clamp(v, 0.0f, 1.0f);
    }
    // A file from before there was a choice: showing it was the choice.
    if (!said) look.modern = look.on;
    look.on = look.on && look.modern;
}
void ModernView::saveLook(const std::string& projectDir) const {
    const fs::path file = fs::path(projectDir) / "modern-look.txt";
    std::error_code ec;
    if (!look.modern && !look.pcEffects && !fs::exists(file, ec)) return;
    std::ofstream f(file);
    f << "engine " << (look.modern ? 1 : 0) << "\non " << (look.on ? 1 : 0) << "\nhour " << look.hour << "\nwater " << look.water << "\ngrass " << look.grass << "\n";
    if (look.pcEffects) f << "pceffects 1\n";
}

// ---- the scene, on its way out

std::string ModernView::Impl::keyOf(const std::string& dir, const SceneObject& o) const {
    switch (o.type) {
        case PrimitiveType::Box:
        case PrimitiveType::Sphere:
        case PrimitiveType::Cylinder:
        case PrimitiveType::Cone:
        case PrimitiveType::Plane:
        case PrimitiveType::Decal:
        case PrimitiveType::SavePoint:
            return "shape " + std::to_string((int)o.type) + " " + std::to_string(o.primDetail) +
                   (o.primRings ? " rings " : " ") + o.materialPath;
        case PrimitiveType::Model:
            return o.modelPath.empty() ? "" : "model " + o.modelPath + " " + o.materialPath;
        case PrimitiveType::Player:
            return o.modelPath.empty() ? "" : "model " + o.modelPath + " " + o.materialPath;
        default: return "";
    }
    (void)dir;
}

const ModernView::Impl::Made& ModernView::Impl::make(const std::string& dir, const SceneObject& o,
                                                     const std::string& key) {
    auto it = made.find(key);
    if (it != made.end()) return it->second;
    Made& m = made[key];
    L::Piece piece;
    std::error_code ec;
    auto finish = [&](const std::string& file) {
        std::memcpy(m.lo, piece.lo, sizeof(m.lo));
        std::memcpy(m.hi, piece.hi, sizeof(m.hi));
        m.file = file;
        m.ok = !piece.parts.empty();
    };
    if (o.type == PrimitiveType::Model || o.type == PrimitiveType::Player) {
        const fs::path model = fs::path(dir) / o.modelPath;
        fs::path rich = model;
        rich.replace_extension(".modern");
        if (o.materialPath.empty() && fs::exists(rich, ec) && L::load(rich.string(), piece)) {
            finish(rich.string());
            return m;
        }
        objparser::Model obj;
        glbparser::Baked glb;
        std::string error;
        const std::string mtl = o.materialPath.empty() ? "" : (fs::path(dir) / o.materialPath).string();
        const std::string ext = model.extension().string();
        if (ext == ".glb" || ext == ".GLB") {
            // Standing still: the first moment of its first animation.
            if (glbparser::bake(model.string(), 1.0f, glb, error)) {
                for (const glbparser::Part& g : glb.parts) {
                    L::Part part;
                    if (g.image >= 0 && g.image < (int)glb.images.size()) {
                        part.texture = folder + "/m" + std::to_string(made.size()) + "-" + std::to_string(g.image) + ".png";
                        std::ofstream png(part.texture, std::ios::binary);
                        const auto& bytes = glb.images[(size_t)g.image].png;
                        png.write((const char*)bytes.data(), (std::streamsize)bytes.size());
                    }
                    L::Level l;
                    for (int v = 0; v < g.vertexCount; ++v) {
                        float f[8];
                        std::memcpy(f, &g.positions[(size_t)v * 3], 12);
                        std::memcpy(f + 3, &g.normals[(size_t)v * 3], 12);
                        std::memcpy(f + 6, &g.uvs[(size_t)v * 2], 8);
                        l.v.push_back(corner(f));
                        tint(l.v.back(), g.baseColor);
                        l.i.push_back((uint32_t)v);
                    }
                    part.levels.push_back(std::move(l));
                    piece.parts.push_back(std::move(part));
                }
            }
        } else if (objparser::load(model.string(), obj, mtl)) {
            const fs::path texDir = mtl.empty() ? model.parent_path() : fs::path(mtl).parent_path();
            for (const objparser::Submesh& s : obj.submeshes) {
                L::Part part;
                if (!s.texture.empty()) part.texture = (texDir / s.texture).string();
                if (s.ke[0] + s.ke[1] + s.ke[2] > 0.9f) part.material = 4;  // Glow
                L::Level l;
                for (size_t v = 0; v + 8 <= s.verts.size(); v += 8) {
                    l.v.push_back(corner(&s.verts[v]));
                    tint(l.v.back(), s.kd);
                    l.i.push_back((uint32_t)(v / 8));
                }
                part.levels.push_back(std::move(l));
                piece.parts.push_back(std::move(part));
            }
        }
    } else {
        std::vector<float> v;
        const int detail = clampPrimDetail(o.type, o.primDetail);
        if (o.type == PrimitiveType::Sphere) v = primmesh::unitSphere(detail);
        else if (o.type == PrimitiveType::Cylinder) v = primmesh::unitCylinder(detail, o.primRings);
        else if (o.type == PrimitiveType::Cone) v = primmesh::unitCone(detail);
        else if (o.type == PrimitiveType::Plane) v = primmesh::unitPlane();
        else if (o.type == PrimitiveType::Decal) {
            for (int k : {0, 1, 2, 0, 2, 3}) {
                const float x = k == 1 || k == 2 ? 0.5f : -0.5f, y = k > 1 ? 0.5f : -0.5f;
                for (float f : {x, y, 0.01f, 0.0f, 0.0f, 1.0f, x + 0.5f, 0.5f - y}) v.push_back(f);
            }
        } else v = primmesh::unitBox(detail);
        L::Part part;
        float kd[3] = {1, 1, 1};
        std::vector<objparser::MtlMaterial> mats;
        const fs::path mtl = fs::path(dir) / o.materialPath;
        if (!o.materialPath.empty() && objparser::loadMtl(mtl.string(), mats) && !mats.empty()) {
            std::memcpy(kd, mats[0].kd, sizeof(kd));
            if (!mats[0].texture.empty()) part.texture = (mtl.parent_path() / mats[0].texture).string();
        }
        L::Level l;
        for (size_t k = 0; k + 8 <= v.size(); k += 8) {
            l.v.push_back(corner(&v[k]));
            tint(l.v.back(), kd);
            l.i.push_back((uint32_t)(k / 8));
        }
        part.levels.push_back(std::move(l));
        piece.parts.push_back(std::move(part));
    }
    L::measure(piece);
    const std::string file = folder + "/m" + std::to_string(made.size()) + ".modern";
    if (piece.parts.empty() || !L::save(file, piece)) return m;  // not ok: skipped
    finish(file);
    return m;
}

void ModernView::Impl::sendLand(const Project& p, bool force) {
    const SceneData& s = p.active();
    // Everything but the heights and the paint that changes the picture.
    std::vector<uint8_t> key;
    auto put = [&](const void* b, size_t n) { key.insert(key.end(), (const uint8_t*)b, (const uint8_t*)b + n); };
    const int dims[6] = {s.terrain.enabled ? s.hmW : 0, s.hmD, s.terrain.width, s.terrain.depth, s.splatW, s.splatD};
    put(dims, sizeof(dims));
    const std::string& base = project::resolvedSettings(p, s).terrainMaterial;
    put(base.data(), base.size());
    for (const TerrainLayer& t : s.terrainLayers) put(t.name.data(), t.name.size()), put(t.material.data(), t.material.size());
    put(s.splat.data(), s.splat.size());
    if (!force && key == landKey && heights == s.heights) return;
    landKey = std::move(key);
    heights = s.heights;

    land = L::Land{};
    const size_t n = (size_t)std::max(s.hmW, 0) * (size_t)std::max(s.hmD, 0);
    if (s.terrain.enabled && n >= 4 && s.heights.size() == n) {
        land.w = s.hmW, land.d = s.hmD;
        land.width = (float)s.terrain.width, land.depth = (float)s.terrain.depth;
        land.height = s.heights;
        land.path.assign(n, 0), land.bare.assign(n, 0);
        const size_t layers = s.terrainLayers.size();
        const Soil under = soilOf("", base, Soil::Grass);
        const bool painted = layers > 0 && s.splat.size() == n * layers;
        std::vector<Soil> soils;
        for (const TerrainLayer& t : s.terrainLayers) soils.push_back(soilOf(t.name, t.material, Soil::Earth));
        for (size_t k = 0; k < n; ++k) {
            int sum[3] = {0, 0, 0}, rest = 255;
            if (painted)
                for (size_t q = 0; q < layers; ++q) {
                    const int w = s.splat[k * layers + q];
                    sum[(int)soils[q]] += w;
                    rest -= w;
                }
            sum[(int)under] += std::max(rest, 0);
            land.path[k] = (uint8_t)std::min(sum[(int)Soil::Earth], 255);
            land.bare[k] = (uint8_t)std::min(sum[(int)Soil::Rock], 255);
        }
    }
    if (L::save(folder + "/land.bin", land)) control->land++;
}

void ModernView::Impl::sendThings(const Project& p, const std::vector<SceneObject>& objects,
                                  const std::vector<char>& hidden, bool force) {
    L::Things next;
    std::string nextNames;
    for (size_t i = 0; i < objects.size(); ++i) {
        const SceneObject& o = objects[i];
        if (i < hidden.size() && hidden[i]) continue;
        if (o.type == PrimitiveType::PointLight) {
            next.lamps.push_back({{o.position[0], o.position[1], o.position[2]}, o.lightRadius});
            continue;
        }
        const std::string key = keyOf(p.dir, o);
        if (key.empty()) continue;
        const Made& m = make(p.dir, o, key);
        if (!m.ok) continue;
        L::Thing t;
        t.file = m.file;
        modernObjectMatrix(o, t.m);
        std::memcpy(t.tint, o.color, sizeof(t.tint));
        t.solid = placement::collides(o) ? 1 : 0;
        next.list.push_back(std::move(t));
        nextNames += o.name + "\n";
    }
    if (!force && nextNames == names && sameThings(next, things)) return;
    things = std::move(next), names = std::move(nextNames);
    { std::ofstream(folder + "/names.txt") << names; }
    if (L::save(folder + "/things.bin", things)) control->things++;
}

bool ModernView::bounds(const SceneObject& o, float lo[3], float hi[3]) const {
    const auto it = d_->made.find(d_->keyOf("", o));
    if (it == d_->made.end() || !it->second.ok) return false;
    std::memcpy(lo, it->second.lo, 12);
    std::memcpy(hi, it->second.hi, 12);
    return true;
}

// ---- the picture, on its way in

uint32_t ModernView::frame(const Project& p, const std::vector<SceneObject>& objects,
                           const std::vector<char>& hidden, const View& v) {
#if defined(__linux__)
    if (!problem_.empty()) return 0;  // said once; the switch tries again
    Impl& d = *d_;
    if (!d.open(problem_)) return 0;
    L::Control& c = *d.control;
    d.sendLand(p, !d.sentLand);
    d.sendThings(p, objects, hidden, !d.sentThings);
    d.sentLand = d.sentThings = true;
    c.hour = look.hour, c.water = look.water, c.grass = look.grass;

    auto ask = [&] {
        c.width = std::clamp(v.width, 16, L::kMaxWidth);
        c.height = std::clamp(v.height, 16, L::kMaxHeight);
        std::memcpy(c.eye, v.eye, sizeof(c.eye));
        std::memcpy(c.look, v.look, sizeof(c.look));
        c.fovY = v.fovY;
        c.want++;
    };
    if (!d.viewer) {
        c.done = c.want.load();
        ask();
        d.shown = c.done;
        d.log = d.folder + "/viewer.log";
        platform::Process::Options o;
        o.stderrFile = d.log;
        // `exec`: the viewer is our own child, so it sees us go.
        d.viewer = platform::Process::start("exec env TYRA_PC_HIDDEN=1 " + platform::shellArg(viewerPath()) + " " +
                                                platform::shellArg(d.folder), o);
        if (!d.viewer) {
            problem_ = "Could not start the modern look (" + viewerPath() + ").";
            return 0;
        }
        if (d.texture) glDeleteTextures(1, &d.texture), d.texture = 0;
    }
    const uint32_t done = c.done;
    if (done != d.shown) {
        const int slot = (int)(done & 1);
        const int w = c.madeWidth[slot], h = c.madeHeight[slot];
        // The next one is drawn while this one is copied.
        if (!(v.rest && walking())) ask();
        d.shown = done;
        const unsigned char* px = reinterpret_cast<unsigned char*>(d.control) + L::kPictureAt + slot * L::kPictureBytes;
        const bool fresh = d.texture == 0;
        if (fresh) glGenTextures(1, &d.texture);
        glBindTexture(GL_TEXTURE_2D, d.texture);
        if (fresh) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        if (fresh || w != d.texW || h != d.texH)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        else
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
        d.texW = w, d.texH = h;
        glBindTexture(GL_TEXTURE_2D, 0);
        d.idle = 0;
    } else if (c.want == c.done && !(v.rest && walking())) {
        ask();  // back from a rest
    } else if (++d.idle % 30 == 0 && !d.viewer->running()) {
        std::ifstream f(d.log);
        std::string line, last;
        while (std::getline(f, line))
            if (!line.empty()) last = line;
        problem_ = "The modern look stopped." + (last.empty() ? std::string() : " It said: " + last);
        d.viewer.reset();
        return 0;
    }
    return d.texture;
#else
    (void)p, (void)objects, (void)hidden, (void)v;
    return 0;
#endif
}

bool ModernView::walk(const Project& p, float x, float z, float yaw) {
    if (!d_->control || walking()) return false;
    // The blocks and facts, for rpg/logic to read; the .heights stay here.
    const fs::path logic = fs::path(d_->folder) / "logic";
    std::error_code ec;
    fs::remove_all(logic, ec);
    for (const project::VirtualFile& f : project::manifestFiles(p)) {
        const fs::path to = logic / f.relativePath;
        if (to.extension() != ".tyra" && to.extension() != ".json") continue;
        fs::create_directories(to.parent_path(), ec);
        std::ofstream(to, std::ios::binary) << f.content;
    }
    { std::ofstream(logic / "scene.txt") << p.active().name << "\n"; }
    char at[96];
    std::snprintf(at, sizeof(at), "%.2f,%.2f,%.3f", x, z, yaw);
    platform::Process::Options o;
    o.stderrFile = d_->folder + "/walk.log";
    // The hero's own files lie beside the viewer.
    o.cwd = fs::path(viewerPath()).parent_path().string();
    d_->walker = platform::Process::start("exec env TYRA_PC_TITLE='Walking (Esc closes this)' MODERNVIEW_WALK=" + std::string(at) + " " +
                                              platform::shellArg(viewerPath()) + " " + platform::shellArg(d_->folder), o);
    return d_->walker != nullptr;
}
