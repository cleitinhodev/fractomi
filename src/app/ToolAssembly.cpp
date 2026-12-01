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
