#pragma once
#include <functional>
#include <string>
#include "core/Mesh.h"

namespace r3d {

inline uint64_t ekey(uint32_t a, uint32_t b) { return (uint64_t(a) << 32) | b; }
inline uint64_t ukey(uint32_t a, uint32_t b) { return a < b ? ekey(a, b) : ekey(b, a); }

/// Solda vértices com posição idêntica. F vazio = "sopa" de triângulos (V em trios).
Mesh weld(const std::vector<vec3>& V, const std::vector<uint32_t>& F = {});
/// Solda com tolerância (quantização).
Mesh weldTol(const Mesh& m, float tol);
Mesh removeDegenerate(Mesh m, bool zeroArea = false);
Mesh compact(const std::vector<vec3>& V, const std::vector<uint32_t>& F);
Mesh concat(const std::vector<const Mesh*>& list);

/// Gêmea de cada semiaresta h = 3t+k (aresta F[h] -> F[next(h)]). -1 = borda, -2 = não-manifold/inconsistente
std::vector<int32_t> twins(const Mesh& m);

struct Report {
  size_t tris = 0, verts = 0;
  size_t boundaryEdges = 0, nonManifoldEdges = 0, flippedEdges = 0, degenerate = 0;
  size_t components = 0, holes = 0;
  bool watertight = false;
  double volume = 0, area = 0;
  std::vector<vec3> boundarySegs, badSegs;  // pares de pontos
};
Report check(const Mesh& m);

/// Componentes conectados por arestas; retorna número e componente de cada triângulo
size_t components(const Mesh& m, std::vector<int>* compOfTri = nullptr);
std::vector<Mesh> splitComponents(const Mesh& m);

std::vector<vec3> vertexNormals(const Mesh& m);
float maxEdge(const Mesh& m);

/// Refinamento local estanque: divide arestas > maxLen onde want(a,b) é verdadeiro (região perto de center/reach).
Mesh refineRegion(const Mesh& m, float maxLen, const std::function<bool(const vec3&, const vec3&)>& want,
                  vec3 center = vec3(0), float reach = 1e30f, size_t maxTris = 3000000);
float segDistToPolyline(const vec3& a, const vec3& b, const std::vector<vec3>& pts, bool closed);
int nearestTri(const Mesh& m, const vec3& p, float r);

// ---- reparo (Repair.cpp)
Mesh fixOrientation(const Mesh& m, int* flipped = nullptr);
Mesh fillHoles(const Mesh& m, int* filled = nullptr);
Mesh splitNonManifold(const Mesh& m, int* fixedEdges = nullptr);
Mesh repair(const Mesh& m, std::vector<std::string>& log);
}  // namespace r3d
