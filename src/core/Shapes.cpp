#include "core/Shapes.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "core/MeshOps.h"

namespace r3d::shapes {
namespace {
constexpr double kPi = 3.14159265358979323846;
int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
float pos(float v, float lo = 0.01f) { return std::max(lo, std::isfinite(v) ? v : lo); }

/// Soma de triângulos -> malha soldada (posições idênticas viram o mesmo vértice), sem degenerados
Mesh finish(std::vector<vec3>& soup) {
  Mesh m = weld(soup);
  return removeDegenerate(std::move(m));
}
void tri(std::vector<vec3>& s, const vec3& a, const vec3& b, const vec3& c) { s.insert(s.end(), {a, b, c}); }
void quad(std::vector<vec3>& s, const vec3& a, const vec3& b, const vec3& c, const vec3& d) { tri(s, a, b, c); tri(s, a, c, d); }

/// Caixa com grade em cada face (coordenadas calculadas pela mesma fórmula nas arestas compartilhadas)
Mesh gridBox(const vec3& size, int nx, int ny, int nz) {
  int n[3] = {nx, ny, nz};
  vec3 lo(-size.x / 2, -size.y / 2, 0), hi(size.x / 2, size.y / 2, size.z);
  auto coord = [&](int axis, int i) -> float {
    if (i <= 0) return lo[axis];
    if (i >= n[axis]) return hi[axis];
    return lo[axis] + (hi[axis] - lo[axis]) * float(i) / float(n[axis]);
  };
  std::vector<vec3> s;
  for (int axis = 0; axis < 3; ++axis) {
    int u = (axis + 1) % 3, v = (axis + 2) % 3;
    for (int side = 0; side < 2; ++side) {
      for (int i = 0; i < n[u]; ++i)
        for (int j = 0; j < n[v]; ++j) {
          auto P = [&](int a, int b) {
            vec3 p;
            p[axis] = side ? hi[axis] : lo[axis];
            p[u] = coord(u, a);
            p[v] = coord(v, b);
            return p;
          };
          vec3 a = P(i, j), b = P(i + 1, j), c = P(i + 1, j + 1), d = P(i, j + 1);
          // (u, v, axis) é destro: lado + com a→b→c, lado − invertido
          if (side) quad(s, a, b, c, d);
          else quad(s, a, d, c, b);
        }
    }
  }
  return finish(s);
}

Mesh gridPlane(const vec3& size, int nx, int ny) {
  std::vector<vec3> s;
  auto cx = [&](int i) { return i >= nx ? size.x / 2 : -size.x / 2 + size.x * float(i) / float(nx); };
  auto cy = [&](int j) { return j >= ny ? size.y / 2 : -size.y / 2 + size.y * float(j) / float(ny); };
  for (int i = 0; i < nx; ++i)
    for (int j = 0; j < ny; ++j) quad(s, {cx(i), cy(j), 0}, {cx(i + 1), cy(j), 0}, {cx(i + 1), cy(j + 1), 0}, {cx(i), cy(j + 1), 0});
  return finish(s);
}

Mesh icosphere(float r, int subdiv) {
  const float t = float((1.0 + std::sqrt(5.0)) / 2.0);
  std::vector<vec3> V = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
                         {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  std::vector<uint32_t> F = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                             3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
  for (auto& v : V) v = glm::normalize(v);
  for (int s = 0; s < subdiv; ++s) {
    std::map<uint64_t, uint32_t> mid;
    auto midpoint = [&](uint32_t a, uint32_t b) {
      uint64_t k = ukey(a, b);
      auto it = mid.find(k);
      if (it != mid.end()) return it->second;
      V.push_back(glm::normalize(V[a] + V[b]));
      return mid[k] = uint32_t(V.size() - 1);
    };
    std::vector<uint32_t> nf;
    nf.reserve(F.size() * 4);
    for (size_t i = 0; i < F.size(); i += 3) {
      uint32_t a = F[i], b = F[i + 1], c = F[i + 2];
      uint32_t ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
      nf.insert(nf.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
    }
    F.swap(nf);
  }
  Mesh m;
  m.V = V;
  m.F = F;
  for (auto& v : m.V) v = v * r + vec3(0, 0, r);
  return m;
}

Mesh wedge(const vec3& sz) {
  // seção triangular retângula no plano XZ (ângulo reto em x−, z0), extrudada em Y
  float x0 = -sz.x / 2, x1 = sz.x / 2, y0 = -sz.y / 2, y1 = sz.y / 2, z1 = sz.z;
  vec3 a0(x0, y0, 0), b0(x1, y0, 0), c0(x0, y0, z1), a1(x0, y1, 0), b1(x1, y1, 0), c1(x0, y1, z1);
  std::vector<vec3> s;
  tri(s, a0, b0, c0);          // frente (y−): a0→b0→c0 tem normal −Y
  tri(s, a1, c1, b1);          // trás
  quad(s, a0, a1, b1, b0);     // base
  quad(s, a0, c0, c1, a1);     // lado x−
  quad(s, b0, b1, c1, c0);     // rampa
  Mesh m = finish(s);
  if (m.volume() < 0)
    for (size_t t = 0; t < m.triCount(); ++t) std::swap(m.F[3 * t + 1], m.F[3 * t + 2]);
  return m;
}
}  // namespace

Mesh revolve(const std::vector<vec2>& prof, int n, bool closed, Cap cap, float rot) {
  n = std::max(3, n);
  std::vector<vec3> s;
  auto ring = [&](size_t j, int i) -> vec3 {
    const vec2& p = prof[j];
    if (p.x <= 0) return vec3(0, 0, p.y);
    double a = rot + 2 * kPi * double(i % n) / double(n);  // índice módulo n: a costura fecha exatamente
    return vec3(float(p.x * std::cos(a)), float(p.x * std::sin(a)), p.y);
  };
  size_t m = prof.size();
  size_t segs = closed ? m : m - 1;
  for (size_t j = 0; j < segs; ++j) {
    size_t k = (j + 1) % m;
    for (int i = 0; i < n; ++i) {
      vec3 a = ring(j, i), b = ring(j, i + 1), c = ring(k, i + 1), d = ring(k, i);
      if (prof[j].x <= 0) tri(s, a, c, d);       // polo embaixo
      else if (prof[k].x <= 0) tri(s, a, b, c);  // polo em cima
      else quad(s, a, b, c, d);
    }
  }
  if (!closed && cap != Cap::None) {
    auto capRing = [&](size_t j, bool top) {
      if (prof[j].x <= 0) return;
      vec3 ctr(0, 0, prof[j].y);
      for (int i = 0; i < n; ++i) {
        vec3 a = ring(j, i), b = ring(j, i + 1);
        if (cap == Cap::Fan) { if (top) tri(s, ctr, a, b); else tri(s, ctr, b, a); }
        else if (i >= 1 && i + 1 < n) {  // N-ágono: leque a partir do vértice 0
          vec3 o = ring(j, 0);
          if (top) tri(s, o, a, b); else tri(s, o, b, a);
        }
      }
    };
    capRing(0, false);
    capRing(m - 1, true);
  }
  Mesh r = finish(s);
  return r;
}

const char* kindName(Kind k) {
  switch (k) {
    case Kind::Cube: return "Cubo";
    case Kind::Cylinder: return "Cilindro";
    case Kind::Cone: return "Cone";
    case Kind::UVSphere: return "Esfera UV";
    case Kind::IcoSphere: return "Icosfera";
    case Kind::Torus: return "Toro";
    case Kind::Plane: return "Plano / grade";
    case Kind::Circle: return "Círculo / disco";
    case Kind::Tube: return "Tubo";
    case Kind::Capsule: return "Cápsula";
    case Kind::Wedge: return "Cunha";
    case Kind::Pyramid: return "Pirâmide";
    default: return "Forma";
  }
}
const char* kindIcon(Kind k) {
  switch (k) {
    case Kind::Cube: return "cube";
    case Kind::Cylinder: return "cylinder";
    case Kind::Cone: return "cone";
    case Kind::UVSphere: return "sphere";
    case Kind::IcoSphere: return "ico";
    case Kind::Torus: return "torus";
    case Kind::Plane: return "gridplane";
    case Kind::Circle: return "disc";
    case Kind::Tube: return "tube";
    case Kind::Capsule: return "capsule";
    case Kind::Wedge: return "wedge";
    case Kind::Pyramid: return "pyramid";
    default: return "cube";
  }
}

Params defaults(Kind k) {
  Params p;
  p.kind = k;
  switch (k) {
    case Kind::Cylinder: p.vertices = 32; break;
    case Kind::Cone: p.radius = 10; p.radius2 = 0; p.vertices = 32; break;
    case Kind::UVSphere: p.vertices = 32; p.rings = 16; break;
    case Kind::IcoSphere: p.subdiv = 2; break;
    case Kind::Torus: p.vertices = 48; p.rings = 16; break;
    case Kind::Plane: p.size = vec3(40, 40, 0); p.segX = p.segY = 1; p.thickness = 0; break;
    case Kind::Circle: p.vertices = 32; p.thickness = 2; break;
    case Kind::Tube: p.radius = 10; p.inner = 7; p.vertices = 32; break;
    case Kind::Capsule: p.radius = 6; p.depth = 30; p.vertices = 32; p.rings = 8; break;
    case Kind::Wedge: p.size = vec3(20, 20, 12); break;
    case Kind::Pyramid: p.size = vec3(20, 20, 16); p.vertices = 4; break;
    default: break;
  }
  return p;
}

bool producesSolid(const Params& p) {
  switch (p.kind) {
    case Kind::Plane: return p.thickness > 0;
    case Kind::Circle: return p.thickness > 0;
    case Kind::Cylinder: case Kind::Cone: return p.cap != Cap::None;
    default: return true;
  }
}

Mesh make(const Params& in, std::string* warn) {
  Params p = in;
  int n = clampi(p.vertices, 3, 512);
  std::string w;
  Mesh m;
  switch (p.kind) {
    case Kind::Cube:
      m = gridBox(glm::max(p.size, vec3(0.01f)), clampi(p.segX, 1, 64), clampi(p.segY, 1, 64), clampi(p.segZ, 1, 64));
      break;
    case Kind::Cylinder: {
      float h = pos(p.depth), r = pos(p.radius);
      m = revolve({{r, 0}, {r, h}}, n, false, p.cap);
      break;
    }
    case Kind::Cone: {
      float h = pos(p.depth), r1 = std::max(0.0f, p.radius), r2 = std::max(0.0f, p.radius2);
      if (r1 <= 0 && r2 <= 0) r1 = 0.01f;
      std::vector<vec2> pr;
      pr.push_back({r1, 0});
      pr.push_back({r2, h});
      m = revolve(pr, n, false, p.cap);
      break;
    }
    case Kind::Pyramid: {
      vec3 sz = glm::max(p.size, vec3(0.01f));
      int sides = clampi(p.vertices, 3, 64);
      float r = sides == 4 ? 0.5f * std::sqrt(2.0f) : 0.5f * std::max(sz.x, sz.y);
      m = revolve({{r, 0}, {0, sz.z}}, sides, false, Cap::NGon, sides == 4 ? float(kPi / 4) : 0.0f);
      if (sides == 4) {  // base quadrada/retangular exata (x, y)
        for (auto& v : m.V) { v.x *= sz.x; v.y *= sz.y; }
      }
      break;
    }
    case Kind::UVSphere: {
      float r = pos(p.radius);
      int rings = clampi(p.rings, 2, 256);
      std::vector<vec2> pr;
      for (int j = 0; j <= rings; ++j) {
        double phi = -kPi / 2 + kPi * double(j) / rings;
        float rr = (j == 0 || j == rings) ? 0.0f : float(r * std::cos(phi));
        pr.push_back({rr, float(r + r * std::sin(phi))});
      }
      pr.front().y = 0;
      pr.back().y = 2 * r;
      m = revolve(pr, n, false, Cap::None);
      break;
    }
    case Kind::IcoSphere: m = icosphere(pos(p.radius), clampi(p.subdiv, 0, 6)); break;
    case Kind::Torus: {
      float R = pos(p.major), r = pos(p.minor);
      if (r >= R) { r = R * 0.95f; w = "Raio menor ajustado: precisa ser menor que o raio maior para o toro ser um sólido."; }
      int rs = clampi(p.rings, 3, 256);
      std::vector<vec2> pr;
      for (int j = 0; j < rs; ++j) {
        double a = -kPi / 2 + 2 * kPi * double(j) / rs;  // anti-horário no plano (r, z)
        pr.push_back({float(R + r * std::cos(a)), float(r + r * std::sin(a))});
      }
      m = revolve(pr, n, true, Cap::None);
      break;
    }
    case Kind::Tube: {
      float ro = pos(p.radius), ri = pos(p.inner), h = pos(p.depth);
      if (ri >= ro) { ri = ro * 0.8f; w = "Raio interno ajustado: precisa ser menor que o externo."; }
      m = revolve({{ro, 0}, {ro, h}, {ri, h}, {ri, 0}}, n, true, Cap::None);
      break;
    }
    case Kind::Capsule: {
      float r = pos(p.radius), L = std::max(p.depth, 2 * r + 0.01f);
      int rings = clampi(p.rings, 2, 128);
      std::vector<vec2> pr;
      for (int j = 0; j <= rings; ++j) {  // semiesfera de baixo
        double phi = -kPi / 2 + (kPi / 2) * double(j) / rings;
        pr.push_back({j == 0 ? 0.0f : float(r * std::cos(phi)), float(r + r * std::sin(phi))});
      }
      for (int j = 0; j <= rings; ++j) {  // semiesfera de cima
        double phi = (kPi / 2) * double(j) / rings;
        pr.push_back({j == rings ? 0.0f : float(r * std::cos(phi)), float(L - r + r * std::sin(phi))});
      }
      pr.front().y = 0;
      pr.back().y = L;
      m = revolve(pr, n, false, Cap::None);
      break;
    }
    case Kind::Wedge: m = wedge(glm::max(p.size, vec3(0.01f))); break;
    case Kind::Plane: {
      vec3 sz(pos(p.size.x), pos(p.size.y), 0);
      int nx = clampi(p.segX, 1, 256), ny = clampi(p.segY, 1, 256);
      if (p.thickness > 0) m = gridBox(vec3(sz.x, sz.y, p.thickness), nx, ny, 1);
      else {
        m = gridPlane(sz, nx, ny);
        w = "Plano sem espessura é uma superfície aberta: não pode ser impresso nem usado em booleanas. Dê uma espessura para virar sólido.";
      }
      break;
    }
    case Kind::Circle: {
      float r = pos(p.radius), t = p.thickness;
      if (p.ring) {
        float ri = pos(p.inner);
        if (ri >= r) { ri = r * 0.8f; w = "Raio interno ajustado: precisa ser menor que o externo."; }
        if (t > 0) m = revolve({{r, 0}, {r, t}, {ri, t}, {ri, 0}}, n, true, Cap::None);
        else m = revolve({{ri, 0}, {r, 0}}, n, false, Cap::None);  // anel plano (superfície)
      } else if (t > 0) {
        m = revolve({{r, 0}, {r, t}}, n, false, p.cap == Cap::None ? Cap::NGon : p.cap);
      } else {
        Cap c = p.cap == Cap::None ? Cap::NGon : p.cap;  // disco plano: só a tampa de cima
        std::vector<vec3> s;
        for (int i = 0; i < n; ++i) {
          auto P = [&](int k) { double a = 2 * kPi * double(k % n) / n; return vec3(float(r * std::cos(a)), float(r * std::sin(a)), 0); };
          if (c == Cap::Fan) tri(s, vec3(0), P(i), P(i + 1));
          else if (i >= 1 && i + 1 < n) tri(s, P(0), P(i), P(i + 1));
        }
        m = finish(s);
      }
      if (t <= 0) w = "Círculo sem espessura é uma superfície aberta: não pode ser impresso. Dê uma espessura para virar um disco sólido.";
      break;
    }
    default: m = gridBox(vec3(20), 1, 1, 1);
  }
  if ((p.kind == Kind::Cylinder || p.kind == Kind::Cone) && p.cap == Cap::None)
    w = "Sem tampas a forma fica aberta (não imprimível). Escolha N-ágono ou Leque para fechá-la.";
  // orientação: volume positivo (normais para fora) — só para sólidos
  if (m.volume() < 0 && producesSolid(p))
    for (size_t t = 0; t < m.triCount(); ++t) std::swap(m.F[3 * t + 1], m.F[3 * t + 2]);
  if (warn) *warn = w;
  return m;
}
}  // namespace r3d::shapes
