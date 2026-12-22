// -------------------------------------------------------------------------
// A map of boxes with lines between them: every box is a list of rows, and a
// row can lead to another box. Used for conversations and quests (story_ui.cpp,
// conversations_ui.cpp). It lays itself out, so there is nothing to tidy up:
// what comes later stands further right.
//
// Drag the ground to move, wheel to zoom, click a box to pick it, and pull a
// row's dot onto another box to lead it there. Every box is a widget named
// "box/<label>" and every dot "dot/<label>/<row>", for --ui-script.
// -------------------------------------------------------------------------
#pragma once

#include <string>
#include <vector>

#include <imgui.h>

namespace boxmap {

constexpr int kEnd = -1;      // it is over after this
constexpr int kNowhere = -2;  // the row leads nowhere, it is only read
constexpr int kLost = -3;     // it should lead somewhere that doesn't exist

struct Row {
    std::string text;
    int to = kNowhere;
    int tone = 0;            // 0 text, 1 quiet, 2 something happens, 3 what a player picks
    bool sometimes = false;  // only under a condition: a dashed line
};

struct Box {
    std::string label;  // unique
    std::string sub;    // small, on the right
    std::vector<Row> rows;
    int tone = 0;  // 0 plain, 1 where it begins, 2 a good end, 3 a bad end
    bool bad = false, hint = false;
};

struct State {
    ImVec2 pan{0, 0};
    float zoom = 1.0f;
    bool fit = true;   // put it in place with the next picture, big enough to read
    bool all = false;  // and all of it, however small
    int pullBox = -1, pullRow = -1;
    int shown = -1;  // the picked box when last looked at: a new one is brought into view
};

struct Result {
    int clicked = -1;                              // a box, or none
    int box = -1, row = -1, to = kNowhere;         // a row led somewhere else
};

// `size` in screen pixels. Box 0 is where it begins.
Result draw(const char* id, const std::vector<Box>& boxes, State& st, int selected, ImVec2 size);

}  // namespace boxmap
