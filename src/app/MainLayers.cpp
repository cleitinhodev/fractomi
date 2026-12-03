// Painel de camadas (árvore): peças e pastas, arrastar e soltar, visibilidade, bloqueio,
// renomear, recolher e menu de contexto — estilo Blender/Photoshop.
#include <QColorDialog>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QScrollBar>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>
#include "Layers.h"
#include "MainWindow.h"
#include "Theme.h"
#include "Tools.h"
#include "Viewport.h"

using namespace r3d;

// ------------------------------------------------------------------ árvore
LayerTree::LayerTree(QWidget* parent) : QTreeWidget(parent) {
  setHeaderHidden(true);
  setColumnCount(1);
  setIndentation(16);
  setRootIsDecorated(true);
  setUniformRowHeights(false);
  setSelectionMode(QAbstractItemView::ExtendedSelection);
  setDragEnabled(true);
  setAcceptDrops(true);
  setDropIndicatorShown(true);
  setDragDropMode(QAbstractItemView::InternalMove);
  setDefaultDropAction(Qt::MoveAction);
  setContextMenuPolicy(Qt::CustomContextMenu);
  setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  setAnimated(false);
  setExpandsOnDoubleClick(false);  // duplo clique = renomear
  setAutoScroll(true);
  invisibleRootItem()->setFlags(invisibleRootItem()->flags() | Qt::ItemIsDropEnabled);
}
QTreeWidgetItem* LayerTree::findItem(bool folder, int id) const {
  std::function<QTreeWidgetItem*(QTreeWidgetItem*)> rec = [&](QTreeWidgetItem* p) -> QTreeWidgetItem* {
    for (int i = 0; i < p->childCount(); ++i) {
      auto* c = p->child(i);
      if (isFolder(c) == folder && itemId(c) == id) return c;
      if (auto* r = rec(c)) return r;
    }
    return nullptr;
  };
  return rec(invisibleRootItem());
}
void LayerTree::dragMoveEvent(QDragMoveEvent* e) {
  if (e->source() != this) { e->ignore(); return; }  // arquivos de fora: a janela principal importa
  QTreeWidget::dragMoveEvent(e);
}
void LayerTree::dropEvent(QDropEvent* e) {
  if (e->source() != this) { e->ignore(); return; }
  QTreeWidget::dropEvent(e);
  // aplicado depois que o Qt terminou de mover os itens (fora do evento)
  QMetaObject::invokeMethod(this, [this] { emit dropped(); }, Qt::QueuedConnection);
}

// ------------------------------------------------------------------ montagem
void MainWindow::setupLayers() {
  layers_->setObjectName("layers");
  connect(layers_, &QTreeWidget::itemSelectionChanged, this, [this] { treeSelectionChanged(); });
  connect(layers_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) { renameLayer(it); });
  connect(layers_, &QTreeWidget::customContextMenuRequested, this, &MainWindow::partsMenu);
  connect(layers_, &LayerTree::dropped, this, [this] { applyTreeLayout(); });
  connect(layers_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* it) {
    if (!rebuildingList_ && LayerTree::isFolder(it)) doc_->setFolderCollapsed(LayerTree::itemId(it), false);
  });
  connect(layers_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* it) {
    if (!rebuildingList_ && LayerTree::isFolder(it)) doc_->setFolderCollapsed(LayerTree::itemId(it), true);
  });
  auto* f2 = new QShortcut(QKeySequence(Qt::Key_F2), layers_);
  f2->setContext(Qt::WidgetShortcut);
  connect(f2, &QShortcut::activated, this, [this] { renameLayer(layers_->currentItem()); });
}

QWidget* MainWindow::layerRow(const Part* p, const Folder* f) {
  auto* w = new QWidget;
  auto* h = new QHBoxLayout(w);
  h->setContentsMargins(4, 2, 4, 2);
  h->setSpacing(7);
  bool locked = p ? p->locked : f->locked;
  bool ownLocked = p ? p->ownLocked : f->ownLocked;
  bool visible = p ? p->visible : f->visible;
  bool ownVisible = p ? p->ownVisible : f->ownVisible;
  if (p) {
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
  } else {
    auto* ic = new QLabel;
    ic->setPixmap(theme::pixmap("folder", visible ? QColor("#8f9dff") : QColor("#59606e"), 17));
    ic->setAttribute(Qt::WA_TransparentForMouseEvents);
    h->addWidget(ic);
  }
  auto* tv = new QVBoxLayout;
  tv->setSpacing(0);
  auto* nm = new QLabel(p ? p->name : f->name);
  QString nameCss = !visible ? "color:#6b7383;" : (locked ? "color:#aab2c0;" : "");
  if (f) nameCss += "font-weight:600;";
  nm->setStyleSheet(nameCss);
  nm->setAttribute(Qt::WA_TransparentForMouseEvents);
  tv->addWidget(nm);
  QString st;
  if (p) {
    if (!p->report) st = "<span style='color:#6b7383'>verificando…</span>";
    else if (p->report->watertight) st = "<span style='color:#3ecf8e'>● estanque</span>";
    else st = "<span style='color:#ff5d6c'>● aberta</span>";
    st = partSummary(*p->mesh) + "  ·  " + st;
  } else {
    int n = 0;
    size_t tris = 0;
    for (auto& q : doc_->parts())
      if (doc_->folderWithin(q.folder, f->id)) { ++n; tris += q.mesh->triCount(); }
    st = QString("%1 peça(s) · %2 tri").arg(n).arg(QLocale().toString(qulonglong(tris)));
  }
  if (locked) st += "  ·  <span style='color:#ffb04a'>bloqueada</span>";
  auto* info = new QLabel(st);
  info->setTextFormat(Qt::RichText);
  info->setStyleSheet("font-size:11px;color:#9aa3b2;");
  info->setAttribute(Qt::WA_TransparentForMouseEvents);
  tv->addWidget(info);
  h->addLayout(tv, 1);
  // cadeado
  auto* lock = new QToolButton;
  lock->setObjectName("lockBtn");
  lock->setCheckable(true);
  lock->setChecked(ownLocked);
  QColor lc = ownLocked ? QColor("#ffb04a") : (locked ? QColor("#8a6a3a") : QColor("#4a5160"));
  lock->setIcon(theme::icon(locked ? "lock" : "unlock", lc, 15));
  lock->setToolTip(ownLocked ? "Desbloquear (permite selecionar e editar)"
                   : locked  ? "Bloqueada pela pasta — clique para bloquear também esta camada"
                             : "Bloquear: continua visível, mas não pode ser selecionada nem editada");
  lock->setCursor(Qt::PointingHandCursor);
  lock->setStyleSheet("QToolButton{background:transparent;border:none;padding:2px;}QToolButton:hover{background:#2a303b;border-radius:6px;}");
  // olho
  auto* eye = new QToolButton;
  eye->setObjectName("eyeBtn");
  eye->setIcon(theme::icon(ownVisible ? "eye" : "eyeoff", !ownVisible ? QColor("#59606e") : (visible ? theme::text2 : QColor("#59606e")), 16));
  eye->setToolTip(!ownVisible ? "Mostrar" : (visible ? "Esconder" : "Oculta pela pasta — clique para esconder também esta camada"));
  eye->setCursor(Qt::PointingHandCursor);
  eye->setStyleSheet("QToolButton{background:transparent;border:none;padding:2px;}QToolButton:hover{background:#2a303b;border-radius:6px;}");
  if (p) {
    int id = p->id;
    connect(lock, &QToolButton::clicked, this, [this, id] {
      int i = doc_->indexOf(id);
      if (i >= 0) doc_->setLocked(i, !doc_->part(i)->ownLocked);
    });
    connect(eye, &QToolButton::clicked, this, [this, id] {
      int i = doc_->indexOf(id);
      if (i >= 0) doc_->setVisible(i, !doc_->part(i)->ownVisible);
    });
  } else {
    int id = f->id;
    connect(lock, &QToolButton::clicked, this, [this, id] {
      if (auto* g = doc_->folder(id)) doc_->setFolderLocked(id, !g->ownLocked);
    });
    connect(eye, &QToolButton::clicked, this, [this, id] {
      if (auto* g = doc_->folder(id)) doc_->setFolderVisible(id, !g->ownVisible);
    });
  }
  h->addWidget(lock);
  h->addWidget(eye);
  return w;
}

void MainWindow::rebuildPartsList() {
  rebuildingList_ = true;
  int scroll = layers_->verticalScrollBar() ? layers_->verticalScrollBar()->value() : 0;
  layers_->clear();
  std::function<void(QTreeWidgetItem*, int, int)> add = [&](QTreeWidgetItem* parent, int fid, int depth) {
    if (depth > 64) return;
    for (auto& r : doc_->children(fid)) {
      auto* it = new QTreeWidgetItem;
      it->setData(0, LayerTree::KindRole, r.folder);
      it->setData(0, LayerTree::IdRole, r.id);
      if (parent) parent->addChild(it);
      else layers_->addTopLevelItem(it);
      if (r.folder) {
        const Folder* f = doc_->folder(r.id);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        it->setSizeHint(0, QSize(0, 38));
        layers_->setItemWidget(it, 0, layerRow(nullptr, f));
        add(it, r.id, depth + 1);
        it->setExpanded(!f->collapsed);
      } else {
        const Part* p = doc_->part(doc_->indexOf(r.id));
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemNeverHasChildren);
        it->setSizeHint(0, QSize(0, 40));
        layers_->setItemWidget(it, 0, layerRow(p, nullptr));
      }
    }
  };
  add(nullptr, 0, 0);
  // cabeçalho curto (cabe ao lado dos botões); o texto completo fica na dica
  int nf = int(doc_->folders().size()), nl = doc_->lockedCount(), np = doc_->count();
  QString extra, tip = QString("%1 peça(s)").arg(np);
  if (nf) { extra += QString(" · %1 pasta%2").arg(nf).arg(nf == 1 ? "" : "s"); tip += QString(" · %1 pasta(s)").arg(nf); }
  if (nl) { extra += QString(" · %1 bloq.").arg(nl); tip += QString(" · %1 bloqueada(s)").arg(nl); }
  partsHeader_->setText(QString("Camadas  <span style='color:#9aa3b2;font-weight:400'>%1%2</span>").arg(np).arg(extra));
  partsHeader_->setToolTip(tip);
  partsHeader_->setTextFormat(Qt::RichText);
  rebuildingList_ = false;
  syncListSelection();
  if (layers_->verticalScrollBar()) layers_->verticalScrollBar()->setValue(scroll);
}

void MainWindow::syncListSelection() {
  if (fromTree_) return;
  rebuildingList_ = true;
  std::function<void(QTreeWidgetItem*)> rec = [&](QTreeWidgetItem* p) {
    for (int i = 0; i < p->childCount(); ++i) {
      auto* c = p->child(i);
      if (LayerTree::isFolder(c)) { c->setSelected(selFolders_.count(LayerTree::itemId(c)) > 0); rec(c); }
      else c->setSelected(doc_->isSelected(doc_->indexOf(LayerTree::itemId(c))));
    }
  };
  rec(layers_->invisibleRootItem());
  if (const Part* a = doc_->activePart())
    if (auto* it = layers_->findItem(false, a->id)) {
      layers_->setCurrentItem(it, 0, QItemSelectionModel::NoUpdate);
      if (!layers_->viewport()->rect().contains(layers_->visualItemRect(it))) layers_->scrollToItem(it);
    }
  rebuildingList_ = false;
}

void MainWindow::treeSelectionChanged() {
  if (rebuildingList_) return;
  selFolders_.clear();
  std::vector<int> idx;
  auto push = [&](int i) { if (i >= 0 && std::find(idx.begin(), idx.end(), i) == idx.end()) idx.push_back(i); };
  for (auto* it : layers_->selectedItems()) {
    int id = LayerTree::itemId(it);
    if (LayerTree::isFolder(it)) {
      selFolders_.insert(id);
      for (int i = 0; i < doc_->count(); ++i) if (doc_->folderWithin(doc_->part(i)->folder, id)) push(i);
    } else push(doc_->indexOf(id));
  }
  // o item atual (último clicado) vira a peça ativa
  if (auto* cur = layers_->currentItem(); cur && !LayerTree::isFolder(cur) && cur->isSelected()) {
    int ci = doc_->indexOf(LayerTree::itemId(cur));
    auto itc = std::find(idx.begin(), idx.end(), ci);
    if (itc != idx.end()) { idx.erase(itc); idx.push_back(ci); }
  }
  fromTree_ = true;
  doc_->selectOnly(idx);
  fromTree_ = false;
  lastTreeSel_.clear();
  for (int i : doc_->selection()) lastTreeSel_.push_back(doc_->part(i)->id);
  std::sort(lastTreeSel_.begin(), lastTreeSel_.end());
}

void MainWindow::renameLayer(QTreeWidgetItem* it) {
  if (!it) return;
  int id = LayerTree::itemId(it);
  bool ok = false;
  if (LayerTree::isFolder(it)) {
    const Folder* f = doc_->folder(id);
    if (!f) return;
    QString n = QInputDialog::getText(this, "Renomear pasta", "Nome:", QLineEdit::Normal, f->name, &ok);
    if (ok && !n.trimmed().isEmpty()) doc_->renameFolder(id, n.trimmed());
  } else {
    int i = doc_->indexOf(id);
    if (i < 0) return;
    QString n = QInputDialog::getText(this, "Renomear peça", "Nome:", QLineEdit::Normal, doc_->part(i)->name, &ok);
    if (ok && !n.trimmed().isEmpty()) doc_->setName(i, n.trimmed());
  }
}

// lê a árvore como ficou depois do arrastar e soltar
void MainWindow::applyTreeLayout() {
  if (busy_) {
    toast("Aguarde terminar “" + busyLabel_ + "” para reorganizar as camadas", 2);
    rebuildPartsList();
    return;
  }
  std::vector<LayerEntry> entries;
  std::function<void(QTreeWidgetItem*, int)> rec = [&](QTreeWidgetItem* p, int parentFolder) {
    for (int i = 0; i < p->childCount(); ++i) {
      auto* c = p->child(i);
      bool fo = LayerTree::isFolder(c);
      entries.push_back({{fo, LayerTree::itemId(c)}, parentFolder});
      // peça dentro de peça (não deveria acontecer): os filhos ficam na mesma pasta
      rec(c, fo ? LayerTree::itemId(c) : parentFolder);
    }
  };
  rec(layers_->invisibleRootItem(), 0);
  auto cur = doc_->layout();
  bool same = cur.size() == entries.size();
  for (size_t k = 0; same && k < cur.size(); ++k) same = cur[k].ref == entries[k].ref && cur[k].parent == entries[k].parent;
  if (same) { rebuildPartsList(); return; }
  doc_->begin("Organizar camadas");
  doc_->setLayout(entries);
}

int MainWindow::groupSelection() {
  if (busy_) { toast("Aguarde terminar “" + busyLabel_ + "”", 2); return 0; }
  // itens selecionados na árvore (pastas e peças, inclusive bloqueadas) ou a seleção do documento
  std::vector<LayerRef> items;
  for (auto* it : layers_->selectedItems()) {
    LayerRef r{LayerTree::isFolder(it), LayerTree::itemId(it)};
    // não leva um item cuja pasta também foi selecionada (ele já vai junto)
    int parent = r.folder ? (doc_->folder(r.id) ? doc_->folder(r.id)->parent : 0) : doc_->part(doc_->indexOf(r.id))->folder;
    bool covered = false;
    for (int fid : selFolders_) if (parent && doc_->folderWithin(parent, fid)) covered = true;
    if (!covered) items.push_back(r);
  }
  if (items.empty()) for (int i : doc_->selection()) items.push_back({false, doc_->part(i)->id});
  int n = int(doc_->folders().size()) + 1;
  QString name;
  for (;; ++n) {
    name = QString("Pasta %1").arg(n);
    bool used = false;
    for (auto& f : doc_->folders()) used |= f.name == name;
    if (!used) break;
  }
  doc_->begin("Nova pasta");
  int parent = 0, order = -1;
  if (!items.empty()) {  // a pasta nasce no lugar do primeiro item
    auto& r = items.front();
    if (r.folder) { parent = doc_->folder(r.id)->parent; order = doc_->folder(r.id)->order - 1; }
    else { auto* p = doc_->part(doc_->indexOf(r.id)); parent = p->folder; order = p->order - 1; }
  }
  int fid = doc_->createFolder(name, parent, order);
  if (!items.empty()) doc_->moveInto(items, fid);
  selFolders_ = {fid};
  syncListSelection();
  toast(items.empty() ? "Pasta criada — arraste camadas para dentro dela" : QString("Pasta criada com %1 item(ns)").arg(items.size()), 1);
  return fid;
}

// ------------------------------------------------------------------ menu de contexto
void MainWindow::partsMenu(const QPoint& pos) {
  QTreeWidgetItem* it = layers_->itemAt(pos);
  QMenu m(this);
  auto folderMenu = [&](QMenu* sub, std::vector<LayerRef> items) {
    sub->addAction(theme::icon("layers", theme::text, 16), "Raiz (fora das pastas)", this, [this, items] {
      doc_->begin("Mover para pasta");
      doc_->moveInto(items, 0);
    });
    std::function<void(int, int)> rec = [&](int parent, int depth) {
      for (auto& r : doc_->children(parent)) {
        if (!r.folder) continue;
        bool self = false;
        for (auto& x : items) if (x.folder && doc_->folderWithin(r.id, x.id)) self = true;
        auto* a = sub->addAction(theme::icon("folder", theme::text, 16), QString(depth * 3, ' ') + doc_->folder(r.id)->name, this, [this, items, fid = r.id] {
          doc_->begin("Mover para pasta");
          doc_->moveInto(items, fid);
        });
        a->setEnabled(!self);
        rec(r.id, depth + 1);
      }
    };
    rec(0, 0);
  };
  if (!it) {
    m.addAction(theme::icon("folderplus", theme::text, 16), "Nova pasta", this, [this] {
      layers_->clearSelection();
      groupSelection();
    });
    m.addAction(theme::icon("eye", theme::text, 16), "Mostrar todas", this, [this] {
      for (auto& f : std::vector<Folder>(doc_->folders())) doc_->setFolderVisible(f.id, true);
      for (int k = 0; k < doc_->count(); ++k) doc_->setVisible(k, true);
    });
    m.exec(layers_->viewport()->mapToGlobal(pos));
    return;
  }
  int id = LayerTree::itemId(it);
  if (LayerTree::isFolder(it)) {
    const Folder* f = doc_->folder(id);
    if (!f) return;
    if (!it->isSelected()) { layers_->clearSelection(); it->setSelected(true); }
    m.addAction("Renomear…  (F2)", this, [this, it] { renameLayer(it); });
    m.addAction(theme::icon("folderplus", theme::text, 16), "Nova subpasta", this, [this, id] {
      doc_->begin("Nova pasta");
      doc_->createFolder("Subpasta", id);
    });
    m.addAction(theme::icon(f->ownVisible ? "eyeoff" : "eye", theme::text, 16), f->ownVisible ? "Esconder pasta" : "Mostrar pasta", this,
                [this, id, v = !f->ownVisible] { doc_->setFolderVisible(id, v); });
    m.addAction(theme::icon(f->ownLocked ? "unlock" : "lock", theme::text, 16), f->ownLocked ? "Desbloquear pasta" : "Bloquear pasta", this,
                [this, id, l = !f->ownLocked] { doc_->setFolderLocked(id, l); });
    m.addAction(it->isExpanded() ? "Recolher" : "Expandir", this, [it] { it->setExpanded(!it->isExpanded()); });
    m.addAction(theme::icon("select", theme::text, 16), "Selecionar o conteúdo", this, [this, id] {
      std::vector<int> s;
      for (int k = 0; k < doc_->count(); ++k) if (doc_->folderWithin(doc_->part(k)->folder, id)) s.push_back(k);
      doc_->selectOnly(s);
    });
    m.addAction(theme::icon("eye", theme::text, 16), "Isolar (esconder o resto)", this, [this, id] {
      for (int k = 0; k < doc_->count(); ++k) doc_->setVisible(k, doc_->folderWithin(doc_->part(k)->folder, id));
      for (auto& g : std::vector<Folder>(doc_->folders())) if (doc_->folderWithin(id, g.id) || doc_->folderWithin(g.id, id)) doc_->setFolderVisible(g.id, true);
    });
    m.addSeparator();
    m.addAction(theme::icon("up", theme::text, 16), "Subir", this, [this, id] { doc_->begin("Organizar camadas"); doc_->moveStep({true, id}, -1); });
    m.addAction(theme::icon("down", theme::text, 16), "Descer", this, [this, id] { doc_->begin("Organizar camadas"); doc_->moveStep({true, id}, +1); });
    folderMenu(m.addMenu(theme::icon("folder", theme::text, 16), "Mover para"), {{true, id}});
    m.addSeparator();
    m.addAction(theme::icon("export", theme::text, 16), "Exportar camadas…", this, [this] { exportDialog(); });
    m.addSeparator();
    m.addAction(theme::icon("folder", theme::text, 16), "Desfazer pasta (manter o conteúdo)", this, [this, id] {
      doc_->begin("Desfazer pasta");
      doc_->deleteFolder(id, false);
    });
    m.addAction(theme::icon("trash", theme::bad, 16), "Excluir pasta e conteúdo", this, [this, id] {
      if (busy_) { toast("Aguarde terminar “" + busyLabel_ + "”", 2); return; }
      doc_->begin("Excluir pasta");
      doc_->deleteFolder(id, true);
    });
    m.exec(layers_->viewport()->mapToGlobal(pos));
    return;
  }
  int i = doc_->indexOf(id);
  if (i < 0) return;
  const Part* p = doc_->part(i);
  if (!it->isSelected()) { layers_->clearSelection(); it->setSelected(true); }
  // itens selecionados na árvore (para mover/agrupar várias de uma vez)
  std::vector<LayerRef> items;
  for (auto* s : layers_->selectedItems()) items.push_back({LayerTree::isFolder(s), LayerTree::itemId(s)});
  m.addAction(theme::icon("frame", theme::text, 16), "Enquadrar", this, [this] { vp_->frame(true); });
  m.addAction("Renomear…  (F2)", this, [this, it] { renameLayer(it); });
  m.addAction(theme::icon(p->ownLocked ? "unlock" : "lock", theme::text, 16), p->ownLocked ? "Desbloquear" : "Bloquear", this,
              [this, id, l = !p->ownLocked] { if (int k = doc_->indexOf(id); k >= 0) doc_->setLocked(k, l); });
  m.addAction(theme::icon("eye", theme::text, 16), "Isolar (esconder as outras)", this, [this, id] {
    for (auto& g : std::vector<Folder>(doc_->folders())) doc_->setFolderVisible(g.id, true);
    for (int k = 0; k < doc_->count(); ++k) doc_->setVisible(k, doc_->part(k)->id == id);
  });
  m.addAction("Mostrar todas", this, [this] {
    for (auto& g : std::vector<Folder>(doc_->folders())) doc_->setFolderVisible(g.id, true);
    for (int k = 0; k < doc_->count(); ++k) doc_->setVisible(k, true);
  });
  m.addSeparator();
  m.addAction(theme::icon("up", theme::text, 16), "Subir", this, [this, id] { doc_->begin("Organizar camadas"); doc_->moveStep({false, id}, -1); });
  m.addAction(theme::icon("down", theme::text, 16), "Descer", this, [this, id] { doc_->begin("Organizar camadas"); doc_->moveStep({false, id}, +1); });
  m.addAction(theme::icon("folderplus", theme::text, 16), "Agrupar em nova pasta  (Ctrl+G)", this, [this] { groupSelection(); });
  folderMenu(m.addMenu(theme::icon("folder", theme::text, 16), "Mover para"), items);
  m.addSeparator();
  auto* chk = m.addAction(theme::icon("check", theme::text, 16), "Verificar / reparar", this, [this] { setTool("check"); });
  auto* exp = m.addAction(theme::icon("export", theme::text, 16), "Exportar seleção…", this, [this] { exportDialog(); });
  m.addSeparator();
  auto* del = m.addAction(theme::icon("trash", theme::bad, 16), "Excluir", this, [this] {
    auto sel = doc_->selection();
    if (sel.empty()) return;
    std::sort(sel.rbegin(), sel.rend());
    doc_->begin("Excluir");
    for (int k : sel) doc_->removePart(k);
  });
  if (p->locked) {  // bloqueada: não edita
    chk->setEnabled(false);
    del->setEnabled(false);
    del->setText("Excluir (bloqueada)");
  }
  (void)exp;
  m.exec(layers_->viewport()->mapToGlobal(pos));
}
