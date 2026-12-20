/*
# TyraX PC target - stands in for src/file/disc_map.cpp (docs/pc-target.md).
# A PC game reads its files straight from its folder: there is no PS2 disc
# path table to translate through.
# Licensed under Apache License 2.0
*/

#include "file/file_utils.hpp"

namespace Tyra {

bool FileUtils::installDiscMap() { return false; }
void FileUtils::prepareDiscMap() {}
// Room packs are a PS2 disc-seek fix: the PC reads loose files.
int FileUtils::discPackOpen(const std::string&) { return -1; }
int FileUtils::discPackPoll(int) { return -1; }
void FileUtils::discPackRelease(int) {}
std::string FileUtils::discPath(const std::string& path) { return path; }

}  // namespace Tyra
