// Adicionar forma: primitivas paramétricas como camadas novas + painel "Ajustar última operação" (estilo Blender)
#include <QGridLayout>
#include <QMouseEvent>
#include <QToolButton>
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"

using namespace r3d;
using namespace r3d::shapes;
QWidget* makePanelRoot(QVBoxLayout*& lay);

QString AddTool::onboarding() const {
  return "Clique numa <b>forma</b> para criá-la como <b>camada nova</b> (sólida e fechada, pronta para imprimir ou para "
         "<b>Booleanas</b>).<br>Depois ajuste tamanho, raio, vértices, anéis e tampas em <b>Ajustar última operação</b> — "
         "a forma muda na hora. Atalho: <b>Shift+A</b>.";
}
QList<MouseHint> AddTool::hints() const { return {{"LMB", "Selecionar peça"}, {"Shift+A", "Adicionar forma"}}; }

void AddTool::activate() { syncPanel(); }

bool AddTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  bool add = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
  if (ph.ok()) doc()->select(ph.part, add);
  else if (!add) doc()->clearSelection();
  return true;
}
bool AddTool::move(QMouseEvent* e) {
  int h = vp()->pickAt(e->position()).part;
  bool ch = h != hover_;
  hover_ = h;
  return ch;
}

bool AddTool::canAdjust() const {
  int i = doc()->indexOf(lastId_);
  return i >= 0 && doc()->part(i)->version == lastVer_;
}

void AddTool::docChanged() { syncPanel(); }

int AddTool::addShape(Kind k) {
  if (mw_->busy()) { toast("Aguarde o processamento atual", 2); return -1; }
  params_ = defaults(k);
  // ao lado do que já existe (ou na origem), apoiada na mesa
  AABB b = doc()->bounds();
  std::string warn;
  Mesh m = make(params_, &warn);
  AABB mb = m.bbox();
  loc_ = vec3(0);
  if (b.valid()) loc_ = vec3(b.hi.x + 10 + mb.size().x * 0.5f, b.center().y, 0);
  m = m.transformed(glm::translate(mat4(1), loc_));
  QString base = kindName(k);
  int n = 1;
  for (auto& p : doc()->parts())
    if (p.name == base || p.name.startsWith(base + " ")) ++n;
  QString name = n == 1 ? base : QString("%1 %2").arg(base).arg(n);
  doc()->begin("Adicionar " + base);
  int i = doc()->addPart(std::move(m), name);
  doc()->select(i);
  lastId_ = doc()->part(i)->id;
  lastVer_ = doc()->part(i)->version;
  syncPanel();
  if (!warn.empty()) toast(QString::fromStdString(warn), 2);
  else toast(QString("%1 adicionado — ajuste os parâmetros no painel").arg(base), 1);
  return i;
}

void AddTool::adjust(const Params& p) {
  params_ = p;
  regenerate();
  syncPanel();
}

void AddTool::regenerate() {
  int i = doc()->indexOf(lastId_);
  if (i < 0 || !canAdjust()) return;
  std::string warn;
  Mesh m = make(params_, &warn);
  m = m.transformed(glm::translate(mat4(1), loc_));
  doc()->beginMerge(QString("Ajustar ") + kindName(params_.kind), 1 << 30);
  doc()->setMesh(i, std::move(m));
  lastVer_ = doc()->part(i)->version;
  if (adjWarn_) {
    adjWarn_->setText(warn.empty() ? QString() : "⚠ " + QString::fromStdString(warn));
    adjWarn_->setVisible(!warn.empty());
  }
}

// ---------------------------------------------------------------- painel
namespace {
struct FieldSpec { const char* key; const char* label; double min, max; int dec; const char* unit; double step; };
const FieldSpec kSpecs[] = {
    {"sizeX", "Tamanho X", 0.01, 5000, 2, "mm", 1}, {"sizeY", "Tamanho Y", 0.01, 5000, 2, "mm", 1}, {"sizeZ", "Tamanho Z (altura)", 0.01, 5000, 2, "mm", 1},
    {"radius", "Raio", 0.01, 5000, 2, "mm", 0.5}, {"radius2", "Raio do topo", 0, 5000, 2, "mm", 0.5}, {"inner", "Raio interno", 0.01, 5000, 2, "mm", 0.5},
    {"depth", "Altura / comprimento", 0.01, 5000, 2, "mm", 1}, {"major", "Raio maior", 0.01, 5000, 2, "mm", 0.5}, {"minor", "Raio menor", 0.01, 5000, 2, "mm", 0.5},
    {"vertices", "Vértices (em volta)", 3, 512, 0, "", 1}, {"rings", "Anéis", 2, 256, 0, "", 1}, {"subdiv", "Subdivisões", 0, 6, 0, "", 1},
    {"segX", "Divisões X", 1, 64, 0, "", 1}, {"segY", "Divisões Y", 1, 64, 0, "", 1}, {"segZ", "Divisões Z", 1, 64, 0, "", 1},
    {"thickness", "Espessura (0 = superfície)", 0, 1000, 2, "mm", 0.5},
    {"locX", "Posição X", -100000, 100000, 2, "mm", 1}, {"locY", "Posição Y", -100000, 100000, 2, "mm", 1}, {"locZ", "Posição Z (base)", -100000, 100000, 2, "mm", 1},
};
/// campos usados por cada forma
QStringList fieldsFor(Kind k) {
  QStringList loc = {"locX", "locY", "locZ"};
  switch (k) {
    case Kind::Cube: return QStringList{"sizeX", "sizeY", "sizeZ", "segX", "segY", "segZ"} + loc;
    case Kind::Cylinder: return QStringList{"radius", "depth", "vertices", "cap"} + loc;
    case Kind::Cone: return QStringList{"radius", "radius2", "depth", "vertices", "cap"} + loc;
    case Kind::UVSphere: return QStringList{"radius", "vertices", "rings"} + loc;
    case Kind::IcoSphere: return QStringList{"radius", "subdiv"} + loc;
    case Kind::Torus: return QStringList{"major", "minor", "vertices", "rings"} + loc;
    case Kind::Plane: return QStringList{"sizeX", "sizeY", "segX", "segY", "thickness"} + loc;
    case Kind::Circle: return QStringList{"radius", "vertices", "thickness", "ring", "inner", "cap"} + loc;
    case Kind::Tube: return QStringList{"radius", "inner", "depth", "vertices"} + loc;
    case Kind::Capsule: return QStringList{"radius", "depth", "vertices", "rings"} + loc;
    case Kind::Wedge: return QStringList{"sizeX", "sizeY", "sizeZ"} + loc;
    case Kind::Pyramid: return QStringList{"sizeX", "sizeY", "sizeZ", "vertices"} + loc;
    default: return loc;
  }
}
}  // namespace

void AddTool::syncPanel() {
  if (!adjCard_) return;
  syncing_ = true;
  bool ok = canAdjust();
  adjCard_->setEnabled(ok);
  QStringList use = fieldsFor(params_.kind);
  for (auto& [k, w] : fields_) w->setVisible(use.contains(k));
  auto setNum = [&](const char* k, double v) { if (auto* f = qobject_cast<NumField*>(fields_[k])) f->setValue(v); };
  setNum("sizeX", params_.size.x); setNum("sizeY", params_.size.y); setNum("sizeZ", params_.size.z);
  setNum("radius", params_.radius); setNum("radius2", params_.radius2); setNum("inner", params_.inner);
  setNum("depth", params_.depth); setNum("major", params_.major); setNum("minor", params_.minor);
  setNum("vertices", params_.vertices); setNum("rings", params_.rings); setNum("subdiv", params_.subdiv);
  setNum("segX", params_.segX); setNum("segY", params_.segY); setNum("segZ", params_.segZ);
  setNum("thickness", params_.thickness);
  setNum("locX", loc_.x); setNum("locY", loc_.y); setNum("locZ", loc_.z);
  if (auto* seg = qobject_cast<Segmented*>(fields_["cap"])) seg->setIndex(int(params_.cap));
  if (auto* t = qobject_cast<Toggle*>(fields_["ring"])) t->setChecked(params_.ring);
  if (fields_.count("inner")) fields_["inner"]->setVisible(use.contains("inner") && (params_.kind != Kind::Circle || params_.ring));
  // rótulos que mudam com a forma
  if (auto* nf = qobject_cast<NumField*>(fields_["vertices"])) {
    auto* lbl = nf->findChild<QLabel*>();
    if (lbl) lbl->setText(params_.kind == Kind::Pyramid ? "Lados da base" : params_.kind == Kind::UVSphere ? "Segmentos" : "Vértices (em volta)");
  }
  if (auto* nf = qobject_cast<NumField*>(fields_["rings"])) {
    auto* lbl = nf->findChild<QLabel*>();
    if (lbl) lbl->setText(params_.kind == Kind::Torus ? "Segmentos da seção" : params_.kind == Kind::Capsule ? "Anéis por ponta" : "Anéis");
  }
  if (auto* nf = qobject_cast<NumField*>(fields_["radius"])) {
    auto* lbl = nf->findChild<QLabel*>();
    if (lbl) lbl->setText(params_.kind == Kind::Cone ? "Raio da base" : params_.kind == Kind::Tube || (params_.kind == Kind::Circle && params_.ring) ? "Raio externo" : "Raio");
  }
  adjCard_->setSubtitle(ok ? QString(kindName(params_.kind)) : "adicione uma forma");
  if (ok) {
    const Part* p = doc()->part(doc()->indexOf(lastId_));
    bool solidShape = producesSolid(params_);
    adjInfo_->setText(QString("%1 · %2 triângulos · %3")
                          .arg(p->name)
                          .arg(QLocale().toString(qulonglong(p->mesh->triCount())))
                          .arg(solidShape ? "<span style='color:#3ecf8e'>✓ sólido fechado</span>"
                                          : "<span style='color:#ff5d6c'>⚠ superfície aberta (não imprimível)</span>"));
  } else {
    adjInfo_->setText(lastId_ >= 0 ? "A última forma já foi editada por outra ferramenta — os parâmetros ficaram fixos."
                                   : "Escolha uma forma acima.");
    adjWarn_->setVisible(false);
  }
  syncing_ = false;
}

void AddTool::readPanel() {
  if (syncing_ || !canAdjust()) return;
  auto num = [&](const char* k) { auto* f = qobject_cast<NumField*>(fields_[k]); return f ? f->value() : 0.0; };
  Params p = params_;
  p.size = vec3(float(num("sizeX")), float(num("sizeY")), float(num("sizeZ")));
  p.radius = float(num("radius"));
  p.radius2 = float(num("radius2"));
  p.inner = float(num("inner"));
  p.depth = float(num("depth"));
  p.major = float(num("major"));
  p.minor = float(num("minor"));
  p.vertices = int(num("vertices"));
  p.rings = int(num("rings"));
  p.subdiv = int(num("subdiv"));
  p.segX = int(num("segX"));
  p.segY = int(num("segY"));
  p.segZ = int(num("segZ"));
  p.thickness = float(num("thickness"));
  if (auto* seg = qobject_cast<Segmented*>(fields_["cap"])) p.cap = Cap(seg->index());
  if (auto* t = qobject_cast<Toggle*>(fields_["ring"])) p.ring = t->isChecked();
  loc_ = vec3(float(num("locX")), float(num("locY")), float(num("locZ")));
  params_ = p;
  regenerate();
  syncPanel();
}

QWidget* AddTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Formas", "addshape");
  c0->setSubtitle("cada clique cria uma camada nova");
  auto* g = new QGridLayout;
  g->setSpacing(6);
  for (int k = 0; k < int(Kind::Count); ++k) {
    auto* b = makeButton(kindName(Kind(k)), kindIcon(Kind(k)), "chip");
    b->setProperty("shapeKind", k);
    b->setProperty("class", "chip");
    b->setStyleSheet("text-align:left;padding-left:8px;");
    b->setToolTip(QString("Adicionar %1 como camada nova").arg(kindName(Kind(k))));
    connect(b, &QPushButton::clicked, this, [this, k] { addShape(Kind(k)); });
    g->addWidget(b, k / 2, k % 2);
  }
  c0->body()->addLayout(g);
  lay->addWidget(c0);

  adjCard_ = new Card("Ajustar última operação", "settings");
  adjCard_->setObjectName("adjustLast");
  adjInfo_ = mutedLabel("");
  adjInfo_->setTextFormat(Qt::RichText);
  adjInfo_->setWordWrap(true);
  adjCard_->body()->addWidget(adjInfo_);
  for (auto& s : kSpecs) {
    auto* f = new NumField(s.label, s.min, s.max, 0, s.dec, s.unit, s.step);
    f->setObjectName(QString("adj_") + s.key);
    connect(f, &NumField::changed, this, [this] { readPanel(); });
    fields_[s.key] = f;
  }
  auto* cap = new Segmented({"N-ágono", "Leque", "Nenhuma"});
  cap->setObjectName("adj_cap");
  cap->setToolTip("Tampas: N-ágono (face única), Leque (triângulos a partir do centro) ou Nenhuma (fica aberta)");
  connect(cap, &Segmented::changed, this, [this] { readPanel(); });
  fields_["cap"] = cap;
  auto* ring = new Toggle("Anel (arruela, com furo)", false);
  ring->setObjectName("adj_ring");
  connect(ring, &Toggle::toggled, this, [this] { readPanel(); });
  fields_["ring"] = ring;
  // ordem de exibição
  for (const char* k : {"sizeX", "sizeY", "sizeZ", "radius", "radius2", "major", "minor", "depth", "ring", "inner", "thickness", "vertices", "rings",
                        "subdiv", "segX", "segY", "segZ", "cap", "locX", "locY", "locZ"})
    adjCard_->body()->addWidget(fields_[k]);
  adjWarn_ = new QLabel;
  adjWarn_->setWordWrap(true);
  adjWarn_->setStyleSheet("color:#ffb04a;font-size:12px;");
  adjWarn_->setVisible(false);
  adjCard_->body()->addWidget(adjWarn_);
  lay->addWidget(adjCard_);

  auto* c2 = new Card("Dicas", "sparkles");
  c2->body()->addWidget(mutedLabel("Use as formas como base (Esculpir, Editar malha) ou para mesclar: Booleanas > Unir/Subtrair "
                                   "(ex.: um cilindro subtraído vira furo). Plano e círculo sem espessura são só superfície — dê uma "
                                   "espessura para virarem sólidos imprimíveis. Um cilindro com 3 a 8 vértices vira prisma."));
  lay->addWidget(c2);
  lay->addStretch();
  syncPanel();
  return root;
}
