#include "core/Mesh.h"
#include <cmath>

namespace r3d {
vec3 Mesh::faceNormal(size_t t) const {
  vec3 n = glm::cross(v(t, 1) - v(t, 0), v(t, 2) - v(t, 0));
  float l = glm::length(n);
  return l > 1e-20f ? n / l : vec3(0, 0, 1);
}
AABB Mesh::bbox() const {
  AABB b;
  for (auto& p : V) b.add(p);
  return b;
}
double Mesh::volume() const {
  double s = 0;
  for (size_t t = 0; t < triCount(); ++t) {
    dvec3 a = v(t, 0), b = v(t, 1), c = v(t, 2);
    s += glm::dot(a, glm::cross(b, c));
  }
  return s / 6.0;
}
double Mesh::area() const {
  double s = 0;
  for (size_t t = 0; t < triCount(); ++t) {
    dvec3 a = v(t, 0), b = v(t, 1), c = v(t, 2);
    s += glm::length(glm::cross(b - a, c - a));
  }
  return s * 0.5;
}
Mesh Mesh::transformed(const mat4& m) const {
  Mesh o;
  o.V.resize(V.size());
  for (size_t i = 0; i < V.size(); ++i) o.V[i] = vec3(m * glm::vec4(V[i], 1.0f));
  o.F = F;
  if (glm::determinant(mat3(m)) < 0)
    for (size_t t = 0; t < o.triCount(); ++t) std::swap(o.F[3 * t + 1], o.F[3 * t + 2]);
  return o;
}
mat4 frameZ(const vec3& o, const vec3& nIn) {
  vec3 n = glm::length(nIn) > 1e-12f ? glm::normalize(nIn) : vec3(0, 0, 1);
  vec3 ref = std::fabs(n.z) < 0.9f ? vec3(0, 0, 1) : vec3(1, 0, 0);
  vec3 x = glm::normalize(glm::cross(ref, n));
  vec3 y = glm::cross(n, x);
  mat4 m(1.0f);
  m[0] = glm::vec4(x, 0); m[1] = glm::vec4(y, 0); m[2] = glm::vec4(n, 0); m[3] = glm::vec4(o, 1);
  return m;
}
vec3 closestOnTri(const vec3& p, const vec3& a, const vec3& b, const vec3& c) {
  vec3 ab = b - a, ac = c - a, ap = p - a;
  float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return a;
  vec3 bp = p - b;
  float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return b;
  float vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
  vec3 cp = p - c;
  float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return c;
  float vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
  float va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
  float den = 1.0f / (va + vb + vc);
  return a + ab * (vb * den) + ac * (vc * den);
}
}  // namespace r3d
