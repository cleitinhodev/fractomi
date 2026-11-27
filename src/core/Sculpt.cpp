#include "core/Sculpt.h"
#include <algorithm>
#include <cmath>
#include "core/MeshOps.h"

namespace r3d {
void SculptSession::begin(Mesh m, float radiusHint) {
  m_ = std::move(m);
  cell_ = std::max(radiusHint, m_.bbox().diag() / 200.0f);
  rebuild();
}

void SculptSession::rebuild() {
  size_t nv = m_.V.size();
  std::vector<std::vector<uint32_t>> tmp(nv);
  for (size_t t = 0; t < m_.triCount(); ++t)
    for (int k = 0; k < 3; ++k) {
      uint32_t a = m_.F[3 * t + k], b = m_.F[3 * t + (k + 1) % 3];
      tmp[a].push_back(b);
      tmp[b].push_back(a);
    }
  adjStart_.assign(nv + 1, 0);
  adj_.clear();
  for (size_t v = 0; v < nv; ++v) {
    auto& l = tmp[v];
    std::sort(l.begin(), l.end());
    l.erase(std::unique(l.begin(), l.end()), l.end());
    adj_.insert(adj_.end(), l.begin(), l.end());
    adjStart_[v + 1] = (uint32_t)adj_.size();
  }
  grid_.build(m_.V, cell_);
  movedSinceGrid_ = 0;
}

void SculptSession::collect(const vec3& c, float r, std::vector<std::pair<uint32_t, float>>& out) const {
  out.clear();
  // a grade pode estar um pouco desatualizada: procura com folga e confere a distância real
  grid_.query(m_.V, c, r, [&](uint32_t i, float d) {
    if (d < r) {
      float x = d / r;
      float w = 1 - x * x;
      out.push_back({i, w * w});
    }
  });
}

void SculptSession::strokeBegin(const vec3& c, float radius, bool sym) {
  float ml = radius / 3.0f;
  float reach = radius * 1.5f;
  auto want = [&](const vec3& a, const vec3& b) {
    vec3 mpt = (a + b) * 0.5f;
    bool in = glm::distance(mpt, c) < reach;
    if (!in && sym) in = glm::distance(mpt, vec3(-c.x, c.y, c.z)) < reach;
    return in;
  };
  vec3 ctr = sym ? vec3(0, c.y, c.z) : c;
  float rr = sym ? std::abs(c.x) + reach + maxEdge(m_) : reach + maxEdge(m_);
  size_t before = m_.triCount();
  Mesh r = refineRegion(m_, ml, want, ctr, rr, 4000000);
  if (r.triCount() != before) {
    m_ = std::move(r);
    topoChanged_ = true;
    rebuild();
  } else if (movedSinceGrid_ > m_.V.size() / 4) {
    rebuild();
  }
  grabSet_.clear(); grabSetSym_.clear(); grabOrig_.clear(); grabOrigSym_.clear();
  collect(c, radius, grabSet_);
  for (auto& [i, w] : grabSet_) grabOrig_.push_back(m_.V[i]);
  if (sym && std::abs(c.x) > radius * 0.2f) {
    collect(vec3(-c.x, c.y, c.z), radius, grabSetSym_);
    for (auto& [i, w] : grabSetSym_) grabOrigSym_.push_back(m_.V[i]);
  }
}

AABB SculptSession::grab(const vec3& d, bool symX) {
  AABB box;
  for (size_t k = 0; k < grabSet_.size(); ++k) {
    auto [i, w] = grabSet_[k];
    m_.V[i] = grabOrig_[k] + d * w;
    box.add(m_.V[i]);
  }
  if (symX) {
    vec3 ds(-d.x, d.y, d.z);
    for (size_t k = 0; k < grabSetSym_.size(); ++k) {
      auto [i, w] = grabSetSym_[k];
      m_.V[i] = grabOrigSym_[k] + ds * w;
      box.add(m_.V[i]);
    }
  }
  movedSinceGrid_ += grabSet_.size();
  return box;
}

AABB SculptSession::dab(SculptBrush b, const vec3& c0, const vec3& n0, float radius, float strength, bool invert, bool symX) {
  AABB box;
  std::vector<std::pair<uint32_t, float>> S;
  auto one = [&](const vec3& c, const vec3& n) {
    collect(c, radius, S);
    if (S.empty()) return;
    float sgn = invert ? -1.0f : 1.0f;
    float amt = strength * radius * 0.08f;
    // normal e centro médios da área
    vec3 an(0), ac(0);
    float ws = 0;
    for (auto& [i, w] : S) ac += m_.V[i] * w, ws += w;
    ac /= std::max(ws, 1e-6f);
    an = n;
    std::vector<vec3> newp(S.size());
    for (size_t k = 0; k < S.size(); ++k) {
      auto [i, w] = S[k];
      vec3 p = m_.V[i];
      vec3 lap(0);
      uint32_t s = adjStart_[i], e = adjStart_[i + 1];
      for (uint32_t j = s; j < e; ++j) lap += m_.V[adj_[j]];
      if (e > s) lap = lap / float(e - s) - p;
      switch (b) {
        case SculptBrush::Draw: p += an * (amt * w * sgn); break;
        case SculptBrush::Inflate: {
          // normal do vértice aproximada pelo laplaciano (aponta para dentro em superfícies convexas)
          vec3 vn = glm::length(lap) > 1e-9f ? -glm::normalize(lap) : an;
          if (glm::dot(vn, an) < 0) vn = -vn;
          p += vn * (amt * w * sgn);
          break;
        }
        case SculptBrush::Smooth: p += lap * std::min(1.0f, strength * w * (invert ? 0.3f : 1.0f)); break;
        case SculptBrush::Flatten: {
          float d = glm::dot(p - ac, an);
          p -= an * (d * std::min(1.0f, strength * w * 0.5f)) * (invert ? -0.3f : 1.0f);
          break;
        }
        case SculptBrush::Pinch: p += (ac - p) * (std::min(0.5f, strength * w * 0.2f) * sgn); break;
        case SculptBrush::Grab: break;
      }
      newp[k] = p;
    }
    for (size_t k = 0; k < S.size(); ++k) { m_.V[S[k].first] = newp[k]; box.add(newp[k]); }
    movedSinceGrid_ += S.size();
  };
  one(c0, n0);
  if (symX && std::abs(c0.x) > radius * 0.2f) one(vec3(-c0.x, c0.y, c0.z), vec3(-n0.x, n0.y, n0.z));
  return box;
}
}  // namespace r3d
