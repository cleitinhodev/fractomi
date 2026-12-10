// Fatiamento de objeto (2.1.0): fenda fina ao longo de um laço, na mesma peça e na mesma camada.
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QProgressBar>
#include <QTimer>
#include <QtConcurrent>
#include <cmath>
#include "MainWindow.h"
#include "Renderer.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/MeshOps.h"

using namespace r3d;
QWidget* makePanelRoot(QVBoxLayout*& lay);

static QString mm(double v, int dec = 2) { return QLocale().toString(v, 'f', dec); }

QString SliceTool::onboarding() const {
  return "Desenhe um <b>laço</b> em volta da parte que vai fatiar (ex.: a seção de uma argola) — "
         "<b>pontos</b> ou <b>laço livre</b>, igual ao Contorno. Feche no <b>primeiro ponto</b> (ou Enter).<br>"
         "Ajuste a <b>abertura</b> no painel e clique em <b>Fatiar</b> (Enter): a peça continua "
         "<b>um único objeto</b>, com os dois lados da fenda fechados.";
}

QList<MouseHint> SliceTool::hints() const {
  if (running_) return {{"Esc", "Cancelar o fatiamento"}};
  if (closed_) return {{"LMB", "Arrastar ponto / inserir no traço"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fatiar"}, {"Esc", "Limpar"}};
  if (lasso_) return {{"LMB", "Desenhar laço (segure)"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fechar"}, {"Esc", "Limpar"}};
  return {{"LMB", "Adicionar / arrastar ponto"}, {"RMB", "Apagar ponto (clique)"}, {"Enter", "Fechar laço"}, {"Backspace", "Desfazer ponto"}};
}

// a ferramenta só guarda o laço enquanto está aberta (ao sair, começa do zero)
void SliceTool::activate() {
  clear();
  updateUi();
}
void SliceTool::deactivate() {
  if (running_) cancelJob();
  clear();
}

void SliceTool::clear() {
  ContourTool::clear();
  outline_ = {};
  if (outlineLbl_) outlineLbl_->setText({});
}

slice::Params SliceTool::params() const {
  slice::Params p;
  p.gap = gap_;
  p.through = through_;
  p.depth = depth_;
  p.side = side_;
  p.chamfer = chamferOn_ ? chamfer_ : 0.0f;
  return p;
}

std::vector<vec3> SliceTool::loopPoints() const {
  std::vector<vec3> L;
  for (const auto& s : segs_)
    for (const vec3& q : s)
      if (L.empty() || glm::distance(L.back(), q) > 1e-6f) L.push_back(q);
  if (L.size() > 1 && glm::distance(L.front(), L.back()) < 1e-6f) L.pop_back();
  if (L.size() < 3) { L.clear(); for (auto& p : pts_) L.push_back(p.p); }
  return L;
}

void SliceTool::retrace() {
  ContourTool::retrace();
  updateOutline();
}

// só geometria leve (sem booleana): bordas da faixa que será aberta
void SliceTool::updateOutline() {
  outline_ = {};
  if (closed_ && pts_.size() >= 3) outline_ = slice::outline(loopPoints(), params());
  if (outlineLbl_) {
    if (!closed_) outlineLbl_->setText({});
    else if (!outline_.ok) outlineLbl_->setText("<span style='color:#ff8a95'>⚠ " + QString::fromStdString(outline_.error).toHtmlEscaped() + "</span>");
    else {
      QString t = QString("Faixa de <b>%1 mm</b>").arg(mm(gap_));
      if (!through_) t += outline_.depthReachesCenter ? " · <span style='color:#ffb04a'>a profundidade passa do centro: atravessa</span>"
                                                       : QString(" · fenda de <b>%1 mm</b>").arg(mm(depth_, 1));
      outlineLbl_->setText(t);
    }
  }
  refresh();
}

void SliceTool::paramsChanged() {
  updateOutline();
  updateUi();
}

bool SliceTool::key(QKeyEvent* e) {
  if (running_) {
    if (e->key() == Qt::Key_Escape) { cancelJob(); return true; }
    return true;  // nada muda o laço enquanto calcula
  }
  return ContourTool::key(e);
}

void SliceTool::drawGL(Renderer& R) {
  ContourTool::drawGL(R);
  if (!outline_.ok || !closed_) return;
  // bordas da abertura (azul = lado A, violeta = lado B) e o fundo da fenda (laranja)
  R.polyline(outline_.sideA, QColor("#5bd1ff"), 2.0f, true);
  R.polyline(outline_.sideB, QColor("#c77dff"), 2.0f, true);
  if (!outline_.inner.empty()) R.polyline(outline_.inner, QColor("#ffb04a"), 2.0f, true);
  R.flushLines(false, 0.35f, true);
  R.flushLines(true, 1.0f);
}

void SliceTool::paint(QPainter& p) {
  ContourTool::paint(p);
  if (!outline_.ok || !closed_ || outline_.loop.empty()) return;
  QPointF s;
  if (!vp()->project(outline_.loop[outline_.loop.size() / 4], s)) return;
  QString t = QString("abertura %1 mm").arg(mm(gap_));
  if (!through_ && !outline_.depthReachesCenter) t += QString(" · fenda %1 mm").arg(mm(depth_, 1));
  QFont f = p.font();
  f.setPointSizeF(9);
  p.setFont(f);
  QRectF r = QFontMetricsF(f).boundingRect(t).adjusted(-6, -3, 6, 3);
  r.moveTopLeft(s + QPointF(14, 8));
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(12, 14, 20, 210));
  p.drawRoundedRect(r, 5, 5);
  p.setPen(QColor("#dfe8ff"));
  p.drawText(r, Qt::AlignCenter, t);
}

void SliceTool::updateUi() {
  ContourTool::updateUi();
  bool can = closed_ && !running_ && outline_.ok;
  for (QPushButton* b : {sliceBtn_, barSlice_}) if (b) b->setEnabled(can);
  for (QPushButton* b : {cancelBtn_, barCancel_}) if (b) b->setVisible(running_);
  if (barClose_) barClose_->setEnabled(!closed_ && pts_.size() >= 3 && !running_);
  if (progBox_) progBox_->setVisible(running_);
  if (depthF_) depthF_->setEnabled(!through_);
  if (chamferF_) chamferF_->setEnabled(chamferOn_);
}

QWidget* SliceTool::bottomBar() {
  if (sbar_) return sbar_;
  sbar_ = new QFrame;
  sbar_->setObjectName("hintCard");
  auto* h = new QHBoxLayout(sbar_);
  h->setContentsMargins(10, 8, 10, 8);
  h->setSpacing(8);
  sModeSeg_ = new Segmented({"Pontos", "Laço livre"}, {"point", "lasso"});
  sModeSeg_->setIndex(lasso_ ? 1 : 0);
  connect(sModeSeg_, &Segmented::changed, this, [this](int i) {
    lasso_ = i == 1;
    if (modeSeg_) modeSeg_->setIndex(i);
    emit hintsChanged();
  });
  h->addWidget(sModeSeg_);
  barClose_ = makeButton("Fechar", "ok");
  connect(barClose_, &QPushButton::clicked, this, &ContourTool::closeLoop);
  auto* u = makeButton("Desfazer ponto", "undo");
  connect(u, &QPushButton::clicked, this, [this] { QKeyEvent ev(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier); key(&ev); refresh(); });
  auto* l = makeButton("Limpar", "trash");
  connect(l, &QPushButton::clicked, this, [this] { if (!running_) clear(); });
  barSlice_ = makeButton("Fatiar", "slice", "primary");
  barSlice_->setProperty("keepText", true);
  connect(barSlice_, &QPushButton::clicked, this, &SliceTool::apply);
  barCancel_ = makeButton("Cancelar", "x");
  connect(barCancel_, &QPushButton::clicked, this, &SliceTool::cancelJob);
  for (auto* b : {barClose_, u, l, barSlice_, barCancel_}) h->addWidget(b);
  connect(this, &ContourTool::hintsChanged, sModeSeg_, [this] { sModeSeg_->setIndex(lasso_ ? 1 : 0); });
  updateUi();
  return sbar_;
}

QWidget* SliceTool::createPanel() {
  QVBoxLayout* lay;
  QWidget* root = makePanelRoot(lay);
  // 1) laço
  auto* c0 = new Card("Laço do fatiamento", "slice");
  modeSeg_ = new Segmented({"Pontos", "Laço livre"}, {"point", "lasso"});
  connect(modeSeg_, &Segmented::changed, this, [this](int i) { lasso_ = i == 1; emit hintsChanged(); });
  c0->body()->addWidget(modeSeg_);
  info_ = mutedLabel("");
  info_->setTextFormat(Qt::RichText);
  c0->body()->addWidget(info_);
  c0->body()->addWidget(mutedLabel("Dê a volta completa na parte que vai fatiar (ex.: a seção de uma argola). "
                                   "A peça continua na mesma camada; os dois lados da abertura saem fechados."));
  lay->addWidget(c0);

  // 2) abertura
  auto* c1 = new Card("Abertura", "measure");
  gapF_ = new NumField("Abertura", 0.05, 5.0, gap_, 2, "mm", 0.05);
  gapF_->setObjectName("sliceGap");
  gapF_->setToolTip("Largura da fenda que fica entre os dois lados (0,05 a 5 mm)");
  connect(gapF_, &NumField::changed, this, [this](double v) { gap_ = float(v); paramsChanged(); });
  c1->body()->addWidget(gapF_);
  auto* pre = new QHBoxLayout;
  pre->setSpacing(4);
  pre->addWidget(mutedLabel("Rápido:"));
  for (double d : {0.1, 0.2, 0.3, 0.5}) {
    auto* b = makeButton(mm(d, 1), {}, "chip");
    b->setObjectName("slicePreset");
    b->setToolTip(QString("Abertura de %1 mm").arg(mm(d, 1)));
    connect(b, &QPushButton::clicked, this, [this, d] { gap_ = float(d); gapF_->setValue(d); paramsChanged(); });
    pre->addWidget(b);
  }
  pre->addWidget(mutedLabel("mm"));
  pre->addStretch();
  c1->body()->addLayout(pre);
  c1->body()->addWidget(mutedLabel("Posição da abertura em relação ao laço:"));
  sideSeg_ = new Segmented({"No centro", "Lado A", "Lado B"});
  sideSeg_->setToolTip("Lado A = borda azul na vista · Lado B = borda violeta");
  connect(sideSeg_, &Segmented::changed, this, [this](int i) { side_ = slice::Side(i); paramsChanged(); });
  c1->body()->addWidget(sideSeg_);
  chamferT_ = new Toggle("Chanfro nas bordas da abertura", chamferOn_);
  connect(chamferT_, &Toggle::toggled, this, [this](bool v) { chamferOn_ = v; paramsChanged(); });
  c1->body()->addWidget(chamferT_);
  chamferF_ = new NumField("Chanfro", 0.05, 3.0, chamfer_, 2, "mm", 0.05);
  connect(chamferF_, &NumField::changed, this, [this](double v) { chamfer_ = float(v); paramsChanged(); });
  c1->body()->addWidget(chamferF_);
  lay->addWidget(c1);

  // 3) profundidade
  auto* c2 = new Card("Profundidade", "layers");
  depthSeg_ = new Segmented({"Atravessar tudo", "Limitada"});
  connect(depthSeg_, &Segmented::changed, this, [this](int i) { through_ = i == 0; paramsChanged(); });
  c2->body()->addWidget(depthSeg_);
  depthF_ = new NumField("Profundidade", 0.1, 500, depth_, 1, "mm", 0.5);
  depthF_->setToolTip("Quanto a fenda entra na peça, medido a partir do laço (superfície) para dentro");
  connect(depthF_, &NumField::changed, this, [this](double v) { depth_ = float(v); paramsChanged(); });
  c2->body()->addWidget(depthF_);
  c2->body()->addWidget(mutedLabel("Limitada: a fenda entra só essa medida a partir da superfície e a peça continua inteira por dentro."));
  lay->addWidget(c2);

  // 4) aplicar
  auto* c3 = new Card("Fatiar", "scissors");
  keepT_ = new Toggle("Manter como um único objeto", keepSingle_);
  keepT_->setToolTip("Ligado: o resultado fica na mesma camada (nome, cor, pasta e bloqueio), mesmo que vire mais de uma parte.\n"
                     "Desligado: partes soltas viram camadas separadas.");
  connect(keepT_, &Toggle::toggled, this, [this](bool v) { keepSingle_ = v; });
  c3->body()->addWidget(keepT_);
  outlineLbl_ = mutedLabel("");
  outlineLbl_->setTextFormat(Qt::RichText);
  c3->body()->addWidget(outlineLbl_);
  sliceBtn_ = makeButton("Fatiar  (Enter)", "slice", "primary");
  connect(sliceBtn_, &QPushButton::clicked, this, &SliceTool::apply);
  c3->body()->addWidget(sliceBtn_);
  progBox_ = new QWidget;
  auto* pv = new QVBoxLayout(progBox_);
  pv->setContentsMargins(0, 0, 0, 0);
  progLbl_ = mutedLabel("");
  progBar_ = new QProgressBar;
  progBar_->setRange(0, 4);
  progBar_->setTextVisible(false);
  progBar_->setFixedHeight(6);
  cancelBtn_ = makeButton("Cancelar  (Esc)", "x");
  connect(cancelBtn_, &QPushButton::clicked, this, &SliceTool::cancelJob);
  pv->addWidget(progLbl_);
  pv->addWidget(progBar_);
  pv->addWidget(cancelBtn_);
  c3->body()->addWidget(progBox_);
  auto* l = makeButton("Limpar laço  (Esc)", "trash");
  connect(l, &QPushButton::clicked, this, [this] { if (!running_) clear(); });
  c3->body()->addWidget(l);
  resultLbl_ = mutedLabel("");
  resultLbl_->setTextFormat(Qt::RichText);
  resultLbl_->setObjectName("sliceResult");
  c3->body()->addWidget(resultLbl_);
  c3->body()->addWidget(mutedLabel("Sem prévia automática: nada é calculado enquanto você edita. "
                                   "O cálculo roda só ao clicar em Fatiar, em segundo plano."));
  lay->addWidget(c3);
  lay->addStretch();
  updateUi();
  return root;
}

void SliceTool::setRunning(bool on) {
  running_ = on;
  mw_->setBusyState(on, "Fatiamento de objeto");
  if (on) {
    if (!progTimer_) {
      progTimer_ = new QTimer(this);
      progTimer_->setInterval(100);
      connect(progTimer_, &QTimer::timeout, this, [this] {
        if (!prog_ || !progBar_) return;
        static const char* names[] = {"preparando", "preparando o laço", "montando a lâmina", "abrindo a fenda (booleana)", "conferindo o resultado"};
        int s = std::clamp(prog_->stage.load(), 0, 4);
        progBar_->setValue(s);
        progLbl_->setText(QString("Fatiando… etapa %1 de 4: %2 (%3 s)").arg(std::max(s, 1)).arg(names[s]).arg(clock_ ? clock_->elapsed() / 1000.0 : 0, 0, 'f', 1));
      });
    }
    if (!clock_) clock_ = new QElapsedTimer;
    clock_->start();
    if (progBar_) progBar_->setValue(0);
    if (progLbl_) progLbl_->setText("Fatiando…");
    progTimer_->start();
  } else if (progTimer_) progTimer_->stop();
  updateUi();
  emit hintsChanged();
}

void SliceTool::apply() {
  if (running_) { toast("Já está fatiando — aguarde ou cancele", 2); return; }
  if (!closed_) { toast("Feche o laço antes de fatiar (clique no primeiro ponto ou Enter)", 2); return; }
  if (mw_->busy()) { toast("Aguarde o processamento atual", 2); return; }
  int i = doc()->indexOf(partId_);
  if (i < 0) return;
  if (doc()->part(i)->locked) { toast("A camada está bloqueada — desbloqueie para fatiar", 2); return; }
  updateOutline();
  if (!outline_.ok) { toast("Não foi possível fatiar: " + QString::fromStdString(outline_.error), 3); return; }
  bool straight = std::find(segOk_.begin(), segOk_.end(), false) != segOk_.end();
  std::vector<vec3> L = loopPoints();
  slice::Params p = params();
  MeshPtr m = mesh_;
  int id = partId_, gen = ++gen_;
  auto prog = std::make_shared<slice::Progress>();
  prog_ = prog;
  setRunning(true);
  if (straight) status("Alguns trechos (em vermelho) foram ligados em linha reta");
  auto* w = new QFutureWatcher<slice::Result>(this);
  connect(w, &QFutureWatcher<slice::Result>::finished, this, [this, w, gen, id, m] {
    slice::Result r = w->result();
    w->deleteLater();
    if (gen != gen_) return;  // cancelado: resultado descartado
    double secs = clock_ ? clock_->elapsed() / 1000.0 : 0;
    setRunning(false);
    finished(gen, id, m, r, secs);
  });
  w->setFuture(QtConcurrent::run([m, L, p, prog] { return slice::run(*m, L, p, prog.get()); }));
}

void SliceTool::cancelJob() {
  if (!running_) return;
  if (prog_) prog_->cancel = true;
  ++gen_;  // o resultado que ainda estiver sendo calculado é ignorado
  setRunning(false);
  toast("Fatiamento cancelado — a peça não foi alterada", 2);
}

void SliceTool::finished(int, int id, MeshPtr before, slice::Result& r, double secs) {
  int i = doc()->indexOf(id);
  if (i < 0 || doc()->part(i)->mesh != before) { toast("A peça mudou durante o cálculo — nada foi alterado", 2); return; }
  if (r.cancelled) return;
  if (!r.ok) {
    toast("Não foi possível fatiar: " + QString::fromStdString(r.error) + " (a peça não foi alterada)", 3);
    if (resultLbl_) resultLbl_->setText("<span style='color:#ff8a95'>⚠ " + QString::fromStdString(r.error).toHtmlEscaped() + "</span>");
    return;
  }
  lastRemoved_ = r.removed;
  lastParts_ = int(r.parts);
  QString nm = doc()->part(i)->name;
  if (keepSingle_ || r.parts <= 1) {
    doc()->begin("Fatiamento de objeto");
    doc()->setMesh(i, std::move(r.mesh));  // mesma camada: nome, cor, pasta, bloqueio e visibilidade ficam
  } else {
    std::vector<std::pair<Mesh, QString>> parts;
    auto comps = splitComponents(r.mesh);
    for (size_t k = 0; k < comps.size(); ++k) parts.push_back({std::move(comps[k]), k == 0 ? nm : QString("%1 %2").arg(nm).arg(k + 1)});
    mw_->replaceWith(i, std::move(parts), "Fatiamento de objeto");
  }
  lastResult_ = QString("Removido <b>%1 mm³</b> · <b>%2</b> parte(s)%3 · %4 s")
                    .arg(mm(r.removed, 3))
                    .arg(r.parts)
                    .arg(keepSingle_ || r.parts <= 1 ? " na mesma camada" : " em camadas separadas")
                    .arg(mm(secs, 2));
  if (!r.note.empty()) lastResult_ += "<br>" + QString::fromStdString(r.note).toHtmlEscaped();
  clear();  // o laço era da peça antes do fatiamento
  if (resultLbl_) resultLbl_->setText("✓ " + lastResult_);
  QString msg = QString("Fatiado ✓ — abertura de %1 mm, %2 mm³ removidos, %3 parte(s)").arg(mm(gap_)).arg(mm(r.removed, 2)).arg(r.parts);
  if (r.parts > 1 && keepSingle_) msg += " na mesma camada";
  toast(msg, 1);
}
