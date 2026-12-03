#pragma once
// Efeitos neon do Fractomi: um único relógio compartilhado que só roda quando há
// algum widget animado visível, os efeitos estão ligados e a janela está ativa.
#include <QColor>
#include <cmath>
#include <QElapsedTimer>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

class QPainter;
class QVariantAnimation;

namespace neon {
inline const QColor A("#2a6bff");   // azul elétrico
inline const QColor B("#b04dff");   // violeta/magenta
inline const QColor A2("#5d8dff");  // versões claras para brilho
inline const QColor B2("#c77dff");

class Fx : public QObject {
  Q_OBJECT
 public:
  static Fx& I();
  bool enabled() const { return enabled_; }
  bool reduced() const { return reduced_; }
  bool animated() const { return enabled_ && !reduced_; }
  void setEnabled(bool b);
  void setReduced(bool b);
  double time() const { return clock_.elapsed() / 1000.0; }
  bool timerRunning() const { return timer_.isActive(); }
  int clients() const { return int(clients_.size()); }
  void acquire(QObject* w);
  void release(QObject* w);
 signals:
  void tick(double t);
  void changed();

 private:
  Fx();
  void update();
  bool enabled_ = true, reduced_ = false, appActive_ = true;
  QTimer timer_;
  QElapsedTimer clock_;
  QSet<QObject*> clients_;
};

/// Gradiente azul→violeta deslocado por `shift` (0..1, cíclico)
QLinearGradient gradient(const QRectF& r, double shift = 0, int alpha = 255);
/// Borda arredondada com brilho (várias passadas suaves)
void glowRect(QPainter& p, const QRectF& r, double radius, double strength, double shift = 0);

/// Base: widget que se inscreve no relógio enquanto visível
class Animated : public QWidget {
  Q_OBJECT
 public:
  explicit Animated(QWidget* parent = nullptr);
  ~Animated() override;
 protected:
  void showEvent(QShowEvent*) override;
  void hideEvent(QHideEvent*) override;
  virtual bool wantsTicks() const { return true; }
  virtual void onTick(double t) { t_ = t; update(); }
  void resync();
  double t_ = 0;
};

/// Linha de 2 px com gradiente que corre (rodapé da barra superior)
class Line : public Animated {
  Q_OBJECT
 public:
  explicit Line(QWidget* parent = nullptr);
 protected:
  void paintEvent(QPaintEvent*) override;
};

/// Nome do programa com gradiente e brilho que passa
class Title : public Animated {
  Q_OBJECT
 public:
  explicit Title(const QString& text, QWidget* parent = nullptr, int pixelSize = 19);
  QSize sizeHint() const override;
  void setPixelSize(int px);
 protected:
  void paintEvent(QPaintEvent*) override;
 private:
  QString text_;
  QFont font_;  // próprio: a folha de estilo global não muda o tamanho
};

/// Destaque que segue um botão dentro de um contêiner (fica atrás dos botões).
/// selection=true: fundo em gradiente + borda brilhante da ferramenta ativa, que DESLIZA
/// suavemente (QVariantAnimation, 200 ms, OutCubic) de uma ferramenta para outra; cliques
/// rápidos redirecionam a partir da posição atual. selection=false: brilho do mouse (aparece suave).
/// Com animações reduzidas/desligadas o destaque pula direto, sem temporizadores.
class Halo : public Animated {
  Q_OBJECT
 public:
  Halo(QWidget* container, bool selection, double strength);
  void setTarget(QWidget* w);
  QWidget* target() const { return target_; }
  QRectF current() const { return cur_; }
  QRectF targetRect() const;
  bool sliding() const;
  static constexpr int kSlideMs = 200;
 protected:
  void paintEvent(QPaintEvent*) override;
  bool eventFilter(QObject* o, QEvent* e) override;
  bool wantsTicks() const override { return selection_ && target_; }  // só o pulso lento do brilho
  void onTick(double t) override;
 private:
  void setRect(const QRectF& r);
  void repaintAround(const QRectF& a, const QRectF& b);
  QPointer<QWidget> target_;
  QRectF cur_;
  double opacity_ = 0;
  bool selection_;
  double strength_;
  QVariantAnimation *move_, *fade_;
};

/// Barra de progresso indeterminada com gradiente em movimento
class Progress : public Animated {
  Q_OBJECT
 public:
  explicit Progress(QWidget* parent = nullptr);
 protected:
  void paintEvent(QPaintEvent*) override;
};

/// Botão de coração neon (abre Apoie/Sobre)
class Heart : public QToolButton {
  Q_OBJECT
 public:
  explicit Heart(QWidget* parent = nullptr);
  ~Heart() override;
  QSize sizeHint() const override { return {38, 34}; }
 protected:
  void paintEvent(QPaintEvent*) override;
  void showEvent(QShowEvent*) override;
  void hideEvent(QHideEvent*) override;
  void enterEvent(QEnterEvent*) override;
  void leaveEvent(QEvent*) override;
 private:
  double t_ = 0;
  bool hover_ = false;
};

/// Ícone do programa animado (brilho pulsante, reflexo que passa e leve flutuação)
class Logo : public Animated {
  Q_OBJECT
 public:
  explicit Logo(int size, QWidget* parent = nullptr);
  QSize sizeHint() const override { return {size_, size_}; }
 protected:
  void paintEvent(QPaintEvent*) override;
 private:
  int size_;
  QPixmap pm_, glow_;
};
}  // namespace neon
