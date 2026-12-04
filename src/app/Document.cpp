#include "Document.h"
#include "Theme.h"
#include <algorithm>
#include <functional>
#include <map>
#include "core/Project.h"

using namespace r3d;

Document::Document(QObject* parent) : QObject(parent) {}

int Document::indexOf(int id) const {
  for (int i = 0; i < count(); ++i) if (parts_[i].id == id) return i;
  return -1;
}
bool Document::isSelected(int i) const { return std::find(sel_.begin(), sel_.end(), i) != sel_.end(); }

AABB Document::bounds(bool selectedOnly) const {
  AABB b;
  for (int i = 0; i < count(); ++i) {
    if (!parts_[i].visible) continue;
    if (selectedOnly && !isSelected(i)) continue;
    b.merge(parts_[i].mesh->bbox());
  }
  return b;
}
size_t Document::totalTris() const {
  size_t n = 0;
  for (auto& p : parts_) n += p.mesh ? p.mesh->triCount() : 0;
  return n;
}

void Document::touch(Part& p) {
  p.version = ver_++;
  p.bvh.reset();
  p.report.reset();
  dirty();
}
void Document::dirty() {
  if (modified_) return;
  modified_ = true;
  emit modifiedChanged(true);
}
void Document::setModified(bool m) {
  if (m == modified_) return;
  modified_ = m;
  emit modifiedChanged(m);
}

void Document::beginMerge(const QString& label, int windowMs) {
  if (!undo_.empty() && undo_.back().label == label && redo_.empty() && mergeClock_.isValid() && mergeClock_.elapsed() < windowMs) {
    mergeClock_.restart();
    return;
  }
  begin(label);
  mergeClock_.restart();
}

void Document::begin(const QString& label) {
  mergeClock_.invalidate();
  undo_.push_back({label, parts_, sel_, active_, conns_, folders_});
  if (undo_.size() > 60) undo_.erase(undo_.begin());
  redo_.clear();
  emit historyChanged();
}

int Document::addPart(Mesh m, const QString& name, int ci) {
  Part p;
  p.id = nextId_++;
  p.name = name;
  p.mesh = share(std::move(m));
  p.color = theme::partColor(ci >= 0 ? ci : colorIdx_++);
  int mx = -2;
  for (auto& q : parts_) if (q.folder == 0) mx = std::max(mx, q.order);
  for (auto& f : folders_) if (f.parent == 0) mx = std::max(mx, f.order);
  p.folder = 0;
  p.order = mx + 2;  // fim da raiz = fim da pré-ordem: índices das outras peças não mudam
  touch(p);
  parts_.push_back(std::move(p));
  recomputeEffective();
  emit changed();
  return count() - 1;
}

int Document::addPartAfter(Mesh m, const QString& name, int afterId, int ci) {
  int a = indexOf(afterId);
  if (a < 0) return addPart(std::move(m), name, ci);
  Part p;
  p.id = nextId_++;
  p.name = name;
  p.mesh = share(std::move(m));
  p.color = theme::partColor(ci >= 0 ? ci : colorIdx_++);
  p.folder = parts_[a].folder;
  p.order = parts_[a].order + 1;  // logo depois (as ordens normalizadas são pares)
  touch(p);
  int id = p.id;
  parts_.push_back(std::move(p));
  normalize();
  emit changed();
  emit selectionChanged();
  return indexOf(id);
}

void Document::setMesh(int i, Mesh m) { setMeshPtr(i, share(std::move(m))); }
void Document::setMeshPtr(int i, MeshPtr m) {
  if (!part(i)) return;
  parts_[i].mesh = std::move(m);
  touch(parts_[i]);
  emit changed();
}

void Document::removePart(int i) {
  if (!part(i)) return;
  parts_.erase(parts_.begin() + i);
  std::vector<int> ns;
  for (int s : sel_) if (s != i) ns.push_back(s > i ? s - 1 : s);
  sel_ = ns;
  active_ = sel_.empty() ? -1 : sel_.back();
  dirty();
  emit changed();
  emit selectionChanged();
}

void Document::setName(int i, const QString& n) { if (part(i) && parts_[i].name != n) { parts_[i].name = n; dirty(); emit changed(); } }
void Document::setVisible(int i, bool v) {
  if (!part(i) || parts_[i].ownVisible == v) return;
  parts_[i].ownVisible = v;
  recomputeEffective();
  dirty();
  emit changed();
}
void Document::setColor(int i, const QColor& c) { if (part(i)) { parts_[i].color = c; dirty(); emit changed(); } }
void Document::setLocked(int i, bool l) {
  if (!part(i) || parts_[i].ownLocked == l) return;
  parts_[i].ownLocked = l;
  bool selCh = false;
  {
    size_t n = sel_.size();
    recomputeEffective();
    selCh = sel_.size() != n;
  }
  dirty();
  emit changed();
  if (selCh) emit selectionChanged();
}
void Document::clear() {
  parts_.clear(); sel_.clear(); active_ = -1; colorIdx_ = 0; conns_.clear();
  folders_.clear(); nextFolderId_ = 1;
  emit changed(); emit selectionChanged(); emit connectorsChanged();
}
void Document::clearHistory() {
  undo_.clear(); redo_.clear();
  mergeClock_.invalidate();
  emit historyChanged();
}

void Document::select(int i, bool additive) {
  if (part(i) && parts_[i].locked) {  // camada bloqueada: não entra na seleção
    if (!additive) { sel_.clear(); active_ = -1; emit selectionChanged(); }
    return;
  }
  if (!additive) sel_.clear();
  if (i >= 0 && i < count()) {
    auto it = std::find(sel_.begin(), sel_.end(), i);
    if (it != sel_.end() && additive) { sel_.erase(it); active_ = sel_.empty() ? -1 : sel_.back(); }
    else { if (it == sel_.end()) sel_.push_back(i); active_ = i; }
  } else if (!additive) active_ = -1;
  emit selectionChanged();
}
void Document::selectOnly(const std::vector<int>& list) {
  sel_.clear();
  for (int i : list)
    if (i >= 0 && i < count() && !parts_[i].locked && std::find(sel_.begin(), sel_.end(), i) == sel_.end()) sel_.push_back(i);
  active_ = sel_.empty() ? -1 : sel_.back();
  emit selectionChanged();
}
void Document::clearSelection() { sel_.clear(); active_ = -1; emit selectionChanged(); }

void Document::restore(Snap& s) {
  // mantém versão/caches das peças cuja malha não mudou (evita reenviar tudo à GPU)
  for (auto& p : s.parts) {
    bool same = false;
    for (auto& q : parts_)
      if (q.id == p.id && q.mesh == p.mesh) { p.version = q.version; if (!p.bvh) p.bvh = q.bvh; if (!p.report) p.report = q.report; same = true; break; }
    if (!same) p.version = ver_++;
  }
  parts_ = std::move(s.parts); sel_ = std::move(s.sel); active_ = s.active; conns_ = std::move(s.conns);
  folders_ = std::move(s.folders);
  for (auto& f : folders_) nextFolderId_ = std::max(nextFolderId_, f.id + 1);
  recomputeEffective();
  dirty();
  mergeClock_.invalidate();
  emit changed(); emit selectionChanged(); emit connectorsChanged(); emit historyChanged();
}
void Document::undo() {
  if (undo_.empty()) return;
  redo_.push_back({undo_.back().label, parts_, sel_, active_, conns_, folders_});
  auto s = std::move(undo_.back());
  undo_.pop_back();
  restore(s);
}
void Document::redo() {
  if (redo_.empty()) return;
  undo_.push_back({redo_.back().label, parts_, sel_, active_, conns_, folders_});
  auto s = std::move(redo_.back());
  redo_.pop_back();
  restore(s);
}

void Document::ensureCaches(int i) {
  if (!part(i)) return;
  Part& p = parts_[i];
  if (!p.bvh) {
    auto b = std::make_shared<Bvh>();
    b->build(p.mesh);
    p.bvh = b;
  }
  if (!p.report) p.report = std::make_shared<Report>(check(*p.mesh));
}

PickHit Document::pick(const vec3& o, const vec3& d, bool visibleOnly) const {
  PickHit best;
  for (int i = 0; i < count(); ++i) {
    const Part& p = parts_[i];
    if (visibleOnly && !p.visible) continue;
    if (p.locked) continue;  // camadas bloqueadas continuam visíveis, mas não são clicáveis
    if (!p.bvh) const_cast<Document*>(this)->ensureCaches(i);
    Hit h;
    if (p.bvh->raycast(o, d, h, best.hit.t)) { best.part = i; best.hit = h; }
  }
  return best;
}

// ------------------------------------------------------------------ árvore de camadas
const Folder* Document::folder(int id) const {
  for (auto& f : folders_) if (f.id == id) return &f;
  return nullptr;
}
Folder* Document::folderMut(int id) {
  for (auto& f : folders_) if (f.id == id) return &f;
  return nullptr;
}
bool Document::folderWithin(int fid, int ancestor) const {
  for (int guard = 0; fid && guard <= int(folders_.size()); ++guard) {
    if (fid == ancestor) return true;
    const Folder* f = folder(fid);
    fid = f ? f->parent : 0;
  }
  return ancestor == 0;
}
QStringList Document::folderPath(int fid) const {
  QStringList out;
  for (int guard = 0; fid && guard <= int(folders_.size()); ++guard) {
    const Folder* f = folder(fid);
    if (!f) break;
    out.prepend(f->name);
    fid = f->parent;
  }
  return out;
}
int Document::lockedCount() const {
  int n = 0;
  for (auto& p : parts_) n += p.locked;
  return n;
}

std::vector<LayerRef> Document::children(int fid) const {
  struct K { int order; int kind; int pos; LayerRef r; };
  std::vector<K> v;
  for (size_t i = 0; i < folders_.size(); ++i)
    if (folders_[i].parent == fid) v.push_back({folders_[i].order, 0, int(i), {true, folders_[i].id}});
  for (size_t i = 0; i < parts_.size(); ++i)
    if (parts_[i].folder == fid) v.push_back({parts_[i].order, 1, int(i), {false, parts_[i].id}});
  std::stable_sort(v.begin(), v.end(), [](const K& a, const K& b) {
    if (a.order != b.order) return a.order < b.order;
    if (a.kind != b.kind) return a.kind < b.kind;
    return a.pos < b.pos;
  });
  std::vector<LayerRef> out;
  for (auto& k : v) out.push_back(k.r);
  return out;
}

std::vector<LayerEntry> Document::layout() const {
  std::vector<LayerEntry> out;
  std::function<void(int, int)> walk = [&](int fid, int depth) {
    if (depth > 64) return;
    for (auto& r : children(fid)) {
      out.push_back({r, fid});
      if (r.folder) walk(r.id, depth + 1);
    }
  };
  walk(0, 0);
  return out;
}

void Document::recomputeEffective() {
  std::map<int, std::pair<bool, bool>> eff;  // id → (visível, bloqueado)
  std::function<std::pair<bool, bool>(int, int)> get = [&](int fid, int depth) -> std::pair<bool, bool> {
    if (!fid || depth > 64) return {true, false};
    auto it = eff.find(fid);
    if (it != eff.end()) return it->second;
    const Folder* f = folder(fid);
    if (!f) return {true, false};
    auto up = get(f->parent, depth + 1);
    auto r = std::make_pair(up.first && f->ownVisible, up.second || f->ownLocked);
    eff[fid] = r;
    return r;
  };
  for (auto& f : folders_) { auto e = get(f.id, 0); f.visible = e.first; f.locked = e.second; }
  for (auto& p : parts_) {
    if (p.folder && !folder(p.folder)) p.folder = 0;
    auto e = get(p.folder, 0);
    p.visible = e.first && p.ownVisible;
    p.locked = e.second || p.ownLocked;
  }
  // bloqueadas saem da seleção
  std::vector<int> ns;
  for (int i : sel_) if (i >= 0 && i < count() && !parts_[i].locked) ns.push_back(i);
  if (ns.size() != sel_.size()) {
    sel_ = ns;
    if (active_ >= 0 && (active_ >= count() || parts_[active_].locked)) active_ = sel_.empty() ? -1 : sel_.back();
  }
}

void Document::normalize() {
  // pastas órfãs ou em ciclo vão para a raiz
  for (auto& f : folders_) {
    if (f.parent && (!folder(f.parent) || f.parent == f.id)) f.parent = 0;
    int cur = f.parent;
    for (int guard = 0; cur && guard <= int(folders_.size()); ++guard) {
      const Folder* g = folder(cur);
      if (!g) break;
      if (g->parent == f.id) { f.parent = 0; break; }
      cur = g->parent;
    }
  }
  for (auto& p : parts_) if (p.folder && !folder(p.folder)) p.folder = 0;
  // ordem 0, 2, 4… entre irmãos e peças em pré-ordem
  std::vector<int> newOrder;  // índices antigos na nova ordem
  std::map<int, int> partPos;
  for (size_t i = 0; i < parts_.size(); ++i) partPos[parts_[i].id] = int(i);
  std::function<void(int, int)> walk = [&](int fid, int depth) {
    if (depth > 64) return;
    auto ch = children(fid);
    int k = 0;
    for (auto& r : ch) {
      if (r.folder) { folderMut(r.id)->order = 2 * k++; walk(r.id, depth + 1); }
      else { int i = partPos[r.id]; parts_[i].order = 2 * k++; newOrder.push_back(i); }
    }
  };
  walk(0, 0);
  if (newOrder.size() == parts_.size()) {
    std::vector<int> remap(parts_.size());
    std::vector<Part> np;
    np.reserve(parts_.size());
    for (size_t k = 0; k < newOrder.size(); ++k) { remap[newOrder[k]] = int(k); np.push_back(std::move(parts_[newOrder[k]])); }
    parts_ = std::move(np);
    for (int& s : sel_) s = remap[s];
    if (active_ >= 0) active_ = remap[active_];
  }
  recomputeEffective();
}

int Document::createFolder(const QString& name, int parent, int afterOrder) {
  if (parent && !folder(parent)) parent = 0;
  Folder f;
  f.id = nextFolderId_++;
  f.name = name;
  f.parent = parent;
  if (afterOrder >= 0) f.order = afterOrder + 1;
  else {
    int mx = -2;
    for (auto& r : children(parent)) {
      int o = r.folder ? folder(r.id)->order : parts_[indexOf(r.id)].order;
      mx = std::max(mx, o);
    }
    f.order = mx + 2;
  }
  folders_.push_back(f);
  normalize();
  dirty();
  emit changed();
  emit selectionChanged();
  return f.id;
}
void Document::renameFolder(int id, const QString& n) {
  if (auto* f = folderMut(id); f && f->name != n) { f->name = n; dirty(); emit changed(); }
}
void Document::setFolderVisible(int id, bool v) {
  auto* f = folderMut(id);
  if (!f || f->ownVisible == v) return;
  f->ownVisible = v;
  recomputeEffective();
  dirty();
  emit changed();
}
void Document::setFolderLocked(int id, bool l) {
  auto* f = folderMut(id);
  if (!f || f->ownLocked == l) return;
  f->ownLocked = l;
  size_t n = sel_.size();
  recomputeEffective();
  dirty();
  emit changed();
  if (sel_.size() != n) emit selectionChanged();
}
void Document::setFolderCollapsed(int id, bool c) {
  if (auto* f = folderMut(id)) f->collapsed = c;  // só aparência: não marca o projeto como alterado
}
void Document::deleteFolder(int id, bool withContents) {
  const Folder* f = folder(id);
  if (!f) return;
  int parent = f->parent;
  if (withContents) {
    std::vector<int> gone;
    for (int i = 0; i < count(); ++i) if (folderWithin(parts_[i].folder, id)) gone.push_back(i);
    std::vector<int> ns;
    for (int s : sel_) {
      if (std::find(gone.begin(), gone.end(), s) != gone.end()) continue;
      int shift = int(std::count_if(gone.begin(), gone.end(), [s](int g) { return g < s; }));
      ns.push_back(s - shift);
    }
    for (auto it = gone.rbegin(); it != gone.rend(); ++it) parts_.erase(parts_.begin() + *it);
    sel_ = ns;
    active_ = sel_.empty() ? -1 : sel_.back();
    std::vector<int> fids;
    for (auto& g : folders_) if (folderWithin(g.id, id)) fids.push_back(g.id);
    folders_.erase(std::remove_if(folders_.begin(), folders_.end(), [&](const Folder& g) {
      return std::find(fids.begin(), fids.end(), g.id) != fids.end(); }), folders_.end());
  } else {
    // o conteúdo ocupa o lugar da pasta, na mesma ordem
    std::vector<LayerRef> seq;
    for (auto& r : children(parent)) {
      if (r.folder && r.id == id) for (auto& c : children(id)) seq.push_back(c);
      else seq.push_back(r);
    }
    folders_.erase(std::remove_if(folders_.begin(), folders_.end(), [id](const Folder& g) { return g.id == id; }), folders_.end());
    int k = 0;
    for (auto& r : seq) {
      if (r.folder) { if (auto* g = folderMut(r.id)) { g->parent = parent; g->order = 2 * k++; } }
      else { int i = indexOf(r.id); if (i >= 0) { parts_[i].folder = parent; parts_[i].order = 2 * k++; } }
    }
  }
  normalize();
  dirty();
  emit changed();
  emit selectionChanged();
}

void Document::setLayout(const std::vector<LayerEntry>& entries) {
  std::map<int, int> counter;  // por pasta-mãe
  for (auto& e : entries) {
    int parent = (e.parent && folder(e.parent)) ? e.parent : 0;
    if (e.ref.folder) {
      Folder* f = folderMut(e.ref.id);
      if (!f) continue;
      if (parent && folderWithin(parent, f->id)) parent = f->parent;  // não entra em si mesma
      f->parent = parent;
      f->order = 2 * counter[parent]++;
    } else {
      int i = indexOf(e.ref.id);
      if (i < 0) continue;
      parts_[i].folder = parent;
      parts_[i].order = 2 * counter[parent]++;
    }
  }
  normalize();
  dirty();
  emit changed();
  emit selectionChanged();
}

void Document::moveInto(const std::vector<LayerRef>& items, int fid) {
  if (fid && !folder(fid)) return;
  int mx = -2;
  for (auto& r : children(fid)) mx = std::max(mx, r.folder ? folder(r.id)->order : parts_[indexOf(r.id)].order);
  for (auto& r : items) {
    if (r.folder) {
      Folder* f = folderMut(r.id);
      if (!f || folderWithin(fid, f->id)) continue;
      f->parent = fid;
      f->order = (mx += 2);
    } else {
      int i = indexOf(r.id);
      if (i < 0) continue;
      parts_[i].folder = fid;
      parts_[i].order = (mx += 2);
    }
  }
  normalize();
  dirty();
  emit changed();
  emit selectionChanged();
}

void Document::moveStep(const LayerRef& item, int delta) {
  int parent = 0;
  if (item.folder) { if (auto* f = folder(item.id)) parent = f->parent; else return; }
  else { int i = indexOf(item.id); if (i < 0) return; parent = parts_[i].folder; }
  auto seq = children(parent);
  auto it = std::find(seq.begin(), seq.end(), item);
  if (it == seq.end()) return;
  int pos = int(it - seq.begin()), to = pos + delta;
  if (to < 0 || to >= int(seq.size())) return;
  std::swap(seq[pos], seq[to]);
  int k = 0;
  for (auto& r : seq) {
    if (r.folder) folderMut(r.id)->order = 2 * k++;
    else parts_[indexOf(r.id)].order = 2 * k++;
  }
  normalize();
  dirty();
  emit changed();
  emit selectionChanged();
}

// ------------------------------------------------------------------ projeto
void Document::toProject(project::Data& d) const {
  for (auto& f : folders_)
    d.folders.push_back({f.id, f.name.toStdString(), f.parent, f.order, f.ownVisible, f.ownLocked, f.collapsed});
  for (auto& p : parts_) {
    project::Part q;
    q.id = p.id;
    q.name = p.name.toStdString();
    q.rgba = uint32_t(p.color.red()) << 24 | uint32_t(p.color.green()) << 16 | uint32_t(p.color.blue()) << 8 | uint32_t(p.color.alpha());
    q.folder = p.folder;
    q.order = p.order;
    q.visible = p.ownVisible;
    q.locked = p.ownLocked;
    q.mesh = p.mesh;
    d.parts.push_back(std::move(q));
  }
  d.connectors = conns_;
  QStringList sel;
  for (int i : sel_) sel << QString::number(parts_[i].id);
  d.meta["selection"] = sel.join(',').toStdString();
  d.meta["active"] = std::to_string(active_ >= 0 ? parts_[active_].id : 0);
  d.meta["colorIndex"] = std::to_string(colorIdx_);
}

void Document::fromProject(const project::Data& d) {
  parts_.clear(); sel_.clear(); active_ = -1; folders_.clear();
  nextId_ = 1; nextFolderId_ = 1;
  for (auto& f : d.folders) {
    Folder g;
    g.id = f.id; g.name = QString::fromStdString(f.name); g.parent = f.parent; g.order = f.order;
    g.ownVisible = f.visible; g.ownLocked = f.locked; g.collapsed = f.collapsed;
    folders_.push_back(g);
    nextFolderId_ = std::max(nextFolderId_, f.id + 1);
  }
  for (auto& q : d.parts) {
    Part p;
    p.id = q.id > 0 ? q.id : 0;
    for (auto& o : parts_) if (o.id == p.id) p.id = 0;  // ids repetidos/invalidos recebem novos
    p.name = QString::fromStdString(q.name);
    p.mesh = q.mesh ? q.mesh : share(Mesh{});
    p.color = QColor(int(q.rgba >> 24 & 255), int(q.rgba >> 16 & 255), int(q.rgba >> 8 & 255), int(q.rgba & 255));
    p.folder = q.folder; p.order = q.order; p.ownVisible = q.visible; p.ownLocked = q.locked;
    p.version = ver_++;
    parts_.push_back(std::move(p));
  }
  for (auto& p : parts_) nextId_ = std::max(nextId_, p.id + 1);
  for (auto& p : parts_) if (p.id == 0) p.id = nextId_++;
  conns_ = d.connectors;
  auto meta = [&](const char* k) { auto it = d.meta.find(k); return it == d.meta.end() ? QString() : QString::fromStdString(it->second); };
  colorIdx_ = std::max(meta("colorIndex").toInt(), int(parts_.size()));
  normalize();
  std::vector<int> sel;
  for (auto& s : meta("selection").split(',', Qt::SkipEmptyParts)) if (int i = indexOf(s.toInt()); i >= 0) sel.push_back(i);
  int act = indexOf(meta("active").toInt());
  if (act >= 0) { sel.erase(std::remove(sel.begin(), sel.end(), act), sel.end()); sel.push_back(act); }
  sel_.clear();
  for (int i : sel) if (!parts_[i].locked) sel_.push_back(i);
  active_ = sel_.empty() ? -1 : sel_.back();
  undo_.clear(); redo_.clear();
  modified_ = false;
  emit changed(); emit selectionChanged(); emit connectorsChanged(); emit historyChanged();
  emit modifiedChanged(false);
}
