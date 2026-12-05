#pragma once
#include <array>
#include <functional>
#include <string>
#include "core/Mesh.h"

namespace r3d {
/// Tampa personalizada (v1.3): recebe o contorno (K pontos em ordem) e uma direção que aponta para DENTRO da peça
/// recortada; devolve vértices extras e triângulos (índices < K = contorno, >= K = extras) com a normal no sentido
/// da normal de Newell do contorno (o mesmo sentido da tampa plana padrão).
struct CapMesh { bool ok = false; std::vector<vec3> extra; std::vector<std::array<uint32_t, 3>> tris; std::string error; };
using CapFn = std::function<CapMesh(const std::vector<vec3>& loop, const vec3& pieceDir)>;

/// Nó do caminho: ponto na aresta (a,b) (orientada como no triângulo tIn), passando para tOut
struct PathNode { uint32_t a, b; vec3 p; int tIn, tOut; };

/// Corte seguindo um contorno FECHADO desenhado sobre a superfície.
/// 1) liga os pontos pela superfície (plano que contém o trecho e a normal média)
/// 2) embute o caminho na malha (divide os triângulos atravessados)
/// 3) separa os lados e fecha os dois com a MESMA tampa (encaixe perfeito e estanque)
class SurfaceCut {
 public:
  explicit SurfaceCut(const Mesh& m);
  const Mesh& mesh() const { return m_; }

  struct Trace { bool ok = false; std::vector<PathNode> nodes; std::string error; };
  Trace trace(const std::vector<vec3>& pts, const std::vector<int>& tris, bool closed) const;
  Trace traceSegment(vec3 P, int tP, vec3 Q, int tQ) const;

  struct Cut { bool ok = false; Mesh piece, rest; std::string error; Mesh cap; };  // cap: tampa (sentido da peça), p/ prévia
  Cut cut(std::vector<PathNode> nodes, const CapFn* capFn = nullptr) const;

  struct Loop { bool ok = false; std::vector<vec3> pts; std::vector<int> tris; std::string error; };
  Loop regionLoop(const std::vector<uint8_t>& vertSel) const;

 private:
  const Mesh& m_;
  std::vector<int32_t> tw_;
  int twinTri(uint32_t h) const { return tw_[h] >= 0 ? tw_[h] / 3 : -1; }
};

/// Corte completo por contorno na superfície (refina localmente, encontra triângulos, traça e corta)
SurfaceCut::Cut surfaceLoopCut(const Mesh& m, const std::vector<vec3>& pts);
/// Igual, com tampa personalizada (abaulada, seguindo os pontos…). capFn nulo = tampa plana.
SurfaceCut::Cut surfaceLoopCutEx(const Mesh& m, const std::vector<vec3>& pts, const CapFn* capFn);
/// Corte da região pintada (vértices selecionados)
SurfaceCut::Cut brushRegionCut(const Mesh& m, const std::vector<uint8_t>& vertSel);
}  // namespace r3d
