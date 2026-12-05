#include "core/SurfaceCut.h"
#include <manifold/polygon.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>
#include <unordered_set>
#include "core/MeshOps.h"

namespace r3d {

SurfaceCut::SurfaceCut(const Mesh& m) : m_(m), tw_(twins(m)) {}

SurfaceCut::Trace SurfaceCut::traceSegment(vec3 P, int tP, vec3 Q, int tQ) const {
  Trace r;
  r.ok = true;
  if (tP == tQ) return r;
  vec3 d = Q - P;
  float dl = glm::length(d);
  if (dl < 1e-7f) return r;
  vec3 nav = m_.faceNormal(tP) + m_.faceNormal(tQ);
  if (glm::length(nav) < 1e-3f) nav = m_.faceNormal(tP);
  vec3 pn = glm::cross(d, glm::normalize(nav));
  if (glm::length(pn) < 1e-9f) pn = glm::cross(d, vec3(0.123f, 0.456f, 0.789f));
  pn = glm::normalize(pn);
  auto sd = [&](uint32_t v) { return glm::dot(pn, m_.V[v] - P); };
  int bestH = -1;
  float bestDot = -1e30f;
  for (int k = 0; k < 3; ++k) {
    uint32_t a = m_.F[3 * tP + k], b = m_.F[3 * tP + (k + 1) % 3];
    float da = sd(a), db = sd(b);
    if ((da >= 0) != (db >= 0)) {
      float s = da / (da - db);
      vec3 X = glm::mix(m_.V[a], m_.V[b], s);
      float dd = glm::dot(X - P, d);
      if (dd > bestDot) { bestDot = dd; bestH = 3 * tP + k; }
    }
  }
  if (bestH < 0) { r.ok = false; r.error = "falha ao seguir a superfície (ponto em triângulo degenerado)"; return r; }
  int h = bestH, t = tP;
  float travelled = 0, limit = dl * 4.0f + 1.0f;
  vec3 last = P;
  size_t steps = 0;
  while (true) {
    uint32_t a0 = m_.F[h], b0 = m_.F[(h / 3) * 3 + (h % 3 + 1) % 3];
    int tw = tw_[h];
    if (tw < 0) { r.ok = false; r.error = "a malha está aberta ou com defeito nesse ponto (use Verificar > Reparar)"; return r; }
    int t2 = tw / 3;
    float sa = sd(a0), sb = sd(b0);
    vec3 X = glm::mix(m_.V[a0], m_.V[b0], std::clamp(sa / (sa - sb), 0.02f, 0.98f));
    r.nodes.push_back({a0, b0, X, t, t2});
    travelled += glm::distance(X, last);
    last = X;
    if (t2 == tQ) return r;
    if (++steps > 2000000 || travelled > limit) {
      r.ok = false; r.error = "não foi possível ligar dois pontos pela superfície (coloque os pontos mais próximos)"; return r;
    }
    bool found = false;
    for (int k = 0; k < 3; ++k) {
      int hh = 3 * t2 + k;
      if (hh == tw) continue;
      uint32_t a = m_.F[hh], b = m_.F[3 * t2 + (k + 1) % 3];
      if ((sd(a) >= 0) != (sd(b) >= 0)) { h = hh; t = t2; found = true; break; }
    }
    if (!found) { r.ok = false; r.error = "falha numérica ao seguir a superfície"; return r; }
  }
}

SurfaceCut::Trace SurfaceCut::trace(const std::vector<vec3>& pts, const std::vector<int>& tris, bool closed) const {
  Trace out;
  size_t n = pts.size();
  if (n < 2) { out.error = "pontos insuficientes"; return out; }
  // empurra cada ponto levemente para dentro do seu triângulo (robustez)
  std::vector<vec3> P(n);
  for (size_t i = 0; i < n; ++i) {
    int t = tris[i];
    vec3 c = m_.faceCenter(t);
    P[i] = glm::mix(closestOnTri(pts[i], m_.v(t, 0), m_.v(t, 1), m_.v(t, 2)), c, 0.03f);
  }
  size_t segs = closed ? n : n - 1;
  for (size_t i = 0; i < segs; ++i) {
    size_t j = (i + 1) % n;
    Trace r = traceSegment(P[i], tris[i], P[j], tris[j]);
    if (!r.ok) return r;
    out.nodes.insert(out.nodes.end(), r.nodes.begin(), r.nodes.end());
  }
  if (closed) {
    // remove idas-e-voltas pela mesma aresta
    bool changed = true;
    auto& N = out.nodes;
    while (changed && N.size() >= 2) {
      changed = false;
      for (size_t i = 0; i < N.size() && N.size() >= 2;) {
        size_t j = (i + 1) % N.size();
        if (ukey(N[i].a, N[i].b) == ukey(N[j].a, N[j].b)) {
          if (j > i) { N.erase(N.begin() + j); N.erase(N.begin() + i); }
          else { N.erase(N.begin() + i); N.erase(N.begin() + j); }
          changed = true;
        } else ++i;
      }
    }
  }
  out.ok = true;
  return out;
}

SurfaceCut::Cut SurfaceCut::cut(std::vector<PathNode> nodes, const CapFn* capFn) const {
  Cut res;
  size_t K = nodes.size();
  if (K < 3) { res.error = "o contorno é pequeno demais para cortar"; return res; }
  uint32_t nv = (uint32_t)m_.V.size();
  std::unordered_map<uint64_t, uint32_t> edgeNode;
  for (size_t k = 0; k < K; ++k) {
    uint64_t ek = ukey(nodes[k].a, nodes[k].b);
    if (edgeNode.count(ek)) { res.error = "o contorno cruza a mesma aresta duas vezes (não pode se cruzar nem dar duas voltas)"; return res; }
    edgeNode[ek] = (uint32_t)k;
  }
  if (nodes[K - 1].tOut != nodes[0].tIn) { res.error = "o contorno não está fechado — feche o desenho voltando ao ponto inicial"; return res; }
  std::unordered_map<int, uint32_t> triPair;
  for (size_t k = 0; k < K; ++k) {
    int t = nodes[k].tOut;
    if (nodes[(k + 1) % K].tIn != t) { res.error = "caminho inconsistente"; return res; }
    if (triPair.count(t)) { res.error = "o contorno passa duas vezes pelo mesmo triângulo (afaste mais o desenho de si mesmo)"; return res; }
    triPair[t] = (uint32_t)k;
  }
  std::vector<vec3> pos = m_.V;
  for (size_t k = 0; k < K; ++k) pos.push_back(nodes[k].p);
  for (size_t k = 0; k < K; ++k) pos.push_back(nodes[k].p);
  std::vector<uint32_t> nidx;
  nidx.reserve(m_.F.size() + K * 6);
  size_t nt = m_.triCount();
  for (size_t t = 0; t < nt; ++t) {
    auto it = triPair.find((int)t);
    if (it == triPair.end()) { nidx.insert(nidx.end(), {m_.F[3 * t], m_.F[3 * t + 1], m_.F[3 * t + 2]}); continue; }
    const PathNode &n1 = nodes[it->second], &n2 = nodes[(it->second + 1) % K];
    uint32_t v[3] = {m_.F[3 * t], m_.F[3 * t + 1], m_.F[3 * t + 2]};
    int jw = -1;
    for (int q = 0; q < 3; ++q) {
      uint32_t x = v[q];
      if ((x == n1.a || x == n1.b) && (x == n2.a || x == n2.b)) jw = q;
    }
    if (jw < 0) { res.error = "caminho inconsistente (arestas sem vértice comum)"; return res; }
    uint32_t a = v[jw], b = v[(jw + 1) % 3], c = v[(jw + 2) % 3];
    uint32_t P = nv + edgeNode[ukey(a, b)], Q = nv + edgeNode[ukey(c, a)];
    nidx.insert(nidx.end(), {a, P, Q, P, b, c, P, c, Q});
  }
  // classificação dos lados (união-busca por arestas fora do caminho)
  uint32_t N2 = nv + 2 * (uint32_t)K;
  (void)N2;
  std::unordered_set<uint64_t> pathEdges;
  for (size_t k = 0; k < K; ++k) pathEdges.insert(ukey(nv + (uint32_t)k, nv + (uint32_t)((k + 1) % K)));
  size_t ntt = nidx.size() / 3;
  std::vector<int> par(ntt);
  std::iota(par.begin(), par.end(), 0);
  auto find = [&](int x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; };
  std::unordered_map<uint64_t, int> first;
  first.reserve(ntt * 2);
  std::vector<int> e0tris;
  uint64_t e0 = ukey(nv, nv + 1);
  for (size_t t = 0; t < ntt; ++t)
    for (int j = 0; j < 3; ++j) {
      uint64_t ek = ukey(nidx[3 * t + j], nidx[3 * t + (j + 1) % 3]);
      if (pathEdges.count(ek)) { if (ek == e0) e0tris.push_back((int)t); continue; }
      auto f = first.find(ek);
      if (f != first.end()) { int r1 = find(f->second), r2 = find((int)t); if (r1 != r2) par[r1] = r2; }
      else first[ek] = (int)t;
    }
  if (e0tris.size() != 2) { res.error = "caminho inconsistente (tampa)"; return res; }
  int ra = find(e0tris[0]), rb = find(e0tris[1]);
  if (ra == rb) { res.error = "o contorno não separa a peça: ele precisa dar a volta completa (ex.: em volta do braço) ou envolver uma região"; return res; }
  std::vector<uint8_t> side(ntt, 0);
  size_t ca = 0, cb = 0;
  for (size_t t = 0; t < ntt; ++t) {
    int r = find((int)t);
    if (r == ra) { side[t] = 1; ca++; } else if (r == rb) { side[t] = 2; cb++; }
  }
  // o lado com menos área é o "recorte"
  auto sideArea = [&](int s) {
    double a = 0;
    for (size_t t = 0; t < ntt; ++t)
      if (side[t] == s) a += glm::length(glm::cross(pos[nidx[3 * t + 1]] - pos[nidx[3 * t]], pos[nidx[3 * t + 2]] - pos[nidx[3 * t]]));
    return a;
  };
  int small = sideArea(1) <= sideArea(2) ? 1 : 2;
  (void)ca; (void)cb;
  std::vector<uint32_t> ia, ib;
  bool aHasFwd = false;
  for (size_t t = 0; t < ntt; ++t) {
    int s = side[t] ? side[t] : 3 - small;
    uint32_t tri[3] = {nidx[3 * t], nidx[3 * t + 1], nidx[3 * t + 2]};
    if (s == 2)
      for (auto& x : tri) if (x >= nv) x += (uint32_t)K;
    if (s == 1) {
      for (int j = 0; j < 3; ++j) if (tri[j] == nv && tri[(j + 1) % 3] == nv + 1) aHasFwd = true;
      ia.insert(ia.end(), tri, tri + 3);
    } else ib.insert(ib.end(), tri, tri + 3);
  }
  // tampa: triangulação do contorno projetado no plano médio (Newell)
  dvec3 nrm(0), cen(0);
  for (size_t k = 0; k < K; ++k) {
    dvec3 p0 = nodes[k].p, p1 = nodes[(k + 1) % K].p;
    nrm += dvec3((p0.y - p1.y) * (p0.z + p1.z), (p0.z - p1.z) * (p0.x + p1.x), (p0.x - p1.x) * (p0.y + p1.y));
    cen += p0;
  }
  cen /= double(K);
  if (glm::length(nrm) < 1e-18) nrm = dvec3(0, 0, 1);
  mat4 inv = glm::inverse(frameZ(vec3(cen), vec3(glm::normalize(nrm))));
  manifold::PolygonsIdx polys(1);
  for (size_t k = 0; k < K; ++k) {
    vec3 l = vec3(inv * glm::vec4(nodes[k].p, 1));
    polys[0].push_back({manifold::vec2(l.x, l.y), int(k)});
  }
  std::vector<std::array<uint32_t, 3>> cap;  // índices locais (K = centro)
  bool useCenter = false;
  std::vector<vec3> capExtra;
  if (capFn) {
    std::vector<vec3> loopPts(K);
    for (size_t k = 0; k < K; ++k) loopPts[k] = nodes[k].p;
    dvec3 pc(0);
    double pa = 0;
    for (size_t t = 0; t < ntt; ++t)
      if (side[t] == small) {
        dvec3 a = pos[nidx[3 * t]], b = pos[nidx[3 * t + 1]], c = pos[nidx[3 * t + 2]];
        double ar = glm::length(glm::cross(b - a, c - a));
        pc += (a + b + c) / 3.0 * ar;
        pa += ar;
      }
    vec3 pieceDir = pa > 0 ? vec3(pc / pa - cen) : vec3(0);
    CapMesh cm = (*capFn)(loopPts, pieceDir);
    if (!cm.ok) { res.error = cm.error.empty() ? "não foi possível montar a tampa" : cm.error; return res; }
    cap = std::move(cm.tris);
    capExtra = std::move(cm.extra);
  }
  if (!capFn) try {
    auto tr = manifold::TriangulateIdx(polys);
    if (tr.size() == K - 2) for (auto& t : tr) cap.push_back({(uint32_t)t[0], (uint32_t)t[1], (uint32_t)t[2]});
  } catch (...) {}
  if (cap.empty()) {
    useCenter = true;
    for (size_t k = 0; k < K; ++k) cap.push_back({(uint32_t)k, (uint32_t)((k + 1) % K), (uint32_t)K});
  }
  // triângulos da tampa seguem o sentido do contorno; A precisa do sentido oposto ao da sua borda
  uint32_t cA = (uint32_t)pos.size();
  if (useCenter) { pos.push_back(vec3(cen)); pos.push_back(vec3(cen)); }
  uint32_t eA = (uint32_t)pos.size(), nE = (uint32_t)capExtra.size();
  for (auto& q : capExtra) pos.push_back(q);  // cópia da peça A
  for (auto& q : capExtra) pos.push_back(q);  // cópia da peça B
  for (auto& t : cap) {
    uint32_t A3[3], B3[3];
    for (int j = 0; j < 3; ++j) {
      if (capFn) {
        A3[j] = t[j] < K ? nv + t[j] : eA + (t[j] - (uint32_t)K);
        B3[j] = t[j] < K ? nv + (uint32_t)K + t[j] : eA + nE + (t[j] - (uint32_t)K);
        continue;
      }
      A3[j] = t[j] == K ? cA : nv + t[j];
      B3[j] = t[j] == K ? cA + 1 : nv + (uint32_t)K + t[j];
    }
    if (aHasFwd) {  // A tem nv->nv+1 na borda: tampa de A invertida
      ia.insert(ia.end(), {A3[0], A3[2], A3[1]});
      ib.insert(ib.end(), {B3[0], B3[1], B3[2]});
    } else {
      ia.insert(ia.end(), {A3[0], A3[1], A3[2]});
      ib.insert(ib.end(), {B3[0], B3[2], B3[1]});
    }
  }
  {  // tampa isolada (no sentido da peça) para a prévia
    std::vector<uint32_t> ic;
    size_t capStart = (small == 1 ? ia.size() : ib.size()) - cap.size() * 3;
    const auto& src = small == 1 ? ia : ib;
    ic.assign(src.begin() + capStart, src.end());
    res.cap = compact(pos, ic);
  }
  Mesh A = compact(pos, ia), B = compact(pos, ib);
  if (small == 1) { res.piece = std::move(A); res.rest = std::move(B); }
  else { res.piece = std::move(B); res.rest = std::move(A); }
  res.ok = true;
  return res;
}

SurfaceCut::Loop SurfaceCut::regionLoop(const std::vector<uint8_t>& sel) const {
  Loop out;
  size_t nt = m_.triCount();
  std::vector<uint8_t> inr(nt, 0);
  size_t nsel = 0;
  for (size_t t = 0; t < nt; ++t)
    if (sel[m_.F[3 * t]] && sel[m_.F[3 * t + 1]] && sel[m_.F[3 * t + 2]]) { inr[t] = 1; nsel++; }
  if (!nsel) { out.error = "pinte uma área maior sobre a peça"; return out; }
  if (nsel == nt) { out.error = "você pintou a peça inteira: pinte só a parte que quer separar"; return out; }
  // componentes do complemento: só a maior fica fora
  std::vector<int> comp(nt, -1);
  std::vector<size_t> sizes;
  for (size_t s = 0; s < nt; ++s) {
    if (inr[s] || comp[s] >= 0) continue;
    int cid = (int)sizes.size();
    std::vector<int> st{(int)s};
    comp[s] = cid;
    size_t cnt = 0;
    while (!st.empty()) {
      int t = st.back(); st.pop_back(); cnt++;
      for (int k = 0; k < 3; ++k) {
        int o = twinTri(3 * t + k);
        if (o < 0 || inr[o] || comp[o] >= 0) continue;
        comp[o] = cid; st.push_back(o);
      }
    }
    sizes.push_back(cnt);
  }
  size_t big = std::max_element(sizes.begin(), sizes.end()) - sizes.begin();
  for (size_t t = 0; t < nt; ++t) if (!inr[t] && comp[t] != (int)big) inr[t] = 1;
  // da região pintada, só o maior pedaço conectado conta (respingos soltos são ignorados)
  {
    std::vector<int> rc(nt, -1);
    std::vector<size_t> rs;
    for (size_t s = 0; s < nt; ++s) {
      if (!inr[s] || rc[s] >= 0) continue;
      int cid = (int)rs.size();
      std::vector<int> st{(int)s};
      rc[s] = cid;
      size_t cnt = 0;
      while (!st.empty()) {
        int t = st.back(); st.pop_back(); cnt++;
        for (int k = 0; k < 3; ++k) {
          int o = twinTri(3 * t + k);
          if (o < 0 || !inr[o] || rc[o] >= 0) continue;
          rc[o] = cid; st.push_back(o);
        }
      }
      rs.push_back(cnt);
    }
    if (rs.size() > 1) {
      int keep = int(std::max_element(rs.begin(), rs.end()) - rs.begin());
      for (size_t t = 0; t < nt; ++t) if (inr[t] && rc[t] != keep) inr[t] = 0;
    }
  }
  // suaviza a borda: triângulos com 2+ vizinhos na região entram (evita bicos e toques num ponto)
  for (int pass = 0; pass < 2; ++pass) {
    std::vector<uint8_t> add;
    for (size_t t = 0; t < nt; ++t) {
      if (inr[t]) continue;
      int c = 0;
      for (int k = 0; k < 3; ++k) { int o = twinTri(3 * t + k); if (o >= 0 && inr[o]) c++; }
      if (c >= 2) add.push_back(1); else add.push_back(0);
    }
    size_t j = 0;
    for (size_t t = 0; t < nt; ++t) if (!inr[t]) { if (add[j]) inr[t] = 1; j++; }
  }
  std::unordered_map<uint32_t, uint32_t> nxt;
  for (size_t t = 0; t < nt; ++t) {
    if (!inr[t]) continue;
    for (int k = 0; k < 3; ++k) {
      int o = twinTri(3 * t + k);
      if (o >= 0 && inr[o]) continue;
      uint32_t a = m_.F[3 * t + k], b = m_.F[3 * t + (k + 1) % 3];
      if (nxt.count(a)) { out.error = "a borda da área pintada se toca num ponto; pinte com bordas mais limpas"; return out; }
      nxt[a] = b;
    }
  }
  if (nxt.empty()) { out.error = "a área pintada não tem borda"; return out; }
  uint32_t start = nxt.begin()->first;
  std::vector<uint32_t> loop{start};
  uint32_t cur = nxt[start];
  while (cur != start && loop.size() <= nxt.size()) {
    loop.push_back(cur);
    auto it = nxt.find(cur);
    cur = it == nxt.end() ? start : it->second;
  }
  if (loop.size() != nxt.size()) {
    out.error = "a área pintada tem contornos separados; pinte uma região única (ex.: o braço inteiro ou um anel em volta dele)";
    return out;
  }
  size_t L = loop.size();
  std::vector<vec3> pts(L);
  for (size_t i = 0; i < L; ++i) pts[i] = m_.V[loop[i]];
  for (int it = 0; it < 4; ++it) {
    std::vector<vec3> np(L);
    for (size_t i = 0; i < L; ++i) np[i] = (pts[(i + L - 1) % L] + pts[i] * 2.0f + pts[(i + 1) % L]) * 0.25f;
    pts.swap(np);
  }
  std::unordered_map<uint32_t, std::vector<int>> vt;
  for (auto v : loop) vt[v];
  for (size_t t = 0; t < nt; ++t)
    for (int k = 0; k < 3; ++k) { auto it = vt.find(m_.F[3 * t + k]); if (it != vt.end()) it->second.push_back((int)t); }
  float total = 0;
  for (size_t i = 0; i < L; ++i) total += glm::distance(m_.V[loop[i]], m_.V[loop[(i + 1) % L]]);
  float spacing = std::max(total / L * 2.0f, total / 160.0f), acc = spacing;
  for (size_t i = 0; i < L; ++i) {
    if (i > 0) acc += glm::distance(m_.V[loop[i]], m_.V[loop[i - 1]]);
    if (acc < spacing) continue;
    acc = 0;
    vec3 q = pts[i];
    std::unordered_set<int> cand;
    for (int t : vt[loop[i]]) {
      cand.insert(t);
      for (int k = 0; k < 3; ++k) { int o = twinTri(3 * t + k); if (o >= 0) cand.insert(o); }
    }
    float bd = 1e30f; vec3 bp = q; int bt = -1;
    for (int t : cand) {
      vec3 cp = closestOnTri(q, m_.v(t, 0), m_.v(t, 1), m_.v(t, 2));
      float dd = glm::dot(cp - q, cp - q);
      if (dd < bd) { bd = dd; bp = glm::mix(cp, m_.faceCenter(t), 0.05f); bt = t; }
    }
    out.pts.push_back(bp);
    out.tris.push_back(bt);
  }
  if (out.pts.size() < 3) { out.error = "a área pintada é pequena demais"; return out; }
  out.ok = true;
  return out;
}

SurfaceCut::Cut surfaceLoopCut(const Mesh& m, const std::vector<vec3>& P) { return surfaceLoopCutEx(m, P, nullptr); }

SurfaceCut::Cut surfaceLoopCutEx(const Mesh& m, const std::vector<vec3>& P, const CapFn* capFn) {
  SurfaceCut::Cut res;
  if (P.size() < 3) { res.error = "coloque pelo menos 3 pontos sobre a malha"; return res; }
  float perim = 0;
  vec3 ctr(0);
  for (size_t i = 0; i < P.size(); ++i) { perim += glm::distance(P[i], P[(i + 1) % P.size()]); ctr += P[i]; }
  ctr /= float(P.size());
  float ml = std::max(perim / 120.0f, m.bbox().diag() / 5000.0f);
  float band = ml * 3.0f, reach = 0;
  for (auto& q : P) reach = std::max(reach, glm::distance(q, ctr));
  reach += band + maxEdge(m);
  Mesh r = refineRegion(m, ml, [&](const vec3& a, const vec3& b) { return segDistToPolyline(a, b, P, true) < band; }, ctr, reach);
  std::vector<int> T;
  for (auto& q : P) T.push_back(nearestTri(r, q, ml * 3.0f));
  SurfaceCut sc(r);
  auto tr = sc.trace(P, T, true);
  if (!tr.ok) { res.error = tr.error; return res; }
  return sc.cut(tr.nodes, capFn);
}

SurfaceCut::Cut brushRegionCut(const Mesh& m, const std::vector<uint8_t>& sel) {
  SurfaceCut sc(m);
  auto lp = sc.regionLoop(sel);
  if (!lp.ok) { SurfaceCut::Cut r; r.error = lp.error; return r; }
  return surfaceLoopCut(m, lp.pts);
}
}  // namespace r3d
