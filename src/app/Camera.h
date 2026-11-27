#pragma once
#include "core/Mesh.h"

/// Câmera "turntable" com Z para cima: olho, guinada/arfagem e distância de foco.
struct Camera {
  r3d::vec3 eye{180, -260, 160};
  float yaw = 0, pitch = 0;  // graus; yaw 0 = olhando para +Y
  float dist = 300;          // distância até o ponto de foco
  float fovY = 38;
  bool ortho = false;
  int w = 800, h = 600;

  r3d::vec3 forward() const;
  r3d::vec3 right() const;
  r3d::vec3 up() const;
  r3d::vec3 target() const { return eye + forward() * dist; }
  void lookAt(const r3d::vec3& target, const r3d::vec3& from);
  void setTargetDist(const r3d::vec3& t, float d);  // mantém orientação
  r3d::mat4 view() const;
  r3d::mat4 proj(float nearP = -1, float farP = -1) const;
  r3d::mat4 viewProj() const { return proj() * view(); }
  void ray(float px, float py, r3d::vec3& o, r3d::vec3& d) const;  // pixels (origem em cima/esquerda)
  bool project(const r3d::vec3& p, float& sx, float& sy, float* depth = nullptr) const;
  float pixelSize(const r3d::vec3& at) const;  // tamanho de 1 pixel em mm na profundidade de 'at'

  void orbit(float dyaw, float dpitch, const r3d::vec3& pivot);
  void pan(float dx, float dy, const r3d::vec3& at);
  void zoom(float factor, float px, float py, const r3d::vec3* hit);
  float nearPlane() const;
  float farPlane() const;
  float sceneRadius = 200;
};

/// Interpolação suave entre câmeras (transições)
Camera lerpCamera(const Camera& a, const Camera& b, float t);
