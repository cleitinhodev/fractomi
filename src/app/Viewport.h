#pragma once
#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QTimer>
#include <unordered_map>
#include "Camera.h"
#include "Document.h"
#include "Renderer.h"

class Tool;
class QLabel;
class QFrame;
class QToolButton;

enum class NavPreset { Default, Blender, Maya, ZBrush };

class Viewport : public QOpenGLWidget {
  Q_OBJECT
 public:
  explicit Viewport(Document* doc, QWidget* parent = nullptr);
  ~Viewport() override;
  Camera cam;
  Renderer R;
  Document* doc;
  NavPreset preset = NavPreset::Default;
  bool inertia = true;
  bool orbitAroundCursor = true;
  ShadeMode shade = ShadeMode::Solid;
  bool showGrid = true;
  bool neonBackground = true;

  void setTool(Tool* t);
  Tool* tool() const { return tool_; }
  void frame(bool selectedOnly, bool animate = true);
  void viewFrom(const r3d::vec3& dir, bool animate = true);  // dir = de onde a câmera olha (para o alvo)
  void animateTo(const Camera& c, int ms = 320);
  void toggleOrtho();
  void ray(const QPointF& p, r3d::vec3& o, r3d::vec3& d) const;
  PickHit pickAt(const QPointF& p) const;
  bool project(const r3d::vec3& w, QPointF& s) const;
  float pixelSize(const r3d::vec3& at) const { return cam.pixelSize(at); }
  void toast(const QString& text, int kind = 0);
  void clearToasts();
  void setHintCard(const QString& title, const QString& body, const QString& icon);
  void setBottomBar(QWidget* w);
  void setTopBanner(QWidget* w) { topBanner_ = w; layoutOverlays(); }
  void layoutOverlaysPublic() { layoutOverlays(); }
  int paintCount_ = 0;  // quadros desenhados (autoteste: vista parada não redesenha)
  QString glInfo() const { return R.glInfo(); }
  bool glOk() const { return R.ok(); }
  QImage grabFrame() { return grabFramebuffer(); }
  void markDirty() { update(); }

 signals:
  void cameraMoved();
  void hoverChanged(int part);
  void glReady(bool ok, QString info);

 protected:
  void initializeGL() override;
  void resizeGL(int w, int h) override;
  void paintGL() override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
  void mouseDoubleClickEvent(QMouseEvent*) override;
  void wheelEvent(QWheelEvent*) override;
  void keyPressEvent(QKeyEvent*) override;
  void leaveEvent(QEvent*) override;
  void resizeEvent(QResizeEvent*) override;

 private:
  enum class Drag { None, Orbit, Pan, Zoom, PendingRmb, Tool };
  Drag drag_ = Drag::None;
  QPointF pressPos_, lastPos_;
  Qt::MouseButton dragBtn_ = Qt::NoButton;
  r3d::vec3 pivot_{0};
  bool pivotHit_ = false;
  Tool* tool_ = nullptr;
  std::unordered_map<int, GpuMesh> gpu_;
  int hover_ = -1;
  // inércia e animação
  QTimer anim_;
  QElapsedTimer animClock_, velClock_;
  bool animating_ = false;
  Camera animFrom_, animTo_;
  int animMs_ = 300;
  r3d::vec2 orbitVel_{0};
  bool coasting_ = false;
  // cubo de vista
  int cubeHover_ = -1;
  QRectF cubeRect() const;
  int cubeHit(const QPointF& p, r3d::vec3* dir) const;
  void paintCube(QPainter& p);
  // sobreposições
  QFrame* hintCard_ = nullptr;
  QLabel *hintTitle_ = nullptr, *hintBody_ = nullptr, *hintIcon_ = nullptr;
  QWidget* bottomBar_ = nullptr;
  QWidget* topBanner_ = nullptr;
  QWidget* navBox_ = nullptr;
  QList<QWidget*> toasts_;
  void layoutOverlays();
  void syncGpu();
  bool navFor(QMouseEvent* e, Drag& out) const;
  void tick();
  void updateHover(const QPointF& p);
  void startPivot(const QPointF& p);
};
