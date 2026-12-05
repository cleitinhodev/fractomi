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
