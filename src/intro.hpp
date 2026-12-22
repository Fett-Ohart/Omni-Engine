#pragma once
// The editor's opening animation (docs/editor-theme.md, "The opening"): the
// Rune Paw Games paw stamps the screen and wakes its rune ring, the ring
// becomes the O of OMNI, then the credits. Drawn with ImGui's draw list from
// shapes and text, so it is sharp at any window size; nothing is decoded.
//
// Everything is a pure function of the time since the start, which is what
// lets TYRAX_INTRO_FRAMES write it out frame by frame.
#include <imgui.h>

namespace intro {

/** Adds the studio's lettering to the atlas. Call once, before the first frame. */
void loadFont(ImFontAtlas* atlas);

/** Starts it from the top. With `sound` it plays its sound on a thread of its
 * own: a machine whose audio is slow or stuck never holds up the window. */
void start(bool sound);

/** Until the last of it is gone. */
bool active();

/** The editor underneath is already showing through: draw it for real. */
bool leaving();

/** Fades out from here, picture and sound (any key or click). */
void skip();

/** Call right after ImGui::NewFrame(). While the opening covers the window it
 * takes the keyboard and mouse, so a key that skips it does nothing else. */
void takeInput();

/** Advances by `dt` seconds and draws over everything, `word` = the bold
 * interface face. `reveal` = the editor is drawn underneath, so the ground
 * fades too; without it the opening ends on the plain ground. */
void draw(float dt, ImFont* word, bool reveal);

inline constexpr float kSeconds = 7.0f;

}  // namespace intro
