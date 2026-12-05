#pragma once
#include <string>
#include <utility>
#include "core/Mesh.h"

namespace r3d::boolean {
enum class Op { Union, Subtract, Intersect };
struct Result {
  bool ok = false;
  Mesh mesh;
  std::string error;
};
struct SplitResult {
  bool ok = false;
  Mesh a, b;  // a = dentro / lado + ; b = fora / lado -
  std::string error;
};
/// Verifica se a malha pode entrar no motor de booleanas (fechada e manifold)
bool isSolid(const Mesh& m, std::string* err = nullptr);
/// weldOut=false: devolve os vértices como o motor gerou (toques por aresta ficam separados)
Result run(const Mesh& a, const Mesh& b, Op op, bool weldOut = true);
Result runMany(const Mesh& base, const std::vector<std::pair<const Mesh*, Op>>& ops, bool weldOut = true);
Result unionAll(const std::vector<const Mesh*>& list);
SplitResult split(const Mesh& a, const Mesh& cutter, bool weldOut = true);           // a∩cutter, a−cutter
SplitResult splitByPlane(const Mesh& a, const vec3& n, float offset);  // lado +n, lado −n
}  // namespace r3d::boolean
