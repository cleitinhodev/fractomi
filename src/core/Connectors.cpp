#include "core/Connectors.h"
#include <algorithm>
#include <cmath>
#include "core/Prims.h"

namespace r3d {
static float embed(const Connector& c) { return std::max(1.0f, c.size * 0.5f); }
static float profile(const Connector& c, float z) {
  float r = c.size * 0.5f;
  if (c.shape == ConnShape::Cone) {
    float e = embed(c), f = std::clamp((z + e) / (c.depth + e), 0.0f, 1.0f);
    return r + (r * 0.6f - r) * f;
  }
  return r;
}

Mesh connectorSolid(const Connector& c, float z0, float z1, float extra) {
  mat4 t = frameZ(c.p, glm::normalize(c.n));
  float r0 = profile(c, z0) + extra, r1 = profile(c, z1) + extra;
  constexpr float PI = 3.14159265358979f;
  switch (c.shape) {
    case ConnShape::Square: return prims::frustum(r0 * std::sqrt(2.0f), r1 * std::sqrt(2.0f), z0, z1, 4, t, PI / 4);
    case ConnShape::Hex: return prims::frustum(r0 / std::cos(PI / 6), r1 / std::cos(PI / 6), z0, z1, 6, t);
    default: return prims::frustum(r0, r1, z0, z1, 64, t);
  }
}

ConnResult applyConnectors(const Mesh& pin, const Mesh& hole, const std::vector<Connector>& list) {
  ConnResult r;
  std::vector<Mesh> pinSolids, holeSolids;
  std::vector<std::pair<const Mesh*, boolean::Op>> pinOps, holeOps;
  pinSolids.reserve(list.size() * 2);
  holeSolids.reserve(list.size() * 2);
  for (auto& c : list) {
    float e = embed(c);
    holeSolids.push_back(connectorSolid(c, -1.0f, c.depth + c.clearance, c.clearance));
    if (c.mode == ConnMode::Fixed) {
      pinSolids.push_back(connectorSolid(c, -e, c.depth, 0));
    } else {
      pinSolids.push_back(connectorSolid(c, -(c.depth + c.clearance), 1.0f, c.clearance));
      r.dowels.push_back(connectorSolid(c, -c.depth, c.depth, 0));
    }
  }
  for (size_t i = 0; i < list.size(); ++i) {
    pinOps.push_back({&pinSolids[i], list[i].mode == ConnMode::Fixed ? boolean::Op::Union : boolean::Op::Subtract});
    holeOps.push_back({&holeSolids[i], boolean::Op::Subtract});
  }
  auto a = boolean::runMany(pin, pinOps);
  if (!a.ok) { r.error = "peça do pino: " + a.error; return r; }
  auto b = boolean::runMany(hole, holeOps);
  if (!b.ok) { r.error = "peça do furo: " + b.error; return r; }
  r.pin = std::move(a.mesh);
  r.hole = std::move(b.mesh);
  r.ok = true;
  return r;
}

// ---------------------------------------------------------------- v3.1
mat4 ConnObj::frame() const {
  mat4 m(rot);
  m[3] = glm::vec4(pos, 1);
  return m;
}

ConnObj connectorAt(const vec3& p, const vec3& n, const ConnObj& proto) {
  ConnObj c = proto;
  mat4 f = frameZ(p, n);
  c.pos = p;
  c.rot = mat3(f);
  return c;
}

Mesh connObjMesh(const ConnObj& c, float off) {
  constexpr float PI = 3.14159265358979f;
  float rx = std::max(0.05f, c.sizeX * 0.5f) + off, ry = std::max(0.05f, c.sizeY * 0.5f) + off;
  float z0 = -std::max(0.0f, c.below) - off, z1 = std::max(0.0f, c.above) + off;
  if (z1 - z0 < 0.1f) z1 = z0 + 0.1f;
  mat4 T = c.frame() * glm::scale(mat4(1), vec3(rx, ry, 1));
  switch (c.shape) {
    case ConnShape::Square: return prims::frustum(std::sqrt(2.0f), std::sqrt(2.0f), z0, z1, 4, T, PI / 4);
    case ConnShape::Hex: return prims::frustum(1 / std::cos(PI / 6), 1 / std::cos(PI / 6), z0, z1, 6, T);
    case ConnShape::Cone: {
      float rt = (std::max(0.05f, c.sizeX * 0.5f) * std::clamp(c.taper, 0.05f, 1.0f) + off) / rx;
      return prims::frustum(1, rt, z0, z1, 64, T);
    }
    case ConnShape::Sphere: {
      float hz = (z1 - z0) * 0.5f;
      mat4 S = c.frame() * glm::translate(mat4(1), vec3(0, 0, (z0 + z1) * 0.5f)) * glm::scale(mat4(1), vec3(rx, ry, hz));
      return prims::sphere(1, 48, 24, S);
    }
    default: return prims::frustum(1, 1, z0, z1, 64, T);
  }
}

ConnApplyResult connApplyPair(const Mesh& a, const Mesh& b, const std::vector<ConnObj>& list, float clearance, bool loose) {
  ConnApplyResult r;
  if (list.empty()) { r.error = "nenhum encaixe"; return r; }
  std::vector<Mesh> solid, grown;
  for (auto& c : list) {
    solid.push_back(connObjMesh(c, 0));
    grown.push_back(connObjMesh(c, std::max(0.0f, clearance)));
  }
  std::vector<std::pair<const Mesh*, boolean::Op>> opsA, opsB;
  for (size_t i = 0; i < list.size(); ++i) {
    opsA.push_back({loose ? &grown[i] : &solid[i], loose ? boolean::Op::Subtract : boolean::Op::Union});
    opsB.push_back({&grown[i], boolean::Op::Subtract});
  }
  auto ra = boolean::runMany(a, opsA);
  if (!ra.ok) { r.error = "peça do pino: " + ra.error; return r; }
  auto rb = boolean::runMany(b, opsB);
  if (!rb.ok) { r.error = "peça encaixada: " + rb.error; return r; }
  r.a = std::move(ra.mesh);
  r.b = std::move(rb.mesh);
  if (loose) r.loose = std::move(solid);
  r.ok = true;
  return r;
}

boolean::Result connApplyFree(const Mesh& part, const std::vector<ConnObj>& list, bool subtract, float off) {
  boolean::Result r;
  if (list.empty()) { r.error = "nenhum encaixe"; return r; }
  std::vector<Mesh> ms;
  for (auto& c : list) ms.push_back(connObjMesh(c, subtract ? std::max(0.0f, off) : 0.0f));
  std::vector<std::pair<const Mesh*, boolean::Op>> ops;
  for (auto& m : ms) ops.push_back({&m, subtract ? boolean::Op::Subtract : boolean::Op::Union});
  return boolean::runMany(part, ops);
}
}  // namespace r3d
