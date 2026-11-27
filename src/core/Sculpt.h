#pragma once
#include "core/Bvh.h"
#include "core/Mesh.h"

namespace r3d {
enum class SculptBrush { Draw, Inflate, Smooth, Flatten, Grab, Pinch };

/// Sessão de escultura numa malha editável (mantém vizinhança e grade espacial)
class SculptSession {
 public:
  void begin(Mesh m, float radiusHint);  // refina localmente sob demanda
  Mesh& mesh() { return m_; }
  const Mesh& mesh() const { return m_; }
  /// Prepara um traço: refina a região (dyntopo simplificado) se as arestas forem grandes p/ o raio
  void strokeBegin(const vec3& c, float radius, bool sym);
  /// Aplica um toque. Retorna caixa dos vértices alterados (para atualizar a GPU)
  AABB dab(SculptBrush b, const vec3& c, const vec3& n, float radius, float strength, bool invert, bool symX);
  /// Pegar: desloca os vértices capturados em strokeBegin
  AABB grab(const vec3& delta, bool symX);
  bool changedTopology() const { return topoChanged_; }
  void clearTopologyFlag() { topoChanged_ = false; }

 private:
  Mesh m_;
  std::vector<uint32_t> adjStart_, adj_;
  VertexGrid grid_;
  float cell_ = 1;
  size_t movedSinceGrid_ = 0;
  bool topoChanged_ = false;
  std::vector<std::pair<uint32_t, float>> grabSet_, grabSetSym_;
  std::vector<vec3> grabOrig_, grabOrigSym_;
  void rebuild();
  void collect(const vec3& c, float r, std::vector<std::pair<uint32_t, float>>& out) const;
};
}  // namespace r3d
