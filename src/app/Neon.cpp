#include "Neon.h"
#include <QApplication>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include "Theme.h"

namespace neon {

// ------------------------------------------------------------------ relógio
Fx& Fx::I() {
  static Fx* f = new Fx;
  return *f;
}
Fx::Fx() {
  timer_.setInterval(66);  // ~15 quadros/s: movimentos lentos, custo baixo (cada quadro recompõe a janela)
  timer_.setTimerType(Qt::CoarseTimer);
  clock_.start();
  connect(&timer_, &QTimer::timeout, this, [this] { emit tick(time()); });
  if (auto* g = qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
    connect(g, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
      appActive_ = s == Qt::ApplicationActive || qApp->property("autotest").toBool();
      update();
    });
}
void Fx::setEnabled(bool b) {
  if (b == enabled_) return;
  enabled_ = b;
  update();
  emit changed();
}
void Fx::setReduced(bool b) {
  if (b == reduced_) return;
  reduced_ = b;
  update();
  emit changed();
}
void Fx::acquire(QObject* w) {
  if (clients_.contains(w)) return;
  clients_.insert(w);
  update();
}
void Fx::release(QObject* w) {
  if (!clients_.remove(w)) return;
  update();
}
void Fx::update() {
  bool run = animated() && appActive_ && !clients_.isEmpty();
  if (run && !timer_.isActive()) timer_.start();
  else if (!run && timer_.isActive()) timer_.stop();
}

QLinearGradient gradient(const QRectF& r, double shift, int alpha) {
  QLinearGradient g(r.topLeft(), r.topRight());
  g.setSpread(QGradient::RepeatSpread);
  double s = shift - std::floor(shift);
  QColor a = A2, b = B2;
  a.setAlpha(alpha);
  b.setAlpha(alpha);
  // A → B → A ao longo de duas larguras, deslocado: o padrão "corre"
  g.setStart(r.left() - s * r.width() * 2, r.top());
  g.setFinalStop(r.left() - s * r.width() * 2 + r.width() * 2, r.top());
  g.setColorAt(0.0, a);
  g.setColorAt(0.5, b);
  g.setColorAt(1.0, a);
  return g;
}

void glowRect(QPainter& p, const QRectF& r, double radius, double strength, double shift) {
  if (strength <= 0.01) return;
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setBrush(Qt::NoBrush);
  for (int k = 4; k >= 1; --k) {  // halo externo suave
    QPen pen(QBrush(gradient(r, shift, int(28 * strength / k))), k * 2.2);
    p.setPen(pen);
    p.drawRoundedRect(r, radius, radius);
  }
  QPen pen(QBrush(gradient(r, shift, int(230 * std::min(1.0, strength)))), 1.4);
  p.setPen(pen);
  p.drawRoundedRect(r, radius, radius);
  p.restore();
}

// ------------------------------------------------------------------ base animada
Animated::Animated(QWidget* parent) : QWidget(parent) {
  connect(&Fx::I(), &Fx::tick, this, [this](double t) { onTick(t); });
  connect(&Fx::I(), &Fx::changed, this, [this] {
    resync();
    update();
  });
}
Animated::~Animated() { Fx::I().release(this); }
void Animated::showEvent(QShowEvent* e) {
  QWidget::showEvent(e);
  resync();
}
void Animated::hideEvent(QHideEvent* e) {
  QWidget::hideEvent(e);
  Fx::I().release(this);
}
void Animated::resync() {
  if (isVisible() && wantsTicks() && Fx::I().animated()) Fx::I().acquire(this);
  else Fx::I().release(this);
  t_ = Fx::I().time();
}

// ------------------------------------------------------------------ linha
Line::Line(QWidget* parent) : Animated(parent) {
  setFixedHeight(2);
  setAttribute(Qt::WA_TransparentForMouseEvents);
}
void Line::paintEvent(QPaintEvent*) {
  QPainter p(this);
  if (!Fx::I().enabled()) { p.fillRect(rect(), theme::border); return; }
  p.fillRect(rect(), QBrush(gradient(rect(), Fx::I().animated() ? t_ * 0.06 : 0.0, 220)));
}

// ------------------------------------------------------------------ título
Title::Title(const QString& text, QWidget* parent, int pixelSize) : Animated(parent), text_(text) {
  font_ = QApplication::font();
  font_.setWeight(QFont::Bold);
  font_.setLetterSpacing(QFont::PercentageSpacing, 103);
  setPixelSize(pixelSize);
  setAttribute(Qt::WA_TransparentForMouseEvents);
}
void Title::setPixelSize(int px) {
  font_.setPixelSize(px);
  setFixedSize(sizeHint());
  update();
}
QSize Title::sizeHint() const {
  QFontMetrics fm(font_);
  return {fm.horizontalAdvance(text_) + 8, fm.height() + 8};
}
void Title::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  QFontMetrics fm(font_);
  QPainterPath path;
  path.addText(3, (height() + fm.ascent() - fm.descent()) / 2.0, font_, text_);
  QRectF r = path.boundingRect();
  if (!Fx::I().enabled()) {
    p.fillPath(path, theme::text);
    return;
  }
  bool anim = Fx::I().animated();
  QLinearGradient g(r.topLeft(), r.topRight());
  g.setColorAt(0, A2);
  g.setColorAt(1, B2);
  p.fillPath(path, g);
  if (anim) {  // reflexo que atravessa a palavra a cada ~7 s
    double ph = std::fmod(t_, 7.0) / 1.4;
    if (ph < 1) {
      double x = r.left() - 30 + ph * (r.width() + 60);
      QLinearGradient s(QPointF(x - 18, 0), QPointF(x + 18, 0));
      s.setColorAt(0, QColor(255, 255, 255, 0));
      s.setColorAt(0.5, QColor(255, 255, 255, 200));
      s.setColorAt(1, QColor(255, 255, 255, 0));
      p.fillPath(path, s);
    }
  }
}

// ------------------------------------------------------------------ halo
Halo::Halo(QWidget* container, bool pulse, double strength) : Animated(container), pulse_(pulse), strength_(strength) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setAttribute(Qt::WA_NoSystemBackground);
  container->installEventFilter(this);
  setGeometry(container->rect());
  raise();
}
void Halo::onTick(double t) {
  t_ = t;
  double dt = std::clamp(t - lastT_, 0.0, 0.1);
  lastT_ = t;
  fade_ += (fadeTarget_ - fade_) * std::min(1.0, dt * 12);
  if (std::abs(fade_ - fadeTarget_) < 0.01) fade_ = fadeTarget_;
  place();
  resync();
}
bool Halo::eventFilter(QObject* o, QEvent* e) {
  if (o == parentWidget() && (e->type() == QEvent::Resize || e->type() == QEvent::LayoutRequest)) {
    setGeometry(parentWidget()->rect());
    raise();
    place();
  }
  if (o == target_ && (e->type() == QEvent::Move || e->type() == QEvent::Resize || e->type() == QEvent::Show || e->type() == QEvent::Hide)) place();
  return false;
}
void Halo::setTarget(QWidget* w) {
  if (w == target_) return;
  if (target_) target_->removeEventFilter(this);
  QWidget* old = target_;
  target_ = w;
  if (w) w->installEventFilter(this);
  fadeTarget_ = w ? 1 : 0;
  lastT_ = Fx::I().time();
  if (w) {
    QRectF r = QRectF(w->mapTo(parentWidget(), QPoint(0, 0)), QSizeF(w->size()));
    if (!old || cur_.isNull() || !Fx::I().animated()) cur_ = from_ = to_ = r;
    else { from_ = cur_; to_ = r; moveT0_ = Fx::I().time(); }
  }
  if (!Fx::I().animated()) fade_ = fadeTarget_;
  raise();
  resync();
  place();
  update();
}
void Halo::place() {
  QRectF old = cur_;
  if (target_ && target_->isVisible()) {
    to_ = QRectF(target_->mapTo(parentWidget(), QPoint(0, 0)), QSizeF(target_->size()));
    if (moveT0_ >= 0 && Fx::I().animated()) {
      double k = std::clamp((Fx::I().time() - moveT0_) / 0.22, 0.0, 1.0);
      k = 1 - std::pow(1 - k, 3);
      cur_ = QRectF(from_.topLeft() + (to_.topLeft() - from_.topLeft()) * k, from_.size() + (to_.size() - from_.size()) * k);
      if (k >= 1) moveT0_ = -1;
    } else cur_ = to_;
  }
  update(old.united(cur_).adjusted(-12, -12, 12, 12).toAlignedRect());
}
void Halo::paintEvent(QPaintEvent*) {
  if (!Fx::I().enabled() || cur_.isNull() || fade_ <= 0.01) return;
  QPainter p(this);
  double s = strength_ * fade_;
  if (pulse_ && Fx::I().animated()) s *= 0.72 + 0.28 * std::sin(t_ * 2.6);
  glowRect(p, cur_.adjusted(1, 1, -1, -1), 8, s, Fx::I().animated() ? t_ * 0.05 : 0);
}

// ------------------------------------------------------------------ progresso
Progress::Progress(QWidget* parent) : Animated(parent) { setFixedSize(140, 6); }
void Progress::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor("#232830"));
  p.drawRoundedRect(r, 3, 3);
  double w = r.width() * 0.38;
  double x = Fx::I().animated() ? std::fmod(t_ * 0.9, 1.0) * (r.width() + w) - w : r.width() * 0.31;
  QRectF band(r.left() + x, r.top(), w, r.height());
  p.setClipRect(r);
  if (Fx::I().enabled()) {
    QLinearGradient g(band.topLeft(), band.topRight());
    g.setColorAt(0, QColor(42, 107, 255, 0));
    g.setColorAt(0.35, A2);
    g.setColorAt(0.75, B2);
    g.setColorAt(1, QColor(176, 77, 255, 0));
    p.setBrush(g);
  } else p.setBrush(theme::accent);
  p.drawRoundedRect(band, 3, 3);
}

// ------------------------------------------------------------------ coração
Heart::Heart(QWidget* parent) : QToolButton(parent) {
  setCursor(Qt::PointingHandCursor);
  setToolTip("Apoie o Fractomi ♥ — site, doação e projeto");
  setFixedSize(38, 34);
  connect(&Fx::I(), &Fx::tick, this, [this](double t) { t_ = t; update(); });
  connect(&Fx::I(), &Fx::changed, this, [this] {
    if (isVisible() && Fx::I().animated()) Fx::I().acquire(this); else Fx::I().release(this);
    update();
  });
}
Heart::~Heart() { Fx::I().release(this); }
void Heart::showEvent(QShowEvent* e) {
  QToolButton::showEvent(e);
  if (Fx::I().animated()) Fx::I().acquire(this);
}
void Heart::hideEvent(QHideEvent* e) {
  QToolButton::hideEvent(e);
  Fx::I().release(this);
}
void Heart::enterEvent(QEnterEvent* e) { hover_ = true; update(); QToolButton::enterEvent(e); }
void Heart::leaveEvent(QEvent* e) { hover_ = false; update(); QToolButton::leaveEvent(e); }
static QPainterPath heartPath(const QRectF& r) {
  QPainterPath h;
  double x = r.x(), y = r.y(), w = r.width(), hh = r.height();
  h.moveTo(x + w * 0.5, y + hh * 0.92);
  h.cubicTo(x + w * 0.1, y + hh * 0.62, x - w * 0.02, y + hh * 0.30, x + w * 0.22, y + hh * 0.12);
  h.cubicTo(x + w * 0.38, y + hh * 0.0, x + w * 0.5, y + hh * 0.14, x + w * 0.5, y + hh * 0.26);
  h.cubicTo(x + w * 0.5, y + hh * 0.14, x + w * 0.62, y + hh * 0.0, x + w * 0.78, y + hh * 0.12);
  h.cubicTo(x + w * 1.02, y + hh * 0.30, x + w * 0.9, y + hh * 0.62, x + w * 0.5, y + hh * 0.92);
  return h;
}
void Heart::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  if (hover_ || isDown()) {
    p.setPen(QColor("#303644"));
    p.setBrush(QColor("#262b35"));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
  }
  bool fx = Fx::I().enabled(), anim = Fx::I().animated();
  double beat = 0;
  if (anim) {  // batida dupla a cada 1,8 s
    double ph = std::fmod(t_, 1.8);
    auto bump = [](double x, double c) { double d = (x - c) / 0.12; return std::exp(-d * d); };
    beat = bump(ph, 0.15) + 0.7 * bump(ph, 0.48);
  }
  double s = 17 * (1 + 0.10 * beat + (hover_ ? 0.06 : 0));
  QRectF hr(width() / 2.0 - s / 2, height() / 2.0 - s / 2 + 0.5, s, s * 0.92);
  QPainterPath h = heartPath(hr);
  QLinearGradient g(hr.topLeft(), hr.bottomRight());
  g.setColorAt(0, fx ? QColor("#ff5fa8") : QColor("#ff6b8b"));
  g.setColorAt(1, fx ? B : QColor("#ff6b8b"));
  if (fx) {
    double gl = 0.45 + 0.4 * beat + (hover_ ? 0.3 : 0);
    for (int k = 3; k >= 1; --k) {
      QColor c("#ff4fb0");
      c.setAlphaF(std::min(1.0, gl * 0.16 / k * 2));
      p.setPen(QPen(c, k * 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.setBrush(Qt::NoBrush);
      p.drawPath(h);
    }
  }
  p.setPen(Qt::NoPen);
  p.setBrush(g);
  p.drawPath(h);
  p.setBrush(QColor(255, 255, 255, 90));
  p.drawEllipse(QRectF(hr.left() + hr.width() * 0.2, hr.top() + hr.height() * 0.18, hr.width() * 0.2, hr.height() * 0.16));
}

// ------------------------------------------------------------------ logotipo animado
static QImage blurred(const QImage& src, int steps) {
  QImage im = src;
  for (int i = 0; i < steps; ++i) im = im.scaled(im.size() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  for (int i = 0; i < steps; ++i) im = im.scaled(im.size() * 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  return im;
}
Logo::Logo(int size, QWidget* parent) : Animated(parent), size_(size) {
  setFixedSize(size, size);
  int n = int(size * 0.66 * devicePixelRatioF());
  QImage src(":/icon/fractomi-512.png");
  QImage icon = src.scaled(n, n, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  pm_ = QPixmap::fromImage(icon);
  pm_.setDevicePixelRatio(devicePixelRatioF());
  QImage pad(n * 2, n * 2, QImage::Format_ARGB32_Premultiplied);
  pad.fill(Qt::transparent);
  {
    QPainter q(&pad);
    q.drawImage(n / 2, n / 2, icon);
  }
  glow_ = QPixmap::fromImage(blurred(pad, 4));
  glow_.setDevicePixelRatio(devicePixelRatioF());
}
void Logo::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  bool fx = Fx::I().enabled(), anim = Fx::I().animated();
  double t = anim ? t_ : 0.8;
  QPointF c(width() / 2.0, height() / 2.0 + (anim ? std::sin(t * 1.3) * 4 : 0));
  if (fx) {  // aura
    QRadialGradient rg(c, size_ * 0.48);
    QColor a = A, b = B;
    a.setAlphaF(0.22 + (anim ? 0.08 * std::sin(t * 2.0) : 0));
    b.setAlphaF(0.10);
    rg.setColorAt(0, a);
    rg.setColorAt(0.55, b);
    rg.setColorAt(1, QColor(0, 0, 0, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(rg);
    p.drawEllipse(c, size_ * 0.48, size_ * 0.48);
    // partículas orbitando
    for (int i = 0; i < 10; ++i) {
      double ang = t * (0.35 + 0.04 * i) + i * 0.628;
      double rr = size_ * (0.40 + 0.04 * std::sin(t * 0.9 + i));
      QPointF q = c + QPointF(std::cos(ang) * rr, std::sin(ang) * rr * 0.55);
      QColor pc = i % 2 ? A2 : B2;
      pc.setAlphaF(0.35 + 0.35 * (0.5 + 0.5 * std::sin(t * 2.2 + i)));
      p.setBrush(pc);
      p.drawEllipse(q, 1.6 + (i % 3) * 0.6, 1.6 + (i % 3) * 0.6);
    }
  }
  p.save();
  p.translate(c);
  if (anim) p.rotate(std::sin(t * 0.8) * 4.0);
  QSizeF gs = QSizeF(glow_.size()) / glow_.devicePixelRatio();
  if (fx) {
    p.setOpacity(0.55 + (anim ? 0.35 * (0.5 + 0.5 * std::sin(t * 2.0)) : 0.2));
    p.drawPixmap(QPointF(-gs.width() / 2, -gs.height() / 2), glow_);
    p.setOpacity(1);
  }
  QSizeF ps = QSizeF(pm_.size()) / pm_.devicePixelRatio();
  QRectF ir(-ps.width() / 2, -ps.height() / 2, ps.width(), ps.height());
  p.drawPixmap(ir.topLeft(), pm_);
  if (anim) {  // reflexo diagonal recortado pelo ícone
    double ph = std::fmod(t, 4.5) / 1.6;
    if (ph < 1) {
      QImage sh(pm_.size(), QImage::Format_ARGB32_Premultiplied);
      sh.fill(Qt::transparent);
      QPainter q(&sh);
      double W = sh.width(), x = -W * 0.4 + ph * W * 1.8;
      QLinearGradient lg(QPointF(x - W * 0.12, 0), QPointF(x + W * 0.12, W * 0.25));
      lg.setColorAt(0, QColor(255, 255, 255, 0));
      lg.setColorAt(0.5, QColor(255, 255, 255, 170));
      lg.setColorAt(1, QColor(255, 255, 255, 0));
      q.fillRect(sh.rect(), lg);
      q.setCompositionMode(QPainter::CompositionMode_DestinationIn);
      q.drawPixmap(0, 0, pm_);
      q.end();
      sh.setDevicePixelRatio(pm_.devicePixelRatio());
      p.drawImage(ir.topLeft(), sh);
    }
  }
  p.restore();
}
}  // namespace neon
