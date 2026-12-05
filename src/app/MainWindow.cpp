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
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QAbstractSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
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
#include "Help.h"
#include "Layers.h"
#include "Neon.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "core/Sample.h"
#include "core/Subdivide.h"
#include "core/FileNames.h"
#include <QDesktopServices>
#include <QUrl>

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

// barra de dicas: largura mínima 0; mostra as dicas na ordem até onde couberem
void HintsBar::fit() {
  auto* l = layout();
  if (!l) return;
  int x = 0, avail = width();
  for (int i = 0; i < l->count(); ++i) {
    QWidget* w = l->itemAt(i)->widget();
    if (!w) { x += l->itemAt(i)->sizeHint().width(); continue; }
    int hw = w->sizeHint().width() + l->spacing();
    bool fits = x + hw <= avail + l->spacing();
    if (w->isHidden() == fits) w->setVisible(fits);
    x += hw;
  }
}
QSize HintsBar::sizeHint() const {
  auto* l = layout();
  int w = 0, h = 20;
  if (l)
    for (int i = 0; i < l->count(); ++i) {
      QSize s = l->itemAt(i)->widget() ? l->itemAt(i)->widget()->sizeHint() : l->itemAt(i)->sizeHint();
      w += s.width() + l->spacing();
      h = std::max(h, s.height());
    }
  return {w, h};
}
QSize HintsBar::minimumSizeHint() const { return {0, sizeHint().height()}; }
void HintsBar::resizeEvent(QResizeEvent* e) {
  QWidget::resizeEvent(e);
  fit();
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
  setWindowTitle("Fractomi " FRACTOMI_VERSION);
  setWindowIcon(theme::appIcon());
  setAcceptDrops(true);
  resize(1480, 920);
  doc_ = new Document(this);
  vp_ = new Viewport(doc_, this);
  tools_ = {new SelectTool(this), new PlaneTool(this),     new CircleTool(this),  new ContourTool(this),
            new BrushTool(this),  new ConnectorTool(this), new BooleanTool(this), new SculptTool(this),
            new MeshTool(this),   new CheckTool(this),     new MeasureTool(this), new AddTool(this),
            new EditTool(this)};

  auto* root = new QWidget;
  root->setObjectName("root");
  auto* v = new QVBoxLayout(root);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  v->addWidget(buildTopBar());
  v->addWidget(new neon::Line);  // linha neon animada sob a barra superior
  // esquerda | vista | direita: as bordas dos painéis são arrastáveis e a largura fica salva
  mainSplit_ = new QSplitter(Qt::Horizontal);
  mainSplit_->setObjectName("mainSplit");
  mainSplit_->setHandleWidth(5);
  mainSplit_->setChildrenCollapsible(false);
  mainSplit_->setStyleSheet("QSplitter#mainSplit::handle{background:#1b1f27;}"
                            "QSplitter#mainSplit::handle:hover{background:#7c5cff;}");
  leftBar_ = buildLeftBar();
  rightBar_ = buildRightBar();
  mainSplit_->addWidget(leftBar_);
  mainSplit_->addWidget(vp_);
  mainSplit_->addWidget(rightBar_);
  mainSplit_->setStretchFactor(0, 0);
  mainSplit_->setStretchFactor(1, 1);
  mainSplit_->setStretchFactor(2, 0);
  for (int k : {1, 2}) mainSplit_->handle(k)->setToolTip("Arraste para mudar a largura do painel (duplo clique: largura padrão)");
  {
    QSettings st;
    int lw = std::clamp(st.value("ui/leftPanelWidth", 212).toInt(), leftBar_->minimumWidth(), leftBar_->maximumWidth());
    int rw = std::clamp(st.value("ui/rightPanelWidth", 344).toInt(), rightBar_->minimumWidth(), rightBar_->maximumWidth());
    mainSplit_->setSizes({lw, std::max(400, width() - lw - rw), rw});
  }
  connect(mainSplit_, &QSplitter::splitterMoved, this, [this] {
    auto sz = mainSplit_->sizes();
    if (sz.size() != 3) return;
    QSettings st;
    if (!leftCollapsed_) st.setValue("ui/leftPanelWidth", sz[0]);
    st.setValue("ui/rightPanelWidth", sz[2]);
  });
  // duplo clique na borda volta à largura padrão
  struct HandleReset : QObject {
    MainWindow* w;
    int which;
    HandleReset(MainWindow* ww, int k) : QObject(ww), w(ww), which(k) {}
    bool eventFilter(QObject*, QEvent* e) override {
      if (e->type() != QEvent::MouseButtonDblClick) return false;
      w->resetPanelWidth(which);
      return true;
    }
  };
  mainSplit_->handle(1)->installEventFilter(new HandleReset(this, 0));
  mainSplit_->handle(2)->installEventFilter(new HandleReset(this, 2));
  restoreLeftState();
  v->addWidget(mainSplit_, 1);
  v->addWidget(buildStatusBar());
  setCentralWidget(root);

  connect(doc_, &Document::changed, this, [this] {
    rebuildPartsList();
    scheduleCaches();
    updateStats();
    updateHealth();
    if (tool_) tool_->docChanged();
  });
  connect(doc_, &Document::selectionChanged, this, [this] {
    if (!fromTree_) {  // seleção mudou fora da árvore (clique na vista, desfazer…): pastas deixam de estar marcadas
      std::vector<int> ids;
      for (int i : doc_->selection()) ids.push_back(doc_->part(i)->id);
      std::sort(ids.begin(), ids.end());
      if (ids != lastTreeSel_) selFolders_.clear();
    }
    syncListSelection();
    updateStats();
    if (tool_) tool_->selectionChanged();
  });
  connect(doc_, &Document::cachesReady, this, [this] {
    rebuildPartsList();
    updateStats();
    updateHealth();
  });
  connect(doc_, &Document::historyChanged, this, [this] {
    undoBtn_->setEnabled(doc_->canUndo());
    redoBtn_->setEnabled(doc_->canRedo());
    undoBtn_->setToolTip(doc_->canUndo() ? "Desfazer: " + doc_->undoLabel() + " (Ctrl+Z)" : "Desfazer (Ctrl+Z)");
    redoBtn_->setToolTip(doc_->canRedo() ? "Refazer: " + doc_->redoLabel() + " (Ctrl+Shift+Z)" : "Refazer (Ctrl+Shift+Z)");
  });
  connect(vp_, &Viewport::glReady, this, [this](bool ok, QString info) {
    if (!ok) QMessageBox::critical(this, "Fractomi", "Não foi possível iniciar o OpenGL 3.3:\n" + info);
    else setStatus("Pronto · " + info.section('|', 0, 0).trimmed());
  });

  auto sc = [this](const QKeySequence& k, std::function<void()> fn) {
    auto* s = new QShortcut(k, this);
    s->setContext(Qt::WindowShortcut);
    connect(s, &QShortcut::activated, this, fn);
  };
  sc(QKeySequence::Open, [this] {
    QStringList f = modelDialog("Abrir projeto ou modelos 3D", true);
    if (!f.isEmpty()) openFiles(f);
  });
  sc(QKeySequence::Save, [this] { saveProject(false); });
  sc(QKeySequence("Ctrl+Shift+S"), [this] { saveProject(true); });
  sc(QKeySequence::New, [this] { newProject(); });
  sc(QKeySequence("Ctrl+E"), [this] { exportDialog(); });
  sc(QKeySequence::Undo, [this] { if (!busy_ && !(tool_ && tool_->localUndo(false))) doc_->undo(); });
  sc(QKeySequence("Ctrl+Shift+Z"), [this] { if (!busy_ && !(tool_ && tool_->localUndo(true))) doc_->redo(); });
  sc(QKeySequence("Ctrl+Y"), [this] { if (!busy_ && !(tool_ && tool_->localUndo(true))) doc_->redo(); });
  sc(QKeySequence(Qt::Key_F1), [this] { showHelp(); });
  sc(QKeySequence("Ctrl+G"), [this] { groupSelection(); });
  sc(QKeySequence("Shift+A"), [this] {
    if (busy_) return;
    QWidget* f = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(f) || qobject_cast<QAbstractSpinBox*>(f)) return;
    setTool("add");
  });
  sc(QKeySequence(Qt::Key_Tab), [this] {
    QWidget* f = QApplication::focusWidget();
    if (f && f != vp_ && !vp_->isAncestorOf(f) && (qobject_cast<QLineEdit*>(f) || qobject_cast<QAbstractSpinBox*>(f))) {
      f->nextInFocusChain()->setFocus(Qt::TabFocusReason);
      return;
    }
    if (busy_) return;
    setTool(tool_ == toolByKey("edit") ? "select" : "edit");
  });
  sc(QKeySequence("Ctrl+Shift+E"), [this] { if (!busy_ && doc_->count()) exportDialog(true); });

  connect(doc_, &Document::modifiedChanged, this, [this] { updateTitle(); });
  loadSettings();
  updateTitle();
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
  logo->setPixmap(theme::appIcon().pixmap(30, 30));
  logo->setToolTip(QString("Fractomi %1").arg(FRACTOMI_VERSION));
  h->addWidget(logo);
  auto* name = new neon::Title("Fractomi");
  name->setObjectName("title");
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
  // menu Arquivo: projeto (.fractomi), importar e exportar
  {
    auto* fileBtn = new QToolButton;
    fileBtn->setObjectName("fileMenu");
    fileBtn->setText("Arquivo");
    fileBtn->setIcon(theme::icon("file", theme::text, 18));
    fileBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    fileBtn->setPopupMode(QToolButton::InstantPopup);
    fileBtn->setCursor(Qt::PointingHandCursor);
    fileBtn->setToolTip("Projeto: novo, abrir, salvar, recentes; importar e exportar");
    fileBtn->setStyleSheet("QToolButton::menu-indicator{image:none;width:0;}");
    auto* m = new QMenu(fileBtn);
    auto act = [&](const QString& ic, const QString& text, const QString& keys, std::function<void()> fn) {
      auto* a = m->addAction(theme::icon(ic, theme::text, 16), text, this, fn);
      if (!keys.isEmpty()) a->setShortcut(QKeySequence(keys)), a->setShortcutContext(Qt::WidgetShortcut);  // atalhos reais são da janela
      return a;
    };
    act("fileplus", "Novo projeto", "Ctrl+N", [this] { newProject(); });
    act("open", "Abrir projeto ou modelos…", "Ctrl+O", [this] {
      QStringList f = modelDialog("Abrir projeto ou modelos 3D", true);
      if (!f.isEmpty()) openFiles(f);
    });
    recentMenu_ = m->addMenu(theme::icon("clock", theme::text, 16), "Abrir recente");
    m->addSeparator();
    act("save", "Salvar projeto", "Ctrl+S", [this] { saveProject(false); });
    act("save", "Salvar projeto como…", "Ctrl+Shift+S", [this] { saveProject(true); });
    m->addSeparator();
    act("import", "Importar modelos para o projeto…", "", [this] {
      QStringList f = modelDialog("Importar modelos 3D", false);
      if (!f.isEmpty()) openFiles(f);
    });
    act("export", "Exportar…", "Ctrl+E", [this] { exportDialog(); });
    act("files", "Exportar em lote (uma camada por arquivo)…", "Ctrl+Shift+E", [this] { exportDialog(true); });
    m->addSeparator();
    act("x", "Sair", "", [this] { close(); });
    fileBtn->setMenu(m);
    h->addWidget(fileBtn);
  }
  tb("Abrir", "open", "Abrir projeto (.fractomi) ou modelos STL, OBJ, PLY, 3MF, GLB/GLTF, FBX (Ctrl+O)", [this] {
    QStringList f = modelDialog("Abrir projeto ou modelos 3D", true);
    if (!f.isEmpty()) openFiles(f);
  });
  tb("Salvar", "save", "Salvar o projeto com todas as peças, pastas e encaixes (Ctrl+S)", [this] { saveProject(false); });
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
  navCombo_->addItems({"Fractomi", "Blender", "Maya", "ZBrush"});
  navCombo_->setToolTip("Escolha o estilo de navegação 3D que você já conhece");
  navCombo_->setMinimumWidth(120);
  connect(navCombo_, &QComboBox::currentIndexChanged, this, [this](int i) {
    vp_->preset = NavPreset(i);
    updateHints();
    saveSettings();
  });
  h->addWidget(navCombo_);
  auto* heart = new neon::Heart;
  heart->setObjectName("heart");
  connect(heart, &QToolButton::clicked, this, [this] { showAbout(); });
  h->addWidget(heart);
  tb("", "settings", "Preferências: aparência, efeitos neon e vista", [this] { showPrefs(); });
  tb("", "help", "Ajuda e atalhos (F1)", [this] { showHelp(); });
  return bar;
}

QWidget* MainWindow::buildLeftBar() {
  auto* bar = new QWidget;
  bar->setObjectName("leftbar");
  bar->setMinimumWidth(180);
  bar->setMaximumWidth(360);
  auto* v = new QVBoxLayout(bar);
  leftLay_ = v;
  v->setContentsMargins(10, 8, 10, 10);
  v->setSpacing(2);
  auto* grp = new QButtonGroup(bar);
  grp->setExclusive(true);
  // botão pequeno para encolher a barra (só ícones) e expandir de novo
  collapseBtn_ = new QToolButton;
  collapseBtn_->setObjectName("collapseBtn");
  collapseBtn_->setIcon(theme::icon("chevleft", theme::text2, 16));
  collapseBtn_->setIconSize(QSize(16, 16));
  collapseBtn_->setAutoRaise(true);
  collapseBtn_->setCursor(Qt::PointingHandCursor);
  collapseBtn_->setFixedSize(26, 22);
  collapseBtn_->setToolTip("Encolher a barra de ferramentas (só ícones)");
  connect(collapseBtn_, &QToolButton::clicked, this, [this] { setLeftCollapsed(!leftCollapsed_); });
  bool firstSection = true;
  auto section = [&](const QString& t) {
    auto* l = new QLabel(t.toUpper());
    l->setObjectName("section");
    leftSections_.push_back(l);
    if (firstSection) {  // a 1ª seção divide a linha com o botão de encolher
      firstSection = false;
      auto* row = new QWidget;
      auto* h = new QHBoxLayout(row);
      h->setContentsMargins(0, 0, 0, 0);
      h->setSpacing(0);
      h->addWidget(l, 1);
      h->addWidget(collapseBtn_, 0, Qt::AlignBottom);
      v->addWidget(row);
      return;
    }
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
  add("add");
  add("edit");
  add("sculpt");
  add("mesh");
  section("Análise");
  add("check");
  add("measure");
  v->addStretch();
  auto* help = new QToolButton;
  helpBtn_ = help;
  help->setToolTip("<b>Ajuda e atalhos</b> <span style='color:#9aa3b2'>(F1)</span>");
  help->setObjectName("tool");
  help->setText("  Ajuda e atalhos");
  help->setIcon(theme::icon("help", theme::text2, 18));
  help->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  help->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  connect(help, &QToolButton::clicked, this, [this] { showHelp(); });
  v->addWidget(help);
  // brilho neon: ferramenta ativa (pulsa) e botão sob o mouse (aparece suave)
  hoverHalo_ = new neon::Halo(bar, false, 0.55);
  toolHalo_ = new neon::Halo(bar, true, 1.0);
  struct HoverWatch : QObject {
    neon::Halo* h;
    QWidget* active = nullptr;
    HoverWatch(QObject* p, neon::Halo* hh) : QObject(p), h(hh) {}
    bool eventFilter(QObject* o, QEvent* e) override {
      auto* w = qobject_cast<QAbstractButton*>(o);
      if (!w) return false;
      if (e->type() == QEvent::Enter) h->setTarget(w->isChecked() ? nullptr : w);
      else if (e->type() == QEvent::Leave && h->target() == w) h->setTarget(nullptr);
      else if (e->type() == QEvent::MouseButtonRelease) h->setTarget(nullptr);
      return false;
    }
  };
  auto* hw = new HoverWatch(bar, hoverHalo_);
  for (auto& [k, b] : toolBtns_) b->installEventFilter(hw);
  help->installEventFilter(hw);
  return bar;
}

QWidget* MainWindow::buildRightBar() {
  auto* bar = new QWidget;
  bar->setObjectName("rightbar");
  bar->setMinimumWidth(300);
  bar->setMaximumWidth(760);
  auto* v = new QVBoxLayout(bar);
  v->setContentsMargins(0, 0, 0, 0);
  auto* split = new QSplitter(Qt::Vertical);
  split->setObjectName("rightSplit");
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
  panelScroll_ = sa;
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
  mini("folderplus", "Nova pasta — com as camadas selecionadas, se houver (Ctrl+G)", [this] { groupSelection(); });
  mini("eye", "Mostrar todas (peças e pastas)", [this] {
    for (auto& f : std::vector<Folder>(doc_->folders())) doc_->setFolderVisible(f.id, true);
    for (int i = 0; i < doc_->count(); ++i) doc_->setVisible(i, true);
  });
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
  layers_ = new LayerTree;
  setupLayers();
  bv->addWidget(layers_, 1);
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
  // as dicas nunca aumentam a largura mínima da janela (antes, com vários contornos, a janela passava da tela
  // e o painel da direita "entrava" para fora); as que não cabem ficam ocultas
  hintsBox_ = new HintsBar;
  hintsLay_ = new QHBoxLayout(hintsBox_);
  hintsLay_->setContentsMargins(0, 0, 0, 0);
  hintsLay_->setSpacing(4);
  hintsLay_->setSizeConstraint(QLayout::SetNoConstraint);
  h->addWidget(hintsBox_);
  statusMsg_ = new QLabel;
  statusMsg_->setStyleSheet("color:#9aa3b2;");
  statusMsg_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  statusMsg_->setMinimumWidth(0);
  h->addWidget(statusMsg_, 1);
  progress_ = new neon::Progress;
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

bool MainWindow::leaveSession() {
  if (!tool_ || !tool_->hasSession()) return true;
  ++leavePrompts_;
  bool discard = true;
  if (!qApp->property("autotest").toBool() || leaveAsk_) {
    QMessageBox box(this);
    box.setObjectName("leaveSessionBox");
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle("Fractomi");
    box.setText(tool_->sessionQuestion());
    box.setInformativeText(tool_->sessionDetail());
    auto* d = box.addButton("Descartar", QMessageBox::DestructiveRole);
    auto* k = box.addButton(tool_->sessionStayLabel(), QMessageBox::RejectRole);
    box.setDefaultButton(k);
    box.setEscapeButton(k);
    box.exec();
    discard = box.clickedButton() == d;
  }
  if (!discard) {
    setStatus("Continuando em " + tool_->title());
    return false;
  }
  tool_->endSession();
  return true;
}

bool MainWindow::setTool(const QString& key) {
  Tool* t = toolByKey(key);
  if (!t) return false;
  if (tool_ == t) return true;
  if (tool_ && !leaveSession()) {
    // ficou na ferramenta atual: o botão clicado não fica marcado
    if (toolBtns_.count(tool_->key())) toolBtns_[tool_->key()]->setChecked(true);
    vp_->setFocus();
    return false;
  }
  if (tool_) {
    tool_->deactivate();
    disconnect(tool_, &Tool::hintsChanged, this, nullptr);
  }
  tool_ = t;
  if (toolBtns_.count(key)) {
    toolBtns_[key]->setChecked(true);
    if (toolHalo_) toolHalo_->setTarget(toolBtns_[key]);
  }
  // só a página atual conta no tamanho da pilha: ferramentas curtas não herdam a rolagem das longas
  for (int k = 0; k < panelStack_->count(); ++k) {
    QWidget* pg = panelStack_->widget(k);
    if (pg == t->panel()) pg->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    else pg->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  }
  panelStack_->setCurrentWidget(t->panel());
  panelStack_->updateGeometry();
  resetPanelScroll();
  panelTitle_->setText(t->title());
  panelIcon_->setPixmap(theme::pixmap(t->iconName(), theme::accent, 20));
  panelTip_->setText(t->tip());
  connect(t, &Tool::hintsChanged, this, &MainWindow::updateHints);
  vp_->setTool(t);
  vp_->setBottomBar(t->bottomBar());
  vp_->setHintCard(t->title(), t->onboarding(), t->iconName());
  t->activate();
  updateHints();
  resetPanelScroll();
  vp_->setFocus();
  return true;
}

void MainWindow::revealInPanel(QWidget* w) {
  if (!panelScroll_ || !w) return;
  QTimer::singleShot(0, this, [this, w = QPointer<QWidget>(w)] { if (w && panelScroll_) panelScroll_->ensureWidgetVisible(w, 0, 24); });
}

void MainWindow::resetPanelScroll() {
  // sempre volta ao topo ao trocar de ferramenta — também depois que o painel se reorganiza
  if (!panelScroll_) return;
  panelScroll_->verticalScrollBar()->setValue(0);
  QTimer::singleShot(0, this, [this] { if (panelScroll_) panelScroll_->verticalScrollBar()->setValue(0); });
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
  static_cast<HintsBar*>(hintsBox_)->fit();
}

void MainWindow::setLeftCollapsed(bool c, bool save) {
  if (!leftBar_ || !mainSplit_) return;
  bool was = leftCollapsed_;
  leftCollapsed_ = c;
  const int kNarrow = 58;
  auto sz = mainSplit_->sizes();
  int expandedW = std::clamp(QSettings().value("ui/leftPanelWidth", 212).toInt(), 180, 360);
  for (auto& [key, b] : toolBtns_) {
    b->setToolButtonStyle(c ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setSizePolicy(c ? QSizePolicy::Fixed : QSizePolicy::Expanding, QSizePolicy::Fixed);
  }
  if (helpBtn_) {
    helpBtn_->setToolButtonStyle(c ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    helpBtn_->setSizePolicy(c ? QSizePolicy::Fixed : QSizePolicy::Expanding, QSizePolicy::Fixed);
  }
  for (QWidget* l : leftSections_) {
    // encolhida: os títulos viram só um espaço entre os grupos (a linha do 1º título continua para o botão)
    auto* lab = qobject_cast<QLabel*>(l);
    if (!lab) continue;
    if (!lab->property("full").isValid()) lab->setProperty("full", lab->text());
    lab->setText(c ? QString() : lab->property("full").toString());
    lab->setFixedHeight(c ? 8 : QWIDGETSIZE_MAX);
    lab->setMinimumHeight(0);
  }
  if (!leftSections_.empty()) leftSections_.front()->setFixedHeight(c ? 22 : QWIDGETSIZE_MAX);
  if (leftLay_) leftLay_->setContentsMargins(c ? 7 : 10, 8, c ? 7 : 10, 10);
  collapseBtn_->setIcon(theme::icon(c ? "chevright" : "chevleft", theme::text2, 16));
  collapseBtn_->setToolTip(c ? "Expandir a barra de ferramentas (mostrar os nomes)" : "Encolher a barra de ferramentas (só ícones)");
  leftBar_->setMinimumWidth(c ? kNarrow : 180);
  leftBar_->setMaximumWidth(c ? kNarrow : 360);
  if (sz.size() == 3 && was != c) {
    int total = sz[0] + sz[1] + sz[2];
    sz[0] = c ? kNarrow : expandedW;
    sz[1] = std::max(200, total - sz[0] - sz[2]);
    mainSplit_->setSizes(sz);
  }
  mainSplit_->handle(1)->setEnabled(!c);
  mainSplit_->handle(1)->setToolTip(c ? "Barra encolhida — clique na seta para expandir" : "Arraste para mudar a largura do painel (duplo clique: largura padrão)");
  leftBar_->updateGeometry();
  if (save) QSettings().setValue("ui/leftCollapsed", c);
}

void MainWindow::restoreLeftState() { setLeftCollapsed(QSettings().value("ui/leftCollapsed", false).toBool(), false); }

void MainWindow::resetPanelWidth(int which) {
  if (which == 0 && leftCollapsed_) setLeftCollapsed(false);
  auto sz = mainSplit_->sizes();
  if (sz.size() != 3) return;
  int def = which == 0 ? 212 : 344;
  int total = sz[0] + sz[1] + sz[2];
  sz[which] = def;
  sz[1] = total - sz[0] - sz[2];
  mainSplit_->setSizes(sz);
  QSettings st;
  st.setValue(which == 0 ? "ui/leftPanelWidth" : "ui/rightPanelWidth", def);
}

void MainWindow::keyPressEvent(QKeyEvent* e) {
  // modo de edição: as teclas (G, E, K, M, J, L, 1-3…) são dele mesmo com o foco no painel
  if (tool_ && tool_ == toolByKey("edit") && !busy_ && tool_->key(e)) { vp_->update(); return; }
  if (e->modifiers() == Qt::NoModifier || e->modifiers() == Qt::KeypadModifier) {
    for (Tool* t : tools_)
      if (!t->shortcut().isEmpty() && QKeySequence(t->shortcut())[0].keyboardModifiers() == Qt::NoModifier &&
          QKeySequence(t->shortcut())[0].key() != Qt::Key_Tab && e->key() == QKeySequence(t->shortcut())[0].key()) {
        setTool(t->key());
        return;
      }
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
  int origId = doc_->part(i)->id;
  // as novas peças ficam no lugar da original (mesma pasta e posição na lista de camadas)
  std::vector<int> made;
  int after = origId;
  for (size_t k = 0; k < parts.size(); ++k) {
    if (parts[k].first.empty()) continue;
    int idx = doc_->addPartAfter(std::move(parts[k].first), parts[k].second, after);
    if (made.empty()) doc_->setColor(idx, c0);
    after = doc_->part(idx)->id;
    made.push_back(after);
  }
  doc_->removePart(doc_->indexOf(origId));
  std::vector<int> ns;
  for (int id : made) ns.push_back(doc_->indexOf(id));
  doc_->selectOnly(ns);
}

// ------------------------------------------------------------------ arquivos
void MainWindow::openFiles(const QStringList& all) {
  if (all.isEmpty()) return;
  if (!leaveSession()) return;
  QStringList files;
  QString proj;
  for (const QString& f : all) {
    if (f.endsWith(".fractomi", Qt::CaseInsensitive)) { if (proj.isEmpty()) proj = f; }
    else files << f;
  }
  if (!proj.isEmpty() && !openProject(proj)) return;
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
    bool wasEmpty = doc_->count() == 0 && projectPath_.isEmpty();
    doc_->begin("Exemplo");
    int i = doc_->addPart(std::move(m), "Boneco de exemplo");
    doc_->select(i);
    if (wasEmpty) doc_->setModified(false);  // só o exemplo: nada a salvar ainda
    vp_->frame(false);
    toast("Exemplo carregado. Experimente o Corte por plano (P) ou o Contorno na superfície (L).", 0);
  });
}

bool MainWindow::exportTo(const QString& path, io::Format f, bool selectedOnly, bool separate, int resMode, double resValue, bool sync) {
  if (separate) {  // um arquivo por peça numa pasta (mesmos nomes seguros do lote, sem subpastas)
    BatchResult r = exportBatch(path, f, selectedOnly ? Scope::Selected : Scope::Visible, false, false, resMode, resValue, sync);
    return !sync || (r.errors.isEmpty() && r.written > 0);
  }
  std::vector<std::pair<MeshPtr, QString>> src;
  for (int i = 0; i < doc_->count(); ++i) {
    const Part* p = doc_->part(i);
    if (selectedOnly ? !doc_->isSelected(i) : !p->visible) continue;
    src.push_back({p->mesh, p->name});
  }
  if (src.empty()) { toast("Nada para exportar", 2); return false; }
  auto work = [src, f, resMode, resValue, path]() -> QString {
    std::vector<io::Part> parts;
    for (auto& [m, n] : src) {
      Mesh mm;
      if (resMode == 1) mm = refineUniform(*m, float(resValue), 30000000);
      else if (resMode == 2) { mm = *m; for (int k = 0; k < int(resValue); ++k) mm = subdivide(mm, true, 40); }
      else mm = *m;
      parts.push_back({n.toStdString(), std::move(mm)});
    }
    size_t tris = 0;
    std::string bytes, err;
    if (!io::exportBytes(parts, f, bytes, &err)) return "ERRO: " + QString::fromStdString(err);
    QFile q(path);
    if (!q.open(QIODevice::WriteOnly) || q.write(bytes.data(), qint64(bytes.size())) != qint64(bytes.size()))
      return "ERRO: não foi possível gravar o arquivo (" + q.errorString() + ")";
    for (auto& p : parts) tris += p.mesh.triCount();
    return QString("1 arquivo, %1 triângulos").arg(QLocale().toString(qulonglong(tris)));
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

std::vector<MainWindow::BatchFile> MainWindow::planBatch(Scope scope, bool subfolders, const QString& ext, const QString& dir, bool keepExisting) const {
  std::vector<BatchFile> out;
  std::map<QString, std::set<std::string>> used;  // por subpasta: nomes já usados (sem diferenciar maiúsculas)
  auto usedIn = [&](const QString& rel) -> std::set<std::string>& {
    auto it = used.find(rel);
    if (it != used.end()) return it->second;
    auto& u = used[rel];
    if (keepExisting && !dir.isEmpty()) {  // arquivos que já existem na pasta não são sobrescritos
      QDir d(rel.isEmpty() ? dir : dir + "/" + rel);
      for (auto& e : d.entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) u.insert(names::lowerAscii(e.toStdString()));
    }
    return u;
  };
  // subpastas: pastas que já existem são reaproveitadas (os arquivos dentro delas é que recebem sufixo);
  // só um arquivo comum com o mesmo nome, ou outra pasta irmã do projeto, força um sufixo
  std::map<QString, std::set<std::string>> usedDirs;
  auto dirsIn = [&](const QString& rel) -> std::set<std::string>& {
    auto it = usedDirs.find(rel);
    if (it != usedDirs.end()) return it->second;
    auto& u = usedDirs[rel];
    if (!dir.isEmpty()) {
      QDir d(rel.isEmpty() ? dir : dir + "/" + rel);
      for (auto& e : d.entryList(QDir::Files | QDir::NoDotAndDotDot)) u.insert(names::lowerAscii(e.toStdString()));
    }
    return u;
  };
  // pasta da camada → subpasta sanitizada (nomes repetidos entre irmãs recebem sufixo)
  std::map<int, QString> folderDir;
  std::function<QString(int)> dirOf = [&](int fid) -> QString {
    if (!subfolders || !fid) return QString();
    auto it = folderDir.find(fid);
    if (it != folderDir.end()) return it->second;
    const Folder* f = doc_->folder(fid);
    if (!f) return QString();
    QString parent = dirOf(f->parent);
    std::string safe = names::sanitize(f->name.toStdString(), "Pasta");
    QString nm = QString::fromStdString(names::uniqueName(safe, "", dirsIn(parent)));
    QString rel = parent.isEmpty() ? nm : parent + "/" + nm;
    folderDir[fid] = rel;
    return rel;
  };
  if (subfolders) for (auto& e : doc_->layout()) if (e.ref.folder) dirOf(e.ref.id);  // pastas na ordem da árvore
  for (int i = 0; i < doc_->count(); ++i) {
    const Part* p = doc_->part(i);
    if (scope == Scope::Visible && !p->visible) continue;
    if (scope == Scope::Selected && !doc_->isSelected(i)) continue;
    BatchFile b;
    b.mesh = p->mesh;
    b.layer = p->name;
    b.relDir = dirOf(p->folder);
    std::string safe = names::sanitize(p->name.toStdString(), "peca");
    b.fileName = QString::fromStdString(names::uniqueName(safe, ext.toStdString(), usedIn(b.relDir)));
    out.push_back(std::move(b));
  }
  return out;
}

MainWindow::BatchResult MainWindow::exportBatch(const QString& dir, io::Format f, Scope scope, bool subfolders, bool keepExisting, int resMode,
                                                 double resValue, bool sync) {
  auto plan = planBatch(scope, subfolders, io::formatExt(f), dir, keepExisting);
  BatchResult empty;
  empty.dir = dir;
  if (plan.empty()) { toast("Nenhuma camada para exportar com essa opção", 2); empty.errors << "nenhuma camada"; return empty; }
  auto work = [plan, dir, f, resMode, resValue]() -> BatchResult {
    BatchResult r;
    r.dir = dir;
    if (!QDir().mkpath(dir)) { r.errors << dir + ": não foi possível criar a pasta"; return r; }
    for (auto& b : plan) {
      QString rel = b.relDir.isEmpty() ? b.fileName : b.relDir + "/" + b.fileName;
      QString target = dir + "/" + rel;
      if (!b.relDir.isEmpty() && !QDir().mkpath(dir + "/" + b.relDir)) { r.errors << rel + ": não foi possível criar a pasta"; continue; }
      Mesh mm;
      if (resMode == 1) mm = refineUniform(*b.mesh, float(resValue), 30000000);
      else if (resMode == 2) { mm = *b.mesh; for (int k = 0; k < int(resValue); ++k) mm = subdivide(mm, true, 40); }
      else mm = *b.mesh;
      std::string bytes, err;
      size_t tris = mm.triCount();
      if (!io::exportBytes({{b.layer.toStdString(), std::move(mm)}}, f, bytes, &err)) { r.errors << rel + ": " + QString::fromStdString(err); continue; }
      QFile q(target);
      if (!q.open(QIODevice::WriteOnly) || q.write(bytes.data(), qint64(bytes.size())) != qint64(bytes.size())) {
        r.errors << rel + ": " + q.errorString();
        continue;
      }
      r.written++;
      r.tris += tris;
      r.files << rel;
      QString plain = b.layer + "." + io::formatExt(f);
      if (b.fileName != plain) r.renamed << QString("“%1” → %2").arg(b.layer, b.fileName);
    }
    return r;
  };
  if (sync) return work();
  run<BatchResult>("Exportando em lote", work, [this](BatchResult& r, double secs) { showBatchReport(r, secs); });
  return empty;
}

void MainWindow::showBatchReport(const BatchResult& r, double secs) {
  if (r.errors.isEmpty()) toast(QString("Exportado ✓ %1 arquivo(s), %2 triângulos (%3 s)").arg(r.written).arg(QLocale().toString(qulonglong(r.tris))).arg(secs, 0, 'f', 1), 1);
  else toast(QString("Exportação em lote: %1 arquivo(s) gravado(s), %2 erro(s)").arg(r.written).arg(r.errors.size()), 3);
  if (qApp->property("autotest").toBool()) return;
  QMessageBox box(this);
  box.setWindowTitle("Exportação em lote");
  box.setIcon(r.errors.isEmpty() ? QMessageBox::Information : QMessageBox::Warning);
  box.setText(QString("<b>%1 arquivo(s) exportado(s)</b>%2<br>em <i>%3</i>")
                  .arg(r.written)
                  .arg(r.errors.isEmpty() ? QString() : QString(" · <span style='color:#ff5d6c'>%1 erro(s)</span>").arg(r.errors.size()))
                  .arg(QDir::toNativeSeparators(r.dir).toHtmlEscaped()));
  QString info;
  if (!r.renamed.isEmpty()) info = QString("%1 nome(s) ajustado(s) para valer como nome de arquivo.").arg(r.renamed.size());
  box.setInformativeText(info);
  QStringList det;
  if (!r.errors.isEmpty()) det << "ERROS:" << r.errors << "";
  det << "ARQUIVOS:" << r.files;
  if (!r.renamed.isEmpty()) det << "" << "NOMES AJUSTADOS:" << r.renamed;
  box.setDetailedText(det.join("\n"));
  auto* open = box.addButton("Abrir pasta", QMessageBox::ActionRole);
  box.addButton(QMessageBox::Ok);
  box.exec();
  if (box.clickedButton() == open) QDesktopServices::openUrl(QUrl::fromLocalFile(r.dir));
}

void MainWindow::exportDialog(bool batch) {
  if (doc_->count() == 0) { toast("Abra ou crie um modelo antes de exportar", 2); return; }
  QDialog d(this);
  d.setWindowTitle("Exportar");
  d.setMinimumWidth(500);
  auto* v = new QVBoxLayout(&d);
  v->setContentsMargins(18, 16, 18, 16);
  v->setSpacing(10);
  auto* t = new QLabel("Exportar peças");
  t->setObjectName("title");
  v->addWidget(t);
  auto* mode = new Segmented({"Arquivo único / seleção", "Em lote — um arquivo por camada"}, {"export", "files"});
  mode->setObjectName("exportMode");
  mode->setIndex(batch ? 1 : 0);
  v->addWidget(mode);
  auto* fmt = new QComboBox;
  fmt->addItems({"STL binário (recomendado para fatiadores)", "STL ASCII (texto)", "OBJ", "PLY binário", "3MF (mm, várias peças)", "GLB (glTF binário)"});
  v->addWidget(mutedLabel("Formato"));
  v->addWidget(fmt);
  // --- arquivo único (como antes)
  auto* single = new QWidget;
  auto* sv = new QVBoxLayout(single);
  sv->setContentsMargins(0, 0, 0, 0);
  sv->setSpacing(8);
  auto* scope = new Segmented({"Peças visíveis", "Só selecionadas"});
  scope->setIndex(doc_->selection().empty() ? 0 : 1);
  sv->addWidget(mutedLabel("O que exportar"));
  sv->addWidget(scope);
  auto* sep = new Toggle("Um arquivo por peça", false);
  sv->addWidget(sep);
  v->addWidget(single);
  // --- lote
  auto* bw = new QWidget;
  bw->setObjectName("batchBox");
  auto* bl = new QVBoxLayout(bw);
  bl->setContentsMargins(0, 0, 0, 0);
  bl->setSpacing(8);
  auto* bscope = new Segmented({"Todas as camadas", "Só visíveis", "Só selecionadas"});
  bscope->setObjectName("batchScope");
  bl->addWidget(mutedLabel("Camadas"));
  bl->addWidget(bscope);
  auto* subf = new Toggle("Pastas das camadas viram subpastas", true);
  subf->setObjectName("batchSubfolders");
  subf->setToolTip("A estrutura de pastas do painel Camadas é recriada no disco");
  bl->addWidget(subf);
  auto* keep = new Toggle("Não sobrescrever arquivos existentes (renomeia)", false);
  keep->setObjectName("batchKeep");
  bl->addWidget(keep);
  auto* preview = new QLabel;
  preview->setObjectName("batchPreview");
  preview->setTextFormat(Qt::RichText);
  preview->setWordWrap(true);
  preview->setStyleSheet("background:#14171c;border:1px solid #2b303a;border-radius:8px;padding:8px 10px;font-size:12px;color:#c3c9d4;");
  bl->addWidget(preview);
  v->addWidget(bw);
  // --- resolução (os dois modos)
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
  est->setWordWrap(true);
  v->addWidget(est);
  // --- saúde: peças abertas no que vai ser exportado
  auto* healthBox = new QFrame;
  healthBox->setObjectName("exportHealth");
  healthBox->setStyleSheet("#exportHealth{background:#2a1418;border:1px solid #7a2a36;border-radius:8px;}");
  auto* hl = new QVBoxLayout(healthBox);
  hl->setContentsMargins(10, 8, 10, 8);
  hl->setSpacing(6);
  auto* healthMsg = new QLabel;
  healthMsg->setObjectName("exportHealthMsg");
  healthMsg->setTextFormat(Qt::RichText);
  healthMsg->setWordWrap(true);
  auto* autoClose = new Toggle("Fechar malhas abertas automaticamente antes de exportar", true);
  autoClose->setObjectName("exportAutoClose");
  hl->addWidget(healthMsg);
  hl->addWidget(autoClose);
  v->addWidget(healthBox);
  healthBox->hide();
  auto bScope = [&] { return bscope->index() == 0 ? Scope::All : bscope->index() == 1 ? Scope::Visible : Scope::Selected; };
  auto curScope = [&] { return mode->index() == 1 ? bScope() : (scope->index() == 1 ? Scope::Selected : Scope::Visible); };
  auto updEst = [&] {
    bool b = mode->index() == 1;
    single->setVisible(!b);
    bw->setVisible(b);
    size_t tris = 0;
    int nParts = 0;
    for (int i = 0; i < doc_->count(); ++i) {
      bool in = b ? (bScope() == Scope::All || (bScope() == Scope::Visible ? doc_->part(i)->visible : doc_->isSelected(i)))
                  : (scope->index() == 1 ? doc_->isSelected(i) : doc_->part(i)->visible);
      if (in) { tris += doc_->part(i)->mesh->triCount(); ++nParts; }
    }
    edge->setVisible(res->index() == 1);
    lv->setVisible(res->index() == 2);
    QString s = QString("Triângulos atuais: %1").arg(QLocale().toString(qulonglong(tris)));
    if (res->index() == 2) s += QString(" → cerca de %1").arg(QLocale().toString(qulonglong(tris * size_t(std::pow(4, lv->value())))));
    if (res->index() == 1) s += " → divide os triângulos até nenhum lado passar da aresta máxima (forma idêntica, mais detalhe para escultura/fatiamento).";
    est->setText(s);
    {
      auto open = openParts(partsInScope(curScope()));
      healthBox->setVisible(!open.empty());
      if (!open.empty()) {
        QStringList nm;
        for (int i : open) { if (nm.size() == 3) { nm << "…"; break; } nm << "“" + doc_->part(i)->name.toHtmlEscaped() + "”"; }
        bool print = fmt->currentIndex() <= 1 || fmt->currentIndex() == 4;
        healthMsg->setText(QString("<span style='color:#ff8c97;font-weight:600'>⚠ %1 peça(s) com malha aberta:</span> %2.<br>"
                                   "<span style='color:#d9b6bb'>%3</span>")
                               .arg(open.size()).arg(nm.join(", "))
                               .arg(print ? "Fatiadores podem recusar ou imprimir com falhas."
                                          : "Este formato aceita malha aberta; para imprimir, feche."));
      }
    }
    if (b) {
      auto plan = planBatch(bScope(), subf->isChecked(), io::formatExt(io::Format(fmt->currentIndex())));
      std::set<QString> dirs;
      for (auto& p : plan) if (!p.relDir.isEmpty()) dirs.insert(p.relDir);
      QString html = QString("<b>%1 arquivo(s)</b>%2 — nomes iguais aos das camadas, ajustados para valer no Windows:<br>")
                         .arg(plan.size())
                         .arg(dirs.empty() ? QString() : QString(" em %1 subpasta(s)").arg(dirs.size()));
      int shown = 0;
      for (auto& p : plan) {
        if (++shown > 7) { html += QString("<span style='color:#6b7383'>… e mais %1</span>").arg(plan.size() - 7); break; }
        QString rel = (p.relDir.isEmpty() ? QString() : p.relDir + "/") + p.fileName;
        html += "<span style='color:#8f9dff'>▸</span> " + rel.toHtmlEscaped() + "<br>";
      }
      if (plan.empty()) html = "<span style='color:#ffb04a'>Nenhuma camada com essa opção.</span>";
      preview->setText(html);
    }
    d.adjustSize();
  };
  connect(mode, &Segmented::changed, &d, updEst);
  connect(scope, &Segmented::changed, &d, updEst);
  connect(bscope, &Segmented::changed, &d, updEst);
  connect(subf, &Toggle::toggled, &d, updEst);
  connect(fmt, &QComboBox::currentIndexChanged, &d, updEst);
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
  if (healthBox->isVisible() && autoClose->isChecked() && autoCloseParts(partsInScope(curScope())) > 0) {
    if (QMessageBox::question(this, "Exportar", "Algumas peças continuam abertas mesmo após o fechamento automático.\nExportar assim mesmo?") != QMessageBox::Yes)
      return;
  }
  QString ext = io::formatExt(f);
  double rv = res->index() == 1 ? edge->value() : lv->value();
  if (mode->index() == 1) {
    QString dir = QFileDialog::getExistingDirectory(this, "Pasta para a exportação em lote", lastDir_);
    if (dir.isEmpty()) return;
    lastDir_ = dir;
    saveSettings();
    exportBatch(dir, f, bScope(), subf->isChecked(), keep->isChecked(), res->index(), rv, false);
    return;
  }
  QString path;
  if (sep->isChecked()) {
    path = QFileDialog::getExistingDirectory(this, "Pasta para os arquivos", lastDir_);
  } else {
    QString base = QString::fromStdString(names::sanitize((doc_->activePart() ? doc_->activePart()->name : QString("modelo")).toStdString(), "modelo"));
    path = QFileDialog::getSaveFileName(this, "Salvar como", lastDir_ + "/" + base + "." + ext, QString("*.%1").arg(ext));
    if (!path.isEmpty() && !path.endsWith("." + ext, Qt::CaseInsensitive)) path += "." + ext;
  }
  if (path.isEmpty()) return;
  lastDir_ = sep->isChecked() ? path : QFileInfo(path).absolutePath();
  saveSettings();
  exportTo(path, f, scope->index() == 1, sep->isChecked(), res->index(), rv, false);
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
  if (busy_ && !qApp->property("autotest").toBool()) {
    toast("Aguarde terminar “" + busyLabel_ + "” antes de sair", 2);
    e->ignore();
    return;
  }
  if (!leaveSession()) { e->ignore(); return; }
  if (!confirmDiscard("sair")) { e->ignore(); return; }
  e->accept();
}

void MainWindow::loadSettings() {
  QSettings s;
  lastDir_ = s.value("lastDir", QDir::homePath()).toString();
  recent_ = s.value("recentProjects").toStringList();
  rebuildRecentMenu();
  int nav = s.value("nav", 0).toInt();
  navCombo_->setCurrentIndex(std::clamp(nav, 0, 3));
  vp_->preset = NavPreset(navCombo_->currentIndex());
  vp_->inertia = s.value("inertia", true).toBool();
  vp_->orbitAroundCursor = s.value("orbitCursor", true).toBool();
  vp_->showGrid = s.value("view/grid", true).toBool();
  vp_->neonBackground = s.value("view/neonBg", true).toBool();
  setEffects(s.value("fx/enabled", true).toBool(), s.value("fx/reduced", false).toBool());
}
void MainWindow::saveSettings() {
  QSettings s;
  s.setValue("lastDir", lastDir_);
  s.setValue("nav", navCombo_->currentIndex());
  s.setValue("inertia", vp_->inertia);
  s.setValue("orbitCursor", vp_->orbitAroundCursor);
  s.setValue("view/grid", vp_->showGrid);
  s.setValue("view/neonBg", vp_->neonBackground);
  s.setValue("fx/enabled", neon::Fx::I().enabled());
  s.setValue("fx/reduced", neon::Fx::I().reduced());
}

void MainWindow::setEffects(bool enabled, bool reduced) {
  bool restyle = enabled != neon::Fx::I().enabled() || qApp->property("fxStyled").isNull();
  neon::Fx::I().setEnabled(enabled);
  neon::Fx::I().setReduced(reduced);
  if (restyle) {
    qApp->setStyleSheet(theme::styleSheet(enabled));
    qApp->setProperty("fxStyled", true);
  }
  if (toolHalo_) toolHalo_->setVisible(enabled);
  if (hoverHalo_) hoverHalo_->setVisible(enabled);
  update();
  saveSettings();
}
void MainWindow::setNeonBackground(bool on) {
  vp_->neonBackground = on;
  vp_->update();
  saveSettings();
}
void MainWindow::showPrefs() {
  PrefsDialog d(this);
  d.exec();
}
void MainWindow::showAbout() {
  AboutDialog d(this);
  d.exec();
}

void MainWindow::showHelp(const QString& section) {
  if (!help_) help_ = new HelpWindow(this);
  if (!section.isEmpty()) help_->showSection(section);
  else if (tool_) {  // abre na seção da ferramenta ativa
    static const std::map<QString, QString> M = {{"plane", "plane"}, {"circle", "circle"}, {"contour", "contour"}, {"brush", "brush"},
                                                 {"connector", "connectors"}, {"boolean", "boolean"}, {"sculpt", "sculpt"},
                                                 {"mesh", "mesh"}, {"check", "check"}, {"measure", "measure"}};
    auto it = M.find(tool_->key());
    if (it != M.end() && !help_->isVisible()) help_->showSection(it->second);
  }
  help_->show();
  help_->raise();
  help_->activateWindow();
}
