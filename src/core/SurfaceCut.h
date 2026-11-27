#pragma once
#include <string>
#include "core/Mesh.h"

namespace r3d {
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

  struct Cut { bool ok = false; Mesh piece, rest; std::string error; };
  Cut cut(std::vector<PathNode> nodes) const;

  struct Loop { bool ok = false; std::vector<vec3> pts; std::vector<int> tris; std::string error; };
  Loop regionLoop(const std::vector<uint8_t>& vertSel) const;

 private:
  const Mesh& m_;
  std::vector<int32_t> tw_;
  int twinTri(uint32_t h) const { return tw_[h] >= 0 ? tw_[h] / 3 : -1; }
};

/// Corte completo por contorno na superfície (refina localmente, encontra triângulos, traça e corta)
SurfaceCut::Cut surfaceLoopCut(const Mesh& m, const std::vector<vec3>& pts);
/// Corte da região pintada (vértices selecionados)
SurfaceCut::Cut brushRegionCut(const Mesh& m, const std::vector<uint8_t>& vertSel);
}  // namespace r3d
