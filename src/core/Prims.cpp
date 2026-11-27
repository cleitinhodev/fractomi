#include "core/Prims.h"
#include <algorithm>
#include <cmath>

namespace r3d::prims {
static const float PI = 3.14159265358979f;

Mesh box(const vec3& s, const mat4& t) {
  Mesh m;
  vec3 h = s * 0.5f;
  for (int i = 0; i < 8; ++i) m.V.push_back(vec3((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z));
  uint32_t f[] = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
  m.F.assign(f, f + 36);
  return m.transformed(t);
}

Mesh frustum(float r0, float r1, float z0, float z1, int n, const mat4& t, float rot) {
  Mesh m;
  for (int i = 0; i < n; ++i) {
    float a = rot + 2 * PI * i / n;
    m.V.push_back(vec3(r0 * std::cos(a), r0 * std::sin(a), z0));
  }
  for (int i = 0; i < n; ++i) {
    float a = rot + 2 * PI * i / n;
    m.V.push_back(vec3(r1 * std::cos(a), r1 * std::sin(a), z1));
  }
  uint32_t cb = (uint32_t)m.V.size(); m.V.push_back(vec3(0, 0, z0));
  uint32_t ct = (uint32_t)m.V.size(); m.V.push_back(vec3(0, 0, z1));
  for (int i = 0; i < n; ++i) {
    uint32_t a = i, b = (i + 1) % n, c = n + (i + 1) % n, d = n + i;
    m.F.insert(m.F.end(), {a, b, c, a, c, d});
    m.F.insert(m.F.end(), {cb, b, a});
    m.F.insert(m.F.end(), {ct, d, c});
  }
  return m.transformed(t);
}

Mesh sphere(float r, int seg, int rings, const mat4& t) {
  Mesh m;
  m.V.push_back(vec3(0, 0, -r));
  for (int j = 1; j < rings; ++j) {
    float ph = -PI / 2 + PI * j / rings;
    for (int i = 0; i < seg; ++i) {
      float th = 2 * PI * i / seg;
      m.V.push_back(vec3(r * std::cos(ph) * std::cos(th), r * std::cos(ph) * std::sin(th), r * std::sin(ph)));
    }
  }
  uint32_t top = (uint32_t)m.V.size();
  m.V.push_back(vec3(0, 0, r));
  auto id = [&](int j, int i) { return uint32_t(1 + (j - 1) * seg + (i % seg)); };
  for (int i = 0; i < seg; ++i) m.F.insert(m.F.end(), {0u, id(1, i + 1), id(1, i)});
  for (int j = 1; j < rings - 1; ++j)
    for (int i = 0; i < seg; ++i) {
      uint32_t a = id(j, i), b = id(j, i + 1), c = id(j + 1, i + 1), d = id(j + 1, i);
      m.F.insert(m.F.end(), {a, b, c, a, c, d});
    }
  for (int i = 0; i < seg; ++i) m.F.insert(m.F.end(), {top, id(rings - 1, i), id(rings - 1, i + 1)});
  return m.transformed(t);
}

Mesh capsule(float r, float h, const mat4& t, int seg, int rings) {
  // anéis: semiesfera inferior, cilindro, semiesfera superior
  Mesh m;
  std::vector<std::pair<float, float>> prof;  // (raio, z)
  for (int j = 1; j <= rings; ++j) {
    float ph = -PI / 2 + PI / 2 * j / rings;
    prof.push_back({r * std::cos(ph), -h / 2 + r * std::sin(ph)});
  }
  int cylSeg = std::max(1, int(h / (r * PI / 2 / rings)));
  for (int j = 1; j <= cylSeg; ++j) prof.push_back({r, -h / 2 + h * j / cylSeg});
  for (int j = 1; j < rings; ++j) {
    float ph = PI / 2 * j / rings;
    prof.push_back({r * std::cos(ph), h / 2 + r * std::sin(ph)});
  }
  m.V.push_back(vec3(0, 0, -h / 2 - r));
  for (auto& [rr, z] : prof)
    for (int i = 0; i < seg; ++i) {
      float th = 2 * PI * i / seg;
      m.V.push_back(vec3(rr * std::cos(th), rr * std::sin(th), z));
    }
  uint32_t top = (uint32_t)m.V.size();
  m.V.push_back(vec3(0, 0, h / 2 + r));
  int R = (int)prof.size();
  auto id = [&](int j, int i) { return uint32_t(1 + j * seg + (i % seg)); };
  for (int i = 0; i < seg; ++i) m.F.insert(m.F.end(), {0u, id(0, i + 1), id(0, i)});
  for (int j = 0; j < R - 1; ++j)
    for (int i = 0; i < seg; ++i) {
      uint32_t a = id(j, i), b = id(j, i + 1), c = id(j + 1, i + 1), d = id(j + 1, i);
      m.F.insert(m.F.end(), {a, b, c, a, c, d});
    }
  for (int i = 0; i < seg; ++i) m.F.insert(m.F.end(), {top, id(R - 1, i), id(R - 1, i + 1)});
  return m.transformed(t);
}

float clampBend(float d) { return std::clamp(d, -175.0f, 175.0f); }

// mapeamento de um eixo: retorna (coordenada, altura)
static vec2 axisMap(float u, float w, float bend) {
  bend = clampBend(bend);
  if (std::fabs(bend) < 0.01f || w <= 0) return vec2(u, 0);
  float R = w / (bend * PI / 180.0f);
  float hw = w * 0.5f;
  float uc = std::clamp(u, -hw, hw);
  vec2 p(R * std::sin(uc / R), R * (1 - std::cos(uc / R)));
  float rest = u - uc;
  if (rest != 0) {
    float th = uc / R;  // ângulo da tangente
    p += vec2(std::cos(th), std::sin(th)) * rest;
  }
  return p;
}

vec3 bentPoint(float u, float v, float w, float h, float bx, float by) {
  vec2 a = axisMap(u, w, bx), b = axisMap(v, h, by);
  return vec3(a.x, b.x, a.y + b.y);
}

static std::vector<float> samples(float w, float bend, int res, float ext) {
  std::vector<float> s;
  bool bent = std::fabs(bend) >= 0.01f;
  if (ext > 0) s.push_back(-w / 2 - ext);
  int n = bent ? res : 1;
  for (int i = 0; i <= n; ++i) s.push_back(-w / 2 + w * i / n);
  if (ext > 0) s.push_back(w / 2 + ext);
  return s;
}

Mesh bentSurface(float w, float h, float bx, float by, int res) {
  auto us = samples(w, bx, res, 0), vs = samples(h, by, res, 0);
  Mesh m;
  int nu = (int)us.size(), nv = (int)vs.size();
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) m.V.push_back(bentPoint(us[i], vs[j], w, h, bx, by));
  for (int j = 0; j + 1 < nv; ++j)
    for (int i = 0; i + 1 < nu; ++i) {
      uint32_t a = j * nu + i, b = a + 1, c = a + nu + 1, d = a + nu;
      m.F.insert(m.F.end(), {a, b, c, a, c, d});
    }
  return m;
}

Mesh bentSlab(float w, float h, float bx, float by, float ext, const mat4& t, int res) {
  auto us = samples(w, bx, res, ext), vs = samples(h, by, res, ext);
  int nu = (int)us.size(), nv = (int)vs.size();
  Mesh m;
  float zmax = -1e30f;
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) {
      vec3 q = bentPoint(us[i], vs[j], w, h, bx, by);
      m.V.push_back(q);
      zmax = std::max(zmax, q.z);
    }
  float ztop = zmax + ext;
  uint32_t nb = (uint32_t)m.V.size();
  for (uint32_t i = 0; i < nb; ++i) m.V.push_back(vec3(m.V[i].x, m.V[i].y, ztop));
  auto g = [&](int i, int j) { return uint32_t(j * nu + i); };
  for (int j = 0; j + 1 < nv; ++j)
    for (int i = 0; i + 1 < nu; ++i) {
      uint32_t a = g(i, j), b = g(i + 1, j), c = g(i + 1, j + 1), d = g(i, j + 1);
      m.F.insert(m.F.end(), {a, c, b, a, d, c});                       // fundo (normal -Z)
      m.F.insert(m.F.end(), {nb + a, nb + b, nb + c, nb + a, nb + c, nb + d});  // tampa
    }
  std::vector<uint32_t> ring;
  for (int i = 0; i < nu - 1; ++i) ring.push_back(g(i, 0));
  for (int j = 0; j < nv - 1; ++j) ring.push_back(g(nu - 1, j));
  for (int i = nu - 1; i > 0; --i) ring.push_back(g(i, nv - 1));
  for (int j = nv - 1; j > 0; --j) ring.push_back(g(0, j));
  for (size_t k = 0; k < ring.size(); ++k) {
    uint32_t a = ring[k], b = ring[(k + 1) % ring.size()];
    m.F.insert(m.F.end(), {a, b, nb + b, a, nb + b, nb + a});
  }
  return m.transformed(t);
}
}  // namespace r3d::prims
