// Saúde da malha: acompanha se cada peça continua fechada (estanque), avisa quando uma edição abre a malha
// e oferece "Fechar malha automaticamente" (na faixa de aviso da vista e na exportação).
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/MeshOps.h"

using namespace r3d;

std::vector<int> MainWindow::partsInScope(Scope s) const {
  std::vector<int> out;
  for (int i = 0; i < doc_->count(); ++i) {
    if (s == Scope::Visible && !doc_->part(i)->visible) continue;
    if (s == Scope::Selected && !doc_->isSelected(i)) continue;
    out.push_back(i);
  }
  return out;
}

std::vector<int> MainWindow::openParts(const std::vector<int>& indices) {
  std::vector<int> out;
  for (int i : indices) {
    if (!doc_->part(i)) continue;
    doc_->ensureCaches(i);
    if (!doc_->part(i)->report->watertight) out.push_back(i);
  }
  return out;
}

int MainWindow::autoCloseParts(const std::vector<int>& indices) {
  std::vector<int> open = openParts(indices);
  if (open.empty()) return 0;
  doc_->begin("Fechar malha automaticamente");
  int still = 0, holes = 0;
  for (int i : open) {
    const Part* p = doc_->part(i);
    int n = 0;
    Mesh m = fixOrientation(fillHoles(*p->mesh, &n));
    if (!check(m).watertight) {  // borda não-manifold, partes coladas… → reparo completo
      std::vector<std::string> log;
      m = repair(*p->mesh, log);
    }
    holes += n;
    doc_->setMesh(i, std::move(m));
    doc_->ensureCaches(i);
    if (!doc_->part(i)->report->watertight) still++;
  }
  if (still == 0) toast(QString("Malha fechada ✓ %1 peça(s), %2 buraco(s) preenchido(s)").arg(open.size()).arg(holes), 1);
  else toast(QString("%1 peça(s) ainda aberta(s) — veja “Verificar e reparar” (Q)").arg(still), 2);
  updateHealth();
  return still;
}

void MainWindow::buildHealthBanner() {
  healthBanner_ = new QFrame(vp_);
  healthBanner_->setObjectName("healthBanner");
  healthBanner_->setStyleSheet("#healthBanner{background:rgba(40,16,22,240);border:1px solid #7a2a36;border-left:3px solid #ff5d6c;border-radius:10px;}"
                               "#healthBanner QLabel{color:#f3d3d7;font-size:13px;}");
  auto* col = new QVBoxLayout(healthBanner_);
  col->setContentsMargins(12, 8, 8, 8);
  col->setSpacing(6);
  auto* h = new QHBoxLayout;
  h->setSpacing(8);
  auto* ic = new QLabel;
  ic->setPixmap(theme::pixmap("warning", QColor("#ff5d6c"), 18));
  h->addWidget(ic, 0, Qt::AlignTop);
  healthText_ = new QLabel;
  healthText_->setTextFormat(Qt::RichText);
  healthText_->setWordWrap(true);
  healthText_->setMinimumWidth(260);
  h->addWidget(healthText_, 1);
  auto* fix = makeButton("Fechar malha automaticamente", "repair", "primary");
  fix->setObjectName("healthAutoClose");
  connect(fix, &QPushButton::clicked, this, [this] {
    std::vector<int> idx;
    for (int id : openWarn_) if (doc_->indexOf(id) >= 0) idx.push_back(doc_->indexOf(id));
    autoCloseParts(idx);
  });
  auto* det = makeButton("Detalhes", "check");
  connect(det, &QPushButton::clicked, this, [this] {
    if (openWarn_.empty()) return;
    int i = doc_->indexOf(*openWarn_.begin());
    if (i >= 0) doc_->select(i);
    setTool("check");
  });
  auto* x = new QPushButton;
  x->setIcon(theme::icon("x", theme::text, 14));
  x->setFlat(true);
  x->setToolTip("Dispensar este aviso");
  x->setFixedSize(26, 26);
  connect(x, &QPushButton::clicked, this, [this] {
    for (int id : openWarn_) {
      int i = doc_->indexOf(id);
      if (i >= 0) healthDismissed_.insert({id, doc_->part(i)->version});
    }
    updateHealth();
  });
  h->addWidget(x, 0, Qt::AlignTop);
  col->addLayout(h);
  auto* row = new QHBoxLayout;
  row->setSpacing(8);
  row->addStretch();
  for (auto* bt : {fix, det}) bt->setMinimumWidth(bt->sizeHint().width());
  row->addWidget(fix);
  row->addWidget(det);
  col->addLayout(row);
  healthBanner_->hide();
  vp_->setTopBanner(healthBanner_);
}

bool MainWindow::healthBannerVisible() const { return healthBanner_ && healthBanner_->isVisible(); }

void MainWindow::updateHealth() {
  if (!healthBanner_) buildHealthBanner();
  std::set<int> alive;
  for (const Part& p : doc_->parts()) {
    alive.insert(p.id);
    auto hv = healthVer_.find(p.id);
    if (hv != healthVer_.end() && hv->second == p.version) continue;  // já visto nesta versão
    bool w;
    if (p.report) w = p.report->watertight;
    else if (p.mesh->triCount() <= 300000) w = check(*p.mesh).watertight;  // rápido: não espera o cálculo em segundo plano
    else continue;  // malha grande: espera o relatório
    healthVer_[p.id] = p.version;
    auto it = healthState_.find(p.id);
    if (it != healthState_.end() && it->second && !w) openWarn_.insert(p.id);  // estava fechada e abriu
    if (w) openWarn_.erase(p.id);
    healthState_[p.id] = w;
  }
  for (auto it = healthState_.begin(); it != healthState_.end();) it = alive.count(it->first) ? std::next(it) : healthState_.erase(it);
  for (auto it = healthVer_.begin(); it != healthVer_.end();) it = alive.count(it->first) ? std::next(it) : healthVer_.erase(it);
  for (auto it = openWarn_.begin(); it != openWarn_.end();) it = alive.count(*it) ? std::next(it) : openWarn_.erase(it);
  QStringList names;
  size_t edges = 0;
  for (int id : openWarn_) {
    int i = doc_->indexOf(id);
    const Part* p = doc_->part(i);
    if (!p || healthDismissed_.count({id, p->version})) continue;
    names << "“" + p->name.toHtmlEscaped() + "”";
    if (p->report) edges += p->report->boundaryEdges + p->report->nonManifoldEdges;
  }
  if (names.isEmpty()) { healthBanner_->hide(); return; }
  healthText_->setText(QString("<b>%1 ficou aberta</b> (%2 aresta(s) com problema) — assim não exporta bem para STL/3MF nem serve para cortes.")
                           .arg(names.size() > 2 ? QString("%1 peças").arg(names.size()) : names.join(" e "))
                           .arg(edges));
  healthBanner_->show();
  vp_->layoutOverlaysPublic();
}
