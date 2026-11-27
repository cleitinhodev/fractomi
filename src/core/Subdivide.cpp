#include "core/Subdivide.h"
#include <cmath>
#include "core/MeshOps.h"
#include "core/Parallel.h"

namespace r3d {
Mesh subdivide(const Mesh& m, bool smooth, float creaseDeg) {
  size_t nt = m.triCount(), nv = m.V.size();
  auto tw = twins(m);
  // índice de aresta por halfedge (cada par recebe um id)
  std::vector<int32_t> eid(nt * 3, -1);
  int32_t ne = 0;
  for (size_t h = 0; h < nt * 3; ++h) {
    if (eid[h] >= 0) continue;
    eid[h] = ne;
    if (tw[h] >= 0) eid[tw[h]] = ne;
    ne++;
  }
  std::vector<vec3> fn(nt);
  parallelFor(nt, [&](size_t b, size_t e) { for (size_t t = b; t < e; ++t) fn[t] = m.faceNormal(t); });
  float cosC = std::cos(glm::radians(creaseDeg));
  std::vector<uint8_t> sharp(ne, 0);
  std::vector<vec3> ep(ne);
  std::vector<uint32_t> ehe(ne);
  for (size_t h = 0; h < nt * 3; ++h) ehe[eid[h]] = (uint32_t)h;
  auto nextV = [&](size_t h) { return m.F[(h / 3) * 3 + (h % 3 + 1) % 3]; };
  auto oppV = [&](size_t h) { return m.F[(h / 3) * 3 + (h % 3 + 2) % 3]; };
  parallelFor((size_t)ne, [&](size_t b, size_t e) {
    for (size_t i = b; i < e; ++i) {
      size_t h = ehe[i];
      uint32_t a = m.F[h], c = nextV(h);
      int t2 = tw[h];
      bool s = t2 < 0 || glm::dot(fn[h / 3], fn[t2 / 3]) < cosC;
      sharp[i] = s;
      if (!smooth || s) ep[i] = (m.V[a] + m.V[c]) * 0.5f;
      else ep[i] = (m.V[a] + m.V[c]) * 0.375f + (m.V[oppV(h)] + m.V[oppV(t2)]) * 0.125f;
    }
  });
  std::vector<vec3> nvpos(m.V);
  if (smooth) {
    std::vector<vec3> sum(nv, vec3(0)), sharpSum(nv, vec3(0));
    std::vector<int> val(nv, 0), sc(nv, 0);
    for (int32_t i = 0; i < ne; ++i) {
      size_t h = ehe[i];
      uint32_t a = m.F[h], c = nextV(h);
      sum[a] += m.V[c]; sum[c] += m.V[a]; val[a]++; val[c]++;
      if (sharp[i]) { sharpSum[a] += m.V[c]; sharpSum[c] += m.V[a]; sc[a]++; sc[c]++; }
    }
    parallelFor(nv, [&](size_t b, size_t e) {
      for (size_t v = b; v < e; ++v) {
        if (sc[v] == 0 && val[v] >= 3) {
          float n = (float)val[v];
          float beta = n == 3 ? 3.0f / 16 : 3.0f / (8 * n);
          nvpos[v] = m.V[v] * (1 - n * beta) + sum[v] * beta;
        } else if (sc[v] == 2) {
          nvpos[v] = m.V[v] * 0.75f + sharpSum[v] * 0.125f;
        }
      }
    });
  }
  Mesh r;
  r.V = std::move(nvpos);
  r.V.insert(r.V.end(), ep.begin(), ep.end());
  r.F.resize(nt * 12);
  parallelFor(nt, [&](size_t b, size_t e) {
    for (size_t t = b; t < e; ++t) {
      uint32_t a = m.F[3 * t], bb = m.F[3 * t + 1], c = m.F[3 * t + 2];
      uint32_t ab = (uint32_t)nv + eid[3 * t], bc = (uint32_t)nv + eid[3 * t + 1], ca = (uint32_t)nv + eid[3 * t + 2];
      uint32_t* o = &r.F[12 * t];
      uint32_t q[12] = {a, ab, ca, ab, bb, bc, ca, bc, c, ab, bc, ca};
      std::copy(q, q + 12, o);
    }
  });
  return r;
}

Mesh refineUniform(const Mesh& m, float maxLen, size_t maxTris) {
  return refineRegion(m, maxLen, [](const vec3&, const vec3&) { return true; }, m.bbox().center(), 1e30f, maxTris);
}
}  // namespace r3d
