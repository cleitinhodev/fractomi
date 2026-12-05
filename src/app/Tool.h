#pragma once
#include <QList>
#include <QObject>
#include <QPainter>
#include <QString>
#include <QWidget>
#include "Document.h"
#include "Renderer.h"

class MainWindow;
class Viewport;
class QMouseEvent;
class QKeyEvent;
class QWheelEvent;

/// Dica da barra de status: botão (LMB/RMB/MMB/Roda/tecla) e ação
struct MouseHint {
  QString button;  // "LMB", "RMB", "MMB", "WHEEL" ou texto de tecla ("Enter", "Ctrl+Roda")
  QString text;
};

/// Ferramenta interativa (uma ativa por vez)
class Tool : public QObject {
  Q_OBJECT
 public:
  explicit Tool(MainWindow* mw);
  virtual QString key() const = 0;
  virtual QString title() const = 0;
  virtual QString iconName() const = 0;
  virtual QString tip() const = 0;            // dica curta (tooltip)
  virtual QString onboarding() const { return tip(); }  // texto do cartão de ajuda
  virtual QList<MouseHint> hints() const = 0;
  virtual QString shortcut() const { return {}; }
  QWidget* panel();

  virtual void activate() {}
  virtual void deactivate() {}
  virtual bool press(QMouseEvent*) { return false; }
  virtual bool move(QMouseEvent*) { return false; }   // também com botões soltos (hover)
  virtual bool release(QMouseEvent*) { return false; }
  virtual bool rightClick(QMouseEvent*) { return false; }
  virtual bool doubleClick(QMouseEvent*) { return false; }
  virtual bool key(QKeyEvent*) { return false; }
  virtual bool wheel(QWheelEvent*) { return false; }
  virtual void drawGL(Renderer&) {}
  virtual void paint(QPainter&) {}
  virtual void docChanged() {}
  virtual void selectionChanged() {}
  virtual int hoverPart() const { return -1; }
  /// Malha alternativa a desenhar no lugar da peça (escultura/pincel)
  virtual const GpuMesh* overrideGpu(int /*partIndex*/) { return nullptr; }
  /// Transformação provisória (arrastando o gizmo) a aplicar na peça
  virtual bool previewXform(int /*partIndex*/, r3d::mat4& /*m*/) const { return false; }
  /// Barra de ações flutuante no rodapé da vista (opcional)
  virtual QWidget* bottomBar() { return nullptr; }
  virtual bool busyBlocks() const { return true; }
  /// Desfazer/refazer dentro da sessão da ferramenta (Ctrl+Z / Ctrl+Shift+Z); false = usa o histórico do documento
  virtual bool localUndo(bool /*redo*/) { return false; }
  /// Sessão da ferramenta (ex.: contornos): existe só enquanto ela está ativa. Ao sair, a janela pergunta se descarta.
  virtual bool hasSession() const { return false; }
  virtual QString sessionQuestion() const { return {}; }
  virtual QString sessionDetail() const { return {}; }
  virtual QString sessionStayLabel() const { return "Continuar"; }
  virtual void endSession() {}

 signals:
  void hintsChanged();

 protected:
  virtual QWidget* createPanel() = 0;
  MainWindow* mw_;
  Document* doc() const;
  Viewport* vp() const;
  void refresh() const;
  void status(const QString& s) const;
  void toast(const QString& s, int kind = 0) const;  // 0 info, 1 ok, 2 aviso, 3 erro

 private:
  QWidget* panel_ = nullptr;
};
