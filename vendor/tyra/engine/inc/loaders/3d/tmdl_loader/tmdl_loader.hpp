/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Added by TyraX: loader for .tmdl binary static models.
*/

#pragma once

#include <memory>
#include <cstdio>
#include <string>
#include <vector>

#include "loaders/3d/obj_loader/lean_obj_loader.hpp"

namespace Tyra {

/**
 * Loader for the TyraX .tmdl format: a static model with everything the
 * ASCII .obj path used to work out on the EE at load time already resolved -
 * triangulation, flat normals, the V flip, material assignment (including a
 * per-object .mtl override), texture-atlas UV rects, bin-relative texture
 * paths, and optional distance LOD tiers. What is left here is a sequential
 * read plus a memcpy per part.
 *
 * Returns the same LeanObjMesh the .obj loader does, so the game builds its
 * geometry through one code path. Two differences the caller must know:
 * - textureName / reflTextureName are already **cwd-relative** ("models/x.png"),
 *   not relative to the model's directory - do not prepend a directory;
 * - materials may carry `lods`.
 *
 * Reads the whole file into memory first (fseek is unreliable over the PS2
 * host filesystem) and works on both host: and cdrom0: boot paths.
 *
 * Binary layout lives in the editor's src/tmdl.hpp (written by
 * templates::bakeStaticModels) - keep both sides in sync.
 */
class TmdlLoader {
 public:
  /**
   * @param relativePath path relative to the ELF cwd, e.g. "models/tree.tmdl"
   * @return parsed mesh, or nullptr when the file is missing/malformed
   */
  static std::unique_ptr<LeanObjMesh> load(const std::string& relativePath);

  /** Modified by TyraX: parse a .tmdl already in memory (see TmdlStream). */
  static std::unique_ptr<LeanObjMesh> parse(const std::vector<u8>& file,
                                            const std::string& relativePath);
};

/**
 * Modified by TyraX: a .tmdl read a slice at a time, so streaming a layer
 * never stalls a frame on the disc. A 1 MB prop is ~130 ms of reading in
 * PCSX2 (more on a real DVD); in one go that is one frozen frame, read in
 * slices it is a few milliseconds of every frame until it is in.
 *
 *   stream.open("models/bed.tmdl");
 *   each frame: if (stream.step(32 * 1024)) mesh = stream.finish();
 *
 * Plain fopen/fread, so it works on host:, cdrom0: and the PC build alike.
 */
class TmdlStream {
 public:
  ~TmdlStream() { close(); }
  /** Starts reading; false when the file cannot be opened. */
  bool open(const std::string& relativePath);
  /** Reads up to maxBytes more. True once the whole file is in (or failed). */
  bool step(size_t maxBytes);
  /** Parses what was read and resets the stream; nullptr on failure. */
  std::unique_ptr<LeanObjMesh> finish();
  bool isOpen() const { return file != nullptr || done; }
  const std::string& path() const { return relPath; }
  void close();

 private:
  FILE* file = nullptr;
  bool done = false;
  std::vector<u8> data;
  size_t used = 0;
  std::string relPath;
};

}  // namespace Tyra
