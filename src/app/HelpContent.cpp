// Conteúdo do tutorial (janela de Ajuda). HTML simples suportado pelo QTextBrowser.
#include "Help.h"

#define K(x) "<span class=k>" x "</span>"
#define IMG(f, cap) "<p class=img><img src=':/help/" f ".png'><br><span class=cap>" cap "</span></p>"
#define TIP(x) "<table class=tip width='100%'><tr><td>💡 " x "</td></tr></table>"
#define WARN(x) "<table class=warn width='100%'><tr><td>⚠️ " x "</td></tr></table>"

const std::vector<HelpSection>& helpSections() {
  static const std::vector<HelpSection> S = {
{"intro", "Introdução", "sample", R"(
<h1>Bem-vindo ao Fractomi</h1>
<p>O <b>Fractomi</b> é um programa para <b>preparar modelos 3D para impressão</b>: você abre um modelo,
corta em partes que cabem na mesa da impressora, adiciona <b>encaixes</b> (pinos e furos com folga) para
montar depois, conserta malhas com problemas e exporta tudo pronto para o fatiador.</p>
<h3>O que dá para fazer</h3>
<ul>
<li><b>Cortar</b> com plano reto ou curvo (arco), com cortador circular/esférico, com um contorno desenhado sobre a
superfície ou pintando a região com um pincel — todas as peças saem <b>fechadas (estanques)</b>.</li>
<li><b>Encaixes</b> editáveis: cilindro, quadrado, hexágono, cônico ou esfera, aplicados em par (pino + furo com folga),
como pino solto ou livres numa peça só.</li>
<li><b>Booleanas</b> (unir, subtrair, interseção), <b>escultura</b> com 6 pincéis, <b>subdivisão</b> e alta resolução.</li>
<li><b>Verificar e reparar</b> malhas (buracos, normais invertidas, vértices soltos) e <b>medir</b> distâncias.</li>
<li>Importa STL, OBJ, PLY, 3MF, GLB/GLTF e FBX; exporta STL, OBJ, PLY, 3MF e GLB.</li>
<li><b>Camadas com pastas</b>, arrastar e soltar e <b>bloqueio</b>; <b>projetos .fractomi</b> que guardam tudo; exportação
<b>em lote</b> (um arquivo por camada, com subpastas).</li>
</ul>
<h3>Primeiros 60 segundos</h3>
<ol>
<li>Ao abrir, um <b>boneco de exemplo</b> é carregado. Use-o para testar (botão <b>Exemplo</b> no topo recarrega).</li>
<li>Gire a vista com o <b>botão direito</b> do mouse, mova com o <b>botão do meio</b> e dê zoom com a <b>roda</b>.</li>
<li>Escolha <b>Corte por plano</b> (tecla <b>P</b>), clique no boneco e pressione <b>Enter</b>: pronto, duas peças.</li>
<li>Exporte com <b>Exportar</b> (<b>Ctrl+E</b>).</li>
</ol>
)" TIP("Toda operação pode ser desfeita com " K("Ctrl+Z") " (60 passos). Operações pesadas rodam em segundo plano: a vista continua navegável enquanto processa.")},

{"interface", "Interface", "solid", R"(
<h1>Interface</h1>
)" IMG("interface", "Janela principal: ferramentas à esquerda, vista 3D no centro, painel e lista de peças à direita.") R"(
<h3>Barra superior</h3>
<ul>
<li><b>Arquivo</b> (menu com Novo, Abrir, Abrir recente, Salvar, Salvar como, Importar, Exportar, Exportar em lote e Sair),
<b>Abrir</b>, <b>Salvar</b>, <b>Exemplo</b> e <b>Exportar</b>; <b>desfazer/refazer</b> (o texto da dica mostra o que será desfeito).</li>
<li>O título da janela mostra o nome do projeto; um <b>●</b> antes do nome indica alterações ainda não salvas.</li>
<li><b>Sólido / Arestas / Raio-X</b>: modo de exibição. Raio-X deixa as peças translúcidas para ver por dentro.</li>
<li><b>Navegação</b>: escolha o estilo de mouse que você já conhece (Fractomi, Blender, Maya, ZBrush).</li>
<li>⚙️ <b>Preferências</b>, ❔ <b>Ajuda</b> (F1) e ❤️ <b>Apoie / Sobre</b>.</li>
</ul>
<h3>Barra da esquerda — ferramentas</h3>
<p>Agrupadas em <b>Seleção</b>, <b>Cortes</b>, <b>Montagem</b>, <b>Modelagem</b> e <b>Análise</b>. Passe o mouse para ver o
atalho e uma dica. <b>Esc</b> sempre volta para Selecionar.</p>
<p><b>Encolher a barra</b>: o botãozinho com a seta (no alto, ao lado de “Seleção”) deixa só os <b>ícones</b> — o nome de cada
ferramenta aparece na dica ao passar o mouse. Clique de novo para expandir. O estado fica salvo para a próxima vez.</p>
)" IMG("barra_encolhida", "Barra da esquerda encolhida: só os ícones, com o destaque na ferramenta ativa.") R"(
<h3>Painel da direita</h3>
<p>Mostra as opções da ferramenta ativa em <b>cartões</b>. Campos numéricos aceitam digitação (Enter confirma) e
roda do mouse. Ao trocar de ferramenta o painel <b>volta sempre ao topo</b>. Embaixo fica o painel de <b>Camadas</b>
(veja a seção Camadas e pastas).</p>
<p><b>Largura ajustável</b>: arraste a <b>borda</b> entre a vista 3D e o painel da direita (ou a barra da esquerda) para
alargar ou estreitar; a largura fica salva para a próxima vez. <b>Duplo clique</b> na borda volta ao tamanho padrão. Textos
longos (como nomes de contornos) quebram linha ou são abreviados — o painel nunca passa da janela.</p>
)" IMG("painel_largo", "Painel da direita alargado arrastando a borda, com dois contornos (um de nome comprido).") R"(
<h3>Vista 3D</h3>
<ul>
<li><b>Cubo de vista</b> no canto: clique numa face, aresta ou canto para olhar daquela direção.</li>
<li>Botões abaixo do cubo: <b>enquadrar seleção</b> (F), <b>ver tudo</b> (Home) e <b>perspectiva/ortográfica</b> (5).</li>
<li><b>Cartão de instruções</b> no canto superior esquerdo: explica a ferramenta ativa (pode fechar no ×).</li>
<li><b>Avisos</b> aparecem embaixo, no centro (verde = sucesso, amarelo = atenção, vermelho = erro).</li>
</ul>
<h3>Barra de status</h3>
<p>Mostra o que cada botão do mouse e as principais teclas fazem <b>naquela ferramenta</b>, a mensagem atual e o
total de peças e triângulos.</p>
)"},

{"nav", "Navegação e presets", "move", R"(
<h1>Navegação e presets</h1>
<p>Escolha o preset em <b>Navegação</b> na barra superior. A barra de status sempre mostra os comandos do preset ativo.</p>
<h3>Fractomi (padrão)</h3>
<table class=grid>
<tr><th>Ação</th><th>Mouse / teclado</th></tr>
<tr><td>Girar a vista</td><td>)" K("Botão direito") R"( arrastar (gira em torno do ponto sob o cursor)</td></tr>
<tr><td>Mover a vista</td><td>)" K("Botão do meio") R"( arrastar, ou )" K("Shift") R"( + botão direito</td></tr>
<tr><td>Zoom</td><td>)" K("Roda") R"( (em direção ao cursor), ou )" K("Ctrl") R"( + botão direito</td></tr>
<tr><td>Sem mouse de 3 botões</td><td>)" K("Alt") R"( + botão esquerdo gira; )" K("Alt+Shift") R"( + esquerdo move</td></tr>
</table>
<h3>Blender</h3>
<p>)" K("Botão do meio") R"( gira, )" K("Shift") R"( + meio move, )" K("Ctrl") R"( + meio ou roda dá zoom.</p>
<h3>Maya</h3>
<p>)" K("Alt") R"( + esquerdo gira, )" K("Alt") R"( + meio move, )" K("Alt") R"( + direito dá zoom.</p>
<h3>ZBrush</h3>
<p>Arrastar com o esquerdo <b>no vazio</b> gira (com )" K("Alt") R"( move, com )" K("Ctrl") R"( zoom); botão direito gira,
)" K("Alt") R"( + direito move.</p>
<h3>Vistas rápidas (todos os presets)</h3>
<table class=grid>
<tr><td>)" K("F") R"(</td><td>Enquadrar a seleção</td><td>)" K("Home") R"(</td><td>Ver tudo</td></tr>
<tr><td>)" K("1") R"(</td><td>Frente (Ctrl: trás)</td><td>)" K("3") R"(</td><td>Direita (Ctrl: esquerda)</td></tr>
<tr><td>)" K("7") R"(</td><td>Topo (Ctrl: baixo)</td><td>)" K("0") R"(</td><td>Vista 3/4</td></tr>
<tr><td>)" K("5") R"(</td><td>Perspectiva / ortográfica</td><td>Cubo</td><td>Clique em face, aresta ou canto</td></tr>
</table>
)" TIP("Em Preferências dá para desligar a <b>inércia</b> (a vista continuar girando depois de soltar) e o giro em torno do ponto sob o cursor.")},

{"import", "Importar modelos", "open", R"(
<h1>Importar modelos</h1>
<ul>
<li><b>Abrir</b> (<b>Ctrl+O</b>) ou <b>arraste</b> arquivos para a janela. Dá para abrir vários de uma vez.
Um arquivo <b>.fractomi</b> abre como projeto (substitui o atual); modelos são <b>somados</b> à cena.</li>
<li>Formatos: <b>STL</b> (binário e texto), <b>OBJ</b>, <b>PLY</b>, <b>3MF</b> (todas as peças), <b>GLB/GLTF</b> e <b>FBX</b>.</li>
<li>Unidade: o Fractomi trabalha em <b>milímetros</b>, como os fatiadores. Se o modelo vier minúsculo ou gigante, selecione a peça e
aperte <b>S</b>, digite o fator e <b>Enter</b> (ex.: <b>S 1000</b> para modelos feitos em metros, <b>S 25.4</b> para polegadas),
ou digite o tamanho em <b>Tamanho (mm)</b> na ferramenta Selecionar.</li>
<li>Vértices repetidos são <b>soldados</b> na importação; a peça já aparece na lista com o diagnóstico
(estanque ou com bordas abertas).</li>
</ul>
)" WARN("Faces <b>avermelhadas</b> mostram o lado de dentro da malha (buraco ou normal invertida). Use <b>Verificar e reparar</b> antes de cortar.")},

{"plane", "Corte por plano (P)", "plane", R"(
<h1>Corte por plano <span class=key>P</span></h1>
)" IMG("plano", "O plano com as alças: setas e anéis posicionam, cantos redimensionam, losangos laranja curvam.") R"(
<h3>Passo a passo</h3>
<ol>
<li><b>Clique</b> na peça: o plano vai até aquele ponto. <b>Ctrl+clique</b> alinha o plano à superfície clicada.</li>
<li>Arraste as <b>setas</b> para mover, os <b>anéis</b> para girar e os <b>cantos</b> para mudar o tamanho do retângulo.</li>
<li>No painel, <b>Plano de corte</b> traz botões de direção (horizontal, frontal, lateral), <b>Da vista</b> (de frente para a câmera)
e <b>Inverter lado</b>; posição e ângulos exatos em mm e graus.</li>
<li>Pressione <b>Enter</b> (ou <b>Cortar</b>). As duas metades recebem <b>tampas fechadas</b>.</li>
</ol>
<h3>Curvar em arco</h3>
<p>Arraste os <b>losangos laranja</b> ou use <b>Curvar em X/Y (arco)</b> em <b>Tamanho e curvatura</b>: o corte vira uma superfície curva
— ótimo para separar cabeças, cúpulas ou seguir a forma do modelo. <b>Deixar reto</b> zera a curvatura.
Fora do retângulo o corte continua reto, na direção da borda.</p>
)" IMG("plano_curvo", "Corte curvo: o arco segue a forma do ombro.") R"(
<h3>Opções</h3>
<ul>
<li><b>Ver plano através da peça</b>: mostra o plano mesmo por trás da malha.</li>
<li><b>Afastar peças</b>: depois do corte, separa as metades um pouco (só visual) para você enxergar o resultado.</li>
<li>Com várias peças selecionadas, o plano corta <b>todas</b> de uma vez.</li>
</ul>
)" TIP("Se aparecer “O plano não atravessa a peça”, mova o plano para dentro dela (clique de novo na peça).")},

{"circle", "Corte circular / furo (C)", "circle", R"(
<h1>Corte circular / furo <span class=key>C</span></h1>
)" IMG("circular", "Cortador cilíndrico posicionado na superfície.") R"(
<ol>
<li><b>Clique</b> na superfície: o cortador entra na peça, alinhado à face.</li>
<li>Arraste o <b>ponto branco</b> da borda para mudar o <b>raio</b> e o <b>losango</b> para a <b>profundidade</b>.</li>
<li>Escolha <b>Cilindro</b> ou <b>Esfera</b> (cavidades redondas). Em <b>Posição e direção</b> há valores exatos.</li>
<li><b>Atravessar a peça toda</b> faz um furo passante. <b>Manter o miolo como peça</b> guarda o pedaço retirado como nova peça
(útil para tampas e ímãs).</li>
<li><b>Enter</b> recorta.</li>
</ol>
)" TIP("Para alojar um ímã de 6×3 mm, use diâmetro 6,2–6,4 mm e profundidade 3,2 mm.")},

{"contour", "Contorno na superfície (L)", "contour", R"(
<h1>Contorno na superfície <span class=key>L</span></h1>
)" IMG("contorno", "Pontos clicados sobre a malha; o traço segue a superfície entre eles.") R"(
<h3>Dois modos de desenhar</h3>
<ul>
<li><b>Pontos</b>: clique sobre a peça para criar pontos. O traço <b>segue a superfície</b> entre eles, contornando o que estiver
na frente (não corta em linha reta por dentro da peça).</li>
<li><b>Laço livre</b>: segure o botão e desenhe em volta da parte (ex.: em volta de um braço).</li>
</ul>
<h3>Fechar, ver a prévia e recortar</h3>
<ol>
<li>Feche clicando no <b>primeiro ponto</b> (ou Enter). Nada é cortado na hora.</li>
<li>Clique em <b>Prévia</b> (F5 — no painel ou na barra de baixo) para calcular o recorte: o recorte em <b>laranja</b>, o resto na
cor da peça e a superfície de corte em azul translúcido. Veja <b>Prévia sob demanda e sessão</b>.</li>
<li>Ajuste à vontade: arraste pontos, clique no traço para inserir e, em <b>Editar prévia</b>, mude o bojo, a profundidade, o
lado… Depois clique em <b>Atualizar prévia</b>.</li>
<li><b>Recortar</b> (Enter) aplica o recorte — com prévia atualizada, exatamente o que ela mostra; sem prévia, calcula na hora.
<b>Esc</b> ou <b>Cancelar</b> descarta. Depois, Ctrl+Z desfaz o corte.</li>
</ol>
<p>As duas partes recebem <b>a mesma tampa</b> — fecham perfeitamente (estanques) e encaixam uma na outra.</p>
)" IMG("contorno_braco", "Para separar um braço, dê a volta completa nele.") R"(
<h3>Linha aberta (faca)</h3>
<p>Com 2 ou mais pontos, <b>Terminar linha</b> (Shift+Enter) usa o traço como uma <b>faca curva</b> que atravessa a peça na
direção da vista: a peça é dividida dos dois lados da linha.</p>
)" TIP("Para tirar só um pedaço da superfície (ex.: um emblema), contorne a área; para separar um membro, dê a volta inteira em torno dele.")},

{"contourpreview", "Prévia e molde do contorno", "lasso", R"(
<h1>Prévia e molde do contorno</h1>
<p>Mesmo que o laço não seja perfeito — com cantos agudos, pontos tortos ou cruzado — dá para ajustar até o recorte ficar
como você quer. As opções ficam em <b>Editar prévia</b> (aparece depois de calcular a primeira prévia); clique em
<b>Atualizar prévia</b> (F5) para ver cada mudança — ou ligue <b>Atualizar automaticamente</b>. <b>Recortar</b> aplica exatamente a
prévia atualizada.</p>
)" IMG("contorno_previa", "Laço irregular com cantos agudos: a prévia mostra o recorte (laranja) antes de cortar.") R"(
<h3>Caminho entre os pontos</h3>
<ul>
<li><b>Superfície</b> (padrão): segue a superfície da peça entre os pontos.</li>
<li><b>Reto</b>: como nas versões anteriores (liga os pontos pelo plano entre eles).</li>
<li><b>Molde</b>: curva suave editável. Cada ponto ganha <b>alças</b> roxas: arraste para curvar (Alt solta as duas alças).
<b>Duplo clique</b> num ponto (ou C sobre ele) alterna <b>canto vivo</b> / <b>suave</b>. <b>Alças automáticas</b> volta ao padrão.</li>
<li><b>Suavização</b> arredonda o caminho inteiro; <b>Desembaraçar automaticamente</b> desfaz nós e cruzamentos.</li>
<li><b>Encaixar em vértices e arestas</b> prende os pontos na malha; <b>Espelhar X/Y/Z</b> copia o contorno para o outro lado
(ex.: o outro braço).</li>
</ul>
)" IMG("contorno_molde", "Molde: alças arrastáveis em cada ponto para desenhar a curva com precisão.") R"(
<h3>Forma do recorte</h3>
<ul>
<li><b>Superfície</b>: fecha com uma tampa pelo contorno. <b>Plana</b>, <b>Abaulada</b> ou <b>Seguir pontos</b> (a tampa acompanha
a altura dos pontos, como um molde).</li>
<li><b>Curvatura / Bojo</b>: deixa a tampa oval <b>para fora</b> (+) ou <b>para dentro</b> (−) do recorte. Teclas [ e ].</li>
<li><b>Atravessar</b>: corta tudo o que estiver dentro do contorno, de um lado a outro (na direção da vista ou da normal do laço).</li>
<li><b>Profundidade</b>: corta só até a profundidade escolhida (rebaixo); com bojo, o fundo fica arredondado.</li>
<li><b>Deslocar contorno</b> cresce (+) ou encolhe (−) o laço; <b>Folga entre partes</b> remove uma faixa entre recorte e resto
(encaixe com folga para impressão).</li>
<li><b>O que manter</b>: as duas partes, só o recorte ou só o resto. <b>Inverter lado</b> (I) troca qual lado é o recorte.</li>
<li><b>Afastar o recorte na prévia</b> (E) separa visualmente a peça para conferir.</li>
</ul>
)" IMG("contorno_bojo", "Bojo +45%: a tampa abaulada para fora do recorte.") R"(
)" IMG("contorno_profundidade", "Até profundidade: rebaixo de 5 mm com o contorno em estrela.") R"(
)" IMG("contorno_linha", "Linha aberta como faca curva atravessando a peça.") R"(
<h3>Quando não dá para cortar</h3>
<p>O cartão <b>Diagnóstico</b> e uma dica ao lado do contorno explicam <b>por que</b> e <b>o que fazer</b>; o trecho com
problema fica em <b>vermelho</b> e o cruzamento é marcado com um X.</p>
)" IMG("contorno_dica", "Laço cruzado (com o desembaraço desligado): o motivo e a sugestão aparecem ao lado.") R"(
<h3>Sessão de edição</h3>
<ul>
<li><b>Ctrl+Z / Ctrl+Shift+Z</b> desfazem e refazem as edições do contorno (pontos, alças, espelho…).</li>
<li><b>Salvar contorno…</b> / <b>Abrir contorno…</b> guardam o contorno e os ajustes num arquivo .json para reutilizar.</li>
<li>Para recortar <b>várias áreas</b> de uma vez, veja <b>Vários contornos</b>.</li>
<li>Teclas: Enter recorta · Esc descarta · W caminho · D profundidade · N tampa · I inverte · X espelha · E afasta ·
Delete apaga o ponto sob o mouse.</li>
</ul>
)" TIP("Se o corte falhar com a tampa, tente “Suavização” maior, “Desembaraçar automaticamente” ou o modo “Atravessar”, que sempre fecha as peças.")},

{"contourmulti", "Vários contornos (recortar várias áreas)", "layers", R"(
<h1>Vários contornos de uma vez</h1>
<p>Às vezes a peça precisa ser recortada em <b>áreas diferentes</b> (os dois braços, um rebaixo no peito…). Depois de fechar
um laço, faça outro <b>sem perder o primeiro</b>: cada contorno tem os <b>próprios ajustes</b> e todos aparecem juntos na prévia,
cada um na sua cor e com o nome ao lado.</p>
)" IMG("contorno_varios", "Três contornos com ajustes diferentes: rebaixo (laranja), tampa abaulada (verde) e o braço (roxo).") R"(
<h3>Como fazer</h3>
<ol>
<li>Feche o primeiro contorno (clique no 1º ponto). A prévia aparece.</li>
<li>Comece outro: <b>clique na peça fora do contorno pronto</b>, ou use <b>+ Novo contorno</b> (Shift+N).</li>
<li>Cada contorno <b>fecha sozinho</b>: o Contorno 2 só fecha no <b>próprio</b> 1º ponto. Enquanto você desenha, os pontos e o
traço dos outros contornos são ignorados — clicar em cima deles só adiciona um ponto ao contorno atual.</li>
<li>Para editar outro contorno, selecione-o na lista <b>Contornos</b> (à direita) ou clique nele na peça (com o atual fechado).
Os ajustes do painel (caminho, profundidade, tampa, bojo, deslocar, folga, lado, o que manter…) valem só para o selecionado.</li>
<li><b>Recortar todos</b> (Enter) aplica todos os contornos prontos em <b>um único passo</b> de desfazer.
<b>Recortar só o selecionado</b> corta apenas ele; os outros continuam marcados na peça que fica.</li>
</ol>
)" IMG("contorno_painel", "Painel: lista de contornos (cor, nome, mostrar/ocultar) e diagnóstico de cada um.") R"(
<h3>Lista de contornos</h3>
<ul>
<li><b>Renomear</b> (ou duplo clique no nome), <b>Mostrar/ocultar</b> (a caixinha; oculto fica fora do recorte),
<b>Duplicar</b>, <b>Espelhar cópia</b> (cria o contorno do outro lado, ex.: o outro braço) e <b>Excluir</b> (Esc).</li>
<li><b>Aplicar estes ajustes a todos</b> copia os ajustes do selecionado para todos os contornos.</li>
<li>Contornos abertos ou ocultos não entram no recorte (o diagnóstico avisa).</li>
<li>Ctrl+Z / Ctrl+Shift+Z desfazem também criar, excluir e duplicar contornos. <b>Salvar contorno…</b> guarda todos num .json.</li>
</ul>
)" IMG("contorno_restantes", "Depois de “Recortar só o selecionado”: os outros contornos continuam prontos na peça que ficou.") R"(
<h3>Contornos que se cruzam</h3>
<p>Os contornos são recortados <b>em sequência</b>, na ordem da lista, cada um na parte onde estão os seus pontos. Se dois se
cruzam ou encostam, o diagnóstico do contorno mostra <b>⚠ sobreposição</b>; o segundo corta a parte que sobrou do primeiro.
Se um contorno ficar sobre uma parte que outro descartou (“O que manter”), aparece o motivo e a dica.</p>
)" IMG("contorno_sobreposicao", "Dois contornos sobrepostos: aviso no diagnóstico e recorte em sequência.") R"(
)" TIP("Com um contorno só, tudo funciona exatamente como antes.")},

{"contourslit", "Fenda (recortar sem separar)", "scissors", R"(
<h1>Fenda — recortar sem separar a peça</h1>
<p>Às vezes não se quer <b>dividir</b> a peça, e sim <b>abrir um espaço fino</b> dentro dela: braços muito colados ao corpo,
dedos grudados, ou uma “faca” que corta só <b>metade</b> do objeto enquanto a outra metade continua unida. A <b>Fenda</b>
remove uma lâmina fina ao longo do contorno: as faces dos dois lados ficam <b>fechadas</b> (cada braço com a sua
superfície) e continuam <b>encaixando certinho</b>, mas tudo segue sendo <b>o mesmo objeto</b> — mesma camada, nome, cor e
pasta.</p>
)" IMG("fenda_previa", "Prévia da fenda entre dois blocos encostados: a lâmina removida aparece destacada e os ajustes ficam no painel.") R"(
<h3>Como fazer</h3>
<ol>
<li>Em <b>Contorno na superfície</b>, desenhe uma <b>linha</b> (pontos + <b>Terminar linha</b>, Shift+Enter) entre as partes
coladas, ou um laço fechado.</li>
<li>Clique em <b>Prévia</b>, depois em <b>Editar prévia</b> e, em <b>Tipo de recorte (deste contorno)</b>, escolha
<b>Fenda (unida)</b>.</li>
<li>Clique em <b>Prévia</b> e ajuste em <b>Editar prévia</b> (Atualizar prévia mostra cada mudança):
<ul>
<li><b>Folga da fenda</b> (0,05–2 mm; padrão 0,2 mm): a espessura da lâmina removida.</li>
<li><b>Profundidade do corte</b>: <b>Atravessar</b> (de lado a lado na direção do corte) ou <b>Profundidade</b> (só até a
medida escolhida, a partir da superfície).</li>
<li><b>Margem no início / no fim</b>: positiva deixa material sem cortar na ponta; negativa estende a fenda além do último
ponto (para sair da peça por inteiro).</li>
<li><b>Ponta arredondada (alívio)</b> e <b>Raio do alívio</b>: um furinho redondo no fim da fenda, que evita uma quina viva
e deixa a ponta mais resistente.</li>
<li><b>Garantir que a peça continue inteira</b>: se a fenda for separar a peça, o diagnóstico avisa e oferece
<b>Reduzir até ficar unida</b> (diminui a profundidade/aumenta as margens) ou <b>Usar corte normal</b>.</li>
</ul></li>
<li><b>Recortar</b> (Enter) aplica a fenda <b>na mesma peça</b>.</li>
</ol>
)" IMG("fenda_resultado", "Fenda aplicada: a peça continua uma só e fechada; o contorno continua editável (Reaplicar fenda).") R"(
<h3>Continua editável (enquanto a ferramenta estiver aberta)</h3>
<ul>
<li>Depois de aplicar, o contorno <b>fica na peça</b>: mude a folga, as margens ou a profundidade e clique em
<b>Reaplicar fenda</b> — a fenda é refeita a partir da peça original (um passo de desfazer “Reajustar fenda”).</li>
<li><b>Ctrl+Z</b> volta a peça original e mantém os contornos, para você ajustar e aplicar de novo.</li>
<li>Isso vale <b>só enquanto a ferramenta Contorno estiver aberta</b>: ao sair, os contornos são descartados (o programa
pergunta antes) e o Reaplicar deixa de existir. A fenda já aplicada continua na peça; o Ctrl+Z depois disso só volta a malha.</li>
<li>Em <b>Vários contornos</b>, cada contorno tem o próprio tipo: dá para ter fendas e cortes normais juntos, aplicados
num único passo de desfazer.</li>
</ul>
<h3>Folga para impressão</h3>
<p>Para as faces <b>não grudarem</b> na impressão é preciso uma folga mínima: cerca de <b>0,2–0,3 mm em FDM</b> e
<b>0,1–0,15 mm em resina</b>. Folgas muito finas podem fundir; muito grossas deixam o encaixe frouxo.</p>
)" TIP("A fenda nunca cria uma peça nova: se a ideia é realmente separar, use o tipo “Separar”.")},

{"contoursession", "Prévia sob demanda e sessão do contorno", "eye", R"(
<h1>Prévia sob demanda e sessão do contorno</h1>
<p>Calcular o recorte é a parte pesada. Por isso a prévia só é calculada <b>quando você pede</b>: mover pontos, alças ou
mudar ajustes é sempre leve — só as linhas do contorno se mexem.</p>
)" IMG("contorno_previa_manual", "Prévia calculada pelo botão Prévia; Editar prévia aberto logo abaixo, com as opções do recorte.") R"(
<h3>Prévia</h3>
<ul>
<li><b>Prévia</b> (F5), no painel e na barra de baixo: calcula em segundo plano. Com vários contornos, mostra o progresso
(“contorno 2 de 3”); <b>Cancelar</b> (ou F5 de novo) interrompe.</li>
<li>Depois da primeira prévia aparece <b>Editar prévia</b>: tipo (separar / fenda), profundidade, tampa, bojo, deslocar, folga,
lado, o que manter, folga da fenda…</li>
<li>Se os pontos ou ajustes mudarem, a prévia fica <b>desatualizada</b>: ela some da vista e aparece o aviso
“⚠ Prévia desatualizada”. Clique em <b>Atualizar prévia</b> (F5).</li>
<li><b>Atualizar automaticamente</b> (desligado por padrão) recalcula sozinho depois de cada mudança — mais pesado em peças grandes.</li>
<li><b>Recortar</b> funciona com ou sem prévia: sem prévia atualizada, calcula na hora e aplica. O <b>diagnóstico</b> vem da última
prévia ou do cálculo do Recortar.</li>
<li>Parado, nada fica calculando em segundo plano.</li>
</ul>
)" IMG("contorno_desatualizada", "Ponto movido depois da prévia: só as linhas mudam e o aviso pede para atualizar.") R"(
<h3>Os contornos valem só nesta ferramenta</h3>
<ul>
<li>Os contornos — e toda a memória deles (prévia, Ctrl+Z da edição, <b>Reaplicar fenda</b>) — existem <b>só enquanto a ferramenta
Contorno está aberta</b>.</li>
<li>Ao sair com contornos marcados (trocar de ferramenta, Esc, abrir arquivo ou projeto, novo projeto, fechar o programa), o
Fractomi pergunta <b>“Deseja descartar os contornos?”</b>: <b>Descartar</b> sai; <b>Continuar no contorno</b> fica onde está.
Sem contornos, não pergunta nada.</li>
<li>Ao voltar, a ferramenta <b>começa do zero</b>. <b>Excluir</b> um contorno é de vez.</li>
<li>Depois de um recorte os contornos são limpos — menos os que não foram recortados em “Recortar só o selecionado”, que ficam
enquanto a ferramenta estiver aberta.</li>
<li>Dentro da ferramenta, o Ctrl+Z de um recorte devolve a peça e os contornos para ajustar. Depois de sair, o Ctrl+Z só devolve a
peça. Para guardar contornos, use <b>Salvar contorno…</b> (.json); os projetos .fractomi não guardam contornos.</li>
</ul>
)" IMG("pergunta_sair", "Ao trocar de ferramenta com contornos: Descartar ou Continuar no contorno.") R"(
)" TIP("Para peças grandes, desenhe e ajuste todos os pontos primeiro e calcule a prévia uma vez no fim.")},

{"brush", "Pincel de recorte (B)", "brush", R"(
<h1>Pincel de recorte <span class=key>B</span></h1>
)" IMG("pincel", "A região pintada (laranja) vira uma peça separada.") R"(
<ol>
<li><b>Pinte</b> a parte que quer separar. Pode pintar a parte inteira ou só um <b>anel</b> em volta dela.</li>
<li><b>Ctrl</b> apaga; <b>Ctrl+roda</b> ou <b>[ ]</b> mudam o tamanho do pincel.</li>
<li>A malha é <b>refinada automaticamente</b> sob o pincel para a borda ficar suave.</li>
<li>Buracos dentro da área pintada são preenchidos automaticamente.</li>
<li><b>Cortar região pintada</b> (Enter) separa; <b>Limpar pintura</b> (Esc) recomeça.</li>
</ol>
)"},

{"connectors", "Encaixes (J)", "connector", R"(
<h1>Encaixes <span class=key>J</span></h1>
<p>Encaixes são <b>pinos e furos</b> para montar as peças depois de impressas. No Fractomi eles são <b>objetos editáveis</b>:
aparecem semitransparentes e numerados, você ajusta à vontade e só no final aplica.</p>
)" IMG("encaixes_colocados", "Metade da frente escondida pelo olho; dois encaixes na face cortada, com as alças de mover.") R"(
<h3>Fluxo completo (par de peças)</h3>
<ol>
<li><b>Corte</b> a peça (ex.: Corte por plano). As duas metades ficam no mesmo lugar.</li>
<li>Na lista de peças, clique no <b>olho</b> da metade da frente para <b>escondê-la</b>. O clique só acerta peças visíveis.</li>
<li>Escolha <b>Encaixes</b> (J) e <b>clique na face cortada</b>: o encaixe aparece alinhado à superfície.
Clique de novo em outro lugar para pôr mais encaixes.</li>
<li><b>Ajuste</b> o encaixe selecionado:
 <ul>
 <li><b>Na tela</b>: setas = mover, anéis = girar, quadradinhos = escalar (escolha Mover/Girar/Escalar no painel).
 Arraste o <b>ponto</b> do encaixe para deslizá-lo sobre a superfície (ele se realinha à face).</li>
 <li><b>Teclado</b>: )" K("G") R"( mover, )" K("R") R"( girar, )" K("S") R"( escalar; depois )" K("X") K("Y") K("Z") R"( trava o eixo
 (Z = normal da face) e você pode digitar o valor. )" K("Enter") R"( confirma, )" K("Esc") R"( cancela.</li>
 <li><b>Painel</b>: formato, tamanhos rápidos ⌀3/5/8/12, diâmetro, largura Y (com “seção proporcional”), quanto fica
 <b>acima</b> e <b>abaixo</b> da face, topo do cônico, posição e rotação exatas, <b>Girar 90°</b>, <b>Virar ↕</b> e <b>Alinhar à face</b>.</li>
 </ul></li>
<li>No cartão <b>Aplicar</b>, modo <b>Par de peças</b>:
 <ul>
 <li><b>Peça do pino</b>: recebe o encaixe (união).</li>
 <li><b>Peça encaixada</b>: recebe o furo com <b>folga</b> (padrão 0,20 mm).</li>
 <li>Escolha nas listas, ou <b>selecione duas peças na lista de peças</b> (a 1ª vira o pino, a 2ª o furo). <b>Trocar ↔</b> inverte;
 <b>Usar seleção</b> pega a seleção atual.</li>
 </ul></li>
<li>Clique em <b>Aplicar encaixes</b> (Enter). Pronto: as duas peças continuam estanques.</li>
</ol>
)" IMG("encaixes_par", "Cartão Aplicar no modo Par de peças: peça do pino, peça encaixada, folga e pino solto.") R"(
<h3>Pino solto</h3>
<p>Ligue <b>Pino solto (furo nas duas peças)</b>: as duas peças recebem furo com folga e o pino vira uma <b>peça separada</b>
para imprimir à parte (bom para pinos fortes impressos deitados).</p>
<h3>Modo Livre (uma peça só)</h3>
<p>Em <b>Livre (uma peça)</b>, escolha a peça e a operação:</p>
<ul>
<li><b>Unir</b>: o encaixe vira parte da peça (pinos, apoios, pés).</li>
<li><b>Furo</b>: subtrai o encaixe com a <b>folga do furo</b> (alojamentos, furos para parafuso ou ímã).</li>
<li><b>Peça separada</b>: o encaixe vira uma nova peça.</li>
</ul>
)" IMG("encaixe_livre", "Modo livre: encaixe hexagonal no peito do boneco, pronto para virar furo.") R"(
<h3>Organizar</h3>
<p>A lista <b>Encaixes</b> mostra todos (clique para editar). <b>Duplicar</b> (Shift+D), <b>Excluir</b> (Del) e <b>Limpar</b>.
Colocar, ajustar e aplicar podem ser desfeitos com <b>Ctrl+Z</b>.</p>
)" TIP("Folga sugerida: <b>0,15–0,25 mm</b> em FDM e <b>0,05–0,10 mm</b> em resina. Para pinos que entram apertado, comece com 0,15 mm e teste.")},

{"boolean", "Booleanas (O)", "boolean", R"(
<h1>Booleanas <span class=key>O</span></h1>
)" IMG("booleanas", "Escolha a peça A e as peças B; o resultado é sempre uma malha fechada.") R"(
<ol>
<li>Clique na peça <b>A</b> e depois <b>Shift+clique</b> nas peças <b>B</b> (ou escolha no painel).</li>
<li>Escolha <b>Unir</b> (A ∪ B), <b>Subtrair</b> (A − B) ou <b>Interseção</b> (A ∩ B).</li>
<li>O resultado substitui as peças e sai <b>estanque</b>. Ctrl+Z desfaz.</li>
</ol>
)" TIP("Para subtrair um formato pronto (ex.: um texto em 3D), importe-o, posicione com Selecionar e use Subtrair.")},

{"sculpt", "Esculpir (K)", "sculpt", R"(
<h1>Esculpir <span class=key>K</span></h1>
)" IMG("esculpir", "Pincel de escultura sobre a peça; a malha ganha detalhe onde você esculpe.") R"(
<p><b>Arraste</b> sobre a peça para esculpir. A malha é refinada automaticamente onde o pincel passa.</p>
<table class=grid>
<tr><th>Tecla</th><th>Pincel</th><th>O que faz</th></tr>
<tr><td>)" K("1") R"(</td><td>Desenhar</td><td>Levanta a superfície ao longo do traço (Ctrl cava)</td></tr>
<tr><td>)" K("2") R"(</td><td>Inflar</td><td>Incha na direção das normais (Ctrl murcha)</td></tr>
<tr><td>)" K("3") R"(</td><td>Suavizar</td><td>Alisa irregularidades</td></tr>
<tr><td>)" K("4") R"(</td><td>Achatar</td><td>Nivela a região num plano médio</td></tr>
<tr><td>)" K("5") R"(</td><td>Puxar</td><td>Arrasta a região inteira junto com o mouse</td></tr>
<tr><td>)" K("6") R"(</td><td>Beliscar</td><td>Afina e marca vincos</td></tr>
</table>
<ul>
<li><b>Ctrl</b> inverte o efeito, <b>Shift</b> suaviza temporariamente.</li>
<li><b>Ctrl+roda</b> ou <b>[ ]</b> mudam o raio; <b>Shift+roda</b> muda a força.</li>
<li><b>Simetria em X</b> espelha o traço no outro lado.</li>
<li>Cada traço é um passo de desfazer.</li>
</ul>
)" TIP("A escultura funciona melhor em malhas fechadas. Se a peça for muito leve (poucos triângulos), use Malha → Subdividir antes.")},

{"mesh", "Malha (M)", "subdivide", R"(
<h1>Malha <span class=key>M</span></h1>
)" IMG("malha", "Operações de malha nas peças selecionadas.") R"(
<h3>Resolução</h3>
<ul>
<li><b>Subdividir suave</b> (×4 triângulos): arredonda a forma (estilo Loop).</li>
<li><b>Subdividir plano</b>: mais triângulos sem mudar a forma (bom antes de esculpir).</li>
<li><b>Alta resolução</b>: divide até nenhuma aresta passar da <b>aresta máxima</b> escolhida.</li>
</ul>
<h3>Forma</h3>
<ul><li><b>Suavizar malha inteira</b> (com número de passos) e <b>Inverter normais</b>.</li></ul>
<h3>Peças</h3>
<ul>
<li><b>Separar partes soltas</b>: cada pedaço desconectado vira uma peça.</li>
<li><b>Juntar selecionadas (sem fundir)</b>: agrupa várias peças numa só, sem booleana.</li>
</ul>
)"},

{"add", "Adicionar forma (Shift+A)", "addshape", R"(
<h1>Adicionar forma <span class=key>Shift+A</span></h1>
)" IMG("adicionar_forma", "Formas prontas, cada uma numa camada nova, com o painel “Ajustar última operação”.") R"(
<p>Cria formas básicas — como no Blender — cada uma numa <b>camada nova</b>, já <b>fechada (estanque)</b>: serve de base para
modelar, como peça para <b>Booleanas</b> (unir, subtrair, interseção) ou como gabarito para cortes.</p>
<table class=grid>
<tr><td><b>Cubo</b></td><td>tamanho X/Y/Z e divisões por eixo</td><td><b>Cilindro</b></td><td>vértices (lados), raio, altura, tampa</td></tr>
<tr><td><b>Cone</b></td><td>raio da base e do topo (tronco de cone)</td><td><b>Esfera UV</b></td><td>segmentos e anéis</td></tr>
<tr><td><b>Icosfera</b></td><td>subdivisões (1–6): triângulos uniformes</td><td><b>Toro</b></td><td>raio maior/menor, segmentos</td></tr>
<tr><td><b>Plano / grade</b></td><td>divisões X/Y; espessura opcional</td><td><b>Círculo / disco</b></td><td>vértices, preenchido ou anel</td></tr>
<tr><td><b>Tubo</b></td><td>raio externo e interno (cano)</td><td><b>Cápsula</b></td><td>raio, altura, anéis</td></tr>
<tr><td><b>Cunha</b></td><td>rampa (prisma triangular)</td><td><b>Pirâmide / prisma</b></td><td>número de lados e raio do topo</td></tr>
</table>
<h3>Ajustar última operação</h3>
<ul>
<li>Logo depois de criar, o cartão <b>Ajustar última operação</b> mostra os parâmetros da forma: tamanho, raio, altura, número
de <b>vértices</b>, <b>anéis</b>, <b>subdivisões</b>, <b>tampa</b> (N-ágono, Leque ou Nenhuma) e posição. A forma muda na hora.</li>
<li>Todos os ajustes viram <b>um único passo</b> de desfazer. Depois que você edita a peça com outra ferramenta, o cartão fecha
(a forma deixou de ser “a última operação”).</li>
<li>A forma nasce à direita do que já existe na cena, apoiada no chão (Z = 0).</li>
</ul>
)" TIP("Formas abertas (plano sem espessura, círculo sem preenchimento, cilindro sem tampa) aparecem com aviso: não são sólidas e não imprimem nem entram em booleanas. Dê espessura ao plano ou use tampa para fechar.") R"(
)"},

{"edit", "Modo de edição (Tab)", "editmesh", R"(
<h1>Modo de edição <span class=key>Tab</span></h1>
)" IMG("modo_edicao", "Modo de edição em faces: faces de cima selecionadas, com o gizmo.") R"(
<p>Edita a malha da peça ativa por <b>vértices</b>, <b>arestas</b> ou <b>faces</b>. Uma <b>face</b> aqui é um grupo de
triângulos no mesmo plano (o quadrado de um cubo é uma face só). <b>Tab</b> entra e sai.</p>
<h3>Selecionar</h3>
<ul>
<li><span class=key>1</span> vértices · <span class=key>2</span> arestas · <span class=key>3</span> faces (a seleção é convertida ao trocar).</li>
<li><b>Clique</b> seleciona; <b>Shift+clique</b> soma/retira. <b>Arraste no vazio</b> para selecionar em <b>caixa</b>.</li>
<li>A caixa pega só o que está <b>visível</b>; ligue <b>Selecionar através (raio-X)</b> (<span class=key>Alt+Z</span>) para pegar também o que está atrás.</li>
<li><span class=key>A</span> tudo · <span class=key>Alt+A</span> nada · <span class=key>Ctrl+I</span> inverter · <span class=key>L</span> conectados sob o cursor · <span class=key>Ctrl+L</span> conectados à seleção.</li>
</ul>
<h3>Mover, girar, escalar</h3>
<ul>
<li>Use o <b>gizmo</b> ou <span class=key>G</span> <span class=key>R</span> <span class=key>S</span>. Durante o movimento:
<span class=key>X</span> <span class=key>Y</span> <span class=key>Z</span> travam o eixo, <span class=key>N</span> usa a <b>normal</b> da seleção,
digite um valor (ex.: <b>G Z 5 Enter</b> sobe 5 mm). Clique ou <b>Enter</b> confirma; botão direito ou <b>Esc</b> cancela.</li>
<li><b>Mover pela normal</b> no painel desloca a seleção uma distância exata.</li>
</ul>
<h3>Modelar</h3>
<ul>
<li><b>Extrudar</b> <span class=key>E</span>: puxa as faces selecionadas criando paredes novas; já sai movendo pela normal
(digite a distância). Esc cancela sem deixar faces duplicadas. A peça continua fechada.</li>
<li><b>Subdividir</b>: cada face selecionada vira 4 (quadrados viram 4 quadrados); as vizinhas são ajustadas para não abrir fendas.</li>
<li><b>Faca</b> <span class=key>K</span>: clique pontos na superfície e <b>Enter</b> — corta as faces ao longo da linha
(com faces selecionadas, corta só nelas). <b>Backspace</b> desfaz o último ponto.</li>
<li><b>Ligar vértices</b> <span class=key>J</span>: com 2 vértices da mesma face selecionados, divide a face com uma aresta nova.</li>
<li><b>Excluir</b> <span class=key>X</span>/<span class=key>Del</span>: vértices, arestas ou faces (abre buracos — veja <b>Saúde da malha</b>)
ou <b>Dissolver</b>: remove vértices refazendo as faces em volta (continua fechada) ou junta faces vizinhas.</li>
<li><b>Fundir</b> <span class=key>M</span>: <b>no centro</b> (junta os vértices selecionados num só) ou <b>por distância</b>
(solda vértices mais próximos que a distância — na seleção ou na peça toda).</li>
</ul>
<p>Tudo se desfaz com <b>Ctrl+Z</b>. O modo de edição aceita peças de até 400 mil triângulos; acima disso use Malha/Esculpir.</p>
)" TIP("Extrudar só existe para faces: extrudar vértices ou arestas soltos cria geometria sem volume, que não imprime. Selecione as faces (tecla 3) e use E.") R"(
)"},

{"check", "Verificar e reparar (Q)", "check", R"(
<h1>Verificar e reparar <span class=key>Q</span></h1>
)" IMG("verificar", "Diagnóstico da peça: estanque, bordas abertas, volume e tamanho.") R"(
<p>Mostra se a peça está <b>fechada (estanque)</b> — necessário para imprimir e para cortes e booleanas.</p>
<ul>
<li><b>Diagnóstico</b>: triângulos, vértices, bordas abertas, buracos, arestas não-manifold, faces invertidas, triângulos degenerados,
partes soltas, volume, área e tamanho.</li>
<li>Na vista, bordas abertas aparecem em <span style='color:#ff5d6c'>vermelho</span> e arestas problemáticas em
<span style='color:#ffb04a'>laranja</span>.</li>
<li><b>Reparar automaticamente</b> faz tudo; ou use só <b>Fechar buracos</b>, <b>Corrigir orientação</b> ou <b>Soldar vértices próximos</b>.</li>
<li>Mais abaixo: <b>Limpeza interna</b> (restos de modelagem escondidos dentro) e <b>Autointerseções e sobreposições</b>.</li>
</ul>
)"},

{"cleanup", "Limpeza interna", "broom", R"(
<h1>Limpeza interna</h1>
)" IMG("limpeza_interna", "Prévia em vermelho do que está sobrando dentro da peça: uma caixa escondida e uma parede solta.") R"(
<p>Alguns modelos chegam com <b>restos de modelagem dentro</b>: peças inteiras escondidas, paredes soltas, faces repetidas.
O fatiador às vezes imprime isso como paredes internas ou erra o preenchimento. A limpeza deixa <b>só a superfície de fora</b>.</p>
<ol>
<li>Abra <b>Verificar e reparar</b> (<span class=key>Q</span>) e selecione a peça.</li>
<li>No cartão <b>Limpeza interna</b>, escolha o que remover:
 <ul>
 <li><b>Partes escondidas dentro</b>: cascas inteiras dentro de outra parte;</li>
 <li><b>Paredes e faces internas</b>: faces soltas dentro do volume;</li>
 <li><b>Faces duplicadas</b> e <b>triângulos degenerados</b> (sem área);</li>
 <li><b>Manter ocos intencionais</b>: cavidades com as normais para dentro (peça oca de propósito) ficam.</li>
 </ul></li>
<li><b>Analisar interior</b>: o que vai sair aparece em <span style='color:#ff5d6c'>vermelho</span> (mesmo atrás das paredes),
com um resumo (quantas cascas, faces, vértices soltos).</li>
<li><b>Limpar</b> aplica. Ctrl+Z desfaz.</li>
</ol>
<h3>Autointerseções e sobreposições</h3>
<ul>
<li><b>Procurar autointerseções</b> marca em vermelho onde triângulos da peça se atravessam (comum quando várias partes
foram “encostadas” sem unir).</li>
<li><b>Unir partes sobrepostas</b> faz a <b>união booleana</b> das partes soltas que se cruzam: sobra uma única casca externa,
sem nada por dentro. As partes precisam estar fechadas (use Reparar antes, se preciso).</li>
</ul>
)" TIP("Ordem que costuma resolver modelos baixados: Reparar automaticamente → Analisar interior → Limpar → (se ainda houver interseções) Unir partes sobrepostas.") R"(
)"},

{"health", "Saúde da malha", "health", R"(
<h1>Saúde da malha</h1>
)" IMG("saude_malha", "Aviso na vista: a face de cima foi excluída e a peça ficou aberta.") R"(
<p>O Fractomi acompanha se cada peça continua <b>fechada (estanque)</b>. Na lista de camadas aparece
<span style='color:#3ecf8e'>● estanque</span> ou <span style='color:#ff5d6c'>● aberta</span>.</p>
<ul>
<li>Se uma edição <b>abre</b> uma peça que estava fechada (excluir faces, cortes, limpeza…), aparece um <b>aviso no topo da vista</b>
com <b>Fechar malha automaticamente</b> (preenche os buracos e acerta as normais; se não bastar, faz o reparo completo),
<b>Detalhes</b> (abre Verificar e reparar) e ✕ para dispensar.</li>
<li>No <b>modo de edição</b>, o cartão <b>Saúde da malha</b> mostra o estado da peça e o mesmo botão.</li>
<li>Antes de exportar, a janela <b>Exportar</b> avisa quais peças estão abertas e oferece
<b>Fechar malhas abertas automaticamente antes de exportar</b> — no arquivo único e no lote.</li>
</ul>
)" IMG("exportar_saude", "Exportar: aviso de peça aberta com a opção de fechar automaticamente.") R"(
)"},

{"measure", "Medir (T)", "measure", R"(
<h1>Medir <span class=key>T</span></h1>
)" IMG("medir", "Distância entre dois pontos e dimensões da peça.") R"(
<ul>
<li><b>Clique em dois pontos</b> da peça para ver a distância (e as componentes X, Y, Z).</li>
<li><b>Dimensões</b> mostra largura × profundidade × altura da seleção (ou de tudo).</li>
<li>Clique de novo para começar outra medida.</li>
</ul>
)"},

{"transform", "Transformar: gizmo e G/R/S (V)", "select", R"(
<h1>Selecionar e transformar <span class=key>V</span></h1>
)" IMG("selecao", "Peça selecionada com o gizmo de mover/girar/escalar.") R"(
<h3>Selecionar</h3>
<ul>
<li><b>Clique</b> numa peça; <b>Shift+clique</b> soma à seleção. <b>A</b> seleciona tudo, <b>Alt+A</b> limpa.</li>
<li><b>H</b> esconde a seleção, <b>Alt+H</b> mostra tudo. <b>Shift+D</b> duplica, <b>Del</b> ou <b>X</b> exclui.</li>
</ul>
<h3>Gizmo</h3>
<p>Escolha <b>Mover</b>, <b>Girar</b> ou <b>Escalar</b> no painel. Setas movem num eixo, quadrados movem num plano, anéis giram,
cubinhos escalam. O <b>snap</b> (Encaixe ao arrastar) arredonda para o passo escolhido — <b>Ctrl</b> inverte o snap na hora.</p>
<h3>Estilo Blender: G / R / S</h3>
<ol>
<li>Com a peça selecionada, aperte )" K("G") R"( (mover), )" K("R") R"( (girar) ou )" K("S") R"( (escalar).</li>
<li>Mova o mouse; )" K("X") K("Y") K("Z") R"( travam o eixo.</li>
<li>Digite um número (ex.: <b>G Z 10</b> sobe 10 mm; <b>R X 90</b> gira 90°; <b>S 2</b> dobra o tamanho).</li>
<li>)" K("Enter") R"( ou clique confirma; )" K("Esc") R"( cancela.</li>
</ol>
<h3>Valores exatos e ações rápidas</h3>
<p><b>Posição e tamanho</b> (com <b>Manter proporção</b>), <b>Girar com precisão</b> e as ações <b>Na mesa</b> (apoia em Z = 0),
<b>Centralizar</b> (X = 0, Y = 0) e <b>Espelhar X/Y/Z</b>.</p>
)"},

{"parts", "Camadas e pastas", "layers", R"(
<h1>Camadas e pastas</h1>
)" IMG("camadas", "Painel Camadas: pastas (com subpastas), peças bloqueadas (cadeado) e escondidas (olho).") R"(
<p>O painel <b>Camadas</b> (embaixo, à direita) funciona como no Blender ou no Photoshop: cada peça é uma camada, com cor,
número de triângulos e se está <b>estanque</b>; as camadas podem ser organizadas em <b>pastas</b>.</p>
<h3>Selecionar, renomear, esconder</h3>
<ul>
<li><b>Clique</b> seleciona; <b>Ctrl/Shift+clique</b> seleciona várias. Clicar numa <b>pasta</b> seleciona todas as peças dentro dela.</li>
<li>Duplo clique ou )" K("F2") R"( <b>renomeia</b> a peça ou a pasta.</li>
<li>O <b>olho</b> esconde/mostra. Peças escondidas não recebem cliques na vista — é assim que se alcança a face de corte
para pôr encaixes.</li>
<li>Botões do topo do painel: nova pasta, mostrar tudo, duplicar e excluir.</li>
</ul>
<h3>Arrastar e soltar</h3>
<ul>
<li><b>Arraste</b> uma ou várias camadas para mudar a ordem, para <b>dentro</b> de uma pasta (solte sobre ela) ou para fora
(solte entre itens da raiz). Pastas também podem ser arrastadas, inclusive para dentro de outras pastas.</li>
<li>Cada arraste é um passo de desfazer (“Organizar camadas”).</li>
<li>Sem mouse: botão direito → <b>Subir</b> / <b>Descer</b> ou <b>Mover para ▸</b> (escolhe a pasta de destino).</li>
</ul>
<h3>Pastas</h3>
<ul>
<li>)" K("Ctrl+G") R"( (ou botão direito → <b>Agrupar em pasta</b>) cria uma pasta com as peças selecionadas, no lugar delas.</li>
<li>A setinha ao lado da pasta <b>recolhe/expande</b> o conteúdo.</li>
<li><b>Esconder</b> ou <b>bloquear</b> uma pasta vale para tudo dentro dela (subpastas inclusive), sem perder o estado de cada
peça: ao reexibir a pasta, o que estava escondido por conta própria continua escondido.</li>
<li><b>Desfazer pasta</b> remove só a pasta (as peças sobem um nível); <b>Excluir pasta e conteúdo</b> apaga tudo
(dá para desfazer com Ctrl+Z).</li>
</ul>
<h3>Bloqueio (cadeado)</h3>
<ul>
<li>Uma camada <b>bloqueada</b> continua visível, mas não pode ser selecionada, clicada na vista, movida, cortada nem editada.
Ideal para usar uma peça de referência sem estragá-la.</li>
<li>Clique no <b>cadeado</b> da linha (ou botão direito → Bloquear/Desbloquear). As linhas mostram “bloqueada” em laranja.</li>
</ul>
<h3>Menu do botão direito</h3>
<p>Peça: Enquadrar, Renomear, Bloquear, <b>Isolar</b> (esconde as outras), Mostrar todas, Subir/Descer, Mover para, Agrupar em pasta,
Verificar/reparar, Exportar seleção e Excluir. Pasta: Renomear, Nova subpasta, Esconder/Mostrar, Bloquear/Desbloquear, Recolher/Expandir, Selecionar o conteúdo, Isolar,
Subir/Descer, Mover para, Exportar camadas, <b>Desfazer pasta</b> (mantém o conteúdo) e <b>Excluir pasta e conteúdo</b>.</p>
)" TIP("Tudo isso (pastas, ordem, nomes, visibilidade e bloqueio) é guardado no projeto <b>.fractomi</b> — veja Projetos.")},

{"project", "Projetos (.fractomi)", "save", R"(
<h1>Projetos (.fractomi)</h1>
<p>Um <b>projeto</b> guarda o trabalho inteiro para continuar depois: todas as peças com suas malhas, cores e nomes, a árvore de
camadas (pastas, ordem, recolhidas, visibilidade e bloqueio), os encaixes ainda não aplicados, a seleção e a câmera.</p>
<table class=grid>
<tr><td>)" K("Ctrl+S") R"(</td><td><b>Salvar</b> (na primeira vez pergunta o nome)</td></tr>
<tr><td>)" K("Ctrl+Shift+S") R"(</td><td><b>Salvar como…</b> (novo arquivo)</td></tr>
<tr><td>)" K("Ctrl+O") R"(</td><td><b>Abrir</b> (projetos e modelos na mesma janela)</td></tr>
<tr><td>)" K("Ctrl+N") R"(</td><td><b>Novo</b> projeto vazio</td></tr>
</table>
<ul>
<li><b>Arquivo → Abrir recente</b> lista os 10 últimos projetos (com “Limpar lista”).</li>
<li>Ao fechar o programa, criar um novo projeto ou abrir outro com alterações pendentes, o Fractomi pergunta:
<b>Salvar</b>, <b>Não salvar</b> ou <b>Cancelar</b>.</li>
<li>O arquivo é compactado, tem verificação de integridade (um arquivo corrompido é recusado sem mexer no que está aberto) e
é gravado de forma segura: um arquivo temporário substitui o antigo só no fim, então uma queda de energia não destrói o projeto.</li>
<li>O formato tem versão: projetos desta versão continuarão abrindo nas próximas.</li>
</ul>
)" TIP("Importar um STL/OBJ não muda o arquivo do projeto: as peças entram na cena e o projeto passa a ter alterações (●) até você salvar.")},

{"export", "Exportar e alta resolução", "export", R"(
<h1>Exportar e alta resolução</h1>
)" IMG("exportar", "Janela Exportar: formato, o que exportar e resolução.") R"(
<ol>
<li><b>Exportar</b> (Ctrl+E).</li>
<li><b>Formato</b>: STL binário (recomendado para fatiadores), STL ASCII, OBJ, PLY binário, <b>3MF</b> (mm, várias peças num arquivo)
ou GLB.</li>
<li><b>Modo</b>: <b>Arquivo único / seleção</b> (peças visíveis ou só as selecionadas, num arquivo só) ou
<b>Em lote — um arquivo por camada</b> (veja abaixo).</li>
<li><b>Resolução</b>:
 <ul>
 <li><b>Original</b>: exatamente a malha atual.</li>
 <li><b>Alta resolução</b>: divide até a <b>aresta máxima</b> (forma idêntica, mais triângulos).</li>
 <li><b>Suavizada</b>: subdivisão suave com o número de <b>subdivisões</b> escolhido (cuidado: ×4 por nível).</li>
 </ul>
 A janela mostra quantos triângulos o arquivo terá.</li>
</ol>
 <h3>Exportação em lote (um arquivo por camada)</h3>
)" IMG("exportar_lote", "Exportação em lote: prévia dos nomes de arquivo e subpastas antes de gravar.") R"(
<ol>
<li><b>Arquivo → Exportar em lote…</b> (ou o modo <b>Em lote</b> na janela Exportar).</li>
<li>Escolha o <b>formato</b>, quais <b>camadas</b> (todas, só visíveis ou só selecionadas) e a <b>resolução</b> (a alta resolução
e a suavizada valem para cada arquivo).</li>
<li><b>Pastas das camadas viram subpastas</b>: a árvore do painel Camadas é recriada no disco. Desligado, todos os arquivos vão
para a mesma pasta.</li>
<li><b>Não sobrescrever arquivos existentes</b>: em vez de substituir, grava “nome (2).stl”, “nome (3).stl”…</li>
<li>A <b>prévia</b> mostra exatamente os nomes que serão gravados. Clique em <b>Exportar…</b> e escolha a pasta de destino.</li>
<li>No fim aparece um <b>relatório</b>: quantos arquivos foram gravados, o que foi renomeado, eventuais erros e um botão
<b>Abrir pasta</b>.</li>
</ol>
<p><b>Peças abertas</b>: se alguma peça do que vai ser exportado não estiver fechada, a janela mostra um aviso e a opção
<b>Fechar malhas abertas automaticamente antes de exportar</b> (ligada por padrão). Veja <b>Saúde da malha</b>.</p>
<p>Os nomes vêm dos nomes das camadas, ajustados para valer no Windows: caracteres proibidos (<b>&lt; &gt; : " / \ | ? *</b>) viram
“_”, espaços e pontos no fim são removidos, nomes reservados (CON, PRN, AUX, NUL, COM1–9, LPT1–9) ganham “_” na frente, nomes
vazios viram “peca” e nomes repetidos ganham “(2)”, “(3)”…</p>
)" TIP("Para impressão em resina com superfícies curvas, “Suavizada” com 1 nível costuma bastar. Para FDM, “Original” quase sempre é suficiente.")},

{"prefs", "Preferências e efeitos", "settings", R"(
<h1>Preferências e efeitos</h1>
<p>Abra pelo ⚙️ na barra superior. Tudo é salvo automaticamente.</p>
<h3>Aparência</h3>
<ul>
<li><b>Efeitos neon e animações</b>: gradientes azul→violeta, brilho na ferramenta ativa, linha animada no topo,
coração pulsando. Desligue em computadores mais fracos: sem efeitos, <b>nenhum temporizador de animação fica rodando</b>.</li>
<li><b>Reduzir animações</b>: mantém as cores e brilhos, mas tudo fica parado (bom para quem se incomoda com movimento).</li>
<li><b>Fundo gradiente neon na vista</b>: brilho suave azul/violeta nos cantos da vista 3D.</li>
</ul>
<h3>Vista</h3>
<ul>
<li><b>Inércia ao girar</b>, <b>Girar em torno do ponto sob o cursor</b>, <b>Mostrar grade</b> e o estilo de <b>Navegação</b>.</li>
<li>Botões para alternar <b>perspectiva/ortográfica</b> e ver as <b>informações do OpenGL</b> (útil para suporte).</li>
</ul>
)"},

{"shortcuts", "Atalhos completos", "help", R"(
<h1>Atalhos completos</h1>
<h3>Ferramentas</h3>
<table class=grid>
<tr><td>)" K("V") R"(</td><td>Selecionar e mover</td><td>)" K("P") R"(</td><td>Corte por plano</td></tr>
<tr><td>)" K("C") R"(</td><td>Corte circular / furo</td><td>)" K("L") R"(</td><td>Contorno na superfície</td></tr>
<tr><td>)" K("B") R"(</td><td>Pincel de recorte</td><td>)" K("J") R"(</td><td>Encaixes</td></tr>
<tr><td>)" K("O") R"(</td><td>Booleanas</td><td>)" K("K") R"(</td><td>Esculpir</td></tr>
<tr><td>)" K("M") R"(</td><td>Malha</td><td>)" K("Q") R"(</td><td>Verificar e reparar</td></tr>
<tr><td>)" K("T") R"(</td><td>Medir</td><td>)" K("Esc") R"(</td><td>Voltar a Selecionar / cancelar</td></tr>
<tr><td>)" K("Shift+A") R"(</td><td>Adicionar forma</td><td>)" K("Tab") R"(</td><td>Entrar/sair do modo de edição</td></tr>
</table>
<h3>Modo de edição</h3>
<table class=grid>
<tr><td>)" K("1") R"( )" K("2") R"( )" K("3") R"(</td><td>Vértices / arestas / faces</td><td>)" K("A") R"( / )" K("Alt+A") R"( / )" K("Ctrl+I") R"(</td><td>Tudo / nada / inverter</td></tr>
<tr><td>)" K("G") R"( )" K("R") R"( )" K("S") R"(</td><td>Mover / girar / escalar</td><td>)" K("X") K("Y") K("Z") R"( / )" K("N") R"(</td><td>Travar eixo / normal</td></tr>
<tr><td>)" K("E") R"(</td><td>Extrudar faces</td><td>)" K("K") R"(</td><td>Faca (Enter corta)</td></tr>
<tr><td>)" K("J") R"(</td><td>Ligar 2 vértices</td><td>)" K("X") R"( / )" K("Del") R"(</td><td>Excluir / dissolver</td></tr>
<tr><td>)" K("M") R"(</td><td>Fundir (centro / distância)</td><td>)" K("L") R"( / )" K("Ctrl+L") R"(</td><td>Selecionar conectados</td></tr>
<tr><td>Arrastar no vazio</td><td>Seleção em caixa</td><td>)" K("Alt+Z") R"(</td><td>Raio-X (selecionar através)</td></tr>
</table>
<h3>Arquivo e edição</h3>
<table class=grid>
<tr><td>)" K("Ctrl+O") R"(</td><td>Abrir projeto ou modelo</td><td>)" K("Ctrl+E") R"(</td><td>Exportar</td></tr>
<tr><td>)" K("Ctrl+S") R"(</td><td>Salvar projeto</td><td>)" K("Ctrl+Shift+S") R"(</td><td>Salvar como</td></tr>
<tr><td>)" K("Ctrl+N") R"(</td><td>Novo projeto</td><td>)" K("Ctrl+Shift+E") R"(</td><td>Exportar em lote</td></tr>
<tr><td>)" K("Ctrl+Z") R"(</td><td>Desfazer</td><td>)" K("Ctrl+Shift+Z") R"( / )" K("Ctrl+Y") R"(</td><td>Refazer</td></tr>
<tr><td>)" K("F1") R"(</td><td>Esta ajuda</td><td>)" K("Enter") R"(</td><td>Aplicar a ferramenta (cortar, recortar, aplicar)</td></tr>
</table>
<h3>Seleção e transformação</h3>
<table class=grid>
<tr><td>)" K("G") R"( / )" K("R") R"( / )" K("S") R"(</td><td>Mover / girar / escalar</td><td>)" K("X") K("Y") K("Z") R"(</td><td>Travar eixo (durante G/R/S)</td></tr>
<tr><td>)" K("A") R"(</td><td>Selecionar tudo</td><td>)" K("Alt+A") R"(</td><td>Limpar seleção</td></tr>
<tr><td>)" K("H") R"(</td><td>Esconder seleção</td><td>)" K("Alt+H") R"(</td><td>Mostrar tudo</td></tr>
<tr><td>)" K("Shift+D") R"(</td><td>Duplicar</td><td>)" K("Del") R"( / )" K("X") R"(</td><td>Excluir</td></tr>
<tr><td>)" K("Shift") R"( + clique</td><td>Somar à seleção</td><td>)" K("Ctrl") R"( (arrastando)</td><td>Inverter o snap</td></tr>
</table>
<h3>Camadas</h3>
<table class=grid>
<tr><td>)" K("Ctrl+G") R"(</td><td>Agrupar seleção em pasta</td><td>)" K("F2") R"(</td><td>Renomear camada ou pasta</td></tr>
<tr><td>Arrastar</td><td>Reordenar / mover para pasta</td><td>Cadeado / olho</td><td>Bloquear / esconder</td></tr>
</table>
<h3>Vista</h3>
<table class=grid>
<tr><td>)" K("F") R"(</td><td>Enquadrar seleção</td><td>)" K("Home") R"(</td><td>Ver tudo</td></tr>
<tr><td>)" K("1") R"( )" K("3") R"( )" K("7") R"(</td><td>Frente, direita, topo (Ctrl inverte)</td><td>)" K("0") R"( / )" K("5") R"(</td><td>Vista 3/4 / perspectiva-ortográfica</td></tr>
</table>
<h3>Pincéis (Pincel de recorte e Esculpir)</h3>
<table class=grid>
<tr><td>)" K("Ctrl+roda") R"( / )" K("[ ]") R"(</td><td>Tamanho do pincel</td><td>)" K("Shift+roda") R"(</td><td>Força (Esculpir)</td></tr>
<tr><td>)" K("Ctrl") R"(</td><td>Apagar / inverter</td><td>)" K("1") R"(–)" K("6") R"(</td><td>Trocar pincel de escultura</td></tr>
</table>
<h3>Encaixes</h3>
<table class=grid>
<tr><td>Clique na face</td><td>Novo encaixe</td><td>)" K("G") R"( )" K("R") R"( )" K("S") R"(</td><td>Mover / girar / escalar o encaixe</td></tr>
<tr><td>)" K("Shift+D") R"(</td><td>Duplicar encaixe</td><td>)" K("Del") R"(</td><td>Excluir encaixe</td></tr>
<tr><td>)" K("Enter") R"(</td><td>Aplicar encaixes</td><td>)" K("Esc") R"(</td><td>Cancelar edição</td></tr>
</table>
<h3>Contorno</h3>
<table class=grid>
<tr><td>Clique no 1º ponto / )" K("Enter") R"(</td><td>Fechar (prévia) / recortar</td><td>Botão direito num ponto</td><td>Apagar ponto</td></tr>
<tr><td>)" K("Shift+Enter") R"(</td><td>Terminar linha (faca)</td><td>)" K("Esc") R"(</td><td>Descartar contorno</td></tr>
<tr><td>)" K("Ctrl+Z") R"( / )" K("Ctrl+Shift+Z") R"(</td><td>Desfazer / refazer edição</td><td>)" K("C") R"( / duplo clique</td><td>Canto vivo / suave</td></tr>
<tr><td>)" K("I") R"(</td><td>Inverter lado</td><td>)" K("W") R"( / )" K("D") R"( / )" K("N") R"(</td><td>Caminho / profundidade / tampa</td></tr>
<tr><td>)" K("[ ]") R"(</td><td>Bojo − / +</td><td>)" K("X") R"( / )" K("E") R"(</td><td>Espelhar / afastar recorte</td></tr>
<tr><td>)" K("Shift+N") R"( / clique fora do contorno pronto</td><td>Novo contorno</td><td>)" K("Esc") R"( (vários)</td><td>Excluir o contorno selecionado</td></tr>
<tr><td>)" K("F5") R"(</td><td>Prévia / atualizar prévia (de novo: cancela o cálculo)</td><td></td><td></td></tr>
</table>
)"},

{"print", "Dicas para impressão 3D", "target", R"(
<h1>Dicas para impressão 3D</h1>
<h3>Folgas recomendadas</h3>
<table class=grid>
<tr><th>Tipo de ajuste</th><th>FDM (0,4 mm)</th><th>Resina</th></tr>
<tr><td>Apertado (pressão)</td><td>0,10–0,15 mm</td><td>0,03–0,05 mm</td></tr>
<tr><td>Justo (padrão)</td><td>0,20 mm</td><td>0,05–0,10 mm</td></tr>
<tr><td>Folgado (gira/desliza)</td><td>0,30–0,40 mm</td><td>0,15 mm</td></tr>
</table>
<p>A folga do Fractomi é aplicada <b>em cada lado</b> do furo. Imprima um teste pequeno (um pino e um furo) antes da peça grande.</p>
<h3>Orientação</h3>
<ul>
<li>Imprima a <b>face cortada para baixo</b>, apoiada na mesa: fica plana, sem suportes e com encaixe preciso.</li>
<li>Pinos <b>em pé</b> são fracos na base (camadas); para pinos longos use <b>Pino solto</b> e imprima o pino <b>deitado</b>.</li>
<li>Formatos <b>quadrado</b> e <b>hexagonal</b> não giram — bons para alinhar peças. Cilindros permitem girar; o <b>cônico</b>
centraliza sozinho e entra mais fácil.</li>
</ul>
<h3>Tamanho e corte</h3>
<ul>
<li>Corte para caber na mesa com folga de 5–10 mm nas bordas.</li>
<li>Escolha cortes em regiões <b>planas ou escondidas</b> (debaixo de roupas, juntas, linhas naturais do modelo); o corte curvo ajuda.</li>
<li>Deixe pelo menos <b>1,5–2 mm de parede</b> em volta do furo do encaixe.</li>
<li>Use <b>Verificar e reparar</b> no final: peças estanques fatiam sem surpresas.</li>
</ul>
)"},

{"trouble", "Solução de problemas", "repair", R"(
<h1>Solução de problemas</h1>
<table class=grid>
<tr><th>Problema</th><th>O que fazer</th></tr>
<tr><td>“O plano não atravessa a peça”</td><td>Clique na peça para levar o plano até ela, ou aumente o tamanho do retângulo.</td></tr>
<tr><td>Cliquei para fechar o 2º contorno e ele não fechou</td><td>Cada contorno fecha só no <b>próprio</b> 1º ponto (círculo azul). Clicar em pontos de outro contorno apenas adiciona pontos ao atual.</td></tr>
<tr><td>Não consigo clicar na face de corte para pôr encaixe</td><td>Esconda a outra metade com o <b>olho</b> na lista de peças: o clique só acerta peças visíveis.</td></tr>
<tr><td>O corte/booleana falhou ou a peça ficou com buracos</td><td>A malha original não era estanque. Use <b>Verificar e reparar → Reparar automaticamente</b> e tente de novo.</td></tr>
<tr><td>Faces vermelhas na vista</td><td>É o lado de dentro da malha: buraco ou normais invertidas. Repare a peça.</td></tr>
<tr><td>Modelo minúsculo ou gigante</td><td>Estava em outra unidade. Selecione e use <b>S 1000 Enter</b> (metros) ou <b>S 25.4 Enter</b> (polegadas).</td></tr>
<tr><td>Programa lento</td><td>Desligue <b>Efeitos neon e animações</b> em Preferências; reduza triângulos (não use Alta resolução antes da hora).</td></tr>
<tr><td>“OpenGL 3.3 indisponível”</td><td>Atualize o driver de vídeo. Em máquinas virtuais, ative a aceleração 3D.</td></tr>
<tr><td>Escultura não faz nada</td><td>Clique sobre a peça (não no vazio) e verifique a força (Shift+roda).</td></tr>
<tr><td>“Não foi possível recortar” no contorno</td><td>Veja o <b>Diagnóstico</b> (motivo e dica). Use o caminho <b>Superfície</b>, aumente a
<b>Suavização</b>, ligue <b>Desembaraçar automaticamente</b>, mova o ponto do trecho vermelho ou troque para <b>Atravessar</b>.</td></tr>
<tr><td>Não sei como desfazer</td><td><b>Ctrl+Z</b> desfaz qualquer passo; passe o mouse no botão desfazer para ver qual será.</td></tr>
</table>
)"},

{"about", "Sobre", "heart", R"(
<h1>Sobre o Fractomi</h1>
<p><b>Fractomi )" FRACTOMI_VERSION R"(</b> — corte, encaixes e preparo de modelos 3D para impressão.</p>
<p><b>Desenvolvido por: CleitinhoDEV</b></p>
<ul>
<li>Site: <a href='https://www.bugzinho.com/'>www.bugzinho.com</a></li>
<li>Apoie o projeto: <a href='https://www.bugzinho.com/donate'>www.bugzinho.com/donate</a></li>
<li>Código-fonte: <a href='https://github.com/cleitinhodev/fractomi'>github.com/cleitinhodev/fractomi</a></li>
</ul>
<h3>Créditos</h3>
<ul>
<li><b>Qt 6</b> (LGPL v3) — interface gráfica.</li>
<li><b>Manifold</b> (Apache 2.0) — booleanas robustas.</li>
<li><b>GLM</b> (MIT) — matemática 3D. <b>miniz</b> (MIT) — 3MF/ZIP. <b>ufbx</b> (MIT) — leitura de FBX.</li>
</ul>
<p>As licenças completas acompanham o programa na pasta <b>LICENSES</b>.</p>
)"},
  };
  return S;
}
