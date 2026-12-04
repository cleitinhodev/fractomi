#pragma once
// Limpeza interna: remove o que sobrou de modelagem DENTRO da peça (cascas internas, paredes internas,
// faces duplicadas, triângulos degenerados e vértices soltos), mantendo só a superfície externa.
// Também detecta autointerseções (triângulos que atravessam outros).
#include <string>
#include <vector>
#include "core/Mesh.h"

namespace r3d::cleanup {
struct Options {
  bool innerShells = true;    // partes inteiras escondidas dentro de outras
  bool internalFaces = true;  // paredes/faces soltas dentro do volume
  bool duplicates = true;     // faces repetidas (inclusive pares opostos = parede dupla interna)
  bool degenerate = true;     // triângulos sem área
  bool keepCavities = true;   // cascas internas com normais para dentro = ocos intencionais (não remove)
};
enum Reason : uint8_t { Keep = 0, InnerShell = 1, InternalFace = 2, Duplicate = 3, Degenerate = 4 };
struct Stats {
  size_t shells = 0, innerShells = 0, cavities = 0;
  size_t innerShellTris = 0, internalFaces = 0, duplicateFaces = 0, degenerate = 0, looseVerts = 0;
  size_t removedTris = 0, keptTris = 0;
};
struct Analysis {
  Mesh welded;                  // malha soldada sobre a qual a análise foi feita
  std::vector<uint8_t> reason;  // por triângulo de `welded`
  Stats st;
  bool nothing() const { return st.removedTris == 0 && st.looseVerts == 0; }
};
Analysis analyze(const Mesh& m, const Options& o = {});
/// malha limpa (sem os triângulos marcados e sem vértices soltos)
Mesh apply(const Analysis& a);
/// só os triângulos que sairão (prévia em vermelho)
Mesh removedPart(const Analysis& a);
std::string summary(const Stats& s);  // texto em português

/// Autointerseções: pares de triângulos não vizinhos que se cruzam. segs recebe trechos (pares de pontos) para desenhar.
/// Devolve o número de pares encontrados (para em maxPairs). Malhas acima de maxTris não são analisadas (-1).
long long selfIntersections(const Mesh& m, std::vector<vec3>* segs = nullptr, size_t maxPairs = 5000, size_t maxTris = 3000000);
}  // namespace r3d::cleanup
