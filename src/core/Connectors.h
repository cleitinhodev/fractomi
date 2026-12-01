#pragma once
#include <string>
#include "core/Bool.h"

namespace r3d {
enum class ConnShape { Cylinder, Square, Hex, Cone, Sphere };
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

// ---------------------------------------------------------------- encaixes editáveis (v3.1)
/// Encaixe como objeto: origem na superfície, Z local = normal (para fora da peça clicada)
struct ConnObj {
  vec3 pos{0};
  mat3 rot{1};             // colunas = eixos locais X, Y, Z
  ConnShape shape = ConnShape::Cylinder;
  float sizeX = 6, sizeY = 6;  // diâmetro / largura (mm)
  float above = 8;         // comprimento acima da superfície (+Z)
  float below = 4;         // comprimento abaixo da superfície (-Z, dentro da peça)
  float taper = 0.6f;      // cônico: escala do topo
  mat4 frame() const;      // sem escala
};
/// Cria o encaixe no ponto p com Z = n (normal da face)
ConnObj connectorAt(const vec3& p, const vec3& n, const ConnObj& proto);
/// Malha fechada do encaixe, crescida "off" mm em todas as direções (folga)
Mesh connObjMesh(const ConnObj& c, float off = 0);
struct ConnApplyResult {
  bool ok = false;
  Mesh a, b;                 // a = peça do pino, b = peça encaixada
  std::vector<Mesh> loose;   // pinos soltos (modo pino solto)
  std::string error;
};
/// Par: "a" recebe a união com os encaixes; "b" recebe o furo (encaixe + folga).
/// looseDowel: furo com folga nas duas peças e os pinos viram peças separadas.
ConnApplyResult connApplyPair(const Mesh& a, const Mesh& b, const std::vector<ConnObj>& list, float clearance, bool looseDowel);
/// Livre: une (subtract=false) ou subtrai (furo, crescido "off") os encaixes de uma peça só
boolean::Result connApplyFree(const Mesh& part, const std::vector<ConnObj>& list, bool subtract, float off);
}  // namespace r3d
