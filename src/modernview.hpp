#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct Project;
struct SceneObject;

// The modern look (docs/modern-view.md): the open scene drawn by the Vulkan PC
// build's modern path instead of the editor's own renderer - sun shadows,
// grass, water, night lamps. The drawing is done by a second program,
// tyra-pc-modernview, which shares a folder in memory with this class
// (vendor/tyra/pc/samples/modernview/modern_link.hpp): the scene goes out as
// files whenever it changes, the picture comes back as pixels.
//
// Linux only for now, and it never touches the project: what the build makes
// for a console is the same whether this is on or off.
class ModernView {
public:
    ModernView();
    ~ModernView();

    // The viewer beside the editor (or $TYRAX_MODERN_VIEWER); empty = this
    // editor came without one, and the switch is not offered.
    static std::string viewerPath();

    struct View {
        float eye[3], look[3];
        float fovY;  // radians
        int width, height;
        // The editor is in the background: the walking window gets the
        // graphics card to itself.
        bool rest = false;
    };
    // This frame's picture as a GL texture (bottom row first, like the
    // viewport's own), 0 while there is none yet. `objects` is what the
    // viewport draws, `hidden` runs parallel to it.
    uint32_t frame(const Project& p, const std::vector<SceneObject>& objects,
                   const std::vector<char>& hidden, const View& view);
    void stop();  // ends the viewer; the next frame() starts it again
    bool running() const;

    // A character in the scene, in a window of its own. Edits keep arriving.
    // The objects' blocks run in it as they are now, saved or not.
    bool walk(const Project& p, float x, float z, float yaw);
    bool walking();

    // Why there is no picture, in words for the user; empty = all is well.
    const std::string& problem() const { return problem_; }
    void retry() { problem_.clear(); }
    float cardMs() const;

    // The model's box in its own space; false = nothing to see (a marker).
    bool bounds(const SceneObject& o, float lo[3], float hi[3]) const;

    // Kept with the project in modern-look.txt; no such file = Classic. A
    // project that never left Classic gets no file.
    struct Look {
        // The project's engine: Classic (what every project was before, and
        // still is until someone chooses otherwise) or Modern, which offers
        // the modern look at all.
        bool modern = false;
        bool on = false;  // the viewport shows it now
        float hour = 15.0f;
        float water = -0.5f;  // height of the water, in world units
        float grass = 1.0f;   // 0..1
        // Classic: the PC game draws the scenes' bloom, grading and so on, as
        // the PS2 does. Off = as every PC game looked before 2.30.1.
        // vendor/tyra/pc/CMakeLists.txt reads the same line ("pceffects 1").
        bool pcEffects = false;
    };
    Look look;
    void loadLook(const std::string& projectDir);
    void saveLook(const std::string& projectDir) const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
    std::string problem_;
};

// The object's matrix as every renderer here builds it: scale, rotate X, Y, Z,
// move. Column-major.
void modernObjectMatrix(const SceneObject& o, float m[16]);
