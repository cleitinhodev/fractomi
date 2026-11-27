#pragma once
#include <QPainter>
#include "core/Mesh.h"

class Viewport;

/// Gizmo de transformação desenhado em 2D (nítido) com alças em 3D.
/// Alças: 0..2 setas X/Y/Z, 3..5 planos (YZ, XZ, XY), 6..8 anéis de rotação, 9 centro (livre/escala uniforme)
class Gizmo {
 public:
  enum Mode { Move, Rotate, Scale, Combo };
  Mode mode = Move;
  r3d::vec3 origin{0};
  r3d::mat3 axes{1};      // colunas = eixos (mundo ou local)
  float sizePx = 95;
  bool showPlanes = true;
  bool enabledAxis[3] = {true, true, true};
  bool showRings[3] = {true, true, true};
  int hover = -1, active = -1;

  int hit(const Viewport* vp, const QPointF& p) const;
  void paint(QPainter& p, const Viewport* vp) const;
  void begin(int handle, const QPointF& p, const Viewport* vp);
  /// Resultado relativo ao início do arraste
  struct Delta { r3d::vec3 move{0}; r3d::vec3 rotAxis{0, 0, 1}; float angle = 0; r3d::vec3 scale{1}; };
  Delta drag(const QPointF& p, const Viewport* vp, bool snap, float step, float angleStep) const;
  void end() { active = -1; }
  float worldSize(const Viewport* vp) const;

 private:
  r3d::vec3 startPoint_{0};
  float startT_ = 0, startDist_ = 1;
  QPointF startScreen_;
  r3d::vec3 startVec_{1, 0, 0};
  bool linePoint(const Viewport* vp, const QPointF& p, const r3d::vec3& axis, float& t) const;
  bool planePoint(const Viewport* vp, const QPointF& p, const r3d::vec3& n, r3d::vec3& out) const;
};
