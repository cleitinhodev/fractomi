#include "Widgets.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPropertyAnimation>
#include "Theme.h"

Card::Card(const QString& title, const QString& icon, QWidget* parent) : QFrame(parent) {
  setObjectName("card");
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(12, 10, 12, 12);
  v->setSpacing(8);
  if (!title.isEmpty()) {
    auto* h = new QHBoxLayout;
    h->setSpacing(8);
    if (!icon.isEmpty()) {
      auto* ic = new QLabel;
      ic->setPixmap(theme::pixmap(icon, theme::accent, 16));
      h->addWidget(ic);
    }
    auto* t = new QLabel(title);
    t->setObjectName("cardTitle");
    h->addWidget(t);
    h->addStretch();
    v->addLayout(h);
  }
  body_ = new QVBoxLayout;
  body_->setSpacing(8);
  v->addLayout(body_);
}
void Card::setSubtitle(const QString& s) {
  if (!sub_) {
    sub_ = mutedLabel(s);
    sub_->setWordWrap(true);
    static_cast<QVBoxLayout*>(layout())->insertWidget(1, sub_);
  }
  sub_->setText(s);
}

ScrubLabel::ScrubLabel(const QString& t, QDoubleSpinBox* target, double pp, QWidget* parent) : QLabel(t, parent), t_(target), pp_(pp) {
  setCursor(Qt::SizeHorCursor);
  setProperty("muted", true);
  setToolTip("Arraste para ajustar (Shift = fino, Ctrl = rápido)");
}
void ScrubLabel::mousePressEvent(QMouseEvent* e) { drag_ = true; lastX_ = int(e->position().x()); }
void ScrubLabel::mouseMoveEvent(QMouseEvent* e) {
  if (!drag_) return;
  int x = int(e->position().x());
  double k = pp_;
  if (e->modifiers() & Qt::ShiftModifier) k *= 0.1;
  if (e->modifiers() & Qt::ControlModifier) k *= 10;
  t_->setValue(t_->value() + (x - lastX_) * k);
  lastX_ = x;
}
void ScrubLabel::mouseReleaseEvent(QMouseEvent*) { drag_ = false; }

NumField::NumField(const QString& label, double min, double max, double value, int dec, const QString& unit, double step, QWidget* parent)
    : QWidget(parent) {
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(8);
  spin_ = new QDoubleSpinBox;
  spin_->setRange(min, max);
  spin_->setDecimals(dec);
  spin_->setSingleStep(step);
  spin_->setValue(value);
  spin_->setKeyboardTracking(false);
  if (!unit.isEmpty()) spin_->setSuffix(" " + unit);
  spin_->setAlignment(Qt::AlignRight);
  spin_->setMinimumWidth(70);
  spin_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  auto* l = new ScrubLabel(label, spin_, step * 0.25);
  l->setMinimumWidth(84);
  h->addWidget(l);
  h->addWidget(spin_, 1);
  connect(spin_, &QDoubleSpinBox::valueChanged, this, &NumField::changed);
}
void NumField::setValue(double v, bool silent) {
  QSignalBlocker b(silent ? spin_ : nullptr);
  spin_->setValue(v);
}

Vec3Field::Vec3Field(const QString& label, double min, double max, int dec, const QString& unit, double step, QWidget* parent) : QWidget(parent) {
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(4);
  auto* t = mutedLabel(label);
  v->addWidget(t);
  auto* h = new QHBoxLayout;
  h->setSpacing(6);
  const char* names[3] = {"X", "Y", "Z"};
  const char* cols[3] = {"#ff6b76", "#7ed56f", "#6fa8ff"};
  for (int i = 0; i < 3; ++i) {
    auto* s = new QDoubleSpinBox;
    s->setRange(min, max);
    s->setDecimals(dec);
    s->setSingleStep(step);
    s->setKeyboardTracking(false);
    s->setAlignment(Qt::AlignRight);
    s->setMinimumWidth(48);
    s->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    if (!unit.isEmpty()) s->setSuffix(unit == "°" ? "°" : "");
    auto* l = new ScrubLabel(names[i], s, step * 0.25);
    l->setStyleSheet(QString("color:%1;font-weight:600;").arg(cols[i]));
    h->addWidget(l);
    h->addWidget(s, 1);
    f_[i] = s;
    connect(s, &QDoubleSpinBox::valueChanged, this, &Vec3Field::changed);
  }
  v->addLayout(h);
}
void Vec3Field::setValue(double x, double y, double z) {
  double v[3] = {x, y, z};
  for (int i = 0; i < 3; ++i) { QSignalBlocker b(f_[i]); f_[i]->setValue(v[i]); }
}

SliderField::SliderField(const QString& label, double min, double max, double value, int dec, const QString& unit, QWidget* parent)
    : QWidget(parent), min_(min), max_(max), dec_(dec), unit_(unit) {
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(4);
  auto* h = new QHBoxLayout;
  h->addWidget(mutedLabel(label));
  h->addStretch();
  val_ = new QLabel;
  h->addWidget(val_);
  v->addLayout(h);
  s_ = new QSlider(Qt::Horizontal);
  s_->setRange(0, 1000);
  v->addWidget(s_);
  connect(s_, &QSlider::valueChanged, this, [this](int) {
    val_->setText(QString::number(this->value(), 'f', dec_) + (unit_.isEmpty() ? "" : " " + unit_));
    emit changed(this->value());
  });
  setValue(value, true);
  val_->setText(QString::number(this->value(), 'f', dec_) + (unit_.isEmpty() ? "" : " " + unit_));
}
double SliderField::value() const { return min_ + (max_ - min_) * s_->value() / 1000.0; }
void SliderField::setValue(double v, bool silent) {
  {
    QSignalBlocker b(silent ? s_ : nullptr);
    s_->setValue(int(std::round((v - min_) / (max_ - min_) * 1000)));
  }
  val_->setText(QString::number(value(), 'f', dec_) + (unit_.isEmpty() ? "" : " " + unit_));
}

Toggle::Toggle(const QString& text, bool on, QWidget* parent) : QAbstractButton(parent) {
  setText(text);
  setCheckable(true);
  setChecked(on);
  pos_ = on ? 1 : 0;
  setCursor(Qt::PointingHandCursor);
}
QSize Toggle::sizeHint() const { return QSize(fontMetrics().horizontalAdvance(text()) + 52, 24); }
void Toggle::checkStateSet() { pos_ = isChecked() ? 1 : 0; update(); }
void Toggle::nextCheckState() {
  QAbstractButton::nextCheckState();
  auto* a = new QPropertyAnimation(this, "pos", this);
  a->setDuration(140);
  a->setStartValue(pos_);
  a->setEndValue(isChecked() ? 1.0 : 0.0);
  a->setEasingCurve(QEasingCurve::OutCubic);
  a->start(QAbstractAnimation::DeleteWhenStopped);
}
void Toggle::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  QRectF tr(width() - 38, (height() - 20) / 2.0, 36, 20);
  QColor off("#2d323d"), on = theme::accent;
  QColor c = QColor::fromRgbF(off.redF() + (on.redF() - off.redF()) * pos_, off.greenF() + (on.greenF() - off.greenF()) * pos_,
                              off.blueF() + (on.blueF() - off.blueF()) * pos_);
  if (!isEnabled()) c = QColor("#22262e");
  p.setPen(Qt::NoPen);
  p.setBrush(c);
  p.drawRoundedRect(tr, 10, 10);
  p.setBrush(QColor(isEnabled() ? "#f4f6fa" : "#666c78"));
  p.drawEllipse(QPointF(tr.left() + 10 + pos_ * 16, tr.center().y()), 7.5, 7.5);
  p.setPen(isEnabled() ? theme::text : QColor("#59606e"));
  p.drawText(QRectF(0, 0, width() - 44, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
}

Segmented::Segmented(const QStringList& items, const QStringList& icons, QWidget* parent) : QWidget(parent) {
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(0);
  for (int i = 0; i < items.size(); ++i) {
    auto* b = new QToolButton;
    b->setText(items[i]);
    b->setCheckable(true);
    b->setObjectName("seg");
    b->setCursor(Qt::PointingHandCursor);
    if (i < icons.size() && !icons[i].isEmpty()) {
      b->setIcon(theme::icon(icons[i], theme::text2, 16));
      b->setToolButtonStyle(items[i].isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    }
    QString extra;
    if (i == 0) extra = "border-top-left-radius:8px;border-bottom-left-radius:8px;";
    if (i == items.size() - 1) extra += "border-top-right-radius:8px;border-bottom-right-radius:8px;";
    if (i > 0) extra += "border-left:none;";
    b->setStyleSheet("QToolButton{" + extra + "}");
    b->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    b->setMinimumWidth(20);
    h->addWidget(b);
    btns_ << b;
    connect(b, &QToolButton::clicked, this, [this, i] { setIndex(i, false); });
  }
  setIndex(0, true);
}
void Segmented::setIndex(int i, bool silent) {
  idx_ = i;
  for (int k = 0; k < btns_.size(); ++k) btns_[k]->setChecked(k == i);
  if (!silent) emit changed(i);
}

QPushButton* makeButton(const QString& text, const QString& icon, const QString& objName, QWidget* parent) {
  auto* b = new QPushButton(text, parent);
  if (!icon.isEmpty()) b->setIcon(theme::icon(icon, objName == "primary" ? QColor("#ffffff") : theme::text, 16));
  if (!objName.isEmpty()) b->setObjectName(objName);
  b->setCursor(Qt::PointingHandCursor);
  b->setMinimumWidth(10);  // pode encolher no painel estreito
  return b;
}
QLabel* mutedLabel(const QString& text, QWidget* parent) {
  auto* l = new QLabel(text, parent);
  l->setProperty("muted", true);
  l->setWordWrap(true);
  return l;
}
QFrame* separator() {
  auto* f = new QFrame;
  f->setObjectName("sep");
  return f;
}
