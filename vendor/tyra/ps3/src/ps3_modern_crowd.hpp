/*
# TyraX PS3 target - many bodies moving at once (pc_modern_crowd.hpp): their
# joints are worked out by the SPUs while the picture is put together, or by the
# main processor on the spot. Only ps3_modern.cpp includes this.
# Licensed under Apache License 2.0
*/
#pragma once

// This picture's crowds. A skin from kCrowdFirst on is one of theirs.
constexpr int kCrowdFirst = 1 << 24;
using CrowdRows = float[Crowd::kJoints][12];
struct CrowdPart {
  u32 first, many;
  CrowdRows* rows;
};
std::vector<CrowdPart> crowdParts;
TyraPs3::Spu::Batch& crowdBatch() {
  static TyraPs3::Spu::Batch b;
  return b;
}

#ifdef TYRA_XBOX360
void poseJob(const TyraPs3::Spu::Job& job) {
  const auto* const a = job.a;
  auto* const bodies = reinterpret_cast<Crowd::Doing*>(a[3]);
  for (u32 b = 0; b < a[5]; b++) {
    Crowd::live(bodies[b], job.f[6], job.f[7]);
    Crowd::pose(*reinterpret_cast<const Crowd::Bones*>(a[0]), *reinterpret_cast<const Crowd::Move*>(a[1]), *reinterpret_cast<const Crowd::Move*>(a[2]), bodies[b], reinterpret_cast<CrowdRows*>(a[4])[b]);
  }
}
#endif
int addCrowd(const Crowd::Bones& bones, const Crowd::Move& one, const Crowd::Move& two, Crowd::Doing* bodies, int many, float dt, float faster) {
  namespace Spu = TyraPs3::Spu;
  u32 offset = 0;
  auto* const out = many > 0 ? static_cast<CrowdRows*>(TyraPs3::stream(static_cast<u32>(many) * sizeof(CrowdRows), &offset)) : nullptr;
  const u32 number = crowdParts.empty() ? 0 : crowdParts.back().first + crowdParts.back().many;
  const int first = kCrowdFirst + static_cast<int>(number) * Crowd::kJoints;
  if (!out) {
    for (int b = 0; b < many; b++) Crowd::live(bodies[b], dt, faster);
    return first;
  }
  crowdParts.push_back({number, static_cast<u32>(many), out});
  constexpr int kEach = OmniSpu::kBodiesAJob;
  if (!Spu::takes(OmniSpu::kBodies)) {
    for (int b = 0; b < many; b++) Crowd::live(bodies[b], dt, faster), Crowd::pose(bones, one, two, bodies[b], out[b]);
    return first;
  }
  std::vector<Crowd::Doing> before;
  if (proving()) before.assign(bodies, bodies + many);
  for (int b = 0; b < many; b += kEach) {
    Spu::Job& job = Spu::blank();
    job.a[0] = Spu::at(&bones), job.a[1] = Spu::at(&one), job.a[2] = Spu::at(&two), job.a[3] = Spu::at(bodies + b);
    job.a[4] = Spu::at(out + b), job.a[5] = static_cast<u32>(std::min(kEach, many - b));
    job.f[6] = dt, job.f[7] = faster;
    Spu::post(OmniSpu::kBodies, OmniSpu::kPose, crowdBatch());
  }
  if (proving()) {
    Spu::wait(crowdBatch());
    float most = 0;
    CrowdRows rows;
    for (int b = 0; b < many; b++) {
      Crowd::live(before[static_cast<size_t>(b)], dt, faster);
      Crowd::pose(bones, one, two, before[static_cast<size_t>(b)], rows);
      for (int k = 0; k < Crowd::kJoints * 12; k++) most = std::max(most, std::fabs(rows[k / 12][k % 12] - out[b][k / 12][k % 12]));
    }
    static int told = 0;
    if (told++ % 20 == 0) std::printf("TyraX PS3: SPU bodies: %d, largest difference %.6f\n", many, static_cast<double>(most));
  }
  return first;
}
/** A crowd's body into the vertex program. */
void giveCrowd(const VertexSide& v, int first) {
  const u32 body = static_cast<u32>(first - kCrowdFirst) / Crowd::kJoints;
  for (const CrowdPart& p : crowdParts)
    if (body >= p.first && body < p.first + p.many) v.set(v.joint, p.rows[body - p.first][0], Crowd::kJoints * 3);
}
