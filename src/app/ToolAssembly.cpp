#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <cmath>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

// =====================================================================================  ENCAIXES
QString ConnectorTool::onboarding() const {
  return "Depois de cortar, <b>clique na face de corte</b> (onde as duas peças se encostam) para colocar um pino.<br>"
         "A peça clicada recebe o <b>pino</b>; a outra recebe o <b>furo com folga</b>. Arraste para mover, "
         "<b>botão direito</b> apaga. Dica: esconda uma peça (olho) para ver a face.";
}
QList<MouseHint> ConnectorTool::hints() const {
  return {{"LMB", "Colocar / arrastar encaixe"}, {"RMB", "Apagar encaixe (clique)"}, {"Enter", "Aplicar"}, {"Del", "Apagar selecionado"}};
}

void ConnectorTool::activate() { syncPanel(); }

void ConnectorTool::docChanged() {
  if (!conns_.empty() && (doc()->indexOf(pinId_) < 0 || doc()->indexOf(holeId_) < 0)) {
    conns_.clear();
    sel_ = -1;
    ghostDirty_ = true;
  }
  syncPanel();
}

int ConnectorTool::findMate(int i, const vec3& p, const vec3& n) const {
  int best = -1;
  float bd = 1e30f;
  for (int j = 0; j < doc()->count(); ++j) {
    if (j == i || !doc()->part(j)->visible) continue;
    const Part* q = doc()->part(j);
    float tol = std::max(0.05f, q->mesh->bbox().diag() * 2e-4f);
    if (!q->bvh) const_cast<Document*>(doc())->ensureCaches(j);
    for (float s : {1.0f, -1.0f}) {
      Hit h;
      if (q->bvh->raycast(p + n * (0.8f * s), -n * s, h, 1.6f)) {
        float d = glm::distance(h.p, p);
        if (d < tol && d < bd) { bd = d; best = j; }
      }
    }
  }
  if (best < 0) {
    // sem face coincidente: aceita a peça mais próxima à frente da normal (peças afastadas após o corte)
    for (int j = 0; j < doc()->count(); ++j) {
      if (j == i || !doc()->part(j)->visible) continue;
      const Part* q = doc()->part(j);
      if (!q->bvh) const_cast<Document*>(doc())->ensureCaches(j);
      Hit h;
      if (q->bvh->raycast(p + n * 0.01f, n, h, 60.0f) && h.t < bd) { bd = h.t; best = j; }
    }
  }
  return best;
}

int ConnectorTool::connAt(const QPointF& p) const {
  int best = -1;
  double bd = 12;
  for (size_t i = 0; i < conns_.size(); ++i) {
    QPointF s;
    if (!vp()->project(conns_[i].p, s)) continue;
    double d = std::hypot(s.x() - p.x(), s.y() - p.y());
    if (d < bd) { bd = d; best = int(i); }
  }
  return best;
}

bool ConnectorTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  int c = connAt(e->position());
  if (c >= 0) { sel_ = drag_ = c; syncPanel(); return true; }
  PickHit ph = vp()->pickAt(e->position());
  if (!ph.ok()) return false;
  const Part* P = doc()->part(ph.part);
  vec3 n = P->mesh->faceNormal(ph.hit.tri);
  int mate = findMate(ph.part, ph.hit.p, n);
  if (mate < 0) { toast("Clique na face de corte, onde duas peças se encostam", 2); return true; }
  int mateId = doc()->part(mate)->id;
  bool asPin = true;
  if (!conns_.empty()) {
    if (P->id == pinId_ && mateId == holeId_) asPin = true;
    else if (P->id == holeId_ && mateId == pinId_) asPin = false;
    else { toast("Aplique (ou limpe) os encaixes do par atual antes de começar outro", 2); return true; }
  } else {
    pinId_ = P->id;
    holeId_ = mateId;
  }
  fromPanel();
  Connector cn = proto_;
  cn.p = ph.hit.p;
  cn.n = asPin ? n : -n;
  conns_.push_back(cn);
  sel_ = drag_ = int(conns_.size()) - 1;
  ghostDirty_ = true;
  syncPanel();
  return true;
}

bool ConnectorTool::move(QMouseEvent* e) {
  if (drag_ < 0) {
    int h = connAt(e->position());
    bool ch = h != hover_;
    hover_ = h;
    return ch;
  }
  Connector& c = conns_[drag_];
  vec3 ro, rd;
  vp()->ray(e->position(), ro, rd);
  float den = glm::dot(c.n, rd);
  if (std::abs(den) < 1e-6f) return true;
  vec3 q = ro + rd * (glm::dot(c.p - ro, c.n) / den);
  c.p = q;
  ghostDirty_ = true;
  return true;
}

bool ConnectorTool::release(QMouseEvent*) {
  if (drag_ < 0) return false;
  drag_ = -1;
  return true;
}

bool ConnectorTool::rightClick(QMouseEvent* e) {
  int c = connAt(e->position());
  if (c < 0) return false;
  conns_.erase(conns_.begin() + c);
  sel_ = -1;
  ghostDirty_ = true;
  syncPanel();
  return true;
}

bool ConnectorTool::key(QKeyEvent* e) {
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && sel_ >= 0 && sel_ < (int)conns_.size()) {
    conns_.erase(conns_.begin() + sel_);
    sel_ = -1;
    ghostDirty_ = true;
    syncPanel();
    return true;
  }
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { apply(); return true; }
  if (e->key() == Qt::Key_Escape) { conns_.clear(); sel_ = -1; ghostDirty_ = true; syncPanel(); return true; }
  return false;
}

void ConnectorTool::drawGL(Renderer& R) {
  if (ghostDirty_) {
    for (auto& g : ghosts_) R.release(g);
    ghosts_.assign(conns_.size(), GpuMesh());
    for (size_t i = 0; i < conns_.size(); ++i) {
      const Connector& c = conns_[i];
      float emb = std::max(1.0f, c.size * 0.5f);
      R.upload(ghosts_[i], connectorSolid(c, c.mode == ConnMode::Fixed ? -emb : -c.depth, c.depth, 0));
    }
    ghostDirty_ = false;
  }
  for (size_t i = 0; i < ghosts_.size(); ++i) {
    QColor col = (int)i == sel_ ? theme::accent : QColor("#ffb04a");
    R.drawGhost(ghosts_[i], col, 0.35f, false);
    R.drawGhost(ghosts_[i], col, 0.75f, true);
  }
}

void ConnectorTool::paint(QPainter& p) {
  for (size_t i = 0; i < conns_.size(); ++i) {
    QPointF s;
    if (!vp()->project(conns_[i].p, s)) continue;
    bool hot = (int)i == sel_ || (int)i == hover_;
    p.setPen(QPen(QColor(12, 14, 18), 1.5));
    p.setBrush(hot ? theme::accent : QColor("#ffb04a"));
    p.drawEllipse(s, hot ? 6.5 : 5, hot ? 6.5 : 5);
    if ((int)i == sel_) {
      p.setPen(QColor("#e6e8ee"));
      p.drawText(s + QPointF(10, -8), QString("⌀%1 × %2 mm").arg(conns_[i].size, 0, 'f', 1).arg(conns_[i].depth, 0, 'f', 1));
    }
  }
}

void ConnectorTool::fromPanel() {
  if (!size_) return;
  proto_.size = float(size_->value());
  proto_.depth = float(depth_->value());
  proto_.clearance = float(clear_->value());
  proto_.shape = ConnShape(shape_->index());
  proto_.mode = ConnMode(mode_->index());
}

void ConnectorTool::syncPanel() {
  if (!pair_) return;
  int a = doc()->indexOf(pinId_), b = doc()->indexOf(holeId_);
  if (conns_.empty() || a < 0 || b < 0)
    pair_->setText("Clique na face de corte para colocar o primeiro encaixe.");
  else
    pair_->setText("Pino em <b>" + doc()->part(a)->name.toHtmlEscaped() + "</b><br>Furo em <b>" + doc()->part(b)->name.toHtmlEscaped() + "</b>");
  count_->setText(QString("%1 encaixe(s)").arg(conns_.size()));
  if (sel_ >= 0 && sel_ < (int)conns_.size()) {
    const Connector& c = conns_[sel_];
    size_->setValue(c.size);
    depth_->setValue(c.depth);
    clear_->setValue(c.clearance);
    shape_->setIndex(int(c.shape));
    mode_->setIndex(int(c.mode));
  }
  refresh();
}

QWidget* ConnectorTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Par de peças", "connector");
  pair_ = mutedLabel("");
  pair_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(pair_);
  auto* inv = makeButton("Inverter pino ↔ furo", "rotate");
  connect(inv, &QPushButton::clicked, this, [this] {
    std::swap(pinId_, holeId_);
    for (auto& c : conns_) c.n = -c.n;
    ghostDirty_ = true;
    syncPanel();
  });
  c0->body()->addWidget(inv);
  lay->addWidget(c0);

  auto* c1 = new Card("Formato do encaixe", "settings");
  shape_ = new Segmented({"Cilindro", "Quadrado", "Hexágono", "Cone"});
  mode_ = new Segmented({"Pino fixo", "Pino solto"});
  mode_->setToolTip("Fixo: o pino nasce numa peça. Solto: furo nas duas peças + pino separado para imprimir.");
  size_ = new NumField("Diâmetro", 1, 200, proto_.size, 2, "mm", 0.5);
  depth_ = new NumField("Profundidade", 1, 300, proto_.depth, 2, "mm", 0.5);
  clear_ = new NumField("Folga", 0, 3, proto_.clearance, 2, "mm", 0.05);
  clear_->setToolTip("Espaço entre pino e furo. 0,15–0,25 mm costuma ir bem em FDM; 0,1 mm em resina.");
  auto upd = [this] {
    fromPanel();
    if (sel_ >= 0 && sel_ < (int)conns_.size()) {
      vec3 p = conns_[sel_].p, n = conns_[sel_].n;
      conns_[sel_] = proto_;
      conns_[sel_].p = p;
      conns_[sel_].n = n;
      ghostDirty_ = true;
      refresh();
    }
  };
  connect(shape_, &Segmented::changed, this, upd);
  connect(mode_, &Segmented::changed, this, upd);
  connect(size_, &NumField::changed, this, upd);
  connect(depth_, &NumField::changed, this, upd);
  connect(clear_, &NumField::changed, this, upd);
  for (QWidget* w : std::initializer_list<QWidget*>{shape_, mode_, size_, depth_, clear_}) c1->body()->addWidget(w);
  auto* all = makeButton("Usar em todos os encaixes");
  connect(all, &QPushButton::clicked, this, [this] {
    fromPanel();
    for (auto& c : conns_) { vec3 p = c.p, n = c.n; c = proto_; c.p = p; c.n = n; }
    ghostDirty_ = true;
    refresh();
  });
  c1->body()->addWidget(all);
  lay->addWidget(c1);

  auto* c2 = new Card("Aplicar", "ok");
  count_ = mutedLabel("");
  c2->body()->addWidget(count_);
  auto* rm = makeButton("Remover todos", "trash");
  connect(rm, &QPushButton::clicked, this, [this] { conns_.clear(); sel_ = -1; ghostDirty_ = true; syncPanel(); });
  auto* ap = makeButton("Aplicar encaixes  (Enter)", "ok", "primary");
  connect(ap, &QPushButton::clicked, this, &ConnectorTool::apply);
  c2->body()->addWidget(rm);
  c2->body()->addWidget(ap);
  lay->addWidget(c2);
  lay->addStretch();
  syncPanel();
  return root;
}

void ConnectorTool::apply() {
  int a = doc()->indexOf(pinId_), b = doc()->indexOf(holeId_);
  if (conns_.empty() || a < 0 || b < 0) { toast("Coloque ao menos um encaixe na face de corte", 2); return; }
  MeshPtr pin = doc()->part(a)->mesh, hole = doc()->part(b)->mesh;
  auto list = conns_;
  int pid = pinId_, hid = holeId_;
  mw_->run<ConnResult>("Aplicar encaixes", [pin, hole, list]() { return applyConnectors(*pin, *hole, list); },
                       [this, pid, hid](ConnResult& r, double secs) {
    int a = doc()->indexOf(pid), b = doc()->indexOf(hid);
    if (a < 0 || b < 0) return;
    if (!r.ok) { toast("Não foi possível aplicar: " + QString::fromStdString(r.error), 3); return; }
    doc()->begin("Encaixes");
    doc()->setMesh(a, std::move(r.pin));
    doc()->setMesh(b, std::move(r.hole));
    int k = 1;
    for (auto& d : r.dowels) doc()->addPart(std::move(d), QString("Pino solto %1").arg(k++));
    conns_.clear();
    sel_ = -1;
    ghostDirty_ = true;
    syncPanel();
    toast(QString("Encaixes aplicados com folga ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
  });
}

// =====================================================================================  BOOLEANAS
QString BooleanTool::onboarding() const {
  return "Clique na peça <b>A</b> e depois <b>Shift+clique</b> nas peças <b>B</b>.<br>"
         "Escolha <b>Unir</b>, <b>Subtrair</b> (A − B) ou <b>Interseção</b>. O resultado é sempre uma malha fechada.";
}
QList<MouseHint> BooleanTool::hints() const { return {{"LMB", "Escolher peça A"}, {"Shift+LMB", "Adicionar peça B"}}; }

bool BooleanTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  bool add = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
  if (ph.ok()) doc()->select(ph.part, add);
  else if (!add) doc()->clearSelection();
  return true;
}
bool BooleanTool::move(QMouseEvent* e) {
  int h = vp()->pickAt(e->position()).part;
  bool ch = h != hover_;
  hover_ = h;
  return ch;
}

void BooleanTool::selectionChanged() {
  if (!a_) return;
  const auto& s = doc()->selection();
  int A = doc()->active();
  a_->setText(A >= 0 ? "<b>A:</b> " + doc()->part(A)->name.toHtmlEscaped() : "<b>A:</b> —");
  QStringList bs;
  for (int i : s) if (i != A) bs << doc()->part(i)->name.toHtmlEscaped();
  b_->setText("<b>B:</b> " + (bs.isEmpty() ? QString("— (Shift+clique em outra peça)") : bs.join(", ")));
  for (auto* b : ops_) b->setEnabled(A >= 0 && !bs.isEmpty());
}

QWidget* BooleanTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Peças", "boolean");
  a_ = new QLabel;
  b_ = new QLabel;
  a_->setTextFormat(Qt::RichText);
  b_->setTextFormat(Qt::RichText);
  b_->setWordWrap(true);
  c0->body()->addWidget(a_);
  c0->body()->addWidget(b_);
  lay->addWidget(c0);
  auto* c1 = new Card("Operação", "sparkles");
  const char* names[3] = {"Unir  (A ∪ B)", "Subtrair  (A − B)", "Interseção  (A ∩ B)"};
  const char* icons[3] = {"union", "subtract", "intersect"};
  for (int i = 0; i < 3; ++i) {
    auto* b = makeButton(QString::fromUtf8(names[i]), icons[i], i == 1 ? "primary" : "");
    connect(b, &QPushButton::clicked, this, [this, i] { run(i); });
    c1->body()->addWidget(b);
    ops_ << b;
  }
  keep_ = new Toggle("Manter as peças B", false);
  c1->body()->addWidget(keep_);
  lay->addWidget(c1);
  lay->addStretch();
  selectionChanged();
  return root;
}

void BooleanTool::run(int op) {
  int A = doc()->active();
  if (A < 0) return;
  std::vector<MeshPtr> bs;
  std::vector<int> bIds;
  for (int i : doc()->selection())
    if (i != A) { bs.push_back(doc()->part(i)->mesh); bIds.push_back(doc()->part(i)->id); }
  if (bs.empty()) { toast("Selecione também a peça B (Shift+clique)", 2); return; }
  MeshPtr a = doc()->part(A)->mesh;
  int aId = doc()->part(A)->id;
  bool keep = keep_ && keep_->isChecked();
  boolean::Op o = op == 0 ? boolean::Op::Union : op == 1 ? boolean::Op::Subtract : boolean::Op::Intersect;
  mw_->run<boolean::Result>("Booleana", [a, bs, o]() {
    std::vector<std::pair<const Mesh*, boolean::Op>> ops;
    for (auto& b : bs) ops.push_back({b.get(), o});
    return boolean::runMany(*a, ops);
  }, [this, aId, bIds, keep, op](boolean::Result& r, double secs) {
    int A = doc()->indexOf(aId);
    if (A < 0) return;
    if (!r.ok) { toast("Falha na booleana: " + QString::fromStdString(r.error), 3); return; }
    if (r.mesh.empty()) { toast("O resultado ficou vazio (as peças não se tocam?)", 2); return; }
    doc()->begin(op == 0 ? "Unir" : op == 1 ? "Subtrair" : "Interseção");
    doc()->setMesh(A, std::move(r.mesh));
    if (!keep) {
      std::vector<int> idx;
      for (int id : bIds) idx.push_back(doc()->indexOf(id));
      std::sort(idx.rbegin(), idx.rend());
      for (int i : idx) if (i >= 0) doc()->removePart(i);
    }
    doc()->select(doc()->indexOf(aId));
    toast(QString("Booleana concluída ✓ (%1 s)").arg(secs, 0, 'f', 2), 1);
  });
}
