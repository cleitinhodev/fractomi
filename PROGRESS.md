# Recorte3D v3 (C++20 / Qt 6 / Manifold) — progresso

## Estado
- [x] Núcleo geométrico `src/core` (r3dcore): malha, solda, verificação/reparo, BVH, primitivas,
      booleanas (Manifold), corte por plano (reto/curvo), corte circular, contorno na superfície
      (laço fechado, tampa estanque), pincel, encaixes (fixo/solto, folga), subdivisão, escultura,
      importação STL/OBJ/PLY/3MF/GLB/GLTF/FBX, exportação STL bin/ascii, OBJ, PLY, 3MF, GLB.
- [x] Testes `tests/test_core.cpp` (90 verificações passando no Linux).
- [x] App Qt (tema, viewport OpenGL, 11 ferramentas, painéis, exportação, ajuda, autoteste `--autotest dir`)
- [x] Autoteste Xvfb: 24 capturas, 0 falhas (`xvfb-run -a ./bld-linux/Recorte3D --autotest /tmp/at`)
- [x] Build Windows (mingw + Qt 6.8.2 mingw_64 em /workspace/qt-win); autoteste sob wine: 0 falhas
- [x] Capturas Xvfb, teste wine, pacote em /workspace/recorte3d-entrega/v3 (zip Windows ~14 MB)

## Build
    cmake -S . -B bld-linux -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C bld-linux
    ./bld-linux/r3dtests

## Windows (cruzado)
    cmake -S . -B bld-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake \
      -DCMAKE_PREFIX_PATH=/workspace/qt-win/6.8.2/mingw_64 -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib/x86_64-linux-gnu/cmake -DR3D_PAR=OFF -DR3D_BUILD_TESTS=ON
    ninja -C bld-win

## v3.1 — encaixes editáveis (dez/2026)
- [x] Núcleo: `ConnObj` (cilindro/quadrado/hex/cônico/esfera, pos+rotação, diâmetro/largura, acima/abaixo),
      `connApplyPair` (pino unido + furo com folga; ou pino solto como peça), `connApplyFree` (unir/furo/peça separada).
      Testes: 112 verificações (5 formatos em par estanques, sem sobreposição; livre estanque).
- [x] Ferramenta Encaixes refeita (`src/app/ToolConnector.cpp`): clique só em peças visíveis, sem exigir
      duas peças encostadas; prévia semitransparente; gizmo mover/girar/escalar + G/R/S; campos numéricos;
      atalhos de tamanho; duplicar/excluir/lista; modo Par (lista de peças ou seleção de 2 peças) e Livre.
- [x] Desfazer/refazer: colocação, edições (agrupadas) e aplicação; restauração não reenvia malhas inalteradas.
- [x] Avisos (toasts) no rodapé; barra de status não alarga a janela.
- [x] Render: alfa do quadro mantido = 1 via glBlendFuncSeparate (sem pontos amarelos; camada QPainter preservada).
- [x] Autoteste: capturas pela tela real (QWidget::grab omitia gizmos/rotulos QPainter). 31 capturas, 0 falhas.
- [x] Formatos em grade 3+2 (nomes inteiros com fonte do Windows); ajuda F1 e LEIA-ME com o novo fluxo.
- [x] Windows (mingw) sob wine: 112 testes ok, autoteste 0 falhas, abertura normal ok.
- [x] Entrega: /workspace/recorte3d-entrega/v3/Recorte3D-v3.1-Windows-x64.zip (~14 MB), -Linux-x64.tar.gz,
      -codigo-fonte.zip, capturas-v3.1/.
