#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/Parallel.h"
#include "core/Subdivide.h"

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

// =====================================================================================  ESCULPIR
static const char* kBrushNames[6] = {"Desenhar", "Inflar", "Suavizar", "Achatar", "Puxar", "Beliscar"};

QString SculptTool::onboarding() const {
  return "<b>Arraste</b> sobre a peça para esculpir. <b>Ctrl</b> inverte (cava), <b>Shift</b> suaviza.<br>"
         "<b>Ctrl+roda</b> ou <b>[ ]</b> muda o raio, <b>Shift+roda</b> a força. Teclas <b>1–6</b> trocam o pincel.<br>"
         "A malha ganha detalhe automaticamente onde você esculpe. Cada traço pode ser desfeito (Ctrl+Z).";
}
QList<MouseHint> SculptTool::hints() const {
  return {{"LMB", QString("Esculpir (%1)").arg(kBrushNames[int(brush_)])}, {"Ctrl+LMB", "Inverter"}, {"Shift+LMB", "Suavizar"},
          {"Ctrl+Roda", "Raio"}, {"Shift+Roda", "Força"}};
}

void SculptTool::activate() {
  int a = doc()->active();
  if (a >= 0) ensureSession(a);
}
void SculptTool::deactivate() { cursorOn_ = false; }

void SculptTool::docChanged() {
  if (committing_ || partId_ < 0) return;
  int i = doc()->indexOf(partId_);
  if (i < 0 || doc()->part(i)->version != partVer_) { partId_ = -1; gpu_.verts = 0; bvh_.reset(); }
}

bool SculptTool::ensureSession(int i) {
  const Part* p = doc()->part(i);
  if (!p) return false;
  if (p->id == partId_ && p->version == partVer_ && bvh_) return true;
  S_.begin(*p->mesh, radius_);
  partId_ = p->id;
  partVer_ = p->version;
  bvh_ = std::make_shared<Bvh>();
  bvh_->build(MeshPtr(MeshPtr(), &S_.mesh()));
  fullDirty_ = true;
  return true;
}

bool SculptTool::rayHit(const QPointF& p, Hit& h) {
  if (!bvh_) return false;
  vec3 o, d;
  vp()->ray(p, o, d);
  return bvh_->raycast(o, d, h);
}

void SculptTool::collectDirty(const AABB& box) {
  if (!box.valid()) return;
  AABB b = box;
  b.add(box.lo - vec3(radius_));
  b.add(box.hi + vec3(radius_));
  const Mesh& m = S_.mesh();
  size_t nt = m.triCount();
  std::vector<std::vector<uint32_t>> parts(hwThreads());
  std::atomic<unsigned> slot{0};
  parallelFor(nt, [&](size_t s, size_t e) {
    auto& out = parts[slot++ % parts.size()];
    for (size_t t = s; t < e; ++t) {
      for (int k = 0; k < 3; ++k) {
        const vec3& v = m.V[m.F[3 * t + k]];
        if (v.x >= b.lo.x && v.y >= b.lo.y && v.z >= b.lo.z && v.x <= b.hi.x && v.y <= b.hi.y && v.z <= b.hi.z) { out.push_back(uint32_t(t)); break; }
      }
    }
  }, 65536);
  for (auto& p : parts) dirtyTris_.insert(dirtyTris_.end(), p.begin(), p.end());
}

void SculptTool::doDab(const QPointF& p, bool first) {
  Hit h;
  if (!rayHit(p, h)) return;
  SculptBrush b = smoothMod_ ? SculptBrush::Smooth : brush_;
  if (first) {
    S_.strokeBegin(h.p, radius_, sym_);
    if (S_.changedTopology()) {
      S_.clearTopologyFlag();
      bvh_ = std::make_shared<Bvh>();
      bvh_->build(MeshPtr(MeshPtr(), &S_.mesh()));
      fullDirty_ = true;
      if (!rayHit(p, h)) return;
    }
  }
  vec3 n = h.n;
  if (glm::dot(n, vp()->cam.forward()) > 0) n = -n;
  AABB box = S_.dab(b, h.p, n, radius_, strength_, invertMod_, sym_);
  collectDirty(box);
  anyChange_ = true;
  lastDab_ = p;
}

bool SculptTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  if (ph.ok()) {
    if (doc()->part(ph.part)->id != partId_) doc()->select(ph.part);
    ensureSession(ph.part);
  }
  Hit h;
  if (!rayHit(e->position(), h)) return false;
  invertMod_ = e->modifiers() & Qt::ControlModifier;
  smoothMod_ = e->modifiers() & Qt::ShiftModifier;
  stroking_ = true;
  anyChange_ = false;
  if (brush_ == SculptBrush::Grab && !smoothMod_) {
    S_.strokeBegin(h.p, radius_, sym_);
    if (S_.changedTopology()) { S_.clearTopologyFlag(); fullDirty_ = true; }
    grabStart_ = h.p;
  } else doDab(e->position(), true);
  return true;
}

bool SculptTool::move(QMouseEvent* e) {
  cursor_ = e->position();
  Hit h;
  bool hit = rayHit(cursor_, h);
  if (!hit && !stroking_) {
    PickHit ph = vp()->pickAt(cursor_);
    cursorOn_ = ph.ok();
    if (ph.ok()) { cursorW_ = ph.hit.p; cursorN_ = ph.hit.n; cursorPx_ = radius_ / vp()->pixelSize(cursorW_); }
    return true;
  }
  cursorOn_ = hit || stroking_;
  if (hit) { cursorW_ = h.p; cursorPx_ = radius_ / vp()->pixelSize(cursorW_); }
  if (!stroking_) return true;
  if (brush_ == SculptBrush::Grab && !smoothMod_) {
    vec3 ro, rd;
    vp()->ray(cursor_, ro, rd);
    vec3 n = -vp()->cam.forward();
    float den = glm::dot(n, rd);
    if (std::abs(den) > 1e-6f) {
      vec3 q = ro + rd * (glm::dot(grabStart_ - ro, n) / den);
      collectDirty(S_.grab(q - grabStart_, sym_));
      anyChange_ = true;
    }
    return true;
  }
  float spacing = std::max(2.0f, cursorPx_ * 0.22f);
  QPointF d = cursor_ - lastDab_;
  float L = float(std::hypot(d.x(), d.y()));
  if (L < spacing) return true;
  int n = std::min(12, int(L / spacing));
  for (int k = 1; k <= n; ++k) doDab(lastDab_ + d * (double(k) / n), false);
  return true;
}

bool SculptTool::release(QMouseEvent*) {
  if (!stroking_) return false;
  stroking_ = false;
  if (anyChange_) commit();
  return true;
}

void SculptTool::commit() {
  int i = doc()->indexOf(partId_);
  if (i < 0) return;
  committing_ = true;
  doc()->begin("Escultura");
  doc()->setMesh(i, S_.mesh());
  partVer_ = doc()->part(i)->version;
  committing_ = false;
  bvh_ = std::make_shared<Bvh>();
  bvh_->build(MeshPtr(MeshPtr(), &S_.mesh()));
}

bool SculptTool::wheel(QWheelEvent* e) {
  bool up = e->angleDelta().y() > 0;
  if (e->modifiers() & Qt::ControlModifier) {
    radius_ = std::clamp(radius_ * (up ? 1.12f : 1 / 1.12f), 0.2f, 500.0f);
    if (rad_) rad_->setValue(radius_);
    cursorPx_ = radius_ / vp()->pixelSize(cursorW_);
    return true;
  }
  if (e->modifiers() & Qt::ShiftModifier) {
    strength_ = std::clamp(strength_ + (up ? 0.05f : -0.05f), 0.02f, 1.0f);
    if (str_) str_->setValue(strength_);
    return true;
  }
  return false;
}

bool SculptTool::key(QKeyEvent* e) {
  if (e->modifiers() & Qt::KeypadModifier) return false;
  int k = e->key();
  if (k >= Qt::Key_1 && k <= Qt::Key_6 && !(e->modifiers() & Qt::ControlModifier)) {
    brush_ = SculptBrush(k - Qt::Key_1);
    for (int i = 0; i < brushBtns_.size(); ++i) brushBtns_[i]->setChecked(i == int(brush_));
    emit hintsChanged();
    return true;
  }
  if (k == Qt::Key_BracketLeft || k == Qt::Key_BracketRight) {
    radius_ = std::clamp(radius_ * (k == Qt::Key_BracketRight ? 1.15f : 1 / 1.15f), 0.2f, 500.0f);
    if (rad_) rad_->setValue(radius_);
    return true;
  }
  return false;
}

void SculptTool::drawGL(Renderer& R) {
  if (partId_ < 0) return;
  if (fullDirty_) { R.upload(gpu_, S_.mesh()); fullDirty_ = false; dirtyTris_.clear(); }
  else if (!dirtyTris_.empty()) {
    std::sort(dirtyTris_.begin(), dirtyTris_.end());
    dirtyTris_.erase(std::unique(dirtyTris_.begin(), dirtyTris_.end()), dirtyTris_.end());
    R.updateTris(gpu_, S_.mesh(), dirtyTris_);
    dirtyTris_.clear();
  }
}

const GpuMesh* SculptTool::overrideGpu(int i) {
  const Part* p = doc()->part(i);
  if (!p || p->id != partId_ || !gpu_.verts) return nullptr;
  return &gpu_;
}

void SculptTool::paint(QPainter& p) {
  if (!cursorOn_) return;
  QPointF s;
  if (!vp()->project(cursorW_, s)) return;
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(QColor(0, 0, 0, 110), 3));
  p.drawEllipse(s, cursorPx_, cursorPx_);
  QColor c = invertMod_ && stroking_ ? QColor("#ff8fa3") : QColor("#ffffff");
  p.setPen(QPen(c, 1.5));
  p.drawEllipse(s, cursorPx_, cursorPx_);
  p.setPen(QPen(QColor(91, 140, 255, 200), 1.2));
  p.drawEllipse(s, cursorPx_ * strength_, cursorPx_ * strength_);
  if (sym_ && std::abs(cursorW_.x) > radius_ * 0.2f) {
    QPointF m;
    if (vp()->project(vec3(-cursorW_.x, cursorW_.y, cursorW_.z), m)) {
      p.setPen(QPen(QColor(255, 255, 255, 90), 1, Qt::DashLine));
      p.drawEllipse(m, cursorPx_, cursorPx_);
    }
  }
}

QWidget* SculptTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Pincel", "sculpt");
  auto* g = new QGridLayout;
  g->setSpacing(6);
  for (int i = 0; i < 6; ++i) {
    auto* b = makeButton(QString("%1  %2").arg(i + 1).arg(kBrushNames[i]), {}, "chip");
    b->setCheckable(true);
    b->setChecked(i == 0);
    connect(b, &QPushButton::clicked, this, [this, i] {
      brush_ = SculptBrush(i);
      for (int k = 0; k < brushBtns_.size(); ++k) brushBtns_[k]->setChecked(k == i);
      emit hintsChanged();
    });
    brushBtns_ << b;
    g->addWidget(b, i / 2, i % 2);
  }
  c0->body()->addLayout(g);
  rad_ = new SliderField("Raio", 0.5, 60, radius_, 1, "mm");
  connect(rad_, &SliderField::changed, this, [this](double v) { radius_ = float(v); });
  str_ = new SliderField("Força", 0.02, 1, strength_, 2);
  connect(str_, &SliderField::changed, this, [this](double v) { strength_ = float(v); });
  auto* sym = new Toggle("Simetria em X", sym_);
  connect(sym, &Toggle::toggled, this, [this](bool v) { sym_ = v; refresh(); });
  c0->body()->addWidget(rad_);
  c0->body()->addWidget(str_);
  c0->body()->addWidget(sym);
  lay->addWidget(c0);
  auto* c1 = new Card("Dicas", "sparkles");
  c1->body()->addWidget(mutedLabel("Desenhar/Inflar levantam a superfície (Ctrl cava). Achatar nivela, Beliscar afina "
                                   "vincos e Puxar arrasta a região inteira. Escultura funciona melhor em malhas fechadas."));
  lay->addWidget(c1);
  lay->addStretch();
  return root;
}

// =====================================================================================  MALHA
QString MeshTool::onboarding() const {
  return "Operações nas peças <b>selecionadas</b>: subdividir (suave ou plano), alta resolução para exportar, "
         "suavizar, inverter normais, separar partes soltas e juntar peças.";
}
QList<MouseHint> MeshTool::hints() const { return {{"LMB", "Selecionar peça"}, {"Shift+LMB", "Somar à seleção"}}; }

bool MeshTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  bool add = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
  if (ph.ok()) doc()->select(ph.part, add);
  else if (!add) doc()->clearSelection();
  return true;
}
bool MeshTool::move(QMouseEvent* e) {
  int h = vp()->pickAt(e->position()).part;
  bool ch = h != hover_;
  hover_ = h;
  return ch;
}

void MeshTool::selectionChanged() {
  if (!info_) return;
  size_t t = 0;
  for (int i : doc()->selection()) t += doc()->part(i)->mesh->triCount();
  info_->setText(doc()->selection().empty() ? "Selecione uma ou mais peças."
                                            : QString("%1 peça(s) · %2 triângulos").arg(doc()->selection().size()).arg(QLocale().toString(qulonglong(t))));
}

void MeshTool::runOnSelection(const QString& label, std::function<Mesh(const Mesh&)> fn) {
  std::vector<int> sel = doc()->selection();
  if (sel.empty()) { toast("Selecione uma peça primeiro", 2); return; }
  std::vector<MeshPtr> ms;
  std::vector<int> ids;
  for (int i : sel) { ms.push_back(doc()->part(i)->mesh); ids.push_back(doc()->part(i)->id); }
  mw_->run<std::vector<Mesh>>(label, [ms, fn]() {
    std::vector<Mesh> r;
    for (auto& m : ms) r.push_back(fn(*m));
    return r;
  }, [this, ids, label](std::vector<Mesh>& r, double secs) {
    doc()->begin(label);
    size_t tris = 0;
    for (size_t k = 0; k < r.size(); ++k) {
      int i = doc()->indexOf(ids[k]);
      if (i < 0) continue;
      tris += r[k].triCount();
      doc()->setMesh(i, std::move(r[k]));
    }
    selectionChanged();
    toast(QString("%1 ✓ — %2 triângulos (%3 s)").arg(label).arg(QLocale().toString(qulonglong(tris))).arg(secs, 0, 'f', 2), 1);
  });
}

static Mesh taubin(const Mesh& m, int iters) {
  size_t nv = m.V.size();
  std::vector<uint32_t> st(nv + 1, 0), adj;
  {
    std::vector<std::vector<uint32_t>> tmp(nv);
    for (size_t t = 0; t < m.triCount(); ++t)
      for (int k = 0; k < 3; ++k) {
        uint32_t a = m.F[3 * t + k], b = m.F[3 * t + (k + 1) % 3];
        tmp[a].push_back(b);
        tmp[b].push_back(a);
      }
    for (size_t v = 0; v < nv; ++v) {
      std::sort(tmp[v].begin(), tmp[v].end());
      tmp[v].erase(std::unique(tmp[v].begin(), tmp[v].end()), tmp[v].end());
      adj.insert(adj.end(), tmp[v].begin(), tmp[v].end());
      st[v + 1] = (uint32_t)adj.size();
    }
  }
  Mesh r = m;
  std::vector<vec3> nx(nv);
  for (int it = 0; it < iters * 2; ++it) {
    float f = (it % 2 == 0) ? 0.5f : -0.53f;
    parallelFor(nv, [&](size_t b, size_t e) {
      for (size_t v = b; v < e; ++v) {
        uint32_t s = st[v], t = st[v + 1];
        if (s == t) { nx[v] = r.V[v]; continue; }
        vec3 c(0);
        for (uint32_t j = s; j < t; ++j) c += r.V[adj[j]];
        c /= float(t - s);
        nx[v] = r.V[v] + (c - r.V[v]) * f;
      }
    });
    r.V.swap(nx);
  }
  return r;
}

QWidget* MeshTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Seleção", "layers");
  info_ = mutedLabel("");
  c0->body()->addWidget(info_);
  lay->addWidget(c0);

  auto* c1 = new Card("Resolução", "subdivide");
  auto* s1 = makeButton("Subdividir suave (×4 triângulos)", "subdivide");
  s1->setToolTip("Subdivisão Loop: arredonda superfícies; arestas vivas (> 40°) são preservadas");
  connect(s1, &QPushButton::clicked, this, [this] { runOnSelection("Subdividir suave", [](const Mesh& m) { return subdivide(m, true, 40); }); });
  auto* s2 = makeButton("Subdividir plano (forma idêntica)", "subdivide");
  connect(s2, &QPushButton::clicked, this, [this] { runOnSelection("Subdividir plano", [](const Mesh& m) { return subdivide(m, false); }); });
  edge_ = new NumField("Aresta máxima", 0.05, 100, 0.5, 2, "mm", 0.1);
  auto* s3 = makeButton("Alta resolução (até a aresta máxima)", "sparkles");
  s3->setToolTip("Divide os triângulos até nenhum lado passar da medida (para escultura ou exportar em alta resolução)");
  connect(s3, &QPushButton::clicked, this, [this] {
    float e = float(edge_->value());
    runOnSelection("Alta resolução", [e](const Mesh& m) { return refineUniform(m, e, 12000000); });
  });
  for (QWidget* w : std::initializer_list<QWidget*>{s1, s2, edge_, s3}) c1->body()->addWidget(w);
  lay->addWidget(c1);

  auto* c2 = new Card("Forma", "sculpt");
  smoothIt_ = new SliderField("Suavização (passos)", 1, 30, 5, 0);
  auto* sm = makeButton("Suavizar malha inteira", "sculpt");
  connect(sm, &QPushButton::clicked, this, [this] {
    int it = int(smoothIt_->value());
    runOnSelection("Suavizar", [it](const Mesh& m) { return taubin(m, it); });
  });
  auto* inv = makeButton("Inverter normais", "rotate");
  connect(inv, &QPushButton::clicked, this, [this] {
    runOnSelection("Inverter normais", [](const Mesh& m) {
      Mesh r = m;
      for (size_t t = 0; t < r.triCount(); ++t) std::swap(r.F[3 * t + 1], r.F[3 * t + 2]);
      return r;
    });
  });
  for (QWidget* w : std::initializer_list<QWidget*>{smoothIt_, sm, inv}) c2->body()->addWidget(w);
  lay->addWidget(c2);

  auto* c3 = new Card("Peças", "layers");
  auto* sep = makeButton("Separar partes soltas", "split");
  connect(sep, &QPushButton::clicked, this, [this] {
    int a = doc()->active();
    if (a < 0) { toast("Selecione uma peça", 2); return; }
    auto comps = splitComponents(*doc()->part(a)->mesh);
    if (comps.size() < 2) { toast("A peça já é uma parte única", 0); return; }
    std::vector<std::pair<Mesh, QString>> parts;
    QString nm = doc()->part(a)->name;
    int k = 1;
    for (auto& c : comps) parts.push_back({std::move(c), QString("%1 · %2").arg(nm).arg(k++)});
    size_t n = parts.size();
    mw_->replaceWith(a, std::move(parts), "Separar partes");
    toast(QString("Separada em %1 peças").arg(n), 1);
  });
  auto* join = makeButton("Juntar selecionadas (sem fundir)", "layers");
  join->setToolTip("Coloca as peças selecionadas num único objeto (use Booleanas > Unir para fundir)");
  connect(join, &QPushButton::clicked, this, [this] {
    auto sel = doc()->selection();
    if (sel.size() < 2) { toast("Selecione duas ou mais peças", 2); return; }
    std::vector<const Mesh*> lst;
    for (int i : sel) lst.push_back(doc()->part(i)->mesh.get());
    Mesh m = concat(lst);
    std::sort(sel.begin(), sel.end());
    QString nm = doc()->part(sel[0])->name;
    doc()->begin("Juntar peças");
    for (int k = int(sel.size()) - 1; k >= 1; --k) doc()->removePart(sel[k]);
    doc()->setMesh(sel[0], std::move(m));
    doc()->select(sel[0]);
    toast("Peças juntadas", 1);
  });
  c3->body()->addWidget(sep);
  c3->body()->addWidget(join);
  lay->addWidget(c3);
  lay->addStretch();
  selectionChanged();
  return root;
}
