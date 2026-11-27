#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace r3d {
using vec2 = glm::vec2;
using vec3 = glm::vec3;
using dvec3 = glm::dvec3;
using mat3 = glm::mat3;
using mat4 = glm::mat4;

struct AABB {
  vec3 lo{1e30f}, hi{-1e30f};
  void add(const vec3& p) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
  void merge(const AABB& o) { if (o.valid()) { add(o.lo); add(o.hi); } }
  bool valid() const { return lo.x <= hi.x; }
  vec3 center() const { return valid() ? (lo + hi) * 0.5f : vec3(0); }
  vec3 size() const { return valid() ? hi - lo : vec3(0); }
  float diag() const { return glm::length(size()); }
};

/// Malha triangular indexada (CCW = face externa). Unidades: mm, Z para cima.
struct Mesh {
  std::vector<vec3> V;
  std::vector<uint32_t> F;
  size_t triCount() const { return F.size() / 3; }
  size_t vertCount() const { return V.size(); }
  bool empty() const { return F.empty(); }
  const vec3& v(size_t t, int k) const { return V[F[3 * t + k]]; }
  vec3 faceNormal(size_t t) const;
  vec3 faceCenter(size_t t) const { return (v(t, 0) + v(t, 1) + v(t, 2)) / 3.0f; }
  AABB bbox() const;
  double volume() const;
  double area() const;
  Mesh transformed(const mat4& m) const;
};
using MeshPtr = std::shared_ptr<const Mesh>;
inline MeshPtr share(Mesh m) { return std::make_shared<const Mesh>(std::move(m)); }

/// Base ortonormal com Z = n, origem o
mat4 frameZ(const vec3& o, const vec3& n);
vec3 closestOnTri(const vec3& p, const vec3& a, const vec3& b, const vec3& c);
}  // namespace r3d
