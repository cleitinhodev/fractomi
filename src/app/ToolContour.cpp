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
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QtConcurrent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Neon.h"
#include "Viewport.h"
#include "Widgets.h"

using namespace r3d;
namespace lc = r3d::loopcut;
QWidget* makePanelRoot(QVBoxLayout*& lay);

namespace {
const QColor kPiece("#ff9a3c"), kCutter("#5bd1ff"), kBad("#ff5d6c"), kHandle("#c792ff");
// cores dos contornos (o 1º continua laranja, como antes)
const QColor kPalette[] = {QColor("#ff9a3c"), QColor("#5fe08a"), QColor("#c792ff"), QColor("#ffd84a"), QColor("#ff6fb1"), QColor("#4ac8c8"),
                           QColor("#b5e550"), QColor("#ff7a5c")};
void appendMesh(Mesh& d, const Mesh& m) {
  uint32_t o = uint32_t(d.V.size());
  d.V.insert(d.V.end(), m.V.begin(), m.V.end());
  d.F.reserve(d.F.size() + m.F.size());
  for (uint32_t f : m.F) d.F.push_back(f + o);
}
}

ContourTool::~ContourTool() = default;

QString ContourTool::onboarding() const {
  return "<b>Pontos:</b> clique sobre a peça; o traço <b>segue a superfície</b> entre os pontos.<br>"
         "<b>Laço livre:</b> segure e desenhe em volta da parte (ex.: o braço).<br>"
         "Feche clicando no <b>primeiro ponto</b> (ou Enter). Clique em <b>Prévia</b> (F5) para calcular o recorte e em "
         "<b>Editar prévia</b> para ajustar bojo, profundidade, tampa, fenda… <b>Recortar</b> (Enter) funciona com ou sem prévia; "
         "Esc descarta.<br>Linha aberta: <b>Terminar linha</b> (Shift+Enter) corta como uma faca curva.<br>"
         "Os contornos valem só enquanto esta ferramenta está aberta.";
}
QList<MouseHint> ContourTool::hints() const {
  if (previewActive())
    return {{"LMB", "Arrastar ponto/alça · clicar no traço insere · clicar na peça: novo contorno"}, {"RMB", "Apagar ponto"},
            {"Enter", cs_.size() > 1 ? "Recortar todos" : "Recortar"}, {"Esc", cs_.size() > 1 ? "Excluir contorno" : "Descartar"},
            {"F5", previewStale() ? "Atualizar prévia" : "Prévia"}, {"Shift+N", "Novo contorno"}, {"C", "Canto/suave (sobre o ponto)"},
            {"I", "Inverter lado"}, {"Ctrl+Z", "Desfazer edição"}};
  if (lasso_) return {{"LMB", "Desenhar laço (segure)"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fechar"}, {"Esc", "Limpar"}};
  return {{"LMB", "Adicionar / arrastar ponto"}, {"RMB", "Apagar ponto"}, {"Enter", "Fechar laço"}, {"Shift+Enter", "Terminar linha"},
          {"Backspace", "Desfazer ponto"}};
}

void ContourTool::activate() {
  // sessão nova: sempre começa do zero (nenhum contorno, nenhuma prévia, nada para "voltar" do recorte anterior)
  endSession();
}
void ContourTool::deactivate() {
  // sair da ferramenta encerra a sessão (a janela já perguntou se havia contornos)
  endSession();
}
QString ContourTool::sessionDetail() const {
  int n = 0;
  for (int k = 0; k < int(cs_.size()); ++k)
    if (!(k == cur_ ? pts_ : cs_[k].pts).empty()) ++n;
  return QString("%1 contorno(s) marcado(s). Os contornos, a prévia e o “Reaplicar fenda” só existem enquanto a ferramenta "
                 "Contorno está aberta: ao sair eles são descartados e, ao voltar, a ferramenta começa do zero.\n"
                 "As peças já recortadas não mudam.").arg(n);
}
void ContourTool::endSession() {
  stash_ = {};
  editOpen_ = false;
  hasPrevOnce_ = false;
  previewComputes_ = 0;
  clear();
  syncPanel();
}
void ContourTool::discardAll() {
  stash_ = {};  // excluir é de vez: o Ctrl+Z do documento não traz estes contornos de volta
  clear();
}

void ContourTool::clear() {
  applied_.reset();
  appliedUids_.clear();
  cs_.assign(1, CState{});
  cs_[0].uid = nextUid_++;
  cur_ = 0;
  nextNum_ = 2;
  nextColor_ = 1;
  many_.reset();
  manyUids_.clear();
  reqUids_.clear();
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
  if (computing_ && cancelFlag_) cancelFlag_->store(true);  // o resultado em andamento é ignorado
  ++computeTok_;
  computing_ = pending_ = false;
  progDone_ = progTotal_ = 0;
  refreshList();
  updateUi();
  refresh();
}

void ContourTool::docChanged() {
  if (partId_ >= 0) {
    int i = doc()->indexOf(partId_);
    // a peça pode mostrar a malha original (mesh_) ou a fenda aplicada (applied_): nos dois casos os contornos continuam
    if (i < 0 || (doc()->part(i)->mesh != mesh_ && !(applied_ && doc()->part(i)->mesh == applied_))) clear();
    else { updateUi(); return; }
  }
  tryRestoreStash();
}

bool ContourTool::isApplied() const {
  if (!applied_ || partId_ < 0) return false;
  int i = doc()->indexOf(partId_);
  return i >= 0 && doc()->part(i)->mesh == applied_;
}

void ContourTool::tryRestoreStash() {
  // depois de desfazer um recorte: a peça original voltou → os contornos voltam para ajustar e recortar de novo
  if (stash_.partId < 0 || anyPts() || stash_.cs.empty()) return;
  int i = doc()->indexOf(stash_.partId);
  if (i < 0 || doc()->part(i)->mesh != stash_.base) return;
  partId_ = stash_.partId;
  mesh_ = stash_.base;
  sc_.reset();
  ctx_.reset();
  ensureCtx();
  cs_ = stash_.cs;
  for (auto& c : cs_) {
    nextUid_ = std::max(nextUid_, c.uid + 1);
    c.segs = segsFor(c);
  }
  undo_.clear();
  redo_.clear();
  loadActive(std::clamp(stash_.cur, 0, int(cs_.size()) - 1));
  changed();
  toast("Recorte desfeito: os contornos voltaram — ajuste e recorte de novo", 1);
}

void ContourTool::setSlit(bool on) {
  prm_.slit = on;
  syncPanel();
  changed();
  status(on ? "Fenda: recorta sem separar a peça (a peça continua uma só)" : "Corte normal: separa as partes");
}

void ContourTool::fitActive() {
  if (!previewActive() || !mesh_) return;
  ensureCtx();
  auto ctx = ctx_;
  auto c = ctrls();
  auto P = params();
  int uid = cs_[cur_].uid;
  mw_->run<lc::FitResult>("Ajustando a fenda", [ctx, c, P]() { return lc::fitJoined(*ctx, c, P); },
                          [this, uid](lc::FitResult& f, double) {
                            if (cs_[cur_].uid != uid) return;
                            if (!f.ok) { toast("Não deu para manter unida: " + QString::fromStdString(f.note), 3); return; }
                            prm_.mode = f.params.mode;
                            prm_.depth = f.params.depth;
                            prm_.slitMarginA = f.params.slitMarginA;
                            prm_.slitMarginB = f.params.slitMarginB;
                            syncPanel();
                            changed();
                            requestPreview();
                            toast("Fenda ajustada para manter a peça inteira ✓ (" + QString::fromStdString(f.note) + ")", 1);
                          });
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
  if (partId_ < 0 || !anyPts()) {
    if (part->id != partId_ || part->mesh != mesh_) {
      partId_ = part->id;
      mesh_ = part->mesh;
      sc_.reset();
      ctx_.reset();
    }
    ensureCtx();
    doc()->select(h.part);
  } else if (part->id != partId_) {
    status(cs_.size() > 1 ? "Todos os contornos precisam estar na mesma peça" : "Todos os pontos precisam estar na mesma peça");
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

// ------------------------------------------------------------------ vários contornos (v1.4)
QString ContourTool::nameOf(int k) const {
  if (k < 0 || k >= int(cs_.size())) return {};
  return cs_[k].name.isEmpty() ? QString("Contorno %1").arg(k + 1) : cs_[k].name;
}
QColor ContourTool::colorOf(int k) const {
  if (k < 0 || k >= int(cs_.size())) return kPiece;
  return kPalette[size_t(cs_[k].color) % (sizeof(kPalette) / sizeof(kPalette[0]))];
}
QString ContourTool::freeName() const {  // menor "Contorno N" livre (N ≥ quantidade + 1)
  for (int n = int(cs_.size()) + 1;; ++n) {
    QString c = QString("Contorno %1").arg(n);
    bool used = false;
    for (int k = 0; k < int(cs_.size()); ++k) used |= nameOf(k) == c;
    if (!used) return c;
  }
}
int ContourTool::freeColor() const {
  int np = int(sizeof(kPalette) / sizeof(kPalette[0]));
  for (int c = 0; c < np; ++c) {
    bool used = false;
    for (auto& s : cs_) used |= s.color % np == c;
    if (!used) return c;
  }
  return int(cs_.size());
}
bool ContourTool::ready(const CState& s) { return (s.closed && s.pts.size() >= 3) || (s.line && s.pts.size() >= 2); }
bool ContourTool::anyPts() const {
  if (!pts_.empty()) return true;
  for (int k = 0; k < int(cs_.size()); ++k)
    if (k != cur_ && !cs_[k].pts.empty()) return true;
  return false;
}
std::vector<lc::Ctrl> ContourTool::ctrlsOf(const std::vector<Pt>& pts) {
  std::vector<lc::Ctrl> c;
  c.reserve(pts.size());
  for (auto& q : pts) c.push_back({q.p, q.tri, q.corner, q.custom, q.hin, q.hout});
  return c;
}
lc::Params ContourTool::paramsOf(const CState& s) {
  lc::Params P = s.prm;
  P.closed = s.closed;
  P.dir = s.dirMode == 0 ? s.dirVec : vec3(0);
  return P;
}
std::vector<ContourTool::CState> ContourTool::states() const {
  std::vector<CState> S = cs_;
  CState& a = S[size_t(cur_)];
  a.pts = pts_;
  a.closed = closed_;
  a.line = lineDone_;
  a.prm = prm_;
  a.dirMode = dirMode_;
  a.dirVec = dirVec_;
  a.segs = segs_;
  return S;
}
void ContourTool::storeActive() { cs_ = states(); }
ContourTool::Snap ContourTool::snapshot() const {
  Snap s{states(), cur_};
  for (auto& c : s.cs) c.segs.clear();  // o traço é refeito ao voltar
  return s;
}
std::vector<std::vector<vec3>> ContourTool::segsFor(const CState& st) {
  std::vector<std::vector<vec3>> out;
  if (st.pts.size() < 2 || !mesh_) return out;
  ensureCtx();
  std::vector<vec3> line;
  if (st.prm.path != lc::Path::Straight) {
    auto pr = lc::buildPath(*ctx_, ctrlsOf(st.pts), paramsOf(st));
    line = pr.pts;
  }
  if (line.size() < 2) for (auto& q : st.pts) line.push_back(q.p);
  if (st.closed && !line.empty()) line.push_back(line.front());
  out.push_back(std::move(line));
  return out;
}
std::shared_ptr<lc::Result> ContourTool::activePrev() const {
  if (!many_) return nullptr;
  int uid = cs_[size_t(cur_)].uid;
  for (size_t j = 0; j < manyUids_.size() && j < many_->per.size(); ++j)
    if (manyUids_[j] == uid) return std::shared_ptr<lc::Result>(many_, &many_->per[j]);
  return nullptr;
}
void ContourTool::loadActive(int k) {
  if (k < 0 || k >= int(cs_.size())) return;
  cur_ = k;
  const CState& a = cs_[size_t(k)];
  pts_ = a.pts;
  closed_ = a.closed;
  lineDone_ = a.line;
  prm_ = a.prm;
  dirMode_ = a.dirMode;
  dirVec_ = a.dirVec;
  hoverPt_ = hoverSeg_ = hoverHandle_ = dragPt_ = dragHandle_ = selPt_ = lastInserted_ = -1;
  drawing_ = false;
  retrace();
  prev_ = activePrev();
  if (many_) gpuDirty_ = true;  // a superfície de corte mostrada é a do selecionado
  syncPanel();
  refreshList();
  updateUi();
  emit hintsChanged();
  refresh();
}
void ContourTool::selectContour(int k) {
  if (k < 0 || k >= int(cs_.size()) || k == cur_) return;
  storeActive();
  loadActive(k);
  status(QString("%1 selecionado — os ajustes à direita valem só para ele").arg(nameOf(k)));
}
int ContourTool::contourAt(const QPointF& p) const {
  int best = -1;
  double bd = 9;
  for (int k = 0; k < int(cs_.size()); ++k) {
    if (k == cur_ || !cs_[k].visible) continue;
    for (auto& q : cs_[k].pts) {
      QPointF s;
      if (!vp()->project(q.p, s)) continue;
      double d = std::hypot(s.x() - p.x(), s.y() - p.y());
      if (d < bd) { bd = d; best = k; }
    }
    for (auto& sg : cs_[k].segs)
      for (size_t i = 0; i + 1 < sg.size(); ++i) {
        QPointF a, b;
        if (!vp()->project(sg[i], a) || !vp()->project(sg[i + 1], b)) continue;
        QPointF ab = b - a, ap = p - a;
        double l2 = QPointF::dotProduct(ab, ab);
        double t = l2 > 0 ? std::clamp(QPointF::dotProduct(ap, ab) / l2, 0.0, 1.0) : 0;
        QPointF q = a + ab * t;
        double d = std::hypot(q.x() - p.x(), q.y() - p.y());
        if (d < bd) { bd = d; best = k; }
      }
  }
  return best;
}
void ContourTool::newContour() {
  if (pts_.empty()) { status("O contorno atual ainda está vazio — clique sobre a peça para desenhá-lo"); return; }
  pushUndo();
  storeActive();
  bool wasOpen = !ready(cs_[size_t(cur_)]);
  CState n;
  n.prm = prm_;
  n.prm.flip = false;
  n.dirMode = dirMode_;
  n.dirVec = dirVec_;
  n.name = freeName();
  n.color = freeColor();
  n.uid = nextUid_++;
  cs_.push_back(n);
  loadActive(int(cs_.size()) - 1);
  toast(QString("%1: clique (ou desenhe o laço) sobre a peça — os outros contornos ficam guardados%2")
            .arg(nameOf(cur_))
            .arg(wasOpen ? "\nAtenção: o contorno anterior ficou aberto e não será recortado" : ""), 1);
}
void ContourTool::removeActive() {
  if (cs_.size() <= 1) { discardAll(); status("Contorno excluído"); return; }
  pushUndo();
  storeActive();
  QString nm = nameOf(cur_);
  cs_.erase(cs_.begin() + cur_);
  loadActive(std::min(cur_, int(cs_.size()) - 1));
  schedulePreview();
  status(nm + " excluído");
}
void ContourTool::duplicateActive(bool mirrorX) {
  if (pts_.empty() || !mesh_) { toast("Nada para duplicar: desenhe um contorno", 2); return; }
  storeActive();
  CState n = cs_[size_t(cur_)];
  if (mirrorX) {
    ensureCtx();
    AABB bb = mesh_->bbox();
    auto m = lc::mirrored(*ctx_, ctrlsOf(n.pts), 0, (bb.lo.x + bb.hi.x) * 0.5f);
    if (m.size() < 2) { toast("Não foi possível espelhar sobre a peça", 2); return; }
    n.pts.clear();
    for (auto& q : m) n.pts.push_back({q.p, q.tri, q.corner, q.custom, q.hin, q.hout});
  }
  pushUndo();
  n.name = nameOf(cur_) + (mirrorX ? " espelhado" : " (cópia)");
  n.color = freeColor();
  n.uid = nextUid_++;
  n.visible = true;
  cs_.push_back(n);
  loadActive(int(cs_.size()) - 1);
  schedulePreview();
  toast(mirrorX ? "Contorno espelhado em X como novo contorno ✓ (ex.: o outro braço)" : "Contorno duplicado ✓", 1);
}
void ContourTool::applyToAll() {
  storeActive();
  for (auto& c : cs_) {
    c.prm = prm_;
    c.dirMode = dirMode_;
    c.dirVec = dirVec_;
  }
  for (int k = 0; k < int(cs_.size()); ++k)
    if (k != cur_) cs_[k].segs = segsFor(cs_[k]);
  schedulePreview();
  updateUi();
  toast(QString("Ajustes de %1 aplicados a todos os %2 contornos ✓").arg(nameOf(cur_)).arg(cs_.size()), 1);
}
void ContourTool::setContourVisible(int k, bool v) {
  if (k < 0 || k >= int(cs_.size()) || cs_[k].visible == v) return;
  storeActive();
  cs_[k].visible = v;
  schedulePreview();
  refreshList();
  updateUi();
  refresh();
  status(v ? nameOf(k) + " visível (entra no recorte)" : nameOf(k) + " oculto (fica fora do recorte)");
}
void ContourTool::renameContour(int k, const QString& name) {
  if (k < 0 || k >= int(cs_.size())) return;
  QString n = name.trimmed();
  if (n.isEmpty() || n == nameOf(k)) { refreshList(); return; }
  cs_[k].name = n;
  refreshList();
  updateUi();
  refresh();
}
void ContourTool::reattach(std::vector<CState> left) {
  // depois de "recortar só o selecionado": os outros contornos passam para a peça que ficou (resto)
  const auto& sel = doc()->selection();
  if (sel.empty() || left.empty()) return;
  int idx = sel.front();
  const Part* part = doc()->part(idx);
  if (!part) return;
  partId_ = part->id;
  mesh_ = part->mesh;
  sc_.reset();
  ctx_.reset();
  ensureCtx();
  float r = mesh_->bbox().diag();
  std::vector<CState> keep;
  for (auto& st : left) {
    std::vector<Pt> np;
    for (auto q : st.pts) {
      vec3 sp;
      int t = ctx_->closest(q.p, r * 0.05f, &sp);
      if (t < 0) continue;
      q.p = sp;
      q.tri = t;
      np.push_back(q);
    }
    if (np.size() < 2) continue;
    st.pts = np;
    if (st.pts.size() < 3) st.closed = false;
    keep.push_back(st);
  }
  if (keep.empty()) return;
  cs_ = keep;
  for (auto& c : cs_) {
    nextUid_ = std::max(nextUid_, c.uid + 1);
    nextColor_ = std::max(nextColor_, c.color + 1);
  }
  nextNum_ = int(cs_.size()) + 2;
  for (auto& c : cs_) c.segs = segsFor(c);
  doc()->select(idx);
  loadActive(0);
  changed();
}
void ContourTool::refreshList() {
  if (!list_) return;
  QSignalBlocker b(list_);
  list_->clear();
  for (int k = 0; k < int(cs_.size()); ++k) {
    const CState& c = cs_[k];
    bool rd = k == cur_ ? previewActive() : ready(c);
    size_t np = k == cur_ ? pts_.size() : c.pts.size();
    QString st = np == 0 ? "vazio" : rd ? "pronto" : "aberto";
    int uid = c.uid;
    for (size_t j = 0; many_ && j < manyUids_.size() && j < many_->per.size(); ++j)
      if (manyUids_[j] == uid) {
        if (!many_->per[j].ok) st = "✗ erro";
        else if (many_->per[j].slit && many_->per[j].separates) st = "✗ separaria";
        else if (j < many_->overlap.size() && !many_->overlap[j].empty()) st = "⚠ sobreposição";
        else st = "✓ ok";
      }
    QPixmap px(14, 14);
    px.fill(Qt::transparent);
    {
      QPainter pp(&px);
      pp.setRenderHint(QPainter::Antialiasing);
      pp.setPen(Qt::NoPen);
      pp.setBrush(colorOf(k));
      pp.drawEllipse(QRectF(1, 1, 12, 12));
    }
    auto* it = new QListWidgetItem(QIcon(px), nameOf(k));
    it->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable | Qt::ItemIsUserCheckable);
    it->setCheckState(c.visible ? Qt::Checked : Qt::Unchecked);
    it->setToolTip(QString("%1 · %2 ponto(s) · %3\nMarque/desmarque para mostrar/ocultar · duplo clique renomeia").arg(nameOf(k)).arg(np).arg(st));
    it->setData(Qt::UserRole, st);
    list_->addItem(it);
  }
  list_->setCurrentRow(cur_);
  list_->setFixedHeight(std::min(6, std::max(2, int(cs_.size()))) * 26 + 8);
}

// ------------------------------------------------------------------ edição / sessão
void ContourTool::pushUndo() {
  undo_.push_back(snapshot());
  if (undo_.size() > 200) undo_.erase(undo_.begin());
  redo_.clear();
}

bool ContourTool::localUndo(bool redo) {
  if (!mesh_) return false;
  auto& from = redo ? redo_ : undo_;
  auto& to = redo ? undo_ : redo_;
  if (from.empty()) return false;
  to.push_back(snapshot());
  Snap s = from.back();
  from.pop_back();
  // geometria e lista de contornos voltam; os ajustes de quem ainda existe ficam como estão (igual à 1.3)
  auto now = states();
  for (auto& c : s.cs)
    for (auto& n : now)
      if (n.uid == c.uid) { c.prm = n.prm; c.dirMode = n.dirMode; c.dirVec = n.dirVec; c.name = n.name; c.visible = n.visible; }
  cs_ = s.cs;
  cur_ = std::clamp(s.cur, 0, int(cs_.size()) - 1);
  for (int k = 0; k < int(cs_.size()); ++k)
    if (k != cur_) cs_[k].segs = segsFor(cs_[k]);
  {
    const CState& a = cs_[cur_];
    pts_ = a.pts;
    closed_ = a.closed;
    lineDone_ = a.line;
    prm_ = a.prm;
    dirMode_ = a.dirMode;
    dirVec_ = a.dirVec;
  }
  hoverPt_ = hoverSeg_ = hoverHandle_ = -1;
  dragPt_ = dragHandle_ = -1;
  syncPanel();
  refreshList();
  schedulePreview();
  if (selPt_ >= int(pts_.size())) selPt_ = -1;
  changed();
  emit hintsChanged();
  status(redo ? "Refazer (contorno)" : "Desfazer (contorno)");
  return true;
}

void ContourTool::changed(bool push) {
  if (push) pushUndo();
  retrace();
  bool act = previewActive() && pts_.size() >= (closed_ ? 3u : 2u);
  bool others = false;
  for (int k = 0; k < int(cs_.size()); ++k)
    if (k != cur_ && cs_[k].visible && ready(cs_[k])) others = true;
  int uid = cs_[cur_].uid;
  bool wasIn = std::find(reqUids_.begin(), reqUids_.end(), uid) != reqUids_.end();
  if (act || wasIn) schedulePreview();  // o contorno aberto (desenhando) não refaz a prévia dos outros
  else if (!others) {
    ++gen_;
    prev_.reset();
    many_.reset();
    manyUids_.clear();
    reqUids_.clear();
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
  if (pts_.empty()) {
    if (cs_.size() > 1) {  // com vários contornos, só este fica vazio
      changed();
      emit hintsChanged();
      return;
    }
    discardAll();
    return;
  }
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
  toast("Contorno fechado ✓ — clique em Prévia (F5) para ver o recorte, ou em Recortar (Enter)", 1);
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
  toast("Linha pronta ✓ — Prévia (F5) mostra a faca atravessando a peça; Recortar (Enter) aplica", 1);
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
  // a prévia é MANUAL: mexer nos pontos ou nos ajustes só marca a prévia como desatualizada.
  // (com "Atualizar automaticamente" ligado, recalcula com um pequeno atraso)
  ++gen_;
  if (!autoPreview_ || !hasPrevOnce_) {
    if (debounce_) debounce_->stop();
    return;
  }
  if (!debounce_) {
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    debounce_->setInterval(140);
    connect(debounce_, &QTimer::timeout, this, &ContourTool::startCompute);
  }
  debounce_->start();
}

void ContourTool::startCompute() {
  if (!mesh_) return;
  if (computing_) { pending_ = true; return; }
  auto S = states();
  std::vector<lc::Job> jobs;
  std::vector<int> uids;
  std::vector<std::string> names;
  for (int k = 0; k < int(S.size()); ++k) {
    names.push_back(nameOf(k).toStdString());
    if (!S[k].visible || !ready(S[k])) continue;
    jobs.push_back({ctrlsOf(S[k].pts), paramsOf(S[k]), k});
    uids.push_back(S[k].uid);
  }
  reqUids_ = uids;
  if (jobs.empty()) {
    many_.reset();
    manyUids_.clear();
    prev_.reset();
    prevGen_ = gen_;
    gpuHas_ = false;
    updateUi();
    refresh();
    return;
  }
  ensureCtx();
  computing_ = true;
  pending_ = false;
  ++previewComputes_;
  progDone_ = 0;
  progTotal_ = int(jobs.size());
  auto ctx = ctx_;
  uint64_t g = gen_;
  uint64_t tok = ++computeTok_;
  auto cancel = std::make_shared<std::atomic<bool>>(false);
  cancelFlag_ = cancel;
  QPointer<ContourTool> self(this);
  MainWindow* mw = mw_;
  (void)QtConcurrent::run([ctx, jobs, names, uids, g, tok, cancel, self, mw] {
    lc::Progress prog = [cancel, self, mw, tok](int k, int n) {
      if (cancel->load()) return false;
      QMetaObject::invokeMethod(mw, [self, tok, k, n] {
        if (!self || tok != self->computeTok_) return;
        self->progDone_ = k;
        self->progTotal_ = n;
        self->updatePreviewUi();
        self->refresh();
      }, Qt::QueuedConnection);
      return true;
    };
    auto r = std::make_shared<lc::ManyResult>(lc::computeMany(*ctx, jobs, names, prog));
    QMetaObject::invokeMethod(mw, [self, r, g, tok, uids] {
      if (!self || tok != self->computeTok_) return;  // cancelada ou contornos descartados
      self->computing_ = false;
      if (!r->cancelled) {
        // guarda mesmo se o contorno mudou enquanto calculava: aparece como "prévia desatualizada"
        self->many_ = r;
        self->manyUids_ = uids;
        self->prev_ = self->activePrev();
        self->prevGen_ = g;
        self->gpuDirty_ = true;
        self->hasPrevOnce_ = true;
      }
      bool again = self->pending_ || (self->autoPreview_ && g != self->gen_);
      self->pending_ = false;
      if (again && (!self->debounce_ || !self->debounce_->isActive())) self->startCompute();
      self->refreshList();
      self->updateUi();
      self->refresh();
    }, Qt::QueuedConnection);
  });
  updateUi();
}

void ContourTool::requestPreview() {
  storeActive();
  bool any = false;
  for (auto& c : states()) any |= c.visible && ready(c);
  if (!mesh_ || !any) {
    toast("Feche o contorno (ou termine a linha) para calcular a prévia", 2);
    return;
  }
  if (debounce_) debounce_->stop();
  if (computing_) { pending_ = true; return; }
  startCompute();
}

void ContourTool::cancelPreview() {
  if (!computing_) return;
  if (cancelFlag_) cancelFlag_->store(true);
  ++computeTok_;  // o resultado que ainda chegar é ignorado
  computing_ = pending_ = false;
  updateUi();
  refresh();
  status("Prévia cancelada");
}

void ContourTool::setEditOpen(bool open) {
  editOpen_ = open;
  updatePreviewUi();
  if (open && editCard_) mw_->revealInPanel(editCard_);
}

void ContourTool::setAutoPreview(bool on) {
  autoPreview_ = on;
  if (autoT_) { QSignalBlocker b(autoT_); autoT_->setChecked(on); }
  if (on && previewActive() && !previewFresh() && hasPrevOnce_) requestPreview();
  if (!on && debounce_) debounce_->stop();
  updatePreviewUi();
}

void ContourTool::updatePreviewUi() {
  int nReady = 0;
  for (int k = 0; k < int(cs_.size()); ++k)
    if ((k == cur_ ? previewActive() : ready(cs_[k])) && cs_[k].visible) ++nReady;
  bool fresh = previewFresh(), stale = previewStale() && !computing_;
  auto setText = [](QPushButton* b, const QString& t) {
    if (!b) return;
    if (b->text().isEmpty() && b->property("fullText").isValid()) { b->setProperty("fullText", t); b->setToolTip(t); }  // barra compacta
    else b->setText(t);
  };
  QString bt = computing_ ? QString("Calculando…") : fresh ? QString("Prévia atualizada ✓") : stale ? QString("Atualizar prévia  (F5)") : QString("Prévia  (F5)");
  if (prevBtn_) {
    setText(prevBtn_, bt);
    prevBtn_->setEnabled(nReady > 0 && !computing_ && !fresh);
  }
  if (prevBtn2_) {
    setText(prevBtn2_, computing_ ? QString("Cancelar") : stale ? QString("Atualizar") : QString("Prévia"));
    prevBtn2_->setEnabled(computing_ || (nReady > 0 && !fresh));
    prevBtn2_->setToolTip(computing_ ? "Cancela o cálculo da prévia (F5)" : "Calcula a prévia do recorte agora (F5)");
  }
  if (cancelPrevBtn_) cancelPrevBtn_->setVisible(computing_);
  if (prevProg_) prevProg_->setVisible(computing_);
  if (prevInfo_) {
    QString t;
    if (computing_) t = progTotal_ > 1 ? QString("⏳ Calculando a prévia… contorno %1 de %2").arg(std::min(progDone_ + 1, progTotal_)).arg(progTotal_)
                                       : QString("⏳ Calculando a prévia…");
    else if (fresh) t = "<span style='color:#7be495'>✓ Prévia atualizada</span>";
    else if (stale) t = "<span style='color:#ffb04a'>⚠ Prévia desatualizada</span> — os pontos ou ajustes mudaram. Clique em "
                        "<b>Atualizar prévia</b>.";
    else if (nReady > 0) t = "Clique em <b>Prévia</b> para calcular o recorte (só quando você pedir — mover pontos fica leve). "
                             "<b>Recortar</b> também funciona sem prévia.";
    else t = "Feche o laço (ou termine a linha) e clique em <b>Prévia</b> para ver o recorte.";
    prevInfo_->setText(t);
  }
  bool canEdit = hasPrevOnce_ || anyPts();
  if (editBtn_) {
    editBtn_->setVisible(hasPrevOnce_);
    editBtn_->setText(editOpen_ ? "Fechar edição da prévia" : "Editar prévia");
  }
  if (editBtn2_) {
    editBtn2_->setVisible(hasPrevOnce_);
    setText(editBtn2_, editOpen_ ? QString("Fechar edição") : QString("Editar"));
  }
  if (editCard_) editCard_->setVisible(editOpen_ && canEdit);
  if (bar_) vp()->layoutOverlaysPublic();
}

const GpuMesh* ContourTool::overrideGpu(int i) {
  const Part* p = doc()->part(i);
  if (!p || p->id != partId_ || !gpuHas_ || !many_ || !restGpu_.verts || prevGen_ != gen_) return nullptr;  // desatualizada: some
  return &restGpu_;
}

void ContourTool::apply() { applyJobs(false); }
void ContourTool::applySelected() { applyJobs(true); }

void ContourTool::applyJobs(bool onlySel) {
  storeActive();
  auto S = states();
  std::vector<lc::Job> jobs;
  std::vector<int> uids;
  std::vector<std::string> names;
  int skipped = 0;
  for (int k = 0; k < int(S.size()); ++k) names.push_back(nameOf(k).toStdString());
  if (onlySel) {
    // fendas já aplicadas (editáveis) continuam valendo
    bool app = isApplied();
    for (int k = 0; k < int(S.size()); ++k) {
      bool was = app && std::find(appliedUids_.begin(), appliedUids_.end(), S[k].uid) != appliedUids_.end();
      if ((k == cur_ || (was && S[k].visible)) && ready(S[k])) { jobs.push_back({ctrlsOf(S[k].pts), paramsOf(S[k]), k}); uids.push_back(S[k].uid); }
    }
  } else {
    for (int k = 0; k < int(S.size()); ++k) {
      if (S[k].visible && ready(S[k])) { jobs.push_back({ctrlsOf(S[k].pts), paramsOf(S[k]), k}); uids.push_back(S[k].uid); }
      else if (!S[k].pts.empty()) ++skipped;
    }
  }
  if (jobs.empty()) {
    toast(cs_.size() > 1 && !onlySel ? "Nenhum contorno pronto: feche um contorno (ou termine a linha) antes de recortar"
                                     : "Feche o contorno (ou termine a linha) antes de recortar", 2);
    return;
  }
  int i = doc()->indexOf(partId_);
  if (i < 0 || !mesh_) return;
  // contornos que não entram neste corte continuam na próxima peça
  std::vector<CState> left;
  for (auto& st : S)
    if (std::find(uids.begin(), uids.end(), st.uid) == uids.end() && !st.pts.empty()) left.push_back(st);
  int id = partId_;
  bool multi = cs_.size() > 1;
  QStringList jn;
  for (auto& j : jobs) jn << nameOf(j.id);
  auto done = [this, id, uids, left, multi, skipped, jn](lc::ManyResult& m, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0) return;
    if (!m.ok) {
      many_ = std::make_shared<lc::ManyResult>(m);
      manyUids_ = uids;
      prev_ = activePrev();
      prevGen_ = gen_;
      gpuHas_ = false;
      refreshList();
      updateUi();
      refresh();
      std::string hint;
      for (auto& r : m.per)
        if (!r.ok && !r.error.empty()) { hint = r.hint; break; }
      QString err = QString::fromStdString(m.error);
      if (!multi && m.per.size() == 1 && !m.per[0].error.empty()) err = QString::fromStdString(m.per[0].error);
      if (m.error.find("separaria") != std::string::npos)
        hint = "Use “Reduzir até ficar unida”, diminua a profundidade, aumente a margem ou troque para o corte normal.";
      toast("Não foi possível recortar: " + err + (hint.empty() ? "" : "\n" + QString::fromStdString(hint)), 3);
      return;
    }
    QString nm = doc()->part(i)->name;
    bool solid = true;
    for (auto& r : m.per) solid &= r.slit ? r.restSolid : (r.pieceSolid && r.restSolid);
    bool allSlit = !m.per.empty();
    for (auto& r : m.per) allSlit &= r.slit;
    if (allSlit && m.parts.size() == 1) {
      // fenda: a MESMA peça (mesmo nome, cor, pasta) recebe a fenda; os contornos continuam editáveis
      bool again = isApplied();
      auto np = share(std::move(m.parts[0].mesh));
      stash_ = {id, mesh_, states(), cur_};
      applied_ = np;
      appliedUids_ = uids;
      doc()->begin(again ? "Reajustar fenda" : uids.size() > 1 ? QString("Fendas (%1)").arg(uids.size()) : QString("Fenda"));
      doc()->setMeshPtr(i, np);
      gpuDirty_ = true;
      refreshList();
      updateUi();
      refresh();
      toast(QString(again ? "Fenda reaplicada ✓" : "Fenda aplicada na mesma peça ✓") +
                (solid ? " — peça inteira e fechada" : " — uma parte ficou aberta (use Verificar e reparar)") +
                "\nOs contornos continuam editáveis: ajuste a folga e clique em Reaplicar (Ctrl+Z desfaz)",
            solid ? 1 : 2);
      return;
    }
    stash_ = {id, mesh_, states(), cur_};
    std::vector<std::pair<Mesh, QString>> out;
    int nr = 0;
    for (auto& pt : m.parts) {
      QString n;
      if (pt.from < 0) n = nr++ ? QString("%1 %2").arg(nm).arg(nr) : nm;
      else if (!multi) n = nm + " recorte";
      else n = nm + " recorte – " + (pt.from < jn.size() ? jn[pt.from] : QString::number(pt.from + 1));
      out.push_back({std::move(pt.mesh), n});
    }
    size_t nparts = out.size();
    mw_->replaceWith(i, std::move(out), uids.size() > 1 ? QString("Corte por contornos (%1)").arg(uids.size()) : QString("Corte por contorno"));
    clear();
    if (!left.empty()) reattach(left);
    QString more = left.empty() ? QString() : QString("\n%1 contorno(s) não recortado(s) continuam na peça").arg(left.size());
    if (skipped && left.empty()) more += QString("\n%1 contorno(s) aberto(s)/oculto(s) ignorado(s)").arg(skipped);
    if (uids.size() > 1) {
      if (solid) toast(QString("Recorte feito: %1 contornos → %2 peças fechadas ✓ (%3 s)").arg(uids.size()).arg(nparts).arg(secs, 0, 'f', 2) + more, 1);
      else toast("Recorte feito, mas uma das partes ficou aberta — use Verificar e reparar" + more, 2);
    } else {
      if (solid) toast(QString("Recorte feito: peças fechadas e com encaixe perfeito ✓ (%1 s)").arg(secs, 0, 'f', 2) + more, 1);
      else toast("Recorte feito, mas uma das partes ficou aberta — use Verificar e reparar" + more, 2);
    }
  };
  if (many_ && prevGen_ == gen_ && !computing_ && manyUids_ == uids) {  // exatamente o que está na prévia
    lc::ManyResult r = *many_;
    done(r, 0.0);
    return;
  }
  ensureCtx();
  auto ctx = ctx_;
  mw_->run<lc::ManyResult>(uids.size() > 1 ? "Corte por contornos" : "Corte por contorno",
                           [ctx, jobs, names]() { return lc::computeMany(*ctx, jobs, names); }, done);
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
  if (previewActive()) {
    // contorno atual pronto: clicar em outro contorno o seleciona; clicar na peça começa um contorno novo.
    // (enquanto o atual está aberto, os outros contornos são ignorados: ele só fecha no próprio 1º ponto)
    int oc = contourAt(pos);
    if (oc >= 0) { selectContour(oc); return true; }
    Pt p;
    if (!hitPart(pos, p, true)) return false;
    newContour();
    pts_.push_back(p);
    if (lasso_) {
      drawing_ = true;
      lastLassoPx_ = pos;
      retrace();
      updateUi();
      return true;
    }
    selPt_ = 0;
    changed();
    return true;
  }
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
      else if (cs_.size() > 1) apply();
      return true;
    case Qt::Key_Backspace:
      if (!pts_.empty()) { pushUndo(); removePoint(int(pts_.size()) - 1); }
      return true;
    case Qt::Key_Escape:
      if (pts_.empty() && cs_.size() == 1) return false;
      if (cs_.size() > 1) removeActive();
      else {
        discardAll();
        status("Contorno descartado");
      }
      return true;
    case Qt::Key_F5:
      if (computing_) cancelPreview();
      else requestPreview();
      return true;
    case Qt::Key_Plus:
      newContour();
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
      if (shift) { newContour(); return true; }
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
    pieceN_ = 0;
    bool anyOk = false;
    if (many_)
      for (auto& r : many_->per) anyOk |= r.ok;
    if (many_ && anyOk) {
      size_t nj = manyUids_.size();
      Mesh rest;
      std::vector<Mesh> pieces(nj);
      auto add = [&](const lc::Part& pt) {
        if (pt.from < 0 || size_t(pt.from) >= nj) appendMesh(rest, pt.mesh);
        else appendMesh(pieces[size_t(pt.from)], pt.mesh);
      };
      for (auto& pt : many_->parts) add(pt);
      for (auto& pt : many_->dropped) add(pt);
      for (auto& pt : many_->slabs) add(pt);  // fenda: lâmina removida destacada na cor do contorno
      if (!rest.empty()) {
        R.upload(restGpu_, rest);
        while (pieceGpus_.size() < nj) pieceGpus_.push_back(std::make_unique<GpuMesh>());
        pieceCol_.assign(nj, kPiece);
        pieceOff_.assign(nj, vec3(0));
        for (size_t j = 0; j < nj; ++j) {
          if (pieces[j].empty()) { pieceGpus_[j]->verts = 0; continue; }
          R.upload(*pieceGpus_[j], pieces[j]);
          for (int k = 0; k < int(cs_.size()); ++k)
            if (cs_[k].uid == manyUids_[j]) pieceCol_[j] = colorOf(k);
          AABB pb = pieces[j].bbox();
          const auto& pr = many_->per[j].path;
          vec3 dir = pb.center() - pr.center;
          if (glm::length(dir) < 1e-4f) dir = pr.normal;
          if (glm::length(dir) < 1e-6f) dir = vec3(0, 0, 1);
          pieceOff_[j] = many_->per[j].slit ? vec3(0) : glm::normalize(dir) * (pb.diag() * 0.25f + 2.0f);
        }
        pieceN_ = int(nj);
        if (pieceN_ == 1) explodeOff_ = pieceOff_[0];
        cutterGpu_.verts = 0;
        if (prev_ && prev_->ok && !prev_->cutter.empty()) R.upload(cutterGpu_, prev_->cutter);
        gpuHas_ = true;
        refresh();  // a peça (resto) é trocada no próximo quadro
      }
    }
  }
  bool showPrev = gpuHas_ && many_ && prevGen_ == gen_;  // prévia desatualizada não é desenhada (aviso na vista)
  if (showPrev) {
    for (int j = 0; j < pieceN_; ++j) {
      if (!pieceGpus_[size_t(j)]->verts) continue;
      mat4 xf = glm::translate(mat4(1), pieceOff_[size_t(j)]);
      R.drawMesh(*pieceGpus_[size_t(j)], pieceCol_[size_t(j)], vp()->shade, 0, 1.0f, explode_ ? &xf : nullptr);
    }
    if (showCutter_ && prev_ && prev_->ok && !prev_->cutter.empty() && cutterGpu_.verts) {
      R.drawGhost(cutterGpu_, kCutter, 0.14f, false);
      R.drawGhost(cutterGpu_, kCutter, 0.38f, true);
    }
  }
  // os outros contornos (cada um na sua cor)
  for (int k = 0; k < int(cs_.size()); ++k) {
    if (k == cur_ || !cs_[k].visible) continue;
    QColor c = colorOf(k);
    for (auto& sg : cs_[k].segs)
      if (sg.size() >= 2) R.polyline(sg, c, 2.5f);
  }
  if (pts_.empty()) {
    R.flushLines(false, 0.28f, true);
    R.flushLines(true, 1.0f);
    return;
  }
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
  // outros contornos: pontos pequenos na cor do contorno + rótulo
  bool multi = cs_.size() > 1;
  for (int k = 0; multi && k < int(cs_.size()); ++k) {
    const auto& P = k == cur_ ? pts_ : cs_[k].pts;
    if (P.empty() || (!cs_[k].visible && k != cur_)) continue;
    QColor c = colorOf(k);
    if (k != cur_) {
      p.setPen(QPen(QColor(12, 14, 18), 1));
      p.setBrush(c);
      for (size_t i = 0; i < P.size(); ++i) {
        if (P.size() > 30 && i % 4) continue;
        QPointF s;
        if (vp()->project(P[i].p, s)) p.drawEllipse(s, 3.0, 3.0);
      }
    }
    QPointF s;
    if (!vp()->project(P[0].p, s)) continue;
    QString txt = nameOf(k) + (cs_[k].visible ? "" : " (oculto)");
    QFont f = p.font();
    f.setBold(k == cur_);
    p.setFont(f);
    QRectF br = p.fontMetrics().boundingRect(txt);
    br.moveTopLeft(s + QPointF(12, -28));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(16, 18, 24, 215));
    p.drawRoundedRect(br.adjusted(-7, -3, 7, 3), 6, 6);
    p.setPen(QPen(c, k == cur_ ? 2.0 : 1.2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(br.adjusted(-7, -3, 7, 3), 6, 6);
    p.setPen(c.lighter(130));
    p.drawText(br, Qt::AlignCenter, txt);
    f.setBold(false);
    p.setFont(f);
  }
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
  }
  // selo da prévia (no alto da vista): calculando / desatualizada
  QString badge;
  QColor bc;
  if (computing_) {
    badge = progTotal_ > 1 ? QString("Calculando a prévia… %1 de %2  (F5 cancela)").arg(std::min(progDone_ + 1, progTotal_)).arg(progTotal_)
                           : QString("Calculando a prévia…  (F5 cancela)");
    bc = QColor("#5bd1ff");
  } else if (previewStale() && previewActive()) {
    badge = "⚠ Prévia desatualizada — clique em Atualizar prévia (F5)";
    bc = QColor("#ffb04a");
  }
  if (!badge.isEmpty()) {
    QFont f = p.font();
    f.setBold(true);
    p.setFont(f);
    QRectF br = p.fontMetrics().boundingRect(badge);
    br.moveCenter(QPointF(vp()->width() / 2.0, 22));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(16, 18, 24, 225));
    p.drawRoundedRect(br.adjusted(-12, -5, 12, 5), 10, 10);
    p.setPen(QPen(bc, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(br.adjusted(-12, -5, 12, 5), 10, 10);
    p.setPen(bc.lighter(120));
    p.drawText(br, Qt::AlignCenter, badge);
    f.setBold(false);
    p.setFont(f);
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
  bool multi = cs_.size() > 1;
  if (multi) st = QString("<b style='color:%1'>%2</b> (%3 de %4) · ").arg(colorOf(cur_).name()).arg(nameOf(cur_).toHtmlEscaped()).arg(cur_ + 1).arg(cs_.size()) + st;
  int i = doc()->indexOf(partId_);
  if (i >= 0) st += "<br>Peça: <b>" + doc()->part(i)->name.toHtmlEscaped() + "</b>";
  if (info_) info_->setText(st);
  int nReady = 0;
  for (int k = 0; k < int(cs_.size()); ++k)
    if ((k == cur_ ? previewActive() : ready(cs_[k])) && cs_[k].visible) ++nReady;
  bool app = isApplied();
  if (cutBtn2_)
    cutBtn2_->setText(app ? QString("Reaplicar fenda  (Enter)")
                          : multi ? QString("Recortar todos (%1)  (Enter)").arg(nReady) : QString("Recortar  (Enter)"));
  if (cutBtn_) {
    QString tx = app ? "Reaplicar" : "Recortar";
    if (cutBtn_->text().isEmpty() && cutBtn_->property("fullText").isValid()) {  // barra compacta (só ícones)
      cutBtn_->setProperty("fullText", tx);
      cutBtn_->setToolTip(tx + " — aplica exatamente o que a prévia mostra (Enter)");
    } else
      cutBtn_->setText(tx);
  }
  bool sep = prev_ && prev_->ok && prev_->slit && prev_->separates && prevGen_ == gen_;
  if (fitBtn_) fitBtn_->setVisible(sep);
  if (normalBtn_) normalBtn_->setVisible(sep);
  if (cutSelBtn_) {
    cutSelBtn_->setVisible(multi);
    cutSelBtn_->setEnabled(previewActive());
  }
  if (closeBtn_) closeBtn_->setEnabled(!closed_ && !lineDone_ && pts_.size() >= 3);
  if (lineBtn_) lineBtn_->setEnabled(!closed_ && !lineDone_ && pts_.size() >= 2);
  bool can = previewActive() && !(prev_ && prevGen_ == gen_ && !prev_->ok);
  if (cutBtn_) cutBtn_->setEnabled(previewActive() || nReady > 0);
  if (cutBtn2_) cutBtn2_->setEnabled(previewActive() || nReady > 0);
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
      else d = pts_.empty() && multi ? "Contorno novo: clique (ou desenhe o laço) sobre a peça. Ele fecha só no próprio 1º ponto."
                                    : "Feche o laço (ou termine a linha) para ver a prévia do recorte.";
    } else if (!prev_) {
      d = computing_ ? QString("⏳ Calculando a prévia…")
                     : QString("Sem prévia ainda. Clique em <b>Prévia</b> para ver o recorte e o diagnóstico — ou em <b>Recortar</b> "
                               "para calcular e aplicar direto.");
    } else if (prev_->ok && prev_->slit) {
      if (prev_->separates)
        d = QString("<span style='color:#ff8a96'>✗ A fenda separaria a peça em %1 partes</span><br><b>Dica:</b> reduza a profundidade, "
                    "aumente a margem nas pontas — ou use “Reduzir até ficar unida” / “Usar corte normal”.").arg(prev_->compAfter);
      else
        d = QString("<span style='color:#7be495'>✓ Fenda pronta — a peça continua inteira</span><br>Material removido (lâmina): %1 mm³ · "
                    "folga %2 mm").arg(QLocale().toString(prev_->piece.volume(), 'f', 1)).arg(QLocale().toString(prm_.slitGap, 'f', 2));
      d += prev_->restSolid ? "<br>A peça fica fechada (estanque) ✓" : "<br><span style='color:#ffb04a'>A peça fica aberta</span>";
      if (isApplied()) d += "<br><span style='color:#5bd1ff'>Fenda aplicada — continua editável: ajuste e clique em Reaplicar.</span>";
      d += notes(prev_->notes);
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
    if (multi) {
      // sobreposição do selecionado + resumo de todos os contornos
      int uid = cs_[cur_].uid;
      for (size_t j = 0; many_ && j < manyUids_.size() && j < many_->overlap.size(); ++j)
        if (manyUids_[j] == uid)
          for (auto& o : many_->overlap[j]) d += "<br><span style='color:#ffb04a'>⚠ " + QString::fromStdString(o).toHtmlEscaped() + "</span>";
      d = QString("<b style='color:%1'>%2</b><br>").arg(colorOf(cur_).name()).arg(nameOf(cur_).toHtmlEscaped()) + d;
      d += "<br><br><b>Todos os contornos:</b>";
      for (int k = 0; k < int(cs_.size()); ++k) {
        QString stt;
        bool rd = k == cur_ ? previewActive() : ready(cs_[k]);
        size_t np = k == cur_ ? pts_.size() : cs_[k].pts.size();
        if (!cs_[k].visible) stt = "<span style='color:#8a93a3'>oculto (fica fora)</span>";
        else if (np == 0) stt = "<span style='color:#8a93a3'>vazio</span>";
        else if (!rd) stt = "<span style='color:#ffb04a'>aberto (não entra no corte)</span>";
        else {
          stt = "pronto";
          for (size_t j = 0; many_ && j < manyUids_.size() && j < many_->per.size(); ++j)
            if (manyUids_[j] == cs_[k].uid) {
              const auto& r = many_->per[j];
              if (!r.ok) stt = "<span style='color:#ff8a96'>✗ " + QString::fromStdString(r.error).toHtmlEscaped() + "</span>";
              else if (j < many_->overlap.size() && !many_->overlap[j].empty()) stt = "<span style='color:#ffb04a'>⚠ sobreposição — recortado em sequência</span>";
              else stt = QString("<span style='color:#7be495'>✓ %1 mm³</span>").arg(QLocale().toString(r.piece.volume(), 'f', 0));
            }
        }
        d += QString("<br><span style='color:%1'>●</span> %2: %3").arg(colorOf(k).name()).arg(nameOf(k).toHtmlEscaped()).arg(stt);
      }
    }
    if (previewActive() && prev_ && (prevGen_ != gen_ || computing_))
      d = (computing_ ? QString("⏳ Calculando a prévia…") : QString("<span style='color:#ffb04a'>⚠ Prévia desatualizada</span> — clique em "
                                                                   "<b>Atualizar prévia</b>.")) +
          "<br><span style='color:#8a93a3'>Última prévia calculada:</span><br>" + d;
    diag_->setText(d);
  }
  updatePreviewUi();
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
  bool sl = prm_.slit;
  if (typeSeg_) typeSeg_->setIndex(sl ? 1 : 0);
  if (slitBox_) slitBox_->setVisible(sl);
  for (auto* w : cutOnly_) w->setVisible(!sl);
  if (gap_) gap_->setValue(prm_.slitGap);
  if (marginA_) marginA_->setValue(prm_.slitMarginA);
  if (marginB_) marginB_->setValue(prm_.slitMarginB);
  if (relief_) { relief_->setValue(prm_.slitRelief); relief_->setEnabled(prm_.slitRound); }
  if (roundT_) { QSignalBlocker b(roundT_); roundT_->setChecked(prm_.slitRound); }
  if (joinT_) { QSignalBlocker b(joinT_); joinT_->setChecked(prm_.keepJoined); }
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
  connect(l, &QPushButton::clicked, this, &ContourTool::removeActive);
  auto* nb = makeButton("Novo contorno", "plus");
  nb->setToolTip("Começa outro contorno sem perder os já marcados (Shift+N)");
  connect(nb, &QPushButton::clicked, this, &ContourTool::newContour);
  auto* x = makeButton("Recortar", "scissors", "primary");
  x->setToolTip("Recorta (calcula na hora se não houver prévia atualizada) — Enter");
  connect(x, &QPushButton::clicked, this, &ContourTool::apply);
  prevBtn2_ = makeButton("Prévia", "refresh");
  prevBtn2_->setToolTip("Calcula a prévia do recorte agora (F5)");
  connect(prevBtn2_, &QPushButton::clicked, this, [this] { if (computing_) cancelPreview(); else requestPreview(); });
  editBtn2_ = makeButton("Editar", "sliders");
  editBtn2_->setToolTip("Editar prévia: tipo, profundidade, tampa, bojo, deslocar, folga, fenda…");
  editBtn2_->setVisible(false);
  connect(editBtn2_, &QPushButton::clicked, this, [this] { setEditOpen(!editOpen_); });
  closeBtn_ = c;
  lineBtn_ = ln;
  cutBtn_ = x;
  for (auto* b : {prevBtn2_, editBtn2_, x}) b->setProperty("keepText", true);  // com pouco espaço, estes mantêm o texto
  for (auto* b : {c, ln, nb, u, l, prevBtn2_, editBtn2_, x}) h->addWidget(b);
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

  // 1b. vários contornos
  auto* cl = new Card("Contornos", "layers");
  cl->body()->addWidget(mutedLabel("Recorte várias áreas de uma vez: cada contorno tem os próprios ajustes. "
                                   "Selecione aqui (ou clique nele na peça) para editar."));
  list_ = new QListWidget;
  list_->setObjectName("contourList");
  list_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
  list_->setToolTip("Marque/desmarque para mostrar/ocultar · duplo clique renomeia");
  connect(list_, &QListWidget::currentRowChanged, this, [this](int r) { if (r >= 0) selectContour(r); });
  connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem* it) {
    int k = list_->row(it);
    if (k < 0 || k >= int(cs_.size())) return;
    bool vis = it->checkState() == Qt::Checked;
    if (vis != cs_[k].visible) setContourVisible(k, vis);
    else if (it->text() != nameOf(k)) renameContour(k, it->text());
  });
  cl->body()->addWidget(list_);
  newBtn_ = makeButton("Novo contorno  (Shift+N)", "plus", "primary");
  newBtn_->setToolTip("Começa outro contorno sem perder os já marcados (também: clique na peça fora do contorno pronto)");
  connect(newBtn_, &QPushButton::clicked, this, &ContourTool::newContour);
  cl->body()->addWidget(newBtn_);
  auto* rn = makeButton("Renomear", "point");
  connect(rn, &QPushButton::clicked, this, [this] { if (list_ && list_->currentItem()) list_->editItem(list_->currentItem()); });
  auto* dp = makeButton("Duplicar", "copy");
  connect(dp, &QPushButton::clicked, this, [this] { duplicateActive(false); });
  auto* dm = makeButton("Espelhar cópia", "mirror");
  dm->setToolTip("Cria um novo contorno espelhado em X (ex.: o outro braço)");
  connect(dm, &QPushButton::clicked, this, [this] { duplicateActive(true); });
  auto* vi = makeButton("Mostrar/ocultar", "eye");
  connect(vi, &QPushButton::clicked, this, [this] { storeActive(); setContourVisible(cur_, !cs_[cur_].visible); });
  auto* rm = makeButton("Excluir", "trash");
  rm->setToolTip("Exclui o contorno selecionado (Esc)");
  connect(rm, &QPushButton::clicked, this, &ContourTool::removeActive);
  cl->body()->addWidget(row({rn, dp, rm}));
  cl->body()->addWidget(row({dm, vi}));
  auto* all = makeButton("Aplicar estes ajustes a todos", "check");
  all->setToolTip("Copia caminho, profundidade, tampa, bojo, deslocamento, folga, lado e o que manter do contorno selecionado para todos");
  connect(all, &QPushButton::clicked, this, &ContourTool::applyToAll);
  cl->body()->addWidget(all);
  lay->addWidget(cl);
  refreshList();

  // 1c. prévia sob demanda (v1.6): nada é recalculado enquanto você mexe nos pontos
  auto* cp = new Card("Prévia", "eye");
  prevInfo_ = mutedLabel("");
  prevInfo_->setTextFormat(Qt::RichText);
  prevInfo_->setWordWrap(true);
  cp->body()->addWidget(prevInfo_);
  {
    auto* pg = new neon::Progress;
    pg->setFixedHeight(4);
    prevProg_ = pg;
    prevProg_->setVisible(false);
    cp->body()->addWidget(prevProg_);
  }
  prevBtn_ = makeButton("Prévia  (F5)", "refresh", "primary");
  prevBtn_->setToolTip("Calcula a prévia do recorte agora (em segundo plano) — F5");
  connect(prevBtn_, &QPushButton::clicked, this, &ContourTool::requestPreview);
  cancelPrevBtn_ = makeButton("Cancelar", "stop");
  cancelPrevBtn_->setToolTip("Interrompe o cálculo da prévia");
  cancelPrevBtn_->setVisible(false);
  connect(cancelPrevBtn_, &QPushButton::clicked, this, &ContourTool::cancelPreview);
  cp->body()->addWidget(row({prevBtn_, cancelPrevBtn_}));
  editBtn_ = makeButton("Editar prévia", "sliders");
  editBtn_->setToolTip("Mostra as opções que mudam a prévia: tipo (fenda), profundidade, tampa, bojo, deslocar, folga…");
  editBtn_->setVisible(false);
  connect(editBtn_, &QPushButton::clicked, this, [this] { setEditOpen(!editOpen_); });
  cp->body()->addWidget(editBtn_);
  autoT_ = new Toggle("Atualizar automaticamente", autoPreview_);
  autoT_->setToolTip("Recalcula a prévia sozinho depois de cada mudança (mais pesado em peças grandes). Desligado: só no botão Prévia.");
  connect(autoT_, &Toggle::toggled, this, [this](bool b) { setAutoPreview(b); });
  cp->body()->addWidget(autoT_);
  lay->addWidget(cp);
  prevCard_ = cp;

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

  // 3. editar prévia / forma do corte (aparece em "Editar prévia")
  auto* c2 = new Card("Editar prévia", "scissors");
  editCard_ = c2;
  c2->setVisible(false);
  {
    auto* l = mutedLabel("Mudanças aqui deixam a prévia desatualizada: clique em Atualizar prévia (F5) para ver — "
                         "ou ligue “Atualizar automaticamente”.");
    l->setStyleSheet("color:#9fb4ff;");
    c2->body()->addWidget(l);
  }
  c2->body()->addWidget(mutedLabel("Tipo de recorte (deste contorno)"));
  typeSeg_ = new Segmented({"Separar", "Fenda (unida)"}, {"scissors", "knife"});
  typeSeg_->button(0)->setToolTip("Corte normal: separa o recorte do resto em peças diferentes");
  typeSeg_->button(1)->setToolTip("Fenda: remove só uma lâmina fina ao longo do contorno — a peça continua UMA só, com faces "
                                  "fechadas dos dois lados (ex.: separar braços colados, fatiar metade sem separar)");
  connect(typeSeg_, &Segmented::changed, this, [this](int i) { setSlit(i == 1); });
  c2->body()->addWidget(typeSeg_);
  slitBox_ = new QWidget;
  {
    auto* sv = new QVBoxLayout(slitBox_);
    sv->setContentsMargins(0, 0, 0, 0);
    sv->setSpacing(8);
    sv->addWidget(mutedLabel("A fenda abre um espaço fino ao longo do contorno sem separar a peça: as faces dos dois lados são "
                             "fechadas e continuam encaixando certinho."));
    gap_ = new NumField("Folga da fenda", 0.05, 2, prm_.slitGap, 2, "mm", 0.05);
    gap_->setToolTip("Espessura da lâmina removida");
    connect(gap_, &NumField::changed, this, [this](double v) { prm_.slitGap = float(v); changed(); });
    sv->addWidget(gap_);
    auto* note = mutedLabel("Impressão: é preciso uma folga mínima para as faces não grudarem — cerca de 0,2–0,3 mm em FDM e "
                            "0,1–0,15 mm em resina.");
    note->setStyleSheet("color:#ffcf7a;");
    sv->addWidget(note);
    marginA_ = new NumField("Margem no início", -50, 50, prm_.slitMarginA, 1, "mm", 0.5);
    marginA_->setToolTip("Para a fenda antes do 1º ponto (deixa uma ponte). Negativo: passa da ponta (abre até a borda)");
    connect(marginA_, &NumField::changed, this, [this](double v) { prm_.slitMarginA = float(v); changed(); });
    sv->addWidget(marginA_);
    marginB_ = new NumField("Margem no fim", -50, 50, prm_.slitMarginB, 1, "mm", 0.5);
    marginB_->setToolTip("Para a fenda antes do último ponto. Num laço, as duas margens abrem uma ponte em volta do 1º ponto");
    connect(marginB_, &NumField::changed, this, [this](double v) { prm_.slitMarginB = float(v); changed(); });
    sv->addWidget(marginB_);
    roundT_ = new Toggle("Ponta arredondada (alívio)", prm_.slitRound);
    roundT_->setToolTip("Arredonda as pontas da fenda e faz um furinho de alívio para não trincar");
    connect(roundT_, &Toggle::toggled, this, [this](bool b) { prm_.slitRound = b; syncPanel(); changed(); });
    sv->addWidget(roundT_);
    relief_ = new NumField("Raio do alívio", 0, 3, prm_.slitRelief, 2, "mm", 0.1);
    connect(relief_, &NumField::changed, this, [this](double v) { prm_.slitRelief = float(v); changed(); });
    sv->addWidget(relief_);
    joinT_ = new Toggle("Garantir que a peça continue inteira", prm_.keepJoined);
    joinT_->setToolTip("Avisa e não aplica se a fenda separaria a peça");
    connect(joinT_, &Toggle::toggled, this, [this](bool b) { prm_.keepJoined = b; changed(); });
    sv->addWidget(joinT_);
    fitBtn_ = makeButton("Reduzir até ficar unida", "sparkles", "primary");
    fitBtn_->setToolTip("Diminui a profundidade (ou aumenta as margens) até a peça continuar inteira");
    connect(fitBtn_, &QPushButton::clicked, this, &ContourTool::fitActive);
    normalBtn_ = makeButton("Usar corte normal", "scissors");
    connect(normalBtn_, &QPushButton::clicked, this, [this] { setSlit(false); });
    sv->addWidget(fitBtn_);
    sv->addWidget(normalBtn_);
    sv->addWidget(mutedLabel("Na fenda, “Superfície” e “Atravessar” vão de lado a lado na direção do corte; “Profundidade” "
                             "para na medida escolhida a partir da superfície."));
  }
  c2->body()->addWidget(slitBox_);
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
  { auto* l = mutedLabel("Forma da tampa / fundo"); cutOnly_.push_back(l); c2->body()->addWidget(l); }
  capSeg_ = new Segmented({"Plana", "Abaulada", "Seguir pontos"});
  capSeg_->button(2)->setToolTip("A tampa acompanha a altura dos pontos (molde que segue o contorno) — N alterna");
  connect(capSeg_, &Segmented::changed, this, [this](int i) { prm_.cap = lc::Cap(i); changed(); });
  c2->body()->addWidget(capSeg_);
  cutOnly_.push_back(capSeg_);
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
  cutOnly_.push_back(bulge_);
  offset_ = new NumField("Deslocar contorno", -20, 20, prm_.offset, 2, "mm", 0.25);
  offset_->setToolTip("+ cresce o contorno, − encolhe");
  connect(offset_, &NumField::changed, this, [this](double v) { prm_.offset = float(v); changed(); });
  c2->body()->addWidget(offset_);
  kerf_ = new NumField("Folga entre partes", 0, 5, prm_.kerf, 2, "mm", 0.05);
  kerf_->setToolTip("Espaço removido entre o recorte e o resto (atravessar/profundidade), p/ encaixe com folga");
  connect(kerf_, &NumField::changed, this, [this](double v) { prm_.kerf = float(v); changed(); });
  c2->body()->addWidget(kerf_);
  cutOnly_.push_back(kerf_);
  { auto* l = mutedLabel("O que manter"); cutOnly_.push_back(l); c2->body()->addWidget(l); }
  keepSeg_ = new Segmented({"As duas", "Só recorte", "Só resto"});
  connect(keepSeg_, &Segmented::changed, this, [this](int i) { prm_.keep = lc::Keep(i); updateUi(); });
  c2->body()->addWidget(keepSeg_);
  cutOnly_.push_back(keepSeg_);
  auto* fl = makeButton("Inverter lado (I)", "rotate");
  connect(fl, &QPushButton::clicked, this, [this] { flip(); });
  c2->body()->addWidget(fl);
  cutOnly_.push_back(fl);
  explodeT_ = new Toggle("Afastar o recorte na prévia (E)", explode_);
  connect(explodeT_, &Toggle::toggled, this, [this](bool b) { explode_ = b; refresh(); });
  c2->body()->addWidget(explodeT_);
  cutOnly_.push_back(explodeT_);
  cutterT_ = new Toggle("Mostrar superfície de corte", showCutter_);
  connect(cutterT_, &Toggle::toggled, this, [this](bool b) { showCutter_ = b; refresh(); });
  c2->body()->addWidget(cutterT_);
  lay->insertWidget(lay->indexOf(prevCard_) + 1, c2);  // logo abaixo do cartão Prévia

  // 4. diagnóstico + aplicar
  auto* c3 = new Card("Diagnóstico e corte", "check");
  diag_ = mutedLabel("");
  diag_->setTextFormat(Qt::RichText);
  diag_->setWordWrap(true);
  c3->body()->addWidget(diag_);
  cutBtn2_ = makeButton("Recortar  (Enter)", "scissors", "primary");
  connect(cutBtn2_, &QPushButton::clicked, this, &ContourTool::apply);
  auto* cancel = makeButton("Cancelar  (Esc)", "x");
  cancel->setToolTip("Descarta o contorno selecionado (com vários, exclui só ele)");
  connect(cancel, &QPushButton::clicked, this, &ContourTool::removeActive);
  c3->body()->addWidget(cutBtn2_);
  cutSelBtn_ = makeButton("Recortar só o selecionado", "scissors");
  cutSelBtn_->setToolTip("Recorta apenas o contorno selecionado; os outros continuam marcados na peça que fica");
  connect(cutSelBtn_, &QPushButton::clicked, this, &ContourTool::applySelected);
  c3->body()->addWidget(cutSelBtn_);
  c3->body()->addWidget(cancel);
  auto* sv = makeButton("Salvar contorno…", "save");
  connect(sv, &QPushButton::clicked, this, [this] {
    if (!anyPts()) { toast("Nada para salvar: desenhe um contorno", 2); return; }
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
                                   "Shift+Enter termina linha · Delete apaga ponto · Shift+N novo contorno"));
  lay->addWidget(c3);
  lay->addStretch();
  syncPanel();
  updateUi();
  return root;
}

// ------------------------------------------------------------------ salvar / abrir
namespace {
QJsonArray v3j(const vec3& v) { return QJsonArray{v.x, v.y, v.z}; }
vec3 jv3(const QJsonValue& x) {
  QJsonArray a = x.toArray();
  return a.size() == 3 ? vec3(float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble())) : vec3(0);
}
QJsonObject paramsJson(const lc::Params& prm, int dirMode, const vec3& dirVec) {
  QJsonObject pr;
  pr["caminho"] = int(prm.path);
  pr["suavizacao"] = prm.smooth;
  pr["modo"] = int(prm.mode);
  pr["tampa"] = int(prm.cap);
  pr["bojo"] = prm.bulge;
  pr["profundidade"] = prm.depth;
  pr["deslocar"] = prm.offset;
  pr["folga"] = prm.kerf;
  pr["inverter"] = prm.flip;
  pr["manter"] = int(prm.keep);
  pr["desembaracar"] = prm.untangle;
  pr["direcaoModo"] = dirMode;
  pr["direcao"] = v3j(dirVec);
  pr["fenda"] = prm.slit;
  pr["folgaFenda"] = prm.slitGap;
  pr["margemInicio"] = prm.slitMarginA;
  pr["margemFim"] = prm.slitMarginB;
  pr["pontaRedonda"] = prm.slitRound;
  pr["alivio"] = prm.slitRelief;
  pr["manterUnido"] = prm.keepJoined;
  return pr;
}
void parseParams(const QJsonObject& pr, lc::Params& prm, int& dirMode, vec3& dirVec) {
  prm.path = lc::Path(std::clamp(pr["caminho"].toInt(1), 0, 2));
  prm.smooth = float(pr["suavizacao"].toDouble(0.5));
  prm.mode = lc::Mode(std::clamp(pr["modo"].toInt(0), 0, 2));
  prm.cap = lc::Cap(std::clamp(pr["tampa"].toInt(0), 0, 2));
  prm.bulge = float(pr["bojo"].toDouble(0));
  prm.depth = float(pr["profundidade"].toDouble(10));
  prm.offset = float(pr["deslocar"].toDouble(0));
  prm.kerf = float(pr["folga"].toDouble(0));
  prm.flip = pr["inverter"].toBool();
  prm.keep = lc::Keep(std::clamp(pr["manter"].toInt(0), 0, 2));
  prm.untangle = pr["desembaracar"].toBool(true);
  dirMode = pr["direcaoModo"].toInt(0);
  if (pr.contains("direcao")) dirVec = jv3(pr["direcao"]);
  prm.slit = pr["fenda"].toBool(false);
  prm.slitGap = std::clamp(float(pr["folgaFenda"].toDouble(0.2)), 0.05f, 2.0f);
  prm.slitMarginA = float(pr["margemInicio"].toDouble(0));
  prm.slitMarginB = float(pr["margemFim"].toDouble(0));
  prm.slitRound = pr["pontaRedonda"].toBool(true);
  prm.slitRelief = float(pr["alivio"].toDouble(0.6));
  prm.keepJoined = pr["manterUnido"].toBool(true);
}
}  // namespace

bool ContourTool::saveTo(const QString& file) const {
  QJsonObject o;
  o["formato"] = "fractomi-contorno";
  o["versao"] = 2;
  int i = doc()->indexOf(partId_);
  if (i >= 0) o["peca"] = doc()->part(i)->name;
  auto S = states();
  QJsonArray cs;
  for (int k = 0; k < int(S.size()); ++k) {
    const CState& c = S[size_t(k)];
    if (c.pts.empty()) continue;
    QJsonObject co;
    co["nome"] = nameOf(k);
    co["visivel"] = c.visible;
    co["fechado"] = c.closed;
    co["linha"] = c.line;
    QJsonArray arr;
    for (auto& q : c.pts) {
      QJsonObject p;
      p["p"] = v3j(q.p);
      if (q.corner) p["canto"] = true;
      if (q.custom) { p["entrada"] = v3j(q.hin); p["saida"] = v3j(q.hout); }
      arr.append(p);
    }
    co["pontos"] = arr;
    co["parametros"] = paramsJson(c.prm, c.dirMode, c.dirVec);
    cs.append(co);
  }
  if (cs.isEmpty()) return false;
  o["contornos"] = cs;
  o["ativo"] = std::clamp(cur_, 0, int(cs.size()) - 1);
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
  // versão 1: um contorno no próprio objeto; versão 2: lista "contornos"
  std::vector<QJsonObject> objs;
  if (o.contains("contornos"))
    for (const auto& v : o["contornos"].toArray()) objs.push_back(v.toObject());
  else objs.push_back(o);
  float r = mesh_->bbox().diag();
  std::vector<CState> loaded;
  for (auto& co : objs) {
    CState c;
    for (const auto& v : co["pontos"].toArray()) {
      QJsonObject p = v.toObject();
      Pt q{jv3(p["p"]), -1};
      vec3 sp;
      int t = ctx_->closest(q.p, r * 0.05f, &sp);
      if (t < 0) t = ctx_->closest(q.p, r, &sp);
      if (t < 0) continue;
      q.p = sp;
      q.tri = t;
      q.corner = p["canto"].toBool();
      if (p.contains("entrada")) { q.custom = true; q.hin = jv3(p["entrada"]); q.hout = jv3(p["saida"]); }
      c.pts.push_back(q);
    }
    if (c.pts.size() < 2) continue;
    c.closed = co["fechado"].toBool() && c.pts.size() >= 3;
    c.line = !c.closed && co["linha"].toBool();
    c.prm = prm_;
    c.dirMode = dirMode_;
    c.dirVec = dirVec_;
    parseParams(co["parametros"].toObject(), c.prm, c.dirMode, c.dirVec);
    c.name = co["nome"].toString();
    c.visible = co["visivel"].toBool(true);
    loaded.push_back(c);
  }
  if (loaded.empty()) return false;
  pushUndo();
  for (size_t k = 0; k < loaded.size(); ++k) {
    loaded[k].uid = nextUid_++;
    loaded[k].color = int(k);
    if (loaded.size() == 1) loaded[k].name.clear();
  }
  nextColor_ = int(loaded.size());
  nextNum_ = int(loaded.size()) + 1;
  cs_ = loaded;
  int act = std::clamp(o["ativo"].toInt(0), 0, int(cs_.size()) - 1);
  for (int k = 0; k < int(cs_.size()); ++k)
    if (k != act) cs_[k].segs = segsFor(cs_[k]);
  doc()->select(idx);
  loadActive(act);
  changed();
  schedulePreview();
  emit hintsChanged();
  if (cs_.size() > 1) toast(QString("%1 contornos abertos ✓").arg(cs_.size()), 1);
  else toast(QString("Contorno aberto ✓ (%1 pontos)").arg(pts_.size()), 1);
  return true;
}
