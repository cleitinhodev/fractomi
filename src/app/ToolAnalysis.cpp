#include <QMouseEvent>
#include <cmath>
#include "core/Bool.h"
#include "core/Cleanup.h"
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

// =====================================================================================  VERIFICAR
QString CheckTool::onboarding() const {
  return "Mostra se a peça está <b>fechada (estanque)</b> — necessário para imprimir e para cortes/booleanas.<br>"
         "Bordas abertas aparecem em <span style='color:#ff5d6c'>vermelho</span>, arestas problemáticas em "
         "<span style='color:#ffb04a'>laranja</span>. Faces internas/invertidas ficam avermelhadas na vista.";
}
QList<MouseHint> CheckTool::hints() const { return {{"LMB", "Escolher peça"}}; }

void CheckTool::activate() {
  if (doc()->active() < 0 && doc()->count() > 0) doc()->select(0);
  refreshReport();
}
bool CheckTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  if (ph.ok()) doc()->select(ph.part);
  return true;
}
bool CheckTool::move(QMouseEvent* e) {
  int h = vp()->pickAt(e->position()).part;
  bool ch = h != hover_;
  hover_ = h;
  return ch;
}
void CheckTool::selectionChanged() { refreshReport(); }
void CheckTool::docChanged() {
  invalidateCleanup();
  refreshReport();
}

void CheckTool::invalidateCleanup() {
  int a = doc()->active();
  const Part* p = a >= 0 ? doc()->part(a) : nullptr;
  bool stale = !p || p->id != anaId_ || p->version != anaVer_;
  if (ana_ && stale) {
    ana_.reset();
    anaDirty_ = true;
    if (cleanInfo_) cleanInfo_->setText("Analise para ver o que está sobrando dentro da peça.");
    if (cleanApply_) cleanApply_->setEnabled(false);
  }
  bool istale = !p || p->id != isecId_ || p->version != isecVer_;
  if (istale && isecCount_ != -2) {
    isecSegs_.clear();
    isecCount_ = -2;
    if (isecInfo_) isecInfo_->setText("");
  }
}

void CheckTool::analyzeCleanup() {
  int a = doc()->active();
  if (a < 0) { toast("Selecione uma peça", 2); return; }
  MeshPtr m = doc()->part(a)->mesh;
  int id = doc()->part(a)->id;
  uint64_t ver = doc()->part(a)->version;
  auto o = opt_;
  using Res = std::shared_ptr<cleanup::Analysis>;
  mw_->run<Res>("Analisando o interior", [m, o]() { return std::make_shared<cleanup::Analysis>(cleanup::analyze(*m, o)); },
                [this, id, ver](Res& r, double secs) {
                  int i = doc()->indexOf(id);
                  if (i < 0 || doc()->part(i)->version != ver) return;
                  ana_ = r;
                  anaId_ = id;
                  anaVer_ = ver;
                  anaDirty_ = true;
                  QString s = QString::fromStdString(cleanup::summary(r->st));
                  if (cleanInfo_)
                    cleanInfo_->setText((r->nothing() ? "<span style='color:#3ecf8e;font-weight:600'>✓ Nada sobrando por dentro.</span><br>"
                                                      : "<span style='color:#ff8c97;font-weight:600'>Prévia em vermelho: o que será removido.</span><br>") +
                                        s.toHtmlEscaped().replace("\n", "<br>") + QString(" <span style='color:#9aa3b2'>(%1 s)</span>").arg(secs, 0, 'f', 2));
                  if (cleanApply_) cleanApply_->setEnabled(!r->nothing());
                  refresh();
                });
}

bool CheckTool::applyCleanup() {
  int a = doc()->active();
  if (!ana_ || a < 0 || doc()->part(a)->id != anaId_ || doc()->part(a)->version != anaVer_) {
    toast("Analise a peça antes de limpar", 2);
    return false;
  }
  if (ana_->nothing()) { toast("Nada para limpar", 0); return false; }
  bool wasClosed = doc()->part(a)->report && doc()->part(a)->report->watertight;
  Mesh out = cleanup::apply(*ana_);
  auto st = ana_->st;
  doc()->begin("Limpeza interna");
  doc()->setMesh(a, std::move(out));
  doc()->ensureCaches(a);
  bool closed = doc()->part(a)->report->watertight;
  ana_.reset();
  anaDirty_ = true;
  if (cleanApply_) cleanApply_->setEnabled(false);
  if (cleanInfo_) cleanInfo_->setText(QString("<span style='color:#3ecf8e;font-weight:600'>✓ Limpo:</span> %1 triângulo(s) e %2 vértice(s) solto(s) removidos.")
                                          .arg(st.removedTris).arg(st.looseVerts));
  toast(QString("Limpeza interna: %1 triângulo(s) removido(s)").arg(st.removedTris), 1);
  if (!closed && wasClosed) toast("⚠ A limpeza deixou a malha aberta — use “Fechar malha automaticamente”", 2);
  else if (!closed) toast("A malha ainda tem bordas abertas — use “Reparar automaticamente” para fechar", 2);
  refreshReport();
  return true;
}

void CheckTool::mergeOverlaps() {
  int a = doc()->active();
  if (a < 0) { toast("Selecione uma peça", 2); return; }
  MeshPtr m = doc()->part(a)->mesh;
  int id = doc()->part(a)->id;
  struct Res { bool ok = false; Mesh mesh; std::string err; size_t parts = 0; };
  mw_->run<Res>("Unindo partes sobrepostas", [m]() {
    Res r;
    auto comps = splitComponents(*m);
    r.parts = comps.size();
    if (comps.size() < 2) { r.err = "A peça tem uma só parte: nada para unir"; return r; }
    std::vector<const Mesh*> list;
    for (auto& c : comps) list.push_back(&c);
    auto b = boolean::unionAll(list);
    r.ok = b.ok;
    r.mesh = std::move(b.mesh);
    r.err = b.error;
    return r;
  }, [this, id](Res& r, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0) return;
    if (!r.ok) { toast(r.err.empty() ? "Não foi possível unir (as partes precisam estar fechadas)" : QString::fromStdString(r.err), 2); return; }
    doc()->begin("Unir partes sobrepostas");
    doc()->setMesh(i, std::move(r.mesh));
    toast(QString("%1 partes unidas numa só superfície (%2 s)").arg(r.parts).arg(secs, 0, 'f', 2), 1);
    refreshReport();
  });
}

void CheckTool::findSelfIntersections() {
  int a = doc()->active();
  if (a < 0) { toast("Selecione uma peça", 2); return; }
  MeshPtr m = doc()->part(a)->mesh;
  int id = doc()->part(a)->id;
  uint64_t ver = doc()->part(a)->version;
  using Res = std::pair<long long, std::vector<vec3>>;
  mw_->run<Res>("Procurando autointerseções", [m]() {
    Res r;
    r.first = cleanup::selfIntersections(*m, &r.second);
    return r;
  }, [this, id, ver](Res& r, double secs) {
    int i = doc()->indexOf(id);
    if (i < 0 || doc()->part(i)->version != ver) return;
    isecCount_ = r.first;
    isecSegs_ = std::move(r.second);
    isecId_ = id;
    isecVer_ = ver;
    QString t;
    if (r.first < 0) t = "Peça grande demais para esta verificação.";
    else if (r.first == 0) t = "<span style='color:#3ecf8e;font-weight:600'>✓ Nenhuma autointerseção</span>";
    else t = QString("<span style='color:#ff8c97;font-weight:600'>⚠ %1 par(es) de triângulos se cruzando%2</span> (linhas vermelhas). "
                     "Se forem partes sobrepostas, use “Unir partes sobrepostas”.")
                 .arg(r.first).arg(r.first >= 5000 ? "+" : "");
    if (isecInfo_) isecInfo_->setText(t + QString(" <span style='color:#9aa3b2'>(%1 s)</span>").arg(secs, 0, 'f', 2));
    refresh();
  });
}

void CheckTool::refreshReport() {
  if (!report_) return;
  int a = doc()->active();
  if (a < 0) {
    badge_->setText("");
    report_->setText("Selecione uma peça para verificar.");
    return;
  }
  doc()->ensureCaches(a);
  const Report& r = *doc()->part(a)->report;
  bool good = r.watertight && r.degenerate == 0;
  badge_->setText(good ? "<span style='color:#3ecf8e;font-size:15px;font-weight:600'>✓ Estanque — pronta para imprimir</span>"
                       : "<span style='color:#ff5d6c;font-size:15px;font-weight:600'>⚠ Malha aberta ou com defeitos</span>");
  auto row = [](const QString& k, const QString& v, bool bad = false) {
    return QString("<tr><td style='color:#9aa3b2;padding:2px 14px 2px 0'>%1</td><td style='%3'>%2</td></tr>")
        .arg(k, v, bad ? "color:#ff8c97;font-weight:600" : "");
  };
  QLocale L;
  QString h = "<table>";
  h += row("Triângulos", L.toString(qulonglong(r.tris)));
  h += row("Vértices", L.toString(qulonglong(r.verts)));
  h += row("Bordas abertas", L.toString(qulonglong(r.boundaryEdges)), r.boundaryEdges > 0);
  h += row("Buracos", L.toString(qulonglong(r.holes)), r.holes > 0);
  h += row("Arestas não-manifold", L.toString(qulonglong(r.nonManifoldEdges)), r.nonManifoldEdges > 0);
  h += row("Faces invertidas", L.toString(qulonglong(r.flippedEdges)), r.flippedEdges > 0);
  h += row("Triângulos degenerados", L.toString(qulonglong(r.degenerate)), r.degenerate > 0);
  h += row("Partes soltas", L.toString(qulonglong(r.components)));
  h += row("Volume", L.toString(r.volume / 1000.0, 'f', 2) + " cm³", r.volume <= 0);
  h += row("Área", L.toString(r.area / 100.0, 'f', 2) + " cm²");
  AABB b = doc()->part(a)->mesh->bbox();
  h += row("Tamanho", QString("%1 × %2 × %3 mm").arg(b.size().x, 0, 'f', 1).arg(b.size().y, 0, 'f', 1).arg(b.size().z, 0, 'f', 1));
  h += "</table>";
  report_->setText(h);
  refresh();
}

void CheckTool::drawGL(Renderer& R) {
  int a = doc()->active();
  if (a < 0 || !doc()->part(a)->report) return;
  const Report& r = *doc()->part(a)->report;
  for (size_t i = 0; i + 1 < r.boundarySegs.size(); i += 2) R.line(r.boundarySegs[i], r.boundarySegs[i + 1], QColor("#ff5d6c"), 3);
  for (size_t i = 0; i + 1 < r.badSegs.size(); i += 2) R.line(r.badSegs[i], r.badSegs[i + 1], QColor("#ffb04a"), 3);
  R.flushLines(false, 0.45f, true);
  R.flushLines(true, 1.0f);
  if (anaDirty_) {
    anaDirty_ = false;
    if (ana_ && !ana_->nothing()) {
      Mesh rp = cleanup::removedPart(*ana_);
      if (rp.F.empty()) R.release(anaGpu_);
      else R.upload(anaGpu_, rp);
    } else R.release(anaGpu_);
  }
  if (ana_ && anaGpu_.verts && doc()->part(a)->id == anaId_) {
    R.drawGhost(anaGpu_, QColor("#ff3b4e"), 0.85f, false);
  }
  if (!isecSegs_.empty() && doc()->part(a)->id == isecId_) {
    for (size_t i = 0; i + 1 < isecSegs_.size(); i += 2) R.line(isecSegs_[i], isecSegs_[i + 1], QColor("#ff2d55"), 3);
    R.flushLines(false, 1.0f);
  }
}

QWidget* CheckTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Diagnóstico", "check");
  badge_ = new QLabel;
  badge_->setTextFormat(Qt::RichText);
  badge_->setWordWrap(true);
  report_ = new QLabel;
  report_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(badge_);
  c0->body()->addWidget(report_);
  lay->addWidget(c0);
  auto* c1 = new Card("Reparar", "repair");
  auto act = [this](const QString& label, std::function<Mesh(const Mesh&, std::vector<std::string>&)> fn) {
    int a = doc()->active();
    if (a < 0) { toast("Selecione uma peça", 2); return; }
    MeshPtr m = doc()->part(a)->mesh;
    int id = doc()->part(a)->id;
    using Res = std::pair<Mesh, std::vector<std::string>>;
    mw_->run<Res>(label, [m, fn]() {
      Res r;
      r.first = fn(*m, r.second);
      return r;
    }, [this, id, label](Res& r, double secs) {
      int i = doc()->indexOf(id);
      if (i < 0) return;
      doc()->begin(label);
      doc()->setMesh(i, std::move(r.first));
      doc()->ensureCaches(i);
      QStringList lines;
      for (auto& s : r.second) lines << QString::fromStdString(s);
      bool ok = doc()->part(i)->report->watertight;
      toast((lines.isEmpty() ? label + " concluído" : lines.join(" · ")) + QString(" (%1 s)").arg(secs, 0, 'f', 2), ok ? 1 : 2);
      refreshReport();
    });
  };
  auto* fix = makeButton("Reparar automaticamente", "repair", "primary");
  fix->setToolTip("Solda vértices, separa arestas não-manifold, corrige orientação e fecha buracos");
  connect(fix, &QPushButton::clicked, this, [act] { act("Reparar", [](const Mesh& m, std::vector<std::string>& log) { return repair(m, log); }); });
  auto* holes = makeButton("Só fechar buracos", "ok");
  connect(holes, &QPushButton::clicked, this, [act] {
    act("Fechar buracos", [](const Mesh& m, std::vector<std::string>& log) {
      int n = 0;
      Mesh r = fillHoles(m, &n);
      log.push_back(std::to_string(n) + " buraco(s) fechado(s)");
      return fixOrientation(r);
    });
  });
  auto* orient = makeButton("Só corrigir orientação", "rotate");
  connect(orient, &QPushButton::clicked, this, [act] {
    act("Corrigir orientação", [](const Mesh& m, std::vector<std::string>& log) {
      int n = 0;
      Mesh r = fixOrientation(m, &n);
      log.push_back(std::to_string(n) + " face(s) invertida(s) corrigida(s)");
      return r;
    });
  });
  auto* weldB = makeButton("Soldar vértices próximos", "magnet");
  connect(weldB, &QPushButton::clicked, this, [act] {
    act("Soldar vértices", [](const Mesh& m, std::vector<std::string>& log) {
      Mesh r = weldTol(m, m.bbox().diag() * 1e-5f);
      log.push_back(std::to_string(m.V.size() - r.V.size()) + " vértice(s) soldado(s)");
      return removeDegenerate(r);
    });
  });
  for (auto* b : {fix, holes, orient, weldB}) c1->body()->addWidget(b);
  lay->addWidget(c1);

  auto* c2 = new Card("Limpeza interna", "broom");
  c2->setObjectName("cleanupCard");
  c2->setSubtitle("Remove restos de modelagem escondidos dentro da peça");
  cleanInfo_ = mutedLabel("Analise para ver o que está sobrando dentro da peça.");
  cleanInfo_->setTextFormat(Qt::RichText);
  cleanInfo_->setWordWrap(true);
  auto optT = [this, c2](const QString& t, bool* v, const QString& tip) {
    auto* tg = new Toggle(t, *v);
    tg->setToolTip(tip);
    connect(tg, &Toggle::toggled, this, [this, v](bool on) { *v = on; ana_.reset(); anaDirty_ = true; if (cleanApply_) cleanApply_->setEnabled(false); refresh(); });
    c2->body()->addWidget(tg);
  };
  optT("Partes escondidas dentro", &opt_.innerShells, "Cascas fechadas inteiramente dentro de outra parte");
  optT("Paredes e faces internas", &opt_.internalFaces, "Faces soltas dentro do volume (não fazem parte da casca externa)");
  optT("Faces duplicadas", &opt_.duplicates, "Triângulos repetidos ou parede dupla");
  optT("Triângulos degenerados", &opt_.degenerate, "Triângulos sem área");
  optT("Manter ocos intencionais", &opt_.keepCavities, "Cavidades internas com normais para dentro (peça oca) não são removidas");
  auto* an = makeButton("Analisar interior", "search", "primary");
  an->setObjectName("cleanupAnalyze");
  connect(an, &QPushButton::clicked, this, [this] { analyzeCleanup(); });
  cleanApply_ = makeButton("Limpar o que está em vermelho", "broom");
  cleanApply_->setObjectName("cleanupApply");
  cleanApply_->setEnabled(false);
  connect(cleanApply_, &QPushButton::clicked, this, [this] { applyCleanup(); });
  c2->body()->addWidget(an);
  c2->body()->addWidget(cleanInfo_);
  c2->body()->addWidget(cleanApply_);
  lay->addWidget(c2);

  auto* c3 = new Card("Autointerseções e sobreposições", "warning");
  isecInfo_ = mutedLabel("");
  isecInfo_->setTextFormat(Qt::RichText);
  isecInfo_->setWordWrap(true);
  auto* fi = makeButton("Procurar autointerseções", "search");
  connect(fi, &QPushButton::clicked, this, [this] { findSelfIntersections(); });
  auto* un = makeButton("Unir partes sobrepostas", "boolean");
  un->setToolTip("Junta as partes soltas que se atravessam numa única superfície externa (booleana união). As partes precisam estar fechadas.");
  connect(un, &QPushButton::clicked, this, [this] { mergeOverlaps(); });
  c3->body()->addWidget(fi);
  c3->body()->addWidget(isecInfo_);
  c3->body()->addWidget(un);
  lay->addWidget(c3);
  lay->addStretch();
  refreshReport();
  return root;
}

// =====================================================================================  MEDIR
QList<MouseHint> MeasureTool::hints() const { return {{"LMB", "Marcar ponto (2 pontos = distância)"}, {"RMB", "Limpar (clique)"}}; }

bool MeasureTool::press(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return false;
  PickHit ph = vp()->pickAt(e->position());
  if (!ph.ok()) return false;
  if (pts_.size() >= 2) pts_.clear();
  pts_.push_back(ph.hit.p);
  update();
  return true;
}
bool MeasureTool::move(QMouseEvent* e) {
  PickHit ph = vp()->pickAt(e->position());
  hoverOn_ = ph.ok();
  if (ph.ok()) hoverP_ = ph.hit.p;
  return pts_.size() == 1 || hoverOn_;
}
bool MeasureTool::rightClick(QMouseEvent*) {
  if (pts_.empty()) return false;
  pts_.clear();
  update();
  return true;
}
void MeasureTool::selectionChanged() { update(); }
void MeasureTool::docChanged() { update(); }

void MeasureTool::update() {
  if (!dist_) return;
  if (pts_.size() == 2) {
    vec3 d = pts_[1] - pts_[0];
    dist_->setText(QString("<span style='font-size:20px;font-weight:600'>%1 mm</span><br><span style='color:#9aa3b2'>ΔX %2 · ΔY %3 · ΔZ %4</span>")
                       .arg(glm::length(d), 0, 'f', 2).arg(std::abs(d.x), 0, 'f', 2).arg(std::abs(d.y), 0, 'f', 2).arg(std::abs(d.z), 0, 'f', 2));
  } else dist_->setText(pts_.empty() ? "Clique em dois pontos da peça." : "Clique no segundo ponto…");
  AABB b = doc()->bounds(true);
  if (!b.valid()) b = doc()->bounds(false);
  dims_->setText(b.valid() ? QString("%1 × %2 × %3 mm").arg(b.size().x, 0, 'f', 2).arg(b.size().y, 0, 'f', 2).arg(b.size().z, 0, 'f', 2) : "—");
  refresh();
}

void MeasureTool::drawGL(Renderer& R) {
  if (pts_.empty()) return;
  vec3 b = pts_.size() == 2 ? pts_[1] : (hoverOn_ ? hoverP_ : pts_[0]);
  R.line(pts_[0], b, QColor("#f5d76b"), 2.5f);
  R.flushLines(false, 1.0f);
}

void MeasureTool::paint(QPainter& p) {
  for (auto& w : pts_) {
    QPointF s;
    if (!vp()->project(w, s)) continue;
    p.setPen(QPen(QColor(12, 14, 18), 1.5));
    p.setBrush(QColor("#f5d76b"));
    p.drawEllipse(s, 5, 5);
  }
  if (pts_.empty()) return;
  vec3 b = pts_.size() == 2 ? pts_[1] : (hoverOn_ ? hoverP_ : pts_[0]);
  QPointF s0, s1;
  if (!vp()->project(pts_[0], s0) || !vp()->project(b, s1)) return;
  QString t = QString("%1 mm").arg(glm::distance(pts_[0], b), 0, 'f', 2);
  QPointF m = (s0 + s1) / 2 + QPointF(10, -10);
  QRectF r = p.fontMetrics().boundingRect(t).adjusted(-8, -4, 8, 4);
  r.moveTopLeft(m);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(18, 20, 26, 230));
  p.drawRoundedRect(r, 7, 7);
  p.setPen(QColor("#f5d76b"));
  p.drawText(r, Qt::AlignCenter, t);
}

QWidget* MeasureTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  auto* c0 = new Card("Distância", "measure");
  dist_ = new QLabel;
  dist_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(dist_);
  lay->addWidget(c0);
  auto* c1 = new Card("Dimensões (seleção ou tudo)", "cube");
  dims_ = new QLabel;
  c1->body()->addWidget(dims_);
  lay->addWidget(c1);
  lay->addStretch();
  update();
  return root;
}
