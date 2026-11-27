#pragma once
#include <functional>
#include <unordered_map>
#include "core/Mesh.h"

namespace r3d {
struct Hit {
  float t = 1e30f;
  int tri = -1;
  vec3 p{0};
  vec3 n{0, 0, 1};
};

/// BVH de triângulos (SAH com caixas) para raios rápidos sobre a superfície.
class Bvh {
 public:
  void build(MeshPtr m);
  bool raycast(const vec3& o, const vec3& d, Hit& hit, float tmax = 1e30f) const;
  const MeshPtr& mesh() const { return m_; }
  bool empty() const { return nodes_.empty(); }

 private:
  struct Node { vec3 lo, hi; uint32_t start, count, right; };  // count==0 -> interno (filhos: idx+1, right)
  MeshPtr m_;
  std::vector<Node> nodes_;
  std::vector<uint32_t> tris_;
  uint32_t buildRec(std::vector<vec3>& cen, std::vector<AABB>& tb, uint32_t s, uint32_t e, int depth);
};

/// Grade espacial de vértices para consultas por raio (pincel, escultura).
class VertexGrid {
 public:
  void build(const std::vector<vec3>& V, float cell);
  void query(const std::vector<vec3>& V, const vec3& c, float r, const std::function<void(uint32_t, float)>& fn) const;
  float cell() const { return cell_; }

 private:
  float cell_ = 1;
  std::unordered_map<uint64_t, std::vector<uint32_t>> map_;
  static uint64_t key(int x, int y, int z) {
    return (uint64_t(uint32_t(x + 1048576) & 0x1fffff) << 42) | (uint64_t(uint32_t(y + 1048576) & 0x1fffff) << 21) |
           uint64_t(uint32_t(z + 1048576) & 0x1fffff);
  }
};
}  // namespace r3d
