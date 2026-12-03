#include <QCursor>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include <glm/gtx/euler_angles.hpp>

using namespace r3d;

SnapSettings& snapSettings() {
  static SnapSettings s;
  return s;
}

QWidget* makePanelRoot(QVBoxLayout*& lay) {
  auto* w = new QWidget;
  lay = new QVBoxLayout(w);
  lay->setContentsMargins(0, 0, 0, 0);
  lay->setSpacing(10);
  return w;
}

QString SelectTool::onboarding() const {
  return "<b>Clique</b> numa peça para selecionar (<b>Shift</b> soma).<br>"
         "Arraste as <b>setas</b> para mover, os <b>quadrados</b> para mover num plano.<br>"
         "Estilo Blender: <b>G</b> mover · <b>R</b> girar · <b>S</b> escalar, depois <b>X/Y/Z</b> trava o eixo e "
         "digite o valor. <b>Enter</b> confirma, <b>Esc</b> cancela.";
}

QList<MouseHint> SelectTool::hints() const {
  if (modal_) return {{"LMB", "Confirmar"}, {"RMB", "Cancelar"}, {"X Y Z", "Travar eixo"}, {"0-9", "Digitar valor"}, {"Enter", "Confirmar"}};
  return {{"LMB", "Selecionar / arrastar gizmo"}, {"Shift+LMB", "Somar à seleção"}, {"G R S", "Mover · girar · escalar"}, {"Del", "Excluir"}};
}

void SelectTool::activate() {
  updateGizmo();
  updatePanel();
}

void SelectTool::updateGizmo() {
  AABB b = doc()->bounds(true);
  pivot_ = b.valid() ? b.center() : vec3(0);
  giz_.origin = pivot_;
  giz_.axes = mat3(1);
  giz_.mode = modeSeg_ ? Gizmo::Mode(modeSeg_->index()) : Gizmo::Move;
  giz_.showPlanes = true;
}

void SelectTool::selectionChanged() { updateGizmo(); updatePanel(); }
void SelectTool::docChanged() { updateGizmo(); updatePanel(); }

static mat4 composeDelta(const vec3& pivot, const Gizmo::Delta& d) {
  mat4 M = glm::translate(mat4(1), pivot + d.move);
  if (d.angle != 0) M = M * glm::rotate(mat4(1), glm::radians(d.angle), d.rotAxis);
  M = M * glm::scale(mat4(1), d.scale);
  return M * glm::translate(mat4(1), -pivot);
}

bool SelectTool::previewXform(int i, mat4& m) const {
  if ((dragging_ || modal_) && doc()->isSelected(i)) { m = preview_; return true; }
  return false;
}

bool SelectTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  if (modal_) { finishModal(true); return true; }
  if (!doc()->selection().empty()) {
    int h = giz_.hit(vp(), e->position());
    if (h >= 0) {
      giz_.begin(h, e->position(), vp());
      dragging_ = true;
      preview_ = mat4(1);
      return true;
    }
  }
  PickHit ph = vp()->pickAt(e->position());
  bool add = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
  if (ph.ok()) doc()->select(ph.part, add);
  else if (!add) doc()->clearSelection();
  return true;
}

bool SelectTool::move(QMouseEvent* e) {
  if (modal_) {
    modalCur_ = e->position();
    preview_ = modalMatrix();
    refresh();
    return true;
  }
  if (dragging_) {
    auto& sn = snapSettings();
    Gizmo::Delta d = giz_.drag(e->position(), vp(), sn.on != bool(e->modifiers() & Qt::ControlModifier), sn.step, sn.angle);
    preview_ = composeDelta(pivot_, d);
    if (giz_.active >= 6 && giz_.active < 9) status(QString("Girar: %1°").arg(d.angle, 0, 'f', 1));
    else if (giz_.mode == Gizmo::Scale) status(QString("Escala: %1 × %2 × %3").arg(d.scale.x, 0, 'f', 2).arg(d.scale.y, 0, 'f', 2).arg(d.scale.z, 0, 'f', 2));
    else status(QString("Mover: X %1  Y %2  Z %3 mm").arg(d.move.x, 0, 'f', 2).arg(d.move.y, 0, 'f', 2).arg(d.move.z, 0, 'f', 2));
    return true;
  }
  int h = doc()->selection().empty() ? -1 : giz_.hit(vp(), e->position());
  PickHit ph = h >= 0 ? PickHit() : vp()->pickAt(e->position());
  bool ch = h != giz_.hover || ph.part != hover_;
  giz_.hover = h;
  hover_ = ph.part;
  return ch;
}

bool SelectTool::release(QMouseEvent*) {
  if (!dragging_) return false;
  dragging_ = false;
  QString lbl = giz_.active >= 6 && giz_.active < 9 ? "Girar" : giz_.mode == Gizmo::Scale ? "Escalar" : "Mover";
  giz_.end();
  mat4 M = preview_;
  preview_ = mat4(1);
  if (M != mat4(1)) transformSelection(M, lbl);
  return true;
}

bool SelectTool::rightClick(QMouseEvent*) {
  if (modal_) { finishModal(false); return true; }
  return false;
}

mat4 SelectTool::modalMatrix() const {
  QPointF ps;
  vp()->project(pivot_, ps);
  bool hasTyped = !typed_.isEmpty() && typed_ != "-";
  double tv = typed_.toDouble();
  auto& sn = snapSettings();
  const mat3 ax(1);
  if (modal_ == 'g') {
    vec3 mvv(0);
    if (hasTyped) mvv = (lock_ >= 0 ? ax[lock_] : vec3(1, 0, 0)) * float(tv);
    else if (lock_ >= 0) {
      float W = 100 * vp()->pixelSize(pivot_);
      QPointF pa;
      vp()->project(pivot_ + ax[lock_] * W, pa);
      QPointF d = pa - ps;
      double l2 = QPointF::dotProduct(d, d);
      if (l2 > 1e-6) {
        double px = QPointF::dotProduct(modalCur_ - modalStart_, d) / l2;
        float v = float(px) * W;
        if (sn.on) v = std::round(v / sn.step) * sn.step;
        mvv = ax[lock_] * v;
      }
    } else {
      QPointF d = modalCur_ - modalStart_;
      float s = vp()->pixelSize(pivot_);
      mvv = vp()->cam.right() * float(d.x() * s) - vp()->cam.up() * float(d.y() * s);
      if (sn.on) mvv = glm::round(mvv / sn.step) * sn.step;
    }
    return glm::translate(mat4(1), mvv);
  }
  if (modal_ == 'r') {
    vec3 axis = lock_ >= 0 ? ax[lock_] : -vp()->cam.forward();
    float ang;
    if (hasTyped) ang = float(tv);
    else {
      double a0 = std::atan2(-(modalStart_.y() - ps.y()), modalStart_.x() - ps.x());
      double a1 = std::atan2(-(modalCur_.y() - ps.y()), modalCur_.x() - ps.x());
      ang = float(glm::degrees(a1 - a0));
      if (glm::dot(axis, vp()->cam.forward()) > 0) ang = -ang;
      if (sn.on) ang = std::round(ang / sn.angle) * sn.angle;
    }
    return glm::translate(mat4(1), pivot_) * glm::rotate(mat4(1), glm::radians(ang), axis) * glm::translate(mat4(1), -pivot_);
  }
  // escala
  float f;
  if (hasTyped) f = float(tv);
  else {
    double d0 = std::max(4.0, std::hypot(modalStart_.x() - ps.x(), modalStart_.y() - ps.y()));
    f = float(std::hypot(modalCur_.x() - ps.x(), modalCur_.y() - ps.y()) / d0);
    if (sn.on) f = std::round(f * 10) / 10;
  }
  f = std::max(f, 0.001f);
  vec3 s(f);
  if (lock_ >= 0) { s = vec3(1); s[lock_] = f; }
  return glm::translate(mat4(1), pivot_) * glm::scale(mat4(1), s) * glm::translate(mat4(1), -pivot_);
}

void SelectTool::finishModal(bool apply) {
  mat4 M = modalMatrix();
  char m = modal_;
  modal_ = 0;
  preview_ = mat4(1);
  if (apply) transformSelection(M, m == 'g' ? "Mover" : m == 'r' ? "Girar" : "Escalar");
  emit hintsChanged();
  status({});
  refresh();
}

bool SelectTool::key(QKeyEvent* e) {
  int k = e->key();
  auto mods = e->modifiers() & ~Qt::KeypadModifier;
  if (modal_) {
    if (k == Qt::Key_Escape) { finishModal(false); return true; }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) { finishModal(true); return true; }
    if (k == Qt::Key_X || k == Qt::Key_Y || k == Qt::Key_Z) {
      int a = k - Qt::Key_X;
      lock_ = lock_ == a ? -1 : a;
    } else if ((k >= Qt::Key_0 && k <= Qt::Key_9) || k == Qt::Key_Period || k == Qt::Key_Comma || k == Qt::Key_Minus) {
      typed_ += k == Qt::Key_Comma ? QString(".") : e->text();
    } else if (k == Qt::Key_Backspace) typed_.chop(1);
    else return true;
    preview_ = modalMatrix();
    const char* nm = modal_ == 'g' ? "Mover" : modal_ == 'r' ? "Girar" : "Escalar";
    status(QString("%1 %2 %3  (X/Y/Z trava eixo · digite o valor · Enter confirma)")
               .arg(nm, lock_ >= 0 ? QString("eixo %1").arg(QChar('X' + lock_)) : QString("livre"),
                    typed_.isEmpty() ? QString() : "= " + typed_));
    refresh();
    return true;
  }
  if (doc()->selection().empty()) {
    if (k == Qt::Key_A && mods == Qt::NoModifier) {
      std::vector<int> all;
      for (int i = 0; i < doc()->count(); ++i) all.push_back(i);
      doc()->selectOnly(all);
      return true;
    }
    return false;
  }
  if (mods == Qt::NoModifier && (k == Qt::Key_G || k == Qt::Key_R || k == Qt::Key_S)) {
    modal_ = k == Qt::Key_G ? 'g' : k == Qt::Key_R ? 'r' : 's';
    lock_ = -1;
    typed_.clear();
    modalStart_ = modalCur_ = vp()->mapFromGlobal(QCursor::pos());
    updateGizmo();
    preview_ = mat4(1);
    emit hintsChanged();
    status("Mova o mouse · X/Y/Z trava o eixo · digite um valor · clique ou Enter confirma");
    return true;
  }
  if ((k == Qt::Key_Delete || (k == Qt::Key_X && mods == Qt::NoModifier))) {
    auto sel = doc()->selection();
    std::sort(sel.rbegin(), sel.rend());
    doc()->begin("Excluir");
    for (int i : sel) doc()->removePart(i);
    toast(QString("%1 peça(s) excluída(s) — Ctrl+Z desfaz").arg(sel.size()));
    return true;
  }
  if (k == Qt::Key_D && (mods & Qt::ShiftModifier)) {
    doc()->begin("Duplicar");
    // por id: cada cópia entra logo depois da original (mesma pasta) e os índices mudam a cada inserção
    std::vector<int> src, made;
    for (int i : doc()->selection()) src.push_back(doc()->part(i)->id);
    for (int id : src) {
      const Part* p = doc()->part(doc()->indexOf(id));
      if (!p) continue;
      Mesh m = p->mesh->transformed(glm::translate(mat4(1), vec3(p->mesh->bbox().size().x + 5, 0, 0)));
      QString nm = p->name + " (cópia)";
      made.push_back(doc()->part(doc()->addPartAfter(std::move(m), nm, id))->id);
    }
    std::vector<int> nsel;
    for (int id : made) nsel.push_back(doc()->indexOf(id));
    doc()->selectOnly(nsel);
    return true;
  }
  if (k == Qt::Key_A && mods == Qt::NoModifier) {
    std::vector<int> all;
    for (int i = 0; i < doc()->count(); ++i) all.push_back(i);
    doc()->selectOnly(all);
    return true;
  }
  if (k == Qt::Key_A && (mods & Qt::AltModifier)) { doc()->clearSelection(); return true; }
  if (k == Qt::Key_H && mods == Qt::NoModifier) {
    for (int i : doc()->selection()) doc()->setVisible(i, false);
    doc()->clearSelection();
    return true;
  }
  if (k == Qt::Key_H && (mods & Qt::AltModifier)) {
    for (int i = 0; i < doc()->count(); ++i) doc()->setVisible(i, true);
    return true;
  }
  return false;
}

void SelectTool::paint(QPainter& p) {
  if (doc()->selection().empty()) return;
  if (modal_) {
    QPointF ps;
    vp()->project(pivot_, ps);
    p.setPen(QPen(QColor(255, 255, 255, 120), 1, Qt::DashLine));
    p.drawLine(ps, modalCur_);
    if (lock_ >= 0) {
      static const QColor c[3] = {QColor("#ff5d6c"), QColor("#7ed56f"), QColor("#5b9bff")};
      vec3 a(0);
      a[lock_] = 1;
      float W = 4000 * vp()->pixelSize(pivot_);
      QPointF s0, s1;
      vp()->project(pivot_ - a * W, s0);
      vp()->project(pivot_ + a * W, s1);
      p.setPen(QPen(c[lock_], 1.5));
      p.drawLine(s0, s1);
    }
    return;
  }
  if (!dragging_) updateGizmo();
  giz_.paint(p, vp());
}

void SelectTool::transformSelection(const mat4& M, const QString& label) {
  if (doc()->selection().empty()) return;
  doc()->begin(label);
  for (int i : doc()->selection()) doc()->setMesh(i, doc()->part(i)->mesh->transformed(M));
  updateGizmo();
  updatePanel();
}

void SelectTool::updatePanel() {
  if (!pos_) return;
  AABB b = doc()->bounds(true);
  bool any = b.valid();
  pos_->setEnabled(any);
  size_->setEnabled(any);
  if (any) {
    vec3 c = b.center(), s = b.size();
    pos_->setValue(c.x, c.y, c.z);
    size_->setValue(s.x, s.y, s.z);
  }
  size_t tris = 0;
  for (int i : doc()->selection()) tris += doc()->part(i)->mesh->triCount();
  selInfo_->setText(any ? QString("%1 peça(s) selecionada(s) · %2 triângulos").arg(doc()->selection().size()).arg(QLocale().toString(qulonglong(tris)))
                        : "Nenhuma peça selecionada. Clique numa peça na vista ou na lista.");
}

QWidget* SelectTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Seleção", "select");
  selInfo_ = mutedLabel("");
  c0->body()->addWidget(selInfo_);
  modeSeg_ = new Segmented({"Mover", "Girar", "Escalar"}, {"move", "rotate", "scale"});
  connect(modeSeg_, &Segmented::changed, this, [this](int) { updateGizmo(); refresh(); });
  c0->body()->addWidget(modeSeg_);
  lay->addWidget(c0);

  auto* c1 = new Card("Posição e tamanho", "move");
  pos_ = new Vec3Field("Centro (mm)", -100000, 100000, 2, "", 1);
  size_ = new Vec3Field("Tamanho (mm)", 0.001, 100000, 2, "", 1);
  uniform_ = new Toggle("Manter proporção", true);
  c1->body()->addWidget(pos_);
  c1->body()->addWidget(size_);
  c1->body()->addWidget(uniform_);
  connect(pos_, &Vec3Field::changed, this, [this] {
    AABB b = doc()->bounds(true);
    if (!b.valid()) return;
    vec3 d = vec3(pos_->x(), pos_->y(), pos_->z()) - b.center();
    if (glm::length(d) > 1e-6f) transformSelection(glm::translate(mat4(1), d), "Mover");
  });
  connect(size_, &Vec3Field::changed, this, [this] {
    AABB b = doc()->bounds(true);
    if (!b.valid()) return;
    vec3 s = b.size(), n(size_->x(), size_->y(), size_->z());
    vec3 f = n / glm::max(s, vec3(1e-6f));
    if (uniform_->isChecked()) {
      int k = 0;
      for (int i = 1; i < 3; ++i) if (std::abs(f[i] - 1) > std::abs(f[k] - 1)) k = i;
      f = vec3(f[k]);
    }
    vec3 c = b.center();
    transformSelection(glm::translate(mat4(1), c) * glm::scale(mat4(1), f) * glm::translate(mat4(1), -c), "Escalar");
  });
  lay->addWidget(c1);

  auto* c2 = new Card("Girar com precisão", "rotate");
  rot_ = new Vec3Field("Ângulos (°)", -360, 360, 1, "°", 5);
  c2->body()->addWidget(rot_);
  auto* ap = makeButton("Aplicar rotação", "rotate");
  connect(ap, &QPushButton::clicked, this, [this] {
    AABB b = doc()->bounds(true);
    if (!b.valid()) return;
    vec3 c = b.center();
    mat4 R = glm::eulerAngleXYZ(glm::radians(float(rot_->x())), glm::radians(float(rot_->y())), glm::radians(float(rot_->z())));
    transformSelection(glm::translate(mat4(1), c) * R * glm::translate(mat4(1), -c), "Girar");
    rot_->setValue(0, 0, 0);
  });
  c2->body()->addWidget(ap);
  lay->addWidget(c2);

  auto* c3 = new Card("Encaixe ao arrastar (snap)", "magnet");
  auto* sn = new Toggle("Ativar (Ctrl inverte)", snapSettings().on);
  connect(sn, &Toggle::toggled, this, [](bool v) { snapSettings().on = v; });
  auto* st = new NumField("Passo", 0.01, 1000, snapSettings().step, 2, "mm", 0.5);
  connect(st, &NumField::changed, this, [](double v) { snapSettings().step = float(v); });
  auto* sa = new NumField("Ângulo", 0.1, 180, snapSettings().angle, 1, "°", 5);
  connect(sa, &NumField::changed, this, [](double v) { snapSettings().angle = float(v); });
  c3->body()->addWidget(sn);
  c3->body()->addWidget(st);
  c3->body()->addWidget(sa);
  lay->addWidget(c3);

  auto* c4 = new Card("Ações rápidas", "sparkles");
  auto* g = new QGridLayout;
  g->setSpacing(6);
  auto add = [&](int r, int c, const QString& t, const QString& ic, std::function<void()> fn, const QString& tip = {}) {
    auto* b = makeButton(t, ic);
    b->setToolTip(tip);
    connect(b, &QPushButton::clicked, this, fn);
    g->addWidget(b, r, c);
  };
  add(0, 0, "Na mesa", "floor", [this] {
    AABB b = doc()->bounds(true);
    if (b.valid()) transformSelection(glm::translate(mat4(1), vec3(0, 0, -b.lo.z)), "Colocar na mesa");
  }, "Apoia a peça em Z = 0");
  add(0, 1, "Centralizar", "target", [this] {
    AABB b = doc()->bounds(true);
    if (b.valid()) transformSelection(glm::translate(mat4(1), vec3(-b.center().x, -b.center().y, 0)), "Centralizar");
  }, "Centro em X = 0, Y = 0");
  for (int a = 0; a < 3; ++a)
    add(1 + a / 2, a % 2, QString("Espelhar %1").arg(QChar('X' + a)), "mirror", [this, a] {
      AABB b = doc()->bounds(true);
      if (!b.valid()) return;
      vec3 s(1);
      s[a] = -1;
      vec3 c = b.center();
      transformSelection(glm::translate(mat4(1), c) * glm::scale(mat4(1), s) * glm::translate(mat4(1), -c), "Espelhar");
    });
  add(2, 1, "Duplicar", "copy", [this] {
    QKeyEvent ev(QEvent::KeyPress, Qt::Key_D, Qt::ShiftModifier);
    key(&ev);
  }, "Shift+D");
  c4->body()->addLayout(g);
  auto* del = makeButton("Excluir seleção", "trash", "danger");
  connect(del, &QPushButton::clicked, this, [this] {
    QKeyEvent ev(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
    key(&ev);
  });
  c4->body()->addWidget(del);
  lay->addWidget(c4);
  lay->addStretch();
  updatePanel();
  return root;
}
