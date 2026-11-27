#include "core/MeshOps.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>
#include "core/Parallel.h"

namespace r3d {

Mesh weld(const std::vector<vec3>& V, const std::vector<uint32_t>& F) {
  Mesh out;
  if (V.empty()) return out;
  std::vector<uint32_t> order(V.size());
  std::iota(order.begin(), order.end(), 0u);
  auto less = [&](uint32_t a, uint32_t b) {
    const vec3 &p = V[a], &q = V[b];
    if (p.x != q.x) return p.x < q.x;
    if (p.y != q.y) return p.y < q.y;
    if (p.z != q.z) return p.z < q.z;
    return a < b;
  };
  std::sort(order.begin(), order.end(), less);
  std::vector<uint32_t> remap(V.size());
  // mantém a ordem da primeira ocorrência (índices estáveis)
  std::vector<uint32_t> rep(V.size());
  for (size_t i = 0; i < order.size();) {
    size_t j = i;
    uint32_t first = order[i];
    while (j < order.size() && V[order[j]] == V[first]) { rep[order[j]] = first; ++j; }
    i = j;
  }
  std::vector<int64_t> newId(V.size(), -1);
  for (size_t i = 0; i < V.size(); ++i) {
    uint32_t r = rep[i];
    if (newId[r] < 0) { newId[r] = (int64_t)out.V.size(); out.V.push_back(V[r]); }
    remap[i] = (uint32_t)newId[r];
  }
  if (F.empty()) {
    out.F.resize(V.size() / 3 * 3);
    for (size_t i = 0; i < out.F.size(); ++i) out.F[i] = remap[i];
  } else {
    out.F.resize(F.size());
    for (size_t i = 0; i < F.size(); ++i) out.F[i] = remap[F[i]];
  }
  return removeDegenerate(std::move(out));
}

Mesh weldTol(const Mesh& m, float tol) {
  struct H { size_t operator()(const glm::ivec3& k) const { return (size_t)k.x * 73856093u ^ (size_t)k.y * 19349663u ^ (size_t)k.z * 83492791u; } };
  std::unordered_map<glm::ivec3, uint32_t, H> map;
  map.reserve(m.V.size());
  Mesh o;
  std::vector<uint32_t> remap(m.V.size());
  float q = 1.0f / tol;
  for (size_t i = 0; i < m.V.size(); ++i) {
    const vec3& p = m.V[i];
    glm::ivec3 k((int)std::lround(p.x * q), (int)std::lround(p.y * q), (int)std::lround(p.z * q));
    auto it = map.find(k);
    if (it == map.end()) { it = map.emplace(k, (uint32_t)o.V.size()).first; o.V.push_back(p); }
    remap[i] = it->second;
  }
  o.F.resize(m.F.size());
  for (size_t i = 0; i < m.F.size(); ++i) o.F[i] = remap[m.F[i]];
  return removeDegenerate(std::move(o));
}

Mesh removeDegenerate(Mesh m, bool zeroArea) {
  size_t n = 0;
  for (size_t t = 0; t < m.triCount(); ++t) {
    uint32_t a = m.F[3 * t], b = m.F[3 * t + 1], c = m.F[3 * t + 2];
    if (a == b || b == c || a == c) continue;
    if (zeroArea && glm::length(glm::cross(m.V[b] - m.V[a], m.V[c] - m.V[a])) < 1e-12f) continue;
    m.F[n++] = a; m.F[n++] = b; m.F[n++] = c;
  }
  m.F.resize(n);
  return m;
}

Mesh compact(const std::vector<vec3>& V, const std::vector<uint32_t>& F) {
  Mesh o;
  std::vector<int64_t> remap(V.size(), -1);
  o.F.resize(F.size());
  for (size_t k = 0; k < F.size(); ++k) {
    uint32_t v = F[k];
    if (remap[v] < 0) { remap[v] = (int64_t)o.V.size(); o.V.push_back(V[v]); }
    o.F[k] = (uint32_t)remap[v];
  }
  return o;
}

Mesh concat(const std::vector<const Mesh*>& list) {
  Mesh o;
  for (auto* m : list) {
    uint32_t base = (uint32_t)o.V.size();
    o.V.insert(o.V.end(), m->V.begin(), m->V.end());
    for (uint32_t i : m->F) o.F.push_back(i + base);
  }
  return o;
}

std::vector<int32_t> twins(const Mesh& m) {
  size_t H = m.F.size();
  std::vector<std::pair<uint64_t, uint32_t>> e(H);
  parallelFor(m.triCount(), [&](size_t b, size_t en) {
    for (size_t t = b; t < en; ++t)
      for (int k = 0; k < 3; ++k) {
        uint32_t a = m.F[3 * t + k], c = m.F[3 * t + (k + 1) % 3];
        e[3 * t + k] = {ukey(a, c), uint32_t(3 * t + k)};
      }
  });
  std::sort(e.begin(), e.end());
  std::vector<int32_t> tw(H, -1);
  for (size_t i = 0; i < H;) {
    size_t j = i;
    while (j < H && e[j].first == e[i].first) ++j;
    size_t n = j - i;
    if (n == 2) {
      uint32_t h0 = e[i].second, h1 = e[i + 1].second;
      if (m.F[h0] != m.F[h1]) { tw[h0] = (int32_t)h1; tw[h1] = (int32_t)h0; }
      else { tw[h0] = tw[h1] = -2; }
    } else if (n > 2) {
      for (size_t k = i; k < j; ++k) tw[e[k].second] = -2;
    }
    i = j;
  }
  return tw;
}

static int ufFind(std::vector<int>& p, int x) {
  while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; }
  return x;
}

Report check(const Mesh& m) {
  Report r;
  r.tris = m.triCount();
  r.verts = m.vertCount();
  r.volume = m.volume();
  r.area = m.area();
  size_t H = m.F.size();
  std::vector<std::pair<uint64_t, uint32_t>> e(H);
  for (size_t t = 0; t < m.triCount(); ++t) {
    uint32_t a = m.F[3 * t], b = m.F[3 * t + 1], c = m.F[3 * t + 2];
    if (a == b || b == c || a == c || glm::length(glm::cross(m.V[b] - m.V[a], m.V[c] - m.V[a])) < 1e-14f) r.degenerate++;
    for (int k = 0; k < 3; ++k) {
      uint32_t x = m.F[3 * t + k], y = m.F[3 * t + (k + 1) % 3];
      e[3 * t + k] = {ukey(x, y), uint32_t(3 * t + k)};
    }
  }
  std::sort(e.begin(), e.end());
  // laços de borda
  std::unordered_map<uint32_t, int> bdeg;
  std::vector<int> par(m.vertCount());
  std::iota(par.begin(), par.end(), 0);
  for (size_t i = 0; i < H;) {
    size_t j = i;
    while (j < H && e[j].first == e[i].first) ++j;
    size_t n = j - i;
    uint32_t a = uint32_t(e[i].first >> 32), b = uint32_t(e[i].first & 0xffffffffu);
    if (n == 1) {
      r.boundaryEdges++;
      r.boundarySegs.push_back(m.V[a]); r.boundarySegs.push_back(m.V[b]);
      int ra = ufFind(par, a), rb = ufFind(par, b);
      if (ra != rb) par[ra] = rb;
      bdeg[a]++; bdeg[b]++;
    } else if (n > 2) {
      r.nonManifoldEdges++;
      r.badSegs.push_back(m.V[a]); r.badSegs.push_back(m.V[b]);
    } else if (m.F[e[i].second] == m.F[e[i + 1].second]) {
      r.flippedEdges++;
      r.badSegs.push_back(m.V[a]); r.badSegs.push_back(m.V[b]);
    }
    i = j;
  }
  std::unordered_map<int, bool> roots;
  for (auto& kv : bdeg) roots[ufFind(par, kv.first)] = true;
  r.holes = roots.size();
  r.components = components(m);
  r.watertight = r.tris > 0 && r.boundaryEdges == 0 && r.nonManifoldEdges == 0 && r.flippedEdges == 0;
  return r;
}

size_t components(const Mesh& m, std::vector<int>* compOfTri) {
  size_t T = m.triCount();
  std::vector<int> par(m.vertCount());
  std::iota(par.begin(), par.end(), 0);
  for (size_t t = 0; t < T; ++t)
    for (int k = 1; k < 3; ++k) {
      int a = ufFind(par, (int)m.F[3 * t]), b = ufFind(par, (int)m.F[3 * t + k]);
      if (a != b) par[a] = b;
    }
  std::unordered_map<int, int> id;
  if (compOfTri) compOfTri->resize(T);
  for (size_t t = 0; t < T; ++t) {
    int r = ufFind(par, (int)m.F[3 * t]);
    auto it = id.find(r);
    if (it == id.end()) it = id.emplace(r, (int)id.size()).first;
    if (compOfTri) (*compOfTri)[t] = it->second;
  }
  return id.size();
}

std::vector<Mesh> splitComponents(const Mesh& m) {
  std::vector<int> c;
  size_t n = components(m, &c);
  std::vector<std::vector<uint32_t>> F(n);
  for (size_t t = 0; t < m.triCount(); ++t)
    for (int k = 0; k < 3; ++k) F[c[t]].push_back(m.F[3 * t + k]);
  std::vector<Mesh> out;
  for (auto& f : F) out.push_back(compact(m.V, f));
  std::sort(out.begin(), out.end(), [](const Mesh& a, const Mesh& b) { return a.triCount() > b.triCount(); });
  return out;
}

std::vector<vec3> vertexNormals(const Mesh& m) {
  std::vector<vec3> n(m.vertCount(), vec3(0));
  for (size_t t = 0; t < m.triCount(); ++t) {
    vec3 fn = glm::cross(m.v(t, 1) - m.v(t, 0), m.v(t, 2) - m.v(t, 0));
    for (int k = 0; k < 3; ++k) n[m.F[3 * t + k]] += fn;
  }
  for (auto& x : n) { float l = glm::length(x); x = l > 1e-20f ? x / l : vec3(0, 0, 1); }
  return n;
}

float maxEdge(const Mesh& m) {
  float best = 0;
  for (size_t t = 0; t < m.triCount(); ++t)
    for (int k = 0; k < 3; ++k) best = std::max(best, glm::distance(m.v(t, k), m.v(t, (k + 1) % 3)));
  return best;
}

Mesh refineRegion(const Mesh& m, float maxLen, const std::function<bool(const vec3&, const vec3&)>& want, vec3 center,
                  float reach, size_t maxTris) {
  std::vector<vec3> V = m.V;
  std::vector<uint32_t> F = m.F;
  float L2 = maxLen * maxLen, R2 = reach * reach;
  std::vector<uint32_t> act;
  for (size_t t = 0; t < F.size() / 3; ++t) {
    bool in = reach >= 1e29f;
    for (int k = 0; k < 3 && !in; ++k) in = glm::dot(V[F[3 * t + k]] - center, V[F[3 * t + k]] - center) <= R2;
    if (in) act.push_back((uint32_t)t);
  }
  for (int pass = 0; pass < 60; ++pass) {
    std::unordered_map<uint64_t, uint32_t> he;
    he.reserve(act.size() * 3);
    for (uint32_t t : act)
      for (int k = 0; k < 3; ++k) he[ekey(F[3 * t + k], F[3 * t + (k + 1) % 3])] = 3 * t + k;
    struct C { float l2; uint32_t a, b; };
    std::vector<C> cand;
    for (auto& [key, h] : he) {
      uint32_t a = uint32_t(key >> 32), b = uint32_t(key & 0xffffffffu);
      if (a > b && he.count(ekey(b, a))) continue;
      float l2 = glm::dot(V[a] - V[b], V[a] - V[b]);
      if (l2 <= L2 || !want(V[a], V[b])) continue;
      cand.push_back({l2, a, b});
    }
    if (cand.empty() || F.size() / 3 > maxTris) break;
    std::sort(cand.begin(), cand.end(), [](const C& x, const C& y) { return x.l2 > y.l2; });
    std::unordered_map<uint32_t, bool> locked;
    for (auto& c : cand) {
      auto i1 = he.find(ekey(c.a, c.b)), i2 = he.find(ekey(c.b, c.a));
      int64_t h1 = i1 == he.end() ? -1 : i1->second, h2 = i2 == he.end() ? -1 : i2->second;
      if ((h1 >= 0 && locked.count(uint32_t(h1 / 3))) || (h2 >= 0 && locked.count(uint32_t(h2 / 3)))) continue;
      if (h1 >= 0) locked[uint32_t(h1 / 3)] = true;
      if (h2 >= 0) locked[uint32_t(h2 / 3)] = true;
      uint32_t mi = (uint32_t)V.size();
      V.push_back((V[c.a] + V[c.b]) * 0.5f);
      for (int64_t h : {h1, h2}) {
        if (h < 0) continue;
        size_t t = size_t(h / 3);
        int k = int(h % 3);
        uint32_t v0 = F[3 * t + k], v1 = F[3 * t + (k + 1) % 3], v2 = F[3 * t + (k + 2) % 3];
        F[3 * t] = v0; F[3 * t + 1] = mi; F[3 * t + 2] = v2;
        act.push_back(uint32_t(F.size() / 3));
        F.insert(F.end(), {mi, v1, v2});
      }
    }
  }
  Mesh o;
  o.V = std::move(V);
  o.F = std::move(F);
  return o;
}

static vec3 closestOnSeg(const vec3& p, const vec3& a, const vec3& b) {
  vec3 d = b - a;
  float l = glm::dot(d, d);
  float t = l > 0 ? glm::clamp(glm::dot(p - a, d) / l, 0.0f, 1.0f) : 0.0f;
  return a + d * t;
}

static float segSegDist(const vec3& p1, const vec3& q1, const vec3& p2, const vec3& q2) {
  // Ericson 5.1.9
  vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
  float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
  float s, t;
  if (a <= 1e-12f && e <= 1e-12f) return glm::distance(p1, p2);
  if (a <= 1e-12f) { s = 0; t = glm::clamp(f / e, 0.0f, 1.0f); }
  else {
    float c = glm::dot(d1, r);
    if (e <= 1e-12f) { t = 0; s = glm::clamp(-c / a, 0.0f, 1.0f); }
    else {
      float b = glm::dot(d1, d2), den = a * e - b * b;
      s = den != 0 ? glm::clamp((b * f - c * e) / den, 0.0f, 1.0f) : 0.0f;
      t = (b * s + f) / e;
      if (t < 0) { t = 0; s = glm::clamp(-c / a, 0.0f, 1.0f); }
      else if (t > 1) { t = 1; s = glm::clamp((b - c) / a, 0.0f, 1.0f); }
    }
  }
  return glm::distance(p1 + d1 * s, p2 + d2 * t);
}

float segDistToPolyline(const vec3& a, const vec3& b, const std::vector<vec3>& pts, bool closed) {
  float best = 1e30f;
  size_t n = pts.size(), segs = closed ? n : (n ? n - 1 : 0);
  for (size_t i = 0; i < segs; ++i) best = std::min(best, segSegDist(a, b, pts[i], pts[(i + 1) % n]));
  (void)closestOnSeg;
  return best;
}

int nearestTri(const Mesh& m, const vec3& p, float r) {
  int best = -1;
  float bd = 1e30f, r2 = r * r;
  for (size_t t = 0; t < m.triCount(); ++t) {
    const vec3& a = m.v(t, 0);
    if (r < 1e29f && glm::dot(a - p, a - p) > r2) continue;
    vec3 q = closestOnTri(p, a, m.v(t, 1), m.v(t, 2));
    float d = glm::dot(q - p, q - p);
    if (d < bd) { bd = d; best = (int)t; }
  }
  if (best < 0 && r < 1e29f) return nearestTri(m, p, 1e30f);
  return best;
}
}  // namespace r3d
