#include <manifold/polygon.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>
#include "core/MeshOps.h"

namespace r3d {

static int ufFind(std::vector<int>& p, int x) {
  while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; }
  return x;
}

Mesh fixOrientation(const Mesh& in, int* flippedOut) {
  Mesh m = in;
  size_t T = m.triCount();
  std::unordered_map<uint64_t, std::vector<uint32_t>> edgeFaces;
  edgeFaces.reserve(T * 2);
  for (size_t t = 0; t < T; ++t)
    for (int k = 0; k < 3; ++k) edgeFaces[ukey(m.F[3 * t + k], m.F[3 * t + (k + 1) % 3])].push_back((uint32_t)t);
  auto hasDir = [&](size_t t, uint32_t a, uint32_t b) {
    for (int k = 0; k < 3; ++k)
      if (m.F[3 * t + k] == a && m.F[3 * t + (k + 1) % 3] == b) return true;
    return false;
  };
  std::vector<char> seen(T, 0);
  std::vector<int> comp(T, -1);
  std::vector<char> fb(T, 0);
  int nc = 0;
  for (size_t s = 0; s < T; ++s) {
    if (seen[s]) continue;
    std::vector<uint32_t> stack{(uint32_t)s};
    seen[s] = 1;
    while (!stack.empty()) {
      uint32_t t = stack.back(); stack.pop_back();
      comp[t] = nc;
      for (int k = 0; k < 3; ++k) {
        uint32_t a = m.F[3 * t + k], b = m.F[3 * t + (k + 1) % 3];
        auto& fs = edgeFaces[ukey(a, b)];
        if (fs.size() != 2) continue;
        uint32_t o = fs[0] == t ? fs[1] : fs[0];
        if (seen[o]) continue;
        if (hasDir(o, a, b)) { std::swap(m.F[3 * o + 1], m.F[3 * o + 2]); fb[o] ^= 1; }
        seen[o] = 1;
        stack.push_back(o);
      }
    }
    nc++;
  }
  // volume positivo por componente
  std::vector<double> vol(nc, 0.0);
  for (size_t t = 0; t < T; ++t) {
    dvec3 a = m.v(t, 0), b = m.v(t, 1), c = m.v(t, 2);
    vol[comp[t]] += glm::dot(a, glm::cross(b, c));
  }
  for (size_t t = 0; t < T; ++t)
    if (vol[comp[t]] < 0) { std::swap(m.F[3 * t + 1], m.F[3 * t + 2]); fb[t] ^= 1; }
  // conta só o que realmente mudou (o menor conjunto por componente)
  std::vector<int> cf(nc, 0), cn(nc, 0);
  for (size_t t = 0; t < T; ++t) { cn[comp[t]]++; cf[comp[t]] += fb[t]; }
  int flipped = 0;
  for (int c = 0; c < nc; ++c) flipped += cf[c];
  if (flippedOut) *flippedOut = flipped;
  return m;
}

/// Triangula um laço fechado (índices em V); triângulos seguem o sentido do laço.
static bool triangulateLoop(std::vector<vec3>& V, const std::vector<uint32_t>& loop, std::vector<uint32_t>& out) {
  size_t K = loop.size();
  if (K < 3) return false;
  if (K == 3) { out.insert(out.end(), {loop[0], loop[1], loop[2]}); return true; }
  dvec3 n(0), c(0);
  for (size_t i = 0; i < K; ++i) {
    dvec3 p = V[loop[i]], q = V[loop[(i + 1) % K]];
    n += dvec3((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y));
    c += p;
  }
  c /= double(K);
  if (glm::length(n) < 1e-18) n = dvec3(0, 0, 1);
  mat4 fr = frameZ(vec3(c), vec3(glm::normalize(n)));
  mat4 inv = glm::inverse(fr);
  manifold::PolygonsIdx polys(1);
  for (size_t i = 0; i < K; ++i) {
    vec3 l = vec3(inv * glm::vec4(V[loop[i]], 1));
    polys[0].push_back({manifold::vec2(l.x, l.y), int(i)});
  }
  std::vector<manifold::ivec3> tris;
  try { tris = manifold::TriangulateIdx(polys); } catch (...) { tris.clear(); }
  if (tris.size() == K - 2) {
    for (auto& t : tris) out.insert(out.end(), {loop[t[0]], loop[t[1]], loop[t[2]]});
    return true;
  }
  // leque a partir do centro
  uint32_t ci = (uint32_t)V.size();
  V.push_back(vec3(c));
  for (size_t i = 0; i < K; ++i) out.insert(out.end(), {loop[i], loop[(i + 1) % K], ci});
  return true;
}

Mesh fillHoles(const Mesh& in, int* filled) {
  Mesh m = in;
  auto tw = twins(m);
  std::unordered_multimap<uint32_t, uint32_t> nxt;  // borda do buraco: b -> a
  for (size_t h = 0; h < m.F.size(); ++h) {
    if (tw[h] != -1) continue;
    uint32_t a = m.F[h], b = m.F[(h / 3) * 3 + (h % 3 + 1) % 3];
    nxt.emplace(b, a);
  }
  int n = 0;
  while (!nxt.empty()) {
    auto it = nxt.begin();
    uint32_t start = it->first;
    std::vector<uint32_t> loop{start};
    uint32_t cur = it->second;
    nxt.erase(it);
    bool ok = true;
    while (cur != start) {
      loop.push_back(cur);
      auto j = nxt.find(cur);
      if (j == nxt.end()) { ok = false; break; }
      uint32_t nx = j->second;
      nxt.erase(j);
      cur = nx;
      if (loop.size() > m.V.size() + 2) { ok = false; break; }
    }
    if (!ok || loop.size() < 3) continue;
    if (triangulateLoop(m.V, loop, m.F)) n++;
  }
  if (filled) *filled = n;
  return m;
}

Mesh splitNonManifold(const Mesh& m, int* fixedEdges) {
  size_t H = m.F.size();
  std::vector<std::pair<uint64_t, uint32_t>> e(H);
  for (size_t h = 0; h < H; ++h) {
    uint32_t a = m.F[h], b = m.F[(h / 3) * 3 + (h % 3 + 1) % 3];
    e[h] = {ukey(a, b), (uint32_t)h};
  }
  std::sort(e.begin(), e.end());
  std::vector<int64_t> mate(H, -1);
  int fixedN = 0;
  for (size_t i = 0; i < H;) {
    size_t j = i;
    while (j < H && e[j].first == e[i].first) ++j;
    size_t n = j - i;
    if (n == 2) {
      mate[e[i].second] = e[i + 1].second;
      mate[e[i + 1].second] = e[i].second;
    } else if (n > 2) {
      fixedN++;
      uint32_t a = uint32_t(e[i].first >> 32), b = uint32_t(e[i].first & 0xffffffffu);
      vec3 pa = m.V[a], ax = m.V[b] - pa;
      float al = glm::length(ax);
      if (al > 0) ax /= al;
      struct F { double th; int s; uint32_t h; };
      std::vector<F> fs;
      vec3 u0(0);
      for (size_t k = i; k < j; ++k) {
        uint32_t h = e[k].second;
        size_t t = h / 3;
        uint32_t c = 0;
        for (int q = 0; q < 3; ++q)
          if (m.F[3 * t + q] != a && m.F[3 * t + q] != b) c = m.F[3 * t + q];
        vec3 w = m.V[c] - pa;
        w -= ax * glm::dot(w, ax);
        if (k == i) u0 = glm::length(w) > 0 ? glm::normalize(w) : vec3(1, 0, 0);
        double th = std::atan2((double)glm::dot(glm::cross(u0, w), ax), (double)glm::dot(u0, w));
        int s = (m.F[h] == a) ? 1 : -1;  // a->b = +1
        fs.push_back({th, s, h});
      }
      std::sort(fs.begin(), fs.end(), [](const F& x, const F& y) { return x.th < y.th || (x.th == y.th && x.s > y.s); });
      size_t K = fs.size();
      std::vector<char> used(K, 0);
      for (size_t q = 0; q < K; ++q) {
        size_t r = (q + 1) % K;
        if (used[q] || used[r]) continue;
        if (fs[q].s == -1 && fs[r].s == 1) {
          mate[fs[q].h] = fs[r].h; mate[fs[r].h] = fs[q].h;
          used[q] = used[r] = 1;
        }
      }
    }
    i = j;
  }
  // divide vértices em leques conectados (por cantos)
  std::vector<int> par(H);
  std::iota(par.begin(), par.end(), 0);
  auto corner = [&](size_t t, uint32_t v) -> int {
    for (int q = 0; q < 3; ++q)
      if (m.F[3 * t + q] == v) return int(3 * t + q);
    return -1;
  };
  for (size_t h = 0; h < H; ++h) {
    if (mate[h] < 0) continue;
    size_t t1 = h / 3, t2 = size_t(mate[h]) / 3;
    uint32_t a = m.F[h], b = m.F[t1 * 3 + (h % 3 + 1) % 3];
    for (uint32_t v : {a, b}) {
      int c1 = corner(t1, v), c2 = corner(t2, v);
      if (c1 < 0 || c2 < 0) continue;
      int r1 = ufFind(par, c1), r2 = ufFind(par, c2);
      if (r1 != r2) par[r1] = r2;
    }
  }
  Mesh o;
  o.F.resize(H);
  std::unordered_map<int, uint32_t> rootId;
  std::vector<char> vUsed(m.V.size(), 0);
  for (size_t c = 0; c < H; ++c) {
    int r = ufFind(par, (int)c);
    auto it = rootId.find(r);
    if (it == rootId.end()) {
      uint32_t v = m.F[c];
      it = rootId.emplace(r, (uint32_t)o.V.size()).first;
      o.V.push_back(m.V[v]);
    }
    o.F[c] = it->second;
  }
  if (fixedEdges) *fixedEdges = fixedN;
  return o;
}

Mesh repair(const Mesh& in, std::vector<std::string>& log) {
  Mesh m = removeDegenerate(weld(in.V, in.F), true);
  Report r0 = check(m);
  if (r0.watertight && r0.volume > 0) { log.push_back("A malha já estava fechada e correta"); return m; }
  float tol = std::max(m.bbox().diag() * 1e-6f, 1e-6f);
  if (r0.boundaryEdges > 0) {
    Mesh w = weldTol(m, tol);
    if (w.vertCount() < m.vertCount()) {
      log.push_back(std::to_string(m.vertCount() - w.vertCount()) + " vértice(s) quase iguais soldados");
      m = std::move(w);
    }
  }
  Report r = check(m);
  if (r.nonManifoldEdges > 0 || r.flippedEdges > 0) {
    int n = 0;
    m = splitNonManifold(m, &n);
    if (n) log.push_back(std::to_string(n) + " aresta(s) não-manifold separadas");
  }
  int fl = 0;
  m = fixOrientation(m, &fl);
  if (fl) log.push_back(std::to_string(fl) + " face(s) invertida(s) corrigida(s)");
  int filled = 0;
  m = fillHoles(m, &filled);
  if (filled) {
    log.push_back(std::to_string(filled) + " buraco(s) fechado(s)");
    m = fixOrientation(m, &fl);
  }
  m = removeDegenerate(std::move(m));
  Report f = check(m);
  if (!f.watertight) log.push_back("Atenção: ainda restam " + std::to_string(f.boundaryEdges + f.nonManifoldEdges) + " aresta(s) com problema");
  return m;
}
}  // namespace r3d
