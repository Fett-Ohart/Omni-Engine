#pragma once

#include <string>
#include <vector>

// TyraX flipbooks (.tflip): the animated boot splashes' frames
// (docs/loading-screens.md, "Animated splashes"). A flipbook is a run of
// opaque 8-bit frames sharing ONE 256-colour palette, each frame stored as
// skip / literal / fill runs against the frame before it - the PS2-era way to
// ship a logo animation without a video decoder: a mostly still logo costs a
// few bytes per frame, and the EE decodes a frame with memcpy/memset.
//
// File layout (little endian):
//   0  "TFLB"            4  u16 version (1)
//   6  u16 width         8  u16 height      (power of two, 8..512)
//   10 u16 frame count   12 u16 fps * 100   14 u16 flags (0)
//   16 u32 palette offset (256 x r,g,b,a, PNG order, a = 255)
//   20 u32 frame table offset (count x u32 offset, u32 byte size)
//   24 u32 frame data offset  28 u32 reserved (0)
// A frame is a list of ops: one byte, 2 bits kind (0 skip, 1 literal, 2 fill,
// 3 end) and 6 bits count-1; a count field of 63 adds a following u16. A
// literal is followed by its bytes, a fill by its one index. Frame 0 is coded
// against an all-zero frame. The runtime reader is FlipPlayer in the
// generated game (src/game_templates.inc).
namespace flipbook {

struct Info {
    int width = 0, height = 0;  // texture size (power of two)
    int frames = 0;
    float fps = 30.0f;
    int srcWidth = 0, srcHeight = 0;  // the frames' own size (bake only)
};

// Every PNG of the numbered sequence `anyFrame` belongs to, in order:
// "intro_0007.png" -> intro_0000.png, intro_0001.png, ... (same prefix, same
// digit count, same folder). A file with no trailing number is a sequence of
// one.
std::vector<std::string> sequenceFrom(const std::string& anyFrame);

// Bakes `frames` (PNG paths, all the same size) into a flipbook at `outPath`.
// The frames are resized to the nearest power of two that fits 512 x 512
// (the GS's limit) - the splash draws them back at their own aspect - and
// share one median-cut palette with a 4x4 ordered dither (stable from frame to
// frame, so still areas stay still and cost nothing). Returns "" or an error.
std::string bake(const std::vector<std::string>& frames, float fps,
                 const std::string& outPath, Info* info = nullptr);

// Reads a flipbook's header. False = not a readable flipbook.
bool readInfo(const std::string& path, Info& out);

// Decodes frame `frame` (clamped; -1 = the last) to RGBA (width*height*4).
bool decodeRGBA(const std::string& path, int frame, std::vector<unsigned char>& rgba,
                Info& info);

}  // namespace flipbook
