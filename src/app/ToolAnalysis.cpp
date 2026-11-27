#include <QMouseEvent>
#include <cmath>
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
void CheckTool::docChanged() { refreshReport(); }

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
