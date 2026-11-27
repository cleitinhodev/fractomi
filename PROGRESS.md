# Recorte3D v3 (C++20 / Qt 6 / Manifold) — progresso

## Estado
- [x] Núcleo geométrico `src/core` (r3dcore): malha, solda, verificação/reparo, BVH, primitivas,
      booleanas (Manifold), corte por plano (reto/curvo), corte circular, contorno na superfície
      (laço fechado, tampa estanque), pincel, encaixes (fixo/solto, folga), subdivisão, escultura,
      importação STL/OBJ/PLY/3MF/GLB/GLTF/FBX, exportação STL bin/ascii, OBJ, PLY, 3MF, GLB.
- [x] Testes `tests/test_core.cpp` (90 verificações passando no Linux).
- [ ] App Qt (tema, viewport OpenGL, ferramentas, painéis)
- [ ] Build Windows (mingw + Qt 6.8.2 mingw_64 em /workspace/qt-win)
- [ ] Capturas Xvfb, teste wine, pacote em /workspace/recorte3d-entrega/v3

## Build
    cmake -S . -B bld-linux -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C bld-linux
    ./bld-linux/r3dtests
