#include "core/Cleanup.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include "core/Bvh.h"
#include "core/MeshOps.h"
#include "core/Parallel.h"

namespace r3d::cleanup {
namespace {
// direções "irracionais" para não passar exatamente por arestas/vértices
const vec3 kDirs[5] = {glm::normalize(vec3(0.5773f, 0.6123f, 0.5403f)), glm::normalize(vec3(-0.7071f, 0.1391f, 0.6931f)),
                       glm::normalize(vec3(0.2311f, -0.9132f, 0.3357f)), glm::normalize(vec3(-0.3417f, -0.4219f, -0.8397f)),
                       glm::normalize(vec3(0.8872f, -0.2113f, -0.4101f))};

/// cruzamentos de um raio com a malha, ignorando triângulos do componente `skip` (ou -1) e mascarados
int crossings(const Bvh& bvh, const std::vector<int>& comp, int skip, const std::vector<uint8_t>* ignore, vec3 o, const vec3& d, float eps) {
  int n = 0;
  for (int guard = 0; guard < 4096; ++guard) {
    Hit h;
    if (!bvh.raycast(o, d, h)) break;
    bool counts = (skip < 0 || comp[h.tri] != skip) && !(ignore && (*ignore)[h.tri]);
    if (counts) ++n;
    o = h.p + d * eps;
  }
  return n;
}
/// dentro do sólido? maioria de 5 raios com paridade ímpar. away != 0: raios só no hemisfério de `away`
/// (saem de perto de uma face sem cruzar o próprio plano dela)
bool inside(const Bvh& bvh, const std::vector<int>& comp, int skip, const std::vector<uint8_t>* ignore, const vec3& p, float eps,
            const vec3& away = vec3(0)) {
  int votes = 0;
  for (int k = 0; k < 5; ++k) {
    vec3 d = kDirs[k];
    if (away != vec3(0)) {
      float c = glm::dot(d, away);
      if (c < 0) d = -d;
      if (std::abs(c) < 0.15f) d = glm::normalize(d + away * 0.5f);
    }
    votes += crossings(bvh, comp, skip, ignore, p, d, eps) & 1;
    if (votes >= 3) return true;
    if (votes + (4 - k) < 3) return false;
  }
  return votes >= 3;
}
}  // namespace

Analysis analyze(const Mesh& in, const Options& o) {
  Analysis A;
  float diag = std::max(1e-3f, in.bbox().diag());
  A.welded = weldTol(in, diag * 1e-6f);
  Mesh& m = A.welded;
  size_t T = m.triCount();
  size_t degenIn = 0;  // degenerados do original que a solda já descarta
  if (o.degenerate)
    for (size_t t = 0; t < in.triCount(); ++t) {
      uint32_t a = in.F[3 * t], b = in.F[3 * t + 1], c = in.F[3 * t + 2];
      if (a >= in.V.size() || b >= in.V.size() || c >= in.V.size()) { ++degenIn; continue; }
      float area2 = glm::length(glm::cross(in.V[b] - in.V[a], in.V[c] - in.V[a]));
      if (a == b || b == c || a == c || area2 < diag * diag * 1e-14f) ++degenIn;
    }
  A.reason.assign(T, Keep);
  if (!T) return A;
  float eps = diag * 1e-5f;
  // degenerados
  if (o.degenerate)
    for (size_t t = 0; t < T; ++t) {
      uint32_t a = m.F[3 * t], b = m.F[3 * t + 1], c = m.F[3 * t + 2];
      float area2 = glm::length(glm::cross(m.V[b] - m.V[a], m.V[c] - m.V[a]));
      if (a == b || b == c || a == c || area2 < diag * diag * 1e-14f) A.reason[t] = Degenerate;
    }
  // duplicados
  if (o.duplicates) {
    std::unordered_map<uint64_t, std::vector<uint32_t>> key;
    for (size_t t = 0; t < T; ++t) {
      if (A.reason[t]) continue;
      std::array<uint32_t, 3> s = {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]};
      std::sort(s.begin(), s.end());
      key[(uint64_t(s[0]) * 2654435761u) ^ (uint64_t(s[1]) << 21) ^ (uint64_t(s[2]) << 42)].push_back(uint32_t(t));
    }
    auto same = [&](uint32_t x, uint32_t y, bool& orient) {
      std::array<uint32_t, 3> p = {m.F[3 * x], m.F[3 * x + 1], m.F[3 * x + 2]}, q = {m.F[3 * y], m.F[3 * y + 1], m.F[3 * y + 2]};
      orient = false;
      for (int r = 0; r < 3; ++r)
        if (p[0] == q[r] && p[1] == q[(r + 1) % 3]) orient = true;
      std::sort(p.begin(), p.end());
      std::sort(q.begin(), q.end());
      return p == q;
    };
    for (auto& [k, lst] : key) {
      if (lst.size() < 2) continue;
      for (size_t i = 0; i < lst.size(); ++i) {
        if (A.reason[lst[i]]) continue;
        for (size_t j = i + 1; j < lst.size(); ++j) {
          bool orient;
          if (A.reason[lst[j]] || !same(lst[i], lst[j], orient)) continue;
          if (orient) A.reason[lst[j]] = Duplicate;
          else { A.reason[lst[i]] = Duplicate; A.reason[lst[j]] = Duplicate; break; }  // parede dupla interna
        }
      }
    }
  }
  // componentes (sem os já descartados)
  std::vector<int> comp;
  size_t nc = components(m, &comp);
  A.st.shells = nc;
  std::vector<uint8_t> gone(T, 0);
  for (size_t t = 0; t < T; ++t) gone[t] = A.reason[t] != Keep;
  auto bvhMesh = std::make_shared<const Mesh>(m);
  Bvh bvh;
  bvh.build(bvhMesh);
  // volume com sinal e fechamento de cada componente
  std::vector<double> vol(nc, 0.0);
  std::vector<std::vector<uint32_t>> trisOf(nc);
  for (size_t t = 0; t < T; ++t) {
    if (gone[t]) continue;
    trisOf[comp[t]].push_back(uint32_t(t));
    const vec3 &a = m.v(t, 0), &b = m.v(t, 1), &c = m.v(t, 2);
    vol[comp[t]] += double(glm::dot(a, glm::cross(b, c))) / 6.0;
  }
  // cascas internas
  if (o.innerShells && nc > 1) {
    std::vector<uint8_t> innerC(nc, 0);
    parallelFor(nc, [&](size_t b, size_t e) {
      for (size_t c = b; c < e; ++c) {
        auto& tl = trisOf[c];
        if (tl.empty()) continue;
        int votes = 0, samples = 0;
        size_t step = std::max<size_t>(1, tl.size() / 7);
        for (size_t i = 0; i < tl.size() && samples < 7; i += step, ++samples) {
          vec3 p = m.faceCenter(tl[i]);
          votes += inside(bvh, comp, int(c), &gone, p, eps);
        }
        innerC[c] = samples > 0 && votes * 2 > samples;
      }
    }, 1);
    for (size_t c = 0; c < nc; ++c) {
      if (!innerC[c] || trisOf[c].empty()) continue;
      if (o.keepCavities && vol[c] < 0) { A.st.cavities++; continue; }
      A.st.innerShells++;
      for (uint32_t t : trisOf[c]) A.reason[t] = InnerShell;
    }
  }
  // faces internas: só em componentes que não são fechados (um componente fechado e manifold não tem parede interna)
  if (o.internalFaces) {
    auto tw = twins(m);
    std::vector<uint8_t> openC(nc, 0);
    for (size_t h = 0; h < tw.size(); ++h)
      if (tw[h] < 0 && !A.reason[h / 3]) openC[comp[h / 3]] = 1;
    std::vector<uint8_t> ignore(T, 0);
    for (size_t t = 0; t < T; ++t) ignore[t] = A.reason[t] != Keep;
    std::vector<uint8_t> internal(T, 0);
    parallelFor(T, [&](size_t b, size_t e) {
      for (size_t t = b; t < e; ++t) {
        if (A.reason[t] || !openC[comp[t]]) continue;
        vec3 n = m.faceNormal(t);
        vec3 c = m.faceCenter(t);
        float off = std::max(eps * 10, glm::length(m.v(t, 1) - m.v(t, 0)) * 1e-3f);
        bool front = inside(bvh, comp, -1, &ignore, c + n * off, eps, n);
        if (!front) continue;
        bool back = inside(bvh, comp, -1, &ignore, c - n * off, eps, -n);
        if (back) internal[t] = 1;
      }
    }, 512);
    for (size_t t = 0; t < T; ++t)
      if (internal[t]) A.reason[t] = InternalFace;
  }
  // estatísticas
  std::vector<uint8_t> used(m.V.size(), 0);
  for (size_t t = 0; t < T; ++t) {
    switch (A.reason[t]) {
      case InnerShell: A.st.innerShellTris++; break;
      case InternalFace: A.st.internalFaces++; break;
      case Duplicate: A.st.duplicateFaces++; break;
      case Degenerate: A.st.degenerate++; break;
      default: for (int k = 0; k < 3; ++k) used[m.F[3 * t + k]] = 1;
    }
  }
  std::vector<uint8_t> anyUse(m.V.size(), 0);
  for (auto i : m.F) anyUse[i] = 1;
  size_t loose = 0;
  for (size_t v = 0; v < m.V.size(); ++v) loose += !anyUse[v];
  // vértices soltos do arquivo original (antes de soldar) contam também
  std::vector<uint8_t> origUse(in.V.size(), 0);
  for (auto i : in.F) if (i < origUse.size()) origUse[i] = 1;
  size_t looseOrig = 0;
  for (auto u : origUse) looseOrig += !u;
  A.st.looseVerts = std::max(loose, looseOrig);
  size_t degenWelded = A.st.degenerate;
  A.st.degenerate = std::max(degenWelded, degenIn);
  A.st.removedTris = A.st.innerShellTris + A.st.internalFaces + A.st.duplicateFaces + A.st.degenerate;
  A.st.keptTris = T - (A.st.innerShellTris + A.st.internalFaces + A.st.duplicateFaces + degenWelded);
  return A;
}

Mesh apply(const Analysis& a) {
  std::vector<uint32_t> F;
  const Mesh& m = a.welded;
  for (size_t t = 0; t < m.triCount(); ++t)
    if (!a.reason[t]) F.insert(F.end(), {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]});
  return compact(m.V, F);
}

Mesh removedPart(const Analysis& a) {
  std::vector<uint32_t> F;
  const Mesh& m = a.welded;
  for (size_t t = 0; t < m.triCount(); ++t)
    if (a.reason[t]) F.insert(F.end(), {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]});
  return compact(m.V, F);
}

std::string summary(const Stats& s) {
  if (s.removedTris == 0 && s.looseVerts == 0) return "Nada para limpar: só há superfície externa.";
  std::string r;
  auto add = [&](size_t n, const std::string& what) {
    if (!n) return;
    if (!r.empty()) r += " · ";
    r += std::to_string(n) + " " + what;
  };
  add(s.innerShells, "casca(s) interna(s) (" + std::to_string(s.innerShellTris) + " tri)");
  add(s.internalFaces, "face(s) interna(s)");
  add(s.duplicateFaces, "face(s) duplicada(s)");
  add(s.degenerate, "triângulo(s) degenerado(s)");
  add(s.looseVerts, "vértice(s) solto(s)");
  return r;
}

// ------------------------------------------------------------------ autointerseções
namespace {
/// segmento p→q cruza o triângulo (a,b,c)? devolve o ponto
bool segTri(const vec3& p, const vec3& q, const vec3& a, const vec3& b, const vec3& c, vec3& out) {
  vec3 d = q - p, e1 = b - a, e2 = c - a, h = glm::cross(d, e2);
  float det = glm::dot(e1, h);
  if (std::fabs(det) < 1e-20f) return false;
  float f = 1.0f / det;
  vec3 s = p - a;
  float u = f * glm::dot(s, h);
  if (u <= 1e-6f || u >= 1 - 1e-6f) return false;
  vec3 qq = glm::cross(s, e1);
  float v = f * glm::dot(d, qq);
  if (v <= 1e-6f || u + v >= 1 - 1e-6f) return false;
  float t = f * glm::dot(e2, qq);
  if (t <= 1e-6f || t >= 1 - 1e-6f) return false;
  out = p + d * t;
  return true;
}
}  // namespace

long long selfIntersections(const Mesh& m, std::vector<vec3>* segs, size_t maxPairs, size_t maxTris) {
  size_t T = m.triCount();
  if (T > maxTris) return -1;
  if (T < 4) return 0;
  // grade uniforme sobre as caixas dos triângulos
  std::vector<AABB> box(T);
  double edgeSum = 0;
  for (size_t t = 0; t < T; ++t) {
    for (int k = 0; k < 3; ++k) box[t].add(m.v(t, k));
    edgeSum += glm::length(m.v(t, 1) - m.v(t, 0));
  }
  float cell = std::max(1e-4f, float(edgeSum / T) * 2.0f);
  AABB all = m.bbox();
  auto ci = [&](const vec3& p) { return glm::ivec3(glm::floor((p - all.lo) / cell)); };
  struct H { size_t operator()(const glm::ivec3& k) const { return size_t(k.x) * 73856093u ^ size_t(k.y) * 19349663u ^ size_t(k.z) * 83492791u; } };
  std::unordered_map<glm::ivec3, std::vector<uint32_t>, H> grid;
  for (size_t t = 0; t < T; ++t) {
    glm::ivec3 lo = ci(box[t].lo), hi = ci(box[t].hi);
    long long cells = (long long)(hi.x - lo.x + 1) * (hi.y - lo.y + 1) * (hi.z - lo.z + 1);
    if (cells > 4096) { lo = hi = ci(box[t].center()); }  // triângulo enorme: só a célula do centro (aproximação)
    for (int x = lo.x; x <= hi.x; ++x)
      for (int y = lo.y; y <= hi.y; ++y)
        for (int z = lo.z; z <= hi.z; ++z) grid[{x, y, z}].push_back(uint32_t(t));
  }
  std::vector<std::vector<uint32_t>*> cellsList;
  for (auto& [k, v] : grid)
    if (v.size() > 1) cellsList.push_back(&v);
  std::atomic<long long> count{0};
  std::mutex mu;
  std::vector<std::pair<uint32_t, uint32_t>> found;
  parallelFor(cellsList.size(), [&](size_t b, size_t e) {
    std::vector<std::pair<uint32_t, uint32_t>> local;
    for (size_t ci2 = b; ci2 < e && size_t(count.load()) < maxPairs; ++ci2) {
      auto& lst = *cellsList[ci2];
      for (size_t i = 0; i < lst.size(); ++i)
        for (size_t j = i + 1; j < lst.size(); ++j) {
          uint32_t s = lst[i], t = lst[j];
          if (s > t) std::swap(s, t);
          const AABB &A = box[s], &B = box[t];
          if (A.hi.x < B.lo.x || B.hi.x < A.lo.x || A.hi.y < B.lo.y || B.hi.y < A.lo.y || A.hi.z < B.lo.z || B.hi.z < A.lo.z) continue;
          bool share = false;
          for (int x = 0; x < 3; ++x)
            for (int y = 0; y < 3; ++y) share |= m.F[3 * s + x] == m.F[3 * t + y];
          if (share) continue;
          vec3 pts[6];
          int np = 0;
          for (int k = 0; k < 3 && np < 6; ++k) {
            vec3 x;
            if (segTri(m.v(s, k), m.v(s, (k + 1) % 3), m.v(t, 0), m.v(t, 1), m.v(t, 2), x)) pts[np++] = x;
            if (segTri(m.v(t, k), m.v(t, (k + 1) % 3), m.v(s, 0), m.v(s, 1), m.v(s, 2), x)) pts[np++] = x;
          }
          if (np >= 1) local.push_back({s, t});
        }
    }
    std::lock_guard<std::mutex> lk(mu);
    found.insert(found.end(), local.begin(), local.end());
    count = (long long)found.size();
  }, 64);
  std::sort(found.begin(), found.end());
  found.erase(std::unique(found.begin(), found.end()), found.end());
  if (found.size() > maxPairs) found.resize(maxPairs);
  if (segs)
    for (auto& [s, t] : found) {
      vec3 pts[6];
      int np = 0;
      for (int k = 0; k < 3; ++k) {
        vec3 x;
        if (np < 6 && segTri(m.v(s, k), m.v(s, (k + 1) % 3), m.v(t, 0), m.v(t, 1), m.v(t, 2), x)) pts[np++] = x;
        if (np < 6 && segTri(m.v(t, k), m.v(t, (k + 1) % 3), m.v(s, 0), m.v(s, 1), m.v(s, 2), x)) pts[np++] = x;
      }
      if (np >= 2) { segs->push_back(pts[0]); segs->push_back(pts[1]); }
      else if (np == 1) { segs->push_back(pts[0]); segs->push_back(pts[0]); }
    }
  return (long long)found.size();
}
}  // namespace r3d::cleanup
