#pragma once
#include "core/Mesh.h"
namespace r3d {
/// Subdivisão: smooth=true -> Loop (arestas vivas acima de creaseDeg preservadas); false -> só divide (forma idêntica)
Mesh subdivide(const Mesh& m, bool smooth, float creaseDeg = 40.0f);
/// Divide até a maior aresta ficar <= maxEdge (alta resolução para exportação), sem alterar a forma
Mesh refineUniform(const Mesh& m, float maxEdge, size_t maxTris = 20000000);
}
