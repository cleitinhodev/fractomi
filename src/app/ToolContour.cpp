// Contorno / laço na superfície (v1.3): caminho que segue a superfície, prévia editável do recorte
// (tampa plana/abaulada/seguindo os pontos, atravessar/profundidade, folga, lado), molde com alças,
// desfazer/refazer na sessão, salvar/abrir contorno e diagnóstico com sugestão.
#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QtConcurrent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"

using namespace r3d;
namespace lc = r3d::loopcut;
QWidget* makePanelRoot(QVBoxLayout*& lay);

namespace {
const QColor kPiece("#ff9a3c"), kCutter("#5bd1ff"), kBad("#ff5d6c"), kHandle("#c792ff");
}

ContourTool::~ContourTool() = default;

QString ContourTool::onboarding() const {
  return "<b>Pontos:</b> clique sobre a peça; o traço <b>segue a superfície</b> entre os pontos.<br>"
         "<b>Laço livre:</b> segure e desenhe em volta da parte (ex.: o braço).<br>"
         "Feche clicando no <b>primeiro ponto</b> (ou Enter): aparece a <b>prévia</b> do recorte (laranja) para ajustar "
         "— bojo, profundidade, molde com alças, lado. <b>Recortar</b> (Enter) aplica exatamente a prévia; Esc descarta.<br>"
         "Linha aberta: <b>Terminar linha</b> (Shift+Enter) corta como uma faca curva.";
}
QList<MouseHint> ContourTool::hints() const {
  if (previewActive())
    return {{"LMB", "Arrastar ponto/alça · clicar no traço insere"}, {"RMB", "Apagar ponto"}, {"Enter", "Recortar"}, {"Esc", "Descartar"},
            {"C", "Canto/suave (sobre o ponto)"}, {"I", "Inverter lado"}, {"Ctrl+Z", "Desfazer edição"}};
  if (lasso_) return {{"LMB", "Desenhar laço (segure)"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fechar"}, {"Esc", "Limpar"}};
  return {{"LMB", "Adicionar / arrastar ponto"}, {"RMB", "Apagar ponto"}, {"Enter", "Fechar laço"}, {"Shift+Enter", "Terminar linha"},
          {"Backspace", "Desfazer ponto"}};
}

void ContourTool::activate() {
  // o documento pode ter mudado com outra ferramenta ativa (abrir arquivo, desfazer…)
  if (partId_ >= 0) {
    int i = doc()->indexOf(partId_);
    if (i < 0 || doc()->part(i)->mesh != mesh_) clear();
  }
  updateUi();
}
void ContourTool::deactivate() {
  if (debounce_) debounce_->stop();
}

void ContourTool::clear() {
  pts_.clear();
  segs_.clear();
  segOk_.clear();
  path_ = {};
  closed_ = lineDone_ = drawing_ = false;
  partId_ = -1;
  mesh_.reset();
  sc_.reset();
  ctx_.reset();
  dragPt_ = hoverPt_ = hoverSeg_ = selPt_ = dragHandle_ = hoverHandle_ = lastInserted_ = -1;
  undo_.clear();
  redo_.clear();
  ++gen_;
  prev_.reset();
  gpuHas_ = false;
  gpuDirty_ = false;
  if (debounce_) debounce_->stop();
  updateUi();
  refresh();
}

void ContourTool::docChanged() {
  if (partId_ < 0) return;
  int i = doc()->indexOf(partId_);
  if (i < 0 || doc()->part(i)->mesh != mesh_) clear();
}

void ContourTool::ensureCtx() {
  if (!mesh_) return;
  if (!ctx_ || ctx_->meshPtr() != mesh_) ctx_ = std::make_shared<lc::Context>(mesh_);
  if (!sc_) sc_ = std::make_unique<SurfaceCut>(*mesh_);
}

bool ContourTool::hitPart(const QPointF& p, Pt& out, bool) {
  PickHit h = vp()->pickAt(p);
  if (!h.ok()) return false;
  const Part* part = doc()->part(h.part);
  if (partId_ < 0 || pts_.empty()) {
    if (part->id != partId_ || part->mesh != mesh_) {
      partId_ = part->id;
      mesh_ = part->mesh;
      sc_.reset();
      ctx_.reset();
    }
    ensureCtx();
    doc()->select(h.part);
  } else if (part->id != partId_) {
    status("Todos os pontos precisam estar na mesma peça");
    return false;
  }
  out = Pt{h.hit.p, int(h.hit.tri)};
  if (snap_ && mesh_ && out.tri >= 0 && size_t(out.tri) < mesh_->triCount()) {  // encaixe em vértice (12 px) ou aresta (8 px)
    const Mesh& M = *mesh_;
    vec3 v[3];
    for (int k = 0; k < 3; ++k) v[k] = M.V[M.F[3 * out.tri + k]];
    double best = 12;
    vec3 sp = out.p;
    bool got = false;
    for (auto& q : v) {
      QPointF s;
      if (!vp()->project(q, s)) continue;
      double d = std::hypot(s.x() - p.x(), s.y() - p.y());
      if (d < best) { best = d; sp = q; got = true; }
    }
    if (!got) {
      best = 8;
      for (int k = 0; k < 3; ++k) {
        vec3 a = v[k], b = v[(k + 1) % 3], ab = b - a;
        float t = glm::dot(ab, ab) > 0 ? std::clamp(glm::dot(out.p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0;
        vec3 q = a + ab * t;
        QPointF s;
        if (!vp()->project(q, s)) continue;
        double d = std::hypot(s.x() - p.x(), s.y() - p.y());
        if (d < best) { best = d; sp = q; }
      }
    }
    out.p = sp;
  }
  return true;
}

std::vector<lc::Ctrl> ContourTool::ctrls() const {
  std::vector<lc::Ctrl> c;
  c.reserve(pts_.size());
  for (auto& q : pts_) c.push_back({q.p, q.tri, q.corner, q.custom, q.hin, q.hout});
  return c;
}

lc::Params ContourTool::params() const {
  lc::Params P = prm_;
  P.closed = closed_;
  P.dir = dirMode_ == 0 ? dirVec_ : vec3(0);
  return P;
}

void ContourTool::retrace() {
  size_t n = pts_.size();
  size_t ns = n < 2 ? 0 : (closed_ ? n : n - 1);
  segs_.assign(ns, {});
  segOk_.assign(ns, true);
  path_ = {};
  if (!mesh_ || ns == 0) return;
  ensureCtx();
  auto chords = [&] {
    for (size_t i = 0; i < ns; ++i) segs_[i] = {pts_[i].p, pts_[(i + 1) % n].p};
  };
  if (drawing_) { chords(); return; }  // desenhando o laço livre: traço simples (rápido)
  if (prm_.path == lc::Path::Straight) {
    for (size_t i = 0; i < ns; ++i) {
      const Pt &a = pts_[i], &b = pts_[(i + 1) % n];
      auto tr = sc_->trace({a.p, b.p}, {a.tri, b.tri}, false);
      auto& s = segs_[i];
      s.push_back(a.p);
      if (tr.ok) for (auto& nd : tr.nodes) s.push_back(nd.p);
      else segOk_[i] = false;
      s.push_back(b.p);
    }
    return;
  }
  path_ = lc::buildPath(*ctx_, ctrls(), params());
  if (path_.pts.empty()) {
    chords();
  } else {
    for (size_t k = 0; k < path_.pts.size(); ++k) {
      int s = k < path_.segOf.size() ? path_.segOf[k] : 0;
      if (s < 0 || size_t(s) >= ns) s = int(std::min(ns - 1, size_t(std::max(s, 0))));
      segs_[s].push_back(path_.pts[k]);
    }
    // continuidade: cada trecho termina no primeiro ponto do seguinte
    size_t m = path_.pts.size();
    for (size_t k = 0; k + 1 < m || (closed_ && k < m); ++k) {
      int a = path_.segOf[k], b = path_.segOf[(k + 1) % m];
      if (a != b && a >= 0 && size_t(a) < ns) segs_[a].push_back(path_.pts[(k + 1) % m]);
    }
  }
  if (!path_.ok)  // vermelho só quando é erro de verdade (nós desfeitos automaticamente não contam)
    for (int b : path_.badSegs)
      if (b >= 0 && size_t(b) < ns) segOk_[b] = false;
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

bool ContourTool::handlePos(int h, vec3& out) const {
  size_t i = size_t(h / 2);
  if (prm_.path != lc::Path::Smooth || i >= pts_.size() || pts_[i].corner) return false;
  vec3 hin = pts_[i].hin, hout = pts_[i].hout;
  if (!pts_[i].custom) lc::autoHandles(ctrls(), closed_, prm_.smooth, i, hin, hout);
  vec3 v = (h % 2) ? hout : hin;
  if (glm::length(v) < 1e-6f) return false;
  out = pts_[i].p + v;
  return true;
}

int ContourTool::handleAt(const QPointF& p) const {
  if (prm_.path != lc::Path::Smooth) return -1;
  int best = -1;
  double bd = 9;
  for (int h = 0; h < int(pts_.size()) * 2; ++h) {
    vec3 w;
    QPointF s;
    if (!handlePos(h, w) || !vp()->project(w, s)) continue;
    double d = std::hypot(s.x() - p.x(), s.y() - p.y());
    if (d < bd) { bd = d; best = h; }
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

// ------------------------------------------------------------------ edição / sessão
void ContourTool::pushUndo() {
  undo_.push_back({pts_, closed_, lineDone_});
  if (undo_.size() > 200) undo_.erase(undo_.begin());
  redo_.clear();
}

bool ContourTool::localUndo(bool redo) {
  if (!mesh_) return false;
  auto& from = redo ? redo_ : undo_;
  auto& to = redo ? undo_ : redo_;
  if (from.empty()) return false;
  to.push_back({pts_, closed_, lineDone_});
  Snap s = from.back();
  from.pop_back();
  pts_ = s.pts;
  closed_ = s.closed;
  lineDone_ = s.line;
  dragPt_ = dragHandle_ = -1;
  if (selPt_ >= int(pts_.size())) selPt_ = -1;
  changed();
  emit hintsChanged();
  status(redo ? "Refazer (contorno)" : "Desfazer (contorno)");
  return true;
}

void ContourTool::changed(bool push) {
  if (push) pushUndo();
  retrace();
  if (previewActive() && pts_.size() >= (closed_ ? 3u : 2u)) schedulePreview();
  else {
    ++gen_;
    prev_.reset();
    gpuHas_ = false;
  }
  updateUi();
  refresh();
}

void ContourTool::insertAt(int seg, const Pt& p) {
  pts_.insert(pts_.begin() + seg + 1, p);
  selPt_ = seg + 1;
  lastInserted_ = seg + 1;
}

void ContourTool::removePoint(int i) {
  if (i < 0 || i >= int(pts_.size())) return;
  pts_.erase(pts_.begin() + i);
  if (pts_.size() < 3) closed_ = false;
  if (pts_.size() < 2) lineDone_ = false;
  hoverPt_ = -1;
  if (selPt_ >= int(pts_.size())) selPt_ = -1;
  if (pts_.empty()) { clear(); return; }
  changed();
  emit hintsChanged();
}

void ContourTool::closeLoop() {
  if (closed_) return;
  if (pts_.size() < 3) { toast("Coloque pelo menos 3 pontos antes de fechar", 2); return; }
  closed_ = true;
  lineDone_ = false;
  dirVec_ = vp()->cam.forward();
  changed();
  emit hintsChanged();
  toast("Contorno fechado ✓ — ajuste a prévia e clique em Recortar (Enter)", 1);
}

void ContourTool::finishLine() {
  if (closed_ || lineDone_) return;
  if (pts_.size() < 2) { toast("Coloque pelo menos 2 pontos para a linha", 2); return; }
  pushUndo();
  lineDone_ = true;
  if (prm_.mode == lc::Mode::Surface) prm_.mode = lc::Mode::Through;
  dirVec_ = vp()->cam.forward();
  syncPanel();
  changed();
  emit hintsChanged();
  toast("Linha pronta ✓ — a prévia mostra a faca atravessando a peça (Recortar aplica)", 1);
}

void ContourTool::toggleCorner(int i) {
  if (i < 0 || i >= int(pts_.size())) return;
  pushUndo();
  pts_[i].corner = !pts_[i].corner;
  selPt_ = i;
  changed();
  status(pts_[i].corner ? "Ponto vira canto vivo" : "Ponto vira curva suave");
}

void ContourTool::flip() {
  prm_.flip = !prm_.flip;
  changed();
  status("Lado invertido: o recorte (laranja) agora é o outro lado");
}

void ContourTool::mirror(int axis) {
  if (pts_.empty() || !mesh_) return;
  ensureCtx();
  AABB bb = mesh_->bbox();
  float c = (bb.lo[axis] + bb.hi[axis]) * 0.5f;
  auto m = lc::mirrored(*ctx_, ctrls(), axis, c);
  if (m.size() < 2) { toast("Não foi possível espelhar sobre a peça", 2); return; }
  pushUndo();
  pts_.clear();
  for (auto& q : m) pts_.push_back({q.p, q.tri, q.corner, q.custom, q.hin, q.hout});
  selPt_ = -1;
  changed();
  toast(QString("Contorno espelhado no eixo %1 ✓ (ex.: o outro braço)").arg(QChar("XYZ"[axis])), 1);
}

// ------------------------------------------------------------------ prévia (em segundo plano)
void ContourTool::schedulePreview() {
  ++gen_;
  if (!debounce_) {
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    debounce_->setInterval(140);
    connect(debounce_, &QTimer::timeout, this, &ContourTool::startCompute);
  }
  debounce_->start();
}

void ContourTool::startCompute() {
  if (!previewActive() || !mesh_) return;
  if (computing_) { pending_ = true; return; }
  ensureCtx();
  computing_ = true;
  pending_ = false;
  auto ctx = ctx_;
  auto c = ctrls();
  auto P = params();
  uint64_t g = gen_;
  QPointer<ContourTool> self(this);
  MainWindow* mw = mw_;
  (void)QtConcurrent::run([ctx, c, P, g, self, mw] {
    auto r = std::make_shared<lc::Result>(lc::compute(*ctx, c, P));
    QMetaObject::invokeMethod(mw, [self, r, g] {
      if (!self) return;
      self->computing_ = false;
      if (g == self->gen_) {
        self->prev_ = r;
        self->prevGen_ = g;
        self->gpuDirty_ = true;
      }
      if (self->pending_ || g != self->gen_) {
        self->pending_ = false;
        if (!self->debounce_ || !self->debounce_->isActive()) self->startCompute();
      }
      self->updateUi();
      self->refresh();
    }, Qt::QueuedConnection);
  });
  updateUi();
}

const GpuMesh* ContourTool::overrideGpu(int i) {
  const Part* p = doc()->part(i);
  if (!p || p->id != partId_ || !gpuHas_ || !previewActive() || !prev_ || !prev_->ok || !restGpu_.verts) return nullptr;
  return &restGpu_;
}

void ContourTool::apply() {
  if (!previewActive()) { toast("Feche o contorno (ou termine a linha) antes de recortar", 2); return; }
  int i = doc()->indexOf(partId_);
  if (i < 0 || !mesh_) return;
  int id = partId_;
  lc::Keep keep = prm_.keep;
  auto done = [this, id, keep](lc::Result& r, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0) return;
    if (!r.ok) {
      prev_ = std::make_shared<lc::Result>(r);
      prevGen_ = gen_;
      gpuHas_ = false;
      updateUi();
      refresh();
      toast("Não foi possível recortar: " + QString::fromStdString(r.error) + (r.hint.empty() ? "" : "\n" + QString::fromStdString(r.hint)), 3);
      return;
    }
    QString nm = doc()->part(i)->name;
    bool solid = r.pieceSolid && r.restSolid;
    std::vector<std::pair<Mesh, QString>> out;
    if (keep != lc::Keep::Inside) out.push_back({std::move(r.rest), nm});
    if (keep != lc::Keep::Outside) out.push_back({std::move(r.piece), keep == lc::Keep::Inside ? nm + " recorte" : nm + " recorte"});
    mw_->replaceWith(i, std::move(out), "Corte por contorno");
    clear();
    if (solid) toast(QString("Recorte feito: peças fechadas e com encaixe perfeito ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
    else toast("Recorte feito, mas uma das partes ficou aberta — use Verificar e reparar", 2);
  };
  if (prev_ && prevGen_ == gen_ && !computing_) {  // exatamente o que está na prévia
    lc::Result r = *prev_;
    done(r, 0.0);
    return;
  }
  ensureCtx();
  auto ctx = ctx_;
  auto c = ctrls();
  auto P = params();
  mw_->run<lc::Result>("Corte por contorno", [ctx, c, P]() { return lc::compute(*ctx, c, P); }, done);
}

// ------------------------------------------------------------------ mouse e teclado
bool ContourTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  QPointF pos = e->position();
  mousePx_ = pos;
  int hh = handleAt(pos);
  if (hh >= 0) {
    pushUndo();
    dragHandle_ = hh;
    selPt_ = hh / 2;
    return true;
  }
  int pi = pointAt(pos);
  if (pi >= 0) {
    if (pi == 0 && !closed_ && !lineDone_ && pts_.size() >= 3 && !lasso_) { pushUndo(); closeLoop(); return true; }
    pushUndo();
    dragPt_ = pi;
    selPt_ = pi;
    dragMoved_ = false;
    updateUi();
    return true;
  }
  if (lasso_ && !closed_ && !lineDone_ && pts_.empty()) {
    Pt p;
    if (!hitPart(pos, p, true)) return false;
    pushUndo();
    pts_.push_back(p);
    drawing_ = true;
    lastLassoPx_ = pos;
    retrace();
    return true;
  }
  vec3 w;
  int si = segmentAt(pos, &w);
  if (si >= 0) {
    Pt p;
    if (hitPart(pos, p, false)) {
      pushUndo();
      insertAt(si, p);
      dragPt_ = si + 1;
      dragMoved_ = true;
      changed();
      return true;
    }
  }
  if (previewActive()) { status("Prévia: arraste pontos/alças, clique no traço para inserir, Enter recorta, Esc descarta"); return true; }
  if (lasso_ && !pts_.empty()) { status("Laço aberto: Enter fecha ou Esc recomeça"); return true; }
  Pt p;
  if (!hitPart(pos, p, true)) return false;
  pushUndo();
  pts_.push_back(p);
  selPt_ = int(pts_.size()) - 1;
  changed();
  return true;
}

bool ContourTool::move(QMouseEvent* e) {
  QPointF pos = e->position();
  mousePx_ = pos;
  if (dragHandle_ >= 0) {
    size_t i = size_t(dragHandle_ / 2);
    if (i >= pts_.size()) return true;
    vec3 cur;
    if (!handlePos(dragHandle_, cur)) cur = pts_[i].p;
    vec3 o, d, n = vp()->cam.forward();
    vp()->ray(pos, o, d);
    float den = glm::dot(d, n);
    if (std::abs(den) < 1e-6f) return true;
    vec3 w = o + d * (glm::dot(cur - o, n) / den);
    Pt& q = pts_[i];
    if (!q.custom) {
      lc::autoHandles(ctrls(), closed_, prm_.smooth, i, q.hin, q.hout);
      q.custom = true;
    }
    vec3 v = w - q.p;
    vec3& mine = (dragHandle_ % 2) ? q.hout : q.hin;
    vec3& other = (dragHandle_ % 2) ? q.hin : q.hout;
    mine = v;
    if (!(e->modifiers() & Qt::AltModifier)) {  // alças alinhadas (Alt quebra)
      float lo = glm::length(other);
      if (glm::length(v) > 1e-6f) other = -glm::normalize(v) * (lo > 1e-6f ? lo : glm::length(v));
    }
    changed();
    return true;
  }
  if (dragPt_ >= 0) {
    Pt p;
    if (hitPart(pos, p, false) && dragPt_ < int(pts_.size())) {
      pts_[dragPt_].p = p.p;
      pts_[dragPt_].tri = p.tri;
      dragMoved_ = true;
      changed();
    }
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
  int hh = handleAt(pos);
  int hp = hh >= 0 ? -1 : pointAt(pos);
  int hs = (hp >= 0 || hh >= 0) ? -1 : segmentAt(pos, nullptr);
  bool ch = hp != hoverPt_ || hs != hoverSeg_ || hh != hoverHandle_;
  hoverPt_ = hp;
  hoverSeg_ = hs;
  hoverHandle_ = hh;
  bool tip = prev_ && !prev_->ok;  // a dica de erro acompanha o mouse
  return ch || tip;
}

bool ContourTool::release(QMouseEvent* e) {
  if (dragHandle_ >= 0) { dragHandle_ = -1; return true; }
  if (dragPt_ >= 0) {
    if (!dragMoved_ && !undo_.empty()) undo_.pop_back();  // só selecionou
    dragPt_ = -1;
    return true;
  }
  if (drawing_) {
    drawing_ = false;
    if (pts_.size() >= 3) {
      QPointF a, b;
      vp()->project(pts_.front().p, a);
      b = e->position();
      if (std::hypot(a.x() - b.x(), a.y() - b.y()) < 40) { closeLoop(); return true; }
      status("Laço aberto: termine perto do início, Enter fecha, Shift+Enter usa como linha");
    }
    changed();
    return true;
  }
  return false;
}

bool ContourTool::rightClick(QMouseEvent* e) {
  int pi = pointAt(e->position());
  if (pi < 0) return false;
  pushUndo();
  removePoint(pi);
  return true;
}

bool ContourTool::doubleClick(QMouseEvent* e) {
  QPointF pos = e->position();
  int pi = pointAt(pos);
  if (pi >= 0) {
    if (pi == lastInserted_) { lastInserted_ = -1; return true; }  // o 1º clique já inseriu este ponto no traço
    toggleCorner(pi);
    return true;
  }
  vec3 w;
  int si = segmentAt(pos, &w);
  if (si >= 0) {
    Pt p;
    if (hitPart(pos, p, false)) {
      pushUndo();
      insertAt(si, p);
      changed();
      return true;
    }
  }
  return false;
}

bool ContourTool::key(QKeyEvent* e) {
  bool shift = e->modifiers() & Qt::ShiftModifier;
  if (e->modifiers() & Qt::ControlModifier) return false;
  switch (e->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
      if (previewActive()) apply();
      else if (shift) finishLine();
      else if (!pts_.empty()) { pushUndo(); closeLoop(); }
      return true;
    case Qt::Key_Backspace:
      if (!pts_.empty()) { pushUndo(); removePoint(int(pts_.size()) - 1); }
      return true;
    case Qt::Key_Escape:
      if (pts_.empty()) return false;
      clear();
      status("Contorno descartado");
      return true;
    case Qt::Key_Delete: {
      int i = hoverPt_ >= 0 ? hoverPt_ : selPt_;
      if (i >= 0 && i < int(pts_.size())) { pushUndo(); removePoint(i); }
      return true;
    }
    case Qt::Key_C:
      if (hoverPt_ >= 0) { toggleCorner(hoverPt_); return true; }
      return false;
    case Qt::Key_I:
      if (!previewActive()) return false;
      flip();
      syncPanel();
      return true;
    case Qt::Key_W:
      if (pts_.empty()) return false;
      prm_.path = lc::Path((int(prm_.path) + 1) % 3);
      syncPanel();
      changed();
      return true;
    case Qt::Key_D:
      if (pts_.empty()) return false;
      prm_.mode = lc::Mode((int(prm_.mode) + 1) % 3);
      syncPanel();
      changed();
      return true;
    case Qt::Key_N:
      if (pts_.empty()) return false;
      prm_.cap = lc::Cap((int(prm_.cap) + 1) % 3);
      syncPanel();
      changed();
      return true;
    case Qt::Key_BracketLeft:
    case Qt::Key_BracketRight:
      if (pts_.empty()) return false;
      prm_.bulge = std::clamp(prm_.bulge + (e->key() == Qt::Key_BracketRight ? 0.1f : -0.1f), -1.0f, 1.0f);
      if (prm_.cap == lc::Cap::Flat && prm_.mode == lc::Mode::Surface) prm_.cap = lc::Cap::Dome;
      syncPanel();
      changed();
      return true;
    case Qt::Key_X:
      if (pts_.empty()) return false;
      mirror(0);
      return true;
    case Qt::Key_E:
      if (!previewActive()) return false;
      explode_ = !explode_;
      syncPanel();
      refresh();
      return true;
  }
  return false;
}

// ------------------------------------------------------------------ desenho
void ContourTool::drawGL(Renderer& R) {
  if (gpuDirty_) {
    gpuDirty_ = false;
    gpuHas_ = false;
    if (prev_ && prev_->ok && !prev_->rest.empty() && !prev_->piece.empty()) {
      R.upload(restGpu_, prev_->rest);
      R.upload(pieceGpu_, prev_->piece);
      if (!prev_->cutter.empty()) R.upload(cutterGpu_, prev_->cutter);
      AABB pb = prev_->piece.bbox();
      vec3 dir = pb.center() - path_.center;
      if (glm::length(dir) < 1e-4f) dir = path_.normal;
      explodeOff_ = glm::normalize(dir) * (pb.diag() * 0.25f + 2.0f);
      gpuHas_ = true;
      refresh();  // a peça (resto) é trocada no próximo quadro
    }
  }
  bool showPrev = gpuHas_ && previewActive() && prev_ && prev_->ok;
  if (showPrev) {
    mat4 xf = glm::translate(mat4(1), explodeOff_);
    R.drawMesh(pieceGpu_, kPiece, vp()->shade, 0, 1.0f, explode_ ? &xf : nullptr);
    if (showCutter_ && !prev_->cutter.empty() && cutterGpu_.verts) {
      R.drawGhost(cutterGpu_, kCutter, 0.14f, false);
      R.drawGhost(cutterGpu_, kCutter, 0.38f, true);
    }
  }
  if (pts_.empty()) return;
  QColor ok = previewActive() ? QColor("#5bd1ff") : QColor("#ffb04a");
  for (size_t i = 0; i < segs_.size(); ++i)
    if (segs_[i].size() >= 2) R.polyline(segs_[i], segOk_[i] ? ok : kBad, (int)i == hoverSeg_ ? 4.5f : (segOk_[i] ? 3.0f : 4.5f));
  if (prm_.path == lc::Path::Smooth)
    for (int h = 0; h < int(pts_.size()) * 2; ++h) {
      vec3 w;
      if (handlePos(h, w)) R.line(pts_[h / 2].p, w, kHandle, h == hoverHandle_ || h == dragHandle_ ? 2.5f : 1.5f);
    }
  R.flushLines(false, 0.28f, true);
  R.flushLines(true, 1.0f);
}

void ContourTool::paint(QPainter& p) {
  // alças do molde
  if (prm_.path == lc::Path::Smooth)
    for (int h = 0; h < int(pts_.size()) * 2; ++h) {
      vec3 w;
      QPointF s;
      if (!handlePos(h, w) || !vp()->project(w, s)) continue;
      bool hot = h == hoverHandle_ || h == dragHandle_;
      p.setPen(QPen(QColor(12, 14, 18), 1.2));
      p.setBrush(hot ? QColor("#ffffff") : kHandle);
      p.drawEllipse(s, hot ? 5.5 : 4.0, hot ? 5.5 : 4.0);
    }
  for (size_t i = 0; i < pts_.size(); ++i) {
    QPointF s;
    if (!vp()->project(pts_[i].p, s)) continue;
    bool hot = (int)i == hoverPt_ || (int)i == dragPt_;
    bool first = i == 0 && !closed_ && !lineDone_ && pts_.size() >= 3;
    if (first) {
      p.setPen(QPen(QColor("#5bd1ff"), 2));
      p.setBrush(Qt::NoBrush);
      p.drawEllipse(s, hot ? 11 : 9, hot ? 11 : 9);
      if (hot && !lasso_) {
        p.setPen(QColor("#bfefff"));
        p.drawText(s + QPointF(14, -10), "Clique para fechar");
      }
    }
    if (lasso_ && pts_.size() > 30 && !hot && i % 4 && (int)i != selPt_) continue;
    p.setPen(QPen((int)i == selPt_ ? theme::accent : QColor(12, 14, 18), (int)i == selPt_ ? 2.5 : 1.5));
    p.setBrush(hot ? theme::accent : QColor("#f4f6fa"));
    double r = hot ? 6.5 : (lasso_ ? 3.5 : 5);
    if (pts_[i].corner) p.drawRect(QRectF(s.x() - r, s.y() - r, 2 * r, 2 * r));
    else p.drawEllipse(s, r, r);
  }
  // cruzamentos
  for (auto& m : path_.marks) {
    QPointF s;
    if (!vp()->project(m, s)) continue;
    p.setPen(QPen(kBad, 2.5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(s, 12, 12);
    p.drawLine(s + QPointF(-6, -6), s + QPointF(6, 6));
    p.drawLine(s + QPointF(-6, 6), s + QPointF(6, -6));
  }
  // dica: por que não corta e o que fazer
  QString err, hint;
  if (!path_.ok && !path_.error.empty() && pts_.size() >= 2) { err = QString::fromStdString(path_.error); hint = QString::fromStdString(path_.hint); }
  else if (previewActive() && prev_ && !prev_->ok && prevGen_ == gen_) { err = QString::fromStdString(prev_->error); hint = QString::fromStdString(prev_->hint); }
  if (!err.isEmpty()) {
    QPointF at = mousePx_ + QPointF(18, 18);
    if (!path_.marks.empty()) { QPointF s; if (vp()->project(path_.marks.front(), s)) at = s + QPointF(18, 14); }
    QString txt = "⚠ " + err + (hint.isEmpty() ? "" : "\nDica: " + hint);
    QFont f = p.font();
    p.setFont(f);
    QRectF br = p.fontMetrics().boundingRect(QRect(0, 0, 340, 400), Qt::TextWordWrap, txt);
    br.moveTopLeft(at);
    QRectF vr(0, 0, vp()->width(), vp()->height());
    if (br.right() > vr.right() - 8) br.moveRight(vr.right() - 8);
    if (br.bottom() > vr.bottom() - 8) br.moveBottom(vr.bottom() - 8);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(40, 14, 20, 230));
    p.drawRoundedRect(br.adjusted(-10, -8, 10, 8), 8, 8);
    p.setPen(QPen(kBad, 1.2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(br.adjusted(-10, -8, 10, 8), 8, 8);
    p.setPen(QColor("#ffe3e6"));
    p.drawText(br, Qt::TextWordWrap, txt);
  } else if (previewActive() && (computing_ || prevGen_ != gen_)) {
    p.setPen(QColor("#bfefff"));
    p.drawText(QRectF(0, 10, vp()->width(), 24), Qt::AlignHCenter, "Atualizando prévia…");
  }
}

// ------------------------------------------------------------------ painel
void ContourTool::updateUi() {
  QString st;
  if (pts_.empty()) st = "Nenhum ponto. Clique sobre a peça para começar.";
  else {
    QString state = closed_ ? "<span style='color:#5bd1ff'>fechado ✓</span>"
                            : lineDone_ ? "<span style='color:#5bd1ff'>linha (faca) ✓</span>" : "<span style='color:#ffb04a'>aberto</span>";
    st = QString("%1 ponto(s) · %2").arg(pts_.size()).arg(state);
  }
  int i = doc()->indexOf(partId_);
  if (i >= 0) st += "<br>Peça: <b>" + doc()->part(i)->name.toHtmlEscaped() + "</b>";
  if (info_) info_->setText(st);
  if (closeBtn_) closeBtn_->setEnabled(!closed_ && !lineDone_ && pts_.size() >= 3);
  if (lineBtn_) lineBtn_->setEnabled(!closed_ && !lineDone_ && pts_.size() >= 2);
  bool can = previewActive() && !(prev_ && prevGen_ == gen_ && !prev_->ok);
  if (cutBtn_) cutBtn_->setEnabled(previewActive());
  if (cutBtn2_) cutBtn2_->setEnabled(previewActive());
  if (ptInfo_) {
    if (selPt_ >= 0 && selPt_ < int(pts_.size()))
      ptInfo_->setText(QString("Ponto %1: <b>%2</b>%3").arg(selPt_ + 1).arg(pts_[selPt_].corner ? "canto vivo" : "suave")
                           .arg(pts_[selPt_].custom ? " · alças editadas" : ""));
    else ptInfo_->setText("Clique num ponto para selecioná-lo.");
  }
  if (diag_) {
    QString d;
    auto notes = [&](const std::vector<std::string>& n) {
      QString s;
      for (auto& x : n) s += "<br>• " + QString::fromStdString(x).toHtmlEscaped();
      return s;
    };
    if (!previewActive()) {
      if (!path_.ok && !path_.error.empty() && pts_.size() >= 2)
        d = "<span style='color:#ff8a96'>✗ " + QString::fromStdString(path_.error).toHtmlEscaped() + "</span><br><b>Dica:</b> " +
            QString::fromStdString(path_.hint).toHtmlEscaped();
      else d = "Feche o laço (ou termine a linha) para ver a prévia do recorte.";
    } else if (computing_ || prevGen_ != gen_ || !prev_) {
      d = "⏳ Atualizando prévia…";
    } else if (prev_->ok) {
      d = QString("<span style='color:#7be495'>✓ Pronto para recortar</span><br>Recorte (laranja): %1 mm³ · resto: %2 mm³")
              .arg(QLocale().toString(prev_->piece.volume(), 'f', 0))
              .arg(QLocale().toString(prev_->rest.volume(), 'f', 0));
      d += (prev_->pieceSolid && prev_->restSolid) ? "<br>As duas partes ficam fechadas (estanques) ✓" : "<br><span style='color:#ffb04a'>Uma parte fica aberta</span>";
      d += notes(prev_->notes);
    } else {
      d = "<span style='color:#ff8a96'>✗ " + QString::fromStdString(prev_->error).toHtmlEscaped() + "</span>";
      if (!prev_->hint.empty()) d += "<br><b>Dica:</b> " + QString::fromStdString(prev_->hint).toHtmlEscaped();
      d += notes(prev_->notes);
    }
    diag_->setText(d);
  }
  (void)can;
  emit hintsChanged();
}

void ContourTool::syncPanel() {
  if (pathSeg_) pathSeg_->setIndex(int(prm_.path));
  if (depthSeg_) depthSeg_->setIndex(int(prm_.mode));
  if (capSeg_) capSeg_->setIndex(int(prm_.cap));
  if (keepSeg_) keepSeg_->setIndex(int(prm_.keep));
  if (dirSeg_) dirSeg_->setIndex(dirMode_);
  if (bulge_) bulge_->setValue(prm_.bulge * 100);
  if (smooth_) smooth_->setValue(prm_.smooth * 100);
  if (depth_) depth_->setValue(prm_.depth);
  if (offset_) offset_->setValue(prm_.offset);
  if (kerf_) kerf_->setValue(prm_.kerf);
  if (untangle_) untangle_->setChecked(prm_.untangle);
  if (snapT_) snapT_->setChecked(snap_);
  if (explodeT_) explodeT_->setChecked(explode_);
  if (cutterT_) cutterT_->setChecked(showCutter_);
  if (depth_) depth_->setEnabled(prm_.mode == lc::Mode::Depth);
  if (smooth_) smooth_->setEnabled(prm_.path != lc::Path::Straight);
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
  connect(c, &QPushButton::clicked, this, [this] { pushUndo(); closeLoop(); });
  auto* ln = makeButton("Terminar linha", "knife");
  ln->setToolTip("Usa os pontos como uma linha aberta (faca curva que atravessa a peça) — Shift+Enter");
  connect(ln, &QPushButton::clicked, this, &ContourTool::finishLine);
  auto* u = makeButton("Desfazer", "undo");
  u->setToolTip("Desfaz a última edição do contorno (Ctrl+Z)");
  connect(u, &QPushButton::clicked, this, [this] { if (!localUndo(false)) status("Nada para desfazer no contorno"); });
  auto* l = makeButton("Descartar", "trash");
  l->setToolTip("Descarta o contorno e a prévia (Esc)");
  connect(l, &QPushButton::clicked, this, &ContourTool::clear);
  auto* x = makeButton("Recortar", "scissors", "primary");
  x->setToolTip("Aplica exatamente o que a prévia mostra (Enter)");
  connect(x, &QPushButton::clicked, this, &ContourTool::apply);
  closeBtn_ = c;
  lineBtn_ = ln;
  cutBtn_ = x;
  for (auto* b : {c, ln, u, l, x}) h->addWidget(b);
  connect(this, &ContourTool::hintsChanged, seg, [this, seg] { seg->setIndex(lasso_ ? 1 : 0); });
  updateUi();
  return bar_;
}

QWidget* ContourTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto row = [](std::initializer_list<QWidget*> ws) {
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);
    for (auto* x : ws) h->addWidget(x);
    return w;
  };
  // 1. desenho
  auto* c0 = new Card("Contorno na superfície", "contour");
  modeSeg_ = new Segmented({"Pontos", "Laço livre"}, {"point", "lasso"});
  connect(modeSeg_, &Segmented::changed, this, [this](int i) { lasso_ = i == 1; emit hintsChanged(); });
  c0->body()->addWidget(modeSeg_);
  info_ = mutedLabel("");
  info_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(info_);
  c0->body()->addWidget(mutedLabel("Feche o laço clicando no primeiro ponto: aparece a prévia do recorte para ajustar antes de cortar. "
                                   "Para separar um braço, dê a volta completa nele."));
  auto* fb = makeButton("Fechar laço", "ok");
  connect(fb, &QPushButton::clicked, this, [this] { pushUndo(); closeLoop(); });
  auto* lb = makeButton("Terminar linha", "knife");
  connect(lb, &QPushButton::clicked, this, &ContourTool::finishLine);
  c0->body()->addWidget(row({fb, lb}));
  lay->addWidget(c0);

  // 2. caminho
  auto* c1 = new Card("Caminho entre os pontos", "lasso");
  pathSeg_ = new Segmented({"Reto", "Superfície", "Molde"});
  pathSeg_->button(0)->setToolTip("Como antes: liga os pontos pelo plano entre eles (W alterna)");
  pathSeg_->button(1)->setToolTip("Segue a superfície da peça entre os pontos, contornando o que está na frente");
  pathSeg_->button(2)->setToolTip("Curva suave editável: arraste as alças roxas de cada ponto (Alt quebra o alinhamento)");
  connect(pathSeg_, &Segmented::changed, this, [this](int i) { prm_.path = lc::Path(i); syncPanel(); changed(); });
  c1->body()->addWidget(pathSeg_);
  smooth_ = new SliderField("Suavização", 0, 100, prm_.smooth * 100, 0, "%");
  connect(smooth_, &SliderField::changed, this, [this](double v) { prm_.smooth = float(v / 100); changed(); });
  c1->body()->addWidget(smooth_);
  untangle_ = new Toggle("Desembaraçar automaticamente", prm_.untangle);
  untangle_->setToolTip("Desfaz nós e cruzamentos do laço; desligado, o trecho que se cruza fica vermelho");
  connect(untangle_, &Toggle::toggled, this, [this](bool b) { prm_.untangle = b; changed(); });
  c1->body()->addWidget(untangle_);
  snapT_ = new Toggle("Encaixar em vértices e arestas", snap_);
  connect(snapT_, &Toggle::toggled, this, [this](bool b) { snap_ = b; });
  c1->body()->addWidget(snapT_);
  ptInfo_ = mutedLabel("");
  ptInfo_->setTextFormat(Qt::RichText);
  c1->body()->addWidget(ptInfo_);
  auto* cb = makeButton("Canto/suave", "point");
  cb->setToolTip("Alterna o ponto selecionado entre canto vivo e curva suave (também: duplo clique no ponto)");
  connect(cb, &QPushButton::clicked, this, [this] { if (selPt_ >= 0) toggleCorner(selPt_); else status("Selecione um ponto primeiro"); });
  auto* rh = makeButton("Alças automáticas", "sparkles");
  rh->setToolTip("Volta as alças do molde ao automático");
  connect(rh, &QPushButton::clicked, this, [this] {
    pushUndo();
    for (auto& q : pts_) q.custom = false;
    changed();
  });
  c1->body()->addWidget(row({cb, rh}));
  auto* mx = makeButton("Espelhar X", "mirror");
  auto* my = makeButton("Y", "mirror");
  auto* mz = makeButton("Z", "mirror");
  mx->setToolTip("Espelha o contorno no centro da peça (ex.: fazer o outro braço) — tecla X");
  connect(mx, &QPushButton::clicked, this, [this] { mirror(0); });
  connect(my, &QPushButton::clicked, this, [this] { mirror(1); });
  connect(mz, &QPushButton::clicked, this, [this] { mirror(2); });
  c1->body()->addWidget(row({mx, my, mz}));
  lay->addWidget(c1);

  // 3. prévia / forma do corte
  auto* c2 = new Card("Prévia do recorte", "scissors");
  c2->body()->addWidget(mutedLabel("Profundidade do corte"));
  depthSeg_ = new Segmented({"Superfície", "Atravessar", "Profundidade"});
  depthSeg_->button(0)->setToolTip("Fecha o recorte com uma tampa pelo contorno (como antes) — D alterna");
  depthSeg_->button(1)->setToolTip("Corta tudo o que estiver dentro do contorno, de um lado a outro da peça");
  depthSeg_->button(2)->setToolTip("Corta só até a profundidade escolhida (ex.: um rebaixo)");
  connect(depthSeg_, &Segmented::changed, this, [this](int i) { prm_.mode = lc::Mode(i); syncPanel(); changed(); });
  c2->body()->addWidget(depthSeg_);
  depth_ = new NumField("Profundidade", 0.1, 1000, prm_.depth, 1, "mm", 0.5);
  connect(depth_, &NumField::changed, this, [this](double v) { prm_.depth = float(v); changed(); });
  c2->body()->addWidget(depth_);
  dirSeg_ = new Segmented({"Direção da vista", "Normal do laço"});
  connect(dirSeg_, &Segmented::changed, this, [this](int i) { dirMode_ = i; changed(); });
  auto* useView = makeButton("Usar vista atual", "eye");
  useView->setToolTip("Atravessar/profundidade: usa a direção da câmera agora");
  connect(useView, &QPushButton::clicked, this, [this] { dirVec_ = vp()->cam.forward(); dirMode_ = 0; syncPanel(); changed(); });
  c2->body()->addWidget(dirSeg_);
  c2->body()->addWidget(useView);
  c2->body()->addWidget(mutedLabel("Forma da tampa / fundo"));
  capSeg_ = new Segmented({"Plana", "Abaulada", "Seguir pontos"});
  capSeg_->button(2)->setToolTip("A tampa acompanha a altura dos pontos (molde que segue o contorno) — N alterna");
  connect(capSeg_, &Segmented::changed, this, [this](int i) { prm_.cap = lc::Cap(i); changed(); });
  c2->body()->addWidget(capSeg_);
  bulge_ = new SliderField("Curvatura / Bojo", -100, 100, prm_.bulge * 100, 0, "%");
  bulge_->setToolTip("Deixa a tampa oval para fora (+) ou para dentro (−) do recorte — teclas [ e ]");
  connect(bulge_, &SliderField::changed, this, [this](double v) {
    prm_.bulge = float(v / 100);
    if (std::abs(prm_.bulge) > 1e-3f && prm_.cap == lc::Cap::Flat && prm_.mode == lc::Mode::Surface) {
      prm_.cap = lc::Cap::Dome;
      if (capSeg_) capSeg_->setIndex(1);
    }
    changed();
  });
  c2->body()->addWidget(bulge_);
  offset_ = new NumField("Deslocar contorno", -20, 20, prm_.offset, 2, "mm", 0.25);
  offset_->setToolTip("+ cresce o contorno, − encolhe");
  connect(offset_, &NumField::changed, this, [this](double v) { prm_.offset = float(v); changed(); });
  c2->body()->addWidget(offset_);
  kerf_ = new NumField("Folga entre partes", 0, 5, prm_.kerf, 2, "mm", 0.05);
  kerf_->setToolTip("Espaço removido entre o recorte e o resto (atravessar/profundidade), p/ encaixe com folga");
  connect(kerf_, &NumField::changed, this, [this](double v) { prm_.kerf = float(v); changed(); });
  c2->body()->addWidget(kerf_);
  c2->body()->addWidget(mutedLabel("O que manter"));
  keepSeg_ = new Segmented({"As duas", "Só recorte", "Só resto"});
  connect(keepSeg_, &Segmented::changed, this, [this](int i) { prm_.keep = lc::Keep(i); updateUi(); });
  c2->body()->addWidget(keepSeg_);
  auto* fl = makeButton("Inverter lado (I)", "rotate");
  connect(fl, &QPushButton::clicked, this, [this] { flip(); });
  c2->body()->addWidget(fl);
  explodeT_ = new Toggle("Afastar o recorte na prévia (E)", explode_);
  connect(explodeT_, &Toggle::toggled, this, [this](bool b) { explode_ = b; refresh(); });
  c2->body()->addWidget(explodeT_);
  cutterT_ = new Toggle("Mostrar superfície de corte", showCutter_);
  connect(cutterT_, &Toggle::toggled, this, [this](bool b) { showCutter_ = b; refresh(); });
  c2->body()->addWidget(cutterT_);
  lay->addWidget(c2);

  // 4. diagnóstico + aplicar
  auto* c3 = new Card("Diagnóstico e corte", "check");
  diag_ = mutedLabel("");
  diag_->setTextFormat(Qt::RichText);
  diag_->setWordWrap(true);
  c3->body()->addWidget(diag_);
  cutBtn2_ = makeButton("Recortar  (Enter)", "scissors", "primary");
  connect(cutBtn2_, &QPushButton::clicked, this, &ContourTool::apply);
  auto* cancel = makeButton("Cancelar  (Esc)", "x");
  connect(cancel, &QPushButton::clicked, this, &ContourTool::clear);
  c3->body()->addWidget(cutBtn2_);
  c3->body()->addWidget(cancel);
  auto* sv = makeButton("Salvar contorno…", "save");
  connect(sv, &QPushButton::clicked, this, [this] {
    if (pts_.empty()) { toast("Nada para salvar: desenhe um contorno", 2); return; }
    QString f = QFileDialog::getSaveFileName(mw_, "Salvar contorno", "contorno.fcontorno.json", "Contorno Fractomi (*.json)");
    if (!f.isEmpty()) { if (saveTo(f)) toast("Contorno salvo ✓", 1); else toast("Não foi possível salvar o contorno", 3); }
  });
  auto* ld = makeButton("Abrir contorno…", "open");
  connect(ld, &QPushButton::clicked, this, [this] {
    QString f = QFileDialog::getOpenFileName(mw_, "Abrir contorno", {}, "Contorno Fractomi (*.json)");
    if (!f.isEmpty() && !loadFrom(f)) toast("Não foi possível abrir o contorno (selecione a peça antes)", 3);
  });
  c3->body()->addWidget(row({sv, ld}));
  c3->body()->addWidget(mutedLabel("Teclas: Enter recorta · Esc descarta · Ctrl+Z/Ctrl+Shift+Z desfaz/refaz · C canto/suave · "
                                   "I inverte lado · W caminho · D profundidade · N tampa · [ ] bojo · X espelha · E afasta · "
                                   "Shift+Enter termina linha · Delete apaga ponto"));
  lay->addWidget(c3);
  lay->addStretch();
  syncPanel();
  updateUi();
  return root;
}

// ------------------------------------------------------------------ salvar / abrir
bool ContourTool::saveTo(const QString& file) const {
  QJsonObject o;
  o["formato"] = "fractomi-contorno";
  o["versao"] = 1;
  int i = doc()->indexOf(partId_);
  if (i >= 0) o["peca"] = doc()->part(i)->name;
  o["fechado"] = closed_;
  o["linha"] = lineDone_;
  QJsonArray arr;
  auto v3 = [](const vec3& v) { return QJsonArray{v.x, v.y, v.z}; };
  for (auto& q : pts_) {
    QJsonObject p;
    p["p"] = v3(q.p);
    if (q.corner) p["canto"] = true;
    if (q.custom) { p["entrada"] = v3(q.hin); p["saida"] = v3(q.hout); }
    arr.append(p);
  }
  o["pontos"] = arr;
  QJsonObject pr;
  pr["caminho"] = int(prm_.path);
  pr["suavizacao"] = prm_.smooth;
  pr["modo"] = int(prm_.mode);
  pr["tampa"] = int(prm_.cap);
  pr["bojo"] = prm_.bulge;
  pr["profundidade"] = prm_.depth;
  pr["deslocar"] = prm_.offset;
  pr["folga"] = prm_.kerf;
  pr["inverter"] = prm_.flip;
  pr["manter"] = int(prm_.keep);
  pr["desembaracar"] = prm_.untangle;
  pr["direcaoModo"] = dirMode_;
  pr["direcao"] = v3(dirVec_);
  o["parametros"] = pr;
  QFile f(file);
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(QJsonDocument(o).toJson());
  return true;
}

bool ContourTool::loadFrom(const QString& file) {
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) return false;
  QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
  if (o["formato"].toString() != "fractomi-contorno") return false;
  int idx = doc()->indexOf(partId_);
  if (idx < 0 && !doc()->selection().empty()) idx = *doc()->selection().begin();
  if (idx < 0 && doc()->count() == 1) idx = 0;
  if (idx < 0) return false;
  const Part* part = doc()->part(idx);
  if (!part) return false;
  if (part->id != partId_ || part->mesh != mesh_) {
    clear();
    partId_ = part->id;
    mesh_ = part->mesh;
  }
  ensureCtx();
  auto rv = [](const QJsonValue& v) {
    QJsonArray a = v.toArray();
    return a.size() == 3 ? vec3(float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble())) : vec3(0);
  };
  std::vector<Pt> np;
  float r = mesh_->bbox().diag();
  for (const auto& v : o["pontos"].toArray()) {
    QJsonObject p = v.toObject();
    Pt q{rv(p["p"]), -1};
    vec3 sp;
    int t = ctx_->closest(q.p, r * 0.05f, &sp);
    if (t < 0) t = ctx_->closest(q.p, r, &sp);
    if (t < 0) continue;
    q.p = sp;
    q.tri = t;
    q.corner = p["canto"].toBool();
    if (p.contains("entrada")) { q.custom = true; q.hin = rv(p["entrada"]); q.hout = rv(p["saida"]); }
    np.push_back(q);
  }
  if (np.size() < 2) return false;
  pushUndo();
  pts_ = np;
  closed_ = o["fechado"].toBool() && np.size() >= 3;
  lineDone_ = !closed_ && o["linha"].toBool();
  QJsonObject pr = o["parametros"].toObject();
  prm_.path = lc::Path(std::clamp(pr["caminho"].toInt(1), 0, 2));
  prm_.smooth = float(pr["suavizacao"].toDouble(0.5));
  prm_.mode = lc::Mode(std::clamp(pr["modo"].toInt(0), 0, 2));
  prm_.cap = lc::Cap(std::clamp(pr["tampa"].toInt(0), 0, 2));
  prm_.bulge = float(pr["bojo"].toDouble(0));
  prm_.depth = float(pr["profundidade"].toDouble(10));
  prm_.offset = float(pr["deslocar"].toDouble(0));
  prm_.kerf = float(pr["folga"].toDouble(0));
  prm_.flip = pr["inverter"].toBool();
  prm_.keep = lc::Keep(std::clamp(pr["manter"].toInt(0), 0, 2));
  prm_.untangle = pr["desembaracar"].toBool(true);
  dirMode_ = pr["direcaoModo"].toInt(0);
  if (pr.contains("direcao")) dirVec_ = rv(pr["direcao"]);
  doc()->select(idx);
  syncPanel();
  changed();
  emit hintsChanged();
  toast(QString("Contorno aberto ✓ (%1 pontos)").arg(pts_.size()), 1);
  return true;
}
