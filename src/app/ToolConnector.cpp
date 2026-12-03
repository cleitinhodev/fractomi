// Ferramenta Encaixes (v3.1): encaixes como objetos editáveis, aplicados em par ou numa peça só
#include <QComboBox>
#include <QCursor>
#include <QGridLayout>
#include <QKeyEvent>
#include <QListWidget>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include <glm/gtx/euler_angles.hpp>

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

namespace {
const char* kShapeNames[] = {"Cilindro", "Quadrado", "Hexágono", "Cônico", "Esfera"};
bool sameConn(const ConnObj& a, const ConnObj& b) {
  return a.pos == b.pos && a.rot == b.rot && a.shape == b.shape && a.sizeX == b.sizeX && a.sizeY == b.sizeY && a.above == b.above &&
         a.below == b.below && a.taper == b.taper;
}
// raio x triângulo (Möller–Trumbore)
bool rayTri(const vec3& o, const vec3& d, const vec3& a, const vec3& b, const vec3& c, float& t) {
  vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
  float det = glm::dot(e1, p);
  if (std::abs(det) < 1e-12f) return false;
  float inv = 1 / det;
  vec3 s = o - a;
  float u = glm::dot(s, p) * inv;
  if (u < 0 || u > 1) return false;
  vec3 q = glm::cross(s, e1);
  float v = glm::dot(d, q) * inv;
  if (v < 0 || u + v > 1) return false;
  t = glm::dot(e2, q) * inv;
  return t > 0;
}
mat3 rotBetween(const vec3& a, const vec3& b) {
  vec3 x = glm::cross(a, b);
  float c = glm::dot(a, b), s = glm::length(x);
  if (s < 1e-6f) {
    if (c > 0) return mat3(1);
    vec3 ax = std::abs(a.x) < 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    ax = glm::normalize(glm::cross(a, ax));
    return mat3(glm::rotate(mat4(1), 3.14159265f, ax));
  }
  return mat3(glm::rotate(mat4(1), std::atan2(s, c), x / s));
}
QString connLabel(const ConnObj& c) {
  QString dim = c.shape == ConnShape::Square && std::abs(c.sizeX - c.sizeY) > 1e-3f
                    ? QString("%1×%2").arg(c.sizeX, 0, 'f', 1).arg(c.sizeY, 0, 'f', 1)
                    : QString("⌀%1").arg(c.sizeX, 0, 'f', 1);
  return QString("%1 %2 · %3↑ %4↓ mm").arg(kShapeNames[int(c.shape)], dim).arg(c.above, 0, 'f', 1).arg(c.below, 0, 'f', 1);
}
}  // namespace

// ------------------------------------------------------------------ textos
QString ConnectorTool::onboarding() const {
  return "<b>1.</b> Esconda com o <b>olho</b> (lista de peças) a peça que está na frente da face.<br>"
         "<b>2.</b> <b>Clique</b> em qualquer face visível: o encaixe aparece alinhado à superfície.<br>"
         "<b>3.</b> Ajuste com as alças (setas, anéis, quadradinhos) ou <b>G</b>/<b>R</b>/<b>S</b>, e as medidas no painel.<br>"
         "<b>4.</b> Em <b>Aplicar</b>: <b>Par de peças</b> (pino + furo com folga) ou <b>Livre</b> (unir/furar uma peça).";
}

QList<MouseHint> ConnectorTool::hints() const {
  if (modal_)
    return {{"LMB", "Confirmar"}, {"RMB", "Cancelar"}, {"X Y Z", "Travar eixo local"}, {"0-9", "Digitar valor"}, {"Enter", "Confirmar"}};
  if (sel_ >= 0)
    return {{"LMB", "Alças: ajustar · face: novo encaixe"}, {"G R S", "Mover · girar · escalar"}, {"Shift+D", "Duplicar"},
            {"Del", "Excluir"}, {"Enter", "Aplicar"}};
  return {{"LMB", "Colocar encaixe na face visível"}, {"LMB", "No ponto: selecionar e deslizar"}, {"RMB", "Apagar encaixe"}, {"Enter", "Aplicar"}};
}

// ------------------------------------------------------------------ estado
const std::vector<ConnObj>& ConnectorTool::conns() const { return doc()->connectors(); }
ConnObj ConnectorTool::cur(int i) const { return editing_ && i == sel_ ? live_ : conns()[i]; }

void ConnectorTool::activate() {
  if (sel_ >= (int)conns().size()) sel_ = -1;
  docChanged();
  ghostDirty_ = true;
  syncCombos();
  syncPanel();
}
void ConnectorTool::deactivate() {
  if (modal_) { modal_ = 0; cancelLive(); }
  if (editing_) cancelLive();
}

void ConnectorTool::docChanged() {
  auto valid = [&](int& id) { if (id >= 0 && doc()->indexOf(id) < 0) id = -1; };
  valid(pinId_);
  valid(holeId_);
  valid(freeId_);
  syncCombos();
  updateApplyInfo();
}

void ConnectorTool::selectionChanged() {
  // duas peças selecionadas na lista: a 1ª vira a do pino, a 2ª a encaixada
  const auto& s = doc()->selection();
  if (s.size() == 2) {
    pinId_ = doc()->part(s[0])->id;
    holeId_ = doc()->part(s[1])->id;
    if (applyMode_) applyMode_->setIndex(0, false);
    syncCombos();
    status("Par escolhido pela lista: pino em “" + doc()->part(s[0])->name + "”, furo em “" + doc()->part(s[1])->name + "”");
  } else if (s.size() == 1) {
    freeId_ = doc()->part(s[0])->id;
    syncCombos();
  }
  updateApplyInfo();
}

void ConnectorTool::select(int i) {
  if (editing_) cancelLive();
  sel_ = i >= 0 && i < (int)conns().size() ? i : -1;
  syncPanel();
  emit hintsChanged();
  refresh();
}

// ------------------------------------------------------------------ busca
bool ConnectorTool::surfaceAt(const QPointF& p, vec3& pos, vec3& n, int* part) const {
  PickHit ph = vp()->pickAt(p);  // só peças visíveis
  if (!ph.ok()) return false;
  pos = ph.hit.p;
  n = doc()->part(ph.part)->mesh->faceNormal(ph.hit.tri);
  if (part) *part = ph.part;
  return true;
}

int ConnectorTool::guessMate(int pi, const vec3& p) const {
  int best = -1;
  float bd = 1e30f;
  for (int j = 0; j < doc()->count(); ++j) {
    if (j == pi) continue;
    AABB b = doc()->part(j)->mesh->bbox();
    vec3 q = glm::clamp(p, b.lo, b.hi);
    float d = glm::distance(p, q);
    if (d < bd) { bd = d; best = j; }
  }
  return best;
}

int ConnectorTool::connAt(const QPointF& p) const {
  int best = -1;
  double bd = 10;
  for (int i = 0; i < (int)conns().size(); ++i) {
    QPointF s;
    if (!vp()->project(cur(i).pos, s)) continue;
    double d = std::hypot(s.x() - p.x(), s.y() - p.y());
    if (d < bd) { bd = d; best = i; }
  }
  if (best >= 0) return best;
  vec3 o, d;
  vp()->ray(p, o, d);
  float bt = 1e30f;
  for (int i = 0; i < (int)conns().size(); ++i) {
    Mesh m = connObjMesh(cur(i));
    for (size_t t = 0; t < m.triCount(); ++t) {
      float tt;
      if (rayTri(o, d, m.v(t, 0), m.v(t, 1), m.v(t, 2), tt) && tt < bt) { bt = tt; best = i; }
    }
  }
  return best;
}

// ------------------------------------------------------------------ ações
int ConnectorTool::addAt(int pi, const vec3& p, const vec3& n) {
  fromFields();
  ConnObj c = connectorAt(p, n, proto_);
  doc()->begin("Adicionar encaixe");
  auto v = conns();
  v.push_back(c);
  syncing_ = true;
  doc()->setConnectors(v);
  syncing_ = false;
  if (const Part* P = doc()->part(pi)) {
    int id = P->id;
    freeId_ = id;  // modo livre: a peça clicada
    if (doc()->indexOf(pinId_) < 0) pinId_ = id;
    if (doc()->indexOf(holeId_) < 0 || holeId_ == pinId_) {
      int m = guessMate(doc()->indexOf(pinId_), p);
      holeId_ = m >= 0 ? doc()->part(m)->id : -1;
    }
  }
  syncCombos();
  select(int(v.size()) - 1);
  if (v.size() == 1) toast("Encaixe colocado ✓ — ajuste com as alças, G/R/S ou o painel; depois Aplicar (Enter)", 1);
  return sel_;
}

void ConnectorTool::editSel(const std::function<void(ConnObj&)>& fn, const QString& label) {
  if (sel_ < 0 || sel_ >= (int)conns().size()) return;
  auto v = conns();
  ConnObj before = v[sel_];
  fn(v[sel_]);
  if (sameConn(before, v[sel_])) return;
  doc()->beginMerge(label);
  syncing_ = true;
  doc()->setConnectors(v);
  syncing_ = false;
  ghostDirty_ = true;
  syncPanel();
}

void ConnectorTool::duplicateSel() {
  if (sel_ < 0) return;
  ConnObj c = conns()[sel_];
  c.pos += c.rot[0] * (std::max(c.sizeX, c.sizeY) + 2.0f);
  doc()->begin("Duplicar encaixe");
  auto v = conns();
  v.push_back(c);
  doc()->setConnectors(v);
  select(int(v.size()) - 1);
  toast("Encaixe duplicado (ao lado do original)");
}

void ConnectorTool::deleteSel() {
  if (sel_ < 0 || sel_ >= (int)conns().size()) return;
  doc()->begin("Excluir encaixe");
  auto v = conns();
  v.erase(v.begin() + sel_);
  doc()->setConnectors(v);
  select(-1);
}

void ConnectorTool::beginLive() {
  if (sel_ < 0) return;
  editing_ = true;
  live_ = start_ = conns()[sel_];
}
void ConnectorTool::commitLive(const QString& label) {
  if (!editing_) return;
  editing_ = false;
  if (sel_ >= 0 && sel_ < (int)conns().size() && !sameConn(live_, conns()[sel_])) {
    auto v = conns();
    v[sel_] = live_;
    doc()->begin(label);
    syncing_ = true;
    doc()->setConnectors(v);
    syncing_ = false;
  }
  ghostDirty_ = true;
  syncPanel();
  refresh();
}
void ConnectorTool::cancelLive() {
  editing_ = false;
  sliding_ = gizDrag_ = false;
  giz_.end();
  ghostDirty_ = true;
  refresh();
}

// ------------------------------------------------------------------ G / R / S
ConnObj ConnectorTool::modalResult() const {
  ConnObj c = start_;
  QPointF ps;
  vp()->project(start_.pos, ps);
  bool hasTyped = !typed_.isEmpty() && typed_ != "-";
  double tv = typed_.toDouble();
  auto& sn = snapSettings();
  const mat3& ax = start_.rot;
  if (modal_ == 'g') {
    vec3 mvv(0);
    if (hasTyped) mvv = (lock_ >= 0 ? ax[lock_] : ax[2]) * float(tv);
    else if (lock_ >= 0) {
      float W = 100 * vp()->pixelSize(start_.pos);
      QPointF pa;
      vp()->project(start_.pos + ax[lock_] * W, pa);
      QPointF d = pa - ps;
      double l2 = QPointF::dotProduct(d, d);
      if (l2 > 1e-6) {
        float v = float(QPointF::dotProduct(modalCur_ - modalStart_, d) / l2) * W;
        if (sn.on) v = std::round(v / sn.step) * sn.step;
        mvv = ax[lock_] * v;
      }
    } else {
      QPointF d = modalCur_ - modalStart_;
      float s = vp()->pixelSize(start_.pos);
      mvv = vp()->cam.right() * float(d.x() * s) - vp()->cam.up() * float(d.y() * s);
      if (sn.on) mvv = glm::round(mvv / sn.step) * sn.step;
    }
    c.pos = start_.pos + mvv;
  } else if (modal_ == 'r') {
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
    c.rot = mat3(glm::rotate(mat4(1), glm::radians(ang), axis)) * start_.rot;
  } else if (modal_ == 's') {
    float f;
    if (hasTyped) f = float(tv);
    else {
      double d0 = std::max(4.0, std::hypot(modalStart_.x() - ps.x(), modalStart_.y() - ps.y()));
      f = float(std::hypot(modalCur_.x() - ps.x(), modalCur_.y() - ps.y()) / d0);
      if (sn.on) f = std::round(f * 10) / 10;
    }
    f = std::max(f, 0.01f);
    bool prop = propTgl_ && propTgl_->isChecked();
    if (lock_ == 0 || lock_ == 1) {
      if (prop || lock_ == 0) c.sizeX = start_.sizeX * f;
      if (prop || lock_ == 1) c.sizeY = start_.sizeY * f;
    } else if (lock_ == 2) {
      c.above = start_.above * f;
      c.below = start_.below * f;
    } else {
      c.sizeX = start_.sizeX * f; c.sizeY = start_.sizeY * f;
      c.above = start_.above * f; c.below = start_.below * f;
    }
  }
  return c;
}

// ------------------------------------------------------------------ mouse
void ConnectorTool::updateGizmo() {
  if (sel_ < 0) return;
  ConnObj c = cur(sel_);
  giz_.origin = c.pos;
  giz_.axes = c.rot;
  giz_.mode = gizMode_ ? Gizmo::Mode(gizMode_->index()) : Gizmo::Move;
  giz_.showPlanes = giz_.mode == Gizmo::Move;
  giz_.sizePx = 80;
}

bool ConnectorTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  QPointF pos = e->position();
  if (modal_) {
    modal_ = 0;
    live_ = modalResult();
    commitLive("Editar encaixe");
    emit hintsChanged();
    status({});
    return true;
  }
  if (sel_ >= 0) {
    updateGizmo();
    int h = giz_.hit(vp(), pos);
    if (h >= 0) {
      beginLive();
      giz_.begin(h, pos, vp());
      gizDrag_ = true;
      return true;
    }
  }
  int c = connAt(pos);
  if (c >= 0) {
    select(c);
    beginLive();
    sliding_ = true;
    status("Arraste para deslizar o encaixe sobre a superfície visível");
    return true;
  }
  vec3 p, n;
  int part;
  if (surfaceAt(pos, p, n, &part)) {
    addAt(part, p, n);
    beginLive();
    sliding_ = true;
    return true;
  }
  if (sel_ >= 0) { select(-1); return true; }
  status("Nenhuma peça visível sob o cursor. Mostre a peça (olho) ou gire a vista.");
  return false;
}

bool ConnectorTool::move(QMouseEvent* e) {
  QPointF pos = e->position();
  if (modal_) {
    modalCur_ = pos;
    live_ = modalResult();
    refresh();
    return true;
  }
  if (gizDrag_) {
    auto& sn = snapSettings();
    Gizmo::Delta d = giz_.drag(pos, vp(), sn.on != bool(e->modifiers() & Qt::ControlModifier), sn.step, sn.angle);
    ConnObj c = start_;
    int h = giz_.active;
    if (h >= 6 && h < 9) {
      c.rot = mat3(glm::rotate(mat4(1), glm::radians(d.angle), d.rotAxis)) * start_.rot;
      status(QString("Girar: %1°").arg(d.angle, 0, 'f', 1));
    } else if (giz_.mode == Gizmo::Scale) {
      bool prop = propTgl_ && propTgl_->isChecked();
      float sx = d.scale.x, sy = d.scale.y;
      if (prop && (sx != 1 || sy != 1)) sx = sy = (sx != 1 ? sx : sy);
      c.sizeX = start_.sizeX * sx;
      c.sizeY = start_.sizeY * sy;
      c.above = start_.above * d.scale.z;
      c.below = start_.below * d.scale.z;
      status(QString("Tamanho: %1 × %2 mm · %3↑ %4↓ mm").arg(c.sizeX, 0, 'f', 2).arg(c.sizeY, 0, 'f', 2).arg(c.above, 0, 'f', 2).arg(c.below, 0, 'f', 2));
    } else {
      c.pos = start_.pos + d.move;
      status(QString("Mover: X %1  Y %2  Z %3 mm").arg(d.move.x, 0, 'f', 2).arg(d.move.y, 0, 'f', 2).arg(d.move.z, 0, 'f', 2));
    }
    live_ = c;
    syncPanel();
    refresh();
    return true;
  }
  if (sliding_) {
    vec3 p, n;
    if (surfaceAt(pos, p, n)) {
      live_ = start_;
      live_.pos = p;
      live_.rot = rotBetween(glm::normalize(start_.rot[2]), glm::normalize(n)) * start_.rot;
      syncPanel();
      refresh();
    }
    return true;
  }
  int h = connAt(pos);
  int gh = -1;
  if (sel_ >= 0) { updateGizmo(); gh = giz_.hit(vp(), pos); }
  bool ch = h != hover_ || gh != giz_.hover;
  hover_ = h;
  giz_.hover = gh;
  return ch;
}

bool ConnectorTool::release(QMouseEvent*) {
  if (gizDrag_) {
    gizDrag_ = false;
    QString lbl = giz_.active >= 6 && giz_.active < 9 ? "Girar encaixe" : giz_.mode == Gizmo::Scale ? "Redimensionar encaixe" : "Mover encaixe";
    giz_.end();
    commitLive(lbl);
    status({});
    return true;
  }
  if (sliding_) {
    sliding_ = false;
    commitLive("Mover encaixe");
    status({});
    return true;
  }
  return false;
}

bool ConnectorTool::rightClick(QMouseEvent* e) {
  if (modal_) { modal_ = 0; cancelLive(); emit hintsChanged(); status({}); return true; }
  int c = connAt(e->position());
  if (c < 0) return false;
  select(c);
  deleteSel();
  toast("Encaixe apagado — Ctrl+Z desfaz");
  return true;
}

bool ConnectorTool::key(QKeyEvent* e) {
  int k = e->key();
  auto mods = e->modifiers() & ~Qt::KeypadModifier;
  if (modal_) {
    if (k == Qt::Key_Escape) { modal_ = 0; cancelLive(); emit hintsChanged(); status({}); return true; }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) {
      live_ = modalResult();
      modal_ = 0;
      commitLive("Editar encaixe");
      emit hintsChanged();
      status({});
      return true;
    }
    if (k == Qt::Key_X || k == Qt::Key_Y || k == Qt::Key_Z) {
      int a = k - Qt::Key_X;
      lock_ = lock_ == a ? -1 : a;
    } else if ((k >= Qt::Key_0 && k <= Qt::Key_9) || k == Qt::Key_Period || k == Qt::Key_Comma || k == Qt::Key_Minus) {
      typed_ += k == Qt::Key_Comma ? QString(".") : e->text();
    } else if (k == Qt::Key_Backspace) typed_.chop(1);
    else return true;
    live_ = modalResult();
    const char* nm = modal_ == 'g' ? "Mover" : modal_ == 'r' ? "Girar" : "Escalar";
    QString ax = lock_ >= 0 ? QString("eixo local %1%2").arg(QChar('X' + lock_)).arg(lock_ == 2 ? " (normal)" : "") : QString("livre");
    status(QString("%1 %2 %3  (X/Y/Z trava eixo · digite o valor · Enter confirma · Esc cancela)").arg(nm, ax, typed_.isEmpty() ? QString() : "= " + typed_));
    syncPanel();
    refresh();
    return true;
  }
  if (sel_ >= 0 && mods == Qt::NoModifier && (k == Qt::Key_G || k == Qt::Key_R || k == Qt::Key_S)) {
    modal_ = k == Qt::Key_G ? 'g' : k == Qt::Key_R ? 'r' : 's';
    lock_ = -1;
    typed_.clear();
    modalStart_ = modalCur_ = vp()->mapFromGlobal(QCursor::pos());
    beginLive();
    emit hintsChanged();
    status(QString(modal_ == 'g' ? "Mover encaixe" : modal_ == 'r' ? "Girar encaixe" : "Escalar encaixe") +
           " · mova o mouse · X/Y/Z trava o eixo local (Z = normal) · digite um valor · clique ou Enter confirma");
    return true;
  }
  if ((k == Qt::Key_Delete || k == Qt::Key_Backspace) && sel_ >= 0) { deleteSel(); return true; }
  if (k == Qt::Key_D && (mods & Qt::ShiftModifier) && sel_ >= 0) { duplicateSel(); return true; }
  if (k == Qt::Key_Return || k == Qt::Key_Enter) { apply(); return true; }
  if (k == Qt::Key_Escape && sel_ >= 0) { select(-1); return true; }
  return false;
}

// ------------------------------------------------------------------ desenho
void ConnectorTool::drawGL(Renderer& R) {
  size_t n = conns().size();
  if (ghostDirty_ || ghosts_.size() != n) {
    for (auto& g : ghosts_) R.release(g);
    ghosts_.assign(n, GpuMesh());
    for (size_t i = 0; i < n; ++i) R.upload(ghosts_[i], connObjMesh(cur(int(i))));
    ghostDirty_ = false;
  } else if (editing_ && sel_ >= 0 && sel_ < (int)n) {
    R.release(ghosts_[sel_]);
    ghosts_[sel_] = GpuMesh();
    R.upload(ghosts_[sel_], connObjMesh(live_));
  }
  for (size_t i = 0; i < ghosts_.size(); ++i) {
    bool s = int(i) == sel_, h = int(i) == hover_;
    QColor col = s ? theme::accent : h ? QColor("#ffc670") : QColor("#ffa63d");
    R.drawGhost(ghosts_[i], col, 0.22f, false);
    R.drawGhost(ghosts_[i], col, s ? 0.72f : 0.6f, true);
  }
}

void ConnectorTool::paint(QPainter& p) {
  for (int i = 0; i < (int)conns().size(); ++i) {
    ConnObj c = cur(i);
    QPointF s;
    if (!vp()->project(c.pos, s)) continue;
    bool hot = i == sel_ || i == hover_;
    p.setPen(QPen(QColor(12, 14, 18), 1.5));
    p.setBrush(i == sel_ ? theme::accent : QColor("#ffa63d"));
    p.drawEllipse(s, hot ? 6.0 : 4.5, hot ? 6.0 : 4.5);
    p.setPen(QColor(255, 255, 255, 200));
    QFont f = p.font();
    f.setPixelSize(11);
    f.setBold(true);
    p.setFont(f);
    p.drawText(s + QPointF(-14, -9), QString::number(i + 1));
  }
  if (sel_ >= 0 && sel_ < (int)conns().size()) {
    ConnObj c = cur(sel_);
    if (modal_) {
      QPointF ps;
      vp()->project(c.pos, ps);
      p.setPen(QPen(QColor(255, 255, 255, 120), 1, Qt::DashLine));
      p.drawLine(ps, modalCur_);
      if (lock_ >= 0) {
        static const QColor col[3] = {QColor("#ff5d6c"), QColor("#7ed56f"), QColor("#5b9bff")};
        float W = 4000 * vp()->pixelSize(start_.pos);
        QPointF s0, s1;
        vp()->project(start_.pos - start_.rot[lock_] * W, s0);
        vp()->project(start_.pos + start_.rot[lock_] * W, s1);
        p.setPen(QPen(col[lock_], 1.5));
        p.drawLine(s0, s1);
      }
    } else {
      if (!gizDrag_) updateGizmo();
      giz_.paint(p, vp());
    }
    // etiqueta de medidas
    QPointF s;
    if (vp()->project(c.pos + c.rot[2] * c.above, s)) {
      QString t = connLabel(c);
      QFont f = p.font();
      f.setPixelSize(12);
      f.setBold(false);
      p.setFont(f);
      QRectF r = p.fontMetrics().boundingRect(t).adjusted(-8, -4, 8, 4);
      r.moveCenter(s + QPointF(0, -26));
      p.setPen(QColor(52, 59, 73));
      p.setBrush(QColor(18, 20, 26, 230));
      p.drawRoundedRect(r, 7, 7);
      p.setPen(QColor("#e6e8ee"));
      p.drawText(r, Qt::AlignCenter, t);
    }
  }
}

// ------------------------------------------------------------------ painel
void ConnectorTool::fromFields() {
  if (!sizeX_) return;
  proto_.shape = ConnShape(shape_->index());
  proto_.sizeX = float(sizeX_->value());
  proto_.sizeY = propTgl_->isChecked() ? proto_.sizeX : float(sizeY_->value());
  proto_.above = float(above_->value());
  proto_.below = float(below_->value());
  proto_.taper = float(taper_->value());
}

void ConnectorTool::syncCombos() {
  if (!pinCombo_) return;
  for (auto [cb, id] : {std::pair{pinCombo_, pinId_}, std::pair{holeCombo_, holeId_}, std::pair{freeCombo_, freeId_}}) {
    QSignalBlocker b(cb);
    cb->clear();
    cb->addItem("— escolha a peça —", -1);
    for (int i = 0; i < doc()->count(); ++i) {
      const Part* P = doc()->part(i);
      QPixmap dot(12, 12);
      dot.fill(Qt::transparent);
      {
        QPainter pp(&dot);
        pp.setRenderHint(QPainter::Antialiasing);
        pp.setPen(Qt::NoPen);
        pp.setBrush(P->color);
        pp.drawEllipse(1, 1, 10, 10);
      }
      cb->addItem(QIcon(dot), P->name + (P->locked ? "  (bloqueada)" : P->visible ? "" : "  (oculta)"), P->id);
    }
    int idx = cb->findData(id);
    cb->setCurrentIndex(idx < 0 ? 0 : idx);
  }
  updateApplyInfo();
}

void ConnectorTool::updateApplyInfo() {
  if (!applyInfo_) return;
  int n = int(conns().size());
  bool pair = applyMode_->index() == 0;
  pairBox_->setVisible(pair);
  freeBox_->setVisible(!pair);
  QString msg;
  bool ok = n > 0;
  if (n == 0) msg = "Coloque ao menos um encaixe clicando numa face visível.";
  else if (pair) {
    int a = doc()->indexOf(pinId_), b = doc()->indexOf(holeId_);
    if (a < 0 || b < 0) { msg = "Escolha a peça do pino e a peça encaixada (ou selecione as duas na lista de peças)."; ok = false; }
    else if (a == b) { msg = "As duas peças precisam ser diferentes."; ok = false; }
    else if (looseTgl_->isChecked())
      msg = QString("Furo com folga de %1 mm em “%2” e “%3”; %4 pino(s) solto(s) viram peças novas.")
                .arg(clear_->value(), 0, 'f', 2).arg(doc()->part(a)->name, doc()->part(b)->name).arg(n);
    else
      msg = QString("“%1” recebe %2 pino(s) (união). “%3” recebe o furo com folga de %4 mm.")
                .arg(doc()->part(a)->name).arg(n).arg(doc()->part(b)->name).arg(clear_->value(), 0, 'f', 2);
  } else {
    int f = doc()->indexOf(freeId_);
    int op = freeOp_->index();
    if (op == 2) msg = QString("%1 encaixe(s) viram peças separadas (pinos soltos para imprimir).").arg(n);
    else if (f < 0) { msg = "Escolha a peça (ou selecione uma na lista de peças)."; ok = false; }
    else if (op == 0) msg = QString("%1 encaixe(s) serão unidos a “%2”.").arg(n).arg(doc()->part(f)->name);
    else msg = QString("%1 furo(s) em “%2” (folga %3 mm).").arg(n).arg(doc()->part(f)->name).arg(freeOff_->value(), 0, 'f', 2);
    freeCombo_->setEnabled(op != 2);
    freeOff_->setVisible(op == 1);
  }
  applyInfo_->setText(msg);
  applyBtn_->setEnabled(ok);
}

void ConnectorTool::syncPanel() {
  if (!list_) return;
  int n = int(conns().size());
  {
    QSignalBlocker b(list_);
    list_->clear();
    for (int i = 0; i < n; ++i) list_->addItem(QString("%1   %2").arg(i + 1).arg(connLabel(cur(i))));
    if (sel_ >= 0 && sel_ < n) list_->setCurrentRow(sel_);
    else list_->clearSelection();
  }
  list_->setVisible(n > 0);
  list_->setFixedHeight(std::clamp(n, 1, 5) * 30 + 6);
  info_->setText(n == 0 ? "Nenhum encaixe ainda. Clique numa face visível da peça (esconda a outra metade com o olho)."
                        : sel_ >= 0 ? QString("%1 encaixe(s) · editando o nº %2").arg(n).arg(sel_ + 1)
                                    : QString("%1 encaixe(s) · clique num para editar").arg(n));
  editBox_->setEnabled(sel_ >= 0);
  // campos: do selecionado (ou do modelo para os próximos)
  ConnObj c = sel_ >= 0 && sel_ < n ? cur(sel_) : proto_;
  shape_->setIndex(int(c.shape));
  sizeX_->setValue(c.sizeX);
  sizeY_->setValue(c.sizeY);
  above_->setValue(c.above);
  below_->setValue(c.below);
  taper_->setValue(c.taper);
  taper_->setVisible(c.shape == ConnShape::Cone);
  sizeY_->setEnabled(!propTgl_->isChecked());
  if (sel_ >= 0 && sel_ < n) {
    pos_->setValue(c.pos.x, c.pos.y, c.pos.z);
    float ex, ey, ez;
    glm::extractEulerAngleXYZ(mat4(c.rot), ex, ey, ez);
    rot_->setValue(glm::degrees(ex), glm::degrees(ey), glm::degrees(ez));
  }
  updateApplyInfo();
  refresh();
}

QWidget* ConnectorTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  connect(doc(), &Document::connectorsChanged, this, [this] {
    ghostDirty_ = true;
    if (sel_ >= (int)conns().size()) sel_ = -1;
    if (!syncing_) syncPanel();
    refresh();
  });

  // ---- lista
  auto* c0 = new Card("Encaixes", "connector");
  info_ = mutedLabel("");
  c0->body()->addWidget(info_);
  list_ = new QListWidget;
  list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  connect(list_, &QListWidget::currentRowChanged, this, [this](int r) { if (r != sel_) select(r); });
  c0->body()->addWidget(list_);
  auto* row = new QHBoxLayout;
  auto* dup = makeButton("Duplicar", "copy");
  dup->setToolTip("Duplicar o encaixe selecionado (Shift+D)");
  auto* del = makeButton("Excluir", "trash");
  del->setToolTip("Excluir o encaixe selecionado (Del)");
  auto* clr = makeButton("Limpar");
  clr->setToolTip("Remover todos os encaixes (Ctrl+Z desfaz)");
  connect(dup, &QPushButton::clicked, this, [this] { duplicateSel(); });
  connect(del, &QPushButton::clicked, this, [this] { deleteSel(); });
  connect(clr, &QPushButton::clicked, this, [this] {
    if (conns().empty()) return;
    doc()->begin("Limpar encaixes");
    doc()->setConnectors({});
    select(-1);
  });
  row->addWidget(dup);
  row->addWidget(del);
  row->addWidget(clr);
  c0->body()->addLayout(row);
  lay->addWidget(c0);

  // ---- formato e tamanho
  auto* c1 = new Card("Formato e tamanho", "settings");
  shape_ = new Segmented({"Cilindro", "Quadrado", "Hexág.", "Cônico", "Esfera"});
  shape_->setToolTip("Formato do encaixe (vale para o selecionado e para os próximos)");
  {  // 3 + 2 botões em grade: cabem por inteiro com qualquer fonte do sistema
    delete shape_->layout();
    auto* g = new QGridLayout(shape_);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(4);
    const char* full[] = {"Cilindro", "Quadrado", "Hexágono", "Cônico", "Esfera"};
    for (int i = 0; i < 5; ++i) {
      auto* b = shape_->button(i);
      b->setText(full[i]);
      b->setStyleSheet("QToolButton{border-radius:8px;}");
      b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
      if (i < 3) g->addWidget(b, 0, i * 2, 1, 2);
      else g->addWidget(b, 1, (i - 3) * 3, 1, 3);
    }
  }
  c1->body()->addWidget(shape_);
  auto* pre = new QHBoxLayout;
  pre->setSpacing(4);
  auto* preL = mutedLabel("Rápido:");
  pre->addWidget(preL);
  for (float d : {3.0f, 5.0f, 8.0f, 12.0f}) {
    auto* b = makeButton(QString("⌀%1").arg(d), {}, "chip");
    b->setToolTip(QString("Diâmetro %1 mm · %2 mm acima · %3 mm abaixo").arg(d).arg(d * 1.5).arg(d));
    connect(b, &QPushButton::clicked, this, [this, d] {
      auto set = [d](ConnObj& c) { c.sizeX = c.sizeY = d; c.above = d * 1.5f; c.below = d; };
      set(proto_);
      if (sel_ >= 0) editSel(set, "Tamanho do encaixe");
      else syncPanel();
    });
    pre->addWidget(b);
  }
  c1->body()->addLayout(pre);
  sizeX_ = new NumField("Diâmetro", 0.5, 300, proto_.sizeX, 2, "mm", 0.5);
  sizeX_->setToolTip("Diâmetro (cilindro/cônico/esfera) ou largura (quadrado/hexágono, entre faces)");
  propTgl_ = new Toggle("Seção proporcional (X = Y)", true);
  sizeY_ = new NumField("Largura Y", 0.5, 300, proto_.sizeY, 2, "mm", 0.5);
  above_ = new NumField("Acima da face", 0, 300, proto_.above, 2, "mm", 0.5);
  above_->setToolTip("Quanto o encaixe sai da superfície (entra na outra peça)");
  below_ = new NumField("Abaixo da face", 0, 300, proto_.below, 2, "mm", 0.5);
  below_->setToolTip("Quanto o encaixe afunda na peça clicada (ancoragem)");
  taper_ = new NumField("Topo do cônico", 0.1, 1, proto_.taper, 2, "×", 0.05);
  for (QWidget* w : std::initializer_list<QWidget*>{sizeX_, propTgl_, sizeY_, above_, below_, taper_}) c1->body()->addWidget(w);
  auto onField = [this] {
    fromFields();
    ConnObj p = proto_;
    if (sel_ >= 0) editSel([p](ConnObj& c) {
      c.shape = p.shape; c.sizeX = p.sizeX; c.sizeY = p.sizeY; c.above = p.above; c.below = p.below; c.taper = p.taper;
    }, "Editar medidas do encaixe");
    else syncPanel();
  };
  connect(shape_, &Segmented::changed, this, onField);
  connect(sizeX_, &NumField::changed, this, onField);
  connect(sizeY_, &NumField::changed, this, onField);
  connect(above_, &NumField::changed, this, onField);
  connect(below_, &NumField::changed, this, onField);
  connect(taper_, &NumField::changed, this, onField);
  connect(propTgl_, &Toggle::toggled, this, onField);
  lay->addWidget(c1);

  // ---- posição e rotação
  auto* c2 = new Card("Posição e rotação", "move");
  editBox_ = c2;
  gizMode_ = new Segmented({"Mover", "Girar", "Escalar"}, {"move", "rotate", "scale"});
  gizMode_->setToolTip("O que as alças do gizmo fazem (atalhos G, R, S)");
  connect(gizMode_, &Segmented::changed, this, [this](int) { refresh(); });
  c2->body()->addWidget(gizMode_);
  pos_ = new Vec3Field("Posição (mm)", -10000, 10000, 2, "mm", 0.5);
  rot_ = new Vec3Field("Rotação (°)", -360, 360, 1, "°", 5);
  connect(pos_, &Vec3Field::changed, this, [this] {
    vec3 p(pos_->x(), pos_->y(), pos_->z());
    editSel([p](ConnObj& c) { c.pos = p; }, "Posição do encaixe");
  });
  connect(rot_, &Vec3Field::changed, this, [this] {
    mat3 r = mat3(glm::eulerAngleXYZ(glm::radians(float(rot_->x())), glm::radians(float(rot_->y())), glm::radians(float(rot_->z()))));
    editSel([r](ConnObj& c) { c.rot = r; }, "Rotação do encaixe");
  });
  c2->body()->addWidget(pos_);
  c2->body()->addWidget(rot_);
  auto* g = new QGridLayout;
  g->setSpacing(6);
  auto* r90 = makeButton("Girar 90°", "rotate");
  r90->setToolTip("Gira em volta da normal (útil para quadrado/hexágono)");
  connect(r90, &QPushButton::clicked, this, [this] {
    editSel([](ConnObj& c) { c.rot = mat3(glm::rotate(mat4(1), glm::radians(90.0f), c.rot[2])) * c.rot; }, "Girar encaixe");
  });
  auto* flip = makeButton("Virar ↕");
  flip->setToolTip("Inverte o sentido (o lado de cima vira o de baixo)");
  connect(flip, &QPushButton::clicked, this, [this] {
    editSel([](ConnObj& c) { c.rot = mat3(glm::rotate(mat4(1), glm::radians(180.0f), c.rot[0])) * c.rot; std::swap(c.above, c.below); }, "Virar encaixe");
  });
  auto* norm = makeButton("Alinhar à face");
  norm->setToolTip("Volta a deixar o encaixe perpendicular à superfície embaixo dele");
  connect(norm, &QPushButton::clicked, this, [this] {
    if (sel_ < 0) return;
    ConnObj c = conns()[sel_];
    // raio ao longo da normal atual procura a superfície visível mais próxima
    Hit best;
    int bp = -1;
    for (int i = 0; i < doc()->count(); ++i) {
      if (!doc()->part(i)->visible) continue;
      doc()->ensureCaches(i);
      for (float s : {1.0f, -1.0f}) {
        Hit h;
        vec3 d = -c.rot[2] * s;
        if (doc()->part(i)->bvh->raycast(c.pos - d * 2.0f, d, h, 6.0f) && (bp < 0 || h.t < best.t)) { best = h; bp = i; }
      }
    }
    if (bp < 0) { toast("Não achei uma face visível perto do encaixe", 2); return; }
    vec3 n = doc()->part(bp)->mesh->faceNormal(best.tri);
    vec3 p = best.p;
    editSel([&](ConnObj& k) { k.rot = rotBetween(glm::normalize(k.rot[2]), n) * k.rot; k.pos = p; }, "Alinhar encaixe");
  });
  g->addWidget(r90, 0, 0);
  g->addWidget(flip, 0, 1);
  g->addWidget(norm, 1, 0, 1, 2);
  c2->body()->addLayout(g);
  lay->addWidget(c2);

  // ---- aplicar
  auto* c3 = new Card("Aplicar", "ok");
  applyMode_ = new Segmented({"Par de peças", "Livre (uma peça)"});
  applyMode_->setToolTip("Par: pino numa peça e furo com folga na outra. Livre: unir, furar ou criar peças separadas.");
  connect(applyMode_, &Segmented::changed, this, [this](int) { updateApplyInfo(); });
  c3->body()->addWidget(applyMode_);

  pairBox_ = new QWidget;
  auto* pv = new QVBoxLayout(pairBox_);
  pv->setContentsMargins(0, 4, 0, 0);
  pv->setSpacing(6);
  pv->addWidget(mutedLabel("Peça do pino (recebe o encaixe)"));
  pinCombo_ = new QComboBox;
  pv->addWidget(pinCombo_);
  pv->addWidget(mutedLabel("Peça encaixada (recebe o furo)"));
  holeCombo_ = new QComboBox;
  pv->addWidget(holeCombo_);
  auto* pr = new QHBoxLayout;
  auto* swap = makeButton("Trocar ↔");
  swap->setToolTip("Troca a peça do pino com a peça encaixada");
  connect(swap, &QPushButton::clicked, this, [this] { std::swap(pinId_, holeId_); syncCombos(); });
  auto* fromSel = makeButton("Usar seleção");
  fromSel->setToolTip("Selecione duas peças na lista (a 1ª = pino, a 2ª = encaixada) e clique aqui");
  connect(fromSel, &QPushButton::clicked, this, [this] {
    const auto& s = doc()->selection();
    if (s.size() != 2) { toast("Selecione exatamente duas peças na lista (Ctrl+clique): primeiro a do pino, depois a encaixada", 2); return; }
    selectionChanged();
  });
  pr->addWidget(swap);
  pr->addWidget(fromSel);
  pv->addLayout(pr);
  clear_ = new NumField("Folga", 0, 3, 0.2, 2, "mm", 0.05);
  clear_->setToolTip("Espaço entre pino e furo. 0,15–0,25 mm em FDM; 0,05–0,1 mm em resina.");
  connect(clear_, &NumField::changed, this, [this] { updateApplyInfo(); });
  pv->addWidget(clear_);
  looseTgl_ = new Toggle("Pino solto (furo nas duas peças)", false);
  looseTgl_->setToolTip("As duas peças recebem furo com folga e o pino vira uma peça separada para imprimir");
  connect(looseTgl_, &Toggle::toggled, this, [this] { updateApplyInfo(); });
  pv->addWidget(looseTgl_);
  c3->body()->addWidget(pairBox_);

  freeBox_ = new QWidget;
  auto* fv = new QVBoxLayout(freeBox_);
  fv->setContentsMargins(0, 4, 0, 0);
  fv->setSpacing(6);
  freeOp_ = new Segmented({"Unir", "Furo", "Peça separada"}, {"union", "subtract", "copy"});
  freeOp_->setToolTip("Unir: adiciona o encaixe à peça · Furo: subtrai · Peça separada: cada encaixe vira uma peça nova");
  connect(freeOp_, &Segmented::changed, this, [this](int) { updateApplyInfo(); });
  fv->addWidget(freeOp_);
  fv->addWidget(mutedLabel("Peça"));
  freeCombo_ = new QComboBox;
  fv->addWidget(freeCombo_);
  freeOff_ = new NumField("Folga do furo", 0, 3, 0.0, 2, "mm", 0.05);
  connect(freeOff_, &NumField::changed, this, [this] { updateApplyInfo(); });
  fv->addWidget(freeOff_);
  c3->body()->addWidget(freeBox_);

  for (auto [cb, which] : {std::pair{pinCombo_, 0}, std::pair{holeCombo_, 1}, std::pair{freeCombo_, 2}}) {
    connect(cb, &QComboBox::currentIndexChanged, this, [this, cb, which](int) {
      int id = cb->currentData().toInt();
      (which == 0 ? pinId_ : which == 1 ? holeId_ : freeId_) = id;
      updateApplyInfo();
    });
  }
  applyInfo_ = mutedLabel("");
  c3->body()->addWidget(applyInfo_);
  applyBtn_ = makeButton("Aplicar encaixes  (Enter)", "ok", "primary");
  connect(applyBtn_, &QPushButton::clicked, this, &ConnectorTool::apply);
  c3->body()->addWidget(applyBtn_);
  lay->addWidget(c3);
  lay->addStretch();
  syncCombos();
  syncPanel();
  return root;
}

// ------------------------------------------------------------------ aplicar
void ConnectorTool::apply() {
  if (editing_) commitLive("Editar encaixe");
  auto list = conns();
  if (list.empty()) { toast("Coloque ao menos um encaixe: clique numa face visível da peça", 2); return; }
  bool pair = applyMode_->index() == 0;
  if (pair) {
    int a = doc()->indexOf(pinId_), b = doc()->indexOf(holeId_);
    if (a < 0 || b < 0 || a == b) { toast("Escolha duas peças diferentes: a do pino e a encaixada (painel Aplicar)", 2); return; }
    if (doc()->part(a)->locked || doc()->part(b)->locked) { toast("Uma das peças está bloqueada — desbloqueie no painel Camadas (cadeado)", 2); return; }
    MeshPtr ma = doc()->part(a)->mesh, mb = doc()->part(b)->mesh;
    float cl = float(clear_->value());
    bool loose = looseTgl_->isChecked();
    int pid = pinId_, hid = holeId_;
    mw_->run<ConnApplyResult>("Aplicar encaixes", [ma, mb, list, cl, loose]() { return connApplyPair(*ma, *mb, list, cl, loose); },
                              [this, pid, hid, cl](ConnApplyResult& r, double secs) {
      int a = doc()->indexOf(pid), b = doc()->indexOf(hid);
      if (a < 0 || b < 0) return;
      if (!r.ok) { toast("Não foi possível aplicar: " + QString::fromStdString(r.error), 3); return; }
      doc()->begin("Aplicar encaixes");
      doc()->setMesh(a, std::move(r.a));
      doc()->setMesh(b, std::move(r.b));
      int k = 1;
      int after = pid;
      for (auto& d : r.loose) after = doc()->part(doc()->addPartAfter(std::move(d), QString("Pino solto %1").arg(k++), after))->id;
      doc()->setConnectors({});
      select(-1);
      toast(QString("Encaixes aplicados ✓ pino + furo com folga de %1 mm (%2 s)").arg(cl, 0, 'f', 2).arg(secs, 0, 'f', 2), 1);
    });
    return;
  }
  int op = freeOp_->index();
  if (op == 2) {
    doc()->begin("Encaixes como peças");
    int k = 1;
    std::vector<int> ns;
    for (auto& c : list) ns.push_back(doc()->addPart(connObjMesh(c), QString("Encaixe %1").arg(k++)));
    doc()->setConnectors({});
    doc()->selectOnly(ns);
    select(-1);
    toast(QString("%1 encaixe(s) viraram peças separadas ✓").arg(list.size()), 1);
    return;
  }
  int f = doc()->indexOf(freeId_);
  if (f < 0) { toast("Escolha a peça que recebe os encaixes (painel Aplicar)", 2); return; }
  if (doc()->part(f)->locked) { toast("Essa peça está bloqueada — desbloqueie no painel Camadas (cadeado)", 2); return; }
  MeshPtr m = doc()->part(f)->mesh;
  bool sub = op == 1;
  float off = float(freeOff_->value());
  int fid = freeId_;
  mw_->run<boolean::Result>(sub ? "Furar peça" : "Unir encaixes", [m, list, sub, off]() { return connApplyFree(*m, list, sub, off); },
                            [this, fid, sub](boolean::Result& r, double secs) {
    int f = doc()->indexOf(fid);
    if (f < 0) return;
    if (!r.ok) { toast("Não foi possível aplicar: " + QString::fromStdString(r.error), 3); return; }
    doc()->begin(sub ? "Furar com encaixes" : "Unir encaixes");
    doc()->setMesh(f, std::move(r.mesh));
    doc()->setConnectors({});
    select(-1);
    toast(QString(sub ? "Furo(s) feito(s) ✓ (%1 s)" : "Encaixe(s) unido(s) à peça ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
  });
}
