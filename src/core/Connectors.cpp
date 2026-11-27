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
}  // namespace r3d
