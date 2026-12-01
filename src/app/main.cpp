#include <QApplication>
#include <QFontDatabase>
#include <QStyleFactory>
#include <QSurfaceFormat>
#include <QTimer>
#include <QLocale>
#include "MainWindow.h"
#include "Theme.h"

#include <QSettings>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shobjidl.h>
#endif

// preferências da versão anterior (Recorte3D) passam para o Fractomi na 1ª execução
static void migrateOldSettings() {
  QSettings now;
  if (now.contains("migrated")) return;
  QSettings old("Recorte3D", "Recorte3D");
  for (const QString& k : old.allKeys()) if (!now.contains(k)) now.setValue(k, old.value(k));
  now.setValue("migrated", true);
}

int main(int argc, char** argv) {
#ifdef Q_OS_WIN
  SetCurrentProcessExplicitAppUserModelID(L"CleitinhoDEV.Fractomi");  // agrupa e mostra o ícone certo na barra de tarefas
#endif
  QSurfaceFormat fmt;
  fmt.setRenderableType(QSurfaceFormat::OpenGL);
  fmt.setVersion(3, 3);
  fmt.setProfile(QSurfaceFormat::CoreProfile);
  fmt.setDepthBufferSize(24);
  fmt.setStencilBufferSize(8);
  fmt.setSamples(4);
  fmt.setSwapInterval(1);
  QSurfaceFormat::setDefaultFormat(fmt);
  QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
  QApplication app(argc, argv);
  QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
  QApplication::setApplicationName("Fractomi");
  QApplication::setOrganizationName("Fractomi");
  QGuiApplication::setDesktopFileName("fractomi");  // Linux: liga a janela ao fractomi.desktop (ícone)
  QApplication::setApplicationVersion(FRACTOMI_VERSION);
  migrateOldSettings();
  app.setStyle(QStyleFactory::create("Fusion"));
  QPalette pal;
  pal.setColor(QPalette::Window, theme::panel);
  pal.setColor(QPalette::WindowText, theme::text);
  pal.setColor(QPalette::Base, theme::bg);
  pal.setColor(QPalette::AlternateBase, theme::panel2);
  pal.setColor(QPalette::Text, theme::text);
  pal.setColor(QPalette::Button, theme::panel2);
  pal.setColor(QPalette::ButtonText, theme::text);
  pal.setColor(QPalette::Highlight, theme::accent);
  pal.setColor(QPalette::HighlightedText, Qt::white);
  pal.setColor(QPalette::ToolTipBase, theme::panel2);
  pal.setColor(QPalette::ToolTipText, theme::text);
  pal.setColor(QPalette::PlaceholderText, theme::text2);
  app.setPalette(pal);
#ifdef Q_OS_WIN
  QFont f("Segoe UI", 9);
#else
  QFont f = QApplication::font();
  f.setPointSizeF(9.5);
#endif
  app.setFont(f);
  app.setWindowIcon(theme::appIcon());  // barra de tarefas e janelas

  QString autodir;
  QStringList files;
  QStringList args = app.arguments();
  for (int i = 1; i < args.size(); ++i) {
    if (args[i] == "--autotest" && i + 1 < args.size()) autodir = args[++i];
    else if (!args[i].startsWith("--")) files << args[i];
  }
  app.setProperty("autotest", !autodir.isEmpty());

  MainWindow w;
  if (!autodir.isEmpty()) {
    w.resize(1600, 960);
    w.show();
    QTimer::singleShot(600, &w, [&] {
      bool ok = w.autotest(autodir);
      app.exit(ok ? 0 : 1);
    });
  } else {
    w.showMaximized();
    QTimer::singleShot(250, &w, [&] {
      if (!files.isEmpty()) w.openFiles(files);
      else w.loadSample();
    });
  }
  return app.exec();
}
