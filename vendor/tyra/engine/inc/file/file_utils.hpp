/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Wellington Carvalho <wellcoj@gmail.com>
*/

#pragma once

#include <string>
#include <limits.h>
#include <syslimits.h>

namespace Tyra {

class FileUtils {
 public:
  FileUtils();
  ~FileUtils();

  /**
   * Get current working directory.
   * Example: "host:" or "mass:"
   */
  static std::string getCwd();

  /**
   * Add current working directory prefix to path
   * Example: "host:..." or "mass:..."
   */
  static std::string fromCwd(const std::string& relativePath);
  static std::string fromCwd(const char* relativePath);

  /**
   * Disc map (src/file/disc_map.cpp): an exported ISO stores bin/ files under
   * short generated names, listed in TYRAFS.MAP. discPath() turns a cdrom0:
   * path written with bin/ names into the one on the disc (other devices are
   * returned unchanged). installDiscMap() hooks libcglue's open/stat so EVERY
   * open translates; it returns false where the SDK has no such hook, and
   * fromCwd then translates its own result instead. prepareDiscMap() (called
   * by Engine::initAll before any other thread exists) installs the hook and
   * reads the map when the game booted from cdrom0:, so no thread ever sees
   * a half-read map.
   */
  static std::string discPath(const std::string& path);
  static bool installDiscMap();
  static void prepareDiscMap();

  /**
   * Room packs (disc boots only; docs/disc-image.md "Room packs"): one file
   * per streaming layer holding everything the layer opens. discPackOpen()
   * queues a background read of `binRelPath` and returns an id, or -1 when
   * there is nothing to do (not a disc boot, no such pack, no free slot) -
   * the caller then just opens files as usual. discPackPoll(): 0 = still
   * reading, 1 = ready (opens of its files are now served from RAM),
   * -1 = failed/gone. discPackRelease() frees it once its open files close.
   */
  static int discPackOpen(const std::string& binRelPath);
  static int discPackPoll(int id);
  static void discPackRelease(int id);

  static std::string getFilenameFromPath(const std::string& path);
  static std::string getPathFromFilename(const std::string& path);
  static std::string getFilenameWithoutExtension(const std::string& filename);
  static std::string getExtensionOfFilename(const std::string& filename);

  const char* getElfName() const { return elfName; };
  const char* getElfPath() const { return elfPath; };

 private:
  // Argv name+path & just path
  char cwd[NAME_MAX];
  char elfName[NAME_MAX];
  char elfPath[NAME_MAX - 14];

  void setPathInfo(const char* path);
};

}  // namespace Tyra
