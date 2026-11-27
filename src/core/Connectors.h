#pragma once
#include <string>
#include "core/Bool.h"

namespace r3d {
enum class ConnShape { Cylinder, Square, Hex, Cone };
enum class ConnMode { Fixed, Dowel };  // pino preso numa peça / pino solto (furo nas duas)
struct Connector {
  vec3 p{0};          // ponto na face de corte
  vec3 n{0, 0, 1};    // aponta da peça "pino" para a peça "furo"
  ConnShape shape = ConnShape::Cylinder;
  ConnMode mode = ConnMode::Fixed;
  float size = 6;      // diâmetro (mm)
  float depth = 8;     // comprimento para dentro da peça furo (mm)
  float clearance = 0.2f;  // folga radial e no fundo (mm)
};
/// Sólido do encaixe ao longo de n, de z0 a z1, com raio acrescido de extra
Mesh connectorSolid(const Connector& c, float z0, float z1, float extra);
struct ConnResult {
  bool ok = false;
  Mesh pin, hole;
  std::vector<Mesh> dowels;
  std::string error;
};
ConnResult applyConnectors(const Mesh& pin, const Mesh& hole, const std::vector<Connector>& list);
}  // namespace r3d
