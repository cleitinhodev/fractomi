#include "core/Bvh.h"
#include <algorithm>
#include <cmath>
#include "core/Parallel.h"

namespace r3d {

void Bvh::build(MeshPtr m) {
  m_ = std::move(m);
  nodes_.clear();
  tris_.clear();
  if (!m_ || m_->empty()) return;
  size_t T = m_->triCount();
  std::vector<vec3> cen(T);
  std::vector<AABB> tb(T);
  parallelFor(T, [&](size_t b, size_t e) {
    for (size_t t = b; t < e; ++t) {
      AABB bb;
      for (int k = 0; k < 3; ++k) bb.add(m_->v(t, k));
      tb[t] = bb;
      cen[t] = bb.center();
    }
  });
  tris_.resize(T);
  for (size_t i = 0; i < T; ++i) tris_[i] = (uint32_t)i;
  nodes_.reserve(T * 2 / 3 + 16);
  buildRec(cen, tb, 0, (uint32_t)T, 0);
}

uint32_t Bvh::buildRec(std::vector<vec3>& cen, std::vector<AABB>& tb, uint32_t s, uint32_t e, int depth) {
  uint32_t idx = (uint32_t)nodes_.size();
  nodes_.push_back({});
  AABB bb, cb;
  for (uint32_t i = s; i < e; ++i) { bb.merge(tb[tris_[i]]); cb.add(cen[tris_[i]]); }
  uint32_t n = e - s;
  if (n <= 4 || depth > 60) {
    nodes_[idx] = {bb.lo, bb.hi, s, n, 0};
    return idx;
  }
  vec3 ext = cb.size();
  int axis = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
  uint32_t mid = s + n / 2;
  if (ext[axis] <= 0) {
    // centróides iguais: divide ao meio
  } else {
    // SAH com 12 compartimentos
    const int B = 12;
    AABB bins[B];
    int cnt[B] = {0};
    float lo = cb.lo[axis], k = B / ext[axis] * 0.9999f;
    for (uint32_t i = s; i < e; ++i) {
      int b = std::min(B - 1, int((cen[tris_[i]][axis] - lo) * k));
      cnt[b]++;
      bins[b].merge(tb[tris_[i]]);
    }
    auto area = [](const AABB& a) { if (!a.valid()) return 0.0f; vec3 d = a.size(); return d.x * d.y + d.y * d.z + d.z * d.x; };
    float best = 1e30f;
    int bestB = -1;
    for (int sp = 1; sp < B; ++sp) {
      AABB l, r; int nl = 0, nr = 0;
      for (int i = 0; i < sp; ++i) { l.merge(bins[i]); nl += cnt[i]; }
      for (int i = sp; i < B; ++i) { r.merge(bins[i]); nr += cnt[i]; }
      if (!nl || !nr) continue;
      float c = area(l) * nl + area(r) * nr;
      if (c < best) { best = c; bestB = sp; }
    }
    if (bestB > 0) {
      float split = lo + bestB / k;
      auto it = std::partition(tris_.begin() + s, tris_.begin() + e, [&](uint32_t t) { return cen[t][axis] < split; });
      mid = uint32_t(it - tris_.begin());
      if (mid == s || mid == e) mid = s + n / 2;
    }
    if (mid == s + n / 2 && bestB <= 0) {
      std::nth_element(tris_.begin() + s, tris_.begin() + mid, tris_.begin() + e,
                       [&](uint32_t a, uint32_t b) { return cen[a][axis] < cen[b][axis]; });
    }
  }
  buildRec(cen, tb, s, mid, depth + 1);
  uint32_t r = buildRec(cen, tb, mid, e, depth + 1);
  nodes_[idx] = {bb.lo, bb.hi, 0, 0, r};
  return idx;
}

static inline bool slab(const vec3& lo, const vec3& hi, const vec3& o, const vec3& inv, float tmax, float& tn) {
  vec3 t0 = (lo - o) * inv, t1 = (hi - o) * inv;
  vec3 a = glm::min(t0, t1), b = glm::max(t0, t1);
  float n = std::max(std::max(a.x, a.y), std::max(a.z, 0.0f));
  float f = std::min(std::min(b.x, b.y), std::min(b.z, tmax));
  tn = n;
  return n <= f;
}

bool Bvh::raycast(const vec3& o, const vec3& d, Hit& hit, float tmax) const {
  if (nodes_.empty()) return false;
  vec3 inv(1.0f / (std::fabs(d.x) > 1e-12f ? d.x : 1e-12f), 1.0f / (std::fabs(d.y) > 1e-12f ? d.y : 1e-12f),
           1.0f / (std::fabs(d.z) > 1e-12f ? d.z : 1e-12f));
  uint32_t stack[128];
  int sp = 0;
  stack[sp++] = 0;
  float best = tmax;
  int bt = -1;
  const Mesh& m = *m_;
  while (sp) {
    const Node& nd = nodes_[stack[--sp]];
    float tn;
    if (!slab(nd.lo, nd.hi, o, inv, best, tn)) continue;
    if (nd.count) {
      for (uint32_t i = nd.start; i < nd.start + nd.count; ++i) {
        uint32_t t = tris_[i];
        const vec3 &a = m.v(t, 0), &b = m.v(t, 1), &c = m.v(t, 2);
        vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
        float det = glm::dot(e1, p);
        if (std::fabs(det) < 1e-20f) continue;
        float id = 1.0f / det;
        vec3 s = o - a;
        float u = glm::dot(s, p) * id;
        if (u < 0 || u > 1) continue;
        vec3 q = glm::cross(s, e1);
        float v = glm::dot(d, q) * id;
        if (v < 0 || u + v > 1) continue;
        float tt = glm::dot(e2, q) * id;
        if (tt > 0 && tt < best) { best = tt; bt = (int)t; }
      }
    } else {
      uint32_t l = uint32_t(&nd - nodes_.data()) + 1, r = nd.right;
      float tl, tr;
      bool hl = slab(nodes_[l].lo, nodes_[l].hi, o, inv, best, tl);
      bool hr = slab(nodes_[r].lo, nodes_[r].hi, o, inv, best, tr);
      if (hl && hr) {
        if (tl < tr) { stack[sp++] = r; stack[sp++] = l; }
        else { stack[sp++] = l; stack[sp++] = r; }
      } else if (hl) stack[sp++] = l;
      else if (hr) stack[sp++] = r;
      if (sp > 120) sp = 120;
    }
  }
  if (bt < 0) return false;
  hit.t = best;
  hit.tri = bt;
  hit.p = o + d * best;
  hit.n = m.faceNormal(bt);
  return true;
}

void VertexGrid::build(const std::vector<vec3>& V, float cell) {
  cell_ = std::max(cell, 1e-4f);
  map_.clear();
  map_.reserve(V.size() / 4 + 16);
  for (uint32_t i = 0; i < V.size(); ++i) {
    glm::ivec3 c = glm::ivec3(glm::floor(V[i] / cell_));
    map_[key(c.x, c.y, c.z)].push_back(i);
  }
}

void VertexGrid::query(const std::vector<vec3>& V, const vec3& c, float r, const std::function<void(uint32_t, float)>& fn) const {
  glm::ivec3 lo = glm::ivec3(glm::floor((c - vec3(r)) / cell_)), hi = glm::ivec3(glm::floor((c + vec3(r)) / cell_));
  float r2 = r * r;
  for (int x = lo.x; x <= hi.x; ++x)
    for (int y = lo.y; y <= hi.y; ++y)
      for (int z = lo.z; z <= hi.z; ++z) {
        auto it = map_.find(key(x, y, z));
        if (it == map_.end()) continue;
        for (uint32_t i : it->second) {
          vec3 d = V[i] - c;
          float d2 = glm::dot(d, d);
          if (d2 <= r2) fn(i, std::sqrt(d2));
        }
      }
}
}  // namespace r3d
