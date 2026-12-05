#include <QOpenGLFunctions>
#include <QOpenGLContext>
#include "Viewport.h"
#include <QAbstractButton>
#include <QApplication>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <cmath>
#include "Theme.h"
#include "Tool.h"

using namespace r3d;

Viewport::Viewport(Document* d, QWidget* parent) : QOpenGLWidget(parent), doc(d) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumSize(320, 240);
  cam.lookAt(vec3(0, 0, 60), vec3(170, -260, 170));
  anim_.setInterval(15);
  connect(&anim_, &QTimer::timeout, this, &Viewport::tick);
  connect(doc, &Document::changed, this, [this] { update(); });
  connect(doc, &Document::selectionChanged, this, [this] { update(); });

  // cartão de dicas (canto superior esquerdo)
  hintCard_ = new QFrame(this);
  hintCard_->setObjectName("hintCard");
  auto* hv = new QVBoxLayout(hintCard_);
  hv->setContentsMargins(14, 10, 10, 12);
  hv->setSpacing(4);
  auto* hh = new QHBoxLayout;
  hintIcon_ = new QLabel;
  hh->addWidget(hintIcon_);
  hintTitle_ = new QLabel;
  hintTitle_->setStyleSheet("font-weight:600;font-size:13.5px;");
  hh->addWidget(hintTitle_, 1);
  auto* close = new QToolButton;
  close->setIcon(theme::icon("x", theme::text2, 14));
  close->setToolTip("Esconder dica");
  close->setCursor(Qt::PointingHandCursor);
  connect(close, &QToolButton::clicked, hintCard_, &QWidget::hide);
  hh->addWidget(close);
  hv->addLayout(hh);
  hintBody_ = new QLabel;
  hintBody_->setWordWrap(true);
  hintBody_->setTextFormat(Qt::RichText);
  hintBody_->setStyleSheet("color:#b9c0cc;font-size:12.5px;line-height:140%;");
  hintBody_->setFixedWidth(300);
  hv->addWidget(hintBody_);
  hintCard_->hide();

  // botões de navegação (abaixo do cubo)
  navBox_ = new QWidget(this);
  auto* nv = new QVBoxLayout(navBox_);
  nv->setContentsMargins(0, 0, 0, 0);
  nv->setSpacing(4);
  auto mk = [&](const QString& ic, const QString& tip, std::function<void()> fn) {
    auto* b = new QToolButton;
    b->setIcon(theme::icon(ic, theme::text2, 18));
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet("QToolButton{background:rgba(26,29,35,210);border:1px solid #2b303a;border-radius:9px;padding:6px;}"
                     "QToolButton:hover{background:#262b35;border-color:#3a4252;}");
    connect(b, &QToolButton::clicked, this, fn);
    nv->addWidget(b);
  };
  mk("frame", "Enquadrar seleção (F)", [this] { frame(true); });
  mk("cube", "Ver tudo (Home)", [this] { frame(false); });
  mk("layers", "Perspectiva / Ortográfica (5)", [this] { toggleOrtho(); });
}

Viewport::~Viewport() {
  makeCurrent();
  for (auto& [id, g] : gpu_) R.release(g);
  doneCurrent();
}

void Viewport::initializeGL() {
  bool ok = R.init();
  emit glReady(ok, R.glInfo());
}

void Viewport::resizeGL(int w, int h) { R.resize(w, h); }

void Viewport::resizeEvent(QResizeEvent* e) {
  QOpenGLWidget::resizeEvent(e);
  layoutOverlays();
}

void Viewport::layoutOverlays() {
  if (hintCard_->isVisible()) { hintCard_->adjustSize(); hintCard_->move(14, 14); }
  QRectF cr = cubeRect();
  navBox_->adjustSize();
  navBox_->move(int(cr.center().x() - navBox_->width() / 2.0), int(cr.bottom() + 8));
  if (bottomBar_) {
    // barra flutuante: se não couber na largura da vista (painéis alargados), os botões com ícone ficam só com o ícone
    const auto btns = bottomBar_->findChildren<QAbstractButton*>();
    for (QAbstractButton* b : btns)
      if (b->property("fullText").isValid() && b->text().isEmpty()) b->setText(b->property("fullText").toString());
    bottomBar_->adjustSize();
    // 1º encolhe os botões secundários; os marcados com "keepText" (Prévia, Recortar…) só se ainda não couber
    for (int pass = 0; pass < 2 && bottomBar_->width() > width() - 16; ++pass) {
      for (QAbstractButton* b : btns)
        if (!b->icon().isNull() && !b->text().isEmpty() && (pass == 1 || !b->property("keepText").toBool())) {
          b->setProperty("fullText", b->text());
          if (b->toolTip().isEmpty() || b->property("autoTip").toBool()) {
            b->setToolTip(b->text());
            b->setProperty("autoTip", true);
          }
          b->setText(QString());
        }
      bottomBar_->adjustSize();
    }
    bottomBar_->move((width() - bottomBar_->width()) / 2, height() - bottomBar_->height() - 16);
  }
  if (topBanner_ && topBanner_->isVisible()) {
    topBanner_->setMaximumWidth(std::min(620, width() - 40));
    topBanner_->adjustSize();
    int x = (width() - topBanner_->width()) / 2, y = 44;
    QRect hc = hintCard_->isVisible() ? hintCard_->geometry() : QRect();
    if (!hc.isNull() && x < hc.right() + 12) {
      if (hc.right() + 12 + topBanner_->width() <= width() - 70) x = hc.right() + 12;  // ao lado do cartão de dica
      else y = hc.bottom() + 10;  // embaixo dele
    }
    topBanner_->move(x, y);
    topBanner_->raise();
  }
  // avisos: no rodapé, acima da barra de ações, o mais novo embaixo
  int y = height() - 16 - (bottomBar_ && bottomBar_->isVisible() ? bottomBar_->height() + 12 : 0);
  for (int k = int(toasts_.size()) - 1; k >= 0; --k) {
    auto* t = toasts_[k];
    t->adjustSize();
    y -= t->height();
    t->move((width() - t->width()) / 2, y);
    y -= 8;
  }
}

void Viewport::setHintCard(const QString& title, const QString& body, const QString& icon) {
  hintTitle_->setText(title);
  hintBody_->setText(body);
  hintIcon_->setPixmap(theme::pixmap(icon, theme::accent, 18));
  hintCard_->setVisible(!body.isEmpty());
  layoutOverlays();
}

void Viewport::setBottomBar(QWidget* w) {
  if (bottomBar_ && bottomBar_ != w) bottomBar_->hide();
  bottomBar_ = w;
  if (w) {
    w->setParent(this);
    w->show();
    w->raise();
  }
  layoutOverlays();
}

void Viewport::clearToasts() {
  for (auto* t : toasts_) { t->hide(); t->deleteLater(); }
  toasts_.clear();
  layoutOverlays();
}

void Viewport::toast(const QString& text, int kind) {
  auto* l = new QLabel(this);
  QString col = kind == 1 ? "#3ecf8e" : kind == 2 ? "#f5b544" : kind == 3 ? "#ff5d6c" : "#5b8cff";
  l->setText(text);
  l->setWordWrap(true);
  l->setMaximumWidth(520);
  l->setStyleSheet(QString("QLabel{background:rgba(18,20,26,235);border:1px solid #343b49;border-left:3px solid %1;"
                           "border-radius:10px;padding:9px 14px;font-size:13px;}").arg(col));
  auto* eff = new QGraphicsOpacityEffect(l);
  eff->setOpacity(0);
  l->setGraphicsEffect(eff);
  l->show();
  toasts_.append(l);
  while (toasts_.size() > 3) { auto* o = toasts_.takeFirst(); o->hide(); o->deleteLater(); }
  layoutOverlays();
  auto* in = new QPropertyAnimation(eff, "opacity", l);
  in->setDuration(160);
  in->setStartValue(0.0);
  in->setEndValue(1.0);
  in->start(QAbstractAnimation::DeleteWhenStopped);
  int life = 2600 + text.size() * 30;
  QTimer::singleShot(life, l, [this, l, eff] {
    auto* out = new QPropertyAnimation(eff, "opacity", l);
    out->setDuration(380);
    out->setStartValue(1.0);
    out->setEndValue(0.0);
    connect(out, &QPropertyAnimation::finished, this, [this, l] {
      toasts_.removeAll(l);
      l->deleteLater();
      layoutOverlays();
    });
    out->start(QAbstractAnimation::DeleteWhenStopped);
  });
}

void Viewport::setTool(Tool* t) {
  tool_ = t;
  drag_ = Drag::None;
  update();
}

void Viewport::syncGpu() {
  std::unordered_map<int, bool> alive;
  for (auto& p : doc->parts()) {
    alive[p.id] = true;
    GpuMesh& g = gpu_[p.id];
    if (g.version != p.version) {
      R.upload(g, *p.mesh);
      g.version = p.version;
    }
  }
  for (auto it = gpu_.begin(); it != gpu_.end();) {
    if (!alive.count(it->first)) { R.release(it->second); it = gpu_.erase(it); }
    else ++it;
  }
}

void Viewport::paintGL() {
  ++paintCount_;
  if (!R.ok()) {
    QPainter p(this);
    p.fillRect(rect(), theme::bg);
    p.setPen(theme::bad);
    p.drawText(rect(), Qt::AlignCenter, "OpenGL 3.3 indisponível neste computador.\n" + R.glInfo());
    return;
  }
  syncGpu();
  R.dpr = float(devicePixelRatioF());
  cam.w = width();
  cam.h = height();
  AABB all = doc->bounds();
  cam.sceneRadius = std::max(all.valid() ? all.diag() * 0.5f : 100.0f, 50.0f);
  R.beginFrame(cam, defaultFramebufferObject());
  R.neonBg = neonBackground;
  R.drawBackground();
  float gridExt = std::max({cam.dist * 8.0f, cam.sceneRadius * 6.0f, 400.0f});
  if (showGrid && shade == ShadeMode::XRay) R.drawGrid(gridExt);
  if (shade != ShadeMode::XRay)
    for (int i = 0; i < doc->count(); ++i)
      if (doc->part(i)->visible) R.drawShadow(doc->part(i)->mesh->bbox());
  int hov = tool_ ? tool_->hoverPart() : -1;
  for (int i = 0; i < doc->count(); ++i) {
    const Part* p = doc->part(i);
    if (!p->visible) continue;
    const GpuMesh* g = tool_ ? tool_->overrideGpu(i) : nullptr;
    if (!g) g = &gpu_[p->id];
    QColor c = p->color;
    mat4 xf;
    bool hasX = tool_ && tool_->previewXform(i, xf);
    R.drawMesh(*g, c, shade, i == hov ? 1.0f : 0.0f, 1.0f, hasX ? &xf : nullptr);
  }
  if (showGrid && shade != ShadeMode::XRay) R.drawGrid(gridExt);
  if (!doc->selection().empty()) {
    R.beginOutlineMask();
    for (int i : doc->selection()) {
      const Part* p = doc->part(i);
      if (!p || !p->visible) continue;
      const GpuMesh* g = tool_ ? tool_->overrideGpu(i) : nullptr;
      mat4 xf;
      bool hasX = tool_ && tool_->previewXform(i, xf);
      R.drawMaskMesh(g ? *g : gpu_[p->id], hasX ? &xf : nullptr);
    }
    R.endOutlineMask(theme::accent, 2.0f);
  }
  if (tool_) tool_->drawGL(R);
  // alfa do quadro fica = 1: todas as misturas usam glBlendFuncSeparate(…, ONE, ONE_MINUS_SRC_ALPHA)
  R.resetState();

  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  if (doc->count() == 0) {
    p.setPen(QColor("#6b7383"));
    QFont f = font();
    if (f.pointSizeF() > 0) f.setPointSizeF(f.pointSizeF() * 1.25);
    else f.setPixelSize(int(f.pixelSize() * 1.25));
    p.setFont(f);
    p.drawText(rect().adjusted(0, 0, 0, -40), Qt::AlignCenter,
               "Arraste um arquivo 3D para cá\nou use  Abrir  /  Exemplo  na barra superior");
  }
  if (tool_) tool_->paint(p);
  if ((drag_ == Drag::Orbit || coasting_) && pivotHit_) {
    QPointF s;
    if (project(pivot_, s)) {
      p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
      p.setBrush(QColor(91, 140, 255, 160));
      p.drawEllipse(s, 4.5, 4.5);
    }
  }
  paintCube(p);
}

// ---------------- câmera ----------------
void Viewport::ray(const QPointF& p, vec3& o, vec3& d) const { cam.ray(float(p.x()), float(p.y()), o, d); }
PickHit Viewport::pickAt(const QPointF& p) const {
  vec3 o, d;
  ray(p, o, d);
  return doc->pick(o, d);
}
bool Viewport::project(const vec3& w, QPointF& s) const {
  float x, y;
  if (!cam.project(w, x, y)) return false;
  s = QPointF(x, y);
  return true;
}

void Viewport::animateTo(const Camera& c, int ms) {
  animFrom_ = cam;
  animTo_ = c;
  animTo_.w = cam.w;
  animTo_.h = cam.h;
  animMs_ = ms;
  animating_ = true;
  coasting_ = false;
  animClock_.start();
  anim_.start();
}

void Viewport::frame(bool selectedOnly, bool animate) {
  AABB b = doc->bounds(selectedOnly && !doc->selection().empty());
  if (!b.valid()) b = doc->bounds(false);
  if (!b.valid()) { b.add(vec3(-50, -50, 0)); b.add(vec3(50, 50, 100)); }
  float r = std::max(b.diag() * 0.5f, 1.0f);
  float a = float(width()) / std::max(1, height());
  float half = glm::radians(cam.fovY * 0.5f);
  float hfov = std::atan(std::tan(half) * std::min(a, 1.0f));
  float d = r / std::sin(hfov) * 1.08f;
  Camera c = cam;
  c.setTargetDist(b.center(), d);
  if (animate) animateTo(c); else { cam = c; update(); }
}

void Viewport::viewFrom(const vec3& dir, bool animate) {
  vec3 f = -glm::normalize(dir);
  Camera c = cam;
  vec3 t = cam.target();
  c.pitch = glm::degrees(std::asin(std::clamp(f.z, -1.0f, 1.0f)));
  c.pitch = std::clamp(c.pitch, -89.5f, 89.5f);
  if (std::abs(f.z) < 0.999f) c.yaw = glm::degrees(std::atan2(f.x, f.y));
  else c.yaw = std::round(cam.yaw / 90.0f) * 90.0f;
  c.setTargetDist(t, cam.dist);
  if (animate) animateTo(c, 360); else { cam = c; update(); }
}

void Viewport::toggleOrtho() {
  cam.ortho = !cam.ortho;
  toast(cam.ortho ? "Vista ortográfica" : "Vista em perspectiva");
  update();
}

void Viewport::tick() {
  if (animating_) {
    float t = std::min(1.0f, animClock_.elapsed() / float(animMs_));
    float e = 1 - std::pow(1 - t, 3.0f);
    Camera c = lerpCamera(animFrom_, animTo_, e);
    c.w = cam.w; c.h = cam.h; c.ortho = animTo_.ortho;
    cam = c;
    if (t >= 1) { animating_ = false; }
    emit cameraMoved();
    update();
  } else if (coasting_) {
    cam.orbit(orbitVel_.x, orbitVel_.y, pivot_);
    orbitVel_ *= 0.9f;
    if (glm::length(orbitVel_) < 0.03f) coasting_ = false;
    emit cameraMoved();
    update();
  }
  if (!animating_ && !coasting_) anim_.stop();
}

void Viewport::startPivot(const QPointF& p) {
  PickHit h = orbitAroundCursor ? pickAt(p) : PickHit();
  if (h.ok()) { pivot_ = h.hit.p; pivotHit_ = true; }
  else {
    pivotHit_ = false;
    AABB b = doc->bounds(!doc->selection().empty());
    if (b.valid() && glm::dot(b.center() - cam.eye, cam.forward()) > 0) pivot_ = b.center();
    else pivot_ = cam.target();
  }
}

bool Viewport::navFor(QMouseEvent* e, Drag& out) const {
  auto b = e->button();
  auto m = e->modifiers();
  bool alt = m & Qt::AltModifier, shift = m & Qt::ShiftModifier, ctrl = m & Qt::ControlModifier;
  switch (preset) {
    case NavPreset::Default:
      if (b == Qt::RightButton) { out = shift ? Drag::Pan : ctrl ? Drag::Zoom : Drag::PendingRmb; return true; }
      if (b == Qt::MiddleButton) { out = shift ? Drag::Orbit : ctrl ? Drag::Zoom : Drag::Pan; return true; }
      if (b == Qt::LeftButton && alt) { out = shift ? Drag::Pan : Drag::Orbit; return true; }
      return false;
    case NavPreset::Blender:
      if (b == Qt::MiddleButton) { out = shift ? Drag::Pan : ctrl ? Drag::Zoom : Drag::Orbit; return true; }
      if (b == Qt::LeftButton && alt) { out = shift ? Drag::Pan : Drag::Orbit; return true; }
      return false;
    case NavPreset::Maya:
      if (alt && b == Qt::LeftButton) { out = Drag::Orbit; return true; }
      if (alt && b == Qt::MiddleButton) { out = Drag::Pan; return true; }
      if (alt && b == Qt::RightButton) { out = Drag::Zoom; return true; }
      if (b == Qt::MiddleButton) { out = Drag::Pan; return true; }
      return false;
    case NavPreset::ZBrush:
      if (b == Qt::RightButton) { out = alt ? Drag::Pan : ctrl ? Drag::Zoom : Drag::PendingRmb; return true; }
      if (b == Qt::MiddleButton) { out = Drag::Pan; return true; }
      return false;
  }
  return false;
}

void Viewport::mousePressEvent(QMouseEvent* e) {
  setFocus();
  coasting_ = false;
  pressPos_ = lastPos_ = e->position();
  dragBtn_ = e->button();
  if (e->button() == Qt::LeftButton) {
    vec3 dir;
    if (cubeHit(e->position(), &dir) >= 0) { viewFrom(dir); return; }
  }
  Drag nav;
  if (navFor(e, nav)) {
    drag_ = nav;
    startPivot(e->position());
    velClock_.start();
    orbitVel_ = vec2(0);
    return;
  }
  if (tool_ && tool_->press(e)) { drag_ = Drag::Tool; update(); return; }
  if (preset == NavPreset::ZBrush && e->button() == Qt::LeftButton) {
    auto m = e->modifiers();
    drag_ = (m & Qt::AltModifier) ? Drag::Pan : (m & Qt::ControlModifier) ? Drag::Zoom : Drag::Orbit;
    startPivot(e->position());
    velClock_.start();
  }
}

void Viewport::mouseMoveEvent(QMouseEvent* e) {
  QPointF pos = e->position();
  QPointF d = pos - lastPos_;
  switch (drag_) {
    case Drag::PendingRmb:
      if ((pos - pressPos_).manhattanLength() < 4) break;
      drag_ = Drag::Orbit;
      [[fallthrough]];
    case Drag::Orbit: {
      vec2 dv(float(d.x()) * 0.32f, float(-d.y()) * 0.32f);
      cam.orbit(dv.x, dv.y, pivot_);
      float dt = std::max<qint64>(velClock_.restart(), 1);
      orbitVel_ = dv * std::min(1.0f, 16.0f / dt);
      emit cameraMoved();
      update();
      break;
    }
    case Drag::Pan:
      cam.pan(float(d.x()), float(d.y()), pivot_);
      emit cameraMoved();
      update();
      break;
    case Drag::Zoom: {
      float f = std::exp(float(d.y()) * 0.006f);
      cam.zoom(f, float(pressPos_.x()), float(pressPos_.y()), pivotHit_ ? &pivot_ : nullptr);
      emit cameraMoved();
      update();
      break;
    }
    case Drag::Tool:
      if (tool_) tool_->move(e);
      update();
      break;
    case Drag::None: {
      if (tool_ && tool_->move(e)) update();
      vec3 dir;
      int ch = cubeHit(pos, &dir);
      if (ch != cubeHover_) { cubeHover_ = ch; update(); }
      setCursor(ch >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
      break;
    }
  }
  lastPos_ = pos;
}

void Viewport::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() != dragBtn_) return;
  Drag was = drag_;
  drag_ = Drag::None;
  if (was == Drag::PendingRmb) {
    if (tool_) tool_->rightClick(e);
  } else if (was == Drag::Tool) {
    if (tool_) tool_->release(e);
  } else if (was == Drag::Orbit && inertia && velClock_.elapsed() < 60 && glm::length(orbitVel_) > 0.35f) {
    coasting_ = true;
    anim_.start();
  }
  update();
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* e) {
  if (tool_ && tool_->doubleClick(e)) { update(); return; }
  if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && (e->modifiers() & Qt::AltModifier))) {
    PickHit h = pickAt(e->position());
    if (h.ok()) { Camera c = cam; c.setTargetDist(h.hit.p, glm::distance(cam.eye, h.hit.p)); animateTo(c, 260); }
  }
}

void Viewport::wheelEvent(QWheelEvent* e) {
  if (tool_ && tool_->wheel(e)) { update(); return; }
  float steps = e->angleDelta().y() / 120.0f;
  if (steps == 0 && !e->pixelDelta().isNull()) steps = e->pixelDelta().y() / 50.0f;
  if (steps == 0) return;
  float f = std::pow(0.86f, steps);
  PickHit h = pickAt(e->position());
  vec3 hp = h.hit.p;
  cam.zoom(f, float(e->position().x()), float(e->position().y()), h.ok() ? &hp : nullptr);
  coasting_ = false;
  emit cameraMoved();
  update();
}

void Viewport::keyPressEvent(QKeyEvent* e) {
  if (tool_ && tool_->key(e)) { update(); return; }
  bool ctrl = e->modifiers() & Qt::ControlModifier;
  switch (e->key()) {
    case Qt::Key_F: frame(true); return;
    case Qt::Key_Home: frame(false); return;
    case Qt::Key_5: toggleOrtho(); return;
    case Qt::Key_1: viewFrom(ctrl ? vec3(0, 1, 0) : vec3(0, -1, 0)); return;
    case Qt::Key_3: viewFrom(ctrl ? vec3(-1, 0, 0) : vec3(1, 0, 0)); return;
    case Qt::Key_7: viewFrom(ctrl ? vec3(0, 0, -1) : vec3(0, 0, 1)); return;
    case Qt::Key_0: viewFrom(vec3(0.6f, -0.9f, 0.6f)); return;
    default: QOpenGLWidget::keyPressEvent(e);
  }
}

void Viewport::leaveEvent(QEvent*) { cubeHover_ = -1; update(); }

// ---------------- cubo de vista ----------------
namespace {
struct CubeFace { vec3 n, u, v; const char* label; };
const CubeFace kFaces[6] = {
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, "FRENTE"}, {{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}, "TRÁS"},
    {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, "DIR"},     {{-1, 0, 0}, {0, -1, 0}, {0, 0, 1}, "ESQ"},
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, "TOPO"},    {{0, 0, -1}, {1, 0, 0}, {0, -1, 0}, "BASE"}};
}

QRectF Viewport::cubeRect() const { return QRectF(width() - 128, 12, 116, 116); }

int Viewport::cubeHit(const QPointF& p, vec3* dir) const {
  QRectF r = cubeRect();
  if (!r.contains(p)) return -1;
  mat3 R = mat3(cam.view());
  QPointF c = r.center();
  float s = 30;
  struct F { int i; float z; QPolygonF poly; };
  std::vector<F> vis;
  for (int i = 0; i < 6; ++i) {
    vec3 n = R * kFaces[i].n;
    if (n.z <= 0.02f) continue;
    QPolygonF poly;
    vec3 corners[4] = {kFaces[i].n - kFaces[i].u - kFaces[i].v, kFaces[i].n + kFaces[i].u - kFaces[i].v,
                       kFaces[i].n + kFaces[i].u + kFaces[i].v, kFaces[i].n - kFaces[i].u + kFaces[i].v};
    for (auto& k : corners) { vec3 q = R * k; poly << QPointF(c.x() + q.x * s, c.y() - q.y * s); }
    vis.push_back({i, n.z, poly});
  }
  std::sort(vis.begin(), vis.end(), [](const F& a, const F& b) { return a.z > b.z; });
  for (auto& f : vis) {
    if (!f.poly.containsPoint(p, Qt::OddEvenFill)) continue;
    QTransform T;
    QPolygonF sq;
    sq << QPointF(0, 100) << QPointF(100, 100) << QPointF(100, 0) << QPointF(0, 0);
    if (!QTransform::quadToQuad(f.poly, sq, T)) continue;
    QPointF l = T.map(p);
    float su = float(l.x()) / 50 - 1, sv = 1 - float(l.y()) / 50;
    int iu = su > 0.5f ? 1 : su < -0.5f ? -1 : 0, iv = sv > 0.5f ? 1 : sv < -0.5f ? -1 : 0;
    if (dir) *dir = glm::normalize(kFaces[f.i].n + kFaces[f.i].u * float(iu) + kFaces[f.i].v * float(iv));
    return f.i * 9 + (iu + 1) * 3 + (iv + 1);
  }
  return -1;
}

void Viewport::paintCube(QPainter& p) {
  QRectF r = cubeRect();
  mat3 R = mat3(cam.view());
  QPointF c = r.center();
  float s = 30;
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  QRadialGradient g(c, 62);
  g.setColorAt(0, QColor(40, 46, 58, 120));
  g.setColorAt(1, QColor(40, 46, 58, 0));
  p.setBrush(g);
  p.drawEllipse(c, 62, 62);
  // eixos
  const vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  const QColor acol[3] = {QColor("#ff5d6c"), QColor("#7ed56f"), QColor("#6fa8ff")};
  const char* an[3] = {"X", "Y", "Z"};
  vec3 o = R * vec3(-1.25f, -1.25f, -1.25f);
  struct F { int i; float z; };
  std::vector<F> vis;
  for (int i = 0; i < 6; ++i) {
    vec3 n = R * kFaces[i].n;
    if (n.z > 0.02f) vis.push_back({i, n.z});
  }
  std::sort(vis.begin(), vis.end(), [](const F& a, const F& b) { return a.z < b.z; });
  QFont f = p.font();
  f.setPixelSize(11);
  f.setBold(true);
  f.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
  for (auto& vf : vis) {
    const CubeFace& cf = kFaces[vf.i];
    QPolygonF poly;
    vec3 corners[4] = {cf.n - cf.u - cf.v, cf.n + cf.u - cf.v, cf.n + cf.u + cf.v, cf.n - cf.u + cf.v};
    for (auto& k : corners) { vec3 q = R * k; poly << QPointF(c.x() + q.x * s, c.y() - q.y * s); }
    float shade = 0.55f + 0.45f * vf.z;
    QColor base = QColor::fromRgbF(0.17f * shade + 0.03f, 0.19f * shade + 0.03f, 0.24f * shade + 0.04f, 0.95f);
    p.setBrush(base);
    p.setPen(QPen(QColor(90, 100, 120, 200), 1));
    p.drawPolygon(poly);
    QTransform T;
    QPolygonF sq;
    sq << QPointF(0, 100) << QPointF(100, 100) << QPointF(100, 0) << QPointF(0, 0);
    if (!QTransform::quadToQuad(sq, poly, T)) continue;
    if (cubeHover_ >= 0 && cubeHover_ / 9 == vf.i) {
      int iu = (cubeHover_ % 9) / 3 - 1, iv = (cubeHover_ % 3) - 1;
      auto span = [](int k) { return k < 0 ? std::pair<float, float>(0, 25) : k > 0 ? std::pair<float, float>(75, 100) : std::pair<float, float>(25, 75); };
      auto [u0, u1] = span(iu);
      auto [v0, v1] = span(iv);
      QPolygonF sub = T.map(QPolygonF(QRectF(QPointF(u0, 100 - v1), QPointF(u1, 100 - v0))));
      p.setBrush(QColor(91, 140, 255, 190));
      p.setPen(Qt::NoPen);
      p.drawPolygon(sub);
    }
    p.save();
    p.setTransform(T, true);
    p.setFont(f);
    p.setPen(QColor(230, 233, 240, int(120 + 135 * vf.z)));
    QFont ff = f;
    ff.setPixelSize(strlen(cf.label) > 4 ? 17 : 20);
    p.setFont(ff);
    p.drawText(QRectF(0, 0, 100, 100), Qt::AlignCenter, QString::fromUtf8(cf.label));
    p.restore();
  }
  for (int i = 0; i < 3; ++i) {
    vec3 e = o + R * (axes[i] * 0.9f);
    QPointF a(c.x() + o.x * s, c.y() - o.y * s), b(c.x() + e.x * s, c.y() - e.y * s);
    p.setPen(QPen(acol[i], 2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    QFont af = f;
    af.setPixelSize(10);
    p.setFont(af);
    p.drawText(QRectF(b.x() - 8, b.y() - 8, 16, 16), Qt::AlignCenter, an[i]);
  }
  p.restore();
}
