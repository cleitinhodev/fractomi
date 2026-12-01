// Janelas: Ajuda (tutorial), Preferências e Apoie/Sobre
#include <QApplication>
#include <QDesktopServices>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>
#include "Help.h"
#include "MainWindow.h"
#include "Neon.h"
#include "Theme.h"
#include "Viewport.h"
#include "Widgets.h"

const char* AboutDialog::kSite = "https://www.bugzinho.com/";
const char* AboutDialog::kDonate = "https://www.bugzinho.com/donate";
const char* AboutDialog::kProject = "https://github.com/cleitinhodev/fractomi";

static const char* kHelpCss = R"(
h1{color:#ffffff;font-size:22px;margin:2px 0 10px 0}
h3{color:#9db8ff;font-size:15px;margin:16px 0 6px 0}
p,li,td{color:#c9cfda;font-size:13.5px;line-height:150%}
li{margin-bottom:3px}
a{color:#8fb0ff}
.k{color:#ffffff;background:#2a2f3a;border:1px solid #3a4150;padding:1px 6px;font-family:monospace}
.key{color:#ffffff;background:#3b2d6b;font-size:14px;padding:1px 8px}
.cap{color:#8d95a5;font-size:12px}
.img{margin:8px 0 12px 0}
table.grid{border-collapse:collapse;margin:4px 0 8px 0}
table.grid td, table.grid th{border:1px solid #2b303a;padding:5px 10px}
table.grid th{background:#21252d;color:#e6e8ee;text-align:left}
table.tip{background:#16233f;border:1px solid #2a4a8f;margin:10px 0}
table.tip td{padding:8px 12px;color:#cfe0ff}
table.warn{background:#3a2a12;border:1px solid #8a6420;margin:10px 0}
table.warn td{padding:8px 12px;color:#ffe2b0}
)";

static QString plainOf(const QString& html) {
  QTextDocument d;
  d.setHtml(html);
  return d.toPlainText();
}

// ------------------------------------------------------------------ Ajuda
HelpWindow::HelpWindow(QWidget* parent) : QDialog(parent) {
  setWindowTitle("Ajuda e tutorial — Fractomi");
  setWindowFlag(Qt::WindowMaximizeButtonHint);
  setWindowIcon(theme::appIcon());
  resize(1120, 760);
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(0);
  auto* side = new QWidget;
  side->setObjectName("leftbar");
  side->setFixedWidth(270);
  auto* sv = new QVBoxLayout(side);
  sv->setContentsMargins(12, 14, 10, 12);
  sv->setSpacing(8);
  auto* head = new QHBoxLayout;
  auto* logo = new QLabel;
  logo->setPixmap(theme::appIcon().pixmap(30, 30));
  head->addWidget(logo);
  auto* t = new neon::Title("Tutorial", nullptr, 20);
  head->addWidget(t);
  head->addStretch();
  sv->addLayout(head);
  find_ = new QLineEdit;
  find_->setPlaceholderText("Buscar na ajuda…  (ex.: folga, G R S)");
  find_->setClearButtonEnabled(true);
  find_->addAction(theme::icon("search", theme::text2, 16), QLineEdit::LeadingPosition);
  sv->addWidget(find_);
  count_ = new QLabel;
  count_->setProperty("muted", true);
  count_->hide();
  sv->addWidget(count_);
  list_ = new QListWidget;
  list_->setIconSize(QSize(18, 18));
  list_->setStyleSheet("QListWidget::item{padding:6px 6px;}");
  for (auto& s : helpSections()) {
    auto* it = new QListWidgetItem(theme::icon(s.icon, theme::text2, 18), s.title);
    it->setData(Qt::UserRole, QString(s.id));
    list_->addItem(it);
    plain_.push_back(plainOf(s.html));
  }
  sv->addWidget(list_, 1);
  auto* ver = new QLabel(QString("Fractomi %1 · F1 abre esta janela").arg(FRACTOMI_VERSION));
  ver->setProperty("muted", true);
  sv->addWidget(ver);
  h->addWidget(side);

  auto* right = new QWidget;
  auto* rv = new QVBoxLayout(right);
  rv->setContentsMargins(0, 0, 0, 0);
  rv->setSpacing(0);
  auto* line = new neon::Line;
  rv->addWidget(line);
  view_ = new QTextBrowser;
  view_->setOpenLinks(false);
  view_->document()->setDefaultStyleSheet(kHelpCss);
  view_->document()->setDocumentMargin(26);
  connect(view_, &QTextBrowser::anchorClicked, this, [](const QUrl& u) { QDesktopServices::openUrl(u); });
  rv->addWidget(view_, 1);
  auto* bottom = new QHBoxLayout;
  bottom->setContentsMargins(16, 8, 16, 12);
  auto* prev = makeButton("Anterior");
  auto* next = makeButton("Próximo");
  auto* close = makeButton("Fechar", "", "primary");
  bottom->addWidget(prev);
  bottom->addWidget(next);
  bottom->addStretch();
  bottom->addWidget(close);
  rv->addLayout(bottom);
  h->addWidget(right, 1);

  connect(list_, &QListWidget::currentRowChanged, this, [this](int r) {
    if (r < 0) return;
    view_->setHtml(helpSections()[r].html);
    view_->verticalScrollBar()->setValue(0);
    highlight();
  });
  auto step = [this](int d) {
    int r = list_->currentRow();
    for (int k = r + d; k >= 0 && k < list_->count(); k += d)
      if (!list_->item(k)->isHidden()) { list_->setCurrentRow(k); return; }
  };
  connect(prev, &QPushButton::clicked, this, [step] { step(-1); });
  connect(next, &QPushButton::clicked, this, [step] { step(1); });
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  connect(find_, &QLineEdit::textChanged, this, [this](const QString& q) { search(q); });
  connect(find_, &QLineEdit::returnPressed, this, [this] {
    if (!view_->find(find_->text().trimmed())) {  // volta ao início
      view_->moveCursor(QTextCursor::Start);
      view_->find(find_->text().trimmed());
    }
  });
  list_->setCurrentRow(0);
}

int HelpWindow::sectionCount() const { return list_->count(); }

int HelpWindow::search(const QString& q0) {
  QString q = q0.trimmed();
  int n = 0, first = -1;
  for (int i = 0; i < list_->count(); ++i) {
    bool hit = q.isEmpty() || plain_[i].contains(q, Qt::CaseInsensitive) ||
               list_->item(i)->text().contains(q, Qt::CaseInsensitive);
    list_->item(i)->setHidden(!hit);
    if (hit) { ++n; if (first < 0) first = i; }
  }
  count_->setVisible(!q.isEmpty());
  count_->setText(n ? QString("%1 seção(ões) com “%2” · Enter = próxima ocorrência").arg(n).arg(q) : QString("Nada encontrado para “%1”").arg(q));
  if (first >= 0 && (list_->currentRow() < 0 || list_->item(list_->currentRow())->isHidden())) list_->setCurrentRow(first);
  else highlight();
  return n;
}

void HelpWindow::highlight() {
  QString q = find_->text().trimmed();
  QList<QTextEdit::ExtraSelection> sel;
  if (!q.isEmpty()) {
    QTextCursor c(view_->document());
    QTextCharFormat f;
    f.setBackground(QColor(176, 77, 255, 110));
    f.setForeground(Qt::white);
    while (!(c = view_->document()->find(q, c)).isNull()) sel.push_back({c, f});
    if (!sel.isEmpty()) {
      view_->setTextCursor(sel.first().cursor);
      view_->ensureCursorVisible();
    }
  }
  view_->setExtraSelections(sel);
}

void HelpWindow::showSection(const QString& id) {
  for (int i = 0; i < list_->count(); ++i)
    if (list_->item(i)->data(Qt::UserRole).toString() == id) { list_->item(i)->setHidden(false); list_->setCurrentRow(i); }
}

// ------------------------------------------------------------------ Preferências
PrefsDialog::PrefsDialog(MainWindow* mw) : QDialog(mw) {
  setWindowTitle("Preferências — Fractomi");
  setWindowIcon(theme::appIcon());
  setMinimumWidth(460);
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(18, 16, 18, 16);
  v->setSpacing(12);
  auto* head = new QHBoxLayout;
  auto* ic = new QLabel;
  ic->setPixmap(theme::pixmap("settings", theme::accent, 22));
  head->addWidget(ic);
  auto* tl = new QLabel("Preferências");
  tl->setStyleSheet("font-size:17px;font-weight:700;");
  head->addWidget(tl);
  head->addStretch();
  v->addLayout(head);

  auto* c1 = new Card("Aparência", "sparkles");
  auto* fx = new Toggle("Efeitos neon e animações", neon::Fx::I().enabled());
  fx->setToolTip("Gradientes, brilhos e animações nas cores do ícone. Desligado: visual simples e nenhuma animação rodando.");
  auto* red = new Toggle("Reduzir animações (brilho sem movimento)", neon::Fx::I().reduced());
  auto* bg = new Toggle("Fundo gradiente neon na vista 3D", mw->viewport()->neonBackground);
  c1->body()->addWidget(fx);
  c1->body()->addWidget(red);
  c1->body()->addWidget(bg);
  c1->body()->addWidget(mutedLabel("Em computadores mais fracos, desligue os efeitos: com eles desligados nenhum temporizador de animação fica ativo."));
  red->setEnabled(fx->isChecked());
  connect(fx, &Toggle::toggled, this, [mw, red](bool b) { mw->setEffects(b, neon::Fx::I().reduced()); red->setEnabled(b); });
  connect(red, &Toggle::toggled, this, [mw](bool b) { mw->setEffects(neon::Fx::I().enabled(), b); });
  connect(bg, &Toggle::toggled, this, [mw](bool b) { mw->setNeonBackground(b); });
  v->addWidget(c1);

  auto* c2 = new Card("Vista 3D", "solid");
  auto* in = new Toggle("Inércia ao girar", mw->viewport()->inertia);
  auto* piv = new Toggle("Girar em torno do ponto sob o cursor", mw->viewport()->orbitAroundCursor);
  auto* grid = new Toggle("Mostrar grade", mw->viewport()->showGrid);
  c2->body()->addWidget(in);
  c2->body()->addWidget(piv);
  c2->body()->addWidget(grid);
  connect(in, &Toggle::toggled, this, [mw](bool b) { mw->viewport()->inertia = b; mw->saveSettings(); });
  connect(piv, &Toggle::toggled, this, [mw](bool b) { mw->viewport()->orbitAroundCursor = b; mw->saveSettings(); });
  connect(grid, &Toggle::toggled, this, [mw](bool b) { mw->viewport()->showGrid = b; mw->viewport()->update(); mw->saveSettings(); });
  auto* row = new QHBoxLayout;
  auto* ortho = makeButton("Perspectiva / ortográfica (5)");
  auto* gl = makeButton("Informações do OpenGL");
  connect(ortho, &QPushButton::clicked, this, [mw] { mw->viewport()->toggleOrtho(); });
  connect(gl, &QPushButton::clicked, this, [this, mw] { QMessageBox::information(this, "OpenGL", mw->viewport()->glInfo()); });
  row->addWidget(ortho);
  row->addWidget(gl);
  c2->body()->addLayout(row);
  v->addWidget(c2);

  auto* hb = new QHBoxLayout;
  auto* reset = makeButton("Restaurar padrões");
  auto* ok = makeButton("Fechar", "", "primary");
  hb->addWidget(reset);
  hb->addStretch();
  hb->addWidget(ok);
  v->addLayout(hb);
  connect(ok, &QPushButton::clicked, this, &QDialog::accept);
  connect(reset, &QPushButton::clicked, this, [=] {
    fx->setChecked(true);
    red->setChecked(false);
    bg->setChecked(true);
    in->setChecked(true);
    piv->setChecked(true);
    grid->setChecked(true);
  });
}

// ------------------------------------------------------------------ Apoie / Sobre
AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
  setWindowTitle("Apoie o Fractomi ♥");
  setWindowIcon(theme::appIcon());
  setFixedWidth(460);
  setObjectName("about");
  setStyleSheet("QDialog#about{background:qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #121a33, stop:0.55 #15131f, stop:1 #24123a);}");
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(26, 18, 26, 22);
  v->setSpacing(8);
  auto* logo = new neon::Logo(230);
  v->addWidget(logo, 0, Qt::AlignHCenter);
  auto* name = new neon::Title("Fractomi", nullptr, 36);
  v->addWidget(name, 0, Qt::AlignHCenter);
  auto* ver = new QLabel(QString("Versão %1").arg(FRACTOMI_VERSION));
  ver->setAlignment(Qt::AlignCenter);
  ver->setStyleSheet("color:#aab3c5;font-size:13px;");
  v->addWidget(ver);
  auto* desc = new QLabel("Corte, encaixes e preparo de modelos 3D para impressão.\n"
                          "Gratuito — se ele te ajudou, considere apoiar ♥");
  desc->setAlignment(Qt::AlignCenter);
  desc->setWordWrap(true);
  desc->setStyleSheet("color:#c9cfda;font-size:13px;");
  v->addSpacing(4);
  v->addWidget(desc);
  v->addSpacing(10);
  auto link = [&](const QString& text, const QString& icon, const char* url, bool primary) {
    auto* b = makeButton(text, icon, primary ? "primary" : "");
    b->setMinimumHeight(40);
    b->setToolTip(url);
    b->setObjectName(primary ? "primary" : "link");
    if (!primary) b->setStyleSheet("QPushButton#link{background:rgba(255,255,255,0.05);border:1px solid rgba(160,130,255,0.45);border-radius:10px;font-size:13.5px;}"
                                   "QPushButton#link:hover{background:rgba(120,100,255,0.16);border-color:#c78bff;}");
    else b->setStyleSheet("QPushButton{border-radius:10px;font-size:14px;}");
    connect(b, &QPushButton::clicked, this, [url] { QDesktopServices::openUrl(QUrl(url)); });
    v->addWidget(b);
    return b;
  };
  link("  Doar — apoiar o projeto", "heart", kDonate, true);
  link("  Site — bugzinho.com", "globe", kSite, false);
  link("  Projeto no GitHub — cleitinhodev/fractomi", "github", kProject, false);
  v->addSpacing(12);
  auto* dev = new QLabel("Desenvolvido por: <b style='color:#ffffff'>CleitinhoDEV</b>");
  dev->setAlignment(Qt::AlignCenter);
  dev->setStyleSheet("color:#c9cfda;font-size:13.5px;");
  v->addWidget(dev);
  auto* lic = new QLabel("Feito com Qt 6, Manifold, GLM, miniz e ufbx — licenças na pasta LICENSES.");
  lic->setAlignment(Qt::AlignCenter);
  lic->setWordWrap(true);
  lic->setStyleSheet("color:#7f8899;font-size:11.5px;");
  v->addWidget(lic);
}
