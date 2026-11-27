#pragma once
#include <functional>
#include <string>
#include "core/Mesh.h"

namespace r3d::io {
struct Part { std::string name; Mesh mesh; };
struct ImportResult {
  bool ok = false;
  std::vector<Part> parts;
  std::string error;
  std::vector<std::string> notes;
};
/// Resolve arquivos externos (ex.: .bin de .gltf). Retorna false se não achou.
using Resolver = std::function<bool(const std::string& uri, std::string& out)>;
/// Importa de bytes. ext: "stl","obj","ply","3mf","glb","gltf","fbx" (minúsculo, sem ponto)
ImportResult importBytes(const std::string& data, const std::string& ext, const std::string& baseName,
                         const Resolver& resolve = {});

enum class Format { StlBinary, StlAscii, Obj, Ply, ThreeMF, Glb };
const char* formatExt(Format f);
/// Exporta as peças (cada uma separada dentro do arquivo quando o formato permite)
bool exportBytes(const std::vector<Part>& parts, Format f, std::string& out, std::string* err = nullptr);
std::vector<std::string> importExtensions();
}  // namespace r3d::io
