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

## v1.3.0 — contorno/laço com prévia editável (branch `v1.3.0`, a partir de v1.2.0)
Regras: trabalhar só neste branch; não mexer em main, v1.1.0, v1.2.0, tags/releases existentes; sem force-push.
- [x] Núcleo `core/LoopCut`: caminho reto (antigo, intacto) / pela superfície (geodésico) / molde (spline com alças),
      suavização, deslocar (crescer/encolher), desembaraçar nós, tampa plana/abaulada/seguir pontos (bojo ±),
      modos superfície / atravessar tudo / até profundidade (sólido de corte + booleana), folga (kerf), inverter lado,
      linha aberta como faca curva, espelho, dicas de erro; tentativas automáticas mais suaves se o traçado fiel falhar.
- [x] Testes core: 316 ok (laço em zigue-zague e estrela aguda que falhavam no corte antigo agora cortam fechados)
- [x] Ferramenta (ToolContour.cpp): prévia em segundo plano ao fechar/terminar linha (resto + recorte laranja + superfície de
      corte), painel completo (caminho, suavização, desembaraçar, encaixe, canto/suave, alças automáticas, espelhar X/Y/Z,
      profundidade, direção, tampa, bojo, deslocar, folga, manter, inverter, afastar, diagnóstico), alças do molde arrastáveis,
      duplo clique insere/alterna canto, dica de erro na vista, teclas, salvar/abrir .json, desfazer/refazer na sessão (Tool::localUndo)
- [x] Correções: grade do desembaraço 2D (4 s → 55 ms), vizinhança por comprimento de caminho (picos agudos não são "nós"),
      deslocar pela normal da superfície, tentativas mais suaves, saída das booleanas sem solda quando fecha melhor,
      contorno antigo descartado se o documento mudou com outra ferramenta ativa
- [x] Autoteste seção 14 (31 verificações) + ajuda: seção nova "Prévia e molde do contorno" (28 seções, 6 imagens)
- [x] Testes: core 316 ok (Linux e wine), GUI 108 ok / 0 falhas (Linux e wine), abrir no wine ok
- [x] Pacote Fractomi-1.3.0-Windows-x64.zip + SHA256SUMS.txt; capturas em fractomi-entrega/v1.3.0/capturas
- Limites: "folga" só vale em Atravessar/Profundidade; direção da vista é capturada ao fechar (botão "Usar vista atual");
  tampa abaulada muito forte pode encostar na peça (aviso no diagnóstico).

## v1.4.0 — vários contornos (branch v1.4.0)
- [x] núcleo: `loopcut::computeMany` (contornos em sequência, cada um na parte onde estão seus pontos; manter por contorno; avisos de sobreposição; erro claro se a parte foi descartada) + 13 testes
- [x] ContourTool: lista de contornos, seleção, novo contorno, isolamento, ajustes por contorno
- [x] prévia colorida + rótulos, recortar todos/só o selecionado, salvar/abrir v2 (autotestes antigos: 0 falhas)
- [x] autotestes GUI (138 ok, inclui isolamento), ajuda "Vários contornos" (29 seções), README, LEIA-ME, versão 1.4.0
- [x] testes finais: Linux núcleo 329 ok / GUI 138 ok; wine núcleo 329 ok / GUI 138 ok / abre (rc 124); 0 falhas
- [x] zip Fractomi-1.4.0-Windows-x64.zip + SHA256SUMS; capturas em fractomi-entrega/v1.4.0/capturas
- [x] pre-release v1.4.0 (branch v1.4.0)

## v1.5.0 — painel redimensionável + Fenda (branch v1.5.0)
- causa do painel "empurrado": dicas da barra de status (QHBoxLayout) aumentam a largura mínima da janela com vários contornos → a janela passa da tela
- [x] núcleo: fenda (`Params::slit`, lâmina de folga ajustável, margens/ponte, ponta arredondada + alívio, atravessar/profundidade, `separates`, `fitJoined`, computeMany com `slabs`) + 15 testes
- [x] painel: barra de dicas sem largura mínima (HintsBar), divisórias arrastáveis (esq. 180–360, dir. 300–760) com largura salva, duplo clique = padrão, barra flutuante compacta (só ícones) quando a vista fica estreita; teste GUI 1/2/3 contornos
- [x] fenda na interface: tipo por contorno, prévia da lâmina, folga/margens/alívio ao vivo, manter unido (reduzir/usar corte normal), aplicar na mesma peça, editável depois de aplicar (Reaplicar), desfazer restaura contornos; 22 verificações GUI (seção 16)
- [x] ajuda (seção "Fenda", 30 seções, imagens), README, LEIA-ME, versão 1.5.0
- [x] Windows/wine (núcleo 344 ok, interface 160 ok, abre), pacote + SHA256SUMS, pré-lançamento v1.5.0
- testes: Linux núcleo 344 ok / interface 160 ok / 0 falhas; wine idem

## v1.6.0 — sessão do contorno, prévia manual, barra encolhível (branch v1.6.0)
- causa raiz do "contornos voltam": `stash_` (cópia dos contornos para o Ctrl+Z do recorte) nunca era apagado ao excluir; `activate()` → `docChanged()` → `tryRestoreStash()` restaurava sempre que a peça original estava no documento (após Ctrl+Z ou fenda) e ainda recalculava a prévia automática (lento)
- [x] sessão: contornos só existem com a ferramenta ativa; activate/deactivate → endSession (limpa contornos, stash, fenda aplicada, prévia, cálculos); excluir = discardAll (sem volta); pergunta "Deseja descartar os contornos?" (Descartar / Continuar no contorno) ao trocar de ferramenta, Esc, abrir arquivo/projeto, novo projeto e sair; projeto .fractomi nunca guardou contornos (nada a mudar); .json igual
- [x] prévia manual: botão Prévia (painel + barra de baixo, F5), progresso por contorno + cancelar (computeMany com Progress), "prévia desatualizada" (some da vista + selo), Editar prévia (seção com as opções), Atualizar automaticamente (desligado), Recortar sem prévia calcula na hora
- [x] barra da esquerda encolhível (só ícones, 58 px), estado salvo (ui/leftCollapsed), destaque animado acompanha
- [x] testes: núcleo 346 ok; interface 185 ok (seção 17: 25 verificações); regressão comprovada (com o código da 1.5: 4 falhas)
- [x] ajuda (seção nova "Prévia sob demanda e sessão do contorno", 31 seções, barra encolhível, fenda só na sessão), README, LEIA-ME, versão 1.6.0
- [x] Windows/wine (núcleo 346 ok, interface 185 ok, abre), pacote + SHA256SUMS, pré-lançamento v1.6.0
- CPU parada medida com o tempo de CPU do processo (GetProcessTimes no Windows — clock() lá conta tempo de relógio)
