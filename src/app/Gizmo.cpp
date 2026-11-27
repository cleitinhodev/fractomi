#include "Gizmo.h"
#include <QPainterPath>
#include <cmath>
#include "Viewport.h"

using namespace r3d;
static const QColor kAx[3] = {QColor("#ff5d6c"), QColor("#7ed56f"), QColor("#5b9bff")};

float Gizmo::worldSize(const Viewport* vp) const { return sizePx * vp->pixelSize(origin); }

static float distToSeg(const QPointF& p, const QPointF& a, const QPointF& b) {
  QPointF ab = b - a, ap = p - a;
  double l2 = QPointF::dotProduct(ab, ab);
  double t = l2 > 0 ? std::clamp(QPointF::dotProduct(ap, ab) / l2, 0.0, 1.0) : 0;
  QPointF q = a + ab * t - p;
  return float(std::sqrt(QPointF::dotProduct(q, q)));
}

static std::vector<QPointF> ring(const Viewport* vp, const vec3& o, const vec3& n, float r, std::vector<float>* facing = nullptr) {
  vec3 u = glm::normalize(std::abs(n.z) < 0.9f ? glm::cross(n, vec3(0, 0, 1)) : glm::cross(n, vec3(1, 0, 0)));
  vec3 v = glm::cross(n, u);
  std::vector<QPointF> pts;
  vec3 eye = vp->cam.eye;
  for (int i = 0; i <= 72; ++i) {
    float a = i / 72.0f * 6.2831853f;
    vec3 w = o + (u * std::cos(a) + v * std::sin(a)) * r;
    QPointF s;
    vp->project(w, s);
    pts.push_back(s);
    if (facing) facing->push_back(glm::dot(glm::normalize(w - o), glm::normalize(eye - o)));
  }
  return pts;
}

int Gizmo::hit(const Viewport* vp, const QPointF& p) const {
  float W = worldSize(vp);
  QPointF o;
  if (!vp->project(origin, o)) return -1;
  bool mv = mode == Move || mode == Combo, sc = mode == Scale, rt = mode == Rotate || mode == Combo;
  if ((mv || sc) && std::hypot(p.x() - o.x(), p.y() - o.y()) < 9) return 9;
  int best = -1;
  float bd = 9;
  if (mv || sc) {
    for (int k = 0; k < 3; ++k) {
      if (!enabledAxis[k]) continue;
      QPointF e;
      vp->project(origin + axes[k] * W, e);
      float d = distToSeg(p, o + (e - o) * 0.18, e);
      if (d < bd) { bd = d; best = k; }
    }
    if (mv && showPlanes)
      for (int k = 0; k < 3; ++k) {
        int a = (k + 1) % 3, b = (k + 2) % 3;
        if (!enabledAxis[a] || !enabledAxis[b]) continue;
        QPointF c;
        vp->project(origin + (axes[a] + axes[b]) * (W * 0.3f), c);
        if (std::hypot(p.x() - c.x(), p.y() - c.y()) < 10) return 3 + k;
      }
  }
  if (rt) {
    for (int k = 0; k < 3; ++k) {
      if (!showRings[k]) continue;
      auto pts = ring(vp, origin, axes[k], W * (mode == Combo ? 1.25f : 0.9f));
      for (size_t i = 0; i + 1 < pts.size(); ++i) {
        float d = distToSeg(p, pts[i], pts[i + 1]);
        if (d < bd) { bd = d; best = 6 + k; }
      }
    }
  }
  return best;
}

void Gizmo::paint(QPainter& p, const Viewport* vp) const {
  float W = worldSize(vp);
  QPointF o;
  if (!vp->project(origin, o)) return;
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  bool mv = mode == Move || mode == Combo, sc = mode == Scale, rt = mode == Rotate || mode == Combo;
  auto hl = [&](int h, QColor c) { return (hover == h || active == h) ? c.lighter(140) : c; };
  if (rt) {
    for (int k = 0; k < 3; ++k) {
      if (!showRings[k]) continue;
      std::vector<float> facing;
      auto pts = ring(vp, origin, axes[k], W * (mode == Combo ? 1.25f : 0.9f), &facing);
      QColor c = hl(6 + k, kAx[k]);
      for (size_t i = 0; i + 1 < pts.size(); ++i) {
        bool front = facing[i] > -0.15f;
        QColor cc = c;
        cc.setAlpha(front ? 235 : 70);
        p.setPen(QPen(cc, (hover == 6 + k || active == 6 + k) ? 3.5 : 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(pts[i], pts[i + 1]);
      }
    }
  }
  if (mv || sc) {
    // ordena eixos de trás para frente
    int order[3] = {0, 1, 2};
    std::sort(order, order + 3, [&](int a, int b) {
      return glm::dot(axes[a], vp->cam.forward()) > glm::dot(axes[b], vp->cam.forward());
    });
    if (mv && showPlanes)
      for (int k = 0; k < 3; ++k) {
        int a = (k + 1) % 3, b = (k + 2) % 3;
        if (!enabledAxis[a] || !enabledAxis[b]) continue;
        QPointF q[4];
        vp->project(origin + (axes[a] * 0.22f + axes[b] * 0.22f) * W, q[0]);
        vp->project(origin + (axes[a] * 0.38f + axes[b] * 0.22f) * W, q[1]);
        vp->project(origin + (axes[a] * 0.38f + axes[b] * 0.38f) * W, q[2]);
        vp->project(origin + (axes[a] * 0.22f + axes[b] * 0.38f) * W, q[3]);
        QColor c = hl(3 + k, kAx[k]);
        c.setAlpha(hover == 3 + k || active == 3 + k ? 200 : 110);
        p.setBrush(c);
        p.setPen(QPen(kAx[k], 1));
        p.drawPolygon(q, 4);
      }
    for (int k : order) {
      if (!enabledAxis[k]) continue;
      QPointF e, s;
      vp->project(origin + axes[k] * W, e);
      vp->project(origin + axes[k] * (W * 0.18f), s);
      QColor c = hl(k, kAx[k]);
      bool on = hover == k || active == k;
      p.setPen(QPen(c, on ? 4 : 3, Qt::SolidLine, Qt::RoundCap));
      p.drawLine(s, e);
      QPointF d = e - s;
      double l = std::hypot(d.x(), d.y());
      if (l < 1) continue;
      d /= l;
      QPointF n(-d.y(), d.x());
      p.setPen(Qt::NoPen);
      p.setBrush(c);
      if (mv) {
        QPointF tip = e + d * 14;
        QPointF tri[3] = {tip, e + n * 6.5, e - n * 6.5};
        p.drawPolygon(tri, 3);
      } else {
        p.drawRect(QRectF(e.x() - 6, e.y() - 6, 12, 12));
      }
    }
    p.setPen(QPen(QColor(255, 255, 255, 220), 1.5));
    p.setBrush(hover == 9 || active == 9 ? QColor(255, 255, 255, 200) : QColor(30, 34, 42, 200));
    p.drawEllipse(o, 6.5, 6.5);
  }
  p.restore();
}

bool Gizmo::linePoint(const Viewport* vp, const QPointF& p, const vec3& axis, float& t) const {
  vec3 ro, rd;
  vp->ray(p, ro, rd);
  // ponto da reta (origin + axis*t) mais próximo do raio
  vec3 w0 = origin - ro;
  float a = glm::dot(axis, axis), b = glm::dot(axis, rd), c = glm::dot(rd, rd), d = glm::dot(axis, w0), e = glm::dot(rd, w0);
  float den = a * c - b * b;
  if (std::abs(den) < 1e-8f) return false;
  t = (b * e - c * d) / den;
  return true;
}
bool Gizmo::planePoint(const Viewport* vp, const QPointF& p, const vec3& n, vec3& out) const {
  vec3 ro, rd;
  vp->ray(p, ro, rd);
  float den = glm::dot(n, rd);
  if (std::abs(den) < 1e-6f) return false;
  float t = glm::dot(origin - ro, n) / den;
  out = ro + rd * t;
  return true;
}

void Gizmo::begin(int h, const QPointF& p, const Viewport* vp) {
  active = h;
  startScreen_ = p;
  QPointF o;
  vp->project(origin, o);
  startDist_ = std::max(4.0, std::hypot(p.x() - o.x(), p.y() - o.y()));
  if (h >= 0 && h < 3) linePoint(vp, p, axes[h], startT_);
  else if (h >= 3 && h < 6) planePoint(vp, p, axes[h - 3], startPoint_);
  else if (h >= 6 && h < 9) {
    vec3 q;
    if (planePoint(vp, p, axes[h - 6], q)) startVec_ = q - origin;
  } else if (h == 9) {
    planePoint(vp, p, -vp->cam.forward(), startPoint_);
  }
}

Gizmo::Delta Gizmo::drag(const QPointF& p, const Viewport* vp, bool snap, float step, float angleStep) const {
  Delta d;
  int h = active;
  auto sn = [&](float v) { return snap && step > 0 ? std::round(v / step) * step : v; };
  bool sc = mode == Scale;
  if (h >= 0 && h < 3) {
    float t;
    if (!linePoint(vp, p, axes[h], t)) return d;
    if (sc) {
      float s = std::abs(startT_) > 1e-6f ? t / startT_ : 1;
      if (snap) s = std::round(s * 10) / 10;
      d.scale = vec3(1);
      d.scale[h] = std::max(s, 0.01f);
    } else d.move = axes[h] * sn(t - startT_);
  } else if (h >= 3 && h < 6) {
    vec3 q;
    if (!planePoint(vp, p, axes[h - 3], q)) return d;
    vec3 m = q - startPoint_;
    int a = (h - 3 + 1) % 3, b = (h - 3 + 2) % 3;
    d.move = axes[a] * sn(glm::dot(m, axes[a])) + axes[b] * sn(glm::dot(m, axes[b]));
  } else if (h >= 6 && h < 9) {
    vec3 n = axes[h - 6], q;
    if (!planePoint(vp, p, n, q)) return d;
    vec3 a = glm::normalize(startVec_), b = glm::normalize(q - origin);
    float ang = std::atan2(glm::dot(glm::cross(a, b), n), glm::dot(a, b));
    float deg = glm::degrees(ang);
    if (snap && angleStep > 0) deg = std::round(deg / angleStep) * angleStep;
    d.rotAxis = n;
    d.angle = deg;
  } else if (h == 9) {
    if (sc) {
      QPointF o;
      vp->project(origin, o);
      float dd = float(std::hypot(p.x() - o.x(), p.y() - o.y()));
      float s = dd / startDist_;
      if (snap) s = std::round(s * 10) / 10;
      d.scale = vec3(std::max(s, 0.01f));
    } else {
      vec3 q;
      if (planePoint(vp, p, -vp->cam.forward(), q)) {
        vec3 m = q - startPoint_;
        d.move = snap ? glm::round(m / step) * step : m;
      }
    }
  }
  return d;
}
