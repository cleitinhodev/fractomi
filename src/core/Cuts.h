#pragma once
#include "core/Bool.h"
#include "core/Mesh.h"

namespace r3d::cuts {
/// Plano de corte: transform (origem + base; normal = Z local), tamanho e curvatura (graus)
struct Plane {
  mat4 xform{1};
  float w = 100, h = 100;
  float bendX = 0, bendY = 0;
  vec3 normal() const { return glm::normalize(vec3(xform[2])); }
  vec3 origin() const { return vec3(xform[3]); }
  bool bent() const { return std::abs(bendX) > 0.05f || std::abs(bendY) > 0.05f; }
};
/// Corta a malha; a = lado da normal, b = lado oposto
boolean::SplitResult planeCut(const Mesh& m, const Plane& p);

enum class Circle { Cylinder, Sphere };
/// Cortador circular: cilindro ao longo de +Z local de 0 a depth (passante se depth grande) ou esfera centrada
Mesh circularCutter(Circle kind, const mat4& xform, float radius, float depth, int seg = 96);
/// a = parte DENTRO do cortador (miolo), b = peça com o furo
boolean::SplitResult circularCut(const Mesh& m, Circle kind, const mat4& xform, float radius, float depth);
}  // namespace r3d::cuts
