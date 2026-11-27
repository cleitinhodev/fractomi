#pragma once
#include "core/Mesh.h"

namespace r3d::prims {
Mesh box(const vec3& size, const mat4& t = mat4(1));
/// Tronco de cone ao longo de Z local (z0..z1), "sides" lados, rotação inicial rot (rad)
Mesh frustum(float r0, float r1, float z0, float z1, int sides, const mat4& t = mat4(1), float rot = 0);
Mesh sphere(float r, int seg = 48, int rings = 24, const mat4& t = mat4(1));
/// Cápsula ao longo de Z: cilindro de comprimento h + duas semiesferas
Mesh capsule(float r, float h, const mat4& t = mat4(1), int seg = 40, int rings = 10);

/// Mapeamento do plano curvado (local): u,v -> ponto; fora da área (w x h) segue reto pela tangente
vec3 bentPoint(float u, float v, float w, float h, float bendX, float bendY);
/// Superfície (visual) da área w x h do plano curvado
Mesh bentSurface(float w, float h, float bendX, float bendY, int res = 48);
/// Sólido do lado +Z local do plano curvado, estendido até "ext" além da área
Mesh bentSlab(float w, float h, float bendX, float bendY, float ext, const mat4& t, int res = 64);
float clampBend(float deg);
}  // namespace r3d::prims
