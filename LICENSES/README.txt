FRACTOMI — AVISOS DE TERCEIROS / THIRD-PARTY NOTICES
====================================================

O Fractomi é distribuído sob a licença MIT (arquivo LICENSE.txt).
Ele usa os componentes abaixo, cada um sob a sua própria licença:

Componente              Licença                     Arquivo nesta pasta
----------------------  --------------------------  ------------------------------
Qt 6.8.2 (Core, Gui,    LGPL v3 (e GPL v3, à qual   Qt-LGPL-3.0.txt, GPL-3.0.txt
 Widgets, OpenGL,        a LGPL v3 se refere)
 OpenGLWidgets, Svg)
Manifold                Apache 2.0                  Manifold-Apache-2.0.txt
GLM                     MIT (ou Happy Bunny)        GLM-MIT.txt
miniz                   MIT                         miniz-MIT.txt
ufbx                    MIT ou domínio público      ufbx-MIT.txt
Runtime GCC/MinGW-w64   GPL v3 + GCC Runtime        MinGW-GCC-runtime.txt
 (libgcc_s, libstdc++)   Library Exception
winpthreads (MinGW-w64) MIT/ZPL (ver arquivo)       MinGW-w64-winpthreads.txt
oneTBB (só Linux,       Apache 2.0                  (biblioteca do sistema, não
 biblioteca do sistema)                              incluída no pacote Windows)

Qt (LGPL v3)
------------
O Qt é usado como bibliotecas dinâmicas (Qt6*.dll no Windows; bibliotecas do
sistema no Linux), sem modificações. Você pode substituir essas DLLs por outra
versão compatível do Qt 6 (mesma ABI, compilador MinGW 64 bits) sem recompilar o
Fractomi. O código-fonte do Qt 6.8.2 está disponível em
  https://download.qt.io/archive/qt/6.8/6.8.2/single/
e o do Fractomi em https://github.com/cleitinhodev/fractomi .
Qt é marca registrada de The Qt Company Ltd.

Third-party components are listed above with their licenses. Qt is used under
the LGPL v3 as unmodified shared libraries that can be replaced by the user;
Qt sources: https://download.qt.io/archive/qt/6.8/6.8.2/single/ .
