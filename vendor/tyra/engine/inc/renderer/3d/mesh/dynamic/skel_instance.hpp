/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Added by TyraX: per-object skeletal playback; pose evaluation on
# the EE, vertex skinning on VU0 in macro mode.
# Modified by TyraX: terrain-aware whole-body pose and knee guidance.
*/

#pragma once

// Optional per-instance pose/skin timings; zero instructions in normal builds.
#ifndef TYRA_SKEL_PROFILE
#define TYRA_SKEL_PROFILE 0
#endif

#include <memory>
#include <vector>

#include "loaders/3d/tskl_loader/tskl_loader.hpp"
#include "./dynamic_mesh.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_skin_bag.hpp"

namespace Tyra {

/** One analytic two-bone target applied after clip sampling and crossfade,
 * before the matrix palette is built. All coordinates are model-local. */
struct SkelIkLeg {
  s32 hip = -1;
  s32 knee = -1;
  s32 ankle = -1;
  Vec4 target;
  float weight = 0.0F;
  // Model-space supporting-surface normal. Alignment is applied after the
  // analytic target solve, as a tilt from model +Y, so the clip keeps its yaw.
  Vec4 surfaceNormal = Vec4(0.0F, 1.0F, 0.0F, 0.0F);
  float alignWeight = 0.0F;
  float maxAlignRadians = 0.610865238F;  // 35 degrees
  // Optional model-space pole target.  The solver blends the authored bend
  // direction toward it instead of letting a nearly straight leg choose an
  // unstable side at touchdown.
  Vec4 bendHint = Vec4(0.0F, 0.0F, 0.0F, 0.0F);
  float bendHintWeight = 0.0F;
};

/** Optional post-animation pose adjustment. The generated game fills this
 * from terrain/collision probes; future learned controllers can feed the same
 * small contract without owning or duplicating the skeletal runtime. */
struct SkelPoseAdjust {
  s32 pelvis = -1;
  float pelvisY = 0.0F;
  Vec4 pelvisOffset = Vec4(0.0F, 0.0F, 0.0F, 0.0F);
  // Model-space pitch/roll applied to the pelvis subtree before the analytic
  // legs solve.  Re-solving the legs afterwards keeps planted feet planted.
  s32 body = -1;
  float bodyPitch = 0.0F;
  float bodyRoll = 0.0F;
  SkelIkLeg legs[2];
  u8 legCount = 0;

  bool active() const {
    if (pelvis >= 0 && (pelvisY != 0.0F || pelvisOffset.x != 0.0F ||
                        pelvisOffset.y != 0.0F || pelvisOffset.z != 0.0F))
      return true;
    if (body >= 0 && (bodyPitch != 0.0F || bodyRoll != 0.0F)) return true;
    for (u8 i = 0; i < legCount && i < 2; ++i)
      if (legs[i].weight > 0.0F || legs[i].alignWeight > 0.0F) return true;
    return false;
  }
};

/**
 * One scene object's view of a SkelModel: playback state (with crossfade),
 * per-frame pose evaluation (EE) and matrix-palette skinning (VU0 macro
 * mode - runs on COP2 next to the EE, no microprogram involved).
 *
 * The skinned result lives in an owned single-frame DynamicMesh whose
 * vertex/normal arrays are overwritten in place every update. Render the
 * arrays (mesh->materials[i]->frames[0]) through StaPip like any static
 * geometry: one vertex upload, no VU1 program swap, EE clipping - and use
 * advance()/ensurePose() to skip the pose+skin work for culled instances
 * (~0.9 ms per 1092-vert instance on real hardware; PCSX2's fast EE hides
 * it). DynamicPipeline rendering still works (one frame = verticesFrom ==
 * verticesTo, interpolation 0) but submits every vertex twice.
 */
class SkelInstance {
 public:
  explicit SkelInstance(const SkelModel* t_model);
  ~SkelInstance();

  const SkelModel* model;

  /** Single-frame output mesh (owned). Materials carry the part colors in
   * `ambient` and fresh ids - (re)link textures against these ids. */
  std::unique_ptr<DynamicMesh> mesh;

  /**
   * (Re)starts a clip from its first frame.
   * @param fadeSeconds > 0 crossfades from whatever pose is currently
   * showing (linear blend of local transforms, nlerp on rotations).
   */
  void play(u32 clip, bool loop, float fadeSeconds = 0.0F);

  /** Live loop-flag change without restarting (a finished one-shot resumes
   * wrapping on the next update, like DynamicMeshAnimation did). */
  void setLoop(bool loop) { cur.loop = loop; }

  /** Modified by TyraX: puts the current clip at `seconds` (wrapped into a
   * looping clip). Instances given bit-identical times share one skinned
   * mesh (poseEquals) - how a crowd of pedestrians walks in a few phase
   * groups instead of skinning everyone. */
  void setTime(float seconds);

  /** Modified by TyraX: frees this instance's own skin outputs (every part,
   * every level). For an instance that has been drawing another's shared
   * pose for a while: a crowd member that skinned itself once (a crossfade,
   * up close) would otherwise hold its buffers - ~0.4 MB at full detail -
   * for good. The next ensurePose allocates and skins again. */
  void trimOutputs();

  /** Added by TyraX: true while this instance holds EE skin outputs. */
  bool holdsOutputs() const;
  /** Added by TyraX: hands the EE skin outputs straight back to the heap (not
   * the pool). For a VU1-skinned character that fell back to the EE for a
   * while (docs/vu1-skinning.md): its VU1 path needs that memory for its
   * baked passes. */
  void releaseOutputs();

  /** Modified by TyraX: frees the buffers trimOutputs pooled (it keeps them
   * by size for the next instance, which stops a crowd fragmenting the
   * heap). Call on a scene change, when the old models' sizes are useless. */
  static void clearOutputPool();

  /**
   * Advances playback by dt seconds (scale dt for playback speed), then
   * evaluates the pose and skins into the mesh when anything changed.
   * dt = 0 holds the pose (still skins once after construction/play()).
   *
   * @returns true the frame the clip reaches its last frame: once for
   * one-shot clips, on every wrap for looping ones (the animFinished
   * contract of TyraX games).
   */
  bool update(float dt);

  /** Playback bookkeeping only - the expensive pose evaluation and skinning
   * are deferred until ensurePose(). For instances culled away from the
   * camera: time (and the animFinished contract) keeps running, the mesh
   * keeps its last skinned pose. Same return contract as update(). */
  bool advance(float dt);

  /** Evaluates the pose and skins into the mesh if playback moved since the
   * last skin (or the requested LOD differs from the last one skinned).
   * Call before reading the arrays of a visible instance.
   * @param lod 0 = full mesh; higher levels use the decimated variants
   * baked into the .tskl, clamped per part to what the file carries.
   * @returns true when the arrays were rewritten (bbox caches keyed on
   * the buffers should be invalidated), false when everything was current. */
  bool ensurePose(u8 lod = 0);

  /** LOD levels available (including the full mesh: always >= 1). Parts can
   * carry different chain lengths; this is the longest one - lodArrays()
   * clamps per part. */
  u8 lodCount() const { return maxLodLevels; }

  /** The level the out arrays currently hold (last ensurePose target). A
   * renderer throttling pose refreshes must still call ensurePose when the
   * wanted level differs - other levels' buffers hold older skins (or the
   * bind pose before their first ever skin). */
  u8 currentLod() const { return lastSkinnedLod; }

  /** The renderable arrays of one part at one LOD level (clamped to the
   * part's chain). Valid after the matching ensurePose(lod). */
  struct LodArrays {
    Vec4* vertices;
    Vec4* normals;
    Vec4* textureCoords;  // nullptr on untextured parts (shared, read-only)
    u32 count;
  };
  LodArrays lodArrays(size_t part, u8 lod);

  // ---- Added by TyraX: VU1 skinning (docs/vu1-skinning.md) ----------------
  // The pose is still evaluated here (the palette); the vertices are bent on
  // VU1 while they draw (StaPipBag::skin). Nothing per vertex runs on the EE.

  /** Can this model skin on VU1 (its palette fits VU1_SKIN_MAX_BONES)? */
  bool vu1Supported() const;

  /** One part at one LOD level for VU1: the BIND pose, one entry per corner
   * (shared by every instance of the model, built on first use), and the
   * weights/joints stream the skin step reads. */
  struct Vu1Arrays {
    Vec4* vertices;
    Vec4* normals;
    Vec4* textureCoords;  // nullptr on untextured parts
    const StaPipSkinVertex* stream;
    u32 count;
  };
  Vu1Arrays vu1Arrays(size_t part, u8 lod);

  /** Evaluates the pose (the palette) if playback moved, WITHOUT skinning
   * anything on the EE. A later ensurePose() still skins - the EE arrays
   * know they are behind. @returns true when the palette changed. */
  bool ensurePalette();

  /** The palette ensurePalette()/ensurePose() last built: bind space ->
   * model space, one matrix per slot, the slots the joints index. */
  const M4x4* paletteData() const { return palette.data(); }
  u32 paletteSize() const { return (u32)palette.size(); }

  /** Model-space boxes that hold part `part` at `lod` in the current
   * palette: one per VU1 package (StaPipSkinLayout::packageVerts corners -
   * the StaPipSkinBag::packageBounds layout, six floats a package) and their
   * union in `main`. Each package's bind-space box is carried through the
   * matrix of every bone that moves one of its corners, so they are
   * conservative. Recomputed only when the palette changed. */
  const float* vu1Bounds(size_t part, u8 lod, CoreBBox* main);

  /** Replaces the post-animation adjustment for the next pose evaluation.
   * Setting or clearing it invalidates the current skin even when playback is
   * paused, which is required for moving supports and editor scrubbing. */
  void setPoseAdjust(const SkelPoseAdjust& adjust);
  void clearPoseAdjust();

  /** Last evaluated model-local node transform before post-animation pose
   * adjustment. Null until the first pose has been evaluated. Contact policy
   * must see the authored clip moving away from a planted target; returning
   * the adjusted pose here creates a self-locking feedback loop. */
  const M4x4* nodeGlobal(s32 node) const;

  // Implementation detail, public only so the .cpp's file-local repack
  // helper can fill it: one part at one LOD level - bind-pose data repacked
  // into 16-byte-aligned qwords for the VU0 skinning loop (positions w = 1,
  // normals w = 0 so the translation column drops out; weights
  // pre-normalized to sum 1; joints re-sorted per vertex by descending
  // weight with the nonzero count in `influences`, so skinParts dispatches
  // to a blend of exactly 0, 1, 2 or 4 matrices), plus the uvs.
  //
  // Modified by TyraX: this is the SAME for every instance of a model, so it
  // is built once per model and shared (BindCache in the .cpp). It used to be
  // per instance - ~57 bytes a vertex per LOD level, ~1.1 MB for a 4400-
  // triangle generated character - and a crowd of eighteen of them ran the
  // EE out of its 32 MB before the first frame.
  struct PartBind {
    std::vector<Vec4> bindPositions, bindNormals, skinWeights;
    std::vector<u8> sortedJoints, influences;
    std::vector<u32> skinSource;  // first identical corner, always <= this corner
    std::vector<Vec4> uvs;        // packed texture coords (static)
    u32 count = 0;
    // Added by TyraX: the VU1 form (vu1Arrays), built on first use - per
    // corner, because VU1 reads a package as plain arrays.
    struct Vu1 {
      std::vector<Vec4> positions, normals;
      std::vector<StaPipSkinVertex> stream;
      // per package: the bones that move its corners, each with the
      // package's bind-space box (min xyz, max xyz) - vu1Bounds
      std::vector<u32> pkgFirst;  // packages + 1 offsets into pkgSlot/pkgBox
      std::vector<u8> pkgSlot;
      std::vector<float> pkgBox;
    };
    mutable std::shared_ptr<Vu1> vu1;
  };
  // Per instance, per part, per level: the skin output. Allocated the first
  // time this instance skins at this level (ensurePose) - an instance that
  // only ever follows another's pose (poseEquals) or only renders far away
  // never pays for the levels it does not draw.
  struct PartLod {
    const PartBind* bind = nullptr;
    std::vector<Vec4> ownVertices, ownNormals;
    Vec4* outV = nullptr;   // skin destination (empty until first skinned)
    Vec4* outN = nullptr;
    const Vec4* uvPtr = nullptr;  // the shared uvs, nullptr on untextured parts
    u32 count = 0;
    // Added by TyraX: VU1 skinning - this instance's posed package boxes
    std::vector<float> vu1Boxes;
    CoreBBox vu1Main;
    u32 vu1Stamp = 0;  // paletteStamp they were built for (0 = never)
  };

  /** True when both instances strike the identical pose this frame (same
   * model, same clip at the same time, no crossfade in flight) - their
   * skinned meshes are interchangeable, so a renderer can skin one and draw
   * it for every instance in the group (with per-instance matrix/color).
   * Instances autoplaying the same clip from scene load stay equal forever;
   * a scripted play()/speed change simply splits the group. */
  bool poseEquals(const SkelInstance& other) const {
    return !poseAdjust.active() && !other.poseAdjust.active() &&
           model == other.model && cur.clip == other.cur.clip &&
           cur.time == other.cur.time && fadeT >= 1.0F && other.fadeT >= 1.0F &&
           overrideCount == 0 && other.overrideCount == 0 &&
           partSkipped == other.partSkipped;
  }

  /**
   * Modified by TyraX: a part that is not drawn (a creator option the
   * character is not wearing) is not skinned either - its arrays keep their
   * last skin. Turning a part back on re-skins on the next ensurePose().
   * Instances skipping different parts never share a pose.
   */
  void setPartSkipped(u32 part, bool skip);

  /**
   * Modified by TyraX: a procedural layer over the clip - a node's local
   * rotation becomes clip rotation * q (q in the node's own animated frame;
   * x, y, z, w). What a face is made of: blinking lids, eyes and a head
   * that follow the player, a jaw that talks, spring bones. Marks the pose
   * dirty; an instance carrying overrides never shares its pose.
   * `replace`: the local rotation is q alone - the clip's rotation of that
   * node is dropped (spring bones: a generated clip carries the panel's
   * leg-driven swing, which the spring recomputes up close).
   */
  void setRotationOverride(u32 node, const float q[4], bool replace = false);

  /** Drops every override (a far instance goes back to sharing its pose). */
  void clearRotationOverrides();

  u32 rotationOverrideCount() const { return overrideCount; }

  /** The node's global (model-space) matrix as of the last evaluated pose -
   * one frame old when read before ensurePose(). Column-major. */
  const M4x4& nodeGlobal(u32 node) const { return globals[node]; }

 private:
  struct Layer {
    s32 clip = -1;
    float time = 0.0F;
    bool loop = false;
    std::vector<u32> cursors;  // per-channel last key index (times ascend)
  };

#if TYRA_SKEL_PROFILE
  u32 profileCount = 0, profilePose = 0, profileSkin = 0;
#endif
  Layer cur, prev;                // prev is only alive during a crossfade
  float fadeDuration = 0.0F;
  float fadeT = 1.0F;             // 0 = all prev, 1 = all cur (fade done)
  bool poseDirty = true;          // initial pose not yet skinned
  bool oneShotDone = false;
  u8 lastSkinnedLod = 0;          // which level the out arrays hold
  u32 overrideCount = 0;          // nodes with a live rotation override
  std::vector<float> overrideRot;   // nodes * 4 (x, y, z, w)
  std::vector<u8> overrideOn;       // per node: 1 = clip * q, 2 = q alone (replace)
  std::vector<u8> partSkipped;      // per part (empty = none skipped)
  u8 maxLodLevels = 1;            // longest per-part chain incl. the base
  bool poseReady = false;
  bool skinStale = false;  // Added by TyraX: palette newer than the EE skin
  u32 paletteStamp = 1;    // Added by TyraX: bumped by every evalPose
  SkelPoseAdjust poseAdjust;

  // scratch buffers, sized once in the constructor
  std::vector<float> localsCur, localsPrev;  // nodes * 10: t[3] r[4] s[3]
  std::vector<u8> animatedCur, animatedPrev; // node had a channel this pose
  std::vector<M4x4> globals;                 // adjusted, per node
  std::vector<M4x4> sampledGlobals;          // pre-adjust, per node
  std::vector<M4x4> palette;                 // per palette slot

  std::vector<std::vector<PartLod>> partLods;  // [part][lod]
  std::shared_ptr<const SkelBindCache> binds;  // the model's (SkelModel::bindCache)

  void advanceLayer(Layer& layer, float dt);
  void evalLocals(Layer& layer, std::vector<float>& locals,
                  std::vector<u8>& animated);
  void evalPose();
  void applyPoseAdjust();
  void skinParts(u8 lod);
};

/** Modified by TyraX: a model's skinning bind data, shared by its instances
 * (see SkelInstance::PartBind). */
struct SkelBindCache {
  std::vector<std::vector<SkelInstance::PartBind>> parts;  // [part][lod]
};

}  // namespace Tyra
