#pragma once
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QMainWindow>
#include <QtConcurrent>
#include <functional>
#include <map>
#include <set>
#include "Document.h"
#include "Tool.h"
#include "core/IO.h"

class Viewport;
class QLabel;
class QListWidget;
class QTreeWidgetItem;
class LayerTree;
class QProgressBar;
class QStackedWidget;
class QToolButton;
class QScrollArea;
class QHBoxLayout;
class QComboBox;
class Segmented;
class HelpWindow;
namespace neon { class Halo; class Progress; }

// barra de dicas da barra de status (largura mínima 0)
class HintsBar : public QWidget {
 public:
  using QWidget::QWidget;
  void fit();
  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

 protected:
  void resizeEvent(QResizeEvent* e) override;
};

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit MainWindow(QWidget* parent = nullptr);
  ~MainWindow() override;
  Document* doc() const { return doc_; }
  Viewport* viewport() const { return vp_; }
  Tool* tool() const { return tool_; }
  Tool* toolByKey(const QString& k) const;
  bool setTool(const QString& key);               // false = o usuário escolheu continuar na sessão da ferramenta atual
  bool leaveSession();                            // pergunta antes de descartar a sessão (contornos); true = pode sair
  void setStatus(const QString& s);
  void toast(const QString& s, int kind = 0);
  bool busy() const { return busy_; }
  void updateHints();
  void openFiles(const QStringList& files);
  // ---- projeto (.fractomi)
  bool saveProject(bool saveAs = false);           // pergunta o caminho quando preciso
  bool saveProjectTo(const QString& path);         // grava sem diálogos (atômico)
  bool openProject(const QString& path, bool confirm = true);
  void newProject();
  bool confirmDiscard(const QString& action);      // Salvar / Descartar / Cancelar
  QString projectPath() const { return projectPath_; }
  QStringList recentProjects() const { return recent_; }
  void updateTitle();
  void loadSample();
  void exportDialog(bool batch = false);
  bool exportTo(const QString& path, r3d::io::Format f, bool selectedOnly, bool separate, int resMode, double resValue, bool sync);
  // ---- exportação em lote: um arquivo por camada, pastas → subpastas
  enum class Scope { Visible = 0, Selected = 1, All = 2 };
  // ---- saúde da malha
  std::vector<int> openParts(const std::vector<int>& indices);  // as que não estão fechadas (estanques)
  int autoCloseParts(const std::vector<int>& indices);          // "Fechar malha automaticamente"; devolve quantas seguem abertas
  std::vector<int> partsInScope(Scope s) const;
  void updateHealth();
  bool healthBannerVisible() const;
  std::set<int> healthOpenIds() const { return openWarn_; }
  struct BatchFile {
    r3d::MeshPtr mesh;
    QString layer;     // nome da camada
    QString relDir;    // subpasta (sanitizada), "" = raiz
    QString fileName;  // nome final (sanitizado, único, com extensão)
  };
  struct BatchResult {
    QString dir;
    int written = 0;
    size_t tris = 0;
    QStringList files, renamed, errors;
  };
  /// nomes finais (iguais aos da prévia); keepExisting renomeia em vez de sobrescrever
  std::vector<BatchFile> planBatch(Scope scope, bool subfolders, const QString& ext, const QString& dir = {}, bool keepExisting = false) const;
  /// grava; sync=true devolve o resultado direto (autoteste), senão mostra o relatório no fim
  BatchResult exportBatch(const QString& dir, r3d::io::Format f, Scope scope, bool subfolders, bool keepExisting, int resMode, double resValue, bool sync);

  /// Executa trabalho pesado fora da interface e aplica o resultado depois
  template <class R>
  void run(const QString& label, std::function<R()> work, std::function<void(R&, double secs)> done) {
    if (busy_) { toast("Aguarde: ainda processando “" + busyLabel_ + "”", 2); return; }
    setBusy(true, label);
    auto* w = new QFutureWatcher<R>(this);
    auto* clock = new QElapsedTimer;
    clock->start();
    connect(w, &QFutureWatcher<R>::finished, this, [this, w, done, clock]() {
      R r = w->result();
      double secs = clock->elapsed() / 1000.0;
      delete clock;
      setBusy(false, {});
      done(r, secs);
      w->deleteLater();
    });
    w->setFuture(QtConcurrent::run(std::move(work)));
  }
  /// Substitui a peça i pelas novas malhas (nomes/cores), seleciona as novas
  void replaceWith(int i, std::vector<std::pair<r3d::Mesh, QString>> parts, const QString& undoLabel);
  QString partSummary(const r3d::Mesh& m) const;
  bool autotest(const QString& dir);  // capturas para verificação
  // aparência e preferências (salvas automaticamente)
  void setEffects(bool enabled, bool reduced);
  void setNeonBackground(bool on);
  void saveSettings();
  void showHelp(const QString& section = {});
  void showAbout();
  void showPrefs();
  HelpWindow* helpWindow() const { return help_; }
  // camadas (usados também pelo autoteste)
  LayerTree* layersTree() const { return layers_; }
  void applyTreeLayout();               // lê a árvore (depois de arrastar) e aplica no documento
  int groupSelection();                 // cria pasta com a seleção (Ctrl+G); devolve o id
  QScrollArea* panelScroll() const { return panelScroll_; }
  void resetPanelWidth(int which);  // 0 = esquerda, 2 = direita
  void setLeftCollapsed(bool c, bool save = true);  // barra de ferramentas só com ícones
  bool leftCollapsed() const { return leftCollapsed_; }
  void restoreLeftState();
  void revealInPanel(QWidget* w);   // rola o painel da direita até o widget
  int leavePrompts_ = 0;            // vezes que a pergunta de sair da sessão apareceu (autoteste)
  bool leaveAsk_ = false;           // autoteste: mostrar a pergunta de verdade (senão descarta direto)
  void resetPanelScroll();
  neon::Halo* toolHighlight() const { return toolHalo_; }

 protected:
  void closeEvent(QCloseEvent*) override;
  void dragEnterEvent(QDragEnterEvent*) override;
  void dropEvent(QDropEvent*) override;
  void keyPressEvent(QKeyEvent*) override;

 private:
  std::map<int, bool> healthState_;
  std::map<int, uint64_t> healthVer_;
  std::set<int> openWarn_;
  std::set<std::pair<int, uint64_t>> healthDismissed_;
  class QFrame* healthBanner_ = nullptr;
  QLabel* healthText_ = nullptr;
  void buildHealthBanner();
  Document* doc_;
  Viewport* vp_;
  std::vector<Tool*> tools_;
  Tool* tool_ = nullptr;
  std::map<QString, QToolButton*> toolBtns_;
  QStackedWidget* panelStack_;
  QLabel *panelTitle_, *panelIcon_, *panelTip_;
  LayerTree* layers_;
  QLabel* partsHeader_;
  std::set<int> selFolders_;          // pastas selecionadas na árvore
  std::vector<int> lastTreeSel_;      // ids pedidos pela árvore (para saber se a seleção veio de fora)
  bool fromTree_ = false;
  QScrollArea* panelScroll_ = nullptr;
  QWidget* hintsBox_;
  QHBoxLayout* hintsLay_;
  class QSplitter* mainSplit_ = nullptr;  // esquerda | vista | direita (bordas arrastáveis)
  QWidget *leftBar_ = nullptr, *rightBar_ = nullptr;
  class QToolButton* collapseBtn_ = nullptr;
  class QToolButton* helpBtn_ = nullptr;
  std::vector<QWidget*> leftSections_;
  class QVBoxLayout* leftLay_ = nullptr;
  bool leftCollapsed_ = false;
  QLabel *statusMsg_, *statusStats_;
  neon::Progress* progress_;
  neon::Halo *toolHalo_ = nullptr, *hoverHalo_ = nullptr;
  HelpWindow* help_ = nullptr;
  QToolButton *undoBtn_, *redoBtn_;
  Segmented* shadeSeg_;
  QComboBox* navCombo_;
  bool busy_ = false;
  QString busyLabel_;
  std::set<std::pair<int, uint64_t>> cachePending_;
  QString lastDir_;
  QString projectPath_;
  QStringList recent_;
  class QMenu* recentMenu_ = nullptr;
  void addRecent(const QString& path);
  void rebuildRecentMenu();
  QStringList modelDialog(const QString& title, bool withProjects);
  bool rebuildingList_ = false;

  QWidget* buildTopBar();
  QWidget* buildLeftBar();
  QWidget* buildRightBar();
  QWidget* buildStatusBar();
  void rebuildPartsList();
  void syncListSelection();
  void scheduleCaches();
  void setBusy(bool b, const QString& label);
  void updateStats();
  void partsMenu(const QPoint& pos);
  void setupLayers();
  void treeSelectionChanged();
  void renameLayer(QTreeWidgetItem* it);
  QWidget* layerRow(const Part* p, const Folder* f);
  void loadSettings();
  void showBatchReport(const BatchResult& r, double secs);
};
