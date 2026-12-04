// Modo de edição (Tab): vértices / arestas / faces, G R S, extrudar, subdividir, faca, ligar, excluir, dissolver, fundir.
#include <QCursor>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <algorithm>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"

using namespace r3d;
using namespace r3d::edit;
QWidget* makePanelRoot(QVBoxLayout*& lay);

namespace {
constexpr size_t kMaxEditTris = 400000;
constexpr size_t kMaxWireEdges = 150000;
constexpr size_t kMaxDots = 60000;
const QColor kSelCol("#ffa53d");
}  // namespace

QString EditTool::onboarding() const {
  return "<b>Tab</b> entra/sai. <b>1</b> vértices · <b>2</b> arestas · <b>3</b> faces. Clique seleciona (<b>Shift</b> soma), "
         "arraste no vazio para selecionar em <b>caixa</b>.<br><b>G/R/S</b> move/gira/escala · <b>E</b> extruda · "
         "<b>K</b> faca · <b>J</b> liga 2 vértices · <b>X</b> exclui · <b>M</b> funde · <b>L</b> conectados · <b>A</b> tudo.";
}

QList<MouseHint> EditTool::hints() const {
  if (modal_) return {{"LMB", "Confirmar"}, {"RMB", "Cancelar"}, {"X Y Z", "Travar eixo"}, {"N", "Normal"}, {"0-9", "Valor"}};
  if (knife_) return {{"LMB", "Ponto da faca"}, {"Enter", "Cortar"}, {"Backspace", "Desfazer ponto"}, {"Esc", "Cancelar"}};
  return {{"LMB", "Selecionar / caixa"}, {"Shift+LMB", "Somar"}, {"1 2 3", "Vértice · aresta · face"}, {"G R S", "Transformar"},
          {"E", "Extrudar"}, {"K", "Faca"}, {"X", "Excluir"}};
}

// ---------------------------------------------------------------- estado
const Part* EditTool::part() const { return doc()->part(doc()->indexOf(partId_)); }
int EditTool::partIndex() const { return doc()->indexOf(partId_); }

void EditTool::activate() {
  int a = doc()->active();
  if (a < 0 && doc()->selection().size() == 1) a = doc()->selection()[0];
  if (a >= 0) load(a);
  else unload();
  updatePanel();
}

void EditTool::deactivate() {
  if (modal_) finishModal(false);
  knife_ = false;
  knifePts_.clear();
  endPreview();
  unload();
}

void EditTool::unload() {
  partId_ = -1;
  mesh_.reset();
  groups_.clear();
  edges_.clear();
  vsel_.clear();
  esel_.clear();
  fsel_.clear();
  selGpuDirty_ = true;
}

void EditTool::load(int index) {
  const Part* p = doc()->part(index);
  if (!p) { unload(); return; }
  if (p->locked) { toast("Camada bloqueada: desbloqueie para editar", 2); unload(); return; }
  if (p->mesh->triCount() > kMaxEditTris) {
    toast(QString("Peça grande demais para o modo de edição (%1 triângulos; limite %2)")
              .arg(QLocale().toString(qulonglong(p->mesh->triCount())))
              .arg(QLocale().toString(qulonglong(kMaxEditTris))), 2);
    unload();
    return;
  }
  bool same = p->id == partId_;
  partId_ = p->id;
  ver_ = p->version;
  mesh_ = p->mesh;
  auto it = groupCache_.find(mesh_.get());
  if (it != groupCache_.end() && !it->second.first.expired() && it->second.first.lock() == mesh_ && it->second.second.size() == mesh_->triCount())
    groups_ = it->second.second;
  else {
    groups_ = planarGroups(*mesh_);
    cacheGroups(mesh_, groups_);
  }
  if (!same || vsel_.size() != mesh_->V.size()) {
    vsel_.assign(mesh_->V.size(), 0);
    esel_.clear();
    fsel_.clear();
  }
  rebuildDerived();
}

void EditTool::cacheGroups(const MeshPtr& m, const std::vector<int>& g) {
  for (auto it = groupCache_.begin(); it != groupCache_.end();) it = it->second.first.expired() ? groupCache_.erase(it) : std::next(it);
  groupCache_[m.get()] = {m, g};
}

void EditTool::rebuildDerived() {
  if (!mesh_) return;
  edges_ = polyEdges(*mesh_, groups_);
  // seleção que ainda faz sentido
  std::set<uint64_t> ek;
  for (auto& e : edges_) ek.insert(ukey(e.first, e.second));
  for (auto it = esel_.begin(); it != esel_.end();) it = ek.count(*it) ? std::next(it) : esel_.erase(it);
  std::set<int> gs(groups_.begin(), groups_.end());
  for (auto it = fsel_.begin(); it != fsel_.end();) it = gs.count(*it) ? std::next(it) : fsel_.erase(it);
  if (vsel_.size() != mesh_->V.size()) vsel_.assign(mesh_->V.size(), 0);
  selGpuDirty_ = true;
  updatePivot();
}

void EditTool::selectionChanged() {
  if (!mw_ || mw_->tool() != this) return;
  int a = doc()->active();
  if (a >= 0 && (doc()->part(a)->id != partId_)) { load(a); updatePanel(); }
  else if (a < 0 && doc()->selection().empty() && partId_ >= 0 && !pressed_) { /* mantém a peça em edição */ }
}

void EditTool::docChanged() {
  if (!mw_ || mw_->tool() != this) return;
  int i = partIndex();
  if (i < 0) { unload(); updatePanel(); return; }
  const Part* p = doc()->part(i);
  if (p->version != ver_ || p->mesh != mesh_) {  // desfazer/refazer ou outra edição
    bool topo = !mesh_ || p->mesh->V.size() != mesh_->V.size() || p->mesh->F != mesh_->F;
    if (topo) { vsel_.clear(); esel_.clear(); fsel_.clear(); }
    load(i);
  }
  updatePanel();
}

int EditTool::faceCount() const {
  if (groups_.empty()) return 0;
  std::set<int> s(groups_.begin(), groups_.end());
  return int(s.size());
}

// ---------------------------------------------------------------- seleção
std::vector<uint32_t> EditTool::selectedVerts() const {
  std::vector<uint32_t> out;
  if (!mesh_) return out;
  if (mode_ == Mode::Vert) {
    for (size_t v = 0; v < vsel_.size(); ++v)
      if (vsel_[v]) out.push_back(uint32_t(v));
  } else if (mode_ == Mode::Edge) {
    for (uint64_t k : esel_) { out.push_back(uint32_t(k >> 32)); out.push_back(uint32_t(k & 0xffffffffu)); }
  } else {
    out = vertsOfTris(*mesh_, trisOfGroups(groups_, std::vector<int>(fsel_.begin(), fsel_.end())));
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<uint32_t> EditTool::selectedTris() const {
  if (!mesh_) return {};
  if (mode_ == Mode::Face) return trisOfGroups(groups_, std::vector<int>(fsel_.begin(), fsel_.end()));
  // vértices/arestas: faces inteiramente cobertas pela seleção
  std::vector<uint8_t> vm(mesh_->V.size(), 0);
  for (uint32_t v : selectedVerts()) vm[v] = 1;
  std::map<int, std::pair<int, int>> cover;  // grupo -> (tris cobertos, total)
  for (size_t t = 0; t < mesh_->triCount(); ++t) {
    bool all = vm[mesh_->F[3 * t]] && vm[mesh_->F[3 * t + 1]] && vm[mesh_->F[3 * t + 2]];
    auto& c = cover[groups_[t]];
    c.second++;
    // um triângulo interno de uma face pode ter vértices fora da borda? não: todos os vértices de uma face plana estão nela
    if (all) c.first++;
  }
  std::vector<int> full;
  for (auto& [g, c] : cover)
    if (c.first == c.second) full.push_back(g);
  return trisOfGroups(groups_, full);
}

int EditTool::selectedCount() const {
  if (mode_ == Mode::Vert) return int(std::count(vsel_.begin(), vsel_.end(), uint8_t(1)));
  if (mode_ == Mode::Edge) return int(esel_.size());
  return int(fsel_.size());
}

void EditTool::selectAll(bool on) {
  if (!mesh_) return;
  vsel_.assign(mesh_->V.size(), on ? 1 : 0);
  esel_.clear();
  fsel_.clear();
  if (on) {
    for (auto& e : edges_) esel_.insert(ukey(e.first, e.second));
    fsel_.insert(groups_.begin(), groups_.end());
  }
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
  refresh();
}

void EditTool::selectVerts(const std::vector<uint32_t>& v, bool add) {
  if (!mesh_) return;
  if (!add) vsel_.assign(mesh_->V.size(), 0);
  for (uint32_t x : v)
    if (x < vsel_.size()) vsel_[x] = 1;
  Mode m = mode_;
  mode_ = Mode::Vert;
  convertSelection(Mode::Vert, m);
  mode_ = m;
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
}

void EditTool::selectFaces(const std::vector<int>& g, bool add) {
  if (!add) fsel_.clear();
  fsel_.insert(g.begin(), g.end());
  Mode m = mode_;
  if (m != Mode::Face) { mode_ = Mode::Face; convertSelection(Mode::Face, m); mode_ = m; }
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
}

void EditTool::selectFaceByNormal(const vec3& n, bool add) {
  if (!mesh_) return;
  float best = -2;
  int g = -1;
  for (size_t t = 0; t < mesh_->triCount(); ++t) {
    float d = glm::dot(mesh_->faceNormal(t), glm::normalize(n));
    // a mais "extrema" na direção n (face de cima = maior z do centro)
    float score = d + 1e-4f * glm::dot(mesh_->faceCenter(t), glm::normalize(n)) / std::max(1.0f, mesh_->bbox().diag());
    if (score > best) { best = score; g = groups_[t]; }
  }
  if (g >= 0) selectFaces({g}, add);
}

void EditTool::convertSelection(Mode from, Mode to) {
  if (!mesh_ || from == to) return;
  std::vector<uint8_t> vm(mesh_->V.size(), 0);
  if (from == Mode::Vert) vm = vsel_;
  else if (from == Mode::Edge)
    for (uint64_t k : esel_) { vm[k >> 32] = 1; vm[k & 0xffffffffu] = 1; }
  else
    for (uint32_t v : vertsOfTris(*mesh_, trisOfGroups(groups_, std::vector<int>(fsel_.begin(), fsel_.end())))) vm[v] = 1;
  vsel_ = vm;
  esel_.clear();
  for (auto& e : edges_)
    if (vm[e.first] && vm[e.second]) esel_.insert(ukey(e.first, e.second));
  if (to == Mode::Face || from != Mode::Face) {
    std::map<int, bool> all;
    for (size_t t = 0; t < mesh_->triCount(); ++t) {
      bool c = vm[mesh_->F[3 * t]] && vm[mesh_->F[3 * t + 1]] && vm[mesh_->F[3 * t + 2]];
      auto it = all.find(groups_[t]);
      if (it == all.end()) all[groups_[t]] = c;
      else it->second = it->second && c;
    }
    if (from != Mode::Face) {
      fsel_.clear();
      for (auto& [g, c] : all)
        if (c) fsel_.insert(g);
    }
  }
}

void EditTool::setMode(Mode m) {
  if (m == mode_) return;
  convertSelection(mode_, m);
  mode_ = m;
  if (modeSeg_) modeSeg_->setIndex(int(m));
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
  emit hintsChanged();
  refresh();
}

void EditTool::selectLinked() {
  if (!mesh_) return;
  std::vector<uint32_t> seed;
  std::vector<uint8_t> vm(mesh_->V.size(), 0);
  for (uint32_t v : selectedVerts()) vm[v] = 1;
  seed = trisOfVerts(*mesh_, vm, false);
  auto tris = linkedTris(*mesh_, seed);
  std::vector<int> gs;
  for (uint32_t t : tris) gs.push_back(groups_[t]);
  std::sort(gs.begin(), gs.end());
  gs.erase(std::unique(gs.begin(), gs.end()), gs.end());
  Mode m = mode_;
  fsel_ = std::set<int>(gs.begin(), gs.end());
  mode_ = Mode::Face;
  convertSelection(Mode::Face, m);
  mode_ = m;
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
  refresh();
}

bool EditTool::visibleVert(const vec3& p) const {
  if (xray_) return true;
  const Part* pp = part();
  if (!pp || !pp->bvh) return true;
  QPointF s;
  if (!vp()->project(p, s)) return false;
  vec3 o, d;
  vp()->ray(s, o, d);
  float tp = glm::dot(p - o, d);
  Hit h;
  if (!pp->bvh->raycast(o, d, h)) return true;
  float tol = std::max(vp()->pixelSize(p) * 3.0f, mesh_->bbox().diag() * 2e-4f);
  return h.t >= tp - tol;
}

void EditTool::boxSelect(const QRectF& r, bool add) {
  if (!mesh_) return;
  int pi = partIndex();
  if (pi >= 0) doc()->ensureCaches(pi);
  std::vector<uint8_t> in(mesh_->V.size(), 0);
  for (size_t v = 0; v < mesh_->V.size(); ++v) {
    QPointF s;
    if (vp()->project(mesh_->V[v], s) && r.contains(s) && visibleVert(mesh_->V[v])) in[v] = 1;
  }
  if (!add) { vsel_.assign(mesh_->V.size(), 0); esel_.clear(); fsel_.clear(); }
  if (mode_ == Mode::Vert) {
    for (size_t v = 0; v < in.size(); ++v)
      if (in[v]) vsel_[v] = 1;
  } else if (mode_ == Mode::Edge) {
    for (auto& e : edges_)
      if (in[e.first] && in[e.second]) esel_.insert(ukey(e.first, e.second));
  } else {
    std::map<int, bool> all;
    for (size_t t = 0; t < mesh_->triCount(); ++t) {
      bool c = in[mesh_->F[3 * t]] && in[mesh_->F[3 * t + 1]] && in[mesh_->F[3 * t + 2]];
      auto it = all.find(groups_[t]);
      if (it == all.end()) all[groups_[t]] = c;
      else it->second = it->second && c;
    }
    for (auto& [g, c] : all)
      if (c) fsel_.insert(g);
  }
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
}

bool EditTool::pickElement(const QPointF& p, bool add) {
  int pi = partIndex();
  if (pi < 0) return false;
  doc()->ensureCaches(pi);
  const Part* pp = doc()->part(pi);
  vec3 o, d;
  vp()->ray(p, o, d);
  Hit h;
  if (!pp->bvh || !pp->bvh->raycast(o, d, h)) return false;
  const Mesh& m = *mesh_;
  uint32_t t = uint32_t(h.tri);
  auto sdist = [&](const vec3& w) {
    QPointF s;
    if (!vp()->project(w, s)) return 1e9;
    return std::hypot(s.x() - p.x(), s.y() - p.y());
  };
  if (mode_ == Mode::Vert) {
    uint32_t best = m.F[3 * t];
    double bd = 1e18;
    for (int k = 0; k < 3; ++k) {
      double dd = sdist(m.V[m.F[3 * t + k]]);
      if (dd < bd) { bd = dd; best = m.F[3 * t + k]; }
    }
    if (!add) vsel_.assign(m.V.size(), 0);
    vsel_[best] = add ? !vsel_[best] : 1;
  } else if (mode_ == Mode::Edge) {
    // arestas visíveis em volta do triângulo atingido
    std::set<uint32_t> ring = {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]};
    uint64_t best = 0;
    double bd = 1e18;
    for (auto& e : edges_) {
      if (!ring.count(e.first) && !ring.count(e.second)) continue;
      QPointF a, b;
      if (!vp()->project(m.V[e.first], a) || !vp()->project(m.V[e.second], b)) continue;
      QPointF ab = b - a;
      double l2 = QPointF::dotProduct(ab, ab);
      double u = l2 > 0 ? std::clamp(QPointF::dotProduct(p - a, ab) / l2, 0.0, 1.0) : 0;
      QPointF q = a + ab * u;
      double dd = std::hypot(q.x() - p.x(), q.y() - p.y());
      if (dd < bd) { bd = dd; best = ukey(e.first, e.second); }
    }
    if (bd > 1e17) return false;
    if (!add) esel_.clear();
    if (add && esel_.count(best)) esel_.erase(best);
    else esel_.insert(best);
  } else {
    int g = groups_[t];
    if (!add) fsel_.clear();
    if (add && fsel_.count(g)) fsel_.erase(g);
    else fsel_.insert(g);
  }
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
  return true;
}

void EditTool::updatePivot() {
  auto vs = selectedVerts();
  vec3 c(0);
  if (mesh_ && !vs.empty()) {
    for (uint32_t v : vs) c += mesh_->V[v];
    c /= float(vs.size());
  }
  pivot_ = c;
  giz_.origin = c;
  giz_.axes = mat3(1);
  giz_.mode = Gizmo::Move;
  giz_.showPlanes = true;
  // normal média da seleção (para extrudar / mover pela normal)
  vec3 n(0);
  if (mesh_) {
    auto tris = selectedTris();
    for (uint32_t t : tris) n += glm::cross(mesh_->v(t, 1) - mesh_->v(t, 0), mesh_->v(t, 2) - mesh_->v(t, 0));
    if (glm::length(n) < 1e-20f) {
      std::vector<uint8_t> vm(mesh_->V.size(), 0);
      for (uint32_t v : vs) vm[v] = 1;
      for (uint32_t t : trisOfVerts(*mesh_, vm, false)) n += glm::cross(mesh_->v(t, 1) - mesh_->v(t, 0), mesh_->v(t, 2) - mesh_->v(t, 0));
    }
  }
  nAxis_ = glm::length(n) > 1e-20f ? glm::normalize(n) : vec3(0, 0, 1);
}

// ---------------------------------------------------------------- aplicar resultados
void EditTool::setResult(const Result& r, const QString& label, bool selectFromResult) {
  int i = partIndex();
  if (i < 0) return;
  bool wasClosed = check(*mesh_).watertight;
  doc()->begin(label);
  doc()->setMesh(i, r.mesh);
  const Part* p = doc()->part(i);
  cacheGroups(p->mesh, r.groups);
  ver_ = p->version;
  mesh_ = p->mesh;
  groups_ = r.groups;
  vsel_.assign(mesh_->V.size(), 0);
  esel_.clear();
  fsel_.clear();
  edges_ = polyEdges(*mesh_, groups_);
  if (selectFromResult) {
    if (!r.selTris.empty()) {
      std::set<int> gs;
      for (uint32_t t : r.selTris)
        if (t < groups_.size()) gs.insert(groups_[t]);
      Mode m = mode_;
      fsel_ = gs;
      mode_ = Mode::Face;
      convertSelection(Mode::Face, m);
      mode_ = m;
    } else if (!r.selVerts.empty()) {
      for (uint32_t v : r.selVerts)
        if (v < vsel_.size()) vsel_[v] = 1;
      Mode m = mode_;
      mode_ = Mode::Vert;
      convertSelection(Mode::Vert, m);
      mode_ = m;
    }
  }
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
  // saúde: avisa se a operação abriu a malha
  (void)wasClosed;  // o aviso de malha aberta aparece na faixa da vista (MainWindow::updateHealth)
  refresh();
}

void EditTool::transformSelected(const mat4& M, const QString& label) {
  auto vs = selectedVerts();
  if (vs.empty() || !mesh_) return;
  Result r;
  r.ok = true;
  r.mesh = transformVerts(*mesh_, vs, M);
  r.groups = groups_;
  auto keepV = vsel_;
  auto keepE = esel_;
  auto keepF = fsel_;
  setResult(r, label, false);
  vsel_ = keepV;
  esel_ = keepE;
  fsel_ = keepF;
  // grupos podem ter deixado de ser planos? mantemos (o usuário escolheu mover a face inteira)
  selGpuDirty_ = true;
  updatePivot();
  updatePanel();
}

bool EditTool::extrude(float distance) {
  if (!mesh_) return false;
  auto tris = selectedTris();
  if (tris.empty()) { toast("Selecione faces para extrudar (modo Face: tecla 3)", 2); return false; }
  Result r = r3d::edit::extrude(*mesh_, groups_, tris, distance);
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  Mode m = mode_;
  setResult(r, "Extrudar");
  if (m != Mode::Face) {  // seleção nos vértices novos
    vsel_.assign(mesh_->V.size(), 0);
    for (uint32_t v : r.selVerts) vsel_[v] = 1;
    mode_ = Mode::Vert;
    convertSelection(Mode::Vert, m);
    mode_ = m;
    updatePivot();
  }
  return true;
}

void EditTool::startExtrude() {
  // E: extruda e já começa a mover pela normal (Esc/botão direito desfaz a extrusão e devolve a seleção)
  auto v = vsel_;
  auto e = esel_;
  auto f = fsel_;
  if (!extrude(0)) return;
  selBeforeV_ = std::move(v);
  selBeforeE_ = std::move(e);
  selBeforeF_ = std::move(f);
  extruding_ = true;
  beforeExtrude_ = mesh_;
  startModal('g');
  lock_ = 3;
}

bool EditTool::subdivide() {
  if (!mesh_) return false;
  auto tris = selectedTris();
  if (tris.empty()) { toast("Selecione faces para subdividir", 2); return false; }
  Result r = r3d::edit::subdivide(*mesh_, groups_, tris);
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  setResult(r, "Subdividir faces");
  toast(QString("%1 face(s) subdividida(s)").arg(r.count > 0 ? int(fsel_.size()) : 0), 1);
  return true;
}

bool EditTool::knifeLine(const vec3& a, const vec3& b, const vec3& viewDir) {
  if (!mesh_) return false;
  vec3 ab = b - a;
  vec3 n = glm::cross(ab, viewDir);
  if (glm::length(n) < 1e-12f) { toast("Faca: os dois pontos coincidem", 2); return false; }
  KnifePlane kp{glm::normalize(n), 0, a, b};
  kp.d = glm::dot(kp.n, a);
  int start = nearestTri(*mesh_, a, mesh_->bbox().diag() * 0.05f);
  std::vector<uint8_t> allowed;
  auto selT = selectedTris();
  if (!selT.empty()) {  // com faces selecionadas, a faca corta só nelas
    allowed.assign(mesh_->triCount(), 0);
    for (uint32_t t : selT) allowed[t] = 1;
  }
  Result r = knife(*mesh_, groups_, kp, allowed.empty() ? nullptr : &allowed, start);
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  setResult(r, "Faca");
  return true;
}

bool EditTool::applyKnife() {
  if (knifePts_.size() < 2) { toast("Faca: clique pelo menos 2 pontos na superfície", 2); return false; }
  bool any = false;
  for (size_t i = 0; i + 1 < knifePts_.size(); ++i) {
    vec3 dir = glm::normalize(knifeDirs_[i] + knifeDirs_[i + 1]);
    any |= knifeLine(knifePts_[i], knifePts_[i + 1], dir);
  }
  knife_ = false;
  knifePts_.clear();
  knifeDirs_.clear();
  emit hintsChanged();
  if (any) {
    if (mode_ != Mode::Vert) setMode(Mode::Vert);
    toast("Corte feito: os vértices novos estão selecionados", 1);
  }
  refresh();
  return any;
}

bool EditTool::connectVerts() {
  if (!mesh_) return false;
  auto vs = selectedVerts();
  if (vs.size() != 2) { toast("Ligar vértices: selecione exatamente 2 vértices da mesma face", 2); return false; }
  Result r = r3d::edit::connect(*mesh_, groups_, vs[0], vs[1]);
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  setResult(r, "Ligar vértices");
  toast("Face dividida com uma aresta nova", 1);
  return true;
}

bool EditTool::deleteSel(int what) {
  if (!mesh_) return false;
  std::vector<uint8_t> mask(mesh_->triCount(), 0);
  auto vs = selectedVerts();
  if (vs.empty()) { toast("Nada selecionado", 2); return false; }
  if (what == 0) {
    std::vector<uint8_t> vm(mesh_->V.size(), 0);
    for (uint32_t v : vs) vm[v] = 1;
    for (uint32_t t : trisOfVerts(*mesh_, vm, false)) mask[t] = 1;
  } else if (what == 1) {
    std::set<uint64_t> es = esel_;
    if (mode_ == Mode::Vert)
      for (auto& e : edges_)
        if (vsel_[e.first] && vsel_[e.second]) es.insert(ukey(e.first, e.second));
    if (mode_ == Mode::Face) { convertSelection(Mode::Face, Mode::Edge); es = esel_; }
    for (size_t t = 0; t < mesh_->triCount(); ++t)
      for (int k = 0; k < 3; ++k)
        if (es.count(ukey(mesh_->F[3 * t + k], mesh_->F[3 * t + (k + 1) % 3]))) mask[t] = 1;
  } else {
    for (uint32_t t : selectedTris()) mask[t] = 1;
  }
  Result r = removeTris(*mesh_, groups_, mask);
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  setResult(r, what == 0 ? "Excluir vértices" : what == 1 ? "Excluir arestas" : "Excluir faces", false);
  return true;
}

bool EditTool::dissolve() {
  if (!mesh_) return false;
  Result r;
  if (mode_ == Mode::Vert) r = dissolveVerts(*mesh_, groups_, selectedVerts());
  else r = dissolveFaces(*mesh_, groups_, mode_ == Mode::Face ? selectedTris() : [&] {
    // arestas: junta as duas faces de cada aresta
    std::vector<uint32_t> t;
    for (size_t i = 0; i < mesh_->triCount(); ++i)
      for (int k = 0; k < 3; ++k)
        if (esel_.count(ukey(mesh_->F[3 * i + k], mesh_->F[3 * i + (k + 1) % 3]))) t.push_back(uint32_t(i));
    return t;
  }());
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  setResult(r, mode_ == Mode::Vert ? "Dissolver vértices" : "Dissolver (juntar faces)", mode_ != Mode::Vert);
  if (!r.error.empty()) toast(QString::fromStdString(r.error), 2);
  else toast(QString("%1 elemento(s) dissolvido(s)").arg(r.count), 1);
  return true;
}

bool EditTool::mergeCenter() {
  if (!mesh_) return false;
  Result r = mergeAtCenter(*mesh_, groups_, selectedVerts());
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  setResult(r, "Fundir no centro");
  return true;
}

bool EditTool::mergeDistance(float d) {
  if (!mesh_) return false;
  auto vs = selectedVerts();
  Result r = mergeByDistance(*mesh_, groups_, vs, d);
  if (!r.ok) { toast(QString::fromStdString(r.error), 2); return false; }
  if (r.count == 0) { toast(QString("Nenhum vértice a menos de %1 mm %2").arg(d).arg(vs.empty() ? "" : "na seleção"), 0); return false; }
  setResult(r, "Fundir por distância", false);
  toast(QString("%1 vértice(s) fundido(s)").arg(r.count), 1);
  return true;
}

bool EditTool::closeHoles() {
  if (!mesh_) return false;
  int filled = 0;
  Mesh m = fixOrientation(fillHoles(*mesh_, &filled));
  if (!filled) {
    std::vector<std::string> log;
    m = repair(*mesh_, log);
  }
  Result r;
  r.ok = true;
  r.mesh = m;
  r.groups = planarGroups(m);
  setResult(r, "Fechar malha", false);
  bool ok = check(*mesh_).watertight;
  toast(ok ? QString("Malha fechada ✓ (%1 buraco(s))").arg(filled) : "Não foi possível fechar tudo — veja Verificar e reparar", ok ? 1 : 2);
  return ok;
}

void EditTool::setXray(bool on) {
  xray_ = on;
  if (xrayT_) xrayT_->setChecked(on);
  refresh();
}

// ---------------------------------------------------------------- prévia (G R S / gizmo)
void EditTool::updatePreview(const mat4& M) {
  if (!mesh_) return;
  if (!previewing_) {
    previewing_ = true;
    work_ = *mesh_;
    moving_ = selectedVerts();
    std::vector<uint8_t> vm(mesh_->V.size(), 0);
    for (uint32_t v : moving_) vm[v] = 1;
    movingTris_ = trisOfVerts(*mesh_, vm, false);
    gpuFull_ = true;
  }
  for (uint32_t v : moving_) work_.V[v] = vec3(M * glm::vec4(mesh_->V[v], 1));
  if (!gpuFull_) gpuTris_ = movingTris_;
  refresh();
}

void EditTool::endPreview() {
  previewing_ = false;
  moving_.clear();
  movingTris_.clear();
  gpuTris_.clear();
}

const GpuMesh* EditTool::overrideGpu(int i) {
  const Part* p = doc()->part(i);
  if (!previewing_ || !p || p->id != partId_ || !gpu_.verts || gpuFull_) return nullptr;
  return &gpu_;
}

static mat4 composeDeltaE(const vec3& pivot, const Gizmo::Delta& d) {
  mat4 M = glm::translate(mat4(1), pivot + d.move);
  if (d.angle != 0) M = M * glm::rotate(mat4(1), glm::radians(d.angle), d.rotAxis);
  M = M * glm::scale(mat4(1), d.scale);
  return M * glm::translate(mat4(1), -pivot);
}

mat4 EditTool::modalMatrix() const {
  QPointF ps;
  vp()->project(pivot_, ps);
  bool hasTyped = !typed_.isEmpty() && typed_ != "-";
  double tv = typed_.toDouble();
  auto& sn = snapSettings();
  auto axis = [&](int l) { return l == 3 ? nAxis_ : (l == 0 ? vec3(1, 0, 0) : l == 1 ? vec3(0, 1, 0) : vec3(0, 0, 1)); };
  if (modal_ == 'g') {
    vec3 mv(0);
    if (hasTyped) mv = (lock_ >= 0 ? axis(lock_) : vec3(1, 0, 0)) * float(tv);
    else if (lock_ >= 0) {
      vec3 ax = axis(lock_);
      float W = 100 * vp()->pixelSize(pivot_);
      QPointF pa;
      vp()->project(pivot_ + ax * W, pa);
      QPointF d = pa - ps;
      double l2 = QPointF::dotProduct(d, d);
      if (l2 > 1e-6) {
        float v = float(QPointF::dotProduct(modalCur_ - modalStart_, d) / l2) * W;
        if (sn.on) v = std::round(v / sn.step) * sn.step;
        mv = ax * v;
      }
    } else {
      QPointF d = modalCur_ - modalStart_;
      float s = vp()->pixelSize(pivot_);
      mv = vp()->cam.right() * float(d.x() * s) - vp()->cam.up() * float(d.y() * s);
      if (sn.on) mv = glm::round(mv / sn.step) * sn.step;
    }
    return glm::translate(mat4(1), mv);
  }
  if (modal_ == 'r') {
    vec3 ax = lock_ >= 0 ? axis(lock_) : -vp()->cam.forward();
    float ang;
    if (hasTyped) ang = float(tv);
    else {
      double a0 = std::atan2(-(modalStart_.y() - ps.y()), modalStart_.x() - ps.x());
      double a1 = std::atan2(-(modalCur_.y() - ps.y()), modalCur_.x() - ps.x());
      ang = float(glm::degrees(a1 - a0));
      if (glm::dot(ax, vp()->cam.forward()) > 0) ang = -ang;
      if (sn.on) ang = std::round(ang / sn.angle) * sn.angle;
    }
    return glm::translate(mat4(1), pivot_) * glm::rotate(mat4(1), glm::radians(ang), ax) * glm::translate(mat4(1), -pivot_);
  }
  float f;
  if (hasTyped) f = float(tv);
  else {
    double d0 = std::max(4.0, std::hypot(modalStart_.x() - ps.x(), modalStart_.y() - ps.y()));
    f = float(std::hypot(modalCur_.x() - ps.x(), modalCur_.y() - ps.y()) / d0);
    if (sn.on) f = std::round(f * 10) / 10;
  }
  f = std::max(f, 0.0f);
  mat4 S;
  if (lock_ >= 0 && lock_ < 3) { vec3 s(1); s[lock_] = f; S = glm::scale(mat4(1), s); }
  else if (lock_ == 3) {  // escala só na normal
    vec3 n = nAxis_;
    mat3 P = mat3(1) + (f - 1) * glm::outerProduct(n, n);
    S = mat4(P);
  } else S = glm::scale(mat4(1), vec3(f));
  return glm::translate(mat4(1), pivot_) * S * glm::translate(mat4(1), -pivot_);
}

void EditTool::startModal(char m) {
  if (!mesh_ || selectedVerts().empty()) { toast("Selecione vértices, arestas ou faces primeiro", 2); return; }
  modal_ = m;
  lock_ = -1;
  typed_.clear();
  modalStart_ = modalCur_ = vp()->mapFromGlobal(QCursor::pos());
  updatePivot();
  updatePreview(mat4(1));
  emit hintsChanged();
  status("Mova o mouse · X/Y/Z trava o eixo · N = normal · digite um valor · clique ou Enter confirma");
}

void EditTool::finishModal(bool apply) {
  mat4 M = modalMatrix();
  char m = modal_;
  modal_ = 0;
  endPreview();
  bool wasExtrude = extruding_;
  extruding_ = false;
  if (wasExtrude && (!apply || glm::length(vec3(M[3])) < 1e-6f)) {
    // extrusão cancelada (ou sem deslocamento): volta ao que era antes, sem deixar faces duplicadas
    int i = partIndex();
    if (i >= 0 && beforeExtrude_) {
      doc()->undo();  // volta à malha (e às faces) de antes do E
      if (mesh_ && selBeforeV_.size() == mesh_->V.size()) {
        vsel_ = selBeforeV_;
        esel_ = selBeforeE_;
        fsel_ = selBeforeF_;
        selGpuDirty_ = true;
        updatePivot();
        updatePanel();
      }
      toast("Extrusão cancelada", 0);
    }
    beforeExtrude_.reset();
  } else if (apply) {
    QString lbl = wasExtrude ? "Extrudar (mover)" : m == 'g' ? "Mover (edição)" : m == 'r' ? "Girar (edição)" : "Escalar (edição)";
    transformSelected(M, lbl);
  }
  emit hintsChanged();
  status({});
  refresh();
}

// ---------------------------------------------------------------- mouse e teclado
bool EditTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  if (modal_) { finishModal(true); return true; }
  if (!editing()) {  // clicar numa peça entra nela
    PickHit ph = vp()->pickAt(e->position());
    if (ph.ok()) { doc()->select(ph.part); load(ph.part); updatePanel(); }
    return true;
  }
  if (knife_) {
    int pi = partIndex();
    doc()->ensureCaches(pi);
    vec3 o, d;
    vp()->ray(e->position(), o, d);
    Hit h;
    if (doc()->part(pi)->bvh && doc()->part(pi)->bvh->raycast(o, d, h)) {
      knifePts_.push_back(h.p);
      knifeDirs_.push_back(d);
      refresh();
    } else toast("Clique sobre a peça para marcar a faca", 2);
    return true;
  }
  if (selectedCount() > 0) {
    int h = giz_.hit(vp(), e->position());
    if (h >= 0) {
      giz_.begin(h, e->position(), vp());
      dragging_ = true;
      return true;
    }
  }
  pressed_ = true;
  boxA_ = boxB_ = e->position();
  pressShift_ = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
  return true;
}

bool EditTool::move(QMouseEvent* e) {
  if (modal_) {
    modalCur_ = e->position();
    updatePreview(modalMatrix());
    return true;
  }
  if (dragging_) {
    auto& sn = snapSettings();
    Gizmo::Delta d = giz_.drag(e->position(), vp(), sn.on != bool(e->modifiers() & Qt::ControlModifier), sn.step, sn.angle);
    updatePreview(composeDeltaE(pivot_, d));
    status(QString("Mover: X %1  Y %2  Z %3 mm").arg(d.move.x, 0, 'f', 2).arg(d.move.y, 0, 'f', 2).arg(d.move.z, 0, 'f', 2));
    return true;
  }
  if (pressed_) {
    boxB_ = e->position();
    if (!boxing_ && QLineF(boxA_, boxB_).length() > 5) boxing_ = true;
    if (boxing_) refresh();
    return boxing_;
  }
  if (knife_) {
    int pi = partIndex();
    if (pi < 0) return false;
    vec3 o, d;
    vp()->ray(e->position(), o, d);
    Hit h;
    knifeHover_ = doc()->part(pi)->bvh && doc()->part(pi)->bvh->raycast(o, d, h);
    knifeHoverP_ = h.p;
    return true;
  }
  if (selectedCount() > 0) {
    int h = giz_.hit(vp(), e->position());
    bool ch = h != giz_.hover;
    giz_.hover = h;
    return ch;
  }
  return false;
}

bool EditTool::release(QMouseEvent* e) {
  if (dragging_) {
    dragging_ = false;
    auto& sn = snapSettings();
    Gizmo::Delta d = giz_.drag(e->position(), vp(), sn.on != bool(e->modifiers() & Qt::ControlModifier), sn.step, sn.angle);
    giz_.end();
    endPreview();
    mat4 M = composeDeltaE(pivot_, d);
    if (M != mat4(1)) transformSelected(M, "Mover (edição)");
    status({});
    return true;
  }
  if (!pressed_) return false;
  pressed_ = false;
  if (boxing_) {
    boxing_ = false;
    boxSelect(QRectF(boxA_, boxB_).normalized(), pressShift_);
  } else if (!pickElement(e->position(), pressShift_) && !pressShift_) {
    selectAll(false);
  }
  refresh();
  return true;
}

bool EditTool::rightClick(QMouseEvent*) {
  if (modal_) { finishModal(false); return true; }
  if (knife_) {
    if (!knifePts_.empty()) { knifePts_.pop_back(); knifeDirs_.pop_back(); refresh(); }
    return true;
  }
  return false;
}

void EditTool::deleteMenu() {
  QMenu m;
  m.addSection("Excluir");
  auto* v = m.addAction(theme::icon("vertex", theme::text, 16), "Vértices", [this] { deleteSel(0); });
  auto* e = m.addAction(theme::icon("edge", theme::text, 16), "Arestas", [this] { deleteSel(1); });
  auto* f = m.addAction(theme::icon("face", theme::text, 16), "Faces", [this] { deleteSel(2); });
  m.addSeparator();
  m.addAction(mode_ == Mode::Vert ? "Dissolver vértices (mantém fechada)" : "Dissolver (juntar faces)", [this] { dissolve(); });
  m.setActiveAction(mode_ == Mode::Vert ? v : mode_ == Mode::Edge ? e : f);
  m.exec(QCursor::pos());
}

void EditTool::mergeMenu() {
  QMenu m;
  m.addSection("Fundir");
  m.addAction("No centro", [this] { mergeCenter(); });
  m.addAction("Por distância", [this] { mergeDistance(mergeDist_ ? float(mergeDist_->value()) : 0.01f); });
  m.exec(QCursor::pos());
}

bool EditTool::key(QKeyEvent* e) {
  int k = e->key();
  auto mods = e->modifiers() & ~Qt::KeypadModifier;
  bool keypad = e->modifiers() & Qt::KeypadModifier;
  if (modal_) {
    if (k == Qt::Key_Escape) { finishModal(false); return true; }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) { finishModal(true); return true; }
    if (k == Qt::Key_X || k == Qt::Key_Y || k == Qt::Key_Z) { int a = k - Qt::Key_X; lock_ = lock_ == a ? -1 : a; }
    else if (k == Qt::Key_N) lock_ = lock_ == 3 ? -1 : 3;
    else if ((k >= Qt::Key_0 && k <= Qt::Key_9) || k == Qt::Key_Period || k == Qt::Key_Comma || k == Qt::Key_Minus)
      typed_ += k == Qt::Key_Comma ? QString(".") : e->text();
    else if (k == Qt::Key_Backspace) typed_.chop(1);
    else return true;
    updatePreview(modalMatrix());
    const char* nm = modal_ == 'g' ? "Mover" : modal_ == 'r' ? "Girar" : "Escalar";
    QString ax = lock_ == 3 ? "normal" : lock_ >= 0 ? QString("eixo %1").arg(QChar('X' + lock_)) : "livre";
    status(QString("%1 %2 %3").arg(nm, ax, typed_.isEmpty() ? QString() : "= " + typed_));
    return true;
  }
  if (knife_) {
    if (k == Qt::Key_Escape) { knife_ = false; knifePts_.clear(); knifeDirs_.clear(); emit hintsChanged(); refresh(); return true; }
    if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) { applyKnife(); return true; }
    if (k == Qt::Key_Backspace) { if (!knifePts_.empty()) { knifePts_.pop_back(); knifeDirs_.pop_back(); } refresh(); return true; }
    return true;
  }
  if (!editing()) return false;
  if (mods == Qt::NoModifier && !keypad && (k == Qt::Key_1 || k == Qt::Key_2 || k == Qt::Key_3)) { setMode(Mode(k - Qt::Key_1)); return true; }
  if (mods == Qt::NoModifier && (k == Qt::Key_G || k == Qt::Key_R || k == Qt::Key_S)) { startModal(char(k == Qt::Key_G ? 'g' : k == Qt::Key_R ? 'r' : 's')); return true; }
  if (mods == Qt::NoModifier && k == Qt::Key_E) { startExtrude(); return true; }
  if (mods == Qt::NoModifier && k == Qt::Key_K) { knife_ = true; knifePts_.clear(); knifeDirs_.clear(); emit hintsChanged(); status("Faca: clique pontos na superfície · Enter corta · Esc cancela"); return true; }
  if (mods == Qt::NoModifier && k == Qt::Key_J) { connectVerts(); return true; }
  if ((mods == Qt::NoModifier && k == Qt::Key_X) || k == Qt::Key_Delete) { deleteMenu(); return true; }
  if (mods == Qt::NoModifier && k == Qt::Key_M) { mergeMenu(); return true; }
  if (k == Qt::Key_A && mods == Qt::NoModifier) { selectAll(true); return true; }
  if (k == Qt::Key_A && (mods & Qt::AltModifier)) { selectAll(false); return true; }
  if (k == Qt::Key_I && (mods & Qt::ControlModifier)) {
    std::vector<uint8_t> v = vsel_;
    auto f = fsel_;
    auto es = esel_;
    selectAll(true);
    if (mode_ == Mode::Vert) for (size_t i = 0; i < v.size(); ++i) vsel_[i] = !v[i];
    if (mode_ == Mode::Edge) for (auto x : es) esel_.erase(x);
    if (mode_ == Mode::Face) for (auto x : f) fsel_.erase(x);
    selGpuDirty_ = true;
    updatePivot();
    updatePanel();
    return true;
  }
  if (k == Qt::Key_L) {
    if (mods & Qt::ControlModifier) selectLinked();
    else {  // sob o cursor
      QPointF p = vp()->mapFromGlobal(QCursor::pos());
      if (pickElement(p, true)) selectLinked();
    }
    return true;
  }
  if (k == Qt::Key_Z && (mods & Qt::AltModifier)) { setXray(!xray_); return true; }
  return false;
}

// ---------------------------------------------------------------- desenho
void EditTool::drawGL(Renderer& R) {
  if (!mesh_) return;
  if (previewing_) {
    if (gpuFull_) { R.upload(gpu_, work_); gpuFull_ = false; gpuTris_.clear(); vp()->update(); }
    else if (!gpuTris_.empty()) { R.updateTris(gpu_, work_, gpuTris_); gpuTris_.clear(); }
  }
  const Mesh& m = previewing_ ? work_ : *mesh_;
  // faces selecionadas (laranja translúcido)
  if (selGpuDirty_ || previewing_) {
    std::vector<uint32_t> tris = mode_ == Mode::Face ? trisOfGroups(groups_, std::vector<int>(fsel_.begin(), fsel_.end())) : std::vector<uint32_t>();
    Mesh sm;
    sm.V = m.V;
    for (uint32_t t : tris) sm.F.insert(sm.F.end(), {m.F[3 * t], m.F[3 * t + 1], m.F[3 * t + 2]});
    if (sm.F.empty()) R.release(selGpu_);
    else R.upload(selGpu_, sm);
    selGpuDirty_ = false;
  }
  if (selGpu_.verts) R.drawGhost(selGpu_, kSelCol, 0.38f, !xray_);
  // arestas
  bool wire = edges_.size() <= kMaxWireEdges;
  QColor wc(16, 18, 24, 230);
  for (auto& e : edges_) {
    bool sel = (mode_ == Mode::Edge && esel_.count(ukey(e.first, e.second))) ||
               (mode_ == Mode::Vert && vsel_[e.first] && vsel_[e.second]) ;
    if (!sel && !wire) continue;
    R.line(m.V[e.first], m.V[e.second], sel ? kSelCol : wc, sel ? 2.6f : 1.1f);
  }
  if (mode_ == Mode::Face)
    for (auto& e : edges_) {
      // contorno das faces selecionadas
      (void)e;
    }
  R.flushLines(!xray_, 1.0f);
  // vértices
  if (mode_ == Mode::Vert) {
    bool dots = m.V.size() <= kMaxDots;
    std::vector<uint8_t> used(m.V.size(), 0);
    for (auto i : m.F) used[i] = 1;
    for (size_t v = 0; v < m.V.size(); ++v) {
      if (!used[v]) continue;
      if (vsel_[v]) R.line(m.V[v], m.V[v], kSelCol, 7.0f);
      else if (dots) R.line(m.V[v], m.V[v], QColor(10, 12, 16), 4.5f);
    }
    R.flushLines(!xray_, 1.0f);
  }
  // faca
  if (knife_ && !knifePts_.empty()) {
    for (size_t i = 0; i + 1 < knifePts_.size(); ++i) R.line(knifePts_[i], knifePts_[i + 1], QColor("#ff5d6c"), 2.5f);
    if (knifeHover_) R.line(knifePts_.back(), knifeHoverP_, QColor(255, 93, 108, 140), 1.5f);
    for (auto& p : knifePts_) R.line(p, p, QColor("#ff5d6c"), 7);
    R.flushLines(false, 1.0f);
  }
}

void EditTool::paint(QPainter& p) {
  if (!editing()) {
    p.setPen(QColor("#9aa3b2"));
    p.drawText(QRectF(0, 40, vp()->width(), 30), Qt::AlignHCenter, "Modo de edição: clique numa peça para editá-la");
    return;
  }
  if (boxing_) {
    QRectF r = QRectF(boxA_, boxB_).normalized();
    p.setPen(QPen(QColor(255, 255, 255, 200), 1, Qt::DashLine));
    p.setBrush(QColor(91, 140, 255, 40));
    p.drawRect(r);
  }
  if (!modal_ && !knife_ && selectedCount() > 0 && !previewing_) giz_.paint(p, vp());
  if (modal_) {
    QPointF ps;
    vp()->project(pivot_, ps);
    p.setPen(QPen(QColor(255, 255, 255, 120), 1, Qt::DashLine));
    p.drawLine(ps, modalCur_);
    if (lock_ >= 0) {
      static const QColor c[4] = {QColor("#ff5d6c"), QColor("#7ed56f"), QColor("#5b9bff"), QColor("#ffa53d")};
      vec3 a = lock_ == 3 ? nAxis_ : vec3(lock_ == 0, lock_ == 1, lock_ == 2);
      float W = 4000 * vp()->pixelSize(pivot_);
      QPointF s0, s1;
      vp()->project(pivot_ - a * W, s0);
      vp()->project(pivot_ + a * W, s1);
      p.setPen(QPen(c[lock_], 1.5));
      p.drawLine(s0, s1);
    }
  }
  // selo do modo no canto
  QString lbl = QString("EDIÇÃO · %1").arg(mode_ == Mode::Vert ? "VÉRTICES" : mode_ == Mode::Edge ? "ARESTAS" : "FACES");
  QFont f = p.font();
  f.setBold(true);
  p.setFont(f);
  QRectF r(vp()->width() / 2.0 - 110, 10, 220, 24);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(30, 22, 12, 220));
  p.drawRoundedRect(r, 12, 12);
  p.setPen(kSelCol);
  p.drawText(r, Qt::AlignCenter, lbl);
}

// ---------------------------------------------------------------- painel
void EditTool::updatePanel() {
  if (!info_) return;
  const Part* p = part();
  if (!p || !mesh_) {
    info_->setText("Selecione uma peça (clique nela) para editar seus vértices, arestas e faces.");
    health_->setText("");
    closeBtn_->setVisible(false);
    return;
  }
  QLocale L;
  info_->setText(QString("<b>%1</b><br>%2 vértices · %3 arestas · %4 faces · %5 tri<br>Selecionado: <b>%6</b> %7")
                     .arg(p->name.toHtmlEscaped())
                     .arg(L.toString(qulonglong(mesh_->V.size())))
                     .arg(L.toString(qulonglong(edges_.size())))
                     .arg(faceCount())
                     .arg(L.toString(qulonglong(mesh_->triCount())))
                     .arg(selectedCount())
                     .arg(mode_ == Mode::Vert ? "vértice(s)" : mode_ == Mode::Edge ? "aresta(s)" : "face(s)"));
  Report r = check(*mesh_);
  if (r.watertight)
    health_->setText("<span style='color:#3ecf8e;font-weight:600'>✓ Fechada (estanque) — pronta para exportar</span>");
  else
    health_->setText(QString("<span style='color:#ff5d6c;font-weight:600'>⚠ Malha aberta</span> — %1 borda(s) abertas, %2 buraco(s), "
                             "%3 aresta(s) não-manifold. Não imprime assim.")
                         .arg(r.boundaryEdges).arg(r.holes).arg(r.nonManifoldEdges));
  closeBtn_->setVisible(!r.watertight);
  if (modeSeg_) modeSeg_->setIndex(int(mode_));
}

QWidget* EditTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Editando", "editmesh");
  c0->setSubtitle("Tab sai do modo de edição");
  info_ = mutedLabel("");
  info_->setTextFormat(Qt::RichText);
  info_->setWordWrap(true);
  c0->body()->addWidget(info_);
  modeSeg_ = new Segmented({"Vértice", "Aresta", "Face"}, {"vertex", "edge", "face"});
  modeSeg_->setObjectName("editMode");
  modeSeg_->setToolTip("Teclas 1, 2 e 3");
  connect(modeSeg_, &Segmented::changed, this, [this](int i) { setMode(Mode(i)); });
  c0->body()->addWidget(modeSeg_);
  xrayT_ = new Toggle("Selecionar através (raio-X) — Alt+Z", false);
  connect(xrayT_, &Toggle::toggled, this, [this](bool v) { xray_ = v; refresh(); });
  c0->body()->addWidget(xrayT_);
  auto* selRow = new QGridLayout;
  selRow->setSpacing(6);
  auto* all = makeButton("Tudo (A)", "boxselect", "chip");
  connect(all, &QPushButton::clicked, this, [this] { selectAll(true); });
  auto* none = makeButton("Nada (Alt+A)", "x", "chip");
  connect(none, &QPushButton::clicked, this, [this] { selectAll(false); });
  auto* linked = makeButton("Conectados (Ctrl+L)", "layers", "chip");
  connect(linked, &QPushButton::clicked, this, [this] { selectLinked(); });
  selRow->addWidget(all, 0, 0);
  selRow->addWidget(none, 0, 1);
  selRow->addWidget(linked, 1, 0, 1, 2);
  c0->body()->addLayout(selRow);
  lay->addWidget(c0);

  auto* c1 = new Card("Transformar", "move");
  auto* tg = new QGridLayout;
  tg->setSpacing(6);
  auto* bg = makeButton("Mover", "move", "chip");
  auto* br = makeButton("Girar", "rotate", "chip");
  auto* bs = makeButton("Escalar", "scale", "chip");
  connect(bg, &QPushButton::clicked, this, [this] { vp()->setFocus(); startModal('g'); });
  connect(br, &QPushButton::clicked, this, [this] { vp()->setFocus(); startModal('r'); });
  connect(bs, &QPushButton::clicked, this, [this] { vp()->setFocus(); startModal('s'); });
  bg->setToolTip("Mover a seleção (G)");
  br->setToolTip("Girar a seleção (R)");
  bs->setToolTip("Escalar a seleção (S)");
  tg->addWidget(bg, 0, 0);
  tg->addWidget(br, 0, 1);
  tg->addWidget(bs, 0, 2);
  c1->body()->addLayout(tg);
  auto* nrm = new NumField("Pela normal", -1000, 1000, 1, 2, "mm", 0.5);
  auto* nrmGo = makeButton("Mover pela normal", "up", "chip");
  connect(nrmGo, &QPushButton::clicked, this, [this, nrm] {
    updatePivot();
    transformSelected(glm::translate(mat4(1), nAxis_ * float(nrm->value())), "Mover pela normal");
  });
  c1->body()->addWidget(nrm);
  c1->body()->addWidget(nrmGo);
  c1->body()->addWidget(mutedLabel("Durante G/R/S: X/Y/Z trava o eixo, N usa a normal, digite o valor e Enter."));
  lay->addWidget(c1);

  auto* c2 = new Card("Modelagem", "extrude");
  auto* mg = new QGridLayout;
  mg->setSpacing(6);
  auto* ext = makeButton("Extrudar (E)", "extrude", "chip");
  connect(ext, &QPushButton::clicked, this, [this] {
    vp()->setFocus();
    startExtrude();
  });
  auto* sub = makeButton("Subdividir", "subdivide", "chip");
  connect(sub, &QPushButton::clicked, this, [this] { subdivide(); });
  auto* kn = makeButton("Faca (K)", "knife", "chip");
  connect(kn, &QPushButton::clicked, this, [this] {
    vp()->setFocus();
    knife_ = true;
    knifePts_.clear();
    knifeDirs_.clear();
    emit hintsChanged();
    status("Faca: clique pontos na superfície · Enter corta · Esc cancela");
  });
  auto* cn = makeButton("Ligar vértices (J)", "connector", "chip");
  connect(cn, &QPushButton::clicked, this, [this] { connectVerts(); });
  auto* del = makeButton("Excluir… (X)", "trash", "chip");
  connect(del, &QPushButton::clicked, this, [this] { deleteMenu(); });
  auto* dis = makeButton("Dissolver", "minus", "chip");
  dis->setToolTip("Vértices: remove e refaz as faces em volta (continua fechada). Faces/arestas: junta faces vizinhas.");
  connect(dis, &QPushButton::clicked, this, [this] { dissolve(); });
  auto* mc = makeButton("Fundir no centro", "merge", "chip");
  connect(mc, &QPushButton::clicked, this, [this] { mergeCenter(); });
  mg->addWidget(ext, 0, 0);
  mg->addWidget(sub, 0, 1);
  mg->addWidget(kn, 1, 0);
  mg->addWidget(cn, 1, 1);
  mg->addWidget(del, 2, 0);
  mg->addWidget(dis, 2, 1);
  mg->addWidget(mc, 3, 0, 1, 2);
  c2->body()->addLayout(mg);
  mergeDist_ = new NumField("Distância", 0.0001, 100, 0.01, 4, "mm", 0.01);
  auto* md = makeButton("Fundir por distância (M)", "magnet", "chip");
  md->setToolTip("Junta vértices mais próximos que a distância (na seleção, ou na peça toda se nada estiver selecionado)");
  connect(md, &QPushButton::clicked, this, [this] { mergeDistance(float(mergeDist_->value())); });
  c2->body()->addWidget(mergeDist_);
  c2->body()->addWidget(md);
  lay->addWidget(c2);

  auto* c3 = new Card("Saúde da malha", "health");
  health_ = new QLabel;
  health_->setTextFormat(Qt::RichText);
  health_->setWordWrap(true);
  c3->body()->addWidget(health_);
  closeBtn_ = makeButton("Fechar malha automaticamente", "repair", "primary");
  closeBtn_->setObjectName("editCloseMesh");
  connect(closeBtn_, &QPushButton::clicked, this, [this] { closeHoles(); });
  c3->body()->addWidget(closeBtn_);
  lay->addWidget(c3);
  lay->addStretch();
  updatePanel();
  return root;
}
