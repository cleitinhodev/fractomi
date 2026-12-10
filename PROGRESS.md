# Fractomi (antigo Recorte3D) — C++20 / Qt 6 / Manifold — progresso

## Estado
- [x] Núcleo geométrico `src/core` (r3dcore): malha, solda, verificação/reparo, BVH, primitivas,
      booleanas (Manifold), corte por plano (reto/curvo), corte circular, contorno na superfície
      (laço fechado, tampa estanque), pincel, encaixes (fixo/solto, folga), subdivisão, escultura,
      importação STL/OBJ/PLY/3MF/GLB/GLTF/FBX, exportação STL bin/ascii, OBJ, PLY, 3MF, GLB.
- [x] Testes `tests/test_core.cpp` (90 verificações passando no Linux).
- [x] App Qt (tema, viewport OpenGL, 11 ferramentas, painéis, exportação, ajuda, autoteste `--autotest dir`)
- [x] Autoteste Xvfb: 24 capturas, 0 falhas (`xvfb-run -a ./bld-linux/Fractomi --autotest /tmp/at`)
- [x] Build Windows (mingw + Qt 6.8.2 mingw_64 em /workspace/qt-win); autoteste sob wine: 0 falhas
- [x] Capturas Xvfb, teste wine, pacote em /workspace/recorte3d-entrega/v3 (zip Windows ~14 MB)

## Build
    cmake -S . -B bld-linux -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C bld-linux
    ./bld-linux/r3dtests

## Windows (cruzado)
    export QT_WIN_DIR=/workspace/qt-win/6.8.2/mingw_64
    cmake -S . -B bld-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake \
      -DCMAKE_PREFIX_PATH=$QT_WIN_DIR -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib/x86_64-linux-gnu/cmake -DR3D_PAR=OFF -DR3D_BUILD_TESTS=ON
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

## Fractomi 1.0.0 (dez/2026)
- [x] Renomeado para **Fractomi** (alvo CMake, Fractomi.exe, título, QSettings org/app com migração do Recorte3D,
      cabeçalhos dos exportadores, LEIA-ME, .desktop). Nomes internos (r3dcore, namespace r3d) mantidos.
- [x] Ícone: `tools/make_icons.py` (remove fundo branco/escuro, gera PNG 16–1024, .ico multi-tamanho, favicons).
      Ícone original do usuário em `resources/icon/fractomi-source.png` (fundo já transparente) aplicado;
      o .rc agora é recompilado quando o .ico muda (OBJECT_DEPENDS).
- [x] Versão 1.0.0 no app e no VERSIONINFO do .exe (`resources/fractomi.rc.in`); AppUserModelID no Windows.
- [x] Efeitos neon (`src/app/Neon.*`): linha/título animados, halo da ferramenta, barra de progresso, coração,
      logo animado; fundo gradiente opcional. Preferências: efeitos on/off, reduzir animações (sem timer quando off).
- [x] Ajuda = tutorial completo (22 seções, 17 imagens, busca, Anterior/Próximo); abre na seção da ferramenta ativa.
- [x] Botão ♥ → janela Apoie/Sobre (Site, Doar, GitHub, “Desenvolvido por: CleitinhoDEV”, versão).
- [x] Testes: núcleo 112 ok (Linux e wine); autoteste 42 ok, 0 falhas (Xvfb e wine).
- [x] LICENSE (MIT), LICENSES/ de terceiros, .gitignore, README.md com capturas em docs/images/.
- [x] Pacotes: /workspace/fractomi-entrega/Fractomi-1.0.0-Windows-x64.zip (~15 MB) e -Linux-x64.tar.gz.
- [x] Publicado: https://github.com/cleitinhodev/fractomi — release v1.0.0.

## v1.1.0 (branch `v1.1.0`, dez/2026) — pré-lançamento publicado
Regras: trabalhar só neste branch; não mexer em main, tags existentes nem no release v1.0.0; sem force-push.
- [x] Núcleo: `core/FileNames` (nomes seguros p/ Windows, únicos) e `core/Project` (.fractomi versionado,
      blocos, zlib, CRC) + testes (147 ok).
- [x] Documento: pastas, ordem, bloqueio, visibilidade herdada; projeto ↔ documento; desfazer inclui árvore
      (visibilidade/bloqueio não são passos de desfazer, como já era o olho na 1.0).
- [x] Painel de camadas em árvore (arrastar/soltar, pastas, subpastas, F2, recolher, cadeado, olho, Ctrl+G, Subir/Descer, Mover para).
- [x] Arquivo: Novo/Abrir/Abrir recente/Salvar/Salvar como, Ctrl+N/O/S/Shift+S, aviso de alterações (● no título).
- [x] Exportação em lote (Ctrl+Shift+E): nomes seguros, subpastas, não sobrescrever, prévia, relatório; subpastas existentes reaproveitadas.
- [x] Painel direito volta ao topo ao trocar de ferramenta (11 ferramentas testadas).
- [x] Destaque da ferramenta: QVariantAnimation 200 ms OutCubic, redireciona do ponto atual, reduzido = pula; sem fundo :checked.
- [x] Ajuda (seção Camadas e pastas reescrita, nova seção Projetos, lote em Exportar, atalhos; 23 seções, 19 imagens), README, LEIA-ME, versão 1.1.0.
- [x] Autoteste Linux: 57 verificações, 0 falhas (seção 12 nova); núcleo 147 ok.
- [x] Windows (MinGW) + wine: núcleo 147 ok, autoteste 57 ok, abertura normal ok; pacote Fractomi-1.1.0-Windows-x64.zip
- [x] Branch v1.1.0 publicado; pre-release https://github.com/cleitinhodev/fractomi/releases/tag/v1.1.0 (zip + SHA256SUMS.txt); 1.0.0 continua Latest.

## v1.2.0 (branch `v1.2.0`, a partir de `v1.1.0`, dez/2026) — concluído
Regras: trabalhar só neste branch; não mexer em main, v1.1.0, tags/releases existentes; sem force-push.
- [x] Núcleo: `core/Shapes` (12 primitivas paramétricas fechadas), `core/EditMesh` (faces coplanares, extrudar,
      subdividir, faca, ligar vértices, excluir, dissolver, fundir), `core/Cleanup` (cascas/faces internas,
      duplicadas, degenerados, vértices soltos; autointerseções) + testes (229 ok).
- [x] Ferramenta "Adicionar forma" (Shift+A) com painel "Ajustar última operação" (um passo de desfazer)
- [x] Modo de edição (Tab): vértice/aresta/face (1/2/3), clique/Shift/caixa (raio-X), G/R/S + gizmo, E, K, J, X, M, subdividir,
      dissolver; faces guardadas por malha (desfazer volta às mesmas faces); teclas valem com foco no painel
- [x] Limpeza interna no Verificar (prévia vermelha + resumo), autointerseções, unir partes sobrepostas
- [x] Saúde da malha: faixa de aviso quando uma peça fecha→abre + "Fechar malha automaticamente"; aviso e fechamento
      automático na janela Exportar (único e lote); cartão no modo de edição
- [x] Ajuda: 4 seções novas (27) + imagens; README, LEIA-ME, versão 1.2.0; autoteste seção 13 (Linux 0 falhas, core 230 ok)
- [x] Testes: core 230 ok (Linux e wine), GUI 79 ok / 0 falhas (Linux e wine), abrir no wine ok
- [x] Pacote `Fractomi-1.2.0-Windows-x64.zip` + SHA256SUMS.txt; branch `v1.2.0` publicado; pre-release v1.2.0 (v1.0.0 continua Latest)
- Limites conhecidos: faces do modo de edição não vão para o projeto (recalculadas ao abrir: faces coplanares vizinhas se juntam);
  extrudar só faces; modo de edição até 400 mil triângulos; autointerseções até 3 milhões de triângulos (sob demanda).

## v2.0.0 (branch `v2.0.0`, a partir de `v1.2.0` = 273884c, dez/2026) — base estável
Decisão do usuário: esquecer 1.3.0–1.6.0 (prévias/contornos) e voltar à 1.2.0, que cortou melhor. Só duas peças portadas:
- [x] Barra da esquerda encolhível (da v1.6.0): botão chevron ao lado de "Seleção", só ícones + dicas, estado salvo (`ui/leftCollapsed`), destaque acompanha.
- [x] Borda arrastável do painel da direita (da v1.5.0, só o lado direito; esquerda continua fixa): QSplitter vista|painel, 300–760 px,
      salvo em `ui/rightPanelWidth`, duplo clique = 344; barra flutuante de baixo encolhe para ícones se faltar espaço.
- [x] Correção de estouro: `HintsBar` (dicas da barra de status com largura mínima 0) — a 1.2.0 tinha o mesmo QWidget simples.
- [x] Ajuda (interface), README, LEIA-ME, versão 2.0.0 (CMake → exe/Sobre/pacote). Sem mudanças no núcleo nem nas ferramentas.
- [x] Autoteste seção 14 (22 verificações novas). Linux: núcleo 230 ok, interface 101 ok / 0 falhas. Wine: idem. Abre normal no wine.
- [x] Pacote `Fractomi-2.0.0-Windows-x64.zip` + SHA256SUMS.txt em /workspace/fractomi-entrega/v2.0.0. WIP abandonado da v1.7.0 guardado em `git stash` (não publicado).
- [x] README reescrito como documento da 2.0.0 (recursos unificados, histórico 1.3–1.6 à parte, capturas novas, pacote Linux 2.0.0 no mesmo release).

## v2.1.0 (branch `v2.1.0`, a partir de `v2.0.0` = fa5f752, dez/2026) — pré-lançamento
- [x] Nova ferramenta **Fatiamento de objeto** (`slice`, Shift+L, Cortes logo abaixo do Contorno): mesmo desenho do laço do Contorno
      (SliceTool herda ContourTool; o Contorno não mudou: só `private`→`protected` e métodos virtuais, mesmo texto/comportamento).
- [x] Núcleo `core/Slice.{h,cpp}`: lâmina fechada = superfície do laço (projeção no plano médio, alturas preservadas) engrossada pela
      abertura; subtração Manifold; resultado sempre estanque ou erro em PT-BR sem alterar a peça. Atravessar / profundidade limitada,
      posição centro/lado A/lado B, chanfro, contagem de partes e volume removido.
- [x] Sem prévia booleana: só a faixa (bordas A/B e fundo) na vista. Fatiar roda em QtConcurrent com etapas, Cancelar (Esc) imediato.
- [x] "Manter como um único objeto" (padrão): `setMesh` na mesma camada (id, nome, cor, pasta, bloqueio/visibilidade); desligado → `replaceWith`.
      Um passo de desfazer. Laço vale só na sessão da ferramenta.
- [x] Ajuda (seção nova com 2 imagens + atalho), README (nota 2.1.0), LEIA-ME, versão 2.1.0.
- [x] Testes: núcleo 248 ok (18 novos), interface 128 ok (27 novos), 0 falhas em Linux e wine; argola de 1.048.576 tri fatiada em ~1,4 s (Linux) / 3,3 s (wine).
