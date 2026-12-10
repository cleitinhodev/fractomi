#pragma once
// Fatiamento de objeto: abre uma fenda fina ao longo de um laço desenhado sobre a peça,
// sem separar em camadas novas. A lâmina (laço "engrossado" pela abertura) é subtraída com o
// Manifold, então os dois lados da abertura saem fechados (estanques).
#include <atomic>
#include <string>
#include <vector>
#include "core/Mesh.h"

namespace r3d::slice {

enum class Side { Center = 0, A = 1, B = 2 };  // abertura centrada no laço, ou toda para um lado

struct Params {
  float gap = 0.3f;       // largura da abertura (mm)
  bool through = true;    // atravessa tudo (true) ou só até "depth" a partir da superfície
  float depth = 3.0f;     // profundidade da fenda (mm), medida do laço para dentro
  Side side = Side::Center;
  float chamfer = 0.0f;   // chanfro nas bordas da abertura (mm, 0 = sem)
};

/// Geometria leve (sem booleana) — usada para desenhar a faixa na vista e para montar a lâmina
struct Outline {
  bool ok = false;
  std::string error, note;
  std::vector<vec3> loop;          // laço reamostrado (sobre a peça)
  std::vector<vec3> sideA, sideB;  // bordas da abertura (lado +n e lado −n)
  std::vector<vec3> inner;         // fundo da fenda (profundidade limitada); vazio = atravessa
  vec3 normal{0, 0, 1}, center{0};
  float margin = 0;                // quanto a lâmina passa além da superfície
  bool depthReachesCenter = false; // profundidade maior que o contorno: vira "atravessar tudo"
  // dados internos para montar a lâmina
  vec3 u{1, 0, 0}, v{0, 1, 0};
  std::vector<vec2> p2;            // laço no plano (anti-horário)
  std::vector<float> h;            // altura de cada ponto em relação ao plano
};
Outline outline(const std::vector<vec3>& loop, const Params& p);

/// Lâmina fechada (sólido) para subtrair
Mesh buildCutter(const Outline& o, const Params& p, std::string* err = nullptr);

struct Progress {
  std::atomic<int> stage{0};        // 1 preparando, 2 lâmina, 3 subtraindo, 4 conferindo
  std::atomic<bool> cancel{false};
};

struct Result {
  bool ok = false, cancelled = false;
  std::string error, note;
  Mesh mesh;              // peça já fatiada (pode ter várias cascas)
  double volBefore = 0, volAfter = 0, removed = 0;
  size_t parts = 0;       // cascas separadas no resultado
  size_t cutterTris = 0;
};
Result run(const Mesh& m, const std::vector<vec3>& loop, const Params& p, Progress* pr = nullptr);
/// quantas vezes run() foi chamado (testes: nada de booleana enquanto se edita o laço)
int runCount();

}  // namespace r3d::slice
