/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Added by TyraX: loader for .tmdl binary static models.
# Binary layout lives in the editor's src/tmdl.hpp (written by
# templates::bakeStaticModels) - keep both sides in sync.
*/

#include "loaders/3d/tmdl_loader/tmdl_loader.hpp"

#include <stdio.h>
#include <string.h>

#include "debug/debug.hpp"
#include "file/file_utils.hpp"
#include "platform/file_order.hpp"

namespace Tyra {

namespace {

// Corruption guards - a bad count must not turn into a huge allocation.
constexpr u32 kMaxParts = 256;
constexpr u32 kMaxVertices = 1u << 21;
constexpr u32 kMaxLods = 4;

/** Whole file read sequentially into memory (host fs fseek is unreliable). */
bool readWholeFile(const std::string& fullPath, std::vector<u8>& out) {
  FILE* f = fopen(fullPath.c_str(), "rb");
  if (!f) return false;
  out.clear();
  // Modified by TyraX: read straight into the buffer in big blocks - every
  // fread is one EE->IOP round trip, and 8 KB blocks made a 1 MB prop take
  // ~150 of them.
  constexpr size_t kBlock = 256 * 1024;
  size_t used = 0;
  for (;;) {
    out.resize(used + kBlock);
    const size_t got = fread(out.data() + used, 1, kBlock, f);
    used += got;
    if (got < kBlock) break;
  }
  out.resize(used);
  fclose(f);
  return !out.empty();
}

/** Bounds-checked sequential reader over the in-memory file. */
struct Reader {
  const u8* p;
  size_t left;

  bool bytes(void* dst, size_t n) {
    if (n > left) return false;
    memcpy(dst, p, n);
    p += n;
    left -= n;
    return true;
  }
  /** `count` floats or ints. */
  __attribute__((always_inline)) bool numbers(void* dst, size_t count) {
    const bool ok = bytes(dst, count * 4);
    if (ok) Platform::fromFile4(dst, count);
    return ok;
  }
  bool u32le(u32* dst) { return numbers(dst, 1); }
  bool f32le(float* dst) { return numbers(dst, 1); }
  bool fixedString(std::string* dst, size_t size) {
    if (size > left) return false;
    size_t len = 0;
    while (len < size && p[len]) ++len;
    dst->assign(reinterpret_cast<const char*>(p), len);
    p += size;
    left -= size;
    return true;
  }
};

/** vertexCount + interleaved vertices + the optional AO table. */
bool readMesh(Reader& in, std::vector<float>* verts, std::vector<u8>* ao) {
  u32 count = 0;
  if (!in.u32le(&count)) return false;
  if (count == 0 || count % 3 != 0 || count > kMaxVertices) return false;
  verts->resize((size_t)count * 8);
  if (!in.numbers(verts->data(), (size_t)count * 8)) return false;
  u32 aoCount = 0;
  if (!in.u32le(&aoCount)) return false;
  if (aoCount != 0 && aoCount != count) return false;  // partial = malformed
  ao->resize(aoCount);
  return aoCount == 0 || in.bytes(ao->data(), aoCount);
}

/**
 * The version-4 strip twin of readMesh. Same shape, but an EMPTY mesh is legal
 * (a part that did not strip smaller than its list writes 0) and the count is
 * NOT required to be a multiple of 3 as a whole - only each run is, and the
 * run length is the part's own stripRun. A strip of N vertices is N-2
 * triangles, so 3 is the minimum that draws anything.
 */
bool readStrip(Reader& in, u32 stripRun, std::vector<float>* verts,
               std::vector<u8>* ao) {
  u32 count = 0;
  if (!in.u32le(&count)) return false;
  verts->clear();
  ao->clear();
  if (count == 0) {
    u32 aoCount = 0;
    return in.u32le(&aoCount) && aoCount == 0;
  }
  if (count < 3 || count > kMaxVertices) return false;
  // Every run but the last is exactly stripRun vertices and the last one is a
  // multiple of 3 - the two invariants StaPipCore's package slicing and the
  // VU1 vertex loops depend on. Checked here rather than trusted, because the
  // failure mode of a bad run length is geometry spliced across a package
  // boundary rather than a crash.
  if (stripRun == 0 || stripRun % 3 != 0) return false;
  if (count % 3 != 0) return false;
  verts->resize((size_t)count * 8);
  if (!in.numbers(verts->data(), (size_t)count * 8)) return false;
  u32 aoCount = 0;
  if (!in.u32le(&aoCount)) return false;
  if (aoCount != 0 && aoCount != count) return false;
  ao->resize(aoCount);
  return aoCount == 0 || in.bytes(ao->data(), aoCount);
}

}  // namespace

std::unique_ptr<LeanObjMesh> TmdlLoader::load(const std::string& relativePath) {
  std::vector<u8> file;
  if (!readWholeFile(FileUtils::fromCwd(relativePath), file)) {
    TYRA_WARN("TmdlLoader: cannot read ", relativePath.c_str());
    return nullptr;
  }
  return parse(file, relativePath);
}

// Modified by TyraX: TmdlStream - the same read, a slice per call.
bool TmdlStream::open(const std::string& relativePath) {
  close();
  relPath = relativePath;
  file = fopen(FileUtils::fromCwd(relativePath).c_str(), "rb");
  return file != nullptr;
}

bool TmdlStream::step(size_t maxBytes) {
  if (done) return true;
  if (!file) return true;
  if (maxBytes == 0) maxBytes = 1;
  data.resize(used + maxBytes);
  const size_t got = fread(data.data() + used, 1, maxBytes, file);
  used += got;
  if (got < maxBytes) {
    data.resize(used);
    fclose(file);
    file = nullptr;
    done = true;
  }
  return done;
}

std::unique_ptr<LeanObjMesh> TmdlStream::finish() {
  std::unique_ptr<LeanObjMesh> mesh;
  if (done && !data.empty()) mesh = TmdlLoader::parse(data, relPath);
  else TYRA_WARN("TmdlStream: cannot read ", relPath.c_str());
  close();
  return mesh;
}

void TmdlStream::close() {
  if (file) fclose(file);
  file = nullptr;
  done = false;
  std::vector<u8>().swap(data);
  used = 0;
}

std::unique_ptr<LeanObjMesh> TmdlLoader::parse(const std::vector<u8>& file,
                                               const std::string& relativePath) {

  Reader in{file.data(), file.size()};
  char magic[4];
  u32 version = 0, partCount = 0;
  auto mesh = std::make_unique<LeanObjMesh>();
  if (!in.bytes(magic, 4) || memcmp(magic, "TMDL", 4) != 0 ||
      !in.u32le(&version) || version < 1 || version > 4) {
    TYRA_WARN("TmdlLoader: bad header in ", relativePath.c_str());
    return nullptr;
  }
  for (int c = 0; c < 3; c++)
    if (!in.f32le(&mesh->min[c])) return nullptr;
  for (int c = 0; c < 3; c++)
    if (!in.f32le(&mesh->max[c])) return nullptr;
  if (!in.u32le(&partCount) || partCount == 0 || partCount > kMaxParts) {
    TYRA_WARN("TmdlLoader: empty model ", relativePath.c_str());
    return nullptr;
  }

  mesh->materials.resize(partCount);
  for (u32 i = 0; i < partCount; i++) {
    LeanObjMaterial& mat = mesh->materials[i];
    u32 flags = 0, lodCount = 0;
    if (!in.fixedString(&mat.name, 32) ||
        !in.fixedString(&mat.textureName, 64) ||
        !in.fixedString(&mat.reflTextureName, 64) ||
        !in.numbers(mat.kd, sizeof(mat.kd) / 4)) {
      TYRA_WARN("TmdlLoader: malformed part in ", relativePath.c_str());
      return nullptr;
    }
    // Ke (emissive materials) arrived with version 2; a v1 file has no such
    // field and its parts stay matte, which is exactly what they were.
    if (version >= 2 && !in.numbers(mat.ke, sizeof(mat.ke) / 4)) {
      TYRA_WARN("TmdlLoader: malformed part in ", relativePath.c_str());
      return nullptr;
    }
    if (!in.f32le(&mat.reflStrength) || !in.u32le(&flags) ||
        !readMesh(in, &mat.vertices, &mat.vertexAo) ||
        !in.u32le(&lodCount) || lodCount > kMaxLods) {
      TYRA_WARN("TmdlLoader: malformed part in ", relativePath.c_str());
      return nullptr;
    }
    mat.reflRounded = (flags & 1) != 0;
    // Modified by TyraX: bits 1-2 = texture filter (0 smooth, 1 pixel,
    // 2 pixel close-up). Older files leave them 0, which is what they were.
    mat.textureFilter = (u8)((flags >> 1) & 3);
    // uvRect stays {0,0,1,1}: an atlas rect is already folded into the baked
    // UVs, so nothing downstream may multiply through it a second time.
    mat.lods.resize(lodCount);
    for (u32 l = 0; l < lodCount; l++) {
      if (!readMesh(in, &mat.lods[l].vertices, &mat.lods[l].vertexAo)) {
        TYRA_WARN("TmdlLoader: malformed lod in ", relativePath.c_str());
        return nullptr;
      }
    }
    // Triangle strips (version 4). A v3 file has none and every part renders
    // as the triangle list it always was.
    if (version >= 4) {
      if (!in.u32le(&mat.stripRun)) {
        TYRA_WARN("TmdlLoader: malformed strip header in ",
                  relativePath.c_str());
        return nullptr;
      }
      if (!readStrip(in, mat.stripRun, &mat.stripVertices,
                     &mat.stripVertexAo)) {
        TYRA_WARN("TmdlLoader: malformed strip in ", relativePath.c_str());
        return nullptr;
      }
      for (u32 l = 0; l < lodCount; l++) {
        if (!readStrip(in, mat.stripRun, &mat.lods[l].stripVertices,
                       &mat.lods[l].stripVertexAo)) {
          TYRA_WARN("TmdlLoader: malformed lod strip in ",
                    relativePath.c_str());
          return nullptr;
        }
      }
      // A run length with nothing to run over is meaningless; normalise it so
      // a consumer can test either field.
      if (mat.stripVertices.empty()) mat.stripRun = 0;
    }
  }
  // Shadow proxy (version 3). A v2 file ends here and casts from its full
  // mesh or boxes, as it always did.
  if (version >= 3) {
    u32 shadowCorners = 0;
    if (!in.u32le(&shadowCorners) || shadowCorners % 3 != 0 ||
        shadowCorners > kMaxVertices) {
      TYRA_WARN("TmdlLoader: malformed shadow proxy in ",
                relativePath.c_str());
      return nullptr;
    }
    mesh->shadowVertices.resize((size_t)shadowCorners * 3);
    if (shadowCorners &&
        !in.numbers(mesh->shadowVertices.data(), (size_t)shadowCorners * 3)) {
      TYRA_WARN("TmdlLoader: truncated shadow proxy in ",
                relativePath.c_str());
      return nullptr;
    }
  }
  return mesh;
}

}  // namespace Tyra
