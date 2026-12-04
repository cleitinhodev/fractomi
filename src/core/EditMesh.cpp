#include "core/EditMesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include "core/MeshOps.h"

namespace r3d::edit {
namespace {
vec3 triNormalRaw(const Mesh& m, size_t t) { return glm::cross(m.v(t, 1) - m.v(t, 0), m.v(t, 2) - m.v(t, 0)); }

/// remove triângulos degenerados (índices repetidos) e duplicados (mesma orientação: fica um; opostos: saem os dois),
/// depois tira vértices sem uso. remap (opcional) = índice antigo → novo (ou UINT32_MAX)
void tidy(Mesh& m, std::vector<int>& g, std::vector<uint32_t>* remap) {
  size_t T = m.triCount();
  std::vector<uint8_t> keep(T, 1);
  std::unordered_map<uint64_t, std::vector<uint32_t>> bySum;  // chave grosseira -> candidatos
  for (size_t t = 0; t < T; ++t) {
    uint32_t a = m.F[3 * t], b = m.F[3 * t + 1], c = m.F[3 * t + 2];
    if (a == b || b == c || a == c) { keep[t] = 0; continue; }
    std::array<uint32_t, 3> s = {a, b, c};
    std::sort(s.begin(), s.end());
    uint64_t k = (uint64_t(s[0]) * 2654435761u) ^ (uint64_t(s[1]) << 21) ^ (uint64_t(s[2]) << 42);
    bySum[k].push_back(uint32_t(t));
  }
  auto sameSet = [&](uint32_t x, uint32_t y) {
    std::array<uint32_t, 3> p = {m.F[3 * x], m.F[3 * x + 1], m.F[3 * x + 2]}, q = {m.F[3 * y], m.F[3 * y + 1], m.F[3 * y + 2]};
    std::sort(p.begin(), p.end());
    std::sort(q.begin(), q.end());
    return p == q;
  };
  auto sameOrient = [&](uint32_t x, uint32_t y) {
    for (int r = 0; r < 3; ++r)
      if (m.F[3 * x] == m.F[3 * y + r] && m.F[3 * x + 1] == m.F[3 * y + (r + 1) % 3]) return true;
    return false;
  };
  for (auto& [k, lst] : bySum) {
    if (lst.size() < 2) continue;
    for (size_t i = 0; i < lst.size(); ++i) {
      if (!keep[lst[i]]) continue;
      for (size_t j = i + 1; j < lst.size(); ++j) {
        if (!keep[lst[j]] || !sameSet(lst[i], lst[j])) continue;
        if (sameOrient(lst[i], lst[j])) keep[lst[j]] = 0;
        else { keep[lst[i]] = 0; keep[lst[j]] = 0; break; }
      }
    }
  }
  std::vector<uint32_t> F;
  std::vector<int> G;
  F.reserve(m.F.size());
  for (size_t t = 0; t < T; ++t)
    if (keep[t]) { F.insert(F.end(), {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]}); G.push_back(t < g.size() ? g[t] : 0); }
  std::vector<uint32_t> map(m.V.size(), UINT32_MAX);
  std::vector<vec3> V;
  for (auto& i : F) {
    if (map[i] == UINT32_MAX) { map[i] = uint32_t(V.size()); V.push_back(m.V[i]); }
    i = map[i];
  }
  m.V.swap(V);
  m.F.swap(F);
  g.swap(G);
  if (remap) *remap = std::move(map);
}

std::vector<uint32_t> remapList(const std::vector<uint32_t>& lst, const std::vector<uint32_t>& map) {
  std::vector<uint32_t> o;
  for (uint32_t v : lst)
    if (v < map.size() && map[v] != UINT32_MAX) o.push_back(map[v]);
  std::sort(o.begin(), o.end());
  o.erase(std::unique(o.begin(), o.end()), o.end());
  return o;
}

int nextGroup(const std::vector<int>& g) { return g.empty() ? 0 : *std::max_element(g.begin(), g.end()) + 1; }

/// triângulo (a,b,c) com pontos novos nas arestas ab, bc, ca (UINT32_MAX = sem divisão) -> filhos
void splitTri(uint32_t a, uint32_t b, uint32_t c, uint32_t mab, uint32_t mbc, uint32_t mca, std::vector<std::array<uint32_t, 3>>& out) {
  const uint32_t N = UINT32_MAX;
  int n = (mab != N) + (mbc != N) + (mca != N);
  if (n == 0) { out.push_back({a, b, c}); return; }
  if (n == 3) {
    out.push_back({a, mab, mca});
    out.push_back({mab, b, mbc});
    out.push_back({mca, mbc, c});
    out.push_back({mab, mbc, mca});
    return;
  }
  // gira até a primeira aresta dividida ser ab (n == 1) ou a aresta sem divisão ser ca (n == 2)
  for (int r = 0; r < 3; ++r) {
    bool ok = n == 1 ? (mab != N) : (mca == N);
    if (ok) break;
    uint32_t ta = a; a = b; b = c; c = ta;
    uint32_t tm = mab; mab = mbc; mbc = mca; mca = tm;
  }
  if (n == 1) {
    out.push_back({a, mab, c});
    out.push_back({mab, b, c});
  } else {
    out.push_back({mab, b, mbc});
    out.push_back({a, mab, mbc});
    out.push_back({a, mbc, c});
  }
}

/// divide todas as arestas presentes em `mids` em todos os triângulos (vizinhos inclusive). keepGroup herdado.
void applySplits(Mesh& m, std::vector<int>& g, const std::unordered_map<uint64_t, uint32_t>& mids, const std::vector<uint8_t>* skip,
                 std::vector<uint32_t>* parentOf) {
  std::vector<uint32_t> F;
  std::vector<int> G;
  std::vector<uint32_t> P;
  F.reserve(m.F.size() + mids.size() * 6);
  auto mid = [&](uint32_t a, uint32_t b) {
    auto it = mids.find(ukey(a, b));
    return it == mids.end() ? UINT32_MAX : it->second;
  };
  std::vector<std::array<uint32_t, 3>> kids;
  for (size_t t = 0; t < m.triCount(); ++t) {
    uint32_t a = m.F[3 * t], b = m.F[3 * t + 1], c = m.F[3 * t + 2];
    kids.clear();
    if (skip && (*skip)[t]) continue;
    splitTri(a, b, c, mid(a, b), mid(b, c), mid(c, a), kids);
    for (auto& k : kids) {
      F.insert(F.end(), k.begin(), k.end());
      G.push_back(g[t]);
      P.push_back(uint32_t(t));
    }
  }
  m.F.swap(F);
  g.swap(G);
  if (parentOf) parentOf->swap(P);
}

std::vector<std::vector<uint32_t>> vertTris(const Mesh& m) {
  std::vector<std::vector<uint32_t>> vt(m.V.size());
  for (size_t t = 0; t < m.triCount(); ++t)
    for (int k = 0; k < 3; ++k) vt[m.F[3 * t + k]].push_back(uint32_t(t));
  return vt;
}

/// reagrupa faces que ficaram separadas por arestas de corte (cut(u,v) = true)
template <class Cut>
void resplitGroups(const Mesh& m, std::vector<int>& g, const std::set<int>& touched, Cut cut) {
  if (touched.empty()) return;
  auto tw = twins(m);
  int next = nextGroup(g);
  std::vector<uint8_t> seen(m.triCount(), 0);
  std::map<int, int> firstUse;
  for (size_t t0 = 0; t0 < m.triCount(); ++t0) {
    if (seen[t0] || !touched.count(g[t0])) continue;
    int old = g[t0];
    int id = firstUse.count(old) ? next++ : old;
    firstUse[old] = 1;
    std::vector<uint32_t> st = {uint32_t(t0)};
    seen[t0] = 1;
    while (!st.empty()) {
      uint32_t t = st.back();
      st.pop_back();
      g[t] = id;
      for (int k = 0; k < 3; ++k) {
        int h = int(3 * t + k), o = tw[h];
        if (o < 0) continue;
        uint32_t u = m.F[h], v = m.F[3 * t + (k + 1) % 3];
        uint32_t nt = uint32_t(o / 3);
        if (seen[nt] || g[nt] != old || cut(u, v)) continue;
        seen[nt] = 1;
        st.push_back(nt);
      }
    }
  }
}

/// triangulação por orelhas de um polígono 2D (anti-horário); devolve false se não conseguir
bool earClip(const std::vector<vec2>& P, std::vector<std::array<int, 3>>& out) {
  int n = int(P.size());
  if (n < 3) return false;
  std::vector<int> idx(n);
  std::iota(idx.begin(), idx.end(), 0);
  auto cross2 = [](vec2 a, vec2 b, vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
  int guard = 0;
  while (idx.size() > 3 && guard++ < 10000) {
    bool cut = false;
    int m = int(idx.size());
    for (int i = 0; i < m; ++i) {
      int ia = idx[(i + m - 1) % m], ib = idx[i], ic = idx[(i + 1) % m];
      if (cross2(P[ia], P[ib], P[ic]) <= 1e-12f) continue;
      bool inside = false;
      for (int j : idx) {
        if (j == ia || j == ib || j == ic) continue;
        if (cross2(P[ia], P[ib], P[j]) >= 0 && cross2(P[ib], P[ic], P[j]) >= 0 && cross2(P[ic], P[ia], P[j]) >= 0) { inside = true; break; }
      }
      if (inside) continue;
      out.push_back({ia, ib, ic});
      idx.erase(idx.begin() + i);
      cut = true;
      break;
    }
    if (!cut) return false;
  }
  if (idx.size() == 3) {
    if (cross2(P[idx[0]], P[idx[1]], P[idx[2]]) <= 1e-12f) return false;
    out.push_back({idx[0], idx[1], idx[2]});
  }
  return true;
}
}  // namespace

// ------------------------------------------------------------------ consultas
std::vector<int> planarGroups(const Mesh& m, float angleDeg) {
  size_t T = m.triCount();
  std::vector<int> g(T, -1);
  if (!T) return g;
  auto tw = twins(m);
  float cosT = std::cos(glm::radians(angleDeg));
  std::vector<vec3> N(T);
  for (size_t t = 0; t < T; ++t) {
    vec3 n = triNormalRaw(m, t);
    float l = glm::length(n);
    N[t] = l > 1e-20f ? n / l : vec3(0);
  }
  int id = 0;
  std::vector<uint32_t> st;
  for (size_t t0 = 0; t0 < T; ++t0) {
    if (g[t0] >= 0) continue;
    vec3 n0 = N[t0];
    vec3 p0 = m.v(t0, 0);
    float tolD = std::max(1e-6f, m.bbox().diag() * 0.0f);
    g[t0] = id;
    st.assign(1, uint32_t(t0));
    bool flat = n0 != vec3(0);
    while (flat && !st.empty()) {
      uint32_t t = st.back();
      st.pop_back();
      for (int k = 0; k < 3; ++k) {
        int o = tw[3 * t + k];
        if (o < 0) continue;
        uint32_t nt = uint32_t(o / 3);
        if (g[nt] >= 0 || glm::dot(N[nt], n0) < cosT) continue;
        // no mesmo plano (não só paralelo)
        vec3 q = m.faceCenter(nt);
        float d = std::abs(glm::dot(q - p0, n0));
        float scale = std::max(1e-3f, glm::length(m.v(nt, 1) - m.v(nt, 0)));
        if (d > std::max(tolD, scale * 2e-3f)) continue;
        g[nt] = id;
        st.push_back(nt);
      }
    }
    ++id;
  }
  return g;
}

std::vector<std::pair<uint32_t, uint32_t>> polyEdges(const Mesh& m, const std::vector<int>& groups) {
  auto tw = twins(m);
  std::vector<std::pair<uint32_t, uint32_t>> out;
  std::unordered_set<uint64_t> seen;
  for (size_t h = 0; h < tw.size(); ++h) {
    uint32_t a = m.F[h], b = m.F[3 * (h / 3) + (h % 3 + 1) % 3];
    int o = tw[h];
    bool show = o < 0 || (groups.size() == m.triCount() && groups[h / 3] != groups[size_t(o) / 3]);
    if (!show) continue;
    if (o >= 0 && size_t(o) < h) continue;
    uint64_t k = ukey(a, b);
    if (o < 0 && !seen.insert(k).second) continue;
    out.push_back({std::min(a, b), std::max(a, b)});
  }
  return out;
}

std::vector<uint32_t> trisOfGroups(const std::vector<int>& groups, const std::vector<int>& sel) {
  std::unordered_set<int> s(sel.begin(), sel.end());
  std::vector<uint32_t> o;
  for (size_t t = 0; t < groups.size(); ++t)
    if (s.count(groups[t])) o.push_back(uint32_t(t));
  return o;
}

std::vector<uint32_t> trisOfVerts(const Mesh& m, const std::vector<uint8_t>& vm, bool all) {
  std::vector<uint32_t> o;
  for (size_t t = 0; t < m.triCount(); ++t) {
    int c = 0;
    for (int k = 0; k < 3; ++k) c += m.F[3 * t + k] < vm.size() && vm[m.F[3 * t + k]];
    if (all ? c == 3 : c > 0) o.push_back(uint32_t(t));
  }
  return o;
}

std::vector<uint32_t> vertsOfTris(const Mesh& m, const std::vector<uint32_t>& tris) {
  std::vector<uint32_t> o;
  for (uint32_t t : tris)
    if (t < m.triCount()) for (int k = 0; k < 3; ++k) o.push_back(m.F[3 * t + k]);
  std::sort(o.begin(), o.end());
  o.erase(std::unique(o.begin(), o.end()), o.end());
  return o;
}

std::vector<uint32_t> linkedTris(const Mesh& m, const std::vector<uint32_t>& seed) {
  auto vt = vertTris(m);
  std::vector<uint8_t> seen(m.triCount(), 0);
  std::vector<uint32_t> st, out;
  for (uint32_t t : seed)
    if (t < m.triCount() && !seen[t]) { seen[t] = 1; st.push_back(t); }
  while (!st.empty()) {
    uint32_t t = st.back();
    st.pop_back();
    out.push_back(t);
    for (int k = 0; k < 3; ++k)
      for (uint32_t n : vt[m.F[3 * t + k]])
        if (!seen[n]) { seen[n] = 1; st.push_back(n); }
  }
  std::sort(out.begin(), out.end());
  return out;
}

Mesh transformVerts(const Mesh& m, const std::vector<uint32_t>& verts, const mat4& M) {
  Mesh r = m;
  for (uint32_t v : verts)
    if (v < r.V.size()) r.V[v] = vec3(M * glm::vec4(r.V[v], 1));
  return r;
}

// ------------------------------------------------------------------ extrusão
Result extrude(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& tris, float distance) {
  Result R;
  if (tris.empty()) { R.error = "Selecione uma ou mais faces para extrudar"; return R; }
  size_t T = m.triCount();
  std::vector<uint8_t> in(T, 0);
  for (uint32_t t : tris)
    if (t < T) in[t] = 1;
  vec3 nsum(0);
  for (size_t t = 0; t < T; ++t)
    if (in[t]) nsum += triNormalRaw(m, t);
  vec3 n = glm::length(nsum) > 1e-20f ? glm::normalize(nsum) : vec3(0, 0, 1);
  auto tw = twins(m);
  Mesh r = m;
  std::vector<int> g = groups.size() == T ? groups : std::vector<int>(T, 0);
  std::unordered_map<uint32_t, uint32_t> nv;
  auto dup = [&](uint32_t v) {
    auto it = nv.find(v);
    if (it != nv.end()) return it->second;
    r.V.push_back(m.V[v] + n * distance);
    return nv[v] = uint32_t(r.V.size() - 1);
  };
  int ng = nextGroup(g);
  std::vector<uint32_t> walls;
  for (size_t t = 0; t < T; ++t) {
    if (!in[t]) continue;
    for (int k = 0; k < 3; ++k) {
      size_t h = 3 * t + k;
      int o = tw[h];
      if (o >= 0 && in[size_t(o) / 3]) continue;  // aresta interna da região
      uint32_t a = m.F[h], b = m.F[3 * t + (k + 1) % 3];
      uint32_t na = dup(a), nb = dup(b);
      r.F.insert(r.F.end(), {a, b, nb, a, nb, na});
      g.push_back(ng);
      g.push_back(ng);
      ++ng;
    }
  }
  for (size_t t = 0; t < T; ++t)
    if (in[t])
      for (int k = 0; k < 3; ++k) r.F[3 * t + k] = dup(m.F[3 * t + k]);
  std::vector<uint32_t> newVerts;
  for (auto& [o, nn] : nv) newVerts.push_back(nn);
  std::vector<uint32_t> map;
  // não usa tidy aqui: com distância 0 as paredes são degeneradas de propósito (o usuário ainda vai arrastar)
  std::vector<uint32_t> used(r.V.size(), UINT32_MAX);
  std::vector<vec3> V;
  for (auto& i : r.F) {
    if (used[i] == UINT32_MAX) { used[i] = uint32_t(V.size()); V.push_back(r.V[i]); }
    i = used[i];
  }
  r.V.swap(V);
  R.selVerts = remapList(newVerts, used);
  R.selTris = tris;
  R.mesh = std::move(r);
  R.groups = std::move(g);
  R.normal = n;
  R.count = int(tris.size());
  R.ok = true;
  return R;
}

// ------------------------------------------------------------------ subdividir
Result subdivide(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& tris) {
  Result R;
  if (tris.empty()) { R.error = "Selecione faces (ou vértices/arestas de faces) para subdividir"; return R; }
  size_t T = m.triCount();
  std::vector<int> g = groups.size() == T ? groups : std::vector<int>(T, 0);
  std::vector<uint8_t> in(T, 0);
  for (uint32_t t : tris)
    if (t < T) in[t] = 1;
  // quadriláteros: grupo com exatamente 2 triângulos selecionados que formam 4 vértices
  std::map<int, std::vector<uint32_t>> byGroup;
  for (size_t t = 0; t < T; ++t) byGroup[g[t]].push_back(uint32_t(t));
  Mesh r = m;
  std::unordered_map<uint64_t, uint32_t> mids;
  auto mid = [&](uint32_t a, uint32_t b) {
    uint64_t k = ukey(a, b);
    auto it = mids.find(k);
    if (it != mids.end()) return it->second;
    r.V.push_back((m.V[a] + m.V[b]) * 0.5f);
    return mids[k] = uint32_t(r.V.size() - 1);
  };
  struct Quad { uint32_t t1, t2; uint32_t v[4]; int group; };
  std::vector<Quad> quads;
  std::vector<uint8_t> isQuad(T, 0);
  for (auto& [gid, lst] : byGroup) {
    if (lst.size() != 2 || !in[lst[0]] || !in[lst[1]]) continue;
    uint32_t t1 = lst[0], t2 = lst[1];
    // aresta compartilhada (u→w em t1, w→u em t2)
    int found = -1;
    for (int k = 0; k < 3 && found < 0; ++k) {
      uint32_t u = m.F[3 * t1 + k], w = m.F[3 * t1 + (k + 1) % 3];
      for (int j = 0; j < 3; ++j)
        if (m.F[3 * t2 + j] == w && m.F[3 * t2 + (j + 1) % 3] == u) { found = k; break; }
    }
    if (found < 0) continue;
    uint32_t u = m.F[3 * t1 + found], w = m.F[3 * t1 + (found + 1) % 3], x = m.F[3 * t1 + (found + 2) % 3];
    uint32_t y = 0;
    for (int j = 0; j < 3; ++j)
      if (m.F[3 * t2 + j] != u && m.F[3 * t2 + j] != w) y = m.F[3 * t2 + j];
    // t1 = (u, w, x) anti-horário; quad = u → y → w → x (t2 = w, u, y)
    Quad q{t1, t2, {u, y, w, x}, gid};
    quads.push_back(q);
    isQuad[t1] = isQuad[t2] = 1;
  }
  // arestas a dividir: todas as dos triângulos selecionados, menos as diagonais dos quadriláteros
  std::unordered_set<uint64_t> diag;
  for (auto& q : quads) diag.insert(ukey(q.v[0], q.v[2]));
  for (size_t t = 0; t < T; ++t) {
    if (!in[t]) continue;
    for (int k = 0; k < 3; ++k) {
      uint32_t a = m.F[3 * t + k], b = m.F[3 * t + (k + 1) % 3];
      if (!diag.count(ukey(a, b))) mid(a, b);
    }
  }
  // triângulos comuns (inclusive vizinhos com arestas divididas)
  std::vector<uint8_t> skip = isQuad;
  std::vector<int> gg = g;
  Mesh base = r;
  std::vector<uint32_t> parent;
  applySplits(base, gg, mids, &skip, &parent);
  int ng = nextGroup(g);
  // triângulos isolados (grupo de 1 triângulo selecionado) viram 4 faces triangulares
  std::map<uint32_t, int> kidCount;
  for (size_t i = 0; i < parent.size(); ++i) {
    uint32_t t = parent[i];
    if (in[t] && byGroup[g[t]].size() == 1) gg[i] = kidCount[t]++ == 0 ? g[t] : ng++;
  }
  std::vector<uint32_t> sel;
  for (size_t i = 0; i < parent.size(); ++i)
    if (in[parent[i]]) sel.push_back(uint32_t(i));
  // quadriláteros: centro + 4 quadriláteros
  for (auto& q : quads) {
    uint32_t* v = q.v;
    vec3 c = (m.V[v[0]] + m.V[v[1]] + m.V[v[2]] + m.V[v[3]]) * 0.25f;
    base.V.resize(r.V.size());
    base.V.push_back(c);
    r.V.push_back(c);
    uint32_t o = uint32_t(base.V.size() - 1);
    uint32_t e[4];
    for (int i = 0; i < 4; ++i) e[i] = mids.at(ukey(v[i], v[(i + 1) % 4]));
    for (int i = 0; i < 4; ++i) {
      // quad (v[i], e[i], o, e[i-1])
      uint32_t a = v[i], b = e[i], cc = o, d = e[(i + 3) % 4];
      int gid = i == 0 ? q.group : ng++;
      base.F.insert(base.F.end(), {a, b, cc, a, cc, d});
      gg.push_back(gid);
      gg.push_back(gid);
      sel.push_back(uint32_t(gg.size() - 2));
      sel.push_back(uint32_t(gg.size() - 1));
    }
  }
  base.V = r.V;
  R.mesh = std::move(base);
  R.groups = std::move(gg);
  R.selTris = sel;
  R.count = int(tris.size());
  R.ok = true;
  return R;
}

// ------------------------------------------------------------------ faca
Result knife(const Mesh& m, const std::vector<int>& groups, const KnifePlane& kp, const std::vector<uint8_t>* allowed, int startTri) {
  Result R;
  size_t T = m.triCount();
  if (!T) { R.error = "Malha vazia"; return R; }
  std::vector<int> g = groups.size() == T ? groups : std::vector<int>(T, 0);
  float scale = std::max(1e-3f, m.bbox().diag());
  float eps = scale * 1e-6f;
  vec3 n = glm::normalize(kp.n);
  std::vector<float> s(m.V.size());
  for (size_t v = 0; v < m.V.size(); ++v) {
    float d = glm::dot(n, m.V[v]) - kp.d;
    s[v] = std::abs(d) < eps ? 0.0f : d;
  }
  vec3 ab = kp.b - kp.a;
  float ab2 = glm::dot(ab, ab);
  auto tOf = [&](const vec3& p) { return ab2 > 1e-20f ? glm::dot(p - kp.a, ab) / ab2 : 0.5f; };
  float tEps = ab2 > 0 ? 1e-4f : 1e30f;
  // triângulos cortados dentro do trecho
  std::vector<uint8_t> cand(T, 0);
  for (size_t t = 0; t < T; ++t) {
    if (allowed && !(*allowed)[t]) continue;
    std::vector<vec3> pts;
    bool strict = false;
    for (int k = 0; k < 3; ++k) {
      uint32_t a = m.F[3 * t + k], b = m.F[3 * t + (k + 1) % 3];
      if (s[a] == 0) pts.push_back(m.V[a]);
      if ((s[a] < 0 && s[b] > 0) || (s[a] > 0 && s[b] < 0)) {
        strict = true;
        float f = s[a] / (s[a] - s[b]);
        pts.push_back(glm::mix(m.V[a], m.V[b], f));
      }
    }
    if (!strict || pts.size() < 2) continue;
    float t0 = 1e30f, t1 = -1e30f;
    for (auto& p : pts) { float tt = tOf(p); t0 = std::min(t0, tt); t1 = std::max(t1, tt); }
    // precisa cruzar o trecho de verdade: faces vizinhas que só encostam numa ponta (quina) ficam de fora
    if (ab2 > 1e-20f && (t1 < tEps || t0 > 1 - tEps)) continue;
    cand[t] = 1;
  }
  // só a faixa conectada ao triângulo inicial
  std::vector<uint8_t> acc(T, 0);
  if (startTri >= 0 && size_t(startTri) < T) {
    int st0 = startTri;
    if (!cand[st0]) {  // procura o candidato mais perto do ponto inicial
      float best = 1e30f;
      st0 = -1;
      for (size_t t = 0; t < T; ++t)
        if (cand[t]) {
          float d = glm::length(m.faceCenter(t) - kp.a);
          if (d < best) { best = d; st0 = int(t); }
        }
    }
    if (st0 >= 0) {
      auto vt = vertTris(m);
      std::vector<uint32_t> stack = {uint32_t(st0)};
      acc[st0] = 1;
      while (!stack.empty()) {
        uint32_t t = stack.back();
        stack.pop_back();
        for (int k = 0; k < 3; ++k) {
          uint32_t a = m.F[3 * t + k], b = m.F[3 * t + (k + 1) % 3];
          bool crossEdge = (s[a] < 0 && s[b] > 0) || (s[a] > 0 && s[b] < 0);
          for (uint32_t nt : vt[a]) {
            if (acc[nt] || !cand[nt]) continue;
            bool shareEdge = false;
            for (int j = 0; j < 3; ++j) if (m.F[3 * nt + j] == b) shareEdge = true;
            if ((shareEdge && crossEdge) || s[a] == 0) { acc[nt] = 1; stack.push_back(nt); }
          }
        }
      }
    }
  } else acc = cand;
  // arestas a dividir
  Mesh r = m;
  std::unordered_map<uint64_t, uint32_t> mids;
  std::set<int> touched;
  for (size_t t = 0; t < T; ++t) {
    if (!acc[t]) continue;
    touched.insert(g[t]);
    for (int k = 0; k < 3; ++k) {
      uint32_t a = m.F[3 * t + k], b = m.F[3 * t + (k + 1) % 3];
      if (!((s[a] < 0 && s[b] > 0) || (s[a] > 0 && s[b] < 0))) continue;
      uint64_t key = ukey(a, b);
      if (mids.count(key)) continue;
      uint32_t lo = std::min(a, b), hi = std::max(a, b);  // mesmo ponto vindo dos dois lados
      float f = s[lo] / (s[lo] - s[hi]);
      r.V.push_back(glm::mix(m.V[lo], m.V[hi], f));
      mids[key] = uint32_t(r.V.size() - 1);
    }
  }
  if (mids.empty()) { R.error = "A faca não cruzou nenhuma aresta (já existe uma aresta aí?)"; return R; }
  std::vector<uint8_t> onPlane(r.V.size(), 0);
  for (size_t v = 0; v < m.V.size(); ++v) onPlane[v] = s[v] == 0;
  for (auto& [k, v] : mids) onPlane[v] = 1;
  applySplits(r, g, mids, nullptr, nullptr);
  resplitGroups(r, g, touched, [&](uint32_t u, uint32_t v) { return onPlane[u] && onPlane[v]; });
  for (auto& [k, v] : mids) R.selVerts.push_back(v);
  std::sort(R.selVerts.begin(), R.selVerts.end());
  R.count = int(mids.size());
  R.mesh = std::move(r);
  R.groups = std::move(g);
  R.ok = true;
  return R;
}

Result connect(const Mesh& m, const std::vector<int>& groups, uint32_t va, uint32_t vb) {
  Result R;
  size_t T = m.triCount();
  if (va >= m.V.size() || vb >= m.V.size() || va == vb) { R.error = "Selecione exatamente 2 vértices"; return R; }
  std::vector<int> g = groups.size() == T ? groups : planarGroups(m);
  std::set<int> ga, gb;
  for (size_t t = 0; t < T; ++t)
    for (int k = 0; k < 3; ++k) {
      if (m.F[3 * t + k] == va) ga.insert(g[t]);
      if (m.F[3 * t + k] == vb) gb.insert(g[t]);
    }
  for (size_t t = 0; t < T; ++t)
    for (int k = 0; k < 3; ++k)
      if ((m.F[3 * t + k] == va && m.F[3 * t + (k + 1) % 3] == vb) || (m.F[3 * t + k] == vb && m.F[3 * t + (k + 1) % 3] == va)) {
        R.error = "Esses vértices já estão ligados por uma aresta";
        return R;
      }
  int common = -1;
  for (int x : ga)
    if (gb.count(x)) { common = x; break; }
  if (common < 0) { R.error = "Os dois vértices precisam estar na mesma face"; return R; }
  vec3 gn(0);
  std::vector<uint8_t> allowed(T, 0);
  for (size_t t = 0; t < T; ++t)
    if (g[t] == common) { allowed[t] = 1; gn += triNormalRaw(m, t); }
  if (glm::length(gn) < 1e-20f) { R.error = "Face degenerada"; return R; }
  gn = glm::normalize(gn);
  vec3 dir = m.V[vb] - m.V[va];
  vec3 pn = glm::cross(dir, gn);
  if (glm::length(pn) < 1e-20f) { R.error = "Vértices coincidentes"; return R; }
  KnifePlane kp{glm::normalize(pn), 0, m.V[va], m.V[vb]};
  kp.d = glm::dot(kp.n, m.V[va]);
  R = knife(m, g, kp, &allowed, -1);
  if (R.ok) R.selVerts = {va, vb};
  return R;
}

// ------------------------------------------------------------------ excluir / dissolver
Result removeTris(const Mesh& m, const std::vector<int>& groups, const std::vector<uint8_t>& mask) {
  Result R;
  size_t T = m.triCount();
  std::vector<int> g = groups.size() == T ? groups : std::vector<int>(T, 0);
  Mesh r;
  r.V = m.V;
  std::vector<int> gg;
  int removed = 0;
  for (size_t t = 0; t < T; ++t) {
    if (t < mask.size() && mask[t]) { ++removed; continue; }
    r.F.insert(r.F.end(), {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]});
    gg.push_back(g[t]);
  }
  if (!removed) { R.error = "Nada selecionado para excluir"; return R; }
  tidy(r, gg, nullptr);
  R.mesh = std::move(r);
  R.groups = std::move(gg);
  R.count = removed;
  R.ok = true;
  return R;
}

Result dissolveFaces(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& tris) {
  Result R;
  size_t T = m.triCount();
  std::vector<int> g = groups.size() == T ? groups : std::vector<int>(T, 0);
  std::set<int> gs;
  for (uint32_t t : tris)
    if (t < T) gs.insert(g[t]);
  if (gs.size() < 2) { R.error = "Selecione duas ou mais faces vizinhas para juntar"; return R; }
  int target = *gs.begin();
  for (auto& x : g)
    if (gs.count(x)) x = target;
  R.mesh = m;
  R.groups = std::move(g);
  R.selTris = tris;
  R.count = int(gs.size());
  R.ok = true;
  return R;
}

Result dissolveVerts(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& verts) {
  Result R;
  Mesh r = m;
  std::vector<int> g = groups.size() == m.triCount() ? groups : std::vector<int>(m.triCount(), 0);
  int done = 0, skipped = 0;
  std::vector<uint8_t> dead(m.triCount(), 0);
  int ng = nextGroup(g);
  for (uint32_t v : verts) {
    if (v >= r.V.size()) continue;
    auto vt = vertTris(r);
    std::vector<uint32_t> fan;
    for (uint32_t t : vt[v])
      if (!dead[t]) fan.push_back(t);
    if (fan.size() < 3) { ++skipped; continue; }
    // anel ordenado: cada triângulo (v, x, y) dá a aresta x→y
    std::unordered_map<uint32_t, uint32_t> nxt;
    bool bad = false;
    vec3 nsum(0);
    for (uint32_t t : fan) {
      int k = 0;
      while (r.F[3 * t + k] != v) ++k;
      uint32_t x = r.F[3 * t + (k + 1) % 3], y = r.F[3 * t + (k + 2) % 3];
      if (nxt.count(x)) bad = true;
      nxt[x] = y;
      nsum += triNormalRaw(r, t);
    }
    std::vector<uint32_t> ring;
    if (!bad) {
      uint32_t start = nxt.begin()->first, cur = start;
      for (size_t i = 0; i <= fan.size(); ++i) {
        ring.push_back(cur);
        auto it = nxt.find(cur);
        if (it == nxt.end()) { bad = true; break; }
        cur = it->second;
        if (cur == start) break;
      }
      if (cur != start || ring.size() != fan.size()) bad = true;
    }
    if (bad || glm::length(nsum) < 1e-20f) { ++skipped; continue; }
    vec3 nn = glm::normalize(nsum);
    vec3 u = glm::normalize(std::abs(nn.x) < 0.9f ? glm::cross(nn, vec3(1, 0, 0)) : glm::cross(nn, vec3(0, 1, 0)));
    vec3 w = glm::cross(nn, u);
    std::vector<vec2> P;
    for (uint32_t q : ring) P.push_back(vec2(glm::dot(r.V[q], u), glm::dot(r.V[q], w)));
    std::vector<std::array<int, 3>> tr;
    if (!earClip(P, tr)) { ++skipped; continue; }
    // arestas novas não podem já existir (criaria aresta não-manifold)
    std::unordered_set<uint64_t> edges;
    for (size_t t = 0; t < r.triCount(); ++t) {
      if (dead[t] || std::find(fan.begin(), fan.end(), uint32_t(t)) != fan.end()) continue;
      for (int k = 0; k < 3; ++k) edges.insert(ukey(r.F[3 * t + k], r.F[3 * t + (k + 1) % 3]));
    }
    bool clash = false;
    size_t rn = ring.size();
    for (auto& t3 : tr)
      for (int k = 0; k < 3; ++k) {
        int a = t3[k], b = t3[(k + 1) % 3];
        bool boundary = (a + 1) % int(rn) == b || (b + 1) % int(rn) == a;
        if (!boundary && edges.count(ukey(ring[a], ring[b]))) clash = true;
      }
    if (clash) { ++skipped; continue; }
    int gid = g[fan[0]];
    bool same = true;
    for (uint32_t t : fan) same &= g[t] == gid;
    if (!same) gid = ng++;
    for (uint32_t t : fan) dead[t] = 1;
    for (auto& t3 : tr) {
      r.F.insert(r.F.end(), {ring[t3[0]], ring[t3[1]], ring[t3[2]]});
      g.push_back(gid);
      dead.push_back(0);
    }
    ++done;
  }
  if (!done) { R.error = skipped ? "Não foi possível dissolver (vértice de borda, canto ou não-manifold)" : "Selecione vértices"; return R; }
  Mesh o;
  o.V = r.V;
  std::vector<int> gg;
  for (size_t t = 0; t < r.triCount(); ++t)
    if (!dead[t]) { o.F.insert(o.F.end(), {r.F[3 * t], r.F[3 * t + 1], r.F[3 * t + 2]}); gg.push_back(g[t]); }
  tidy(o, gg, nullptr);
  R.mesh = std::move(o);
  R.groups = std::move(gg);
  R.count = done;
  R.ok = true;
  if (skipped) R.error = std::to_string(skipped) + " vértice(s) de borda/canto não puderam ser dissolvidos";
  return R;
}

// ------------------------------------------------------------------ fundir
namespace {
Result mergeWith(const Mesh& m, const std::vector<int>& groups, std::vector<uint32_t> rep, const std::vector<vec3>& newPos) {
  Result R;
  Mesh r = m;
  for (size_t v = 0; v < r.V.size(); ++v) r.V[v] = newPos[v];
  int merged = 0;
  for (size_t v = 0; v < rep.size(); ++v) merged += rep[v] != v;
  for (auto& i : r.F) i = rep[i];
  std::vector<int> g = groups.size() == m.triCount() ? groups : std::vector<int>(m.triCount(), 0);
  std::vector<uint32_t> map;
  std::vector<uint32_t> survivors;
  for (size_t v = 0; v < rep.size(); ++v)
    if (rep[v] == v) survivors.push_back(uint32_t(v));
  tidy(r, g, &map);
  R.mesh = std::move(r);
  R.groups = std::move(g);
  R.count = merged;
  R.ok = true;
  R.selVerts = remapList(survivors, map);
  return R;
}
}  // namespace

Result mergeByDistance(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& verts, float dist) {
  size_t nv = m.V.size();
  std::vector<uint8_t> use(nv, verts.empty() ? 1 : 0);
  for (uint32_t v : verts)
    if (v < nv) use[v] = 1;
  dist = std::max(dist, 1e-7f);
  std::vector<uint32_t> parent(nv);
  std::iota(parent.begin(), parent.end(), 0u);
  std::function<uint32_t(uint32_t)> find = [&](uint32_t x) {
    while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
    return x;
  };
  struct H { size_t operator()(const glm::ivec3& k) const { return size_t(k.x) * 73856093u ^ size_t(k.y) * 19349663u ^ size_t(k.z) * 83492791u; } };
  std::unordered_map<glm::ivec3, std::vector<uint32_t>, H> grid;
  float q = 1.0f / dist;
  auto cell = [&](const vec3& p) { return glm::ivec3(int(std::floor(p.x * q)), int(std::floor(p.y * q)), int(std::floor(p.z * q))); };
  for (size_t v = 0; v < nv; ++v)
    if (use[v]) grid[cell(m.V[v])].push_back(uint32_t(v));
  float d2 = dist * dist;
  for (size_t v = 0; v < nv; ++v) {
    if (!use[v]) continue;
    glm::ivec3 c = cell(m.V[v]);
    for (int dx = -1; dx <= 1; ++dx)
      for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz) {
          auto it = grid.find(c + glm::ivec3(dx, dy, dz));
          if (it == grid.end()) continue;
          for (uint32_t w : it->second)
            if (w > v) {
              vec3 d = m.V[w] - m.V[v];
              if (glm::dot(d, d) <= d2) {
                uint32_t a = find(uint32_t(v)), b = find(w);
                if (a != b) parent[std::max(a, b)] = std::min(a, b);
              }
            }
        }
  }
  std::vector<uint32_t> rep(nv);
  std::vector<vec3> sum(nv, vec3(0));
  std::vector<int> cnt(nv, 0);
  for (size_t v = 0; v < nv; ++v) {
    rep[v] = find(uint32_t(v));
    sum[rep[v]] += m.V[v];
    cnt[rep[v]]++;
  }
  std::vector<vec3> pos = m.V;
  for (size_t v = 0; v < nv; ++v)
    if (rep[v] == v && cnt[v] > 1) pos[v] = sum[v] / float(cnt[v]);
  return mergeWith(m, groups, rep, pos);
}

Result mergeAtCenter(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& verts) {
  Result R;
  if (verts.size() < 2) { R.error = "Selecione dois ou mais vértices para fundir"; return R; }
  size_t nv = m.V.size();
  std::vector<uint32_t> rep(nv);
  std::iota(rep.begin(), rep.end(), 0u);
  uint32_t target = *std::min_element(verts.begin(), verts.end());
  vec3 c(0);
  for (uint32_t v : verts) { rep[v] = target; c += m.V[v]; }
  std::vector<vec3> pos = m.V;
  pos[target] = c / float(verts.size());
  return mergeWith(m, groups, rep, pos);
}
}  // namespace r3d::edit
