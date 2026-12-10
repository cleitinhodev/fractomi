<p align="center">
  <img src="docs/images/logo.png" width="160" alt="Fractomi">
</p>

<h1 align="center">Fractomi</h1>

<p align="center">
  <b>Corte, encaixes e preparo de modelos 3D para impressão — rápido, offline e gratuito.</b><br>
  <i>Cut, add connectors and prepare 3D models for printing — fast, offline and free.</i>
</p>

<p align="center">
  <a href="https://github.com/cleitinhodev/fractomi/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/cleitinhodev/fractomi?color=7a5cff&label=vers%C3%A3o"></a>
  <a href="LICENSE"><img alt="Licença MIT" src="https://img.shields.io/badge/licen%C3%A7a-MIT-2a6bff"></a>
  <img alt="Plataformas" src="https://img.shields.io/badge/plataformas-Windows%20%7C%20Linux-b04dff">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-5d8dff">
  <img alt="Qt 6" src="https://img.shields.io/badge/Qt-6.8-41cd52">
  <a href="https://www.bugzinho.com/donate"><img alt="Apoie" src="https://img.shields.io/badge/%E2%99%A5-apoie-c77dff"></a>
</p>

<p align="center">
  <a href="#-download">Download</a> •
  <a href="#-recursos">Recursos</a> •
  <a href="#-início-rápido">Início rápido</a> •
  <a href="#-ferramentas">Ferramentas</a> •
  <a href="#-atalhos">Atalhos</a> •
  <a href="#-compilar">Compilar</a> •
  <a href="#-histórico-de-versões">Histórico</a> •
  <a href="#-english">English</a>
</p>

<p align="center">
  <img src="docs/images/janela-principal.png" alt="Janela principal do Fractomi 2.0.0" width="900">
</p>

---

> [!NOTE]
> ### 🧪 Novidades da 2.1.0 (pré-lançamento)
> Este branch (`v2.1.0`) é um **pré-lançamento para testes**; a versão estável continua sendo a **[2.0.0](https://github.com/cleitinhodev/fractomi/releases/tag/v2.0.0)**.
>
> - **Fatiamento de objeto** (`Shift+L`, seção Cortes): desenhe um laço como no Contorno e o Fractomi abre uma **fenda bem fina** ao longo dele **na mesma peça** — ela continua **um único objeto, na mesma camada**, com os dois lados da abertura fechados (estanque). Ex.: abrir uma argola.
> - Opções: **abertura** de 0,05 a 5 mm (atalhos 0,1 / 0,2 / 0,3 / 0,5), **atravessar tudo** ou **profundidade limitada**, **posição** da abertura (centro, lado A ou lado B), **chanfro** nas bordas e **“Manter como um único objeto”**.
> - Sem prévia pesada: enquanto você edita só aparece a faixa na vista; o cálculo roda ao clicar em **Fatiar**, em segundo plano, com progresso e **Cancelar**. Um único Ctrl+Z desfaz.
> - Download: [Releases › v2.1.0](https://github.com/cleitinhodev/fractomi/releases/tag/v2.1.0). O Contorno na superfície (L) continua igual ao da 2.0.0.

## ✨ O que é

O **Fractomi 2.0.0** é um programa de desktop para quem imprime em 3D e precisa **dividir modelos grandes em
partes**, **adicionar encaixes (pinos e furos) com folga correta**, fazer **booleanas**, **esculpir**,
**modelar**, **reparar malhas** e **exportar** em alta resolução — tudo numa interface moderna, em português, com
um **tutorial completo embutido**.

Ele é escrito em **C++20 com Qt 6 e OpenGL**, usa o motor geométrico **[Manifold](https://github.com/elalish/manifold)**
para booleanas robustas e garante que **toda peça cortada sai estanque** (fechada), pronta para o fatiador.

## 📥 Download

| Sistema | Arquivo | Como usar |
|---|---|---|
| **Windows 10/11 (x64)** | [`Fractomi-2.0.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v2.0.0/Fractomi-2.0.0-Windows-x64.zip) | Extraia a pasta e abra **`Fractomi.exe`**. Não precisa instalar. |
| **Linux (x64)** | [`Fractomi-2.0.0-Linux-x64.tar.gz`](https://github.com/cleitinhodev/fractomi/releases/download/v2.0.0/Fractomi-2.0.0-Linux-x64.tar.gz) | Usa o Qt 6.8+ do sistema (Debian 13, Ubuntu 25.04+). Veja `LEIA-ME-LINUX.txt`. |

A **2.0.0** é a versão estável principal. Todas as versões: **[Releases](https://github.com/cleitinhodev/fractomi/releases)**.

## 🚀 Recursos

- **Corte por plano** reto ou **curvado (arco)**, com gizmo, alça de rotação e prévia ao vivo.
- **Corte circular / furo** (cilindro passante ou cego) em qualquer face.
- **Contorno na superfície**: desenhe um laço sobre o modelo e separe exatamente aquela região (ex.: um braço).
- **Pincel de recorte**: pinte a área que vira uma peça nova.
- **Encaixes editáveis**: cilindro, quadrado, hexágono, cônico e esfera; modo **Par** (pino numa peça + furo com folga na outra),
  **Livre** (unir / furar / peça separada) e **pino solto** (furos nas duas peças + pino avulso).
- **Booleanas**: união, diferença e interseção entre peças.
- **Adicionar forma (Shift+A)**: 12 formas prontas (cubo, cilindro, cone, esfera UV, icosfera, toro, plano/grade, círculo/disco, tubo, cápsula, cunha e pirâmide/prisma), cada uma numa **camada nova** e já **fechada (estanque)**. O cartão **Ajustar última operação** (como no Blender) muda tamanho, raio, altura, vértices, anéis, subdivisões e tampa num único passo de desfazer.
- **Modo de edição (Tab)**: seleção de **vértices / arestas / faces** (1 / 2 / 3), clique, Shift+clique, **caixa** (com ou sem raio-X) e **conectados** (L); **G / R / S** e gizmo com trava de eixo, normal (N) e valores digitados; **extrudar** (E), **subdividir**, **faca** (K), **ligar vértices** (J), **excluir** e **dissolver**, **fundir** no centro ou por distância (M). Tudo com desfazer.
- **Esculpir**: 6 pincéis (desenhar, puxar, inflar, achatar, suavizar, beliscar), simetria em X e subdivisão para mais detalhe.
- **Malha**: subdividir (plano ou suave) e suavizar a malha inteira.
- **Verificar e reparar**: buracos, normais invertidas, arestas não-manifold, triângulos degenerados, partes soltas — reparo automático e soldar vértices; **limpeza interna** (restos escondidos dentro, com prévia em vermelho), autointerseções e união de partes sobrepostas.
- **Saúde da malha**: aviso quando uma edição abre a peça, com **Fechar malha automaticamente**; a janela **Exportar** (arquivo único e lote) também avisa e fecha antes de gravar.
- **Medir**: distância entre dois pontos e dimensões da peça.
- **Transformar**: gizmo mover/girar/escalar + atalhos estilo Blender **G / R / S** com trava de eixo **X / Y / Z** e valores digitados.
- **Camadas estilo Blender/Photoshop**: arrastar e soltar, **pastas** e subpastas, **bloqueio**, visibilidade, cores, duplicar, renomear (F2), agrupar (Ctrl+G) e isolar; modos de vista Sólido, Arestas e Raio-X.
- **Projetos `.fractomi`**: Salvar (Ctrl+S), Salvar como, Abrir, Novo e **Abrir recente**. O projeto guarda peças, cores, a árvore de camadas, encaixes ainda não aplicados, seleção e câmera, com verificação de integridade.
- **Importa** STL, OBJ, PLY, 3MF, GLB/GLTF e FBX — **exporta** STL (binário/ASCII), OBJ, PLY, 3MF e GLB, com opção de alta resolução e **exportação em lote** (um arquivo por camada, nomes seguros para o Windows, pastas viram subpastas).
- **Barra da esquerda encolhível**: o botãozinho com a seta, ao lado de “Seleção”, deixa só os **ícones** (o nome aparece na dica); clique de novo para expandir. O estado fica salvo.
- **Painel da direita redimensionável**: arraste a **borda** entre a vista 3D e o painel (300 a 760 px); a largura fica salva e o **duplo clique** volta ao padrão.
- **Navegação** com presets (Fractomi, Blender, Maya, ZBrush), inércia e órbita em torno do cursor.
- **Desfazer/refazer** completo (60 passos).
- **Visual neon** em gradiente azul → violeta com animações — que podem ser **desligadas** ou **reduzidas** em Preferências (sem nenhum custo de CPU quando desligadas).
- **Tutorial completo embutido** (F1), com 27 seções, imagens e **busca**.

| | |
|---|---|
| ![Barra encolhida](docs/images/barra-encolhida.png) <br> **Barra da esquerda só com ícones** | ![Painel largo](docs/images/painel-largo.png) <br> **Painel da direita alargado arrastando a borda** |
| ![Adicionar forma](docs/images/adicionar-forma.png) <br> **Adicionar forma + Ajustar última operação** | ![Modo de edição](docs/images/modo-edicao.png) <br> **Modo de edição (faces)** |
| ![Limpeza interna](docs/images/limpeza-interna.png) <br> **Limpeza interna com prévia** | ![Saúde da malha](docs/images/saude-malha.png) <br> **Aviso de malha aberta + fechar automaticamente** |
| ![Camadas com pastas e bloqueio](docs/images/camadas.png) <br> **Camadas com pastas e bloqueio** | ![Exportação em lote](docs/images/exportar-lote.png) <br> **Exportação em lote com prévia dos nomes** |

## 🖼️ Capturas de tela

| | |
|---|---|
| ![Corte por plano curvo](docs/images/corte-plano-curvo.png) <br> **Corte por plano curvado (arco)** | ![Contorno](docs/images/contorno.png) <br> **Contorno na superfície** |
| ![Encaixes](docs/images/encaixes.png) <br> **Encaixes editáveis** | ![Encaixes em par](docs/images/encaixes-par.png) <br> **Encaixes em par, prontos para aplicar** |
| ![Pincel](docs/images/pincel.png) <br> **Pincel de recorte** | ![Corte circular](docs/images/corte-circular.png) <br> **Corte circular / furo** |
| ![Esculpir](docs/images/esculpir.png) <br> **Esculpir** | ![Verificar](docs/images/verificar.png) <br> **Verificar e reparar** |
| ![Booleanas](docs/images/booleanas.png) <br> **Booleanas** | ![Raio-X](docs/images/raio-x.png) <br> **Modo raio-X** |
| ![Tutorial](docs/images/ajuda-tutorial.png) <br> **Tutorial embutido (F1)** | ![Busca na ajuda](docs/images/ajuda-busca.png) <br> **Busca no tutorial** |
| ![Apoie / Sobre](docs/images/apoie-sobre.png) <br> **Janela Apoie / Sobre (botão ♥)** | ![Preferências](docs/images/preferencias.png) <br> **Preferências e efeitos** |

## ⚡ Início rápido

1. Baixe e extraia o pacote do seu sistema e abra o **Fractomi**.
2. Clique em **Abrir** (Ctrl+O) e escolha seu modelo — ou em **Exemplo** para carregar o boneco de teste.
3. Escolha **Corte por plano** (P), posicione o plano clicando na peça e arrastando o gizmo, e pressione **Enter**.
4. Esconda uma das metades com o **olho** na lista de peças, escolha **Encaixes** (J) e clique na face cortada.
5. Ajuste o encaixe (alças, G/R/S ou o painel), escolha **Par de peças**, confira a **folga** e aplique com **Enter**.
6. Selecione as peças e clique em **Exportar** (Ctrl+E). Pronto para o fatiador!

> Dica: pressione **F1** a qualquer momento — a ajuda abre direto na seção da ferramenta ativa.

## 🧰 Ferramentas

| Ferramenta | Tecla | Para que serve |
|---|:-:|---|
| Selecionar e mover | `V` | Selecionar peças, mover/girar/escalar com gizmo ou G/R/S, valores exatos no painel. |
| Corte por plano | `P` | Dividir a peça por um plano; opção **curvar** transforma o corte num arco. Tampas fechadas automaticamente. |
| Corte circular / furo | `C` | Furo cilíndrico passante ou com profundidade, ou recortar um disco/cilindro como peça nova. |
| Contorno na superfície | `L` | Clique pontos sobre o modelo formando um laço fechado; a região vira uma peça separada e estanque. |
| Fatiamento de objeto *(2.1.0)* | `Shift+L` | Laço como o do Contorno, mas abre uma fenda fina (0,05–5 mm) na mesma peça: continua um único objeto, lados fechados. |
| Pincel de recorte | `B` | Pinte a superfície (Ctrl apaga); a área pintada é separada como nova peça. |
| Encaixes | `J` | Pinos e furos editáveis com 5 formatos; modos Par, Livre e pino solto; folga configurável. |
| Booleanas | `O` | União, diferença e interseção entre duas ou mais peças. |
| Esculpir | `K` | 6 pincéis de escultura com raio, força e simetria em X. |
| Adicionar forma | `Shift+A` | 12 formas prontas (cubo, cilindro, esferas, toro…) numa camada nova, já fechadas; **Ajustar última operação** muda os parâmetros. |
| Editar malha | `Tab` | Vértices, arestas e faces: mover/girar/escalar, extrudar, subdividir, faca, ligar, excluir, dissolver e fundir. |
| Malha | `M` | Subdividir (plano/suave) e suavizar. |
| Verificar e reparar | `Q` | Diagnóstico da malha, reparo automático (buracos, normais, degenerados) e soldar vértices. |
| Medir | `T` | Distância entre dois pontos e dimensões da peça. |

### Folgas recomendadas para encaixes

| Tipo de ajuste | FDM (bico 0,4 mm) | Resina |
|---|---|---|
| Apertado (pressão) | 0,10–0,15 mm | 0,03–0,05 mm |
| Justo (padrão) | 0,20 mm | 0,05–0,10 mm |
| Folgado (gira/desliza) | 0,30–0,40 mm | 0,15 mm |

## ⌨️ Atalhos

| Atalho | Ação | Atalho | Ação |
|---|---|---|---|
| `V` | Selecionar e mover | `P` | Corte por plano |
| `C` | Corte circular / furo | `L` | Contorno na superfície |
| `B` | Pincel de recorte | `J` | Encaixes |
| `O` | Booleanas | `K` | Esculpir |
| `M` | Malha | `Q` | Verificar e reparar |
| `T` | Medir | `Esc` | Voltar a Selecionar / cancelar |
| `Shift+A` | Adicionar forma | `Tab` | Entrar / sair do modo de edição |
| `Shift+L` | Fatiamento de objeto *(2.1.0)* | | |
| `Ctrl+O` | Abrir projeto ou modelo | `Ctrl+E` | Exportar |
| `Ctrl+S` | Salvar projeto | `Ctrl+Shift+S` | Salvar como |
| `Ctrl+N` | Novo projeto | `Ctrl+Shift+E` | Exportar em lote |
| `Ctrl+G` | Agrupar seleção em pasta | `F2` | Renomear camada ou pasta |
| `Ctrl+Z` | Desfazer | `Ctrl+Shift+Z` / `Ctrl+Y` | Refazer |
| `F1` | Ajuda / tutorial | `Enter` | Aplicar a ferramenta |
| `G` / `R` / `S` | Mover / girar / escalar | `X` `Y` `Z` | Travar eixo (durante G/R/S) |
| `A` | Selecionar tudo | `Alt+A` | Limpar seleção |
| `H` | Esconder seleção | `Alt+H` | Mostrar tudo |
| `Shift+D` | Duplicar | `Del` / `X` | Excluir |
| `Shift` + clique | Somar à seleção | `Ctrl` (arrastando) | Inverter o snap |
| `F` | Enquadrar seleção | `Home` | Ver tudo |
| `1` `3` `7` | Frente, direita, topo (Ctrl inverte) | `0` / `5` | Vista 3/4 / perspectiva-ortográfica |
| `Ctrl+roda` / `[` `]` | Tamanho do pincel | `Shift+roda` | Força (Esculpir) |
| `1`–`6` (Esculpir) | Trocar pincel | botão direito (Contorno) | Apagar ponto |

A tabela completa, incluindo a navegação de cada preset, está em **Ajuda → Atalhos completos** (F1).

## 🛠️ Compilar

### Dependências

- CMake ≥ 3.21 e Ninja
- Compilador C++20 (GCC 12+, Clang 15+ ou MinGW-w64 12+)
- Qt **6.5+** (testado com 6.8.2): Core, Gui, Widgets, OpenGL, OpenGLWidgets, Svg, Concurrent
- oneTBB (opcional, para paralelismo no Manifold — `-DR3D_PAR=ON`)
- Incluídas em `third_party/`: Manifold, GLM, miniz, ufbx

### Linux (Debian/Ubuntu)

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-svg-dev libgl-dev libtbb-dev
git clone https://github.com/cleitinhodev/fractomi.git
cd fractomi
cmake -S . -B bld-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C bld-linux
./bld-linux/r3dtests          # testes do núcleo geométrico
./bld-linux/Fractomi          # abre o programa
sudo cmake --install bld-linux   # opcional: instala binário, .desktop e ícones
```

Autoteste da interface (gera capturas e um relatório):

```bash
xvfb-run -a -s "-screen 0 1920x1080x24" ./bld-linux/Fractomi --autotest /tmp/fractomi-autotest
```

### Windows — compilação cruzada a partir do Linux (MinGW-w64)

```bash
sudo apt install g++-mingw-w64-x86-64-posix
# Qt 6.8.2 "MinGW 64-bit" (instalador online do Qt ou aqtinstall):
#   pip install aqtinstall && aqt install-qt windows desktop 6.8.2 win64_mingw -O ~/Qt
#   (o Qt do host, qt6-base-dev, também é necessário para moc/rcc)
export QT_WIN_DIR=$HOME/Qt/6.8.2/mingw_64
cmake -S . -B bld-win -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_PREFIX_PATH=$QT_WIN_DIR \
  -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR=/usr/lib/x86_64-linux-gnu/cmake -DR3D_PAR=OFF
ninja -C bld-win
```

Para distribuir, copie ao lado de `Fractomi.exe`: `Qt6Core/Gui/Widgets/OpenGL/OpenGLWidgets/Svg.dll`,
`platforms/qwindows.dll`, `styles/qmodernwindowsstyle.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
`libwinpthread-1.dll` e um `qt.conf` com `[Paths]` / `Prefix=.` / `Plugins=.`.

### Windows — nativo (MSYS2 ou Qt + MinGW)

```bash
# MSYS2 UCRT64:
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-svg,tbb}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
windeployqt6 build/Fractomi.exe
```

Também funciona com o Qt Creator: abra o `CMakeLists.txt` e escolha um kit Qt 6 (MinGW ou MSVC 2022).

### Ícones

O ícone (todos os tamanhos, `.ico` multi-resolução, favicons) é gerado a partir de uma imagem fonte:

```bash
python3 tools/make_icons.py resources/icon/fractomi-source.png   # requer Pillow, numpy, scipy
```

## 📁 Estrutura

```
src/core/     núcleo geométrico (malha, cortes, encaixes, booleanas, reparo, IO) — sem Qt
src/app/      interface Qt (janela, viewport OpenGL, ferramentas, tutorial, efeitos neon)
tests/        testes do núcleo (230 verificações)
resources/    ícones, imagens do tutorial, .rc do Windows, .desktop do Linux
third_party/  Manifold, GLM, miniz, ufbx
tools/        geração de ícones e das imagens do tutorial
packaging/    LEIA-ME e arquivos do pacote Linux
LICENSES/     licenças de terceiros
```

## 📜 Créditos e licenças

O Fractomi é distribuído sob a **[licença MIT](LICENSE)**. Ele usa os seguintes projetos de terceiros:

| Projeto | Uso | Licença |
|---|---|---|
| [Qt 6](https://www.qt.io/) | Interface, OpenGL, SVG | LGPL v3 (ligação dinâmica; DLLs substituíveis) |
| [Manifold](https://github.com/elalish/manifold) | Booleanas e malhas estanques | Apache 2.0 |
| [GLM](https://github.com/g-truc/glm) | Matemática 3D | MIT |
| [miniz](https://github.com/richgel999/miniz) | Leitura/escrita de 3MF (zip) | MIT |
| [ufbx](https://github.com/ufbx/ufbx) | Importação FBX | MIT (ou domínio público) |
| [oneTBB](https://github.com/oneapi-src/oneTBB) | Paralelismo (build Linux) | Apache 2.0 |
| MinGW-w64 / GCC runtime | Runtime do build Windows | ZPL / GPL com exceção de runtime |

Os textos completos estão em [`LICENSES/`](LICENSES) e acompanham os pacotes.

## 💜 Apoie

O Fractomi é gratuito. Se ele te ajudou, considere apoiar:

- 🌐 Site: **https://www.bugzinho.com/**
- 🎁 Doar: **https://www.bugzinho.com/donate**
- ⭐ Deixe uma estrela aqui no GitHub e reporte problemas em [Issues](https://github.com/cleitinhodev/fractomi/issues).

Dentro do programa, clique no **♥** no canto superior direito.

---

## 📚 Histórico de versões

- **2.1.0** (dez/2026, **pré-lançamento**) — 2.0.0 + **Fatiamento de objeto** (fenda fina na mesma peça).
- **2.0.0** (dez/2026) — versão **estável** atual e base para as próximas. Reúne tudo da 1.2.0 e acrescenta a barra da esquerda encolhível e o painel da direita redimensionável.
- **1.2.0** — formas prontas (Shift+A), modo de edição (Tab), limpeza interna e saúde da malha. Tudo isso entra na 2.0.0.
- **1.1.0** — projetos `.fractomi`, camadas com pastas e bloqueio, exportação em lote. Tudo isso entra na 2.0.0.
- **1.0.0** — primeiro lançamento público (cortes, encaixes, booleanas, escultura, verificar e reparar).
- **1.3.0 a 1.6.0** — pré-lançamentos experimentais (prévia editável do contorno, vários laços, fenda). Essa linha **não foi incorporada** à 2.0.0: o corte por contorno na 2.0.0 é o da 1.2.0. Os branches e as tags dessas versões continuam no repositório, só para consulta.

## 🇺🇸 English

**Fractomi 2.0.0** is the current stable release — a free, offline desktop app for 3D printing. You can split large models into parts (straight or **curved plane cuts**, circular cuts, **surface contour** and **brush** cuts), add **editable connectors** (pins and holes with proper clearance, paired, free or loose-pin), run **boolean** operations, add **primitives** (Shift+A, with an “adjust last operation” panel), **edit** vertices/edges/faces (Tab: extrude, subdivide, knife, dissolve, merge), **sculpt**, **check & repair** meshes (including interior cleanup and one-click “close mesh automatically”, also when exporting), save **`.fractomi` projects**, organize a **layer tree** with folders, drag & drop and locking, and **export** (STL/OBJ/PLY/3MF/GLB), including **batch export** (one file per layer, with subfolders). The left tool bar can collapse to **icons only**, and the **right panel border is draggable**. Every cut part comes out watertight.

It is written in C++20 with Qt 6/OpenGL and the Manifold geometry kernel. The UI and the built-in tutorial (F1, searchable, 27 sections) are in Portuguese; the neon animated look can be turned off in Preferences.

- **Download:** see [Releases](https://github.com/cleitinhodev/fractomi/releases) — Windows x64 zip (portable) and Linux x64 tar.gz, both 2.0.0.
- **Build:** `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build` (Qt 6.5+, C++20). See [Compilar](#-compilar).
- **License:** MIT; third-party licenses in [`LICENSES/`](LICENSES).
- **Support:** https://www.bugzinho.com/donate

The 1.3.0–1.6.0 pre-releases (editable contour preview, multiple loops, slit cuts) were experimental and are **not** part of 2.0.0. Surface contour cutting in 2.0.0 is the 1.2.0 tool. Those branches and tags remain in the repository for reference.

---

<p align="center">
  Desenvolvido por <b>CleitinhoDEV</b> 💜
</p>
