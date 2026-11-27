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
Result run(const Mesh& a, const Mesh& b, Op op);
Result runMany(const Mesh& base, const std::vector<std::pair<const Mesh*, Op>>& ops);
Result unionAll(const std::vector<const Mesh*>& list);
SplitResult split(const Mesh& a, const Mesh& cutter);           // a∩cutter, a−cutter
SplitResult splitByPlane(const Mesh& a, const vec3& n, float offset);  // lado +n, lado −n
}  // namespace r3d::boolean
