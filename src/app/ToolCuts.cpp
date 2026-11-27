#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/Prims.h"
#include <glm/gtx/euler_angles.hpp>

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

static void drawHandle(QPainter& p, const QPointF& s, const QColor& c, bool hot, bool diamond = false) {
  p.setPen(QPen(QColor(15, 17, 22), 1.5));
  p.setBrush(hot ? c.lighter(130) : c);
  if (diamond) {
    QPointF q[4] = {s + QPointF(0, -7), s + QPointF(7, 0), s + QPointF(0, 7), s + QPointF(-7, 0)};
    p.drawPolygon(q, 4);
  } else p.drawRoundedRect(QRectF(s.x() - 5.5, s.y() - 5.5, 11, 11), 2.5, 2.5);
}

// =====================================================================================  PLANO
QString PlaneTool::onboarding() const {
  return "<b>Clique</b> na peça para levar o plano até o ponto (<b>Ctrl+clique</b> alinha à superfície).<br>"
         "Arraste as <b>setas</b> e <b>anéis</b> para posicionar, os <b>cantos</b> para redimensionar e os "
         "<b>losangos</b> laranja para curvar em arco.<br>Valores exatos no painel à direita. <b>Enter</b> corta.";
}
QList<MouseHint> PlaneTool::hints() const {
  return {{"LMB", "Posicionar / arrastar alças"}, {"Ctrl+LMB", "Alinhar à superfície"}, {"Enter", "Cortar"}};
}

mat4 PlaneTool::xform() const {
  return glm::translate(mat4(1), origin_) * glm::eulerAngleXYZ(glm::radians(euler_.x), glm::radians(euler_.y), glm::radians(euler_.z));
}

void PlaneTool::place(int i) {
  const Part* p = doc()->part(i);
  if (!p) return;
  AABB b = p->mesh->bbox();
  origin_ = b.center();
  euler_ = vec3(0);
  w_ = std::ceil(b.size().x * 1.15f + 4);
  h_ = std::ceil(b.size().y * 1.15f + 4);
  bx_ = by_ = 0;
  targetId_ = p->id;
  placed_ = true;
  changed();
}

void PlaneTool::activate() {
  int t = doc()->indexOf(targetId_);
  if (t < 0 || !placed_) {
    int a = doc()->active();
    if (a < 0 && doc()->count() > 0) { a = 0; doc()->select(0); }
    if (a >= 0) place(a);
  }
  syncPanel();
}

void PlaneTool::docChanged() {
  if (doc()->indexOf(targetId_) < 0) {
    int a = doc()->active();
    if (a >= 0) targetId_ = doc()->part(a)->id;
    else if (doc()->count() == 0) placed_ = false;
  }
  syncPanel();
}

void PlaneTool::changed() {
  ghostDirty_ = true;
  syncPanel();
  refresh();
}

std::vector<vec3> PlaneTool::outline() const {
  std::vector<vec3> o;
  mat4 X = xform();
  const int N = 40;
  auto add = [&](float u, float v) { o.push_back(vec3(X * glm::vec4(prims::bentPoint(u, v, w_, h_, bx_, by_), 1))); };
  for (int i = 0; i < N; ++i) add(-w_ / 2 + w_ * i / N, -h_ / 2);
  for (int i = 0; i < N; ++i) add(w_ / 2, -h_ / 2 + h_ * i / N);
  for (int i = 0; i < N; ++i) add(w_ / 2 - w_ * i / N, h_ / 2);
  for (int i = 0; i < N; ++i) add(-w_ / 2, h_ / 2 - h_ * i / N);
  return o;
}

int PlaneTool::handleAt(const QPointF& p) const {
  if (!placed_) return -1;
  mat4 X = xform();
  auto sp = [&](float u, float v) {
    QPointF s;
    vp()->project(vec3(X * glm::vec4(prims::bentPoint(u, v, w_, h_, bx_, by_), 1)), s);
    return s;
  };
  QPointF c[4] = {sp(-w_ / 2, -h_ / 2), sp(w_ / 2, -h_ / 2), sp(w_ / 2, h_ / 2), sp(-w_ / 2, h_ / 2)};
  for (int i = 0; i < 4; ++i) if (std::hypot(p.x() - c[i].x(), p.y() - c[i].y()) < 9) return 100 + i;
  QPointF b0 = sp(w_ / 2, 0), b1 = sp(0, h_ / 2);
  if (std::hypot(p.x() - b0.x(), p.y() - b0.y()) < 10) return 200;
  if (std::hypot(p.x() - b1.x(), p.y() - b1.y()) < 10) return 201;
  return giz_.hit(vp(), p);
}

bool PlaneTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  if (!placed_) {
    PickHit h = vp()->pickAt(e->position());
    if (h.ok()) { doc()->select(h.part); place(h.part); }
    return true;
  }
  int h = handleAt(e->position());
  if (h >= 0) {
    handle_ = h;
    dragStart_ = e->position();
    startOrigin_ = origin_; startEuler_ = euler_;
    startW_ = w_; startH_ = h_; startBx_ = bx_; startBy_ = by_;
    if (h < 100) giz_.begin(h, e->position(), vp());
    return true;
  }
  PickHit ph = vp()->pickAt(e->position());
  if (ph.ok()) {
    const Part* p = doc()->part(ph.part);
    if (p->id != targetId_) { targetId_ = p->id; doc()->select(ph.part); }
    origin_ = ph.hit.p;
    if (e->modifiers() & Qt::ControlModifier) {
      vec3 n = p->mesh->faceNormal(ph.hit.tri);
      mat4 F = frameZ(origin_, n);
      float ex, ey, ez;
      glm::extractEulerAngleXYZ(F, ex, ey, ez);
      euler_ = glm::degrees(vec3(ex, ey, ez));
    }
    changed();
    return true;
  }
  return false;
}

bool PlaneTool::move(QMouseEvent* e) {
  if (handle_ < 0) {
    int h = handleAt(e->position());
    bool ch = h != giz_.hover;
    giz_.hover = h;
    return ch;
  }
  auto& sn = snapSettings();
  bool snap = sn.on != bool(e->modifiers() & Qt::ControlModifier);
  mat4 X0 = glm::translate(mat4(1), startOrigin_) *
            glm::eulerAngleXYZ(glm::radians(startEuler_.x), glm::radians(startEuler_.y), glm::radians(startEuler_.z));
  if (handle_ < 100) {
    Gizmo::Delta d = giz_.drag(e->position(), vp(), snap, sn.step, sn.angle);
    origin_ = startOrigin_ + d.move;
    if (d.angle != 0) {
      mat4 R = glm::rotate(mat4(1), glm::radians(d.angle), d.rotAxis) * mat4(mat3(X0));
      float ex, ey, ez;
      glm::extractEulerAngleXYZ(R, ex, ey, ez);
      euler_ = glm::degrees(vec3(ex, ey, ez));
    }
  } else if (handle_ < 200) {
    vec3 ro, rd;
    vp()->ray(e->position(), ro, rd);
    vec3 n = vec3(X0[2]);
    float den = glm::dot(n, rd);
    if (std::abs(den) > 1e-6f) {
      vec3 q = ro + rd * (glm::dot(origin_ - ro, n) / den);
      vec3 l = vec3(glm::inverse(X0) * glm::vec4(q, 1));
      w_ = std::max(1.0f, 2 * std::abs(l.x));
      h_ = std::max(1.0f, 2 * std::abs(l.y));
      if (snap) { w_ = std::max(sn.step, std::round(w_ / sn.step) * sn.step); h_ = std::max(sn.step, std::round(h_ / sn.step) * sn.step); }
    }
  } else {
    vec3 n = vec3(X0[2]);
    QPointF a, b;
    vp()->project(origin_, a);
    vp()->project(origin_ + n * (60 * vp()->pixelSize(origin_)), b);
    QPointF dir = b - a;
    double l = std::hypot(dir.x(), dir.y());
    if (l > 1) {
      double px = QPointF::dotProduct(e->position() - dragStart_, dir / l);
      float nb = float((handle_ == 200 ? startBx_ : startBy_) + px * 0.7);
      if (snap) nb = std::round(nb / 5) * 5;
      nb = prims::clampBend(nb);
      (handle_ == 200 ? bx_ : by_) = nb;
    }
  }
  changed();
  return true;
}

bool PlaneTool::release(QMouseEvent*) {
  if (handle_ < 0) return false;
  handle_ = -1;
  giz_.end();
  return true;
}

bool PlaneTool::key(QKeyEvent* e) {
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { apply(); return true; }
  return false;
}

void PlaneTool::drawGL(Renderer& R) {
  if (!placed_) return;
  if (ghostDirty_) {
    R.upload(ghost_, prims::bentSurface(w_, h_, bx_, by_, 48).transformed(xform()));
    ghostDirty_ = false;
  }
  QColor c = theme::accent;
  if (xray_ && xray_->isChecked()) R.drawGhost(ghost_, c, 0.10f, false);
  R.drawGhost(ghost_, c, 0.42f, true);
  R.polyline(outline(), QColor(140, 175, 255), 2.0f, true);
  R.flushLines(false, 0.3f, true);
  R.flushLines(true, 1.0f);
}

void PlaneTool::paint(QPainter& p) {
  if (!placed_) return;
  mat4 X = xform();
  if (handle_ < 0) {
    giz_.origin = origin_;
    giz_.axes = mat3(X);
  }
  giz_.mode = Gizmo::Combo;
  giz_.showPlanes = true;
  giz_.sizePx = 80;
  giz_.paint(p, vp());
  auto sp = [&](float u, float v) {
    QPointF s;
    vp()->project(vec3(X * glm::vec4(prims::bentPoint(u, v, w_, h_, bx_, by_), 1)), s);
    return s;
  };
  QPointF c[4] = {sp(-w_ / 2, -h_ / 2), sp(w_ / 2, -h_ / 2), sp(w_ / 2, h_ / 2), sp(-w_ / 2, h_ / 2)};
  for (int i = 0; i < 4; ++i) drawHandle(p, c[i], QColor("#e6e8ee"), giz_.hover == 100 + i || handle_ == 100 + i);
  drawHandle(p, sp(w_ / 2, 0), QColor("#ffb04a"), giz_.hover == 200 || handle_ == 200, true);
  drawHandle(p, sp(0, h_ / 2), QColor("#ffb04a"), giz_.hover == 201 || handle_ == 201, true);
  if (handle_ >= 200) {
    QPointF s = sp(handle_ == 200 ? w_ / 2 : 0, handle_ == 200 ? 0 : h_ / 2);
    p.setPen(QColor("#ffd08a"));
    p.drawText(s + QPointF(12, -10), QString("Curvatura %1°").arg(handle_ == 200 ? bx_ : by_, 0, 'f', 0));
  } else if (handle_ >= 100) {
    p.setPen(QColor("#e6e8ee"));
    p.drawText(c[handle_ - 100] + QPointF(12, -10), QString("%1 × %2 mm").arg(w_, 0, 'f', 1).arg(h_, 0, 'f', 1));
  }
}

void PlaneTool::syncPanel() {
  if (!pos_) return;
  pos_->setValue(origin_.x, origin_.y, origin_.z);
  rot_->setValue(euler_.x, euler_.y, euler_.z);
  w_f->setValue(w_);
  h_f->setValue(h_);
  bx_f->setValue(bx_);
  by_f->setValue(by_);
  int t = doc()->indexOf(targetId_);
  int ns = (int)doc()->selection().size();
  target_->setText(t < 0 ? "Clique numa peça para posicionar o plano."
                         : ns > 1 ? QString("Vai cortar as %1 peças selecionadas.").arg(ns)
                                  : "Peça: <b>" + doc()->part(t)->name.toHtmlEscaped() + "</b>");
  apply_->setEnabled(t >= 0);
}

QWidget* PlaneTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Plano de corte", "plane");
  target_ = mutedLabel("");
  target_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(target_);
  pos_ = new Vec3Field("Posição (mm)", -100000, 100000, 2, "", 1);
  rot_ = new Vec3Field("Rotação (°)", -360, 360, 1, "°", 5);
  c0->body()->addWidget(pos_);
  c0->body()->addWidget(rot_);
  connect(pos_, &Vec3Field::changed, this, [this] { origin_ = vec3(pos_->x(), pos_->y(), pos_->z()); changed(); });
  connect(rot_, &Vec3Field::changed, this, [this] { euler_ = vec3(rot_->x(), rot_->y(), rot_->z()); changed(); });
  auto* g = new QGridLayout;
  g->setSpacing(6);
  auto orient = [&](int r, int c, const QString& t, vec3 e, const QString& tip) {
    auto* b = makeButton(t);
    b->setToolTip(tip);
    connect(b, &QPushButton::clicked, this, [this, e] { euler_ = e; changed(); });
    g->addWidget(b, r, c);
  };
  orient(0, 0, "Horizontal", vec3(0), "Normal para cima (Z)");
  orient(0, 1, "Frontal", vec3(90, 0, 0), "Normal para trás/frente (Y)");
  orient(1, 0, "Lateral", vec3(0, 90, 0), "Normal para os lados (X)");
  auto* bv = makeButton("Da vista");
  bv->setToolTip("Plano de frente para a câmera");
  connect(bv, &QPushButton::clicked, this, [this] {
    mat4 F = frameZ(origin_, -vp()->cam.forward());
    float ex, ey, ez;
    glm::extractEulerAngleXYZ(F, ex, ey, ez);
    euler_ = glm::degrees(vec3(ex, ey, ez));
    changed();
  });
  g->addWidget(bv, 1, 1);
  auto* flip = makeButton("Inverter lado", "rotate");
  connect(flip, &QPushButton::clicked, this, [this] {
    mat4 R = mat4(mat3(xform())) * glm::rotate(mat4(1), glm::radians(180.0f), vec3(1, 0, 0));
    float ex, ey, ez;
    glm::extractEulerAngleXYZ(R, ex, ey, ez);
    euler_ = glm::degrees(vec3(ex, ey, ez));
    bx_ = -bx_;
    changed();
  });
  g->addWidget(flip, 2, 0, 1, 2);
  c0->body()->addLayout(g);
  lay->addWidget(c0);

  auto* c1 = new Card("Tamanho e curvatura", "scale");
  w_f = new NumField("Largura", 1, 100000, w_, 1, "mm", 1);
  h_f = new NumField("Altura", 1, 100000, h_, 1, "mm", 1);
  connect(w_f, &NumField::changed, this, [this](double v) { w_ = float(v); changed(); });
  connect(h_f, &NumField::changed, this, [this](double v) { h_ = float(v); changed(); });
  bx_f = new SliderField("Curvar em X (arco)", -175, 175, 0, 0, "°");
  by_f = new SliderField("Curvar em Y (arco)", -175, 175, 0, 0, "°");
  connect(bx_f, &SliderField::changed, this, [this](double v) { bx_ = float(v); changed(); });
  connect(by_f, &SliderField::changed, this, [this](double v) { by_ = float(v); changed(); });
  c1->body()->addWidget(w_f);
  c1->body()->addWidget(h_f);
  c1->body()->addWidget(bx_f);
  c1->body()->addWidget(by_f);
  auto* z = makeButton("Deixar reto");
  connect(z, &QPushButton::clicked, this, [this] { bx_ = by_ = 0; changed(); });
  c1->body()->addWidget(z);
  c1->body()->addWidget(mutedLabel("Fora do retângulo o corte continua reto, na direção da borda."));
  lay->addWidget(c1);

  auto* c2 = new Card("Cortar", "scissors");
  gap_ = new NumField("Afastar peças", 0, 1000, 4, 1, "mm", 1);
  gap_->setToolTip("Distância para separar as duas metades depois do corte (só visual)");
  xray_ = new Toggle("Ver plano através da peça", true);
  connect(xray_, &Toggle::toggled, this, [this] { refresh(); });
  c2->body()->addWidget(gap_);
  c2->body()->addWidget(xray_);
  apply_ = makeButton("Cortar  (Enter)", "scissors", "primary");
  connect(apply_, &QPushButton::clicked, this, &PlaneTool::apply);
  c2->body()->addWidget(apply_);
  lay->addWidget(c2);
  lay->addStretch();
  syncPanel();
  return root;
}

void PlaneTool::apply() {
  std::vector<int> targets = doc()->selection();
  if (targets.size() <= 1) {
    int t = doc()->indexOf(targetId_);
    targets = t >= 0 ? std::vector<int>{t} : std::vector<int>{};
  }
  if (targets.empty()) { toast("Escolha uma peça para cortar", 2); return; }
  cuts::Plane pl;
  pl.xform = xform();
  pl.w = w_; pl.h = h_; pl.bendX = bx_; pl.bendY = by_;
  std::vector<MeshPtr> meshes;
  std::vector<int> ids;
  for (int i : targets) { meshes.push_back(doc()->part(i)->mesh); ids.push_back(doc()->part(i)->id); }
  float gap = gap_ ? float(gap_->value()) : 0;
  using Res = std::vector<boolean::SplitResult>;
  mw_->run<Res>("Corte por plano", [meshes, pl]() {
    Res r;
    for (auto& m : meshes) r.push_back(cuts::planeCut(*m, pl));
    return r;
  }, [this, ids, pl, gap](Res& r, double secs) {
    vec3 n = pl.normal();
    int done = 0;
    QString err;
    doc()->begin("Corte por plano");
    for (size_t k = 0; k < r.size(); ++k) {
      int i = doc()->indexOf(ids[k]);
      if (i < 0) continue;
      if (!r[k].ok) { err = QString::fromStdString(r[k].error); continue; }
      if (r[k].a.empty() || r[k].b.empty()) continue;
      QString nm = doc()->part(i)->name;
      std::vector<std::pair<Mesh, QString>> parts;
      parts.push_back({r[k].a.transformed(glm::translate(mat4(1), n * (gap * 0.5f))), nm + " A"});
      parts.push_back({r[k].b.transformed(glm::translate(mat4(1), -n * (gap * 0.5f))), nm + " B"});
      mw_->replaceWith(i, std::move(parts), {});
      done++;
    }
    if (done) {
      toast(QString("Corte concluído: %1 peça(s) dividida(s), tampas fechadas ✓ (%2 s)").arg(done).arg(secs, 0, 'f', 2), 1);
      if (doc()->active() >= 0) targetId_ = doc()->activePart()->id;
    } else if (!err.isEmpty()) toast("Não foi possível cortar: " + err, 3);
    else toast("O plano não atravessa a peça — mova o plano para dentro dela", 2);
    syncPanel();
  });
}

// =====================================================================================  CIRCULAR
QString CircleTool::onboarding() const {
  return "<b>Clique</b> na superfície para posicionar o furo (o cilindro entra na peça).<br>"
         "Arraste o <b>ponto branco</b> da borda para mudar o raio e o <b>losango</b> para a profundidade.<br>"
         "Escolha <b>Esfera</b> para cavidades redondas. <b>Enter</b> recorta.";
}
QList<MouseHint> CircleTool::hints() const { return {{"LMB", "Posicionar na superfície / arrastar alças"}, {"Enter", "Recortar"}}; }

mat4 CircleTool::xform() const { return frameZ(origin_, glm::normalize(dir_)); }
float CircleTool::effDepth() const {
  if (!through_) return depth_;
  int t = doc()->indexOf(targetId_);
  float d = t >= 0 ? doc()->part(t)->mesh->bbox().diag() : 200;
  return d * 1.2f + 4;
}

void CircleTool::activate() {
  if (doc()->indexOf(targetId_) < 0) placed_ = false;
  syncPanel();
}
void CircleTool::docChanged() {
  if (doc()->indexOf(targetId_) < 0) placed_ = false;
  syncPanel();
}
void CircleTool::changed() {
  ghostDirty_ = true;
  syncPanel();
  refresh();
}

bool CircleTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  if (placed_) {
    mat4 X = xform();
    QPointF rs, ds;
    vp()->project(origin_ + vec3(X[0]) * radius_, rs);
    vp()->project(origin_ + vec3(X[2]) * depth_, ds);
    if (std::hypot(e->position().x() - rs.x(), e->position().y() - rs.y()) < 9) { handle_ = 50; return true; }
    if (!through_ && !sphere_ && std::hypot(e->position().x() - ds.x(), e->position().y() - ds.y()) < 9) { handle_ = 51; return true; }
    int h = giz_.hit(vp(), e->position());
    if (h >= 0) { handle_ = h; giz_.begin(h, e->position(), vp()); return true; }
  }
  PickHit ph = vp()->pickAt(e->position());
  if (!ph.ok()) return false;
  const Part* p = doc()->part(ph.part);
  targetId_ = p->id;
  doc()->select(ph.part);
  vec3 n = p->mesh->faceNormal(ph.hit.tri);
  dir_ = -n;
  origin_ = sphere_ ? ph.hit.p : ph.hit.p + n * 1.0f;
  placed_ = true;
  changed();
  return true;
}

bool CircleTool::move(QMouseEvent* e) {
  if (handle_ < 0) {
    int h = placed_ ? giz_.hit(vp(), e->position()) : -1;
    bool ch = h != giz_.hover;
    giz_.hover = h;
    return ch;
  }
  auto& sn = snapSettings();
  bool snap = sn.on != bool(e->modifiers() & Qt::ControlModifier);
  vec3 ro, rd;
  vp()->ray(e->position(), ro, rd);
  if (handle_ == 50) {
    vec3 n = glm::normalize(dir_);
    float den = glm::dot(n, rd);
    if (std::abs(den) > 1e-6f) {
      vec3 q = ro + rd * (glm::dot(origin_ - ro, n) / den);
      radius_ = std::max(0.1f, glm::distance(q, origin_));
      if (snap) radius_ = std::max(sn.step * 0.5f, std::round(radius_ / (sn.step * 0.5f)) * sn.step * 0.5f);
    }
  } else if (handle_ == 51) {
    vec3 a = glm::normalize(dir_);
    vec3 w0 = origin_ - ro;
    float b = glm::dot(a, rd), d = glm::dot(a, w0), ee = glm::dot(rd, w0);
    float den = 1 - b * b;
    if (std::abs(den) > 1e-6f) {
      depth_ = std::max(0.2f, (b * ee - d) / den);
      if (snap) depth_ = std::max(sn.step, std::round(depth_ / sn.step) * sn.step);
    }
  } else {
    Gizmo::Delta d = giz_.drag(e->position(), vp(), snap, sn.step, sn.angle);
    // o gizmo guarda o estado inicial; aplicamos relativo à origem atual do gizmo
    origin_ = giz_.origin + d.move;
    if (d.angle != 0) dir_ = vec3(glm::rotate(mat4(1), glm::radians(d.angle), d.rotAxis) * glm::vec4(vec3(giz_.axes[2]), 0));
  }
  changed();
  return true;
}

bool CircleTool::release(QMouseEvent*) {
  if (handle_ < 0) return false;
  handle_ = -1;
  giz_.end();
  return true;
}

bool CircleTool::key(QKeyEvent* e) {
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { apply(); return true; }
  return false;
}

void CircleTool::drawGL(Renderer& R) {
  if (!placed_) return;
  if (ghostDirty_) {
    R.upload(ghost_, cuts::circularCutter(sphere_ ? cuts::Circle::Sphere : cuts::Circle::Cylinder, xform(), radius_, effDepth(), 64));
    ghostDirty_ = false;
  }
  R.drawGhost(ghost_, QColor("#ffb04a"), 0.12f, false);
  R.drawGhost(ghost_, QColor("#ffb04a"), 0.45f, true);
}

void CircleTool::paint(QPainter& p) {
  if (!placed_) return;
  mat4 X = xform();
  if (handle_ < 0 || handle_ >= 50) {
    giz_.origin = origin_;
    giz_.axes = mat3(X);
  }
  giz_.mode = Gizmo::Combo;
  giz_.showRings[2] = false;
  giz_.sizePx = 70;
  giz_.paint(p, vp());
  QPointF rs, ds;
  vp()->project(origin_ + vec3(X[0]) * radius_, rs);
  drawHandle(p, rs, QColor("#ffffff"), handle_ == 50);
  if (!through_ && !sphere_) {
    vp()->project(origin_ + vec3(X[2]) * depth_, ds);
    drawHandle(p, ds, QColor("#ffb04a"), handle_ == 51, true);
  }
  p.setPen(QColor("#ffd08a"));
  p.drawText(rs + QPointF(10, -8), QString("⌀ %1 mm").arg(radius_ * 2, 0, 'f', 1));
}

void CircleTool::syncPanel() {
  if (!pos_) return;
  pos_->setValue(origin_.x, origin_.y, origin_.z);
  r_f->setValue(radius_ * 2);
  d_f->setValue(depth_);
  d_f->setEnabled(!through_ && !sphere_);
  through_t->setEnabled(!sphere_);
  int t = doc()->indexOf(targetId_);
  target_->setText(!placed_ || t < 0 ? "Clique na superfície da peça para posicionar." : "Peça: <b>" + doc()->part(t)->name.toHtmlEscaped() + "</b>");
}

QWidget* CircleTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Cortador circular", "circle");
  target_ = mutedLabel("");
  target_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(target_);
  kind_ = new Segmented({"Cilindro", "Esfera"}, {"circle", "target"});
  connect(kind_, &Segmented::changed, this, [this](int i) { sphere_ = i == 1; changed(); });
  c0->body()->addWidget(kind_);
  r_f = new NumField("Diâmetro", 0.2, 100000, radius_ * 2, 2, "mm", 0.5);
  connect(r_f, &NumField::changed, this, [this](double v) { radius_ = float(v / 2); changed(); });
  d_f = new NumField("Profundidade", 0.2, 100000, depth_, 2, "mm", 1);
  connect(d_f, &NumField::changed, this, [this](double v) { depth_ = float(v); changed(); });
  through_t = new Toggle("Atravessar a peça toda", through_);
  connect(through_t, &Toggle::toggled, this, [this](bool v) { through_ = v; changed(); });
  c0->body()->addWidget(r_f);
  c0->body()->addWidget(through_t);
  c0->body()->addWidget(d_f);
  lay->addWidget(c0);
  auto* c1 = new Card("Posição e direção", "move");
  pos_ = new Vec3Field("Centro (mm)", -100000, 100000, 2, "", 1);
  connect(pos_, &Vec3Field::changed, this, [this] { origin_ = vec3(pos_->x(), pos_->y(), pos_->z()); changed(); });
  c1->body()->addWidget(pos_);
  auto* g = new QGridLayout;
  g->setSpacing(6);
  const char* nm[6] = {"−Z (de cima)", "+Z (de baixo)", "+Y (da frente)", "−Y (de trás)", "+X (da esquerda)", "−X (da direita)"};
  const vec3 dirs[6] = {{0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, -1, 0}, {1, 0, 0}, {-1, 0, 0}};
  for (int i = 0; i < 6; ++i) {
    auto* b = makeButton(QString::fromUtf8(nm[i]));
    vec3 dv = dirs[i];
    connect(b, &QPushButton::clicked, this, [this, dv] {
      int t = doc()->indexOf(targetId_);
      if (t >= 0 && through_) {
        AABB bb = doc()->part(t)->mesh->bbox();
        // recua o cilindro para fora da peça na nova direção
        float back = glm::dot(origin_ - bb.center(), dv);
        origin_ -= dv * (back + bb.diag() * 0.5f + 1);
      }
      dir_ = dv;
      changed();
    });
    g->addWidget(b, i / 2, i % 2);
  }
  c1->body()->addLayout(g);
  lay->addWidget(c1);
  auto* c2 = new Card("Recortar", "scissors");
  core_t = new Toggle("Manter o miolo como peça", keepCore_);
  connect(core_t, &Toggle::toggled, this, [this](bool v) { keepCore_ = v; });
  c2->body()->addWidget(core_t);
  auto* ap = makeButton("Recortar  (Enter)", "scissors", "primary");
  connect(ap, &QPushButton::clicked, this, &CircleTool::apply);
  c2->body()->addWidget(ap);
  lay->addWidget(c2);
  lay->addStretch();
  syncPanel();
  return root;
}

void CircleTool::apply() {
  int t = doc()->indexOf(targetId_);
  if (!placed_ || t < 0) { toast("Clique primeiro na peça para posicionar o cortador", 2); return; }
  MeshPtr m = doc()->part(t)->mesh;
  int id = targetId_;
  auto kind = sphere_ ? cuts::Circle::Sphere : cuts::Circle::Cylinder;
  mat4 X = xform();
  float r = radius_, d = effDepth();
  bool keep = keepCore_;
  mw_->run<boolean::SplitResult>("Corte circular", [m, kind, X, r, d]() { return cuts::circularCut(*m, kind, X, r, d); },
                                 [this, id, keep](boolean::SplitResult& res, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0) return;
    if (!res.ok) { toast("Não foi possível recortar: " + QString::fromStdString(res.error), 3); return; }
    if (res.a.empty()) { toast("O cortador não toca a peça — posicione sobre a superfície", 2); return; }
    QString nm = doc()->part(i)->name;
    std::vector<std::pair<Mesh, QString>> parts;
    if (!res.b.empty()) parts.push_back({std::move(res.b), nm + " (furada)"});
    if (keep) parts.push_back({std::move(res.a), nm + " miolo"});
    mw_->replaceWith(i, std::move(parts), "Corte circular");
    if (doc()->active() >= 0) targetId_ = doc()->part(doc()->selection().front())->id;
    toast(QString("Recorte circular feito ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
  });
}
