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
  <a href="#-english">English</a>
</p>

<p align="center">
  <img src="docs/images/janela-principal.png" alt="Janela principal do Fractomi" width="900">
</p>

---

## ✨ O que é

O **Fractomi** é um programa de desktop para quem imprime em 3D e precisa **dividir modelos grandes em
partes**, **adicionar encaixes (pinos e furos) com folga correta**, fazer **booleanas**, **esculpir**,
**reparar malhas** e **exportar** em alta resolução — tudo numa interface moderna, em português, com
um **tutorial completo embutido**.

Ele é escrito em **C++20 com Qt 6 e OpenGL**, usa o motor geométrico **[Manifold](https://github.com/elalish/manifold)**
para booleanas robustas e garante que **toda peça cortada sai estanque** (fechada), pronta para o fatiador.

## 📥 Download

| Sistema | Arquivo | Como usar |
|---|---|---|
| **Windows 10/11 (x64)** | [`Fractomi-1.0.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.0.0/Fractomi-1.0.0-Windows-x64.zip) | Extraia a pasta e abra **`Fractomi.exe`**. Não precisa instalar. |
| **Linux (x64)** | [`Fractomi-1.0.0-Linux-x64.tar.gz`](https://github.com/cleitinhodev/fractomi/releases/download/v1.0.0/Fractomi-1.0.0-Linux-x64.tar.gz) | Usa o Qt 6.8+ do sistema (Debian 13, Ubuntu 25.04+). Veja `LEIA-ME-LINUX.txt`. |

Todas as versões: **[Releases](https://github.com/cleitinhodev/fractomi/releases)**.

> 🧪 **Versão de teste 1.6.0** (pré-lançamento): [`Fractomi-1.6.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.6.0/Fractomi-1.6.0-Windows-x64.zip)
> — contornos **só na sessão da ferramenta** (corrige contornos excluídos que voltavam), **prévia manual** (mais leve) e barra da esquerda **encolhível**. Veja [Novidades da 1.6.0](#-novidades-da-160).
>
> 🧪 **Versão de teste 1.5.0** (pré-lançamento): [`Fractomi-1.5.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.5.0/Fractomi-1.5.0-Windows-x64.zip)
> — **Fenda**: recorta um espaço fino na peça **sem separá-la** (braços colados, faca até a metade) e painéis com **largura ajustável**. Veja [Novidades da 1.5.0](#-novidades-da-150).
>
> 🧪 **Versão de teste 1.4.0** (pré-lançamento): [`Fractomi-1.4.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.4.0/Fractomi-1.4.0-Windows-x64.zip)
> — **vários contornos** de uma vez: cada laço com os próprios ajustes, prévia colorida, recortar todos ou só o selecionado. Veja [Novidades da 1.4.0](#-novidades-da-140).
>
> 🧪 **Versão de teste 1.3.0** (pré-lançamento): [`Fractomi-1.3.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.3.0/Fractomi-1.3.0-Windows-x64.zip)
> — contorno/laço com **prévia editável**: segue a superfície, bojo, molde com alças, profundidade, linha como faca. Veja [Novidades da 1.3.0](#-novidades-da-130).
>
> 🧪 **Versão de teste 1.2.0** (pré-lançamento): [`Fractomi-1.2.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.2.0/Fractomi-1.2.0-Windows-x64.zip)
> — formas prontas (Shift+A), modo de edição (Tab), limpeza interna e saúde da malha. Veja [Novidades da 1.2.0](#-novidades-da-120).
>
> 🧪 **Versão de teste 1.1.0** (pré-lançamento): [`Fractomi-1.1.0-Windows-x64.zip`](https://github.com/cleitinhodev/fractomi/releases/download/v1.1.0/Fractomi-1.1.0-Windows-x64.zip)
> — projetos `.fractomi`, camadas com pastas e bloqueio, exportação em lote. Veja [Novidades da 1.1.0](#-novidades-da-110).

## 🆕 Novidades da 1.6.0

- **Corrigido: contornos excluídos voltavam** ao trocar de ferramenta e voltar ao Contorno (e o programa ficava lento
  recalculando a prévia deles). A causa era a cópia dos contornos guardada para o Ctrl+Z do recorte, que nunca era apagada.
- **Contornos só enquanto a ferramenta está aberta**: ao sair com contornos marcados (trocar de ferramenta, Esc, abrir arquivo ou
  projeto, novo projeto, fechar), o Fractomi pergunta **“Deseja descartar os contornos?”** — *Descartar* ou *Continuar no contorno*.
  Ao voltar, começa do zero; excluir é de vez; depois de um recorte os contornos são limpos. O Ctrl+Z de um recorte devolve os
  contornos só dentro da ferramenta; depois de sair, só a peça volta. (“Reaplicar fenda” vale só dentro da sessão.)
- **Prévia manual**: mover pontos ou mudar ajustes não recalcula mais o recorte — só as linhas mexem. O botão **Prévia** (F5), no
  painel e na barra de baixo, calcula em segundo plano, com progresso e **Cancelar**. Depois aparece **Editar prévia** com as opções
  (tipo, profundidade, tampa, bojo, deslocar, folga, fenda…). Se algo mudar, a prévia fica **desatualizada** (some da vista, com aviso)
  até você clicar em **Atualizar prévia**; **Atualizar automaticamente** é opcional (desligado). **Recortar** funciona sem prévia.
- **Barra da esquerda encolhível**: o botãozinho com a seta deixa só os ícones (nomes nas dicas); clique de novo para expandir.
  O estado fica salvo e o destaque animado acompanha.

| | |
|---|---|
| ![Prévia manual](docs/images/contorno-previa-manual.png) <br> **Prévia pelo botão e Editar prévia** | ![Prévia desatualizada](docs/images/contorno-desatualizada.png) <br> **Mover pontos só marca a prévia como desatualizada** |
| ![Pergunta ao sair](docs/images/pergunta-sair.png) <br> **Sair com contornos: descartar ou continuar** | ![Barra encolhida](docs/images/barra-encolhida.png) <br> **Barra da esquerda só com ícones** |

## 🆕 Novidades da 1.5.0

- **Fenda (recortar sem separar)**: novo tipo de recorte por contorno. Em vez de dividir a peça, remove uma **lâmina fina**
  ao longo do contorno — ideal para **braços muito colados** ao corpo ou uma **“faca” que corta só metade** do objeto. As faces dos
  dois lados ficam **fechadas** e continuam encaixando certinho, e tudo segue sendo **o mesmo objeto** (mesma camada, nome, cor e pasta).
- **Ajustes ao vivo na prévia**: **folga da fenda** (0,05–2 mm, padrão 0,2 mm; a lâmina removida aparece destacada),
  **atravessar** ou **até a profundidade**, **margens** no início/fim (positivas deixam material, negativas estendem a fenda),
  **ponta arredondada** com furo de alívio.
- **Garantir que a peça continue inteira**: se a fenda for separar a peça, o diagnóstico avisa e oferece **Reduzir até ficar
  unida** ou **Usar corte normal**.
- **Editável depois de aplicar**: o contorno continua na peça — ajuste e clique em **Reaplicar fenda**; **Ctrl+Z** volta a peça
  original mantendo os contornos. Fendas e cortes normais podem ser misturados na lista de contornos (um único passo de desfazer).
- O painel explica a **folga mínima para impressão** (~0,2–0,3 mm em FDM, 0,1–0,15 mm em resina).
- **Painel da direita corrigido e redimensionável**: com vários contornos o painel não “foge” mais para a direita (a causa era a
  barra de dicas aumentando a largura mínima da janela). Arraste a **borda** do painel da direita ou da barra da esquerda para
  alargar; a largura fica salva (duplo clique volta ao padrão). Textos longos quebram linha e não há rolagem horizontal.

| | |
|---|---|
| ![Prévia da fenda](docs/images/fenda-previa.png) <br> **Prévia da fenda e seus ajustes** | ![Fenda aplicada](docs/images/fenda-resultado.png) <br> **Fenda aplicada na mesma peça (Reaplicar)** |
| ![Painel alargado](docs/images/painel-largo.png) <br> **Painel alargado arrastando a borda** | |

## 🆕 Novidades da 1.4.0

- **Vários contornos na mesma peça**: depois de fechar um laço, comece outro **sem perder o primeiro** — clique na peça fora
  do contorno pronto ou use **+ Novo contorno** (Shift+N). Ideal para recortar áreas diferentes (os dois braços, um rebaixo…).
- **Ajustes por contorno**: a lista **Contornos** à direita (Contorno 1, Contorno 2…) seleciona qual contorno o painel edita —
  caminho, profundidade, tampa, bojo, deslocar, folga, lado, o que manter. Clicar num contorno na peça também o seleciona.
- **Cada contorno fecha sozinho**: o Contorno 2 só fecha no próprio 1º ponto; pontos e traços dos outros contornos são ignorados
  enquanto você desenha (nada de “grudar” no laço anterior).
- **Prévia de todos juntos**, cada recorte na sua cor e com o nome ao lado; **diagnóstico por contorno** (✓, ✗ com dica,
  ⚠ sobreposição).
- **Recortar todos** (Enter) em **um único passo de desfazer**, ou **Recortar só o selecionado** — os outros continuam marcados
  na peça que fica.
- **Renomear, mostrar/ocultar, duplicar, espelhar cópia (o outro braço), excluir** e **aplicar estes ajustes a todos**.
- Contornos que se cruzam são recortados **em sequência** com aviso; **Ctrl+Z** da edição e **Salvar/Abrir contorno** (.json)
  agora guardam todos os contornos (arquivos da 1.3 continuam abrindo). Com um contorno só, tudo funciona como antes.

| | |
|---|---|
| ![Vários contornos](docs/images/contornos-varios.png) <br> **Três contornos com ajustes diferentes** | ![Painel](docs/images/contornos-painel.png) <br> **Lista de contornos e diagnóstico** |

## 🆕 Novidades da 1.3.0

- **Contorno com prévia editável**: ao fechar o laço (ou terminar uma linha) o corte não acontece na hora — aparece a
  **prévia** com o recorte em laranja, o resto na cor da peça e a superfície de corte translúcida. **Recortar** (Enter)
  aplica exatamente a prévia; **Esc** descarta.
- **Caminho que segue a superfície** entre os pontos (não corta mais em linha reta por dentro da peça), o modo **Reto**
  antigo continua disponível, e o **Molde**: curva suave com **alças arrastáveis**, ponto **canto vivo / suave**, suavização.
- **Forma do recorte**: tampa **plana**, **abaulada** (Curvatura/Bojo para fora ou para dentro) ou **seguindo os pontos**;
  **Atravessar** a peça toda ou cortar **até uma profundidade** (rebaixo, fundo arredondado); **deslocar** (crescer/encolher),
  **folga entre partes**, **inverter lado** e **o que manter** (as duas, só o recorte, só o resto).
- **Laços tortos também cortam**: cantos agudos, pontos irregulares e laços cruzados são **desembaraçados automaticamente**;
  se mesmo assim não der, o **Diagnóstico** e uma dica na vista dizem **por que** e **o que fazer**, com o trecho em vermelho.
- **Linha aberta como faca curva** (Shift+Enter), **encaixe em vértices/arestas**, **espelhar** o contorno (X/Y/Z),
  **desfazer/refazer** dentro da edição (Ctrl+Z), **salvar/abrir contorno** (.json), duplo clique para inserir pontos e teclas
  de atalho (W, D, N, I, [ ], X, E).

| | |
|---|---|
| ![Prévia do contorno](docs/images/contorno-previa.png) <br> **Laço irregular: prévia antes de recortar** | ![Molde](docs/images/contorno-molde.png) <br> **Molde com alças** |
| ![Profundidade](docs/images/contorno-profundidade.png) <br> **Até profundidade (rebaixo)** | ![Linha](docs/images/contorno-linha.png) <br> **Linha aberta como faca** |

## 🆕 Novidades da 1.2.0

- **Adicionar forma (Shift+A)**: cubo, cilindro, cone, esfera UV, icosfera, toro, plano/grade, círculo/disco, tubo, cápsula, cunha e
  pirâmide/prisma — cada uma numa **camada nova**, já **fechada (estanque)** para servir de base ou entrar em **Booleanas**.
  O cartão **Ajustar última operação** (como no Blender) muda tamanho, raio, altura, vértices, anéis, subdivisões e tampa na hora,
  num único passo de desfazer. Formas abertas (plano sem espessura, cilindro sem tampa) vêm com aviso.
- **Modo de edição (Tab)**: seleção de **vértices / arestas / faces** (1 / 2 / 3), clique, Shift+clique, **caixa** (com ou sem
  raio-X) e **conectados** (L); **G / R / S** e gizmo com trava de eixo, normal (N) e valores digitados; **extrudar** (E),
  **subdividir**, **faca** (K), **ligar vértices** (J), **excluir** e **dissolver**, **fundir** no centro ou por distância (M).
  Tudo com desfazer.
- **Limpeza interna** (em Verificar e reparar): remove peças escondidas dentro, paredes internas, faces duplicadas, triângulos
  degenerados e vértices soltos, com **prévia em vermelho** e resumo; mantém ocos intencionais. Também **procura
  autointerseções** e **une partes sobrepostas** numa casca só.
- **Saúde da malha**: quando uma edição abre uma peça que estava fechada, aparece um aviso na vista com **Fechar malha
  automaticamente**; a janela **Exportar** (arquivo único e lote) avisa sobre peças abertas e fecha antes de gravar.

| | |
|---|---|
| ![Adicionar forma](docs/images/adicionar-forma.png) <br> **Adicionar forma + Ajustar última operação** | ![Modo de edição](docs/images/modo-edicao.png) <br> **Modo de edição (faces)** |
| ![Limpeza interna](docs/images/limpeza-interna.png) <br> **Limpeza interna com prévia** | ![Saúde da malha](docs/images/saude-malha.png) <br> **Aviso de malha aberta + fechar automaticamente** |

## 🆕 Novidades da 1.1.0

- **Projetos `.fractomi`**: Salvar (Ctrl+S), Salvar como (Ctrl+Shift+S), Abrir (Ctrl+O), Novo (Ctrl+N) e **Abrir recente**. O projeto guarda
  peças e malhas, cores, a árvore de camadas (pastas, ordem, visibilidade, bloqueio), encaixes ainda não aplicados, seleção e câmera.
  Formato versionado, compactado, com verificação de integridade e gravação segura; o programa avisa sobre alterações não salvas.
- **Camadas estilo Blender/Photoshop**: arrastar e soltar para reordenar, **pastas** (com subpastas, recolher, renomear com F2, Ctrl+G
  agrupa a seleção) e **bloqueio** por camada e por pasta — a peça bloqueada continua visível, mas não é selecionada nem editada.
  Esconder/bloquear uma pasta vale para tudo dentro dela.
- **Exportação em lote**: um arquivo por camada, com o nome da camada (ajustado para valer no Windows), pastas viram subpastas,
  opção de não sobrescrever, prévia dos nomes, alta resolução e relatório no fim.
- O painel da direita **volta ao topo** ao trocar de ferramenta.
- O destaque da ferramenta ativa na barra da esquerda **desliza suavemente** (sem rastro ou “fantasma”); com animações reduzidas ou
  desligadas ele pula direto.

| | |
|---|---|
| ![Camadas com pastas e bloqueio](docs/images/camadas.png) <br> **Camadas com pastas e bloqueio** | ![Exportação em lote](docs/images/exportar-lote.png) <br> **Exportação em lote com prévia dos nomes** |

## 🚀 Recursos

- **Corte por plano** reto ou **curvado (arco)**, com gizmo, alça de rotação e prévia ao vivo.
- **Corte circular / furo** (cilindro passante ou cego) em qualquer face.
- **Contorno na superfície**: desenhe um laço sobre o modelo e separe exatamente aquela região (ex.: um braço), com prévia editável (bojo, molde, profundidade) antes de recortar.
- **Pincel de recorte**: pinte a área que vira uma peça nova.
- **Encaixes editáveis**: cilindro, quadrado, hexágono, cônico e esfera; modo **Par** (pino numa peça + furo com folga na outra),
  **Livre** (unir / furar / peça separada) e **pino solto** (furos nas duas peças + pino avulso).
- **Booleanas**: união, diferença e interseção entre peças.
- **Esculpir**: 6 pincéis (desenhar, puxar, inflar, achatar, suavizar, beliscar), simetria em X e subdivisão para mais detalhe.
- **Adicionar forma (Shift+A)**: 12 formas paramétricas em camadas novas, com **Ajustar última operação**.
- **Modo de edição (Tab)**: vértices, arestas e faces — mover/girar/escalar, extrudar, subdividir, faca, ligar, excluir, dissolver e fundir.
- **Malha**: subdividir (plano ou suave) e suavizar a malha inteira.
- **Verificar e reparar**: buracos, normais invertidas, arestas não-manifold, triângulos degenerados, partes soltas — reparo automático e soldar vértices;
  **limpeza interna** (restos escondidos dentro), autointerseções e união de partes sobrepostas.
- **Saúde da malha**: aviso quando uma edição abre a peça e **Fechar malha automaticamente**, também na exportação.
- **Medir**: distância entre dois pontos e dimensões da peça.
- **Transformar**: gizmo mover/girar/escalar + atalhos estilo Blender **G / R / S** com trava de eixo **X / Y / Z** e valores digitados.
- **Camadas e pastas**: arrastar e soltar, pastas e subpastas, bloqueio, visibilidade, cores, duplicar, renomear, isolar; modos de vista Sólido, Arestas e Raio-X.
- **Projetos `.fractomi`**: salve e reabra o trabalho inteiro (peças, camadas, encaixes, câmera), com arquivos recentes.
- **Importa** STL, OBJ, PLY, 3MF, GLB/GLTF e FBX — **exporta** STL (binário/ASCII), OBJ, PLY, 3MF e GLB, com opção de alta resolução e **exportação em lote** (um arquivo por camada, com subpastas).
- **Navegação** com presets (Fractomi, Blender, Maya, ZBrush), inércia e órbita em torno do cursor.
- **Desfazer/refazer** completo.
- **Visual neon** em gradiente azul → violeta com animações — que podem ser **desligadas** ou **reduzidas** em Preferências (sem nenhum custo de CPU quando desligadas).
- **Tutorial completo embutido** (F1), com 27 seções, imagens e **busca**.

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
| Contorno na superfície | `L` | Clique pontos sobre o modelo formando um laço fechado (ou uma linha); ajuste a prévia e Recortar: a região vira uma peça separada e estanque. |
| Pincel de recorte | `B` | Pinte a superfície (Ctrl apaga); a área pintada é separada como nova peça. |
| Encaixes | `J` | Pinos e furos editáveis com 5 formatos; modos Par, Livre e pino solto; folga configurável. |
| Booleanas | `O` | União, diferença e interseção entre duas ou mais peças. |
| Esculpir | `K` | 6 pincéis de escultura com raio, força e simetria em X. |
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
tests/        testes do núcleo (112 verificações)
resources/    ícones, imagens do tutorial, .rc do Windows, .desktop do Linux
third_party/  Manifold, GLM, miniz, ufbx
tools/        geração de ícones e das imagens do tutorial
packaging/    LEIA-ME distribuído com os pacotes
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

## 🇺🇸 English

**Fractomi** is a free, offline desktop app for 3D printing: split large models into parts (straight or
**curved plane cuts**, circular cuts, **surface contour** and **brush** cuts), add **editable connectors**
(pins and holes with proper clearance, paired, free or loose-pin), run **boolean** operations, **sculpt**,
**check & repair** meshes, measure and **export** (STL/OBJ/PLY/3MF/GLB). Version 1.1.0 (pre-release) added `.fractomi`
project files, a layer tree with folders, drag & drop and locking, and batch export (one file per layer, with subfolders).
Version 1.2.0 (pre-release) adds Blender-like primitives (Shift+A, with an "adjust last operation" panel), an edit mode (Tab) for
vertices/edges/faces with extrude, subdivide, knife, dissolve and merge, an interior cleanup that removes hidden leftovers inside
models, and mesh-health warnings with one-click "close mesh automatically", also offered when exporting. Version 1.3.0 (pre-release) turns the
surface contour/lasso into an editable cut: the path follows the surface, closing the loop shows a live preview (domed/flat/follow-points cap,
bulge, through-all or to-depth, offset, kerf, side to keep, editable spline with handles, mirror, snap, save/load, in-session undo), sharp or
self-crossing loops are untangled automatically, and failures explain why with a hint. Version 1.4.0 (pre-release) allows several
contours on the same part, each with its own settings (a contour list on the right; each loop closes only on its own first point),
previews them together in distinct colours and cuts all of them in one undo step, or only the selected one. Version 1.5.0 (pre-release) adds a per-contour "slit" mode that removes a
thin, adjustable slab (default 0.2 mm) along the contour without separating the part — e.g. arms glued to a body or a knife that cuts
only half-way — keeping one watertight object on the same layer, with live preview, end margins, rounded relief, a "keep joined" check
and re-apply after applying; the side panels are now resizable by dragging their borders. Version 1.6.0 (pre-release) keeps contours only while the
contour tool is open (leaving asks "discard the contours?"; deleted contours no longer come back), makes the heavy cut preview
manual (a Preview button with progress and cancel, an "edit preview" section, a stale-preview badge and an optional auto-update) and
adds a collapsible, icon-only left toolbar. Every cut part comes out watertight.
It is written in C++20 with Qt 6/OpenGL and the Manifold geometry kernel. The UI and the built-in
tutorial (F1, searchable, 31 sections) are in Portuguese; the neon animated look can be turned off in Preferences.

- **Download:** see [Releases](https://github.com/cleitinhodev/fractomi/releases) — Windows x64 zip (portable) and Linux x64 tar.gz.
- **Build:** `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build` (Qt 6.5+, C++20). See [Compilar](#-compilar).
- **License:** MIT; third-party licenses in [`LICENSES/`](LICENSES).
- **Support:** https://www.bugzinho.com/donate

---

<p align="center">
  Desenvolvido por <b>CleitinhoDEV</b> 💜
</p>
