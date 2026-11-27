#include "core/Cuts.h"
#include "core/Prims.h"

namespace r3d::cuts {
boolean::SplitResult planeCut(const Mesh& m, const Plane& p) {
  if (!p.bent()) {
    vec3 n = p.normal();
    return boolean::splitByPlane(m, n, glm::dot(n, p.origin()));
  }
  float ext = std::max(m.bbox().diag() * 2.0f, std::max(p.w, p.h)) + 10.0f;
  Mesh slab = prims::bentSlab(p.w, p.h, p.bendX, p.bendY, ext, p.xform, 72);
  return boolean::split(m, slab);
}

Mesh circularCutter(Circle kind, const mat4& xform, float radius, float depth, int seg) {
  if (kind == Circle::Sphere) return prims::sphere(radius, seg, seg / 2, xform);
  return prims::frustum(radius, radius, 0.0f, depth, seg, xform);
}

boolean::SplitResult circularCut(const Mesh& m, Circle kind, const mat4& xform, float radius, float depth) {
  return boolean::split(m, circularCutter(kind, xform, radius, depth));
}
}  // namespace r3d::cuts
