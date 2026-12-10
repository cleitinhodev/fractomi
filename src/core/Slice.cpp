#include "core/Slice.h"
#include <manifold/polygon.h>
#include <algorithm>
#include <cmath>
#include "core/Bool.h"
#include "core/MeshOps.h"

namespace r3d::slice {
namespace {

double area2(const std::vector<vec2>& p) {
  double a = 0;
  for (size_t i = 0, n = p.size(); i < n; ++i) {
    const vec2 &A = p[i], &B = p[(i + 1) % n];
    a += double(A.x) * B.y - double(B.x) * A.y;
  }
  return a * 0.5;
}

bool segCross(vec2 a, vec2 b, vec2 c, vec2 d) {
  auto orient = [](vec2 p, vec2 q, vec2 r) { return double(q.x - p.x) * (r.y - p.y) - double(q.y - p.y) * (r.x - p.x); };
  double d1 = orient(a, b, c), d2 = orient(a, b, d), d3 = orient(c, d, a), d4 = orient(c, d, b);
  return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0)) && d1 != 0 && d2 != 0 && d3 != 0 && d4 != 0;
}

bool isSimple(const std::vector<vec2>& p) {
  size_t n = p.size();
  if (n < 3) return false;
  for (size_t i = 0; i < n; ++i)
    for (size_t j = i + 2; j < n; ++j) {
      if (i == 0 && j == n - 1) continue;
      if (segCross(p[i], p[(i + 1) % n], p[j], p[(j + 1) % n])) return false;
    }
  return true;
}

/// Desloca um polígono anti-horário: d > 0 para fora, d < 0 para dentro. false se ele dobrar.
/// A direção em cada ponto é a média das normais dos trechos numa janela de comprimento ~|d|
/// (cantos viram curvas suaves e a curva deslocada não se embaralha onde o raio de curvatura é maior que |d|).
bool offsetPoly(const std::vector<vec2>& p, float d, std::vector<vec2>& out) {
  const int n = int(p.size());
  out.resize(n);
  std::vector<vec2> en(n);
  std::vector<float> el(n);
  double perim = 0;
  for (int i = 0; i < n; ++i) {
    vec2 e = p[(i + 1) % n] - p[i];
    el[i] = glm::length(e);
    if (el[i] < 1e-9f) return false;
    en[i] = vec2(e.y, -e.x) / el[i];  // normal para fora (anti-horário)
    perim += el[i];
  }
  float half = std::max(std::abs(d), float(perim / n) * 1.5f);
  half = std::min(half, float(perim * 0.2));
  for (int i = 0; i < n; ++i) {
    // trechos i-1 (antes do ponto) e i (depois) + vizinhos até "half" de comprimento de cada lado
    vec2 m = en[(i + n - 1) % n] * el[(i + n - 1) % n] + en[i] * el[i];
    float acc = el[i];
    for (int k = 1; k < n / 2 && acc < half; ++k) { int j = (i + k) % n; m += en[j] * el[j]; acc += el[j]; }
    acc = el[(i + n - 1) % n];
    for (int k = 2; k < n / 2 && acc < half; ++k) { int j = (i + n - k) % n; m += en[j] * el[j]; acc += el[j]; }
    float ml = glm::length(m);
    if (ml < 1e-9f) return false;
    out[i] = p[i] + m / ml * d;
  }
  for (int i = 0; i < n; ++i) {
    vec2 e = p[(i + 1) % n] - p[i], f = out[(i + 1) % n] - out[i];
    if (glm::dot(e, f) <= 0) return false;
  }
  if (area2(out) <= 0) return false;
  return isSimple(out);
}

float halfAt(const Params& p, float s) {
  float h = p.gap * 0.5f;
  if (p.chamfer > 0) h += std::clamp(p.chamfer + s, 0.0f, p.chamfer);
  return h;
}

float sideOffset(const Params& p) {
  return p.side == Side::A ? p.gap * 0.5f : p.side == Side::B ? -p.gap * 0.5f : 0.0f;
}

}  // namespace

Outline outline(const std::vector<vec3>& in, const Params& prm) {
  Outline o;
  // limpa pontos repetidos
  std::vector<vec3> L;
  for (const vec3& q : in)
    if (L.empty() || glm::distance(L.back(), q) > 1e-5f) L.push_back(q);
  while (L.size() > 2 && glm::distance(L.front(), L.back()) < 1e-5f) L.pop_back();
  if (L.size() < 3) { o.error = "coloque pelo menos 3 pontos sobre a peça"; return o; }
  double perim = 0;
  for (size_t i = 0; i < L.size(); ++i) perim += glm::distance(L[i], L[(i + 1) % L.size()]);
  if (perim < 1e-4) { o.error = "o laço é pequeno demais"; return o; }
  // plano médio (Newell)
  dvec3 nrm(0), cen(0);
  for (size_t k = 0; k < L.size(); ++k) {
    dvec3 p0 = L[k], p1 = L[(k + 1) % L.size()];
    nrm += dvec3((p0.y - p1.y) * (p0.z + p1.z), (p0.z - p1.z) * (p0.x + p1.x), (p0.x - p1.x) * (p0.y + p1.y));
  }
  // centro ponderado pelo comprimento (pontos do laço livre podem ser desiguais)
  double wsum = 0;
  for (size_t k = 0; k < L.size(); ++k) {
    double w = glm::distance(L[k], L[(k + 1) % L.size()]) + glm::distance(L[k], L[(k + L.size() - 1) % L.size()]);
    cen += dvec3(L[k]) * w;
    wsum += w;
  }
  cen /= wsum;
  if (glm::length(nrm) < 1e-12) { o.error = "o laço não envolve uma área (pontos em linha reta)"; return o; }
  vec3 n = vec3(glm::normalize(nrm));
  vec3 a = std::abs(n.x) < 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
  vec3 u = glm::normalize(glm::cross(a, n));
  vec3 v = glm::cross(n, u);
  // reamostra por comprimento
  int N = std::clamp(int(perim / std::max(0.05, perim / 360.0)), 96, 360);
  std::vector<vec3> R;
  R.reserve(N);
  {
    double step = perim / N, acc = 0, next = 0;
    size_t i = 0;
    for (int k = 0; k < N; ++k) {
      double want = k * step;
      while (true) {
        vec3 A = L[i % L.size()], B = L[(i + 1) % L.size()];
        double sl = glm::distance(A, B);
        if (acc + sl >= want - 1e-12 || i >= L.size() * 2) {
          float t = sl > 1e-12 ? float((want - acc) / sl) : 0.0f;
          R.push_back(glm::mix(A, B, std::clamp(t, 0.0f, 1.0f)));
          break;
        }
        acc += sl;
        ++i;
      }
    }
    (void)next;
  }
  std::vector<vec2> P(N);
  std::vector<float> H(N);
  for (int k = 0; k < N; ++k) {
    vec3 d = R[k] - vec3(cen);
    P[k] = vec2(glm::dot(d, u), glm::dot(d, v));
    H[k] = glm::dot(d, n);
  }
  if (area2(P) < 0) {
    std::reverse(P.begin(), P.end());
    std::reverse(H.begin(), H.end());
    std::reverse(R.begin(), R.end());
  }
  if (!isSimple(P)) {
    o.error = "visto de frente, o laço cruza a si mesmo — desenhe um laço sem dobras (em volta da parte que vai fatiar)";
    return o;
  }
  double rmean = 0;
  for (auto& q : P) rmean += glm::length(q);
  rmean /= N;
  o.u = u;
  o.v = v;
  o.normal = n;
  o.center = vec3(cen);
  o.p2 = P;
  o.h = H;
  o.loop = R;
  // quanto a lâmina passa da superfície (para fora): garante que corta de verdade
  float m = std::max({0.4f, 3.0f * prm.gap, 2.0f * prm.chamfer + 0.2f, float(0.03 * rmean)});
  std::vector<vec2> tmp;
  while (m > 0.05f && !offsetPoly(P, m, tmp)) m *= 0.5f;
  if (m <= 0.05f) { o.error = "o laço tem curvas fechadas demais para montar a lâmina — use menos pontos ou um laço mais suave"; return o; }
  o.margin = m;
  float off = sideOffset(prm), h0 = halfAt(prm, 0);
  o.sideA.resize(N);
  o.sideB.resize(N);
  for (int k = 0; k < N; ++k) {
    o.sideA[k] = R[k] + n * (off + h0);
    o.sideB[k] = R[k] + n * (off - h0);
  }
  if (!prm.through) {
    // distância do centro até a borda: além disso a fenda atravessa
    double dmin = 1e30;
    for (int k = 0; k < N; ++k) {
      vec2 A = P[k], B = P[(k + 1) % N], ab = B - A;
      float t = std::clamp(glm::dot(-A, ab) / std::max(glm::dot(ab, ab), 1e-12f), 0.0f, 1.0f);
      dmin = std::min(dmin, double(glm::length(A + ab * t)));
    }
    if (prm.depth >= dmin * 0.97) {
      o.depthReachesCenter = true;
      o.note = "a profundidade passa do centro do laço: a fenda atravessa tudo";
    } else {
      std::vector<vec2> in2;
      if (!offsetPoly(P, -prm.depth, in2)) {
        o.error = "profundidade grande demais para o formato desse laço — diminua a profundidade ou use “Atravessar tudo”";
        return o;
      }
      if (prm.chamfer > 0 && prm.chamfer >= prm.depth * 0.9f) {
        o.error = "o chanfro precisa ser menor que a profundidade";
        return o;
      }
      o.inner.resize(N);
      for (int k = 0; k < N; ++k) o.inner[k] = o.center + u * in2[k].x + v * in2[k].y + n * (H[k] + off);
    }
  }
  o.ok = true;
  return o;
}

Mesh buildCutter(const Outline& o, const Params& prm, std::string* err) {
  Mesh out;
  auto fail = [&](const char* e) { if (err) *err = e; return Mesh(); };
  if (!o.ok) return fail("laço inválido");
  const int N = int(o.p2.size());
  bool limited = !prm.through && !o.depthReachesCenter;
  // contornos (do mais externo para o mais interno) e a distância s de cada um até o laço
  std::vector<float> S{o.margin};
  if (prm.chamfer > 0) { S.push_back(0.0f); S.push_back(-prm.chamfer); }
  if (limited) S.push_back(-prm.depth);
  const int K = int(S.size());
  std::vector<std::vector<vec2>> C(K);
  for (int k = 0; k < K; ++k) {
    if (S[k] == 0.0f) { C[k] = o.p2; continue; }
    if (!offsetPoly(o.p2, S[k], C[k])) return fail("não foi possível montar a lâmina (contorno deslocado dobrou)");
  }
  // triangulação no plano: anéis entre contornos vizinhos (+ disco no meio se atravessa)
  std::vector<std::array<int, 3>> T;
  auto tri = [&](const manifold::PolygonsIdx& polys, size_t expect) {
    std::vector<manifold::ivec3> r;
    try { r = manifold::TriangulateIdx(polys); } catch (...) { return false; }
    if (r.size() != expect) return false;
    for (auto& t : r) T.push_back({t[0], t[1], t[2]});
    return true;
  };
  for (int k = 0; k + 1 < K; ++k) {
    manifold::PolygonsIdx polys(2);
    for (int i = 0; i < N; ++i) polys[0].push_back({manifold::vec2(C[k][i].x, C[k][i].y), k * N + i});
    for (int i = N - 1; i >= 0; --i) polys[1].push_back({manifold::vec2(C[k + 1][i].x, C[k + 1][i].y), (k + 1) * N + i});
    if (!tri(polys, size_t(2 * N))) return fail("não foi possível triangular a lâmina");
  }
  if (!limited) {
    manifold::PolygonsIdx polys(1);
    for (int i = 0; i < N; ++i) polys[0].push_back({manifold::vec2(C[K - 1][i].x, C[K - 1][i].y), (K - 1) * N + i});
    if (!tri(polys, size_t(N - 2))) return fail("não foi possível triangular a lâmina");
  }
  // vértices: topo (lado +n) e fundo (lado −n)
  const int NV = K * N;
  float off = sideOffset(prm);
  out.V.resize(size_t(2 * NV));
  for (int k = 0; k < K; ++k) {
    float hs = halfAt(prm, S[k]);
    for (int i = 0; i < N; ++i) {
      vec3 base = o.center + o.u * C[k][i].x + o.v * C[k][i].y + o.normal * (o.h[i] + off);
      out.V[size_t(k * N + i)] = base + o.normal * hs;
      out.V[size_t(NV + k * N + i)] = base - o.normal * hs;
    }
  }
  for (auto& t : T) {
    out.F.insert(out.F.end(), {uint32_t(t[0]), uint32_t(t[1]), uint32_t(t[2])});
    out.F.insert(out.F.end(), {uint32_t(NV + t[0]), uint32_t(NV + t[2]), uint32_t(NV + t[1])});
  }
  auto wall = [&](int k, bool outer) {
    for (int i = 0; i < N; ++i) {
      uint32_t t0 = k * N + i, t1 = k * N + (i + 1) % N, b0 = NV + t0, b1 = NV + t1;
      if (outer) out.F.insert(out.F.end(), {t1, t0, b0, t1, b0, b1});
      else out.F.insert(out.F.end(), {t0, t1, b1, t0, b1, b0});
    }
  };
  wall(0, true);
  if (limited) wall(K - 1, false);
  Report r = check(out);
  if (!r.watertight) return fail("a lâmina de corte não ficou fechada");
  if (r.volume <= 0) {  // sentido invertido (não deve acontecer)
    for (size_t t = 0; t < out.triCount(); ++t) std::swap(out.F[3 * t + 1], out.F[3 * t + 2]);
  }
  return out;
}

static std::atomic<int> g_runs{0};
int runCount() { return g_runs.load(); }

Result run(const Mesh& m, const std::vector<vec3>& loop, const Params& prm0, Progress* pr) {
  ++g_runs;
  Result res;
  Params prm = prm0;
  prm.gap = std::clamp(prm.gap, 0.05f, 5.0f);
  prm.chamfer = std::clamp(prm.chamfer, 0.0f, 3.0f);
  prm.depth = std::max(prm.depth, 0.05f);
  auto stage = [&](int s) {
    if (pr) pr->stage = s;
    return !(pr && pr->cancel.load());
  };
  if (!stage(1)) { res.cancelled = true; return res; }
  if (m.triCount() == 0) { res.error = "a peça está vazia"; return res; }
  Outline o = outline(loop, prm);
  if (!o.ok) { res.error = o.error; return res; }
  res.note = o.note;
  if (!stage(2)) { res.cancelled = true; return res; }
  std::string err;
  Mesh cutter = buildCutter(o, prm, &err);
  if (cutter.triCount() == 0) { res.error = err.empty() ? "falha ao montar a lâmina" : err; return res; }
  res.cutterTris = cutter.triCount();
  if (!stage(3)) { res.cancelled = true; return res; }
  auto b = boolean::run(m, cutter, boolean::Op::Subtract);
  if (!b.ok) {
    res.error = b.error.rfind("ferramenta", 0) == 0 ? "falha ao montar a lâmina (" + b.error + ")"
                                                     : "a peça precisa estar fechada para fatiar: " + b.error;
    return res;
  }
  if (!stage(4)) { res.cancelled = true; return res; }
  Report ra = check(m), rb = check(b.mesh);
  res.volBefore = ra.volume;
  res.volAfter = rb.volume;
  res.removed = ra.volume - rb.volume;
  if (b.mesh.triCount() == 0 || rb.volume <= 0) { res.error = "a lâmina removeria a peça inteira — confira o laço"; return res; }
  if (!rb.watertight) { res.error = "o resultado não ficou fechado (a peça não foi alterada)"; return res; }
  if (res.removed < std::max(1e-6, ra.volume * 1e-7)) {
    res.error = "a lâmina não atravessou a peça — desenhe o laço sobre a superfície, em volta da parte que vai fatiar";
    return res;
  }
  res.parts = rb.components;
  res.mesh = std::move(b.mesh);
  res.ok = true;
  return res;
}

}  // namespace r3d::slice
