#pragma once
// Primitivas paramétricas (estilo "Adicionar" do Blender) — sólidos fechados por padrão.
#include <string>
#include "core/Mesh.h"

namespace r3d::shapes {
enum class Kind { Cube, Cylinder, Cone, UVSphere, IcoSphere, Torus, Plane, Circle, Tube, Capsule, Wedge, Pyramid, Count };
/// Preenchimento das tampas: N-ágono (leque a partir de um vértice), triângulos em leque (vértice central) ou nenhum
enum class Cap { NGon = 0, Fan = 1, None = 2 };

struct Params {
  Kind kind = Kind::Cube;
  vec3 size{20, 20, 20};        // cubo, cunha, plano (x, y), pirâmide (base x/y, altura z)
  float radius = 10;            // cilindro, cone (base), esferas, cápsula, círculo, tubo (externo)
  float radius2 = 0;            // cone: raio do topo (0 = ponta)
  float inner = 6;              // tubo e anel: raio interno
  float depth = 20;             // cilindro, cone, tubo, cápsula (comprimento total)
  float major = 15, minor = 5;  // toro
  int vertices = 32;            // segmentos em volta
  int rings = 16;               // anéis (esfera UV, cápsula) / segmentos do toro (seção)
  int subdiv = 2;               // icosfera
  int segX = 1, segY = 1, segZ = 1;  // subdivisões do cubo / plano (grade)
  Cap cap = Cap::NGon;
  float thickness = 0;          // plano e círculo: 0 = superfície aberta (não imprimível)
  bool ring = false;            // círculo: anel (arruela) com raio interno
};

const char* kindName(Kind k);   // nome em português
const char* kindIcon(Kind k);   // nome do ícone
Params defaults(Kind k);
/// true quando a forma gerada com esses parâmetros é um sólido fechado (pode ser impresso / usado em booleanas)
bool producesSolid(const Params& p);
/// Gera a forma centrada na origem (X/Y) com a base em Z = 0. warn recebe um aviso em português (ou vazio).
Mesh make(const Params& p, std::string* warn = nullptr);
/// Superfície de revolução em torno de Z. profile = (raio, z); pontos com raio 0 viram polos.
/// closed = perfil fechado (anti-horário no plano r,z: toro, tubo); senão as pontas com raio > 0 recebem tampas.
Mesh revolve(const std::vector<vec2>& profile, int n, bool closed, Cap cap, float rot = 0);
}  // namespace r3d::shapes
