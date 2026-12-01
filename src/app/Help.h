#pragma once
#include <QDialog>
#include <QString>
#include <vector>

struct HelpSection {
  const char* id;
  const char* title;
  const char* icon;
  QString html;
};
const std::vector<HelpSection>& helpSections();

class QListWidget;
class QTextBrowser;
class QLineEdit;
class QLabel;

/// Janela de ajuda: tutorial completo com barra lateral de seções e busca
class HelpWindow : public QDialog {
  Q_OBJECT
 public:
  explicit HelpWindow(QWidget* parent = nullptr);
  void showSection(const QString& id);
  int sectionCount() const;
  int search(const QString& q);  // devolve quantas seções combinam
 private:
  void highlight();
  QListWidget* list_;
  QTextBrowser* view_;
  QLineEdit* find_;
  QLabel* count_;
  std::vector<QString> plain_;
};

/// Preferências (aparência, efeitos, vista) — salvas automaticamente
class MainWindow;
class PrefsDialog : public QDialog {
  Q_OBJECT
 public:
  explicit PrefsDialog(MainWindow* mw);
};

/// Janela "Apoie / Sobre" com o ícone animado e os links
class AboutDialog : public QDialog {
  Q_OBJECT
 public:
  explicit AboutDialog(QWidget* parent = nullptr);
  static const char* kSite;
  static const char* kDonate;
  static const char* kProject;
};
