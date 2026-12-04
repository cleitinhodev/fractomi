#pragma once
// Modo de edição: operações em vértices, arestas e faces de uma malha triangular.
// "Faces" são grupos de triângulos coplanares vizinhos (cada lado do cubo = 1 face de 2 triângulos),
// mantidos ao lado da malha (um id por triângulo). Toda operação preserva a malha fechada quando ela já era fechada,
// exceto excluir (que abre buracos de propósito).
#include <string>
#include <utility>
#include <vector>
#include "core/Mesh.h"

namespace r3d::edit {
/// Faces "poligonais": triângulos vizinhos coplanares (normal a menos de angleDeg da normal da face)
std::vector<int> planarGroups(const Mesh& m, float angleDeg = 0.5f);
/// Arestas que aparecem no modo de edição: entre faces diferentes, bordas e não-manifold (a < b)
std::vector<std::pair<uint32_t, uint32_t>> polyEdges(const Mesh& m, const std::vector<int>& groups);
std::vector<uint32_t> trisOfGroups(const std::vector<int>& groups, const std::vector<int>& sel);
/// all = triângulos com os 3 vértices marcados; senão, com algum
std::vector<uint32_t> trisOfVerts(const Mesh& m, const std::vector<uint8_t>& vmask, bool all);
std::vector<uint32_t> vertsOfTris(const Mesh& m, const std::vector<uint32_t>& tris);
std::vector<uint32_t> linkedTris(const Mesh& m, const std::vector<uint32_t>& seed);

struct Result {
  bool ok = false;
  std::string error;
  Mesh mesh;
  std::vector<int> groups;
  std::vector<uint32_t> selTris;   // faces a selecionar depois (triângulos)
  std::vector<uint32_t> selVerts;  // vértices a selecionar depois
  vec3 normal{0, 0, 1};            // extrusão: direção média
  int count = 0;                   // quantidade afetada
};
/// Extrusão de região: duplica as faces, cria paredes nas bordas e desloca `distance` na normal média
Result extrude(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& tris, float distance);
/// Subdivide faces: quadriláteros viram 4 quadriláteros, triângulos viram 4; vizinhos são ajustados (sem fendas)
Result subdivide(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& tris);
/// Faca: plano n·p = d, limitado ao trecho a→b (projeção). allowed = triângulos permitidos (nullptr = todos);
/// startTri >= 0 = só a faixa conectada a esse triângulo (corte na superfície visível)
struct KnifePlane { vec3 n{0, 0, 1}; float d = 0; vec3 a{0}, b{0}; };
Result knife(const Mesh& m, const std::vector<int>& groups, const KnifePlane& kp, const std::vector<uint8_t>* allowed = nullptr, int startTri = -1);
/// Liga dois vértices da mesma face com uma aresta nova (divide a face)
Result connect(const Mesh& m, const std::vector<int>& groups, uint32_t va, uint32_t vb);
/// Remove os triângulos marcados (abre buracos)
Result removeTris(const Mesh& m, const std::vector<int>& groups, const std::vector<uint8_t>& mask);
/// Dissolve vértices internos: remove o vértice e refaz as faces em volta (mantém a malha fechada)
Result dissolveVerts(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& verts);
/// Junta faces (mesmo id de grupo) sem mudar a geometria
Result dissolveFaces(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& tris);
/// Funde vértices mais próximos que `dist` (verts vazio = todos); count = vértices removidos
Result mergeByDistance(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& verts, float dist);
/// Funde os vértices escolhidos num só, no centro
Result mergeAtCenter(const Mesh& m, const std::vector<int>& groups, const std::vector<uint32_t>& verts);
Mesh transformVerts(const Mesh& m, const std::vector<uint32_t>& verts, const mat4& M);
}  // namespace r3d::edit
