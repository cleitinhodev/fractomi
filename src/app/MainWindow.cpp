#include "MainWindow.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QRegularExpression>
#include <QProgressBar>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/Sample.h"
#include "core/Subdivide.h"

using namespace r3d;

// ------------------------------------------------------------------ chip de dica (mouse / tecla)
static QPixmap mousePix(const QString& btn) {
  qreal dpr = 2;
  QPixmap pm(int(14 * dpr), int(20 * dpr));
  pm.fill(Qt::transparent);
  pm.setDevicePixelRatio(dpr);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QRectF body(1, 1, 12, 18);
  QPainterPath path;
  path.addRoundedRect(body, 6, 6);
  p.setPen(QPen(QColor("#8c95a6"), 1.1));
  p.setBrush(QColor("#1c2027"));
  p.drawPath(path);
  p.setClipPath(path);
  QColor hot = theme::accent;
  if (btn == "LMB") p.fillRect(QRectF(1, 1, 6, 8), hot);
  if (btn == "RMB") p.fillRect(QRectF(7, 1, 6, 8), hot);
  p.setClipping(false);
  p.setPen(QPen(QColor("#8c95a6"), 1));
  p.drawLine(QPointF(1, 9), QPointF(13, 9));
  p.drawLine(QPointF(7, 1), QPointF(7, 9));
  p.setPen(Qt::NoPen);
  p.setBrush(btn == "MMB" || btn == "WHEEL" ? hot : QColor("#8c95a6"));
  p.drawRoundedRect(QRectF(5.8, 2.5, 2.4, 4.5), 1.2, 1.2);
  return pm;
}

static QWidget* hintChip(const MouseHint& h) {
  auto* w = new QWidget;
  auto* l = new QHBoxLayout(w);
  l->setContentsMargins(0, 0, 10, 0);
  l->setSpacing(5);
  QString b = h.button;
  QString mod;
  for (QString m : {"Ctrl+", "Shift+", "Alt+"})
    if (b.startsWith(m)) { mod += m; b = b.mid(m.size()); }
  if (b == "Roda") b = "WHEEL";
  if (!mod.isEmpty()) {
    auto* k = new QLabel(mod.chopped(1));
    k->setObjectName("hintKey");
    l->addWidget(k);
  }
  if (b == "LMB" || b == "RMB" || b == "MMB" || b == "WHEEL") {
    auto* ic = new QLabel;
    ic->setPixmap(mousePix(b));
    l->addWidget(ic);
    if (b == "WHEEL") {
      auto* t = new QLabel("roda");
      t->setProperty("muted", true);
      t->setStyleSheet("font-size:11px;");
      l->addWidget(t);
    }
  } else {
    auto* k = new QLabel(b);
    k->setObjectName("hintKey");
    l->addWidget(k);
  }
  auto* t = new QLabel(h.text);
  t->setStyleSheet("color:#c3c9d4;font-size:12px;");
  l->addWidget(t);
  return w;
}

static QList<MouseHint> navHints(NavPreset p) {
  switch (p) {
    case NavPreset::Blender: return {{"MMB", "Girar"}, {"Shift+MMB", "Mover vista"}, {"WHEEL", "Zoom"}};
    case NavPreset::Maya: return {{"Alt+LMB", "Girar"}, {"Alt+MMB", "Mover vista"}, {"Alt+RMB", "Zoom"}};
    case NavPreset::ZBrush: return {{"RMB", "Girar"}, {"Alt+RMB", "Mover vista"}, {"WHEEL", "Zoom"}};
    default: return {{"RMB", "Girar vista"}, {"MMB", "Mover vista"}, {"WHEEL", "Zoom no cursor"}};
  }
}

// ------------------------------------------------------------------ construção
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowTitle("Recorte3D — corte e preparo de modelos para impressão 3D");
  setWindowIcon(QIcon(theme::pixmap("logo", theme::accent, 64)));
  setAcceptDrops(true);
  resize(1480, 920);
  doc_ = new Document(this);
  vp_ = new Viewport(doc_, this);
  tools_ = {new SelectTool(this), new PlaneTool(this),     new CircleTool(this),  new ContourTool(this),
            new BrushTool(this),  new ConnectorTool(this), new BooleanTool(this), new SculptTool(this),
            new MeshTool(this),   new CheckTool(this),     new MeasureTool(this)};

  auto* root = new QWidget;
  root->setObjectName("root");
  auto* v = new QVBoxLayout(root);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  v->addWidget(buildTopBar());
  auto* mid = new QHBoxLayout;
  mid->setSpacing(0);
  mid->addWidget(buildLeftBar());
  mid->addWidget(vp_, 1);
  mid->addWidget(buildRightBar());
  v->addLayout(mid, 1);
  v->addWidget(buildStatusBar());
  setCentralWidget(root);

  connect(doc_, &Document::changed, this, [this] {
    rebuildPartsList();
    scheduleCaches();
    updateStats();
    if (tool_) tool_->docChanged();
  });
  connect(doc_, &Document::selectionChanged, this, [this] {
    syncListSelection();
    updateStats();
    if (tool_) tool_->selectionChanged();
  });
  connect(doc_, &Document::cachesReady, this, [this] {
    rebuildPartsList();
    updateStats();
  });
  connect(doc_, &Document::historyChanged, this, [this] {
    undoBtn_->setEnabled(doc_->canUndo());
    redoBtn_->setEnabled(doc_->canRedo());
    undoBtn_->setToolTip(doc_->canUndo() ? "Desfazer: " + doc_->undoLabel() + " (Ctrl+Z)" : "Desfazer (Ctrl+Z)");
    redoBtn_->setToolTip(doc_->canRedo() ? "Refazer: " + doc_->redoLabel() + " (Ctrl+Shift+Z)" : "Refazer (Ctrl+Shift+Z)");
  });
  connect(vp_, &Viewport::glReady, this, [this](bool ok, QString info) {
    if (!ok) QMessageBox::critical(this, "Recorte3D", "Não foi possível iniciar o OpenGL 3.3:\n" + info);
    else setStatus("Pronto · " + info.section('|', 0, 0).trimmed());
  });

  auto sc = [this](const QKeySequence& k, std::function<void()> fn) {
    auto* s = new QShortcut(k, this);
    s->setContext(Qt::WindowShortcut);
    connect(s, &QShortcut::activated, this, fn);
  };
  sc(QKeySequence::Open, [this] {
    QStringList f = QFileDialog::getOpenFileNames(this, "Abrir modelos 3D", lastDir_,
                                                  "Modelos 3D (*.stl *.obj *.ply *.3mf *.glb *.gltf *.fbx);;Todos (*.*)");
    if (!f.isEmpty()) openFiles(f);
  });
  sc(QKeySequence("Ctrl+E"), [this] { exportDialog(); });
  sc(QKeySequence::Undo, [this] { if (!busy_) doc_->undo(); });
  sc(QKeySequence("Ctrl+Shift+Z"), [this] { if (!busy_) doc_->redo(); });
  sc(QKeySequence("Ctrl+Y"), [this] { if (!busy_) doc_->redo(); });
  sc(QKeySequence(Qt::Key_F1), [this] { showHelp(); });

  loadSettings();
  setTool("select");
  rebuildPartsList();
  updateStats();
  doc_->historyChanged();
}

MainWindow::~MainWindow() = default;

QWidget* MainWindow::buildTopBar() {
  auto* bar = new QWidget;
  bar->setObjectName("topbar");
  bar->setFixedHeight(52);
  auto* h = new QHBoxLayout(bar);
  h->setContentsMargins(14, 6, 12, 6);
  h->setSpacing(6);
  auto* logo = new QLabel;
  logo->setPixmap(theme::pixmap("logo", theme::accent, 26));
  h->addWidget(logo);
  auto* name = new QLabel("Recorte<span style='color:#5b8cff'>3D</span>");
  name->setTextFormat(Qt::RichText);
  name->setObjectName("title");
  name->setStyleSheet("font-size:16px;font-weight:700;");
  h->addWidget(name);
  h->addSpacing(14);
  auto tb = [&](const QString& text, const QString& icon, const QString& tip, std::function<void()> fn) {
    auto* b = new QToolButton;
    b->setText(text);
    b->setIcon(theme::icon(icon, theme::text, 18));
    b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    connect(b, &QToolButton::clicked, this, fn);
    h->addWidget(b);
    return b;
  };
  tb("Abrir", "open", "Abrir STL, OBJ, PLY, 3MF, GLB/GLTF ou FBX (Ctrl+O)", [this] {
    QStringList f = QFileDialog::getOpenFileNames(this, "Abrir modelos 3D", lastDir_,
                                                  "Modelos 3D (*.stl *.obj *.ply *.3mf *.glb *.gltf *.fbx);;Todos (*.*)");
    if (!f.isEmpty()) openFiles(f);
  });
  tb("Exemplo", "sample", "Carregar um boneco de exemplo para testar as ferramentas", [this] { loadSample(); });
  tb("Exportar", "export", "Exportar peças: STL, OBJ, PLY, 3MF, GLB — com opção de alta resolução (Ctrl+E)", [this] { exportDialog(); });
  auto* s1 = new QFrame;
  s1->setFixedSize(1, 24);
  s1->setStyleSheet("background:#2b303a;");
  h->addSpacing(6);
  h->addWidget(s1);
  h->addSpacing(6);
  undoBtn_ = tb("", "undo", "Desfazer (Ctrl+Z)", [this] { if (!busy_) doc_->undo(); });
  redoBtn_ = tb("", "redo", "Refazer (Ctrl+Shift+Z)", [this] { if (!busy_) doc_->redo(); });
  h->addStretch();
  shadeSeg_ = new Segmented({"Sólido", "Arestas", "Raio-X"}, {"solid", "wire", "xray"});
  shadeSeg_->setFixedWidth(300);
  shadeSeg_->setToolTip("Modo de exibição");
  connect(shadeSeg_, &Segmented::changed, this, [this](int i) {
    vp_->shade = ShadeMode(i);
    vp_->update();
  });
  h->addWidget(shadeSeg_);
  h->addStretch();
  auto* navL = new QLabel("Navegação");
  navL->setProperty("muted", true);
  h->addWidget(navL);
  navCombo_ = new QComboBox;
  navCombo_->addItems({"Recorte3D", "Blender", "Maya", "ZBrush"});
  navCombo_->setToolTip("Escolha o estilo de navegação 3D que você já conhece");
  navCombo_->setMinimumWidth(120);
  connect(navCombo_, &QComboBox::currentIndexChanged, this, [this](int i) {
    vp_->preset = NavPreset(i);
    updateHints();
    saveSettings();
  });
  h->addWidget(navCombo_);
  auto* set = new QToolButton;
  set->setIcon(theme::icon("settings", theme::text, 18));
  set->setToolTip("Preferências da vista");
  set->setPopupMode(QToolButton::InstantPopup);
  set->setStyleSheet("QToolButton::menu-indicator{image:none;}");
  auto* m = new QMenu(set);
  auto* aIn = m->addAction("Inércia ao girar");
  aIn->setCheckable(true);
  aIn->setChecked(true);
  connect(aIn, &QAction::toggled, this, [this](bool b) { vp_->inertia = b; saveSettings(); });
  auto* aPiv = m->addAction("Girar em torno do ponto sob o cursor");
  aPiv->setCheckable(true);
  aPiv->setChecked(true);
  connect(aPiv, &QAction::toggled, this, [this](bool b) { vp_->orbitAroundCursor = b; saveSettings(); });
  auto* aGrid = m->addAction("Mostrar grade");
  aGrid->setCheckable(true);
  aGrid->setChecked(true);
  connect(aGrid, &QAction::toggled, this, [this](bool b) { vp_->showGrid = b; vp_->update(); });
  m->addSeparator();
  m->addAction("Perspectiva / ortográfica (5)", this, [this] { vp_->toggleOrtho(); });
  m->addAction("Informações do OpenGL", this, [this] { QMessageBox::information(this, "OpenGL", vp_->glInfo()); });
  set->setMenu(m);
  h->addWidget(set);
  tb("", "help", "Ajuda e atalhos (F1)", [this] { showHelp(); });
  return bar;
}

QWidget* MainWindow::buildLeftBar() {
  auto* bar = new QWidget;
  bar->setObjectName("leftbar");
  bar->setFixedWidth(212);
  auto* v = new QVBoxLayout(bar);
  v->setContentsMargins(10, 8, 10, 10);
  v->setSpacing(2);
  auto* grp = new QButtonGroup(bar);
  grp->setExclusive(true);
  auto section = [&](const QString& t) {
    auto* l = new QLabel(t.toUpper());
    l->setObjectName("section");
    v->addWidget(l);
  };
  auto add = [&](const QString& key) {
    Tool* t = toolByKey(key);
    auto* b = new QToolButton;
    b->setObjectName("tool");
    b->setText("  " + t->title());
    b->setIcon(theme::icon(t->iconName(), theme::text2, 18));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setCheckable(true);
    b->setCursor(Qt::PointingHandCursor);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    b->setToolTip(QString("<b>%1</b> <span style='color:#9aa3b2'>(%2)</span><br>%3").arg(t->title(), t->shortcut(), t->tip()));
    connect(b, &QToolButton::clicked, this, [this, key] { setTool(key); });
    grp->addButton(b);
    toolBtns_[key] = b;
    v->addWidget(b);
  };
  section("Seleção");
  add("select");
  section("Cortes");
  add("plane");
  add("circle");
  add("contour");
  add("brush");
  section("Montagem");
  add("connector");
  add("boolean");
  section("Modelagem");
  add("sculpt");
  add("mesh");
  section("Análise");
  add("check");
  add("measure");
  v->addStretch();
  auto* help = new QToolButton;
  help->setObjectName("tool");
  help->setText("  Ajuda e atalhos");
  help->setIcon(theme::icon("help", theme::text2, 18));
  help->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  help->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  connect(help, &QToolButton::clicked, this, [this] { showHelp(); });
  v->addWidget(help);
  return bar;
}

QWidget* MainWindow::buildRightBar() {
  auto* bar = new QWidget;
  bar->setObjectName("rightbar");
  bar->setFixedWidth(344);
  auto* v = new QVBoxLayout(bar);
  v->setContentsMargins(0, 0, 0, 0);
  auto* split = new QSplitter(Qt::Vertical);
  split->setHandleWidth(1);
  split->setStyleSheet("QSplitter::handle{background:#2b303a;}");
  // ferramenta
  auto* top = new QWidget;
  auto* tv = new QVBoxLayout(top);
  tv->setContentsMargins(14, 12, 10, 8);
  tv->setSpacing(6);
  auto* th = new QHBoxLayout;
  panelIcon_ = new QLabel;
  th->addWidget(panelIcon_);
  panelTitle_ = new QLabel;
  panelTitle_->setObjectName("title");
  th->addWidget(panelTitle_, 1);
  tv->addLayout(th);
  panelTip_ = mutedLabel("");
  tv->addWidget(panelTip_);
  auto* sa = new QScrollArea;
  sa->setWidgetResizable(true);
  sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  panelStack_ = new QStackedWidget;
  for (Tool* t : tools_) panelStack_->addWidget(t->panel());
  auto* holder = new QWidget;
  auto* hl = new QVBoxLayout(holder);
  hl->setContentsMargins(0, 4, 6, 4);
  hl->addWidget(panelStack_);
  hl->addStretch();
  sa->setWidget(holder);
  // o conteúdo acompanha a largura visível (nada fica cortado à direita)
  struct WidthSync : QObject {
    QWidget* h;
    WidthSync(QObject* p, QWidget* hh) : QObject(p), h(hh) {}
    bool eventFilter(QObject* o, QEvent* e) override {
      if (e->type() == QEvent::Resize) h->setFixedWidth(static_cast<QWidget*>(o)->width());
      return false;
    }
  };
  sa->viewport()->installEventFilter(new WidthSync(sa, holder));
  tv->addWidget(sa, 1);
  split->addWidget(top);
  // peças
  auto* bottom = new QWidget;
  auto* bv = new QVBoxLayout(bottom);
  bv->setContentsMargins(14, 10, 10, 10);
  bv->setSpacing(6);
  auto* bh = new QHBoxLayout;
  auto* pic = new QLabel;
  pic->setPixmap(theme::pixmap("layers", theme::accent, 16));
  bh->addWidget(pic);
  partsHeader_ = new QLabel("Peças");
  partsHeader_->setObjectName("cardTitle");
  bh->addWidget(partsHeader_, 1);
  auto mini = [&](const QString& ic, const QString& tip, std::function<void()> fn) {
    auto* b = new QToolButton;
    b->setIcon(theme::icon(ic, theme::text2, 16));
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    connect(b, &QToolButton::clicked, this, fn);
    bh->addWidget(b);
  };
  mini("eye", "Mostrar todas", [this] { for (int i = 0; i < doc_->count(); ++i) doc_->setVisible(i, true); });
  mini("copy", "Duplicar selecionadas (Shift+D)", [this] {
    setTool("select");
    QKeyEvent ev(QEvent::KeyPress, Qt::Key_D, Qt::ShiftModifier);
    tool_->key(&ev);
  });
  mini("trash", "Excluir selecionadas (Del)", [this] {
    auto sel = doc_->selection();
    if (sel.empty()) return;
    std::sort(sel.rbegin(), sel.rend());
    doc_->begin("Excluir");
    for (int i : sel) doc_->removePart(i);
  });
  bv->addLayout(bh);
  partsList_ = new QListWidget;
  partsList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  partsList_->setContextMenuPolicy(Qt::CustomContextMenu);
  partsList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  connect(partsList_, &QListWidget::itemSelectionChanged, this, [this] {
    if (rebuildingList_) return;
    std::vector<int> s;
    for (auto* it : partsList_->selectedItems()) s.push_back(partsList_->row(it));
    // mantém a ordem: o item atual vira a peça ativa
    int cur = partsList_->currentRow();
    auto itc = std::find(s.begin(), s.end(), cur);
    if (itc != s.end()) { s.erase(itc); s.push_back(cur); }
    doc_->selectOnly(s);
  });
  connect(partsList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
    int i = partsList_->row(it);
    bool ok;
    QString n = QInputDialog::getText(this, "Renomear peça", "Nome:", QLineEdit::Normal, doc_->part(i)->name, &ok);
    if (ok && !n.trimmed().isEmpty()) doc_->setName(i, n.trimmed());
  });
  connect(partsList_, &QListWidget::customContextMenuRequested, this, &MainWindow::partsMenu);
  bv->addWidget(partsList_, 1);
  split->addWidget(bottom);
  split->setStretchFactor(0, 3);
  split->setStretchFactor(1, 2);
  split->setSizes({560, 300});
  v->addWidget(split);
  return bar;
}

QWidget* MainWindow::buildStatusBar() {
  auto* bar = new QWidget;
  bar->setObjectName("statusbar");
  bar->setFixedHeight(34);
  auto* h = new QHBoxLayout(bar);
  h->setContentsMargins(12, 0, 12, 0);
  h->setSpacing(10);
  hintsBox_ = new QWidget;
  hintsLay_ = new QHBoxLayout(hintsBox_);
  hintsLay_->setContentsMargins(0, 0, 0, 0);
  hintsLay_->setSpacing(4);
  h->addWidget(hintsBox_);
  statusMsg_ = new QLabel;
  statusMsg_->setStyleSheet("color:#9aa3b2;");
  statusMsg_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  statusMsg_->setMinimumWidth(0);
  h->addWidget(statusMsg_, 1);
  progress_ = new QProgressBar;
  progress_->setFixedWidth(140);
  progress_->setRange(0, 0);
  progress_->setTextVisible(false);
  progress_->hide();
  h->addWidget(progress_);
  statusStats_ = new QLabel;
  statusStats_->setStyleSheet("color:#9aa3b2;");
  h->addWidget(statusStats_);
  return bar;
}

// ------------------------------------------------------------------ ferramentas
Tool* MainWindow::toolByKey(const QString& k) const {
  for (Tool* t : tools_) if (t->key() == k) return t;
  return nullptr;
}

void MainWindow::setTool(const QString& key) {
  Tool* t = toolByKey(key);
  if (!t) return;
  if (tool_ == t) return;
  if (tool_) {
    tool_->deactivate();
    disconnect(tool_, &Tool::hintsChanged, this, nullptr);
  }
  tool_ = t;
  if (toolBtns_.count(key)) toolBtns_[key]->setChecked(true);
  panelStack_->setCurrentWidget(t->panel());
  panelTitle_->setText(t->title());
  panelIcon_->setPixmap(theme::pixmap(t->iconName(), theme::accent, 20));
  panelTip_->setText(t->tip());
  connect(t, &Tool::hintsChanged, this, &MainWindow::updateHints);
  vp_->setTool(t);
  vp_->setBottomBar(t->bottomBar());
  vp_->setHintCard(t->title(), t->onboarding(), t->iconName());
  t->activate();
  updateHints();
  vp_->setFocus();
}

void MainWindow::updateHints() {
  while (auto* it = hintsLay_->takeAt(0)) {
    if (it->widget()) { it->widget()->hide(); it->widget()->deleteLater(); }
    delete it;
  }
  if (!tool_) return;
  for (auto& h : tool_->hints()) hintsLay_->addWidget(hintChip(h));
  auto* sep = new QFrame;
  sep->setFixedSize(1, 16);
  sep->setStyleSheet("background:#2b303a;");
  hintsLay_->addWidget(sep);
  hintsLay_->addSpacing(6);
  for (auto& h : navHints(vp_->preset)) hintsLay_->addWidget(hintChip(h));
}

void MainWindow::keyPressEvent(QKeyEvent* e) {
  if (e->modifiers() == Qt::NoModifier || e->modifiers() == Qt::KeypadModifier) {
    for (Tool* t : tools_)
      if (!t->shortcut().isEmpty() && e->key() == QKeySequence(t->shortcut())[0].key()) { setTool(t->key()); return; }
  }
  if (e->key() == Qt::Key_Escape && tool_ != toolByKey("select")) { setTool("select"); return; }
  QMainWindow::keyPressEvent(e);
}

void MainWindow::setStatus(const QString& s) { statusMsg_->setText(s); }
void MainWindow::toast(const QString& s, int kind) { vp_->toast(s, kind); }

void MainWindow::setBusy(bool b, const QString& label) {
  busy_ = b;
  busyLabel_ = label;
  progress_->setVisible(b);
  setStatus(b ? "Processando: " + label + "…" : QString());
}

// ------------------------------------------------------------------ lista de peças
QString MainWindow::partSummary(const Mesh& m) const {
  return QLocale().toString(qulonglong(m.triCount())) + " tri";
}

void MainWindow::rebuildPartsList() {
  rebuildingList_ = true;
  int scroll = partsList_->verticalScrollBar() ? partsList_->verticalScrollBar()->value() : 0;
  partsList_->clear();
  for (int i = 0; i < doc_->count(); ++i) {
    const Part* p = doc_->part(i);
    auto* it = new QListWidgetItem;
    it->setSizeHint(QSize(0, 40));
    partsList_->addItem(it);
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(6, 2, 4, 2);
    h->setSpacing(8);
    auto* col = new QToolButton;
    col->setFixedSize(18, 18);
    col->setCursor(Qt::PointingHandCursor);
    col->setToolTip("Mudar cor");
    col->setStyleSheet(QString("QToolButton{background:%1;border-radius:9px;border:2px solid #14171c;}QToolButton:hover{border-color:#fff;}").arg(p->color.name()));
    int id = p->id;
    connect(col, &QToolButton::clicked, this, [this, id] {
      int i = doc_->indexOf(id);
      if (i < 0) return;
      QColor c = QColorDialog::getColor(doc_->part(i)->color, this, "Cor da peça");
      if (c.isValid()) doc_->setColor(i, c);
    });
    h->addWidget(col);
    auto* tv = new QVBoxLayout;
    tv->setSpacing(0);
    auto* nm = new QLabel(p->name);
    nm->setStyleSheet(p->visible ? "" : "color:#6b7383;");
    QString st;
    if (!p->report) st = "<span style='color:#6b7383'>verificando…</span>";
    else if (p->report->watertight) st = "<span style='color:#3ecf8e'>● estanque</span>";
    else st = "<span style='color:#ff5d6c'>● aberta</span>";
    auto* info = new QLabel(partSummary(*p->mesh) + "  ·  " + st);
    info->setTextFormat(Qt::RichText);
    info->setStyleSheet("font-size:11px;color:#9aa3b2;");
    tv->addWidget(nm);
    tv->addWidget(info);
    h->addLayout(tv, 1);
    auto* eye = new QToolButton;
    eye->setIcon(theme::icon(p->visible ? "eye" : "eyeoff", p->visible ? theme::text2 : QColor("#59606e"), 16));
    eye->setToolTip(p->visible ? "Esconder" : "Mostrar");
    eye->setCursor(Qt::PointingHandCursor);
    connect(eye, &QToolButton::clicked, this, [this, id] {
      int i = doc_->indexOf(id);
      if (i >= 0) doc_->setVisible(i, !doc_->part(i)->visible);
    });
    h->addWidget(eye);
    partsList_->setItemWidget(it, w);
  }
  partsHeader_->setText(QString("Peças  <span style='color:#9aa3b2;font-weight:400'>%1</span>").arg(doc_->count()));
  partsHeader_->setTextFormat(Qt::RichText);
  rebuildingList_ = false;
  syncListSelection();
  if (partsList_->verticalScrollBar()) partsList_->verticalScrollBar()->setValue(scroll);
}

void MainWindow::syncListSelection() {
  rebuildingList_ = true;
  for (int i = 0; i < partsList_->count(); ++i) partsList_->item(i)->setSelected(doc_->isSelected(i));
  if (doc_->active() >= 0 && doc_->active() < partsList_->count())
    partsList_->setCurrentRow(doc_->active(), QItemSelectionModel::NoUpdate);
  rebuildingList_ = false;
}

void MainWindow::partsMenu(const QPoint& pos) {
  auto* it = partsList_->itemAt(pos);
  if (!it) return;
  int i = partsList_->row(it);
  if (!doc_->isSelected(i)) doc_->select(i);
  int id = doc_->part(i)->id;
  QMenu m(this);
  m.addAction(theme::icon("frame", theme::text, 16), "Enquadrar", this, [this] { vp_->frame(true); });
  m.addAction("Renomear…", this, [this, it] { emit partsList_->itemDoubleClicked(it); });
  m.addAction(theme::icon("eye", theme::text, 16), "Isolar (esconder as outras)", this, [this, id] {
    for (int k = 0; k < doc_->count(); ++k) doc_->setVisible(k, doc_->part(k)->id == id);
  });
  m.addAction("Mostrar todas", this, [this] { for (int k = 0; k < doc_->count(); ++k) doc_->setVisible(k, true); });
  m.addSeparator();
  m.addAction(theme::icon("check", theme::text, 16), "Verificar / reparar", this, [this] { setTool("check"); });
  m.addAction(theme::icon("export", theme::text, 16), "Exportar seleção…", this, [this] { exportDialog(); });
  m.addSeparator();
  m.addAction(theme::icon("trash", theme::bad, 16), "Excluir", this, [this] {
    auto sel = doc_->selection();
    std::sort(sel.rbegin(), sel.rend());
    doc_->begin("Excluir");
    for (int k : sel) doc_->removePart(k);
  });
  m.exec(partsList_->viewport()->mapToGlobal(pos));
}

void MainWindow::scheduleCaches() {
  for (const Part& p : doc_->parts()) {
    if (p.bvh && p.report) continue;
    auto key = std::make_pair(p.id, p.version);
    if (cachePending_.count(key)) continue;
    cachePending_.insert(key);
    MeshPtr m = p.mesh;
    int id = p.id;
    uint64_t ver = p.version;
    (void)QtConcurrent::run([this, m, id, ver] {
      auto b = std::make_shared<Bvh>();
      b->build(m);
      auto r = std::make_shared<Report>(check(*m));
      QMetaObject::invokeMethod(this, [this, id, ver, b, r] {
        cachePending_.erase({id, ver});
        doc_->setCaches(id, ver, b, r);
      }, Qt::QueuedConnection);
    });
  }
}

void MainWindow::updateStats() {
  size_t t = doc_->totalTris();
  QString s = QString("%1 peça(s) · %2 triângulos").arg(doc_->count()).arg(QLocale().toString(qulonglong(t)));
  statusStats_->setText(s);
}

void MainWindow::replaceWith(int i, std::vector<std::pair<Mesh, QString>> parts, const QString& undoLabel) {
  if (!doc_->part(i)) return;
  if (!undoLabel.isEmpty()) doc_->begin(undoLabel);
  QColor c0 = doc_->part(i)->color;
  doc_->removePart(i);
  std::vector<int> ns;
  for (size_t k = 0; k < parts.size(); ++k) {
    if (parts[k].first.empty()) continue;
    int idx = doc_->addPart(std::move(parts[k].first), parts[k].second);
    if (k == 0) doc_->setColor(idx, c0);
    ns.push_back(idx);
  }
  doc_->selectOnly(ns);
}

// ------------------------------------------------------------------ arquivos
void MainWindow::openFiles(const QStringList& files) {
  if (files.isEmpty()) return;
  lastDir_ = QFileInfo(files.first()).absolutePath();
  saveSettings();
  struct Loaded { QString file; io::ImportResult r; std::vector<bool> closed; };
  using Res = std::vector<Loaded>;
  run<Res>("Importando", [files]() {
    Res out;
    for (const QString& f : files) {
      Loaded L;
      L.file = f;
      QFile qf(f);
      if (!qf.open(QIODevice::ReadOnly)) { L.r.error = "não foi possível abrir o arquivo"; out.push_back(std::move(L)); continue; }
      QByteArray b = qf.readAll();
      std::string data(b.constData(), size_t(b.size()));
      QFileInfo fi(f);
      QString dir = fi.absolutePath();
      io::Resolver res = [dir](const std::string& uri, std::string& o) {
        QFile x(dir + "/" + QString::fromStdString(uri));
        if (!x.open(QIODevice::ReadOnly)) return false;
        QByteArray d = x.readAll();
        o.assign(d.constData(), size_t(d.size()));
        return true;
      };
      L.r = io::importBytes(data, fi.suffix().toLower().toStdString(), fi.completeBaseName().toStdString(), res);
      for (auto& p : L.r.parts) L.closed.push_back(check(p.mesh).watertight);
      out.push_back(std::move(L));
    }
    return out;
  }, [this](Res& out, double secs) {
    std::vector<int> ns;
    QStringList errs, open;
    bool began = false;
    size_t tris = 0;
    for (auto& L : out) {
      QString fn = QFileInfo(L.file).fileName();
      if (!L.r.ok) { errs << fn + ": " + QString::fromStdString(L.r.error); continue; }
      if (!began) { doc_->begin("Importar"); began = true; }
      for (size_t k = 0; k < L.r.parts.size(); ++k) {
        auto& p = L.r.parts[k];
        tris += p.mesh.triCount();
        if (!L.closed[k]) open << QString::fromStdString(p.name);
        ns.push_back(doc_->addPart(std::move(p.mesh), QString::fromStdString(p.name)));
      }
    }
    if (!ns.empty()) {
      doc_->selectOnly(ns);
      vp_->frame(false);
      toast(QString("Importado: %1 peça(s), %2 triângulos (%3 s)").arg(ns.size()).arg(QLocale().toString(qulonglong(tris))).arg(secs, 0, 'f', 2), 1);
      AABB b = doc_->bounds(true);
      if (b.valid() && b.diag() < 3) toast("O modelo é muito pequeno — talvez esteja em metros. Ajuste o tamanho em Selecionar e mover.", 2);
    }
    if (!open.isEmpty()) toast("Atenção: " + open.join(", ") + " não está fechada. Use Verificar e reparar antes de cortar.", 2);
    for (auto& e : errs) toast("Falha ao importar " + e, 3);
  });
}

void MainWindow::loadSample() {
  run<Mesh>("Criando exemplo", []() { return sampleCharacter(); }, [this](Mesh& m, double) {
    doc_->begin("Exemplo");
    int i = doc_->addPart(std::move(m), "Boneco de exemplo");
    doc_->select(i);
    vp_->frame(false);
    toast("Exemplo carregado. Experimente o Corte por plano (P) ou o Contorno na superfície (L).", 0);
  });
}

bool MainWindow::exportTo(const QString& path, io::Format f, bool selectedOnly, bool separate, int resMode, double resValue, bool sync) {
  std::vector<std::pair<MeshPtr, QString>> src;
  for (int i = 0; i < doc_->count(); ++i) {
    const Part* p = doc_->part(i);
    if (selectedOnly ? !doc_->isSelected(i) : !p->visible) continue;
    src.push_back({p->mesh, p->name});
  }
  if (src.empty()) { toast("Nada para exportar", 2); return false; }
  auto work = [src, f, separate, resMode, resValue, path]() -> QString {
    std::vector<io::Part> parts;
    for (auto& [m, n] : src) {
      Mesh mm;
      if (resMode == 1) mm = refineUniform(*m, float(resValue), 30000000);
      else if (resMode == 2) { mm = *m; for (int k = 0; k < int(resValue); ++k) mm = subdivide(mm, true, 40); }
      else mm = *m;
      parts.push_back({n.toStdString(), std::move(mm)});
    }
    auto write = [](const QString& file, const std::string& bytes) -> bool {
      QFile q(file);
      if (!q.open(QIODevice::WriteOnly)) return false;
      return q.write(bytes.data(), qint64(bytes.size())) == qint64(bytes.size());
    };
    QString ext = io::formatExt(f);
    size_t tris = 0;
    int files = 0;
    if (separate) {
      for (auto& p : parts) {
        std::string bytes, err;
        if (!io::exportBytes({p}, f, bytes, &err)) return "ERRO: " + QString::fromStdString(err);
        QString nm = QString::fromStdString(p.name);
        nm.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
        if (!write(path + "/" + nm + "." + ext, bytes)) return "ERRO: não foi possível gravar " + nm;
        tris += p.mesh.triCount();
        files++;
      }
    } else {
      std::string bytes, err;
      if (!io::exportBytes(parts, f, bytes, &err)) return "ERRO: " + QString::fromStdString(err);
      if (!write(path, bytes)) return "ERRO: não foi possível gravar o arquivo";
      for (auto& p : parts) tris += p.mesh.triCount();
      files = 1;
    }
    return QString("%1 arquivo(s), %2 triângulos").arg(files).arg(QLocale().toString(qulonglong(tris)));
  };
  if (sync) {
    QString r = work();
    return !r.startsWith("ERRO");
  }
  run<QString>("Exportando", work, [this](QString& r, double secs) {
    if (r.startsWith("ERRO")) toast(r, 3);
    else toast(QString("Exportado ✓ %1 (%2 s)").arg(r).arg(secs, 0, 'f', 2), 1);
  });
  return true;
}

void MainWindow::exportDialog() {
  if (doc_->count() == 0) { toast("Abra ou crie um modelo antes de exportar", 2); return; }
  QDialog d(this);
  d.setWindowTitle("Exportar");
  d.setMinimumWidth(460);
  auto* v = new QVBoxLayout(&d);
  v->setContentsMargins(18, 16, 18, 16);
  v->setSpacing(12);
  auto* t = new QLabel("Exportar peças");
  t->setObjectName("title");
  v->addWidget(t);
  auto* fmt = new QComboBox;
  fmt->addItems({"STL binário (recomendado para fatiadores)", "STL ASCII (texto)", "OBJ", "PLY binário", "3MF (mm, várias peças)", "GLB (glTF binário)"});
  v->addWidget(mutedLabel("Formato"));
  v->addWidget(fmt);
  auto* scope = new Segmented({"Peças visíveis", "Só selecionadas"});
  scope->setIndex(doc_->selection().empty() ? 0 : 1);
  v->addWidget(mutedLabel("O que exportar"));
  v->addWidget(scope);
  auto* sep = new Toggle("Um arquivo por peça", false);
  v->addWidget(sep);
  v->addWidget(mutedLabel("Resolução"));
  auto* res = new Segmented({"Original", "Alta resolução", "Suavizada"});
  v->addWidget(res);
  auto* edge = new NumField("Aresta máxima", 0.05, 50, 0.4, 2, "mm", 0.1);
  auto* lv = new NumField("Subdivisões", 1, 3, 1, 0, "×", 1);
  edge->hide();
  lv->hide();
  v->addWidget(edge);
  v->addWidget(lv);
  auto* est = mutedLabel("");
  v->addWidget(est);
  auto updEst = [&] {
    size_t tris = 0;
    for (int i = 0; i < doc_->count(); ++i)
      if (scope->index() == 1 ? doc_->isSelected(i) : doc_->part(i)->visible) tris += doc_->part(i)->mesh->triCount();
    edge->setVisible(res->index() == 1);
    lv->setVisible(res->index() == 2);
    QString s = QString("Triângulos atuais: %1").arg(QLocale().toString(qulonglong(tris)));
    if (res->index() == 2) s += QString(" → cerca de %1").arg(QLocale().toString(qulonglong(tris * size_t(std::pow(4, lv->value())))));
    if (res->index() == 1) s += " → divide os triângulos até nenhum lado passar da aresta máxima (forma idêntica, mais detalhe para escultura/fatiamento).";
    est->setText(s);
  };
  connect(scope, &Segmented::changed, &d, updEst);
  connect(res, &Segmented::changed, &d, updEst);
  connect(lv, &NumField::changed, &d, updEst);
  updEst();
  auto* bb = new QHBoxLayout;
  bb->addStretch();
  auto* cancel = makeButton("Cancelar");
  auto* ok = makeButton("Exportar…", "export", "primary");
  bb->addWidget(cancel);
  bb->addWidget(ok);
  v->addLayout(bb);
  connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
  connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
  if (d.exec() != QDialog::Accepted) return;
  io::Format f = io::Format(fmt->currentIndex());
  QString ext = io::formatExt(f);
  QString path;
  if (sep->isChecked()) {
    path = QFileDialog::getExistingDirectory(this, "Pasta para os arquivos", lastDir_);
  } else {
    QString base = doc_->activePart() ? doc_->activePart()->name : "modelo";
    base.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
    path = QFileDialog::getSaveFileName(this, "Salvar como", lastDir_ + "/" + base + "." + ext, QString("*.%1").arg(ext));
    if (!path.isEmpty() && !path.endsWith("." + ext, Qt::CaseInsensitive)) path += "." + ext;
  }
  if (path.isEmpty()) return;
  lastDir_ = sep->isChecked() ? path : QFileInfo(path).absolutePath();
  saveSettings();
  exportTo(path, f, scope->index() == 1, sep->isChecked(), res->index(), res->index() == 1 ? edge->value() : lv->value(), false);
}

// ------------------------------------------------------------------ eventos
void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
  if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* e) {
  QStringList f;
  for (auto& u : e->mimeData()->urls()) if (u.isLocalFile()) f << u.toLocalFile();
  openFiles(f);
}

void MainWindow::closeEvent(QCloseEvent* e) {
  saveSettings();
  if (doc_->modified() && doc_->count() > 0 && !qApp->property("autotest").toBool()) {
    auto r = QMessageBox::question(this, "Sair", "Sair do Recorte3D? Peças não exportadas serão perdidas.", QMessageBox::Yes | QMessageBox::No);
    if (r != QMessageBox::Yes) { e->ignore(); return; }
  }
  e->accept();
}

void MainWindow::loadSettings() {
  QSettings s("Recorte3D", "Recorte3D");
  lastDir_ = s.value("lastDir", QDir::homePath()).toString();
  int nav = s.value("nav", 0).toInt();
  navCombo_->setCurrentIndex(std::clamp(nav, 0, 3));
  vp_->preset = NavPreset(navCombo_->currentIndex());
  vp_->inertia = s.value("inertia", true).toBool();
  vp_->orbitAroundCursor = s.value("orbitCursor", true).toBool();
}
void MainWindow::saveSettings() {
  QSettings s("Recorte3D", "Recorte3D");
  s.setValue("lastDir", lastDir_);
  s.setValue("nav", navCombo_->currentIndex());
  s.setValue("inertia", vp_->inertia);
  s.setValue("orbitCursor", vp_->orbitAroundCursor);
}

void MainWindow::showHelp() {
  QDialog d(this);
  d.setWindowTitle("Ajuda — Recorte3D");
  d.resize(760, 640);
  auto* v = new QVBoxLayout(&d);
  auto* tb = new QTextBrowser;
  tb->setOpenExternalLinks(false);
  tb->setHtml(R"(
<style>
h2{color:#e6e8ee;margin:6px 0 4px 0} h3{color:#8fb0ff;margin:14px 0 4px 0}
td{padding:3px 12px 3px 0;color:#c3c9d4} .k{color:#fff;background:#2a2f3a;border-radius:4px;padding:1px 6px}
p,li{color:#c3c9d4;line-height:140%}
</style>
<h2>Como usar o Recorte3D</h2>
<ol>
<li><b>Abra</b> um modelo (STL, OBJ, PLY, 3MF, GLB/GLTF, FBX) ou clique em <b>Exemplo</b>. Também dá para arrastar o arquivo para a janela.</li>
<li>Escolha uma ferramenta na barra da esquerda. O painel da direita mostra as opções e a barra de baixo mostra o que cada botão do mouse faz.</li>
<li><b>Corte por plano (P)</b>: posicione o plano (clique na peça), ajuste ângulo, tamanho e curvatura, e pressione <b>Enter</b>.</li>
<li><b>Contorno (L)</b> e <b>Pincel (B)</b>: desenhe/pinte sobre a superfície. O corte só acontece com o contorno <b>fechado</b>, e as duas peças ganham a mesma tampa (fecham perfeitamente).</li>
<li><b>Encaixes (J)</b>: esconda com o olho a peça da frente e clique em qualquer face visível; o encaixe (cilindro, quadrado, hexágono, cônico ou esfera) aparece alinhado. Ajuste com as alças, G/R/S ou no painel. Aplicar: <i>Par de peças</i> (pino numa, furo com folga na outra; ou pino solto) ou <i>Livre</i> (unir, furar ou virar peça separada).</li>
<li><b>Verificar (Q)</b> mostra se a peça está estanque; <b>Exportar (Ctrl+E)</b> salva em STL/3MF/OBJ/PLY/GLB, com opção de alta resolução.</li>
</ol>
<h3>Navegação (padrão Recorte3D)</h3>
<table>
<tr><td><span class=k>Botão direito</span> arrastar</td><td>Girar em torno do ponto sob o cursor</td></tr>
<tr><td><span class=k>Botão do meio</span> arrastar</td><td>Mover a vista</td></tr>
<tr><td><span class=k>Roda</span></td><td>Zoom em direção ao cursor</td></tr>
<tr><td><span class=k>Alt</span> + botão esquerdo</td><td>Girar (sem mouse de 3 botões)</td></tr>
<tr><td><span class=k>F</span> / <span class=k>Home</span></td><td>Enquadrar seleção / ver tudo</td></tr>
<tr><td><span class=k>1</span> <span class=k>3</span> <span class=k>7</span> (Ctrl inverte) · <span class=k>5</span></td><td>Frente, direita, topo · perspectiva/ortográfica</td></tr>
<tr><td>Cubo no canto</td><td>Clique numa face, aresta ou canto para mudar a vista</td></tr>
</table>
<p>Prefere outro programa? Troque em <b>Navegação</b> no topo: Blender (meio gira, Shift+meio move), Maya (Alt+botões) ou ZBrush (arrastar no vazio gira).</p>
<h3>Atalhos</h3>
<table>
<tr><td><span class=k>V</span> Selecionar</td><td><span class=k>P</span> Plano</td><td><span class=k>C</span> Circular</td><td><span class=k>L</span> Contorno</td></tr>
<tr><td><span class=k>B</span> Pincel</td><td><span class=k>J</span> Encaixes</td><td><span class=k>O</span> Booleanas</td><td><span class=k>K</span> Esculpir</td></tr>
<tr><td><span class=k>M</span> Malha</td><td><span class=k>Q</span> Verificar</td><td><span class=k>T</span> Medir</td><td><span class=k>Esc</span> volta a Selecionar</td></tr>
<tr><td><span class=k>G R S</span> mover/girar/escalar</td><td><span class=k>X Y Z</span> trava eixo</td><td><span class=k>Shift+D</span> duplicar</td><td><span class=k>Del</span> excluir</td></tr>
<tr><td><span class=k>Ctrl+Z</span> desfazer</td><td><span class=k>Ctrl+Shift+Z</span> refazer</td><td><span class=k>Ctrl+O</span> abrir</td><td><span class=k>Ctrl+E</span> exportar</td></tr>
</table>
<h3>Dicas</h3>
<ul>
<li>Faces avermelhadas indicam o lado de dentro da malha (buracos ou normais invertidas).</li>
<li>Para separar um braço com o contorno, dê a volta completa no braço. Para tirar um pedaço da superfície, contorne a área.</li>
<li>Folga de encaixe: 0,15–0,25 mm em FDM, 0,05–0,1 mm em resina.</li>
<li>Toda operação pesada roda em segundo plano: a vista continua navegável.</li>
</ul>)");
  v->addWidget(tb);
  auto* close = makeButton("Fechar", "", "primary");
  connect(close, &QPushButton::clicked, &d, &QDialog::accept);
  auto* h = new QHBoxLayout;
  h->addStretch();
  h->addWidget(close);
  v->addLayout(h);
  d.exec();
}
