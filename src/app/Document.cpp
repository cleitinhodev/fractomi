#include "Document.h"
#include "Theme.h"
#include <algorithm>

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
  modified_ = true;
}

void Document::beginMerge(const QString& label) {
  if (!undo_.empty() && undo_.back().label == label && redo_.empty() && mergeClock_.isValid() && mergeClock_.elapsed() < 1500) {
    mergeClock_.restart();
    return;
  }
  begin(label);
  mergeClock_.restart();
}

void Document::begin(const QString& label) {
  mergeClock_.invalidate();
  undo_.push_back({label, parts_, sel_, active_, conns_});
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
  touch(p);
  parts_.push_back(std::move(p));
  emit changed();
  return count() - 1;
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
  modified_ = true;
  emit changed();
  emit selectionChanged();
}

void Document::setName(int i, const QString& n) { if (part(i)) { parts_[i].name = n; emit changed(); } }
void Document::setVisible(int i, bool v) { if (part(i)) { parts_[i].visible = v; emit changed(); } }
void Document::setColor(int i, const QColor& c) { if (part(i)) { parts_[i].color = c; emit changed(); } }
void Document::clear() {
  parts_.clear(); sel_.clear(); active_ = -1; colorIdx_ = 0; conns_.clear();
  emit changed(); emit selectionChanged(); emit connectorsChanged();
}

void Document::select(int i, bool additive) {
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
  for (int i : list) if (i >= 0 && i < count()) sel_.push_back(i);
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
  modified_ = true;
  mergeClock_.invalidate();
  emit changed(); emit selectionChanged(); emit connectorsChanged(); emit historyChanged();
}
void Document::undo() {
  if (undo_.empty()) return;
  redo_.push_back({undo_.back().label, parts_, sel_, active_, conns_});
  auto s = std::move(undo_.back());
  undo_.pop_back();
  restore(s);
}
void Document::redo() {
  if (redo_.empty()) return;
  undo_.push_back({redo_.back().label, parts_, sel_, active_, conns_});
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
    if (!p.bvh) const_cast<Document*>(this)->ensureCaches(i);
    Hit h;
    if (p.bvh->raycast(o, d, h, best.hit.t)) { best.part = i; best.hit = h; }
  }
  return best;
}
