#pragma once
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QMainWindow>
#include <QtConcurrent>
#include <functional>
#include <set>
#include "Document.h"
#include "Tool.h"
#include "core/IO.h"

class Viewport;
class QLabel;
class QListWidget;
class QProgressBar;
class QStackedWidget;
class QToolButton;
class QScrollArea;
class QHBoxLayout;
class QComboBox;
class Segmented;
class HelpWindow;
namespace neon { class Halo; class Progress; }

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit MainWindow(QWidget* parent = nullptr);
  ~MainWindow() override;
  Document* doc() const { return doc_; }
  Viewport* viewport() const { return vp_; }
  Tool* tool() const { return tool_; }
  Tool* toolByKey(const QString& k) const;
  void setTool(const QString& key);
  void setStatus(const QString& s);
  void toast(const QString& s, int kind = 0);
  bool busy() const { return busy_; }
  void updateHints();
  void openFiles(const QStringList& files);
  void loadSample();
  void exportDialog();
  bool exportTo(const QString& path, r3d::io::Format f, bool selectedOnly, bool separate, int resMode, double resValue, bool sync);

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

 protected:
  void closeEvent(QCloseEvent*) override;
  void dragEnterEvent(QDragEnterEvent*) override;
  void dropEvent(QDropEvent*) override;
  void keyPressEvent(QKeyEvent*) override;

 private:
  Document* doc_;
  Viewport* vp_;
  std::vector<Tool*> tools_;
  Tool* tool_ = nullptr;
  std::map<QString, QToolButton*> toolBtns_;
  QStackedWidget* panelStack_;
  QLabel *panelTitle_, *panelIcon_, *panelTip_;
  QListWidget* partsList_;
  QLabel* partsHeader_;
  QWidget* hintsBox_;
  QHBoxLayout* hintsLay_;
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
  void loadSettings();
};
