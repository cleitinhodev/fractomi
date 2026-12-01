#pragma once
#include <QColor>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <memory>
#include <unordered_map>
#include "Camera.h"
#include "core/Mesh.h"

/// Malha na GPU (sem índices: posição + normal com quinas vivas preservadas)
struct GpuMesh {
  unsigned vao = 0, vbo = 0, mbo = 0;
  int verts = 0;
  uint64_t version = 0;
  bool hasMask = false;
  std::vector<float> data;               // cópia CPU (pos+normal) para atualizações parciais
  std::vector<uint32_t> vfStart, vfList; // vértice -> triângulos
  size_t nverts = 0;
};

enum class ShadeMode { Solid, SolidWire, XRay };

class Renderer : protected QOpenGLExtraFunctions {
 public:
  bool init();
  void resize(int pw, int ph);
  bool ok() const { return ok_; }
  QString glInfo() const { return info_; }

  // malhas
  void upload(GpuMesh& g, const r3d::Mesh& m);
  void updateTris(GpuMesh& g, const r3d::Mesh& m, const std::vector<uint32_t>& tris);  // escultura
  void uploadMask(GpuMesh& g, const r3d::Mesh& m, const std::vector<float>& vertMask);
  void clearMask(GpuMesh& g);
  void release(GpuMesh& g);

  // passo a passo do quadro
  void beginFrame(const Camera& cam, unsigned defaultFbo);
  void drawBackground();
  bool neonBg = true;  // fundo com brilho azul/violeta
  void drawShadow(const r3d::AABB& box);
  void drawMesh(const GpuMesh& g, const QColor& c, ShadeMode mode, float hover = 0, float alpha = 1, const r3d::mat4* model = nullptr);
  void drawGhost(const GpuMesh& g, const QColor& c, float alpha, bool depthTest = true, const r3d::mat4* model = nullptr);
  void drawGrid(float extent);
  void beginOutlineMask();
  void drawMaskMesh(const GpuMesh& g, const r3d::mat4* model = nullptr);
  void endOutlineMask(const QColor& c, float widthPx);
  // linhas grossas em espaço de tela
  void line(const r3d::vec3& a, const r3d::vec3& b, const QColor& c, float widthPx);
  void polyline(const std::vector<r3d::vec3>& p, const QColor& c, float widthPx, bool closed = false);
  void flushLines(bool depthTest, float alphaMul = 1.0f, bool keep = false);
  void resetState();
  float dpr = 1;

 private:
  bool ok_ = false;
  QString info_;
  std::unique_ptr<QOpenGLShaderProgram> meshP_, gridP_, bgP_, lineP_, maskP_, outP_, shadowP_;
  unsigned quadVao_ = 0, quadVbo_ = 0, lineVao_ = 0, lineVbo_ = 0;
  unsigned maskFbo_ = 0, maskTex_ = 0, maskDepth_ = 0;
  int pw_ = 1, ph_ = 1, mw_ = 0, mh_ = 0;
  unsigned defFbo_ = 0;
  Camera cam_;
  r3d::mat4 vp_{1};
  std::vector<float> lineData_;
  void ensureMaskFbo();
  void drawQuad();
};
