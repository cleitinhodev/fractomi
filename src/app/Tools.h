#pragma once
#include <functional>
#include <memory>
#include "Gizmo.h"
#include "Tool.h"
#include "core/Connectors.h"
#include "core/Cuts.h"
#include "core/Sculpt.h"
#include "core/SurfaceCut.h"

class NumField;
class Vec3Field;
class SliderField;
class Toggle;
class Segmented;
class QLabel;
class QPushButton;

/// Parâmetros de encaixe (snap) compartilhados
struct SnapSettings { bool on = false; float step = 1.0f; float angle = 15.0f; };
SnapSettings& snapSettings();

// ---------------------------------------------------------------- Selecionar / transformar
class SelectTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "select"; }
  QString title() const override { return "Selecionar e mover"; }
  QString iconName() const override { return "select"; }
  QString shortcut() const override { return "V"; }
  QString tip() const override { return "Clique para selecionar peças; arraste as setas para mover, os anéis para girar."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool rightClick(QMouseEvent*) override;
  bool key(QKeyEvent*) override;
  void paint(QPainter&) override;
  int hoverPart() const override { return hover_; }
  bool previewXform(int i, r3d::mat4& m) const override;
  void selectionChanged() override;
  void docChanged() override;
  void transformSelection(const r3d::mat4& M, const QString& label);

 protected:
  QWidget* createPanel() override;

 private:
  Gizmo giz_;
  int hover_ = -1;
  bool dragging_ = false;
  r3d::mat4 preview_{1};
  r3d::vec3 pivot_{0};
  // modal G/R/S
  char modal_ = 0;
  int lock_ = -1;
  QString typed_;
  QPointF modalStart_, modalCur_;
  void updatePanel();
  void updateGizmo();
  r3d::mat4 modalMatrix() const;
  void finishModal(bool apply);
  Segmented* modeSeg_ = nullptr;
  Vec3Field *pos_ = nullptr, *size_ = nullptr, *rot_ = nullptr;
  Toggle* uniform_ = nullptr;
  QLabel* selInfo_ = nullptr;
};

// ---------------------------------------------------------------- Corte por plano
class PlaneTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "plane"; }
  QString title() const override { return "Corte por plano"; }
  QString iconName() const override { return "plane"; }
  QString shortcut() const override { return "P"; }
  QString tip() const override { return "Plano ajustável (posição, ângulo, tamanho e curvatura) que divide a peça em duas."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool key(QKeyEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void docChanged() override;
  void apply();

 protected:
  QWidget* createPanel() override;

 private:
  r3d::vec3 origin_{0}, euler_{0};
  float w_ = 100, h_ = 100, bx_ = 0, by_ = 0;
  bool placed_ = false;
  int targetId_ = -1;
  Gizmo giz_;
  int handle_ = -1;  // 100+ = cantos, 200+ = curvatura
  QPointF dragStart_;
  r3d::vec3 startOrigin_, startEuler_;
  float startW_, startH_, startBx_, startBy_;
  GpuMesh ghost_;
  bool ghostDirty_ = true;
  r3d::mat4 xform() const;
  void place(int partIndex);
  void syncPanel();
  void changed();
  int handleAt(const QPointF& p) const;
  std::vector<r3d::vec3> outline() const;
  Vec3Field *pos_ = nullptr, *rot_ = nullptr;
  NumField *w_f = nullptr, *h_f = nullptr, *gap_ = nullptr;
  SliderField *bx_f = nullptr, *by_f = nullptr;
  QLabel* target_ = nullptr;
  QPushButton* apply_ = nullptr;
  Toggle* xray_ = nullptr;
};

// ---------------------------------------------------------------- Corte circular
class CircleTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "circle"; }
  QString title() const override { return "Corte circular / furo"; }
  QString iconName() const override { return "circle"; }
  QString shortcut() const override { return "C"; }
  QString tip() const override { return "Cilindro ou esfera que recorta um furo ou um miolo redondo."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool key(QKeyEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void docChanged() override;
  void apply();

 protected:
  QWidget* createPanel() override;

 private:
  r3d::vec3 origin_{0}, dir_{0, 0, -1};
  float radius_ = 5, depth_ = 20;
  bool through_ = true, sphere_ = false, keepCore_ = true, placed_ = false;
  int targetId_ = -1;
  Gizmo giz_;
  int handle_ = -1;  // 50 raio, 51 profundidade
  GpuMesh ghost_;
  bool ghostDirty_ = true;
  r3d::mat4 xform() const;
  float effDepth() const;
  void syncPanel();
  void changed();
  Vec3Field* pos_ = nullptr;
  NumField *r_f = nullptr, *d_f = nullptr;
  Toggle *through_t = nullptr, *core_t = nullptr;
  Segmented* kind_ = nullptr;
  QLabel* target_ = nullptr;
};

// ---------------------------------------------------------------- Contorno / laço na superfície
class ContourTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "contour"; }
  QString title() const override { return "Contorno na superfície"; }
  QString iconName() const override { return "contour"; }
  QString shortcut() const override { return "L"; }
  QString tip() const override { return "Desenhe sobre a peça (pontos ou laço livre). Só corta quando o contorno estiver fechado."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  void deactivate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool rightClick(QMouseEvent*) override;
  bool key(QKeyEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void docChanged() override;
  QWidget* bottomBar() override;
  void apply();
  void clear();
  void closeLoop();

 protected:
  QWidget* createPanel() override;

 private:
  struct Pt { r3d::vec3 p; int tri; };
  std::vector<Pt> pts_;
  bool closed_ = false, lasso_ = false, drawing_ = false;
  int partId_ = -1, dragPt_ = -1, hoverPt_ = -1, hoverSeg_ = -1;
  r3d::MeshPtr mesh_;
  std::unique_ptr<r3d::SurfaceCut> sc_;
  std::vector<std::vector<r3d::vec3>> segs_;  // caminho traçado de cada trecho
  std::vector<bool> segOk_;
  QPointF lastLassoPx_;
  QWidget* bar_ = nullptr;
  QPushButton *closeBtn_ = nullptr, *cutBtn_ = nullptr;
  QLabel* info_ = nullptr;
  Segmented* modeSeg_ = nullptr;
  bool hitPart(const QPointF& p, Pt& out, bool anyPart);
  void retrace();
  int pointAt(const QPointF& p) const;
  int segmentAt(const QPointF& p, r3d::vec3* where) const;
  void updateUi();
};

// ---------------------------------------------------------------- Pincel de recorte
class BrushTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "brush"; }
  QString title() const override { return "Pincel de recorte"; }
  QString iconName() const override { return "brush"; }
  QString shortcut() const override { return "B"; }
  QString tip() const override { return "Pinte a região que quer separar (ex.: o braço inteiro) e corte."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  void deactivate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool wheel(QWheelEvent*) override;
  bool key(QKeyEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void docChanged() override;
  const GpuMesh* overrideGpu(int i) override;
  void apply();
  void clear();

 protected:
  QWidget* createPanel() override;

 private:
  int partId_ = -1;
  uint64_t partVer_ = 0;
  std::shared_ptr<r3d::Mesh> sm_;
  std::vector<float> mask_;
  r3d::VertexGrid grid_;
  std::shared_ptr<r3d::Bvh> bvh_;
  GpuMesh gpu_;
  bool meshDirty_ = false, maskDirty_ = false, painting_ = false, erase_ = false;
  float radius_ = 6, maxEdge_ = 1;
  QPointF cursor_;
  bool cursorOn_ = false;
  r3d::vec3 cursorW_{0};
  float cursorPx_ = 20;
  QLabel* info_ = nullptr;
  SliderField* rad_ = nullptr;
  bool ensureSession(int partIndex);
  bool rayHit(const QPointF& p, r3d::Hit& h);
  void dab(const r3d::vec3& c, uint32_t tri);
  size_t paintedCount() const;
  std::vector<uint32_t> adjOff_, adj_, stamp_;
  uint32_t stampId_ = 0;
  QPointF lastPx_;
  void buildAdjacency();
};

// ---------------------------------------------------------------- Encaixes (objetos editáveis)
class QListWidget;
class QComboBox;
class ConnectorTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "connector"; }
  QString title() const override { return "Encaixes"; }
  QString iconName() const override { return "connector"; }
  QString shortcut() const override { return "J"; }
  QString tip() const override { return "Pinos e furos: clique numa face visível, ajuste e aplique em duas peças ou numa só."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  void deactivate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool rightClick(QMouseEvent*) override;
  bool key(QKeyEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void docChanged() override;
  void selectionChanged() override;
  void apply();
  // ações (também usadas pelo autoteste)
  int addAt(int partIndex, const r3d::vec3& p, const r3d::vec3& n);
  void select(int i);
  void duplicateSel();
  void deleteSel();
  void editSel(const std::function<void(r3d::ConnObj&)>& fn, const QString& label = "Editar encaixe");

 protected:
  QWidget* createPanel() override;

 private:
  int sel_ = -1, hover_ = -1;
  r3d::ConnObj proto_;
  // edição em andamento (arraste, gizmo, G/R/S)
  bool editing_ = false, sliding_ = false, gizDrag_ = false;
  r3d::ConnObj live_, start_;
  Gizmo giz_;
  char modal_ = 0;
  int lock_ = -1;
  QString typed_;
  QPointF modalStart_, modalCur_;
  // peças alvo (ids)
  int pinId_ = -1, holeId_ = -1, freeId_ = -1;
  // GPU
  std::vector<GpuMesh> ghosts_;
  bool ghostDirty_ = true;
  bool syncing_ = false;
  // painel
  QListWidget* list_ = nullptr;
  QLabel *info_ = nullptr, *applyInfo_ = nullptr;
  Segmented *shape_ = nullptr, *gizMode_ = nullptr, *applyMode_ = nullptr, *freeOp_ = nullptr;
  NumField *sizeX_ = nullptr, *sizeY_ = nullptr, *above_ = nullptr, *below_ = nullptr, *taper_ = nullptr, *clear_ = nullptr, *freeOff_ = nullptr;
  Toggle *propTgl_ = nullptr, *looseTgl_ = nullptr;
  Vec3Field *pos_ = nullptr, *rot_ = nullptr;
  QComboBox *pinCombo_ = nullptr, *holeCombo_ = nullptr, *freeCombo_ = nullptr;
  QWidget *editBox_ = nullptr, *pairBox_ = nullptr, *freeBox_ = nullptr;
  QPushButton* applyBtn_ = nullptr;

  const std::vector<r3d::ConnObj>& conns() const;
  r3d::ConnObj cur(int i) const;  // com a edição ao vivo
  int connAt(const QPointF& p) const;
  bool surfaceAt(const QPointF& p, r3d::vec3& pos, r3d::vec3& n, int* part = nullptr) const;
  int guessMate(int partIndex, const r3d::vec3& p) const;
  void beginLive();
  void commitLive(const QString& label);
  void cancelLive();
  r3d::ConnObj modalResult() const;
  void updateGizmo();
  void syncPanel();
  void syncCombos();
  void fromFields();
  void updateApplyInfo();
};

// ---------------------------------------------------------------- Booleanas
class BooleanTool : public Tool {
  Q_OBJECT
 public:
  using Tool::Tool;
  QString key() const override { return "boolean"; }
  QString title() const override { return "Booleanas"; }
  QString iconName() const override { return "boolean"; }
  QString shortcut() const override { return "O"; }
  QString tip() const override { return "Unir, subtrair ou intersectar peças (resultado sempre fechado)."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  int hoverPart() const override { return hover_; }
  void selectionChanged() override;
  void docChanged() override { selectionChanged(); }
  void run(int op);

 protected:
  QWidget* createPanel() override;

 private:
  int hover_ = -1;
  QLabel *a_ = nullptr, *b_ = nullptr;
  Toggle* keep_ = nullptr;
  QList<QPushButton*> ops_;
};

// ---------------------------------------------------------------- Escultura
class SculptTool : public Tool {
  Q_OBJECT
  friend class MainWindow;

 public:
  using Tool::Tool;
  QString key() const override { return "sculpt"; }
  QString title() const override { return "Esculpir"; }
  QString iconName() const override { return "sculpt"; }
  QString shortcut() const override { return "K"; }
  QString tip() const override { return "Pincéis de escultura: desenhar, inflar, suavizar, achatar, puxar e beliscar."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  void deactivate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool release(QMouseEvent*) override;
  bool wheel(QWheelEvent*) override;
  bool key(QKeyEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void docChanged() override;
  const GpuMesh* overrideGpu(int i) override;

 protected:
  QWidget* createPanel() override;

 private:
  r3d::SculptSession S_;
  int partId_ = -1;
  uint64_t partVer_ = 0;
  std::shared_ptr<r3d::Bvh> bvh_;
  GpuMesh gpu_;
  bool fullDirty_ = false, stroking_ = false, anyChange_ = false, committing_ = false;
  std::vector<uint32_t> dirtyTris_;
  r3d::SculptBrush brush_ = r3d::SculptBrush::Draw;
  float radius_ = 6, strength_ = 0.5f;
  bool sym_ = true, invertMod_ = false, smoothMod_ = false;
  QPointF lastDab_, cursor_;
  bool cursorOn_ = false;
  r3d::vec3 cursorW_{0}, cursorN_{0, 0, 1}, grabStart_{0};
  float cursorPx_ = 20;
  float grabDepth_ = 0;
  SliderField *rad_ = nullptr, *str_ = nullptr;
  QList<QPushButton*> brushBtns_;
  bool ensureSession(int partIndex);
  bool rayHit(const QPointF& p, r3d::Hit& h);
  void doDab(const QPointF& p, bool first);
  void collectDirty(const r3d::AABB& box);
  void commit();
};

// ---------------------------------------------------------------- Operações de malha
class MeshTool : public Tool {
  Q_OBJECT
 public:
  using Tool::Tool;
  QString key() const override { return "mesh"; }
  QString title() const override { return "Malha"; }
  QString iconName() const override { return "subdivide"; }
  QString shortcut() const override { return "M"; }
  QString tip() const override { return "Subdividir, alta resolução, suavizar, espelhar, separar e juntar peças."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  int hoverPart() const override { return hover_; }
  void selectionChanged() override;
  void docChanged() override { selectionChanged(); }

 protected:
  QWidget* createPanel() override;

 private:
  int hover_ = -1;
  QLabel* info_ = nullptr;
  NumField* edge_ = nullptr;
  SliderField* smoothIt_ = nullptr;
  void runOnSelection(const QString& label, std::function<r3d::Mesh(const r3d::Mesh&)> fn);
};

// ---------------------------------------------------------------- Verificar / reparar
class CheckTool : public Tool {
  Q_OBJECT
 public:
  using Tool::Tool;
  QString key() const override { return "check"; }
  QString title() const override { return "Verificar e reparar"; }
  QString iconName() const override { return "check"; }
  QString shortcut() const override { return "Q"; }
  QString tip() const override { return "Confere se a peça está fechada (estanque) e corrige problemas para impressão."; }
  QString onboarding() const override;
  QList<MouseHint> hints() const override;
  void activate() override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  int hoverPart() const override { return hover_; }
  void drawGL(Renderer&) override;
  void selectionChanged() override;
  void docChanged() override;

 protected:
  QWidget* createPanel() override;

 private:
  int hover_ = -1;
  QLabel* report_ = nullptr;
  QLabel* badge_ = nullptr;
  void refreshReport();
};

// ---------------------------------------------------------------- Medir
class MeasureTool : public Tool {
  Q_OBJECT
 public:
  using Tool::Tool;
  QString key() const override { return "measure"; }
  QString title() const override { return "Medir"; }
  QString iconName() const override { return "measure"; }
  QString shortcut() const override { return "T"; }
  QString tip() const override { return "Mede distâncias entre dois pontos da superfície."; }
  QList<MouseHint> hints() const override;
  bool press(QMouseEvent*) override;
  bool move(QMouseEvent*) override;
  bool rightClick(QMouseEvent*) override;
  void drawGL(Renderer&) override;
  void paint(QPainter&) override;
  void selectionChanged() override;
  void docChanged() override;

 protected:
  QWidget* createPanel() override;

 private:
  std::vector<r3d::vec3> pts_;
  bool hoverOn_ = false;
  r3d::vec3 hoverP_{0};
  QLabel *dist_ = nullptr, *dims_ = nullptr;
  void update();
};
