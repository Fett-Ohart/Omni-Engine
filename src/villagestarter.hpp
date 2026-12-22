#pragma once

#include <string>

// tyrax-editor --new-village <name> <parentDir> <piecesDir>: a project with a
// small valley, village and river to edit in the modern look
// (docs/modern-view.md). `pieces` is a folder tyra-pc-makepieces filled.
// Returns what went wrong, or "".
std::string makeVillageProject(const std::string& name, const std::string& parentDir, const std::string& pieces);
