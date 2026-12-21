#pragma once
// The animated TyraX Omni boot logo (docs/loading-screens.md, "The TyraX
// logo"). Its flipbook and sound live in resources/boot-logo/ and are linked
// into the editor with .incbin (src/boot_logo.cpp). While a project keeps the
// TyraX logo on (ProjectSettings::showEngineLogo), refreshGenerated writes them
// into the project's res/ and codegen plays them as the first boot splash.
#include <string>

struct Project;

namespace bootlogo {

// Paths inside the project, as written; the generated SPLASHES row loads
// them from next to the ELF (hud/... and sfx/....adpcm).
inline constexpr const char* kAnimPath = "res/hud/tyrax-omni-logo.tflip";
inline constexpr const char* kSoundPath = "res/sfx/tyrax-omni-logo.wav";
inline constexpr const char* kAnimBin = "hud/tyrax-omni-logo.tflip";
inline constexpr const char* kSoundBin = "sfx/tyrax-omni-logo.adpcm";
// Card settings: 512x288 centred, 4.1 s with fades, on the logo's own
// background (#0B0B12), skippable like every splash.
inline constexpr float kSeconds = 4.1f;
inline constexpr float kFadeIn = 0.3f;
inline constexpr float kFadeOut = 0.5f;
inline constexpr float kBg[3] = {11.0f, 11.0f, 18.0f};

// Writes both files when their bytes differ (so builds stay incremental).
bool writeInto(const std::string& projectDir, std::string* err);
// With the logo off: removes the two files, but only while they still hold the
// editor's own bytes - a file the user replaced or edited is left alone.
void removeFrom(const std::string& projectDir);

}  // namespace bootlogo
