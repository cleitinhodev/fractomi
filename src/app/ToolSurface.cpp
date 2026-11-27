#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/Subdivide.h"

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

// =====================================================================================  CONTORNO
QString ContourTool::onboarding() const {
  return "<b>Pontos:</b> clique sobre a peça para criar pontos; o traço segue a superfície.<br>"
         "<b>Laço livre:</b> segure e desenhe em volta da parte (ex.: o braço).<br>"
         "Feche clicando no <b>primeiro ponto</b> (ou Enter). Arraste pontos para editar, "
         "<b>botão direito</b> num ponto apaga. Só corta com o contorno <b>fechado</b>.";
}
QList<MouseHint> ContourTool::hints() const {
  if (closed_) return {{"LMB", "Arrastar ponto / inserir no traço"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Cortar"}, {"Esc", "Limpar"}};
  if (lasso_) return {{"LMB", "Desenhar laço (segure)"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fechar"}, {"Esc", "Limpar"}};
  return {{"LMB", "Adicionar / arrastar ponto"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fechar contorno"}, {"Backspace", "Desfazer ponto"}};
}

void ContourTool::activate() { updateUi(); }
void ContourTool::deactivate() {}

void ContourTool::clear() {
  pts_.clear();
  segs_.clear();
  segOk_.clear();
  closed_ = false;
  partId_ = -1;
  mesh_.reset();
  sc_.reset();
  dragPt_ = hoverPt_ = hoverSeg_ = -1;
  updateUi();
  refresh();
}

void ContourTool::docChanged() {
  if (partId_ < 0) return;
  int i = doc()->indexOf(partId_);
  if (i < 0 || doc()->part(i)->mesh != mesh_) clear();
}

bool ContourTool::hitPart(const QPointF& p, Pt& out, bool) {
  PickHit h = vp()->pickAt(p);
  if (!h.ok()) return false;
  const Part* part = doc()->part(h.part);
  if (partId_ < 0 || pts_.empty()) {
    partId_ = part->id;
    mesh_ = part->mesh;
    sc_ = std::make_unique<SurfaceCut>(*mesh_);
    doc()->select(h.part);
  } else if (part->id != partId_) {
    status("Todos os pontos precisam estar na mesma peça");
    return false;
  }
  out.p = h.hit.p;
  out.tri = h.hit.tri;
  return true;
}

void ContourTool::retrace() {
  size_t n = pts_.size();
  size_t ns = n < 2 ? 0 : (closed_ ? n : n - 1);
  segs_.assign(ns, {});
  segOk_.assign(ns, true);
  if (!sc_) return;
  for (size_t i = 0; i < ns; ++i) {
    const Pt &a = pts_[i], &b = pts_[(i + 1) % n];
    auto tr = sc_->trace({a.p, b.p}, {a.tri, b.tri}, false);
    auto& s = segs_[i];
    s.push_back(a.p);
    if (tr.ok) for (auto& nd : tr.nodes) s.push_back(nd.p);
    else segOk_[i] = false;
    s.push_back(b.p);
  }
}

int ContourTool::pointAt(const QPointF& p) const {
  int best = -1;
  double bd = 10;
  for (size_t i = 0; i < pts_.size(); ++i) {
    QPointF s;
    if (!vp()->project(pts_[i].p, s)) continue;
    double d = std::hypot(s.x() - p.x(), s.y() - p.y());
    if (d < bd) { bd = d; best = int(i); }
  }
  return best;
}

int ContourTool::segmentAt(const QPointF& p, vec3* where) const {
  double bd = 7;
  int best = -1;
  for (size_t i = 0; i < segs_.size(); ++i) {
    for (size_t k = 0; k + 1 < segs_[i].size(); ++k) {
      QPointF a, b;
      if (!vp()->project(segs_[i][k], a) || !vp()->project(segs_[i][k + 1], b)) continue;
      QPointF ab = b - a, ap = p - a;
      double l2 = QPointF::dotProduct(ab, ab);
      double t = l2 > 0 ? std::clamp(QPointF::dotProduct(ap, ab) / l2, 0.0, 1.0) : 0;
      QPointF q = a + ab * t;
      double d = std::hypot(q.x() - p.x(), q.y() - p.y());
      if (d < bd) {
        bd = d;
        best = int(i);
        if (where) *where = glm::mix(segs_[i][k], segs_[i][k + 1], float(t));
      }
    }
  }
  return best;
}

void ContourTool::closeLoop() {
  if (closed_) return;
  if (pts_.size() < 3) { toast("Coloque pelo menos 3 pontos antes de fechar", 2); return; }
  closed_ = true;
  retrace();
  updateUi();
  emit hintsChanged();
  toast("Contorno fechado ✓ — clique em Cortar (Enter)", 1);
  refresh();
}

bool ContourTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  QPointF pos = e->position();
  int pi = pointAt(pos);
  if (pi >= 0) {
    if (pi == 0 && !closed_ && pts_.size() >= 3 && !lasso_) { closeLoop(); return true; }
    dragPt_ = pi;
    return true;
  }
  if (lasso_ && !closed_ && pts_.empty()) {
    Pt p;
    if (!hitPart(pos, p, true)) return false;
    pts_.push_back(p);
    drawing_ = true;
    lastLassoPx_ = pos;
    retrace();
    return true;
  }
  vec3 w;
  int si = segmentAt(pos, &w);
  if (si >= 0 && (closed_ || si + 1 < (int)pts_.size() - 0)) {
    Pt p;
    if (hitPart(pos, p, false)) {
      pts_.insert(pts_.begin() + si + 1, p);
      dragPt_ = si + 1;
      retrace();
      updateUi();
      return true;
    }
  }
  if (closed_) { status("Contorno fechado: arraste os pontos, clique no traço para inserir, ou Esc para recomeçar"); return true; }
  if (lasso_ && !pts_.empty()) { status("Laço aberto: Enter fecha ou Esc recomeça"); return true; }
  Pt p;
  if (!hitPart(pos, p, true)) return false;
  pts_.push_back(p);
  retrace();
  updateUi();
  return true;
}

bool ContourTool::move(QMouseEvent* e) {
  QPointF pos = e->position();
  if (dragPt_ >= 0) {
    Pt p;
    if (hitPart(pos, p, false)) { pts_[dragPt_] = p; retrace(); }
    return true;
  }
  if (drawing_) {
    if (std::hypot(pos.x() - lastLassoPx_.x(), pos.y() - lastLassoPx_.y()) >= 11) {
      Pt p;
      if (hitPart(pos, p, false)) {
        pts_.push_back(p);
        lastLassoPx_ = pos;
        retrace();
        updateUi();
      }
    }
    return true;
  }
  int hp = pointAt(pos);
  int hs = hp >= 0 ? -1 : segmentAt(pos, nullptr);
  bool ch = hp != hoverPt_ || hs != hoverSeg_;
  hoverPt_ = hp;
  hoverSeg_ = hs;
  return ch;
}

bool ContourTool::release(QMouseEvent* e) {
  if (dragPt_ >= 0) { dragPt_ = -1; return true; }
  if (drawing_) {
    drawing_ = false;
    if (pts_.size() >= 3) {
      QPointF a, b;
      vp()->project(pts_.front().p, a);
      b = e->position();
      if (std::hypot(a.x() - b.x(), a.y() - b.y()) < 40) closeLoop();
      else status("Laço aberto: termine perto do início, ou pressione Enter para fechar");
    }
    updateUi();
    return true;
  }
  return false;
}

bool ContourTool::rightClick(QMouseEvent* e) {
  int pi = pointAt(e->position());
  if (pi < 0) return false;
  pts_.erase(pts_.begin() + pi);
  if (pts_.size() < 3) closed_ = false;
  if (pts_.empty()) clear();
  retrace();
  updateUi();
  return true;
}

bool ContourTool::key(QKeyEvent* e) {
  switch (e->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
      if (!closed_) closeLoop(); else apply();
      return true;
    case Qt::Key_Backspace:
      if (!pts_.empty()) { pts_.pop_back(); if (pts_.size() < 3) closed_ = false; retrace(); updateUi(); }
      return true;
    case Qt::Key_Escape: clear(); return true;
    case Qt::Key_Delete:
      if (hoverPt_ >= 0 && hoverPt_ < (int)pts_.size()) { pts_.erase(pts_.begin() + hoverPt_); hoverPt_ = -1; if (pts_.size() < 3) closed_ = false; retrace(); updateUi(); }
      return true;
  }
  return false;
}

void ContourTool::drawGL(Renderer& R) {
  if (pts_.empty()) return;
  QColor ok = closed_ ? QColor("#5bd1ff") : QColor("#ffb04a");
  for (size_t i = 0; i < segs_.size(); ++i) R.polyline(segs_[i], segOk_[i] ? ok : QColor("#ff5d6c"), (int)i == hoverSeg_ ? 4.5f : 3.0f);
  R.flushLines(false, 0.28f, true);
  R.flushLines(true, 1.0f);
}

void ContourTool::paint(QPainter& p) {
  for (size_t i = 0; i < pts_.size(); ++i) {
    QPointF s;
    if (!vp()->project(pts_[i].p, s)) continue;
    bool hot = (int)i == hoverPt_ || (int)i == dragPt_;
    bool first = i == 0 && !closed_ && pts_.size() >= 3;
    if (first) {
      p.setPen(QPen(QColor("#5bd1ff"), 2));
      p.setBrush(Qt::NoBrush);
      p.drawEllipse(s, hot ? 11 : 9, hot ? 11 : 9);
      if (hot && !lasso_) {
        p.setPen(QColor("#bfefff"));
        p.drawText(s + QPointF(14, -10), "Clique para fechar");
      }
    }
    if (lasso_ && pts_.size() > 30 && !hot && i % 4) continue;
    p.setPen(QPen(QColor(12, 14, 18), 1.5));
    p.setBrush(hot ? theme::accent : QColor("#f4f6fa"));
    double r = hot ? 6.5 : (lasso_ ? 3.5 : 5);
    p.drawEllipse(s, r, r);
  }
}

void ContourTool::updateUi() {
  QString st;
  if (pts_.empty()) st = "Nenhum ponto. Clique sobre a peça para começar.";
  else st = QString("%1 ponto(s) · %2").arg(pts_.size()).arg(closed_ ? "<span style='color:#5bd1ff'>fechado ✓</span>"
                                                                       : "<span style='color:#ffb04a'>aberto</span>");
  int i = doc()->indexOf(partId_);
  if (i >= 0) st += "<br>Peça: <b>" + doc()->part(i)->name.toHtmlEscaped() + "</b>";
  if (info_) info_->setText(st);
  if (closeBtn_) closeBtn_->setEnabled(!closed_ && pts_.size() >= 3);
  if (cutBtn_) cutBtn_->setEnabled(closed_);
  emit hintsChanged();
}

QWidget* ContourTool::bottomBar() {
  if (bar_) return bar_;
  bar_ = new QFrame;
  bar_->setObjectName("hintCard");
  auto* h = new QHBoxLayout(bar_);
  h->setContentsMargins(10, 8, 10, 8);
  h->setSpacing(8);
  auto* seg = new Segmented({"Pontos", "Laço livre"}, {"point", "lasso"});
  seg->setIndex(lasso_ ? 1 : 0);
  connect(seg, &Segmented::changed, this, [this](int i) {
    lasso_ = i == 1;
    if (modeSeg_) modeSeg_->setIndex(i);
    emit hintsChanged();
  });
  h->addWidget(seg);
  auto* c = makeButton("Fechar", "ok");
  connect(c, &QPushButton::clicked, this, &ContourTool::closeLoop);
  auto* u = makeButton("Desfazer ponto", "undo");
  connect(u, &QPushButton::clicked, this, [this] { QKeyEvent ev(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier); key(&ev); refresh(); });
  auto* l = makeButton("Limpar", "trash");
  connect(l, &QPushButton::clicked, this, &ContourTool::clear);
  auto* x = makeButton("Cortar", "scissors", "primary");
  connect(x, &QPushButton::clicked, this, &ContourTool::apply);
  closeBtn_ = c;
  cutBtn_ = x;
  for (auto* b : {c, u, l, x}) h->addWidget(b);
  connect(this, &ContourTool::hintsChanged, seg, [this, seg] { seg->setIndex(lasso_ ? 1 : 0); });
  updateUi();
  return bar_;
}

QWidget* ContourTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Contorno na superfície", "contour");
  modeSeg_ = new Segmented({"Pontos", "Laço livre"}, {"point", "lasso"});
  connect(modeSeg_, &Segmented::changed, this, [this](int i) { lasso_ = i == 1; emit hintsChanged(); });
  c0->body()->addWidget(modeSeg_);
  info_ = mutedLabel("");
  info_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(info_);
  c0->body()->addWidget(mutedLabel("O traço segue a superfície entre os pontos. Para separar um braço, faça o contorno "
                                   "dando a volta completa nele. Para recortar uma área (ex.: um emblema), contorne a área."));
  lay->addWidget(c0);
  auto* c1 = new Card("Corte", "scissors");
  c1->body()->addWidget(mutedLabel("As duas partes recebem a mesma tampa: fecham perfeitamente e encaixam uma na outra."));
  auto* x = makeButton("Cortar pelo contorno  (Enter)", "scissors", "primary");
  connect(x, &QPushButton::clicked, this, &ContourTool::apply);
  auto* l = makeButton("Limpar contorno  (Esc)", "trash");
  connect(l, &QPushButton::clicked, this, &ContourTool::clear);
  c1->body()->addWidget(x);
  c1->body()->addWidget(l);
  lay->addWidget(c1);
  lay->addStretch();
  updateUi();
  return root;
}

void ContourTool::apply() {
  if (!closed_) { toast("Feche o contorno antes de cortar (clique no primeiro ponto ou Enter)", 2); return; }
  int i = doc()->indexOf(partId_);
  if (i < 0) return;
  std::vector<vec3> P;
  for (auto& p : pts_) P.push_back(p.p);
  MeshPtr m = mesh_;
  int id = partId_;
  mw_->run<SurfaceCut::Cut>("Corte por contorno", [m, P]() { return surfaceLoopCut(*m, P); }, [this, id](SurfaceCut::Cut& r, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0) return;
    if (!r.ok) { toast("Não foi possível cortar: " + QString::fromStdString(r.error), 3); return; }
    QString nm = doc()->part(i)->name;
    mw_->replaceWith(i, {{std::move(r.rest), nm}, {std::move(r.piece), nm + " recorte"}}, "Corte por contorno");
    clear();
    toast(QString("Recorte feito: peças fechadas e com encaixe perfeito ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
  });
}

// =====================================================================================  PINCEL
QString BrushTool::onboarding() const {
  return "<b>Pinte</b> a parte que quer separar (laranja). Pinte a parte inteira (ex.: todo o braço) ou "
         "um anel em volta dela.<br><b>Ctrl</b> apaga · <b>Ctrl+roda</b> ou <b>[ ]</b> muda o tamanho.<br>"
         "Depois clique em <b>Cortar região</b>. A malha é refinada automaticamente sob o pincel.";
}
QList<MouseHint> BrushTool::hints() const {
  return {{"LMB", "Pintar"}, {"Ctrl+LMB", "Apagar"}, {"Ctrl+Roda", "Tamanho do pincel"}, {"Enter", "Cortar região"}};
}

void BrushTool::activate() {
  int a = doc()->active();
  if (a >= 0) ensureSession(a);
}
void BrushTool::deactivate() { cursorOn_ = false; }

void BrushTool::clear() {
  std::fill(mask_.begin(), mask_.end(), 0.0f);
  maskDirty_ = true;
  if (info_) info_->setText("Nada pintado ainda.");
  refresh();
}

void BrushTool::docChanged() {
  if (partId_ < 0) return;
  int i = doc()->indexOf(partId_);
  if (i < 0 || doc()->part(i)->version != partVer_) {
    partId_ = -1;
    sm_.reset();
    mask_.clear();
    gpu_.verts = 0;
  }
}

bool BrushTool::ensureSession(int i) {
  const Part* p = doc()->part(i);
  if (!p) return false;
  float ml = radius_ / 2.5f;
  bool fresh = p->id != partId_ || p->version != partVer_ || !sm_;
  if (fresh) {
    sm_ = std::make_shared<Mesh>(*p->mesh);
    mask_.assign(sm_->V.size(), 0.0f);
    partId_ = p->id;
    partVer_ = p->version;
    maxEdge_ = maxEdge(*sm_);
    meshDirty_ = true;
  }
  if (maxEdge_ > ml * 1.6f && sm_->triCount() < 2500000) {
    // refina a malha para o pincel "acompanhar" o formato (só onde as arestas são longas)
    size_t before = sm_->triCount();
    Mesh r = refineUniform(*sm_, ml, 3000000);
    if (r.triCount() != before) {
      size_t nv0 = sm_->V.size();
      *sm_ = std::move(r);
      mask_.resize(sm_->V.size(), 0.0f);
      (void)nv0;
      meshDirty_ = true;
      status(QString("Malha refinada para o pincel: %1 triângulos").arg(sm_->triCount()));
    }
    maxEdge_ = maxEdge(*sm_);
    fresh = true;
  }
  if (fresh || !bvh_) {
    bvh_ = std::make_shared<Bvh>();
    bvh_->build(sm_);
    grid_.build(sm_->V, std::max(radius_, 0.5f));
    buildAdjacency();
  }
  return true;
}

bool BrushTool::rayHit(const QPointF& p, Hit& h) {
  if (!bvh_) return false;
  vec3 o, d;
  vp()->ray(p, o, d);
  return bvh_->raycast(o, d, h);
}

void BrushTool::buildAdjacency() {
  const Mesh& m = *sm_;
  size_t nv = m.V.size();
  adjOff_.assign(nv + 1, 0);
  size_t nt = m.triCount();
  for (size_t t = 0; t < nt; ++t) for (int k = 0; k < 3; ++k) adjOff_[m.F[3 * t + k] + 1] += 2;
  for (size_t i = 0; i < nv; ++i) adjOff_[i + 1] += adjOff_[i];
  adj_.resize(adjOff_[nv]);
  std::vector<uint32_t> fill(adjOff_.begin(), adjOff_.end() - 1);
  for (size_t t = 0; t < nt; ++t)
    for (int k = 0; k < 3; ++k) {
      const uint32_t* f = &m.F[3 * t];
      uint32_t a = f[k];
      adj_[fill[a]++] = f[(k + 1) % 3];
      adj_[fill[a]++] = f[(k + 2) % 3];
    }
  stamp_.assign(nv, 0);
  stampId_ = 0;
}

// Pinta os vértices dentro do raio que estão ligados pela superfície ao ponto tocado
// (não "vaza" para partes vizinhas, ex.: do peito para o braço)
void BrushTool::dab(const vec3& c, uint32_t tri) {
  if (!sm_ || tri >= sm_->triCount()) return;
  if (stamp_.size() != sm_->V.size()) buildAdjacency();
  if (++stampId_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0); stampId_ = 1; }
  float r2 = radius_ * radius_;
  bool er = erase_;
  std::vector<uint32_t> stack;
  for (int k = 0; k < 3; ++k) {
    uint32_t v = sm_->F[3 * size_t(tri) + k];
    stamp_[v] = stampId_;
    stack.push_back(v);
  }
  const auto& V = sm_->V;
  while (!stack.empty()) {
    uint32_t v = stack.back();
    stack.pop_back();
    vec3 d = V[v] - c;
    if (glm::dot(d, d) <= r2) mask_[v] = er ? 0.0f : 1.0f;
    else if (glm::dot(d, d) > r2 * 2.25f) continue;  // não propaga longe demais
    for (uint32_t k = adjOff_[v]; k < adjOff_[v + 1]; ++k) {
      uint32_t w = adj_[k];
      if (stamp_[w] == stampId_) continue;
      stamp_[w] = stampId_;
      vec3 dw = V[w] - c;
      if (glm::dot(dw, dw) <= r2 * 2.25f) stack.push_back(w);
    }
  }
  maskDirty_ = true;
}

size_t BrushTool::paintedCount() const {
  size_t n = 0;
  for (float m : mask_) n += m > 0.5f;
  return n;
}

bool BrushTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  if (!ph.ok() && !sm_) return false;
  if (ph.ok()) {
    const Part* p = doc()->part(ph.part);
    if (p->id != partId_) { doc()->select(ph.part); ensureSession(ph.part); }
    else ensureSession(ph.part);
  }
  Hit h;
  if (!rayHit(e->position(), h)) return false;
  erase_ = e->modifiers() & Qt::ControlModifier;
  painting_ = true;
  dab(h.p, h.tri);
  cursorW_ = h.p;
  lastPx_ = e->position();
  return true;
}

bool BrushTool::move(QMouseEvent* e) {
  cursor_ = e->position();
  Hit h;
  bool hit = rayHit(cursor_, h);
  if (!hit && !painting_) {
    PickHit ph = vp()->pickAt(cursor_);
    cursorOn_ = ph.ok();
    if (ph.ok()) { cursorW_ = ph.hit.p; cursorPx_ = radius_ / vp()->pixelSize(cursorW_); }
    return true;
  }
  cursorOn_ = hit;
  if (hit) {
    vec3 prev = cursorW_;
    cursorW_ = h.p;
    cursorPx_ = radius_ / vp()->pixelSize(cursorW_);
    if (painting_) {
      // interpola na tela para traços contínuos (cada passo acha o triângulo sob o cursor)
      (void)prev;
      QPointF a = lastPx_, b = cursor_;
      float L = float(std::hypot(b.x() - a.x(), b.y() - a.y()));
      int n = std::clamp(int(L / std::max(2.0f, cursorPx_ * 0.3f)), 1, 64);
      for (int k = 1; k <= n; ++k) {
        Hit hk;
        if (k == n) dab(h.p, h.tri);
        else if (rayHit(a + (b - a) * (double(k) / n), hk)) dab(hk.p, hk.tri);
      }
      lastPx_ = cursor_;
    }
  }
  return true;
}

bool BrushTool::release(QMouseEvent*) {
  if (!painting_) return false;
  painting_ = false;
  size_t n = paintedCount();
  if (info_) info_->setText(n ? QString("%1 vértices pintados").arg(n) : "Nada pintado ainda.");
  return true;
}

bool BrushTool::wheel(QWheelEvent* e) {
  if (!(e->modifiers() & Qt::ControlModifier)) return false;
  float f = e->angleDelta().y() > 0 ? 1.12f : 1 / 1.12f;
  radius_ = std::clamp(radius_ * f, 0.2f, 500.0f);
  if (rad_) rad_->setValue(radius_);
  if (sm_) grid_.build(sm_->V, std::max(radius_, 0.5f));
  cursorPx_ = radius_ / vp()->pixelSize(cursorW_);
  return true;
}

bool BrushTool::key(QKeyEvent* e) {
  if (e->key() == Qt::Key_BracketLeft || e->key() == Qt::Key_BracketRight) {
    radius_ = std::clamp(radius_ * (e->key() == Qt::Key_BracketRight ? 1.15f : 1 / 1.15f), 0.2f, 500.0f);
    if (rad_) rad_->setValue(radius_);
    if (sm_) grid_.build(sm_->V, std::max(radius_, 0.5f));
    return true;
  }
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { apply(); return true; }
  if (e->key() == Qt::Key_Escape) { clear(); return true; }
  return false;
}

void BrushTool::drawGL(Renderer& R) {
  if (!sm_) return;
  if (meshDirty_) { R.upload(gpu_, *sm_); meshDirty_ = false; maskDirty_ = true; }
  if (maskDirty_) { R.uploadMask(gpu_, *sm_, mask_); maskDirty_ = false; }
}

const GpuMesh* BrushTool::overrideGpu(int i) {
  const Part* p = doc()->part(i);
  if (!sm_ || !p || p->id != partId_ || !gpu_.verts) return nullptr;
  return &gpu_;
}

void BrushTool::paint(QPainter& p) {
  if (!cursorOn_) return;
  QPointF s;
  if (!vp()->project(cursorW_, s)) return;
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(QColor(0, 0, 0, 120), 3));
  p.drawEllipse(s, cursorPx_, cursorPx_);
  p.setPen(QPen(erase_ && painting_ ? QColor("#ff5d6c") : QColor("#ffffff"), 1.5));
  p.drawEllipse(s, cursorPx_, cursorPx_);
}

QWidget* BrushTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Pincel de recorte", "brush");
  rad_ = new SliderField("Raio do pincel", 0.5, 60, radius_, 1, "mm");
  connect(rad_, &SliderField::changed, this, [this](double v) {
    radius_ = float(v);
    if (sm_) grid_.build(sm_->V, std::max(radius_, 0.5f));
  });
  c0->body()->addWidget(rad_);
  info_ = mutedLabel("Nada pintado ainda.");
  c0->body()->addWidget(info_);
  c0->body()->addWidget(mutedLabel("Pintou demais? Segure Ctrl para apagar. Buracos dentro da área pintada são preenchidos automaticamente."));
  lay->addWidget(c0);
  auto* c1 = new Card("Corte", "scissors");
  auto* x = makeButton("Cortar região pintada  (Enter)", "scissors", "primary");
  connect(x, &QPushButton::clicked, this, &BrushTool::apply);
  auto* l = makeButton("Limpar pintura  (Esc)", "trash");
  connect(l, &QPushButton::clicked, this, &BrushTool::clear);
  c1->body()->addWidget(x);
  c1->body()->addWidget(l);
  lay->addWidget(c1);
  lay->addStretch();
  return root;
}

void BrushTool::apply() {
  int i = doc()->indexOf(partId_);
  if (i < 0 || !sm_) { toast("Pinte uma região sobre a peça primeiro", 2); return; }
  size_t n = paintedCount();
  if (!n) { toast("Pinte uma região sobre a peça primeiro", 2); return; }
  std::vector<uint8_t> sel(mask_.size());
  for (size_t k = 0; k < mask_.size(); ++k) sel[k] = mask_[k] > 0.5f;
  auto m = std::make_shared<const Mesh>(*sm_);
  int id = partId_;
  mw_->run<SurfaceCut::Cut>("Corte por pincel", [m, sel]() { return brushRegionCut(*m, sel); }, [this, id](SurfaceCut::Cut& r, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0) return;
    if (!r.ok) { toast("Não foi possível cortar: " + QString::fromStdString(r.error), 3); return; }
    QString nm = doc()->part(i)->name;
    partId_ = -1;
    sm_.reset();
    mask_.clear();
    mw_->replaceWith(i, {{std::move(r.rest), nm}, {std::move(r.piece), nm + " recorte"}}, "Corte por pincel");
    if (info_) info_->setText("Nada pintado ainda.");
    toast(QString("Região separada: as duas peças estão fechadas ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
  });
}
