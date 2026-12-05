#include "core/Bool.h"
#include <manifold/manifold.h>
#include "core/MeshOps.h"

namespace r3d::boolean {
using manifold::Manifold;

static std::string errText(Manifold::Error e) {
  switch (e) {
    case Manifold::Error::NoError: return "";
    case Manifold::Error::NonFiniteVertex: return "a malha tem vértices inválidos (NaN/infinito)";
    case Manifold::Error::NotManifold: return "a malha não é fechada/manifold — use Verificar > Reparar antes";
    case Manifold::Error::ResultTooLarge: return "resultado grande demais";
    default: return "malha inválida para operação booleana";
  }
}

static Manifold toM(const Mesh& m, std::string* err) {
  manifold::MeshGL g;
  g.numProp = 3;
  g.vertProperties.resize(m.V.size() * 3);
  for (size_t i = 0; i < m.V.size(); ++i) {
    g.vertProperties[3 * i] = m.V[i].x;
    g.vertProperties[3 * i + 1] = m.V[i].y;
    g.vertProperties[3 * i + 2] = m.V[i].z;
  }
  g.triVerts.assign(m.F.begin(), m.F.end());
  Manifold M(g);
  if (M.Status() != Manifold::Error::NoError) {
    // tenta soldar posições iguais (malhas vindas de "sopa")
    g.Merge();
    M = Manifold(g);
  }
  if (err) *err = errText(M.Status());
  return M;
}

static Mesh fromM(const Manifold& M, bool doWeld = true) {
  manifold::MeshGL g = M.GetMeshGL();
  Mesh m;
  size_t nv = g.NumVert();
  m.V.resize(nv);
  for (size_t i = 0; i < nv; ++i)
    m.V[i] = vec3(g.vertProperties[i * g.numProp], g.vertProperties[i * g.numProp + 1], g.vertProperties[i * g.numProp + 2]);
  m.F.assign(g.triVerts.begin(), g.triVerts.end());
  if (!doWeld) return m;
  return weld(m.V, m.F);
}

bool isSolid(const Mesh& m, std::string* err) {
  std::string e;
  Manifold M = toM(m, &e);
  if (err) *err = e;
  return e.empty();
}

static manifold::OpType op2(Op o) {
  return o == Op::Union ? manifold::OpType::Add : o == Op::Subtract ? manifold::OpType::Subtract : manifold::OpType::Intersect;
}

Result runMany(const Mesh& base, const std::vector<std::pair<const Mesh*, Op>>& ops, bool weldOut) {
  Result r;
  try {
    Manifold A = toM(base, &r.error);
    if (!r.error.empty()) return r;
    // agrupa operações do mesmo tipo (mais rápido)
    std::vector<Manifold> adds, subs;
    for (auto& [mp, o] : ops) {
      std::string e;
      Manifold B = toM(*mp, &e);
      if (!e.empty()) { r.error = "ferramenta: " + e; return r; }
      if (o == Op::Intersect) A = A.Boolean(B, manifold::OpType::Intersect);
      else (o == Op::Union ? adds : subs).push_back(B);
    }
    if (!adds.empty()) { adds.insert(adds.begin(), A); A = Manifold::BatchBoolean(adds, manifold::OpType::Add); }
    if (!subs.empty()) A = A - Manifold::BatchBoolean(subs, manifold::OpType::Add);
    if (A.Status() != Manifold::Error::NoError) { r.error = errText(A.Status()); return r; }
    r.mesh = fromM(A, weldOut);
    r.ok = true;
  } catch (const std::exception& ex) {
    r.error = std::string("falha na booleana: ") + ex.what();
  }
  return r;
}

Result run(const Mesh& a, const Mesh& b, Op op, bool weldOut) { return runMany(a, {{&b, op}}, weldOut); }

Result unionAll(const std::vector<const Mesh*>& list) {
  Result r;
  if (list.empty()) { r.error = "nada para unir"; return r; }
  std::vector<std::pair<const Mesh*, Op>> ops;
  for (size_t i = 1; i < list.size(); ++i) ops.push_back({list[i], Op::Union});
  return runMany(*list[0], ops);
}

SplitResult split(const Mesh& a, const Mesh& cutter, bool weldOut) {
  SplitResult r;
  try {
    Manifold A = toM(a, &r.error);
    if (!r.error.empty()) return r;
    std::string e;
    Manifold C = toM(cutter, &e);
    if (!e.empty()) { r.error = "cortador inválido: " + e; return r; }
    auto [in, out] = A.Split(C);
    r.a = fromM(in, weldOut);
    r.b = fromM(out, weldOut);
    r.ok = true;
  } catch (const std::exception& ex) {
    r.error = std::string("falha no corte: ") + ex.what();
  }
  return r;
}

SplitResult splitByPlane(const Mesh& a, const vec3& n, float offset) {
  SplitResult r;
  try {
    Manifold A = toM(a, &r.error);
    if (!r.error.empty()) return r;
    auto [pos, neg] = A.SplitByPlane(manifold::vec3(n.x, n.y, n.z), offset);
    r.a = fromM(pos);
    r.b = fromM(neg);
    r.ok = true;
  } catch (const std::exception& ex) {
    r.error = std::string("falha no corte: ") + ex.what();
  }
  return r;
}
}  // namespace r3d::boolean
