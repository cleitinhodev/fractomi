#include "core/LoopCut.h"
#include <manifold/polygon.h>
#include <algorithm>
#include <array>
#include <functional>
#include <cmath>
#include <queue>
#include <unordered_set>
#include "core/Bool.h"
#include "core/Cleanup.h"
#include "core/MeshOps.h"

namespace r3d::loopcut {

// =====================================================================  Context
uint64_t Context::key(int x, int y, int z) const {
  return (uint64_t(uint32_t(x + 1048576) & 0x1fffff) << 42) | (uint64_t(uint32_t(y + 1048576) & 0x1fffff) << 21) |
         uint64_t(uint32_t(z + 1048576) & 0x1fffff);
}

Context::Context(MeshPtr m) : m_(std::move(m)) {
  const Mesh& M = *m_;
  size_t T = M.triCount();
  double sum = 0;
  size_t cnt = 0, stepT = std::max<size_t>(1, T / 20000);
  for (size_t t = 0; t < T; t += stepT)
    for (int k = 0; k < 3; ++k) { sum += glm::distance(M.v(t, k), M.v(t, (k + 1) % 3)); cnt++; }
  avgEdge_ = cnt ? float(sum / cnt) : 1.0f;
  float diag = std::max(1e-3f, M.bbox().diag());
  avgEdge_ = std::max(avgEdge_, diag * 1e-5f);
  cell_ = std::max(avgEdge_ * 2.0f, diag / 500.0f);
  for (size_t t = 0; t < T; ++t) {
    AABB b;
    for (int k = 0; k < 3; ++k) b.add(M.v(t, k));
    glm::ivec3 lo = glm::ivec3(glm::floor(b.lo / cell_)), hi = glm::ivec3(glm::floor(b.hi / cell_));
    long long n = (long long)(hi.x - lo.x + 1) * (hi.y - lo.y + 1) * (hi.z - lo.z + 1);
    if (n > 4096) {  // triângulo enorme: vai para as células do seu centro e cantos
      for (vec3 q : {M.v(t, 0), M.v(t, 1), M.v(t, 2), M.faceCenter(t)}) {
        glm::ivec3 c = glm::ivec3(glm::floor(q / cell_));
        grid_[key(c.x, c.y, c.z)].push_back(int(t));
      }
      continue;
    }
    for (int x = lo.x; x <= hi.x; ++x)
      for (int y = lo.y; y <= hi.y; ++y)
        for (int z = lo.z; z <= hi.z; ++z) grid_[key(x, y, z)].push_back(int(t));
  }
  // vizinhança de vértices (CSR)
  std::vector<std::vector<uint32_t>> nb(M.V.size());
  for (size_t t = 0; t < T; ++t)
    for (int k = 0; k < 3; ++k) {
      uint32_t a = M.F[3 * t + k], b = M.F[3 * t + (k + 1) % 3];
      nb[a].push_back(b);
      nb[b].push_back(a);
    }
  adjStart_.resize(M.V.size() + 1, 0);
  for (size_t v = 0; v < nb.size(); ++v) {
    auto& l = nb[v];
    std::sort(l.begin(), l.end());
    l.erase(std::unique(l.begin(), l.end()), l.end());
    adjStart_[v + 1] = adjStart_[v] + uint32_t(l.size());
  }
  adj_.reserve(adjStart_.back());
  for (auto& l : nb) adj_.insert(adj_.end(), l.begin(), l.end());
}

int Context::closest(const vec3& p, float r, vec3* out) const {
  const Mesh& M = *m_;
  glm::ivec3 lo = glm::ivec3(glm::floor((p - vec3(r)) / cell_)), hi = glm::ivec3(glm::floor((p + vec3(r)) / cell_));
  long long n = (long long)(hi.x - lo.x + 1) * (hi.y - lo.y + 1) * (hi.z - lo.z + 1);
  int best = -1;
  float bd = r * r;
  vec3 bp = p;
  auto test = [&](int t) {
    vec3 q = closestOnTri(p, M.v(t, 0), M.v(t, 1), M.v(t, 2));
    float d = glm::dot(q - p, q - p);
    if (d <= bd) { bd = d; best = t; bp = q; }
  };
  if (n > 200000) {
    for (size_t t = 0; t < M.triCount(); ++t) test(int(t));
  } else {
    for (int x = lo.x; x <= hi.x; ++x)
      for (int y = lo.y; y <= hi.y; ++y)
        for (int z = lo.z; z <= hi.z; ++z) {
          auto it = grid_.find(key(x, y, z));
          if (it == grid_.end()) continue;
          for (int t : it->second) test(t);
        }
  }
  if (out && best >= 0) *out = bp;
  return best;
}

std::vector<vec3> Context::edgePath(const vec3& a, int ta, const vec3& b, int tb) const {
  const Mesh& M = *m_;
  if (ta < 0 || tb < 0) return {};
  if (ta == tb) return {a, b};
  std::unordered_map<uint32_t, float> dist;
  std::unordered_map<uint32_t, uint32_t> prev;
  using QE = std::pair<float, uint32_t>;
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
  uint32_t SRC = 0xffffffffu;
  for (int k = 0; k < 3; ++k) {
    uint32_t v = M.F[3 * ta + k];
    float d = glm::distance(a, M.V[v]);
    auto it = dist.find(v);
    if (it == dist.end() || d < it->second) { dist[v] = d; prev[v] = SRC; pq.push({d, v}); }
  }
  std::unordered_map<uint32_t, float> goal;
  for (int k = 0; k < 3; ++k) goal[M.F[3 * tb + k]] = glm::distance(b, M.V[M.F[3 * tb + k]]);
  float best = 1e30f;
  uint32_t bestV = SRC;
  size_t visited = 0;
  while (!pq.empty()) {
    auto [d, v] = pq.top();
    pq.pop();
    if (d > dist[v]) continue;
    if (d >= best) break;
    if (++visited > 2000000) break;
    auto g = goal.find(v);
    if (g != goal.end() && d + g->second < best) { best = d + g->second; bestV = v; }
    for (uint32_t k = adjStart_[v]; k < adjStart_[v + 1]; ++k) {
      uint32_t w = adj_[k];
      float nd = d + glm::distance(M.V[v], M.V[w]);
      auto it = dist.find(w);
      if (it == dist.end() || nd < it->second) { dist[w] = nd; prev[w] = v; pq.push({nd, w}); }
    }
  }
  if (bestV == SRC) return {};
  std::vector<vec3> out{b};
  for (uint32_t v = bestV; v != SRC; v = prev[v]) out.push_back(M.V[v]);
  out.push_back(a);
  std::reverse(out.begin(), out.end());
  return out;
}

// =====================================================================  utilidades de polilinha
namespace {
float length(const std::vector<vec3>& P, bool closed) {
  float L = 0;
  for (size_t i = 0; i + 1 < P.size(); ++i) L += glm::distance(P[i], P[i + 1]);
  if (closed && P.size() > 2) L += glm::distance(P.back(), P.front());
  return L;
}

// reamostra uma polilinha aberta com passo ~h (mantém as pontas)
std::vector<vec3> resample(const std::vector<vec3>& P, float h) {
  if (P.size() < 2) return P;
  float L = length(P, false);
  int n = std::max(1, int(std::ceil(L / std::max(h, 1e-6f))));
  std::vector<vec3> out;
  out.reserve(n + 1);
  float step = L / n, acc = 0;
  size_t seg = 0;
  float segStart = 0;
  for (int i = 0; i <= n; ++i) {
    float s = std::min(L, i * step);
    while (seg + 1 < P.size() - 1 && segStart + glm::distance(P[seg], P[seg + 1]) < s) {
      segStart += glm::distance(P[seg], P[seg + 1]);
      ++seg;
    }
    float sl = glm::distance(P[seg], P[seg + 1]);
    float f = sl > 1e-12f ? std::clamp((s - segStart) / sl, 0.0f, 1.0f) : 0.0f;
    out.push_back(glm::mix(P[seg], P[seg + 1], f));
  }
  (void)acc;
  out.front() = P.front();
  out.back() = P.back();
  return out;
}

vec3 newell(const std::vector<vec3>& P, vec3* center) {
  dvec3 n(0), c(0);
  size_t K = P.size();
  for (size_t k = 0; k < K; ++k) {
    dvec3 p0 = P[k], p1 = P[(k + 1) % K];
    n += dvec3((p0.y - p1.y) * (p0.z + p1.z), (p0.z - p1.z) * (p0.x + p1.x), (p0.x - p1.x) * (p0.y + p1.y));
    c += p0;
  }
  if (center) *center = K ? vec3(c / double(K)) : vec3(0);
  return glm::length(n) > 1e-18 ? vec3(glm::normalize(n)) : vec3(0, 0, 1);
}

float segSeg(const vec3& p1, const vec3& q1, const vec3& p2, const vec3& q2) {
  vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
  float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
  float s, t;
  if (a < 1e-20f && e < 1e-20f) return glm::length(r);
  if (a < 1e-20f) { s = 0; t = std::clamp(f / e, 0.0f, 1.0f); }
  else {
    float c = glm::dot(d1, r);
    if (e < 1e-20f) { t = 0; s = std::clamp(-c / a, 0.0f, 1.0f); }
    else {
      float b = glm::dot(d1, d2), den = a * e - b * b;
      s = den > 1e-20f ? std::clamp((b * f - c * e) / den, 0.0f, 1.0f) : 0.0f;
      t = (b * s + f) / e;
      if (t < 0) { t = 0; s = std::clamp(-c / a, 0.0f, 1.0f); }
      else if (t > 1) { t = 1; s = std::clamp((b - c) / a, 0.0f, 1.0f); }
    }
  }
  return glm::distance(p1 + d1 * s, p2 + d2 * t);
}

// Remove "nós": trechos não vizinhos que se cruzam ou se encostam (distância < minSep). Fica o lado mais longo.
// Devolve quantos nós foram desfeitos; em report, os índices (no vetor original) dos trechos em conflito.
int declutter(std::vector<vec3>& P, std::vector<int>* tag, bool closed, float minSep, bool fix, std::vector<std::pair<int, int>>* report,
              std::vector<vec3>* marks, float arcGap = 0) {
  int removed = 0;
  for (int iter = 0; iter < 64; ++iter) {
    size_t N = P.size();
    size_t S = closed ? N : N - 1;
    if (N < (closed ? 4u : 3u)) break;
    std::vector<float> acc(N + 1, 0);  // comprimento acumulado (vizinhança medida pelo caminho)
    for (size_t k = 0; k < N; ++k) acc[k + 1] = acc[k] + glm::distance(P[k], P[(k + 1) % N]);
    float total = closed ? acc[N] : acc[N - 1];
    int gap = 4;
    bool found = false;
    size_t fi = 0, fj = 0;
    // grade simples por segmento
    float cell = std::max({minSep * 2.0f, length(P, closed) / float(std::max<size_t>(S, 1)), 1e-6f});
    std::unordered_map<uint64_t, std::vector<uint32_t>> g;
    auto kk = [&](const vec3& q) {
      glm::ivec3 c = glm::ivec3(glm::floor(q / cell));
      return (uint64_t(uint32_t(c.x + 1048576) & 0x1fffff) << 42) | (uint64_t(uint32_t(c.y + 1048576) & 0x1fffff) << 21) |
             uint64_t(uint32_t(c.z + 1048576) & 0x1fffff);
    };
    for (size_t i = 0; i < S && !found; ++i) {
      const vec3 &a = P[i], &b = P[(i + 1) % N];
      AABB bb;
      bb.add(a);
      bb.add(b);
      glm::ivec3 lo = glm::ivec3(glm::floor((bb.lo - vec3(minSep)) / cell)), hi = glm::ivec3(glm::floor((bb.hi + vec3(minSep)) / cell));
      std::unordered_set<uint32_t> cand;
      for (int x = lo.x; x <= hi.x; ++x)
        for (int y = lo.y; y <= hi.y; ++y)
          for (int z = lo.z; z <= hi.z; ++z) {
            auto it = g.find((uint64_t(uint32_t(x + 1048576) & 0x1fffff) << 42) | (uint64_t(uint32_t(y + 1048576) & 0x1fffff) << 21) |
                             uint64_t(uint32_t(z + 1048576) & 0x1fffff));
            if (it != g.end()) cand.insert(it->second.begin(), it->second.end());
          }
      for (uint32_t j : cand) {
        size_t d = i > j ? i - j : j - i;
        if (closed) d = std::min(d, S - d);
        if (d <= size_t(gap)) continue;
        if (arcGap > 0) {
          float ad = std::abs(acc[i] - acc[j]);
          if (closed) ad = std::min(ad, total - ad);
          if (ad < arcGap) continue;
        }
        if (segSeg(a, b, P[j], P[(j + 1) % N]) < minSep) { found = true; fi = j; fj = i; break; }
      }
      // insere o segmento i na grade
      for (int x = lo.x; x <= hi.x; ++x)
        for (int y = lo.y; y <= hi.y; ++y)
          for (int z = lo.z; z <= hi.z; ++z)
            g[(uint64_t(uint32_t(x + 1048576) & 0x1fffff) << 42) | (uint64_t(uint32_t(y + 1048576) & 0x1fffff) << 21) |
              uint64_t(uint32_t(z + 1048576) & 0x1fffff)].push_back(uint32_t(i));
      (void)kk;
    }
    if (!found) break;
    if (report) report->push_back({tag ? (*tag)[fi] : int(fi), tag ? (*tag)[fj] : int(fj)});
    if (marks) marks->push_back((P[fi] + P[fj]) * 0.5f);
    if (!fix) return -1;
    // fi < fj. Laço interno: fi+1..fj ; externo: o resto
    float inner = 0;
    for (size_t k = fi + 1; k < fj; ++k) inner += glm::distance(P[k], P[k + 1]);
    bool dropInner = !closed || inner <= total - inner;
    std::vector<vec3> np;
    std::vector<int> nt;
    vec3 mid = (P[fi + 1] + P[fj]) * 0.5f;
    if (dropInner) {
      for (size_t k = 0; k <= fi; ++k) { np.push_back(P[k]); if (tag) nt.push_back((*tag)[k]); }
      np.push_back(mid);
      if (tag) nt.push_back((*tag)[fi]);
      for (size_t k = fj + 1; k < N; ++k) { np.push_back(P[k]); if (tag) nt.push_back((*tag)[k]); }
    } else {
      np.push_back(mid);
      if (tag) nt.push_back((*tag)[fi]);
      for (size_t k = fi + 1; k <= fj; ++k) { np.push_back(P[k]); if (tag) nt.push_back((*tag)[k]); }
    }
    P.swap(np);
    if (tag) tag->swap(nt);
    removed++;
  }
  return removed;
}

// 2D: triângulos com orientação CCW; refina arestas internas mais longas que target
struct Tri2D {
  std::vector<glm::dvec2> V;
  std::vector<std::array<uint32_t, 3>> T;
  size_t boundary = 0;  // os primeiros 'boundary' vértices são o contorno
};

bool triangulate(Tri2D& R) {
  manifold::PolygonsIdx polys(1);
  for (size_t k = 0; k < R.boundary; ++k) polys[0].push_back({manifold::vec2(R.V[k].x, R.V[k].y), int(k)});
  try {
    auto tr = manifold::TriangulateIdx(polys);
    if (tr.size() != R.boundary - 2) return false;
    for (auto& t : tr) R.T.push_back({uint32_t(t[0]), uint32_t(t[1]), uint32_t(t[2])});
    // confere orientação
    double area = 0;
    for (auto& t : R.T) {
      auto a = R.V[t[0]], b = R.V[t[1]], c = R.V[t[2]];
      area += (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    }
    if (area < 0) for (auto& t : R.T) std::swap(t[1], t[2]);
    return true;
  } catch (...) {
    R.T.clear();
    return false;
  }
}

void refine(Tri2D& R, double target, size_t maxTris) {
  for (int pass = 0; pass < 40 && R.T.size() < maxTris; ++pass) {
    std::unordered_map<uint64_t, std::pair<int, int>> em;
    for (size_t t = 0; t < R.T.size(); ++t)
      for (int k = 0; k < 3; ++k) {
        uint64_t e = ukey(R.T[t][k], R.T[t][(k + 1) % 3]);
        auto it = em.find(e);
        if (it == em.end()) em[e] = {int(t), -1};
        else it->second.second = int(t);
      }
    std::vector<std::pair<double, uint64_t>> cand;
    for (auto& [e, tt] : em) {
      if (tt.second < 0) continue;  // borda: nunca divide (o contorno é compartilhado com a superfície)
      uint32_t a = uint32_t(e >> 32), b = uint32_t(e & 0xffffffffu);
      double l = glm::distance(R.V[a], R.V[b]);
      if (l > target) cand.push_back({l, e});
    }
    if (cand.empty()) break;
    std::sort(cand.begin(), cand.end(), [](auto& x, auto& y) { return x.first > y.first; });
    std::vector<uint8_t> used(R.T.size(), 0);
    size_t splits = 0;
    for (auto& [l, e] : cand) {
      auto tt = em[e];
      if (used[tt.first] || used[tt.second]) continue;
      if (R.T.size() + 2 > maxTris) break;
      used[tt.first] = used[tt.second] = 1;
      uint32_t a = uint32_t(e >> 32), b = uint32_t(e & 0xffffffffu);
      uint32_t m = uint32_t(R.V.size());
      R.V.push_back((R.V[a] + R.V[b]) * 0.5);
      for (int side = 0; side < 2; ++side) {
        int t = side ? tt.second : tt.first;
        auto tri = R.T[t];
        int k = 0;
        for (; k < 3; ++k)
          if (ukey(tri[k], tri[(k + 1) % 3]) == e) break;
        uint32_t p = tri[k], q = tri[(k + 1) % 3], r = tri[(k + 2) % 3];
        R.T[t] = {p, m, r};
        R.T.push_back({m, q, r});
        used.push_back(1);
      }
      splits++;
    }
    if (!splits) break;
  }
}

// vizinhos de cada vértice
std::vector<std::vector<uint32_t>> neighbors(const Tri2D& R) {
  std::vector<std::vector<uint32_t>> nb(R.V.size());
  for (auto& t : R.T)
    for (int k = 0; k < 3; ++k) { nb[t[k]].push_back(t[(k + 1) % 3]); nb[t[k]].push_back(t[(k + 2) % 3]); }
  for (auto& l : nb) { std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end()); }
  return nb;
}

// perfil de domo (0 na borda, 1 no meio), suave
std::vector<double> domeProfile(const Tri2D& R) {
  size_t K = R.boundary, N = R.V.size();
  std::vector<double> h(N, 0.0);
  double dmax = 1e-12;
  for (size_t v = K; v < N; ++v) {
    double d = 1e30;
    for (size_t k = 0; k < K; ++k) {
      glm::dvec2 a = R.V[k], b = R.V[(k + 1) % K], p = R.V[v];
      glm::dvec2 ab = b - a;
      double l2 = glm::dot(ab, ab);
      double t = l2 > 0 ? std::clamp(glm::dot(p - a, ab) / l2, 0.0, 1.0) : 0.0;
      d = std::min(d, glm::distance(p, a + ab * t));
    }
    h[v] = d;
    dmax = std::max(dmax, d);
  }
  for (size_t v = K; v < N; ++v) { double t = h[v] / dmax; h[v] = t * (2 - t); }
  auto nb = neighbors(R);
  for (int it = 0; it < 30; ++it)
    for (size_t v = K; v < N; ++v) {
      double s = 0;
      for (uint32_t w : nb[v]) s += h[w];
      if (!nb[v].empty()) h[v] = 0.5 * h[v] + 0.5 * s / nb[v].size();
    }
  double hm = 1e-12;
  for (double x : h) hm = std::max(hm, x);
  for (double& x : h) x /= hm;
  return h;
}

double polyArea(const std::vector<glm::dvec2>& P, size_t K) {
  double a = 0;
  for (size_t k = 0; k < K; ++k) a += P[k].x * P[(k + 1) % K].y - P[(k + 1) % K].x * P[k].y;
  return 0.5 * a;
}
}  // namespace

// =====================================================================  tampa
CapMesh makeCap(const std::vector<vec3>& loop, const vec3& pieceDir, Cap cap, float bulge) {
  CapMesh out;
  size_t K = loop.size();
  if (K < 3) { out.error = "contorno pequeno demais"; return out; }
  vec3 c;
  vec3 n = newell(loop, &c);
  mat4 F = frameZ(c, n), inv = glm::inverse(F);
  Tri2D R;
  R.boundary = K;
  std::vector<double> zb(K);
  double zavg = 0;
  for (size_t k = 0; k < K; ++k) {
    vec3 l = vec3(inv * glm::vec4(loop[k], 1));
    R.V.push_back({l.x, l.y});
    zb[k] = l.z;
    zavg += l.z;
  }
  zavg /= double(K);
  bool shaped = cap != Cap::Flat || std::abs(bulge) > 1e-4f;
  bool tri = triangulate(R);
  if (!tri) {  // contorno projetado se cruza: leque a partir do centro
    R.T.clear();
    R.V.push_back({0, 0});
    for (size_t k = 0; k < K; ++k) R.T.push_back({uint32_t(k), uint32_t((k + 1) % K), uint32_t(K)});
  }
  double area = std::abs(polyArea(R.V, K));
  double perim = 0;
  for (size_t k = 0; k < K; ++k) perim += glm::distance(R.V[k], R.V[(k + 1) % K]);
  double radius = std::sqrt(std::max(area, 1e-12) / 3.14159265);
  if (shaped) {
    double target = std::max(perim / double(K) * 1.6, std::sqrt(std::max(area, 1e-12)) / 22.0);
    refine(R, target, 6000);
  }
  size_t N = R.V.size();
  std::vector<vec3> P3(N);
  for (size_t k = 0; k < K; ++k) P3[k] = loop[k];
  // posição base dos vértices internos: plano médio (plana/abaulada) ou membrana pelos pontos (seguir)
  std::vector<double> z(N, zavg);
  for (size_t k = 0; k < K; ++k) z[k] = zb[k];
  if (cap == Cap::Follow && N > K) {
    for (size_t v = K; v < N; ++v) {  // interpolação por inverso da distância (ponto de partida)
      double sw = 0, sz = 0;
      for (size_t k = 0; k < K; ++k) {
        double d2 = glm::dot(R.V[v] - R.V[k], R.V[v] - R.V[k]) + 1e-12;
        double w = 1.0 / (d2 * d2);
        sw += w;
        sz += w * zb[k];
      }
      z[v] = sz / sw;
    }
    auto nb = neighbors(R);
    for (int it = 0; it < 80; ++it)
      for (size_t v = K; v < N; ++v) {
        double s = 0;
        for (uint32_t w : nb[v]) s += z[w];
        if (!nb[v].empty()) z[v] = s / nb[v].size();
      }
  }
  std::vector<double> h;
  if (std::abs(bulge) > 1e-4f && N > K) h = domeProfile(R);
  // + bojo = para fora da peça recortada (a peça fica convexa; o resto recebe o encaixe côncavo)
  float sgn = glm::dot(pieceDir, n) > 0 ? -1.0f : 1.0f;
  if (glm::length(pieceDir) < 1e-12f) sgn = 1.0f;
  for (size_t v = K; v < N; ++v) {
    double zz = z[v] + (h.empty() ? 0.0 : double(sgn) * bulge * radius * h[v]);
    P3[v] = vec3(F * glm::vec4(float(R.V[v].x), float(R.V[v].y), float(zz), 1));
  }
  for (size_t v = K; v < N; ++v) out.extra.push_back(P3[v]);
  out.tris = R.T;
  out.ok = true;
  return out;
}

// =====================================================================  caminho
void autoHandles(const std::vector<Ctrl>& c, bool closed, float smooth, size_t i, vec3& hin, vec3& hout) {
  size_t n = c.size();
  if (c[i].custom) { hin = c[i].hin; hout = c[i].hout; return; }
  if (c[i].corner || n < 2) { hin = hout = vec3(0); return; }
  bool hasPrev = closed || i > 0, hasNext = closed || i + 1 < n;
  vec3 P = c[i].p;
  vec3 A = hasPrev ? c[(i + n - 1) % n].p : P, B = hasNext ? c[(i + 1) % n].p : P;
  vec3 T = (B - A) * 0.5f;
  float s = std::clamp(smooth, 0.0f, 1.0f);
  float la = glm::distance(P, A), lb = glm::distance(P, B);
  float tl = glm::length(T);
  if (tl < 1e-12f) { hin = hout = vec3(0); return; }
  vec3 dir = T / tl;
  hin = -dir * (la / 3.0f) * s;
  hout = dir * (lb / 3.0f) * s;
  if (!hasPrev) hin = vec3(0);
  if (!hasNext) hout = vec3(0);
}

PathResult buildPath(const Context& ctx, const std::vector<Ctrl>& c, const Params& p) {
  PathResult R;
  size_t n = c.size();
  bool closed = p.closed;
  if (n < 2 || (closed && n < 3)) { R.error = closed ? "coloque pelo menos 3 pontos" : "coloque pelo menos 2 pontos"; return R; }
  for (auto& q : c)
    if (q.tri < 0 || size_t(q.tri) >= ctx.mesh().triCount()) { R.error = "ponto fora da peça"; return R; }
  size_t S = closed ? n : n - 1;
  float chord = 0;
  for (size_t i = 0; i < S; ++i) chord += glm::distance(c[i].p, c[(i + 1) % n].p);
  float h = std::max(ctx.avgEdge() * 0.6f, chord / 900.0f);
  h = std::max(h, 1e-4f);
  SurfaceCut sc(ctx.mesh());
  auto project = [&](std::vector<vec3>& pts, float r) {
    for (size_t k = 1; k + 1 < pts.size(); ++k) {
      vec3 q;
      if (ctx.closest(pts[k], r, &q) >= 0) pts[k] = q;
    }
  };
  auto relax = [&](std::vector<vec3>& pts, int iters, float blend) {
    for (int it = 0; it < iters; ++it) {
      for (size_t k = 1; k + 1 < pts.size(); ++k) {
        vec3 tgt = glm::mix(pts[k], (pts[k - 1] + pts[k + 1]) * 0.5f, blend);
        vec3 q;
        if (ctx.closest(tgt, h * 4.0f, &q) >= 0) pts[k] = q;
      }
    }
  };
  auto straight = [&](size_t i, bool& ok) {
    const Ctrl &a = c[i], &b = c[(i + 1) % n];
    std::vector<vec3> s{a.p};
    auto tr = sc.trace({a.p, b.p}, {a.tri, b.tri}, false);
    ok = tr.ok;
    if (tr.ok) for (auto& nd : tr.nodes) s.push_back(nd.p);
    s.push_back(b.p);
    return s;
  };
  auto surface = [&](size_t i, bool& ok) {
    const Ctrl &a = c[i], &b = c[(i + 1) % n];
    std::vector<vec3> s = ctx.edgePath(a.p, a.tri, b.p, b.tri);
    if (s.size() < 2) return straight(i, ok);
    ok = true;
    s = resample(s, h);
    relax(s, 40, 0.5f);
    return resample(s, h);
  };
  for (size_t i = 0; i < S; ++i) {
    bool ok = true;
    std::vector<vec3> seg;
    if (p.path == Path::Straight) seg = straight(i, ok);
    else {
      seg = surface(i, ok);
      if (p.path == Path::Smooth && ok && seg.size() >= 2) {
        vec3 hi0, ho0, hi1, ho1;
        autoHandles(c, closed, p.smooth, i, hi0, ho0);
        autoHandles(c, closed, p.smooth, (i + 1) % n, hi1, ho1);
        vec3 B0 = c[i].p, B1 = c[i].p + ho0, B2 = c[(i + 1) % n].p + hi1, B3 = c[(i + 1) % n].p;
        size_t m = seg.size();
        std::vector<vec3> cur(m);
        for (size_t k = 0; k < m; ++k) {
          float t = m > 1 ? float(k) / float(m - 1) : 0.0f, u = 1 - t;
          vec3 q = u * u * u * B0 + 3 * u * u * t * B1 + 3 * u * t * t * B2 + t * t * t * B3;
          vec3 g = seg[k];
          float r = glm::distance(q, g) + h * 2.0f;
          vec3 sp;
          cur[k] = (ctx.closest(q, r, &sp) >= 0 && glm::distance(sp, g) <= r) ? sp : g;
        }
        cur.front() = B0;
        cur.back() = B3;
        relax(cur, 3, 0.3f);
        seg = resample(cur, h);
      }
    }
    if (!ok) R.badSegs.push_back(int(i));
    size_t start = R.pts.empty() ? 0 : 1;  // o primeiro ponto do trecho é o último do anterior
    for (size_t k = start; k < seg.size(); ++k) { R.pts.push_back(seg[k]); R.segOf.push_back(int(i)); }
  }
  if (closed && R.pts.size() > 1 && glm::distance(R.pts.front(), R.pts.back()) < 1e-6f) { R.pts.pop_back(); R.segOf.pop_back(); }
  // suavização global extra (laço inteiro), pontos de controle fixos — só nos modos novos
  if (p.path != Path::Straight && p.smooth > 0.01f && R.pts.size() > 4) {
    int iters = int(std::round(p.smooth * 12));
    std::vector<uint8_t> fixedPt(R.pts.size(), 0);
    for (auto& q : c) {
      float bd = 1e30f;
      size_t bi = 0;
      for (size_t k = 0; k < R.pts.size(); ++k) {
        float d = glm::distance(R.pts[k], q.p);
        if (d < bd) { bd = d; bi = k; }
      }
      if (q.corner || p.path == Path::Surface) fixedPt[bi] = 1;
    }
    size_t N = R.pts.size();
    for (int it = 0; it < iters; ++it)
      for (size_t k = 0; k < N; ++k) {
        if (fixedPt[k] || (!closed && (k == 0 || k + 1 == N))) continue;
        vec3 prv = R.pts[(k + N - 1) % N], nxt = R.pts[(k + 1) % N];
        vec3 tgt = glm::mix(R.pts[k], (prv + nxt) * 0.5f, 0.5f);
        vec3 q;
        if (ctx.closest(tgt, h * 4.0f, &q) >= 0) R.pts[k] = q;
      }
  }
  R.normal = newell(R.pts, &R.center);
  if (!closed) {  // linha: normal média da superfície nos pontos
    vec3 an(0);
    for (auto& q : c) an += ctx.mesh().faceNormal(q.tri);
    if (glm::length(an) > 1e-9f) R.normal = glm::normalize(an);
  }
  // deslocar o contorno sobre a superfície (só no modo tampa; nos outros é feito no plano do corte)
  if (std::abs(p.offset) > 1e-5f && p.mode == Mode::Surface && closed) {
    size_t N = R.pts.size();
    std::vector<vec3> np = R.pts, dirs(N, vec3(0));
    float sgn = 0;
    for (size_t k = 0; k < N; ++k) {
      vec3 t = R.pts[(k + 1) % N] - R.pts[(k + N - 1) % N], sp;
      int tri = ctx.closest(R.pts[k], h * 2.0f, &sp);
      vec3 n = tri >= 0 ? ctx.mesh().faceNormal(tri) : R.normal;
      vec3 out = glm::cross(t, n);  // tangente à superfície, perpendicular ao caminho
      if (glm::length(out) < 1e-12f) continue;
      dirs[k] = glm::normalize(out);
      sgn += glm::dot(dirs[k], R.pts[k] - R.center);
    }
    float s = sgn < 0 ? -1.0f : 1.0f;  // positivo = para fora do centro do laço
    for (size_t k = 0; k < N; ++k) {
      if (glm::length(dirs[k]) < 0.5f) continue;
      vec3 q = R.pts[k] + dirs[k] * (s * p.offset), sp;
      np[k] = ctx.closest(q, std::abs(p.offset) * 2 + h * 4, &sp) >= 0 ? sp : q;
    }
    R.pts.swap(np);
  }
  // nós e cruzamentos
  std::vector<std::pair<int, int>> rep;
  int u = declutter(R.pts, &R.segOf, closed, h * 0.1f, p.untangle, &rep, &R.marks, h * 4.0f);
  for (auto& [a, b] : rep) { R.badSegs.push_back(a); R.badSegs.push_back(b); }
  std::sort(R.badSegs.begin(), R.badSegs.end());
  R.badSegs.erase(std::unique(R.badSegs.begin(), R.badSegs.end()), R.badSegs.end());
  if (u < 0) {
    R.error = "o contorno se cruza (trecho destacado em vermelho)";
    R.hint = "Mova o ponto destacado para desfazer o cruzamento ou ligue “Desembaraçar automaticamente”.";
    return R;
  }
  R.untangled = u;
  for (auto& q : R.pts) {  // pontos médios criados ao desfazer nós voltam para a superfície
    vec3 sp;
    if (ctx.closest(q, h * 8.0f, &sp) >= 0) q = sp;
  }
  if (R.pts.size() < 3) { R.error = "o contorno ficou pequeno demais"; return R; }
  R.ok = true;
  return R;
}

std::string hintFor(const std::string& e, const Params& p) {
  auto has = [&](const char* s) { return e.find(s) != std::string::npos; };
  if (has("aberta") || has("defeito")) return "A malha está aberta perto do contorno: use Verificar e reparar (Q) → Reparar automaticamente, ou o modo “Atravessar tudo”.";
  if (has("não separa")) return "O contorno precisa dar a volta completa (ex.: em volta do braço) ou envolver uma área. Feche o laço ou use “Atravessar tudo”.";
  if (has("cruza") || has("duas vezes")) return "Afaste as partes do contorno que ficaram muito perto, ligue “Desembaraçar automaticamente” ou aumente a suavização.";
  if (has("ligar dois pontos") || has("seguir a superfície")) return "Coloque mais pontos nesse trecho ou use o caminho “Pela superfície”.";
  if (has("tampa")) return "Reduza o Bojo, troque a tampa para Plana ou use mais pontos no contorno.";
  if (has("nada")) return "Aumente a profundidade, confira a direção do corte ou desloque o contorno.";
  if (has("encolheu")) return "Diminua o deslocamento negativo (o contorno encolheu até sumir).";
  if (p.mode == Mode::Surface) return "Tente o modo “Atravessar tudo”, que não depende da superfície, ou aumente a suavização.";
  return "Confira se a peça está fechada (Verificar e reparar) e se o contorno pega a peça.";
}

// =====================================================================  sólido de corte (atravessar / profundidade)
namespace {
// desloca um polígono 2D fechado (offset > 0 cresce)
std::vector<glm::dvec2> offset2D(const std::vector<glm::dvec2>& P, double off) {
  size_t K = P.size();
  if (std::abs(off) < 1e-9 || K < 3) return P;
  double s = polyArea(P, K) >= 0 ? 1.0 : -1.0;  // CCW: normal externa = (dy, -dx)
  std::vector<glm::dvec2> out(K);
  for (size_t k = 0; k < K; ++k) {
    glm::dvec2 a = P[(k + K - 1) % K], b = P[k], c = P[(k + 1) % K];
    glm::dvec2 e1 = b - a, e2 = c - b;
    glm::dvec2 n1 = glm::length(e1) > 1e-12 ? glm::normalize(glm::dvec2(e1.y, -e1.x)) * s : glm::dvec2(0);
    glm::dvec2 n2 = glm::length(e2) > 1e-12 ? glm::normalize(glm::dvec2(e2.y, -e2.x)) * s : glm::dvec2(0);
    glm::dvec2 m = n1 + n2;
    double ml = glm::length(m);
    if (ml < 1e-9) { out[k] = b + n2 * off; continue; }
    m /= ml;
    double cosh = std::max(0.35, glm::dot(m, n2));  // limita o "bico" em cantos agudos
    out[k] = b + m * (off / cosh);
  }
  return out;
}

int untangle2D(std::vector<glm::dvec2>& P) {
  std::vector<vec3> p3(P.size());
  for (size_t k = 0; k < P.size(); ++k) p3[k] = vec3(float(P[k].x), float(P[k].y), 0);
  double per = 0;
  for (size_t k = 0; k < P.size(); ++k) per += glm::distance(P[k], P[(k + 1) % P.size()]);
  int u = declutter(p3, nullptr, true, float(per * 1e-5), true, nullptr, nullptr);
  P.resize(p3.size());
  for (size_t k = 0; k < p3.size(); ++k) P[k] = {p3[k].x, p3[k].y};
  return u;
}

// prisma do polígono entre z0 e z1 (no referencial F); fundo opcionalmente abaulado
bool prism(const std::vector<glm::dvec2>& poly, const mat4& F, double z0, double z1, double bulgeBottom, Mesh& out, std::string& err) {
  size_t K = poly.size();
  Tri2D R;
  R.boundary = K;
  R.V = poly;
  if (!triangulate(R)) { err = "o contorno projetado na direção do corte se cruza"; return false; }
  Tri2D B = R;
  double area = std::abs(polyArea(poly, K)), per = 0;
  for (size_t k = 0; k < K; ++k) per += glm::distance(poly[k], poly[(k + 1) % K]);
  std::vector<double> h;
  if (std::abs(bulgeBottom) > 1e-6) {
    refine(B, std::max(per / double(K) * 1.6, std::sqrt(area) / 22.0), 6000);
    h = domeProfile(B);
  }
  out = Mesh();
  // topo: vértices 0..K-1 ; fundo: K..K+B.V.size()-1
  for (size_t k = 0; k < K; ++k) out.V.push_back(vec3(F * glm::vec4(float(poly[k].x), float(poly[k].y), float(z1), 1)));
  uint32_t b0 = uint32_t(out.V.size());
  for (size_t v = 0; v < B.V.size(); ++v) {
    double z = z0 - (h.empty() ? 0.0 : bulgeBottom * h[v]);
    out.V.push_back(vec3(F * glm::vec4(float(B.V[v].x), float(B.V[v].y), float(z), 1)));
  }
  for (auto& t : R.T) out.F.insert(out.F.end(), {t[0], t[1], t[2]});                       // topo (normal +z)
  for (auto& t : B.T) out.F.insert(out.F.end(), {b0 + t[0], b0 + t[2], b0 + t[1]});        // fundo (normal −z)
  bool ccw = polyArea(poly, K) > 0;
  for (size_t k = 0; k < K; ++k) {
    uint32_t a = uint32_t(k), b = uint32_t((k + 1) % K);
    uint32_t A = a, Bt = b, C = b0 + b, D = b0 + a;
    if (ccw) out.F.insert(out.F.end(), {A, D, C, A, C, Bt});
    else out.F.insert(out.F.end(), {A, Bt, C, A, C, D});
  }
  if (out.volume() < 0)
    for (size_t t = 0; t < out.triCount(); ++t) std::swap(out.F[3 * t + 1], out.F[3 * t + 2]);
  return true;
}
// faixa (paredes) ao longo do caminho, só para a prévia da faca/cortador
Mesh ribbon(const std::vector<glm::dvec2>& pl, bool closed, const mat4& F, double z0, double z1) {
  Mesh out;
  size_t n = pl.size();
  if (n < 2) return out;
  for (auto& q : pl) {
    out.V.push_back(vec3(F * glm::vec4(float(q.x), float(q.y), float(z0), 1)));
    out.V.push_back(vec3(F * glm::vec4(float(q.x), float(q.y), float(z1), 1)));
  }
  size_t S = closed ? n : n - 1;
  for (size_t k = 0; k < S; ++k) {
    uint32_t a = uint32_t(2 * k), b = uint32_t(2 * ((k + 1) % n));
    out.F.insert(out.F.end(), {a, b, b + 1, a, b + 1, a + 1});
  }
  return out;
}
}  // namespace

// =====================================================================  fenda (v1.5)
namespace {
// sólido extrudado de um contorno 2D (triangulado) com alturas por vértice; F = referencial (z = direção do corte)
struct Outline {
  std::vector<glm::dvec2> v;
  std::vector<double> z;
  std::vector<std::array<int, 3>> tri;
  std::vector<std::vector<int>> loops;
  int add(glm::dvec2 p, double zz) { v.push_back(p); z.push_back(zz); return int(v.size()) - 1; }
};
double loopArea(const Outline& o, const std::vector<int>& L) {
  double a = 0;
  for (size_t i = 0; i < L.size(); ++i) {
    const auto &p = o.v[size_t(L[i])], &q = o.v[size_t(L[(i + 1) % L.size()])];
    a += p.x * q.y - q.x * p.y;
  }
  return a * 0.5;
}
Mesh extrude(Outline o, const mat4& F, const std::function<double(double)>& top, const std::function<double(double)>& bot) {
  Mesh m;
  for (size_t i = 0; i < o.v.size(); ++i) {
    m.V.push_back(vec3(F * glm::vec4(float(o.v[i].x), float(o.v[i].y), float(top(o.z[i])), 1)));
    m.V.push_back(vec3(F * glm::vec4(float(o.v[i].x), float(o.v[i].y), float(bot(o.z[i])), 1)));
  }
  for (auto t : o.tri) {
    const auto &a = o.v[size_t(t[0])], &b = o.v[size_t(t[1])], &c = o.v[size_t(t[2])];
    double ar = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::abs(ar) < 1e-14) continue;
    if (ar < 0) std::swap(t[1], t[2]);
    m.F.insert(m.F.end(), {uint32_t(2 * t[0]), uint32_t(2 * t[1]), uint32_t(2 * t[2])});
    m.F.insert(m.F.end(), {uint32_t(2 * t[2] + 1), uint32_t(2 * t[1] + 1), uint32_t(2 * t[0] + 1)});
  }
  // contorno externo anti-horário, furos horário
  size_t outer = 0;
  for (size_t k = 1; k < o.loops.size(); ++k)
    if (std::abs(loopArea(o, o.loops[k])) > std::abs(loopArea(o, o.loops[outer]))) outer = k;
  for (size_t k = 0; k < o.loops.size(); ++k) {
    auto L = o.loops[k];
    double a = loopArea(o, L);
    if ((k == outer) != (a > 0)) std::reverse(L.begin(), L.end());
    for (size_t i = 0; i < L.size(); ++i) {
      uint32_t ta = uint32_t(2 * L[i]), tb = uint32_t(2 * L[(i + 1) % L.size()]);
      m.F.insert(m.F.end(), {ta, ta + 1, tb + 1, ta, tb + 1, tb});
    }
  }
  return m;
}
// normais 2D com esquadro limitado
std::vector<glm::dvec2> normals2D(const std::vector<glm::dvec2>& pl, bool closed) {
  size_t n = pl.size();
  std::vector<glm::dvec2> N(n, glm::dvec2(0, 1));
  auto segN = [&](size_t a, size_t b) {
    glm::dvec2 t = pl[b] - pl[a];
    double l = glm::length(t);
    return l > 1e-12 ? glm::dvec2(-t.y, t.x) / l : glm::dvec2(0);
  };
  for (size_t i = 0; i < n; ++i) {
    glm::dvec2 a(0), b(0);
    if (i > 0 || closed) a = segN((i + n - 1) % n, i);
    if (i + 1 < n || closed) b = segN(i, (i + 1) % n);
    glm::dvec2 m = a + b;
    if (glm::length(m) < 1e-9) m = glm::length(b) > 0 ? b : a;
    if (glm::length(m) < 1e-9) continue;
    m = glm::normalize(m);
    double c = glm::length(b) > 0 ? glm::dot(m, b) : 1.0;
    N[i] = m / std::max(0.5, c);
  }
  return N;
}
// apara (m > 0) ou estende (m < 0) uma ponta da polilinha
void trimFront(std::vector<glm::dvec2>& pl, std::vector<double>& z, double m) {
  if (pl.size() < 2 || std::abs(m) < 1e-9) return;
  if (m < 0) {
    glm::dvec2 t = pl[0] - pl[1];
    if (glm::length(t) < 1e-12) return;
    pl.insert(pl.begin(), pl[0] + glm::normalize(t) * (-m));
    z.insert(z.begin(), z[0]);
    return;
  }
  while (pl.size() >= 2) {
    double l = glm::length(pl[1] - pl[0]);
    if (l > m) {
      double f = m / l;
      pl[0] = glm::mix(pl[0], pl[1], f);
      z[0] = z[0] + (z[1] - z[0]) * f;
      return;
    }
    m -= l;
    pl.erase(pl.begin());
    z.erase(z.begin());
  }
}
void trimBack(std::vector<glm::dvec2>& pl, std::vector<double>& z, double m) {
  std::reverse(pl.begin(), pl.end());
  std::reverse(z.begin(), z.end());
  trimFront(pl, z, m);
  std::reverse(pl.begin(), pl.end());
  std::reverse(z.begin(), z.end());
}
Mesh slabMesh(const std::vector<glm::dvec2>& pl, const std::vector<double>& zs, bool closed, double h, bool round, const mat4& F,
              const std::function<double(double)>& top, const std::function<double(double)>& bot) {
  Outline o;
  size_t n = pl.size();
  auto N = normals2D(pl, closed);
  if (closed) {
    std::vector<int> O(n), I(n);
    for (size_t i = 0; i < n; ++i) {
      O[i] = o.add(pl[i] + N[i] * h, zs[i]);
      I[i] = o.add(pl[i] - N[i] * h, zs[i]);
    }
    for (size_t i = 0; i < n; ++i) {
      size_t j = (i + 1) % n;
      o.tri.push_back({O[i], I[i], I[j]});
      o.tri.push_back({O[i], I[j], O[j]});
    }
    o.loops = {O, I};
    std::reverse(o.loops[1].begin(), o.loops[1].end());
    return extrude(o, F, top, bot);
  }
  std::vector<int> L(n), M(n), R(n);
  for (size_t i = 0; i < n; ++i) {
    L[i] = o.add(pl[i] + N[i] * h, zs[i]);
    M[i] = o.add(pl[i], zs[i]);
    R[i] = o.add(pl[i] - N[i] * h, zs[i]);
  }
  for (size_t i = 0; i + 1 < n; ++i) {
    o.tri.push_back({L[i], M[i], M[i + 1]});
    o.tri.push_back({L[i], M[i + 1], L[i + 1]});
    o.tri.push_back({M[i], R[i], R[i + 1]});
    o.tri.push_back({M[i], R[i + 1], M[i + 1]});
  }
  auto arc = [&](size_t i, glm::dvec2 fwd, int from, int to) {  // meia-volta de "from" até "to" passando por fwd
    std::vector<int> pts;
    glm::dvec2 a = o.v[size_t(from)] - pl[i];
    double r = glm::length(a);
    if (r < 1e-12) return pts;
    a /= r;
    const int K = 8;
    for (int k = 1; k < K; ++k) {
      double t = k * 3.14159265358979 / K;
      pts.push_back(o.add(pl[i] + (a * std::cos(t) + fwd * std::sin(t)) * r, zs[i]));
    }
    int prev = from;
    for (int q : pts) { o.tri.push_back({M[i], prev, q}); prev = q; }
    o.tri.push_back({M[i], prev, to});
    return pts;
  };
  glm::dvec2 te = glm::normalize(pl[n - 1] - pl[n - 2]), ts = glm::normalize(pl[0] - pl[1]);
  std::vector<int> B;
  for (size_t i = 0; i < n; ++i) B.push_back(L[i]);
  if (round) { auto a = arc(n - 1, te, L[n - 1], R[n - 1]); B.insert(B.end(), a.begin(), a.end()); }
  else B.push_back(M[n - 1]);
  for (size_t i = n; i-- > 0;) B.push_back(R[i]);
  if (round) { auto a = arc(0, ts, R[0], L[0]); B.insert(B.end(), a.begin(), a.end()); }
  else B.push_back(M[0]);
  o.loops = {B};
  return extrude(o, F, top, bot);
}
Mesh cylinderAt(glm::dvec2 c, double z, double r, const mat4& F, const std::function<double(double)>& top,
                const std::function<double(double)>& bot) {
  Outline o;
  int ci = o.add(c, z);
  std::vector<int> ring;
  const int K = 20;
  for (int k = 0; k < K; ++k) {
    double t = k * 6.28318530717958 / K;
    ring.push_back(o.add(c + glm::dvec2(std::cos(t), std::sin(t)) * r, z));
  }
  for (int k = 0; k < K; ++k) o.tri.push_back({ci, ring[size_t(k)], ring[size_t((k + 1) % K)]});
  o.loops = {ring};
  return extrude(o, F, top, bot);
}
}  // namespace

static Result slitCut(const Context& ctx, const std::vector<Ctrl>& c, const Params& p, Result res) {
  const Mesh& M = ctx.mesh();
  res.slit = true;
  bool depthMode = p.mode == Mode::Depth;
  vec3 d = glm::length(p.dir) > 1e-6f ? glm::normalize(p.dir) : res.path.normal;
  vec3 an(0);
  for (auto& q : c)
    if (q.tri >= 0 && size_t(q.tri) < M.triCount()) an += M.faceNormal(size_t(q.tri));
  if (depthMode && glm::dot(an, d) < 0) d = -d;  // d aponta para fora da superfície
  mat4 F = frameZ(res.path.center, d), inv = glm::inverse(F);
  std::vector<glm::dvec2> pl;
  std::vector<double> zs;
  for (auto& q : res.path.pts) {
    vec3 l = vec3(inv * glm::vec4(q, 1));
    pl.push_back({l.x, l.y});
    zs.push_back(l.z);
  }
  bool closed = p.closed;
  double mA = p.slitMarginA, mB = p.slitMarginB;
  if (closed && (mA > 1e-6 || mB > 1e-6)) {  // laço com margem: abre uma ponte em volta do 1º ponto
    pl.push_back(pl.front());
    zs.push_back(zs.front());
    closed = false;
    mA = std::max(0.0, mA);
    mB = std::max(0.0, mB);
  }
  if (!closed) {
    trimFront(pl, zs, mA);
    trimBack(pl, zs, mB);
  }
  // remove pontos coincidentes
  for (size_t i = 1; i < pl.size();)
    if (glm::length(pl[i] - pl[i - 1]) < 1e-6) { pl.erase(pl.begin() + long(i)); zs.erase(zs.begin() + long(i)); }
    else ++i;
  if (pl.size() < 2 || (closed && pl.size() < 3)) {
    res.error = "a fenda ficou curta demais (as margens são maiores que o contorno)";
    res.hint = "Diminua a margem no início/fim.";
    return res;
  }
  double h = std::max(0.025, double(p.slitGap) * 0.5);
  double pmin = 1e30, pmax = -1e30;
  AABB bb = M.bbox();
  for (int k = 0; k < 8; ++k) {
    vec3 corner((k & 1) ? bb.hi.x : bb.lo.x, (k & 2) ? bb.hi.y : bb.lo.y, (k & 4) ? bb.hi.z : bb.lo.z);
    double z = (inv * glm::vec4(corner, 1)).z;
    pmin = std::min(pmin, z);
    pmax = std::max(pmax, z);
  }
  double margin = std::max(1.0, double(bb.diag()) * 0.02);
  double topA = std::max(0.5, double(ctx.avgEdge()) * 1.5);
  float depth = std::max(0.05f, p.depth);
  std::function<double(double)> top, bot;
  if (depthMode) {
    top = [topA](double z) { return z + topA; };
    bot = [depth](double z) { return z - depth; };
  } else {
    top = [pmax, margin](double) { return pmax + margin; };
    bot = [pmin, margin](double) { return pmin - margin; };
  }
  Mesh slab = slabMesh(pl, zs, closed, h, p.slitRound, F, top, bot);
  std::vector<Mesh> extra;
  if (!closed && p.slitRound && p.slitRelief > h + 1e-4) {  // alívio nas pontas que ficam dentro da peça
    if (mA >= 0) extra.push_back(cylinderAt(pl.front(), zs.front(), p.slitRelief, F, top, bot));
    if (mB >= 0) extra.push_back(cylinderAt(pl.back(), zs.back(), p.slitRelief, F, top, bot));
  }
  Mesh cutter = slab;
  if (!extra.empty()) {
    std::vector<const Mesh*> all = {&slab};
    for (auto& e : extra) all.push_back(&e);
    auto u = boolean::unionAll(all);
    if (u.ok && !u.mesh.empty()) cutter = std::move(u.mesh);
  }
  auto s = boolean::split(M, cutter, false);
  if (!s.ok) {
    res.error = s.error.empty() ? "a booleana da fenda falhou" : s.error;
    res.hint = "Aumente a folga da fenda, suavize o contorno ou troque a direção.";
    return res;
  }
  if (s.a.empty()) {
    res.error = "a fenda não pega nada da peça";
    res.hint = hintFor("nada", p);
    return res;
  }
  auto fix = [&](Mesh& m, bool& solid) {
    Mesh w = weld(m.V, m.F);
    if (check(w).watertight || !check(m).watertight) m = std::move(w);
    solid = check(m).watertight;
    if (!solid) {
      Mesh sp = splitNonManifold(m);
      if (check(sp).watertight) { m = std::move(sp); solid = true; }
    }
    if (!solid) {
      int nfill = 0;
      Mesh f = fixOrientation(fillHoles(m, &nfill));
      if (check(f).watertight) { m = std::move(f); solid = true; res.notes.push_back("malha da fenda fechada automaticamente"); }
    }
  };
  fix(s.a, res.pieceSolid);
  fix(s.b, res.restSolid);
  res.compBefore = int(components(M));
  res.compAfter = int(components(s.b));
  res.separates = res.compAfter > res.compBefore;
  if (res.separates)
    res.notes.push_back("a fenda separa a peça em " + std::to_string(res.compAfter) + " partes" +
                        (p.keepJoined ? " — reduza a profundidade/aumente as margens (ou use o corte normal)" : ""));
  res.cutter = std::move(cutter);
  res.piece = std::move(s.a);
  res.rest = std::move(s.b);
  res.ok = true;
  return res;
}

FitResult fitJoined(const Context& ctx, const std::vector<Ctrl>& c, const Params& p) {
  FitResult F;
  F.params = p;
  F.result = compute(ctx, c, p);
  if (!F.result.ok) { F.note = F.result.error; return F; }
  if (!F.result.separates) { F.ok = true; F.note = "a fenda já mantém a peça unida"; return F; }
  // 1) profundidade
  Params q = p;
  vec3 d = glm::length(p.dir) > 1e-6f ? glm::normalize(p.dir) : F.result.path.normal;
  AABB bb = ctx.mesh().bbox();
  float ext = 0;
  for (int k = 0; k < 8; ++k) {
    vec3 corner((k & 1) ? bb.hi.x : bb.lo.x, (k & 2) ? bb.hi.y : bb.lo.y, (k & 4) ? bb.hi.z : bb.lo.z);
    ext = std::max(ext, std::abs(glm::dot(corner - bb.center(), d)) * 2.0f);
  }
  if (q.mode != Mode::Depth) { q.mode = Mode::Depth; q.depth = ext * 0.6f; }
  else q.depth *= 0.75f;
  for (int it = 0; it < 9; ++it) {
    Result r = compute(ctx, c, q);
    if (r.ok && !r.separates) {
      F.ok = true; F.params = q; F.result = std::move(r);
      char b[96];
      std::snprintf(b, sizeof b, "profundidade reduzida para %.1f mm", q.depth);
      F.note = b;
      return F;
    }
    q.depth *= 0.72f;
  }
  // 2) margens nas pontas
  float L = length(F.result.path.pts, p.closed);
  for (int k = 1; k <= 5; ++k) {
    q = p;
    q.slitMarginA = std::max(0.0f, p.slitMarginA) + L * 0.07f * k;
    q.slitMarginB = std::max(0.0f, p.slitMarginB) + L * 0.07f * k;
    Result r = compute(ctx, c, q);
    if (r.ok && !r.separates) {
      F.ok = true; F.params = q; F.result = std::move(r);
      char b[96];
      std::snprintf(b, sizeof b, "margens aumentadas para %.1f mm", q.slitMarginA);
      F.note = b;
      return F;
    }
  }
  F.note = "não consegui manter a peça unida com esta fenda — use o corte normal ou mude o contorno";
  return F;
}

// =====================================================================  cálculo completo
Result compute(const Context& ctx, const std::vector<Ctrl>& c, const Params& p) {
  Result res;
  const Mesh& M = ctx.mesh();
  res.path = buildPath(ctx, c, p);
  if (!res.path.ok) {
    res.error = res.path.error;
    res.hint = res.path.hint.empty() ? hintFor(res.error, p) : res.path.hint;
    return res;
  }
  if (p.slit) return slitCut(ctx, c, p, std::move(res));
  auto finish = [&](Mesh a, Mesh b) {
    if (p.flip) std::swap(a, b);
    auto fix = [&](Mesh& m, bool& solid, const char* nm) {
      if (!m.empty()) {  // soldado (padrão) ou como o motor gerou — fica o que fecha
        Mesh w = weld(m.V, m.F);
        if (check(w).watertight || !check(m).watertight) m = std::move(w);
      }
      solid = check(m).watertight;
      if (!solid && !m.empty()) {  // toques por aresta/vértice depois da solda: separa sem mudar a forma
        Mesh sp = splitNonManifold(m);
        if (check(sp).watertight) { m = std::move(sp); solid = true; return; }
      }
      if (!solid && !m.empty()) {
        int nfill = 0;
        Mesh f = fixOrientation(fillHoles(m, &nfill));
        if (!check(f).watertight) { std::vector<std::string> log; f = repair(m, log); }
        if (check(f).watertight) {
          m = std::move(f);
          solid = true;
          res.notes.push_back(std::string("malha d") + nm + " fechada automaticamente");
        }
      }
    };
    fix(a, res.pieceSolid, "o recorte");
    fix(b, res.restSolid, "o resto");
    res.piece = std::move(a);
    res.rest = std::move(b);
    res.ok = true;
  };

  if (p.mode == Mode::Surface) {
    if (!p.closed) {
      res.error = "uma linha aberta não fecha uma região na superfície";
      res.hint = "Feche o laço (clique no primeiro ponto) ou use “Atravessar tudo” / “Até profundidade”.";
      return res;
    }
    // caminho denso para o traçado fino (espaçamento do refinamento local)
    std::vector<vec3> P0 = res.path.pts;
    float perim = length(P0, true);
    float ml0 = std::max(perim / 120.0f, M.bbox().diag() / 5000.0f);
    CapFn capFn;
    bool custom = p.cap != Cap::Flat || std::abs(p.bulge) > 1e-4f;
    if (custom) capFn = [&](const std::vector<vec3>& loop, const vec3& pd) { return makeCap(loop, pd, p.cap, p.bulge); };
    // tentativas: a 1ª é a fiel; se falhar, simplifica cantos e alisa um pouco (e avisa)
    struct Try { float ml, sep; int relax; };
    std::vector<Try> tries = {{ml0, 1.6f, 0}};
    if (p.path != Path::Straight) tries.insert(tries.end(), {{ml0, 3.0f, 3}, {ml0 * 1.8f, 3.0f, 8}});
    SurfaceCut::Cut cut;
    std::string firstErr;
    int used = -1, u0 = 0;
    for (size_t ti = 0; ti < tries.size(); ++ti) {
      std::vector<vec3> P;
      float ml = tries[ti].ml;
      if (p.path != Path::Straight) {
        std::vector<vec3> loop = P0;
        loop.push_back(P0.front());
        P = resample(loop, ml * 0.9f);
        P.pop_back();
        for (int it = 0; it < tries[ti].relax; ++it)
          for (size_t k = 0; k < P.size(); ++k) {
            vec3 tgt = (P[(k + P.size() - 1) % P.size()] + P[(k + 1) % P.size()]) * 0.5f, q;
            if (ctx.closest(tgt, ml * 4.0f, &q) >= 0) P[k] = q;
          }
        int u = declutter(P, nullptr, true, ml * tries[ti].sep, true, nullptr, nullptr);
        if (ti == 0) u0 = u;
      } else {
        for (auto& q : c) P.push_back(q.p);  // exatamente como antes
      }
      cut = surfaceLoopCutEx(M, P, custom ? &capFn : nullptr);
      if (cut.ok) { used = int(ti); break; }
      if (ti == 0) firstErr = cut.error;
    }
    if (u0 > 0) res.notes.push_back("cantos muito agudos foram arredondados levemente (" + std::to_string(u0) + ")");
    if (used > 0) res.notes.push_back("o traçado fiel falhou (" + firstErr + "); usei uma versão um pouco mais suave do contorno");
    if (!cut.ok) {
      res.error = firstErr.empty() ? cut.error : firstErr;
      res.hint = hintFor(res.error, p);
      return res;
    }
    res.cutter = cut.cap;
    finish(std::move(cut.piece), std::move(cut.rest));
    if (custom && res.ok) {
      std::vector<vec3> sg;
      cleanup::selfIntersections(p.flip ? res.rest : res.piece, &sg, 400, 600000);
      float tol = ml0 * 0.05f;
      int real = 0;
      for (size_t k = 0; k + 1 < sg.size(); k += 2)
        if (glm::distance(sg[k], sg[k + 1]) > tol) ++real;  // ignora toques pontuais (degenerados)
      if (real > 0) res.notes.push_back("a tampa encosta ou atravessa a superfície da peça — reduza o Bojo");
    }
    return res;
  }

  // ---- atravessar tudo / até profundidade: sólido de corte + booleana
  vec3 d = glm::length(p.dir) > 1e-6f ? glm::normalize(p.dir) : res.path.normal;
  vec3 an(0);
  for (auto& q : c) an += M.faceNormal(q.tri);
  if (p.mode == Mode::Depth && glm::dot(an, d) < 0) d = -d;  // d aponta para fora da superfície
  vec3 ctr = res.path.center;
  mat4 F = frameZ(ctr, d), inv = glm::inverse(F);
  std::vector<glm::dvec2> poly;
  double zTop = -1e30, zLow = 1e30;
  for (auto& q : res.path.pts) {
    vec3 l = vec3(inv * glm::vec4(q, 1));
    poly.push_back({l.x, l.y});
    zTop = std::max(zTop, double(l.z));
    zLow = std::min(zLow, double(l.z));
  }
  double pmin = 1e30, pmax = -1e30;
  AABB bb = M.bbox();
  for (int k = 0; k < 8; ++k) {
    vec3 corner((k & 1) ? bb.hi.x : bb.lo.x, (k & 2) ? bb.hi.y : bb.lo.y, (k & 4) ? bb.hi.z : bb.lo.z);
    double z = (inv * glm::vec4(corner, 1)).z;
    pmin = std::min(pmin, z);
    pmax = std::max(pmax, z);
  }
  double margin = std::max(1.0, double(bb.diag()) * 0.02);
  size_t userN = 0;
  if (!p.closed) {  // linha: estende as pontas e fecha um lado inteiro
    if (poly.size() < 2) { res.error = "linha curta demais"; res.hint = "Coloque pelo menos 2 pontos."; return res; }
    double L = bb.diag() * 3.0 + 10;
    glm::dvec2 a = poly.front(), a2 = poly[std::min<size_t>(poly.size() - 1, 3)];
    glm::dvec2 b = poly.back(), b2 = poly[poly.size() - 1 - std::min<size_t>(poly.size() - 1, 3)];
    glm::dvec2 ta = glm::length(a - a2) > 1e-9 ? glm::normalize(a - a2) : glm::dvec2(1, 0);
    glm::dvec2 tb = glm::length(b - b2) > 1e-9 ? glm::normalize(b - b2) : glm::dvec2(-1, 0);
    glm::dvec2 ch = poly.back() - poly.front();
    if (glm::length(ch) < 1e-9) ch = glm::dvec2(1, 0);
    ch = glm::normalize(ch);
    glm::dvec2 side(-ch.y, ch.x);
    if (std::abs(p.offset) > 1e-6) {  // desloca a linha para o lado
      std::vector<glm::dvec2> moved = poly;
      for (size_t k = 0; k < poly.size(); ++k) {
        glm::dvec2 t = poly[std::min(k + 1, poly.size() - 1)] - poly[k == 0 ? 0 : k - 1];
        if (glm::length(t) < 1e-12) continue;
        t = glm::normalize(t);
        moved[k] = poly[k] + glm::dvec2(-t.y, t.x) * double(p.offset);
      }
      poly = moved;
    }
    userN = poly.size();
    std::vector<glm::dvec2> P;
    P.push_back(a + ta * L);
    P.insert(P.end(), poly.begin(), poly.end());
    P.push_back(b + tb * L);
    P.push_back(b + tb * L + side * L * 2.0);
    P.push_back(a + ta * L + side * L * 2.0);
    poly = P;
    untangle2D(poly);
  } else {
    untangle2D(poly);
    if (std::abs(p.offset) > 1e-6) {
      double a0 = std::abs(polyArea(poly, poly.size()));
      poly = offset2D(poly, p.offset);
      int u = untangle2D(poly);
      (void)u;
      if (poly.size() < 3 || std::abs(polyArea(poly, poly.size())) < a0 * 1e-4) {
        res.error = "o contorno encolheu até sumir";
        res.hint = hintFor(res.error, p);
        return res;
      }
    }
  }
  double z1 = pmax + margin, z0;
  double bulgeAmt = 0;
  if (p.mode == Mode::Through) z0 = pmin - margin;
  else {
    z0 = zLow - std::max(0.05f, p.depth);
    double area = std::abs(polyArea(poly, poly.size()));
    bulgeAmt = p.bulge * std::sqrt(area / 3.14159265);
  }
  auto cutterFor = [&](double off, Mesh& out) {
    std::vector<glm::dvec2> pp = p.closed ? offset2D(poly, off) : poly;
    if (p.closed && std::abs(off) > 1e-9) untangle2D(pp);
    if (!p.closed && std::abs(off) > 1e-9) {
      // linha: folga = desloca a parte do "lado" (pontos da linha) — aproximação: offset do polígono inteiro
      pp = offset2D(poly, off);
      untangle2D(pp);
    }
    std::string err;
    if (!prism(pp, F, z0, z1, bulgeAmt, out, err)) { res.error = err; return false; }
    return true;
  };
  Mesh cutter;
  if (!cutterFor(0, cutter)) { res.hint = "Use “Desembaraçar automaticamente”, mova os pontos ou troque a direção do corte."; return res; }
  if (p.closed) res.cutter = (p.mode == Mode::Depth && std::abs(bulgeAmt) > 1e-6) ? cutter : ribbon(poly, true, F, z0, z1);
  else {  // linha: só a faixa ao longo do que foi desenhado (+ um pouco nas pontas)
    std::vector<glm::dvec2> pl(poly.begin() + 1, poly.begin() + 1 + std::max<size_t>(userN, 2));
    double ext = std::max(2.0, double(bb.diag()) * 0.04);
    if (pl.size() >= 2) {
      glm::dvec2 t0 = pl[0] - pl[1], t1 = pl.back() - pl[pl.size() - 2];
      if (glm::length(t0) > 1e-9) pl.insert(pl.begin(), pl[0] + glm::normalize(t0) * ext);
      if (glm::length(t1) > 1e-9) pl.push_back(pl.back() + glm::normalize(t1) * ext);
    }
    res.cutter = ribbon(pl, false, F, z0, z1);
  }
  Mesh piece, rest;
  if (p.kerf > 1e-5f) {
    Mesh cIn, cOut;
    if (!cutterFor(-p.kerf * 0.5, cIn) || !cutterFor(p.kerf * 0.5, cOut)) { res.hint = hintFor(res.error, p); return res; }
    auto a = boolean::run(M, cIn, boolean::Op::Intersect, false);
    auto b = boolean::run(M, cOut, boolean::Op::Subtract, false);
    if (!a.ok || !b.ok) { res.error = !a.ok ? a.error : b.error; res.hint = hintFor(res.error, p); return res; }
    piece = std::move(a.mesh);
    rest = std::move(b.mesh);
  } else {
    auto s = boolean::split(M, cutter, false);
    if (!s.ok) { res.error = s.error.empty() ? "a booleana falhou" : s.error; res.hint = hintFor(res.error, p); return res; }
    piece = std::move(s.a);
    rest = std::move(s.b);
  }
  if (piece.empty() || rest.empty()) {
    res.error = piece.empty() ? "o corte não pega nada da peça" : "o corte pega a peça inteira";
    res.hint = hintFor("nada", p);
    return res;
  }
  finish(std::move(piece), std::move(rest));
  return res;
}

std::vector<Ctrl> mirrored(const Context& ctx, const std::vector<Ctrl>& c, int axis, float coord) {
  std::vector<Ctrl> out;
  float r = ctx.mesh().bbox().diag();
  for (auto it = c.rbegin(); it != c.rend(); ++it) {  // ordem invertida mantém o sentido do laço
    Ctrl q = *it;
    q.p[axis] = 2 * coord - q.p[axis];
    q.hin[axis] = -q.hin[axis];
    q.hout[axis] = -q.hout[axis];
    std::swap(q.hin, q.hout);
    vec3 sp;
    int t = ctx.closest(q.p, r * 0.05f, &sp);
    if (t < 0) t = ctx.closest(q.p, r, &sp);
    if (t < 0) continue;
    q.p = sp;
    q.tri = t;
    out.push_back(q);
  }
  return out;
}

// =====================================================================  vários contornos
namespace {
float segDist(const std::vector<vec3>& A, const std::vector<vec3>& B) {
  float best = 1e30f;
  for (size_t i = 0; i + 1 < A.size(); ++i)
    for (size_t j = 0; j + 1 < B.size(); ++j) best = std::min(best, segSeg(A[i], A[i + 1], B[j], B[j + 1]));
  return best;
}
}  // namespace

ManyResult computeMany(const Context& ctx, const std::vector<Job>& jobs, const std::vector<std::string>& names,
                       const Progress& progress) {
  ManyResult R;
  R.per.resize(jobs.size());
  R.overlap.resize(jobs.size());
  auto nameOf = [&](size_t k) {
    int id = jobs[k].id;
    if (id >= 0 && size_t(id) < names.size()) return names[size_t(id)];
    return "Contorno " + std::to_string(id + 1);
  };
  struct Work {
    MeshPtr mesh;
    std::shared_ptr<Context> cx;  // contexto (criado sob demanda)
    int from;
    bool original;                // ainda é a malha original (mesmo contexto do chamador)
  };
  std::vector<Work> W;
  W.push_back({ctx.meshPtr(), nullptr, -1, true});
  std::vector<std::vector<vec3>> paths(jobs.size());
  float diag = ctx.mesh().bbox().diag();
  bool allOk = true;
  for (size_t k = 0; k < jobs.size(); ++k) {
    if (progress && !progress(int(k), int(jobs.size()))) {
      R.ok = false;
      R.cancelled = true;
      R.error = "cancelado";
      return R;
    }
    const Job& J = jobs[k];
    // em qual parte estão os pontos? (a maioria decide)
    std::vector<int> votes(W.size(), 0);
    float tol = std::max(diag * 0.004f, ctx.avgEdge() * 0.5f);
    for (auto& q : J.ctrl) {
      int bestW = -1;
      float bd = tol;
      for (size_t w = 0; w < W.size(); ++w) {
        vec3 sp;
        const Context* c = W[w].original ? &ctx : nullptr;
        if (!c) {
          if (!W[w].cx) W[w].cx = std::make_shared<Context>(W[w].mesh);
          c = W[w].cx.get();
        }
        if (c->closest(q.p, bd, &sp) >= 0) {
          float d = glm::distance(sp, q.p);
          if (d < bd) { bd = d; bestW = int(w); }
        }
      }
      if (bestW >= 0) votes[size_t(bestW)]++;
    }
    int target = int(std::max_element(votes.begin(), votes.end()) - votes.begin());
    int onTarget = votes.empty() ? 0 : votes[size_t(target)];
    if (onTarget == 0) {
      R.per[k].error = "o contorno não está sobre a peça (a parte foi descartada por outro contorno?)";
      R.per[k].hint = "Mova os pontos para a peça, oculte este contorno ou mude “O que manter” do outro contorno.";
      allOk = false;
      if (R.error.empty()) R.error = nameOf(k) + ": " + R.per[k].error;
      continue;
    }
    if (onTarget < int(J.ctrl.size())) {
      int other = -1;
      for (size_t w = 0; w < W.size(); ++w)
        if (int(w) != target && votes[w] > 0) other = int(w);
      std::string who = other >= 0 && W[size_t(other)].from >= 0 ? nameOf(size_t(W[size_t(other)].from)) : std::string("outro contorno");
      R.overlap[k].push_back("pontos sobre a parte já recortada por " + who + " — recortado na parte com mais pontos");
    }
    Work& T = W[size_t(target)];
    const Context* cx = &ctx;
    std::vector<Ctrl> ctrl = J.ctrl;
    if (!T.original) {
      if (!T.cx) T.cx = std::make_shared<Context>(T.mesh);
      cx = T.cx.get();
      for (auto& q : ctrl) {  // recoloca os pontos sobre a parte atual
        vec3 sp;
        int t = cx->closest(q.p, tol * 4, &sp);
        if (t < 0) t = cx->closest(q.p, diag, &sp);
        if (t >= 0) { q.p = sp; q.tri = t; }
      }
    }
    Result r = compute(*cx, ctrl, J.params);
    if (r.path.ok) paths[k] = r.path.pts;
    // sobreposição com contornos anteriores (caminhos que se cruzam ou encostam)
    float near = std::max(ctx.avgEdge() * 0.75f, diag * 0.002f);
    for (size_t j = 0; j < k; ++j) {
      if (paths[j].size() < 2 || paths[k].size() < 2) continue;
      if (segDist(paths[j], paths[k]) < near)
        R.overlap[k].push_back("cruza ou encosta em " + nameOf(j) + " — os dois são recortados em sequência");
    }
    if (!r.ok) {
      allOk = false;
      if (R.error.empty()) R.error = nameOf(k) + ": " + r.error;
      R.per[k] = std::move(r);
      continue;
    }
    if (J.params.slit) {  // fenda: a parte continua uma só (com a fenda); o material removido vai para a prévia
      if (r.separates && J.params.keepJoined) {
        allOk = false;
        if (R.error.empty()) R.error = nameOf(k) + ": a fenda separaria a peça (" + std::to_string(r.compAfter) + " partes)";
      }
      R.slabs.push_back({r.piece, int(k)});
      Work& T2 = W[size_t(target)];
      T2.mesh = share(r.rest);
      T2.cx.reset();
      T2.original = false;
      R.per[k] = std::move(r);
      continue;
    }
    Keep keep = J.params.keep;
    Work piece{share(r.piece), nullptr, int(k), false};
    Work rest{share(r.rest), nullptr, T.from, false};
    size_t ti = size_t(target);
    W.erase(W.begin() + long(ti));
    if (keep != Keep::Inside) W.insert(W.begin() + long(ti), rest);
    else R.dropped.push_back({*rest.mesh, rest.from});
    if (keep != Keep::Outside) W.push_back(piece);
    else R.dropped.push_back({*piece.mesh, piece.from});
    R.per[k] = std::move(r);
  }
  // restos primeiro, depois recortes (na ordem)
  for (auto& w : W)
    if (w.from < 0) R.parts.push_back({*w.mesh, -1});
  for (size_t k = 0; k < jobs.size(); ++k)
    for (auto& w : W)
      if (w.from == int(k)) R.parts.push_back({*w.mesh, int(k)});
  R.ok = allOk && !jobs.empty();
  if (jobs.empty()) R.error = "nenhum contorno pronto";
  return R;
}
}  // namespace r3d::loopcut
