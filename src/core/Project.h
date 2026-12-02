#pragma once
// Arquivo de projeto do Fractomi (.fractomi): peças (malhas binárias), árvore de camadas
// (pastas, ordem, visibilidade, bloqueio), encaixes em edição e metadados.
//
// Formato (little-endian):
//   "FRACTOMI" | u32 versão | u32 flags (bit0 = zlib) | u64 tamanho bruto | u32 CRC-32 | dados
// Os dados são blocos  u32 marca | u64 tamanho | conteúdo  — marcas desconhecidas são
// ignoradas, então versões futuras podem acrescentar blocos sem quebrar as antigas.
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "core/Connectors.h"
#include "core/Mesh.h"

namespace r3d::project {
constexpr uint32_t kVersion = 1;

struct Folder {
  int id = 0;
  std::string name;
  int parent = 0;  // 0 = raiz
  int order = 0;   // posição entre os irmãos (pastas e peças compartilham a ordem)
  bool visible = true, locked = false, collapsed = false;
};
struct Part {
  int id = 0;
  std::string name;
  uint32_t rgba = 0xff8080ffu;
  int folder = 0;
  int order = 0;
  bool visible = true, locked = false;
  MeshPtr mesh;
};
struct Data {
  std::vector<Part> parts;
  std::vector<Folder> folders;
  std::vector<ConnObj> connectors;
  std::map<std::string, std::string> meta;  // versão do app, câmera, seleção…
};

/// Serializa (compressão zlib nível 3 quando `compress`)
bool save(const Data& d, std::string& out, std::string* err = nullptr, bool compress = true);
/// Lê e valida (assinatura, versão, CRC, limites); malhas com índices inválidos são rejeitadas
bool load(const std::string& bytes, Data& d, std::string* err = nullptr);
/// true se os bytes começam com a assinatura do projeto
bool looksLikeProject(const std::string& head);
}  // namespace r3d::project
