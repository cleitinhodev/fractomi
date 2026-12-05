#pragma once
// Corte por contorno/linha v1.3: caminho que SEGUE a superfície entre os pontos (geodésica aproximada ou curva
// suave com alças, projetada na malha), prévia com tampa editável (plana, abaulada, seguindo os pontos), modos
// "só a superfície", "atravessar tudo" e "até uma profundidade", deslocamento/folga, lado a manter, desembaraço
// automático do laço e diagnóstico com sugestão quando o corte não é possível.
#include <memory>
#include <string>
#include <unordered_map>
#include <functional>
#include <vector>
#include "core/Mesh.h"
#include "core/SurfaceCut.h"

namespace r3d::loopcut {

enum class Path { Straight = 0, Surface = 1, Smooth = 2 };  // reta (como antes) · pela superfície · curva suave (molde)
enum class Mode { Surface = 0, Through = 1, Depth = 2 };    // tampa na superfície · atravessar tudo · até profundidade
enum class Cap { Flat = 0, Dome = 1, Follow = 2 };          // plana · abaulada · seguir os pontos
enum class Keep { Both = 0, Inside = 1, Outside = 2 };      // as duas partes · só o recorte · só o resto

struct Ctrl {
  vec3 p{0};
  int tri = -1;
  bool corner = false;          // canto vivo (sem alças) na curva suave
  bool custom = false;          // alças editadas à mão (senão automáticas)
  vec3 hin{0}, hout{0};         // alças (vetores relativos a p), usadas se custom
};

struct Params {
  Path path = Path::Surface;
  float smooth = 0.5f;          // 0..1: suavização global (curva / laço)
  bool closed = true;           // laço fechado ou linha aberta
  Mode mode = Mode::Surface;
  Cap cap = Cap::Flat;
  float bulge = 0;              // -1..1: bojo da tampa (+ = para fora da peça recortada), fração do raio do contorno
  float depth = 10;             // mm (modo profundidade)
  float offset = 0;             // mm: + cresce o contorno, − encolhe
  float kerf = 0;               // mm: folga entre as partes (atravessar/profundidade)
  bool flip = false;            // troca qual lado é o "recorte"
  Keep keep = Keep::Both;
  bool untangle = true;         // desfaz cruzamentos do laço automaticamente
  vec3 dir{0};                  // direção do corte p/ atravessar/profundidade/linha (0 = normal do contorno)
  // fenda (v1.5): remove uma lâmina fina ao longo da superfície de corte, sem separar a peça
  bool slit = false;
  float slitGap = 0.2f;         // mm: espessura da fenda (folga para impressão)
  float slitMarginA = 0, slitMarginB = 0;  // mm: para antes do início/fim (negativo = passa da ponta)
  bool slitRound = true;        // pontas arredondadas + alívio
  float slitRelief = 0.6f;      // mm: raio do furo de alívio nas pontas (0 = só arredondar)
  bool keepJoined = true;       // garantir que a peça continue inteira
};

/// Estruturas de consulta sobre a malha (construir uma vez por peça; só leitura, pode ser usada em threads)
class Context {
 public:
  explicit Context(MeshPtr m);
  const Mesh& mesh() const { return *m_; }
  const MeshPtr& meshPtr() const { return m_; }
  float avgEdge() const { return avgEdge_; }
  /// ponto mais próximo da superfície dentro do raio r (tri = -1 se nada)
  int closest(const vec3& p, float r, vec3* out) const;
  /// caminho pelas arestas (Dijkstra) entre dois pontos sobre triângulos; vazio se não houver
  std::vector<vec3> edgePath(const vec3& a, int ta, const vec3& b, int tb) const;

 private:
  MeshPtr m_;
  float avgEdge_ = 1, cell_ = 1;
  std::unordered_map<uint64_t, std::vector<int>> grid_;
  std::vector<uint32_t> adjStart_, adj_;
  uint64_t key(int x, int y, int z) const;
};

struct PathResult {
  bool ok = false;
  std::vector<vec3> pts;        // caminho denso sobre a superfície
  std::vector<int> segOf;       // trecho de controle de cada ponto do caminho
  std::vector<int> badSegs;     // trechos de controle com problema (cruzamento, falha ao seguir…)
  std::vector<vec3> marks;      // pontos onde há cruzamento
  int untangled = 0;            // quantos nós foram desfeitos
  vec3 normal{0, 0, 1}, center{0};
  std::string error, hint;
};

/// Monta o caminho denso entre os pontos de controle conforme p.path / p.smooth / p.offset / p.untangle
PathResult buildPath(const Context& ctx, const std::vector<Ctrl>& c, const Params& p);
/// Alças automáticas (Catmull-Rom escalado por smooth) para um ponto (para mostrar e editar no molde)
void autoHandles(const std::vector<Ctrl>& c, bool closed, float smooth, size_t i, vec3& hin, vec3& hout);

struct Result {
  bool ok = false;
  Mesh piece, rest;             // recorte e resto (já com "flip" aplicado)
  Mesh cutter;                  // superfície/sólido de corte para a prévia translúcida
  PathResult path;
  std::string error, hint;      // por que não dá para cortar e o que fazer
  std::vector<std::string> notes;  // avisos (malha fechada automaticamente, tampa atravessa a peça…)
  bool pieceSolid = false, restSolid = false;
  // fenda: piece = material removido (prévia), rest = peça com a fenda
  bool slit = false, separates = false;
  int compBefore = 0, compAfter = 0;
};
/// Calcula exatamente o que "Recortar" vai aplicar
Result compute(const Context& ctx, const std::vector<Ctrl>& c, const Params& p);

/// Vários contornos na mesma peça, recortados em sequência (cada um na parte onde está)
struct Job {
  std::vector<Ctrl> ctrl;
  Params params;
  int id = 0;                   // índice do contorno na interface
};
struct Part {
  Mesh mesh;
  int from = -1;                // -1 = resto da peça original; k = recorte do job k
};
struct ManyResult {
  bool ok = false;              // todos os jobs cortaram
  std::vector<Part> parts;      // peças finais (resto(s) primeiro, depois recortes na ordem dos jobs)
  std::vector<Part> dropped;    // partes descartadas por "O que manter" (a prévia ainda mostra)
  std::vector<Part> slabs;      // material removido pelas fendas (prévia), from = job
  std::vector<Result> per;      // resultado de cada job (mesma ordem de jobs)
  std::vector<std::vector<std::string>> overlap;  // avisos de sobreposição por job
  std::string error;            // primeiro erro ("Contorno N: …")
  bool cancelled = false;       // interrompido pelo progresso (prévia cancelada)
};
/// progresso(feitos, total) é chamado antes de cada job; devolver false cancela (ok = false, cancelled = true)
using Progress = std::function<bool(int, int)>;
/// ctx = contexto da peça original (reaproveitado no 1º job e em jobs que não tocam partes já cortadas)
ManyResult computeMany(const Context& ctx, const std::vector<Job>& jobs, const std::vector<std::string>& names = {},
                       const Progress& progress = {});

/// Tampa compartilhada: triangula o contorno e aplica a forma (plana, abaulada com bojo, seguindo os pontos)
CapMesh makeCap(const std::vector<vec3>& loop, const vec3& pieceDir, Cap cap, float bulge);
/// Sugestão em português para uma mensagem de erro de corte
std::string hintFor(const std::string& error, const Params& p);
/// Fenda que separaria a peça: reduz a profundidade (ou aumenta as margens) até ficar unida
struct FitResult {
  bool ok = false;
  Params params;
  Result result;
  std::string note;
};
FitResult fitJoined(const Context& ctx, const std::vector<Ctrl>& c, const Params& p);
/// Espelha os pontos no plano (eixo 0/1/2, coordenada c) e os recoloca sobre a superfície
std::vector<Ctrl> mirrored(const Context& ctx, const std::vector<Ctrl>& c, int axis, float coord);
}  // namespace r3d::loopcut
