#include "core/Sample.h"
#include "core/Bool.h"
#include "core/Prims.h"

namespace r3d {
Mesh sampleCharacter() {
  using namespace prims;
  auto T = [](vec3 p) { return glm::translate(mat4(1), p); };
  std::vector<Mesh> parts;
  parts.push_back(capsule(14, 30, glm::scale(T({0, 0, 75}), vec3(1, 0.72f, 1)), 64, 14));
  parts.push_back(sphere(12.5f, 64, 32, T({0, 0, 113})));
  parts.push_back(frustum(5, 5, 92, 104, 32));
  for (float s : {-1.0f, 1.0f}) {
    mat4 arm = T({s * 22, 0, 82}) * glm::rotate(mat4(1), glm::radians(s * 145.0f), vec3(0, 1, 0));
    parts.push_back(capsule(5, 30, arm, 40, 10));
    parts.push_back(capsule(6.5f, 40, T({s * 8, 0, 31}), 40, 10));
    parts.push_back(box(vec3(15, 26, 8), T({s * 8, 4, 4})));
  }
  std::vector<const Mesh*> lp;
  for (auto& p : parts) lp.push_back(&p);
  auto r = boolean::unionAll(lp);
  return r.mesh;
}
}  // namespace r3d
