#pragma once
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>

/// Cartão com título (seções do painel direito)
class Card : public QFrame {
  Q_OBJECT
 public:
  explicit Card(const QString& title, const QString& icon = {}, QWidget* parent = nullptr);
  QVBoxLayout* body() const { return body_; }
  void setSubtitle(const QString& s);
 private:
  QVBoxLayout* body_;
  QLabel* sub_ = nullptr;
};

/// Rótulo arrastável que altera um campo numérico (estilo Blender)
class ScrubLabel : public QLabel {
  Q_OBJECT
 public:
  ScrubLabel(const QString& t, QDoubleSpinBox* target, double perPixel, QWidget* parent = nullptr);
 protected:
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
 private:
  QDoubleSpinBox* t_;
  double pp_;
  int lastX_ = 0;
  bool drag_ = false;
};

/// Campo numérico com rótulo arrastável e unidade
class NumField : public QWidget {
  Q_OBJECT
 public:
  NumField(const QString& label, double min, double max, double value, int decimals = 2, const QString& unit = "mm",
           double step = 1, QWidget* parent = nullptr);
  double value() const { return spin_->value(); }
  void setValue(double v, bool silent = true);
  QDoubleSpinBox* spin() const { return spin_; }
 signals:
  void changed(double v);
 private:
  QDoubleSpinBox* spin_;
};

/// Linha com 3 campos X/Y/Z
class Vec3Field : public QWidget {
  Q_OBJECT
 public:
  Vec3Field(const QString& label, double min, double max, int decimals, const QString& unit, double step, QWidget* parent = nullptr);
  void setValue(double x, double y, double z);
  double x() const { return f_[0]->value(); }
  double y() const { return f_[1]->value(); }
  double z() const { return f_[2]->value(); }
 signals:
  void changed();
 private:
  QDoubleSpinBox* f_[3];
};

/// Controle deslizante com valor
class SliderField : public QWidget {
  Q_OBJECT
 public:
  SliderField(const QString& label, double min, double max, double value, int decimals = 0, const QString& unit = "", QWidget* parent = nullptr);
  double value() const;
  void setValue(double v, bool silent = true);
 signals:
  void changed(double v);
 private:
  QSlider* s_;
  QLabel* val_;
  double min_, max_;
  int dec_;
  QString unit_;
};

/// Interruptor bonito
class Toggle : public QAbstractButton {
  Q_OBJECT
  Q_PROPERTY(qreal pos READ pos WRITE setPos)
 public:
  explicit Toggle(const QString& text, bool on = false, QWidget* parent = nullptr);
  QSize sizeHint() const override;
  qreal pos() const { return pos_; }
  void setPos(qreal p) { pos_ = p; update(); }
 protected:
  void paintEvent(QPaintEvent*) override;
  void checkStateSet() override;
  void nextCheckState() override;
 private:
  qreal pos_ = 0;
};

/// Grupo de botões exclusivos (segmentado)
class Segmented : public QWidget {
  Q_OBJECT
 public:
  Segmented(const QStringList& items, const QStringList& icons = {}, QWidget* parent = nullptr);
  int index() const { return idx_; }
  void setIndex(int i, bool silent = true);
  QToolButton* button(int i) const { return btns_[i]; }
 signals:
  void changed(int i);
 private:
  QList<QToolButton*> btns_;
  int idx_ = 0;
};

QPushButton* makeButton(const QString& text, const QString& icon = {}, const QString& objName = {}, QWidget* parent = nullptr);
QLabel* mutedLabel(const QString& text, QWidget* parent = nullptr);
QFrame* separator();
