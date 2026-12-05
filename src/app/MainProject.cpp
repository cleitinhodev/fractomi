// Projeto do Fractomi (.fractomi): salvar, abrir, novo, recentes e aviso de alterações.
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include "MainWindow.h"
#include "Theme.h"
#include "Viewport.h"
#include "Widgets.h"
#include <QRegularExpression>
#include <cmath>
#include "core/Project.h"

using namespace r3d;

static const char* kModelFilter = "*.stl *.obj *.ply *.3mf *.glb *.gltf *.fbx";

QStringList MainWindow::modelDialog(const QString& title, bool withProjects) {
  QString f = withProjects
                  ? QString("Projetos e modelos (*.fractomi %1);;Projeto Fractomi (*.fractomi);;Modelos 3D (%1);;Todos (*.*)").arg(kModelFilter)
                  : QString("Modelos 3D (%1);;Todos (*.*)").arg(kModelFilter);
  return QFileDialog::getOpenFileNames(this, title, lastDir_, f);
}

void MainWindow::updateTitle() {
  QString name = projectPath_.isEmpty() ? QString("Sem título") : QFileInfo(projectPath_).fileName();
  bool dirty = doc_->modified() && (doc_->count() > 0 || !projectPath_.isEmpty());
  setWindowTitle(QString("%1%2 — Fractomi %3").arg(dirty ? "● " : "", name, FRACTOMI_VERSION));
}

void MainWindow::addRecent(const QString& path) {
  QString a = QFileInfo(path).absoluteFilePath();
  recent_.removeAll(a);
  recent_.prepend(a);
  while (recent_.size() > 10) recent_.removeLast();
  QSettings().setValue("recentProjects", recent_);
  rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu() {
  if (!recentMenu_) return;
  recentMenu_->clear();
  int n = 0;
  for (const QString& f : recent_) {
    if (!QFileInfo::exists(f)) continue;
    auto* a = recentMenu_->addAction(theme::icon("file", theme::text, 16), QString("&%1  %2").arg(++n % 10).arg(QFileInfo(f).fileName()), this,
                                     [this, f] { openProject(f); });
    a->setToolTip(f);
  }
  if (n == 0) recentMenu_->addAction("(nenhum projeto recente)")->setEnabled(false);
  else {
    recentMenu_->addSeparator();
    recentMenu_->addAction("Limpar lista", this, [this] {
      recent_.clear();
      QSettings().setValue("recentProjects", recent_);
      rebuildRecentMenu();
    });
  }
}

bool MainWindow::saveProjectTo(const QString& path) {
  if (busy_) { toast("Aguarde terminar “" + busyLabel_ + "” para salvar", 2); return false; }
  project::Data d;
  doc_->toProject(d);
  d.meta["app"] = std::string("Fractomi ") + FRACTOMI_VERSION;
  const Camera& c = vp_->cam;
  d.meta["camera"] = QString("%1 %2 %3 %4 %5 %6 %7").arg(c.eye.x).arg(c.eye.y).arg(c.eye.z).arg(c.yaw).arg(c.pitch).arg(c.dist).arg(c.ortho ? 1 : 0).toStdString();
  d.meta["shade"] = std::to_string(int(vp_->shade));
  QApplication::setOverrideCursor(Qt::WaitCursor);
  setStatus("Salvando projeto…");
  QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
  std::string bytes, err;
  bool ok = project::save(d, bytes, &err);
  QSaveFile f(path);  // grava num temporário e troca no fim: nunca deixa um projeto pela metade
  if (ok) ok = f.open(QIODevice::WriteOnly) && f.write(bytes.data(), qint64(bytes.size())) == qint64(bytes.size()) && f.commit();
  QApplication::restoreOverrideCursor();
  setStatus({});
  if (!ok) {
    toast("Não foi possível salvar o projeto: " + (err.empty() ? f.errorString() : QString::fromStdString(err)), 3);
    return false;
  }
  projectPath_ = QFileInfo(path).absoluteFilePath();
  lastDir_ = QFileInfo(path).absolutePath();
  doc_->setModified(false);
  addRecent(projectPath_);
  saveSettings();
  updateTitle();
  toast(QString("Projeto salvo ✓ %1 (%2)").arg(QFileInfo(path).fileName(), QLocale().formattedDataSize(qint64(bytes.size()))), 1);
  return true;
}

bool MainWindow::saveProject(bool saveAs) {
  QString path = projectPath_;
  if (path.isEmpty() || saveAs) {
    QString base = projectPath_.isEmpty() ? (doc_->count() ? doc_->part(0)->name : QString("projeto")) : QFileInfo(projectPath_).completeBaseName();
    base.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
    QString dir = projectPath_.isEmpty() ? lastDir_ : QFileInfo(projectPath_).absolutePath();
    path = QFileDialog::getSaveFileName(this, saveAs ? "Salvar projeto como" : "Salvar projeto", dir + "/" + base + ".fractomi",
                                        "Projeto Fractomi (*.fractomi)");
    if (path.isEmpty()) return false;
    if (!path.endsWith(".fractomi", Qt::CaseInsensitive)) path += ".fractomi";
  }
  return saveProjectTo(path);
}

bool MainWindow::confirmDiscard(const QString& action) {
  if (!doc_->modified() || doc_->count() == 0 || qApp->property("autotest").toBool()) return true;
  QMessageBox box(this);
  box.setIcon(QMessageBox::Question);
  box.setWindowTitle("Fractomi");
  QString name = projectPath_.isEmpty() ? QString("o projeto") : "“" + QFileInfo(projectPath_).fileName() + "”";
  box.setText(QString("Salvar as alterações em %1 antes de %2?").arg(name, action));
  box.setInformativeText("Se não salvar, os cortes e ajustes feitos desde o último salvamento serão perdidos.");
  auto* save = box.addButton("Salvar", QMessageBox::AcceptRole);
  auto* discard = box.addButton("Não salvar", QMessageBox::DestructiveRole);
  box.addButton("Cancelar", QMessageBox::RejectRole);
  box.setDefaultButton(save);
  box.exec();
  if (box.clickedButton() == save) return saveProject(false);
  return box.clickedButton() == discard;
}

void MainWindow::newProject() {
  if (busy_) { toast("Aguarde terminar “" + busyLabel_ + "”", 2); return; }
  if (!leaveSession()) return;
  if (!confirmDiscard("começar um projeto novo")) return;
  setTool("select");
  doc_->clear();
  doc_->clearHistory();
  doc_->setModified(false);
  projectPath_.clear();
  selFolders_.clear();
  updateTitle();
  toast("Projeto novo — abra um modelo (Ctrl+O) ou arraste arquivos para a janela", 0);
}

bool MainWindow::openProject(const QString& path, bool confirm) {
  if (busy_) { toast("Aguarde terminar “" + busyLabel_ + "”", 2); return false; }
  if (!leaveSession()) return false;
  if (confirm && !confirmDiscard("abrir outro projeto")) return false;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) { toast("Não foi possível abrir " + QFileInfo(path).fileName() + ": " + f.errorString(), 3); return false; }
  QApplication::setOverrideCursor(Qt::WaitCursor);
  setStatus("Abrindo projeto…");
  QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
  QByteArray b = f.readAll();
  project::Data d;
  std::string err;
  bool ok = project::load(std::string(b.constData(), size_t(b.size())), d, &err);
  QApplication::restoreOverrideCursor();
  setStatus({});
  if (!ok) { toast("Projeto inválido (" + QFileInfo(path).fileName() + "): " + QString::fromStdString(err), 3); return false; }
  setTool("select");
  selFolders_.clear();
  doc_->fromProject(d);
  projectPath_ = QFileInfo(path).absoluteFilePath();
  lastDir_ = QFileInfo(path).absolutePath();
  addRecent(projectPath_);
  saveSettings();
  // câmera e modo de exibição salvos
  bool cam = false;
  if (auto it = d.meta.find("camera"); it != d.meta.end()) {
    QStringList v = QString::fromStdString(it->second).split(' ');
    if (v.size() == 7) {
      Camera& c = vp_->cam;
      c.eye = vec3(v[0].toFloat(), v[1].toFloat(), v[2].toFloat());
      c.yaw = v[3].toFloat(); c.pitch = v[4].toFloat(); c.dist = v[5].toFloat(); c.ortho = v[6] == "1";
      cam = std::isfinite(c.eye.x) && c.dist > 0;
    }
  }
  if (auto it = d.meta.find("shade"); it != d.meta.end()) {
    int sh = std::clamp(std::atoi(it->second.c_str()), 0, 2);
    shadeSeg_->setIndex(sh, false);
    vp_->shade = ShadeMode(sh);
  }
  if (!cam) vp_->frame(false, false);
  vp_->update();
  updateTitle();
  toast(QString("Projeto aberto: %1 — %2 peça(s), %3 pasta(s)").arg(QFileInfo(path).fileName()).arg(doc_->count()).arg(doc_->folders().size()), 1);
  return true;
}
