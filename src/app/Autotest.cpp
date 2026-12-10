#include <QScrollBar>
#include <QScrollArea>
#include <QScreen>
// Modo de verificação automática: percorre as ferramentas com eventos sintéticos e salva capturas.
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMouseEvent>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include "MainWindow.h"
#include "Tools.h"
#include "Viewport.h"
#include "Widgets.h"
#include "Help.h"
#include "Neon.h"
#include <QRegularExpression>
#include <QSettings>
#include <QToolButton>
#include <QPushButton>
#include "core/Bvh.h"
#include "core/SurfaceCut.h"
#include "core/Subdivide.h"
#include "core/Bool.h"
#include "core/Prims.h"
#include "core/Shapes.h"
#include "core/MeshOps.h"
#include "core/Project.h"
#include "Layers.h"
#include <QSplitter>
#include <QTreeWidget>
#include <QKeyEvent>
#include <glm/gtx/euler_angles.hpp>

using namespace r3d;

namespace {
struct Log {
  QFile f;
  int fails = 0;
  void line(const QString& s) {
    QTextStream(&f) << s << "\n";
    f.flush();
    std::printf("%s\n", s.toUtf8().constData());
    std::fflush(stdout);
  }
  void check(bool ok, const QString& what) {
    if (!ok) fails++;
    line(QString(ok ? "  [ok]   " : "  [FALHA] ") + what);
  }
};

void pump(int ms) {
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms) {
    QApplication::processEvents(QEventLoop::AllEvents, 10);
    QThread::msleep(4);
  }
}

void mouse(QWidget* w, QEvent::Type type, QPointF p, Qt::MouseButton b, Qt::MouseButtons bs, Qt::KeyboardModifiers m = {}) {
  QMouseEvent e(type, p, w->mapToGlobal(p), b, bs, m);
  QApplication::sendEvent(w, &e);
}
void click(QWidget* w, QPointF p) {
  mouse(w, QEvent::MouseMove, p, Qt::NoButton, Qt::NoButton);
  mouse(w, QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
  mouse(w, QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
  QApplication::processEvents();
}
void stroke(QWidget* w, const std::vector<QPointF>& path) {
  if (path.empty()) return;
  mouse(w, QEvent::MouseMove, path[0], Qt::NoButton, Qt::NoButton);
  mouse(w, QEvent::MouseButtonPress, path[0], Qt::LeftButton, Qt::LeftButton);
  for (size_t i = 1; i < path.size(); ++i) {
    mouse(w, QEvent::MouseMove, path[i], Qt::NoButton, Qt::LeftButton);
    QApplication::processEvents();
  }
  mouse(w, QEvent::MouseButtonRelease, path.back(), Qt::LeftButton, Qt::NoButton);
  QApplication::processEvents();
}
}  // namespace

bool MainWindow::autotest(const QString& dir) {
  QDir().mkpath(dir);
  Log L;
  L.f.setFileName(dir + "/autotest.txt");
  L.f.open(QIODevice::WriteOnly | QIODevice::Truncate);
  QElapsedTimer total;
  total.start();
  auto idle = [&](int extra = 350) {
    QElapsedTimer t;
    t.start();
    while ((busy_ || !cachePending_.empty()) && t.elapsed() < 120000) pump(20);
    pump(extra);
    return !busy_;
  };
  int shotN = 0;
  auto shot = [&](const QString& name) {
    pump(120);
    QString fn = QString("%1/%2_%3.png").arg(dir).arg(++shotN, 2, 10, QChar('0')).arg(name);
    // captura da tela real (QWidget::grab não compõe a camada QPainter do QOpenGLWidget)
    QPixmap px = screen() ? screen()->grabWindow(0, mapToGlobal(QPoint(0, 0)).x(), mapToGlobal(QPoint(0, 0)).y(), width(), height()) : QPixmap();
    if (px.isNull() || px.size() != size() * px.devicePixelRatio()) px = grab();
    px.save(fn);
    L.line("captura: " + QFileInfo(fn).fileName());
  };
  auto grabWin = [&](QWidget* w, const QString& name) {
    pump(250);
    QString fn = QString("%1/%2_%3.png").arg(dir).arg(++shotN, 2, 10, QChar('0')).arg(name);
    QWidget* top = w->window();
    QPoint g = top->mapToGlobal(QPoint(0, 0));
    QPixmap px = top->screen() ? top->screen()->grabWindow(0, g.x(), g.y(), top->width(), top->height()) : QPixmap();
    if (px.isNull()) px = top->grab();
    px.save(fn);
    L.line("captura: " + QFileInfo(fn).fileName());
  };
  auto onModal = [&](std::function<void(QWidget*)> fn) {
    QTimer::singleShot(900, this, [&, fn] {
      if (QWidget* w = QApplication::activeModalWidget()) { fn(w); w->close(); }
      else L.check(false, "janela modal não abriu");
    });
  };
  auto proj = [&](vec3 p) {
    QPointF s;
    vp_->project(p, s);
    return s;
  };
  auto fresh = [&] {
    setTool("select");
    doc_->clear();
    loadSample();
    idle();
    vp_->viewFrom(vec3(0, -1, 0.25f), false);
    vp_->frame(false, false);
    idle(200);
  };
  auto allSolid = [&] {
    for (auto& p : doc_->parts()) {
      Report r = check(*p.mesh);
      if (!r.watertight) return false;
    }
    return true;
  };

  L.line("Fractomi " FRACTOMI_VERSION " — verificação automática");
  L.line("OpenGL: " + vp_->glInfo());
  L.check(vp_->glOk(), "OpenGL 3.3 iniciado");

  // 1. exemplo
  fresh();
  L.check(doc_->count() == 1 && doc_->part(0)->mesh->triCount() > 10000, QString("exemplo carregado (%1 tri)").arg(doc_->totalTris()));
  shot("exemplo");

  // 2. corte por plano reto + curvo
  {
    setTool("plane");
    auto* t = static_cast<PlaneTool*>(tool_);
    t->origin_.z = 62;
    t->euler_ = vec3(0);
    t->changed();
    t->syncPanel();
    shot("plano");
    t->bx_ = 35;
    t->changed();
    t->syncPanel();
    vp_->viewFrom(vec3(0.6f, -1, 0.35f), false);
    shot("plano_curvo");
    t->apply();
    idle();
    L.check(doc_->count() == 2 && allSolid(), QString("corte por plano curvo: %1 peças estanques").arg(doc_->count()));
    shot("plano_cortado");
  }

  // 3. encaixes (v3.1): esconder uma metade, clicar na face visível, editar, aplicar em par
  auto key = [&](int k, Qt::KeyboardModifiers m = Qt::NoModifier, const QString& text = {}) {
    QKeyEvent e(QEvent::KeyPress, k, m, text);
    QApplication::sendEvent(vp_, &e);
    QApplication::processEvents();
  };
  {
    fresh();
    setTool("plane");
    auto* pt = static_cast<PlaneTool*>(tool_);
    pt->origin_.z = 62;
    pt->bx_ = pt->by_ = 0;
    pt->changed();
    pt->apply();
    idle();
    L.check(doc_->count() == 2, "corte reto para os encaixes");
    if (doc_->count() == 2) {
      int lo = doc_->part(0)->mesh->bbox().center().z < doc_->part(1)->mesh->bbox().center().z ? 0 : 1;
      int hi = 1 - lo;
      int loId = doc_->part(lo)->id, hiId = doc_->part(hi)->id;
      AABB b = doc_->part(lo)->mesh->bbox();
      setTool("connector");
      auto* t = static_cast<ConnectorTool*>(tool_);
      // sem esconder: o clique cai na peça de cima (visível) — esconder com o olho resolve
      doc_->setVisible(hi, false);
      vp_->viewFrom(vec3(0.35f, -0.6f, 1), false);
      vp_->frame(false, false);
      idle(250);
      vec3 c = b.center();
      click(vp_, proj(vec3(c.x - 5, c.y, b.hi.z)));
      bool okPlace = t->conns().size() == 1 && std::abs(t->conns()[0].pos.z - b.hi.z) < 0.05f &&
                     glm::dot(t->conns()[0].rot[2], vec3(0, 0, 1)) > 0.99f;
      L.check(okPlace, QString("clique na face visível (outra metade oculta) coloca o encaixe alinhado à normal (z=%1)")
                           .arg(t->conns().empty() ? -1.0 : t->conns()[0].pos.z, 0, 'f', 2));
      L.check(t->pinId_ == loId && t->holeId_ == hiId, "par sugerido: pino na peça clicada, furo na metade oculta");
      click(vp_, proj(vec3(c.x + 5, c.y, b.hi.z)));
      L.check(t->conns().size() == 2, "segundo encaixe");
      // edição: formato quadrado, G/R/S pelo teclado, tamanho rápido
      t->select(1);
      t->shape_->setIndex(1, false);
      key(Qt::Key_R);
      key(Qt::Key_Z, Qt::NoModifier, "z");
      key(Qt::Key_4, Qt::NoModifier, "4");
      key(Qt::Key_5, Qt::NoModifier, "5");
      key(Qt::Key_Return);
      float ex, ey, ez;
      glm::extractEulerAngleXYZ(mat4(t->conns()[1].rot), ex, ey, ez);
      L.check(t->conns()[1].shape == ConnShape::Square && t->conns()[1].rot != t->conns()[0].rot, "quadrado girado 45° com R Z 45 Enter");
      key(Qt::Key_S);
      key(Qt::Key_Z, Qt::NoModifier, "z");
      key(Qt::Key_1, Qt::NoModifier, "1");
      key(Qt::Key_Period, Qt::NoModifier, ".");
      key(Qt::Key_5, Qt::NoModifier, "5");
      key(Qt::Key_Return);
      L.check(std::abs(t->conns()[1].above - t->proto_.above * 1.5f) < 0.01f || t->conns()[1].above > 8.5f, QString("S Z 1.5: comprimento %1 mm").arg(t->conns()[1].above, 0, 'f', 2));
      doc_->undo();
      L.check(t->conns()[1].above < 8.5f, "desfazer edição do encaixe");
      doc_->redo();
      t->select(0);
      t->gizMode_->setIndex(0, false);
      vp_->viewFrom(vec3(0.5f, -1, 0.75f), false);
      vp_->cam.setTargetDist(vec3(c.x, c.y, b.hi.z), 95);
      shot("encaixes_colocados");
      t->select(1);
      t->gizMode_->setIndex(1, false);
      shot("encaixes_girar");
      t->gizMode_->setIndex(0, false);
      // par pela lista de peças: 1ª = pino, 2ª = encaixada
      doc_->setVisible(hi, true);
      doc_->selectOnly({lo, hi});
      L.check(t->pinId_ == loId && t->holeId_ == hiId, "par escolhido selecionando as duas peças na lista");
      t->select(-1);
      pump(80);
      for (QWidget* w = t->applyBtn_; w; w = w->parentWidget())
        if (auto* sa = qobject_cast<QScrollArea*>(w)) { sa->verticalScrollBar()->setValue(sa->verticalScrollBar()->maximum()); L.line(QString("painel rolado até Aplicar (%1)").arg(sa->verticalScrollBar()->maximum())); break; }
      shot("encaixes_par");
      MeshPtr before[2] = {doc_->part(lo)->mesh, doc_->part(hi)->mesh};
      t->apply();
      idle();
      lo = doc_->indexOf(loId);
      hi = doc_->indexOf(hiId);
      bool okPair = lo >= 0 && hi >= 0 && allSolid() && t->conns().empty();
      double ov = -1;
      if (okPair) {
        auto inter = boolean::run(*doc_->part(lo)->mesh, *doc_->part(hi)->mesh, boolean::Op::Intersect);
        ov = inter.ok ? inter.mesh.volume() : -1;
        okPair = inter.ok && ov < 1e-3 && doc_->part(lo)->mesh->volume() > before[0]->volume() && doc_->part(hi)->mesh->volume() < before[1]->volume();
      }
      L.check(okPair, QString("par aplicado: peças estanques, pino unido, furo com folga, sem sobreposição (%1 mm³)").arg(ov, 0, 'g', 3));
      if (lo >= 0 && hi >= 0) {
        doc_->setVisible(hi, false);
        vp_->viewFrom(vec3(0.5f, -1, 0.9f), false);
        shot("encaixe_pino");
        doc_->setVisible(hi, true);
        doc_->setVisible(lo, false);
        vp_->viewFrom(vec3(0.5f, -1, -0.9f), false);
        shot("encaixe_furo");
        doc_->setVisible(lo, true);
      }
      doc_->undo();
      L.check(doc_->part(doc_->indexOf(loId))->mesh == before[0] && t->conns().size() == 2, "desfazer aplicação devolve peças e encaixes");
    }
  }
  // 3b. encaixes livres: furo e união numa peça só
  {
    fresh();
    setTool("connector");
    auto* t = static_cast<ConnectorTool*>(tool_);
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    double v0 = doc_->part(0)->mesh->volume();
    click(vp_, proj(vec3(0, -60, 76)));
    t->shape_->setIndex(2, false);  // hexágono
    t->applyMode_->setIndex(1, false);
    t->freeOp_->setIndex(1, false);  // furo
    L.check(t->conns().size() == 1 && t->freeId_ == doc_->part(0)->id, "encaixe livre no peito");
    vp_->viewFrom(vec3(0.4f, -1, 0.2f), false);
    shot("encaixe_livre");
    t->apply();
    idle();
    double v1 = doc_->part(0)->mesh->volume();
    L.check(allSolid() && v1 < v0 - 5, QString("livre: furo estanque (%1 → %2 mm³)").arg(v0, 0, 'f', 0).arg(v1, 0, 'f', 0));
    shot("encaixe_livre_furo");
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(150);
    click(vp_, proj(vec3(7, -60, 66)));
    t->shape_->setIndex(4, false);  // esfera
    t->freeOp_->setIndex(0, false);  // unir
    t->apply();
    idle();
    L.check(allSolid() && doc_->part(0)->mesh->volume() > v1 + 5, "livre: união estanque");
    click(vp_, proj(vec3(-7, -60, 66)));
    t->freeOp_->setIndex(2, false);  // peça separada
    t->apply();
    idle();
    L.check(doc_->count() == 2 && allSolid(), "livre: encaixe vira peça separada");
  }

  // 4. contorno na superfície (pontos clicados no peito)
  {
    fresh();
    setTool("contour");
    auto* t = static_cast<ContourTool*>(tool_);
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    doc_->ensureCaches(0);
    for (int i = 0; i < 10; ++i) {
      float a = i / 10.0f * 6.2831853f;
      click(vp_, proj(vec3(8 * std::cos(a), -60, 70 + 8 * std::sin(a))));
    }
    click(vp_, proj(vec3(8, -60, 70)));  // fecha no primeiro ponto
    L.check(t->closed_ && t->pts_.size() >= 10, QString("contorno fechado com %1 pontos").arg(t->pts_.size()));
    vp_->viewFrom(vec3(0.35f, -1, 0.2f), false);
    shot("contorno");
    t->apply();
    idle();
    L.check(doc_->count() == 2 && allSolid(), "recorte por contorno: tampa e peça fecham");
    if (doc_->count() == 2) {
      doc_->setVisible(doc_->part(0)->mesh->triCount() > doc_->part(1)->mesh->triCount() ? 1 : 0, false);
      shot("contorno_cortado");
      for (int i = 0; i < doc_->count(); ++i) doc_->setVisible(i, true);
    }
  }

  // 5. contorno em volta do braço (laço, de dois lados) — usa pontos 3D diretos
  {
    fresh();
    setTool("contour");
    auto* t = static_cast<ContourTool*>(tool_);
    doc_->ensureCaches(0);
    vec3 c(22, 0, 82);
    vec3 axis = vec3(glm::rotate(mat4(1), glm::radians(145.0f), vec3(0, 1, 0)) * glm::vec4(0, 0, 1, 0));
    vec3 ctr = c + axis * 8.0f;
    vec3 u = glm::normalize(glm::cross(axis, vec3(0, 1, 0))), v = glm::cross(axis, u);
    t->clear();
    t->partId_ = doc_->part(0)->id;
    t->mesh_ = doc_->part(0)->mesh;
    t->sc_ = std::make_unique<SurfaceCut>(*t->mesh_);
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a);
      Hit h;
      if (doc_->part(0)->bvh->raycast(ctr + dir * 9.0f, -dir, h, 9.0f)) t->pts_.push_back({h.p, int(h.tri)});
    }
    t->retrace();
    t->closeLoop();
    vp_->viewFrom(vec3(1, -1, 0.4f), false);
    vp_->frame(false, false);
    shot("contorno_braco");
    t->apply();
    idle();
    L.check(doc_->count() == 2 && allSolid(), "braço separado pelo contorno, as duas peças estanques");
    vp_->viewFrom(vec3(0.7f, -1, 0.3f), false);
    shot("braco_separado");
  }

  // 6. pincel de recorte
  {
    fresh();
    setTool("brush");
    auto* t = static_cast<BrushTool*>(tool_);
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    std::vector<QPointF> path;
    for (int k = 0; k <= 30; ++k) {
      float s = k / 30.0f;
      path.push_back(proj(vec3(-5 + 10 * s, -60, 82 + 3 * std::sin(s * 6.28f))));
    }
    for (int k = 30; k >= 0; --k) {
      float s = k / 30.0f;
      path.push_back(proj(vec3(-5 + 10 * s, -60, 76 + 3 * std::sin(s * 6.28f))));
    }
    stroke(vp_, path);
    L.check(t->paintedCount() > 0, QString("pintura sobre a malha (%1 vértices)").arg(t->paintedCount()));
    shot("pincel");
    t->apply();
    idle();
    L.check(doc_->count() == 2 && allSolid(), "recorte pelo pincel com tampas estanques");
    shot("pincel_cortado");
  }

  // 7. corte circular
  {
    fresh();
    setTool("circle");
    auto* t = static_cast<CircleTool*>(tool_);
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    click(vp_, proj(vec3(0, -60, 62)));
    L.check(t->placed_, "cortador circular posicionado");
    t->radius_ = 7;
    t->changed();
    t->syncPanel();
    vp_->viewFrom(vec3(0.6f, -1, 0.3f), false);
    shot("circular");
    t->apply();
    idle();
    L.check(doc_->count() >= 1 && allSolid(), QString("furo circular: %1 peça(s) estanques").arg(doc_->count()));
    shot("circular_aplicado");
  }

  // 8. escultura
  {
    fresh();
    setTool("sculpt");
    vp_->viewFrom(vec3(0, -1, 0.1f), false);
    idle(200);
    size_t before = doc_->part(0)->version;
    for (int r = 0; r < 3; ++r) {
      std::vector<QPointF> path;
      for (int k = 0; k <= 25; ++k) path.push_back(proj(vec3(-10 + k * 0.8f, -60, 40 + r * 6)));
      stroke(vp_, path);
      idle(50);
    }
    L.check(doc_->part(0)->version != before, "pinceladas de escultura aplicadas ao documento");
    vp_->viewFrom(vec3(0.6f, -1, 0.2f), false);
    shot("esculpir");
    doc_->undo();
    idle(100);
    L.check(doc_->canRedo(), "desfazer escultura");
  }

  // 9. outras ferramentas e modos de exibição
  {
    fresh();
    setTool("mesh");
    shot("malha");
    setTool("check");
    idle();
    shot("verificar");
    setTool("measure");
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    click(vp_, proj(vec3(-22, -60, 85)));
    click(vp_, proj(vec3(22, -60, 85)));
    shot("medir");
    setTool("boolean");
    shot("booleanas");
    setTool("select");
    vp_->viewFrom(vec3(0.6f, -1, 0.4f), false);
    shadeSeg_->setIndex(1, false);
    shot("arestas");
    shadeSeg_->setIndex(2, false);
    shot("raio_x");
    shadeSeg_->setIndex(0, false);
    shot("selecao");
  }

  // 9b. janelas: ajuda (tutorial), Apoie/Sobre, preferências e exportação — capturadas da tela real
  {
    // ajuda
    showHelp("connectors");
    HelpWindow* hw = helpWindow();
    L.check(hw && hw->isVisible() && hw->sectionCount() >= 27, QString("ajuda aberta com %1 seções").arg(hw ? hw->sectionCount() : 0));
    int missing = 0, imgs = 0;
    QRegularExpression re(":/help/([a-z_0-9]+)\\.png");
    for (auto& sec : helpSections())
      for (auto it = re.globalMatch(sec.html); it.hasNext();) {
        ++imgs;
        if (QImage(":/help/" + it.next().captured(1) + ".png").isNull()) ++missing;
      }
    L.check(imgs >= 15 && missing == 0, QString("ajuda: %1 imagens embutidas, %2 faltando").arg(imgs).arg(missing));
    hw->move(geometry().center() - QPoint(hw->width() / 2, hw->height() / 2));
    grabWin(hw, "ajuda_encaixes");
    int nf = hw->search("folga");
    L.check(nf >= 3, QString("busca na ajuda por “folga”: %1 seções").arg(nf));
    grabWin(hw, "ajuda_busca");
    hw->search("");
    hw->showSection("shortcuts");
    grabWin(hw, "ajuda_atalhos");
    hw->close();
    // Apoie / Sobre (coração)
    auto* heart = findChild<QToolButton*>("heart");
    L.check(heart && heart->isVisible(), "botão de coração na barra superior");
    onModal([&](QWidget* w) {
      bool anim = neon::Fx::I().timerRunning();
      grabWin(w, "apoie_sobre");
      int links = 0;
      for (auto* b : w->findChildren<QPushButton*>()) if (b->toolTip().startsWith("https://")) ++links;
      L.check(links == 3 && anim, QString("janela Apoie/Sobre: %1 links, ícone animado: %2").arg(links).arg(anim ? "sim" : "não"));
    });
    if (heart) heart->click();
    // preferências
    onModal([&](QWidget* w) {
      int toggles = int(w->findChildren<Toggle*>().size());
      grabWin(w, "preferencias");
      L.check(toggles >= 6, QString("preferências com %1 opções").arg(toggles));
    });
    showPrefs();
    // efeitos: desligados → nenhum temporizador; reduzidos → nenhum; ligados → anima
    setEffects(false, false);
    pump(300);
    bool offOk = !neon::Fx::I().timerRunning();
    shot("sem_efeitos");
    setEffects(true, true);
    pump(200);
    bool redOk = !neon::Fx::I().timerRunning();
    setEffects(true, false);
    pump(200);
    bool onOk = neon::Fx::I().timerRunning();
    L.check(offOk && redOk && onOk, QString("efeitos: desligado sem temporizador %1 · reduzido sem temporizador %2 · ligado animando %3")
                                        .arg(offOk).arg(redOk).arg(onOk));
    L.check(QSettings().value("fx/enabled").toBool() && !QSettings().value("fx/reduced").toBool(), "preferência de efeitos salva");
    doc_->selectOnly({0});
    onModal([&](QWidget* w) { grabWin(w, "exportar"); });
    exportDialog();
  }

  // 10. exportação/importação em todos os formatos
  {
    QString ed = dir + "/export";
    QDir().mkpath(ed);
    const char* names[] = {"stl_bin", "stl_ascii", "obj", "ply", "3mf", "glb"};
    QStringList files;
    for (int f = 0; f < 6; ++f) {
      QString fn = ed + "/modelo_" + names[f] + "." + io::formatExt(io::Format(f));
      bool ok = exportTo(fn, io::Format(f), false, false, 0, 0, true);
      L.check(ok && QFileInfo(fn).size() > 1000, QString("exportar %1 (%2 KB)").arg(names[f]).arg(QFileInfo(fn).size() / 1024));
      files << fn;
    }
    QString hi = ed + "/modelo_alta.stl";
    bool ok = exportTo(hi, io::Format::StlBinary, false, false, 1, 0.8, true);
    L.check(ok && QFileInfo(hi).size() > QFileInfo(files[0]).size(), QString("exportar alta resolução (%1 KB)").arg(QFileInfo(hi).size() / 1024));
    doc_->clear();
    openFiles(files);
    idle();
    L.check(doc_->count() == 6 && allSolid(), QString("reimportar os 6 formatos: %1 peças estanques").arg(doc_->count()));
    vp_->frame(false, false);
    shot("reimportados");
  }

  // 12. v1.1.0 — camadas (pastas, ordem, bloqueio), projeto, exportação em lote, rolagem, destaque
  {
    L.line("== v1.1.0: camadas, projeto, lote, rolagem, destaque");
    // --- bloqueio impede seleção na vista, mas a peça continua visível
    fresh();
    setTool("select");
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    QPointF ctr = proj(doc_->part(0)->mesh->bbox().center());
    doc_->clearSelection();
    doc_->setLocked(0, true);
    click(vp_, ctr);
    bool lockedPick = doc_->selection().empty();
    doc_->select(0);
    bool lockedSel = doc_->selection().empty();
    bool stillVisible = doc_->part(0)->visible;
    doc_->setLocked(0, false);
    click(vp_, ctr);
    bool unlockedPick = doc_->isSelected(0);
    L.check(lockedPick && lockedSel && stillVisible && unlockedPick,
            QString("bloqueio: clique na vista ignora %1 · seleção recusada %2 · continua visível %3 · desbloqueada seleciona %4")
                .arg(lockedPick).arg(lockedSel).arg(stillVisible).arg(unlockedPick));

    // --- cena com várias camadas e nomes difíceis
    doc_->clear();
    doc_->clearHistory();
    const char* nm[] = {"Braço <esq>", "Braço <dir>", "CON", "Perna", "Perna", "Cabeça: v2?", "  .  "};
    std::vector<int> pid;
    for (int k = 0; k < 7; ++k) pid.push_back(doc_->part(doc_->addPart(prims::box(vec3(10 + k), glm::translate(mat4(1), vec3(k * 25.0f, 0, 6))), nm[k]))->id);
    doc_->selectOnly({doc_->indexOf(pid[0]), doc_->indexOf(pid[1])});  // a árvore acompanha a seleção
    int fBr = groupSelection();
    doc_->renameFolder(fBr, "Braços");
    doc_->selectOnly({doc_->indexOf(pid[3]), doc_->indexOf(pid[4])});
    int fPe = groupSelection();
    doc_->renameFolder(fPe, "Pernas/Pés");
    int fSub = doc_->createFolder("Dedos", fPe);
    doc_->moveInto({{false, pid[4]}}, fSub);  // a 2ª "Perna" vai para a subpasta
    idle(100);
    auto lay = doc_->layout();
    int inBr = 0, inPe = 0, inSub = 0;
    for (auto& p : doc_->parts()) { inBr += p.folder == fBr; inPe += doc_->folderWithin(p.folder, fPe); inSub += p.folder == fSub; }
    L.check(doc_->folders().size() == 3 && inBr == 2 && inPe == 2 && inSub == 1 && lay.size() == 10,
            QString("pastas: %1 · Braços %2 · Pernas %3 (subpasta %4) · itens na árvore %5").arg(doc_->folders().size()).arg(inBr).arg(inPe).arg(inSub).arg(lay.size()));
    // a ordem do documento acompanha a árvore (pré-ordem)
    bool preorder = true;
    {
      std::vector<int> ids;
      for (auto& e : lay) if (!e.ref.folder) ids.push_back(e.ref.id);
      for (int k = 0; k < doc_->count(); ++k) preorder &= doc_->part(k)->id == ids[k];
    }
    QTreeWidgetItem* fItem = layers_->findItem(true, fBr);
    L.check(preorder && fItem && fItem->childCount() == 2, QString("árvore igual ao documento (pré-ordem %1, filhos da pasta %2)").arg(preorder).arg(fItem ? fItem->childCount() : -1));
    // pasta escondida/bloqueada propaga para as peças; desfazer volta
    doc_->setFolderVisible(fPe, false);
    bool hid = true;
    for (auto& p : doc_->parts()) if (doc_->folderWithin(p.folder, fPe)) hid &= !p.visible && p.ownVisible;
    doc_->setFolderVisible(fPe, true);
    bool back = true;
    for (auto& p : doc_->parts()) back &= p.visible;
    doc_->setFolderLocked(fBr, true);
    std::vector<int> all;
    for (int k = 0; k < doc_->count(); ++k) all.push_back(k);
    doc_->selectOnly(all);
    int selN = int(doc_->selection().size());
    doc_->setFolderLocked(fBr, false);
    L.check(hid && back && selN == doc_->count() - 2, QString("pasta: esconder propaga %1 · reexibe %2 · pasta bloqueada fora da seleção (%3 de %4)")
                                                        .arg(hid).arg(back).arg(selN).arg(doc_->count()));
    // arrastar e soltar: move o item na árvore como o Qt faz e aplica
    {
      QTreeWidgetItem* cab = layers_->findItem(false, pid[5]);  // "Cabeça: v2?" na raiz
      QTreeWidgetItem* br = layers_->findItem(true, fBr);
      bool ok = cab && br;
      if (ok) {
        int idx = layers_->indexOfTopLevelItem(cab);
        layers_->takeTopLevelItem(idx);
        br->insertChild(0, cab);  // solta dentro de "Braços", no topo
        applyTreeLayout();
        idle(100);
      }
      int ci = doc_->indexOf(pid[5]);
      bool moved = ok && ci >= 0 && doc_->part(ci)->folder == fBr && doc_->children(fBr).front() == LayerRef{false, pid[5]};
      // reordenar na raiz: leva a pasta "Pernas/Pés" para o topo
      QTreeWidgetItem* pe = layers_->findItem(true, fPe);
      if (pe) {
        layers_->takeTopLevelItem(layers_->indexOfTopLevelItem(pe));
        layers_->insertTopLevelItem(0, pe);
        applyTreeLayout();
        idle(100);
      }
      bool top = doc_->children(0).front() == LayerRef{true, fPe} && doc_->folderWithin(doc_->part(0)->folder, fPe);
      doc_->undo();
      idle(100);
      bool undone = doc_->children(0).front() != LayerRef{true, fPe};
      doc_->redo();
      idle(100);
      // subir/descer pelo menu
      auto before = doc_->children(fBr);
      doc_->begin("teste");
      doc_->moveStep(before[1], -1);
      bool stepped = doc_->children(fBr).front() == before[1];
      L.check(moved && top && undone && stepped, QString("arrastar para pasta %1 · reordenar %2 · desfazer %3 · subir %4").arg(moved).arg(top).arg(undone).arg(stepped));
    }
    // aparência: bloqueada e oculta
    doc_->setLocked(doc_->indexOf(pid[2]), true);
    doc_->setFolderLocked(fSub, true);
    doc_->setVisible(doc_->indexOf(pid[6]), false);
    doc_->selectOnly({doc_->indexOf(pid[0])});
    selFolders_.clear();
    rebuildPartsList();
    vp_->frame(false, false);
    {  // captura: painel de camadas mais alto, árvore do topo, sem avisos por cima
      vp_->clearToasts();
      QList<int> oldSizes;
      if (auto* sp = findChild<QSplitter*>("rightSplit")) {
        oldSizes = sp->sizes();
        int tot = oldSizes.value(0) + oldSizes.value(1);
        sp->setSizes({tot - 470, 470});
      }
      layers_->expandAll();
      layers_->scrollToTop();
      shot("camadas_pastas");
      if (auto* sp = findChild<QSplitter*>("rightSplit"); sp && !oldSizes.isEmpty()) sp->setSizes(oldSizes);
    }

    // --- projeto: salvar, novo, abrir (ida e volta)
    QString pd = dir + "/projeto";
    QDir().mkpath(pd);
    QString pf = pd + "/teste camadas.fractomi";
    ConnObj co;
    co.pos = vec3(3, 4, 5);
    co.shape = ConnShape::Cone;
    doc_->setConnectors({co});
    auto layBefore = doc_->layout();
    std::vector<std::tuple<QString, size_t, bool, bool, QString>> partsBefore;
    for (auto& p : doc_->parts()) partsBefore.push_back({p.name, p.mesh->triCount(), p.ownLocked, p.ownVisible, p.color.name()});
    bool saved = saveProjectTo(pf);
    bool clean = !doc_->modified() && windowTitle().contains("teste camadas.fractomi");
    newProject();
    bool emptied = doc_->count() == 0 && doc_->folders().empty() && projectPath().isEmpty();
    bool opened = openProject(pf, false);
    idle(100);
    auto layAfter = doc_->layout();
    bool sameLay = layAfter.size() == layBefore.size();
    for (size_t k = 0; sameLay && k < layAfter.size(); ++k) sameLay = layAfter[k].ref == layBefore[k].ref && layAfter[k].parent == layBefore[k].parent;
    bool sameParts = int(partsBefore.size()) == doc_->count();
    for (int k = 0; sameParts && k < doc_->count(); ++k) {
      auto* p = doc_->part(k);
      sameParts = std::get<0>(partsBefore[k]) == p->name && std::get<1>(partsBefore[k]) == p->mesh->triCount() &&
                  std::get<2>(partsBefore[k]) == p->ownLocked && std::get<3>(partsBefore[k]) == p->ownVisible && std::get<4>(partsBefore[k]) == p->color.name();
    }
    bool sameFolders = doc_->folder(fPe) && doc_->folder(fPe)->name == "Pernas/Pés" && doc_->folder(fSub) && doc_->folder(fSub)->ownLocked;
    bool conns = doc_->connectors().size() == 1 && doc_->connectors()[0].shape == ConnShape::Cone;
    L.check(saved && clean && emptied && opened, QString("projeto: salvo %1 (%2 KB) · título sem alterações %3 · novo vazio %4 · reaberto %5")
                                                     .arg(saved).arg(QFileInfo(pf).size() / 1024).arg(clean).arg(emptied).arg(opened));
    L.check(sameLay && sameParts && sameFolders && conns && !doc_->modified() && recentProjects().value(0) == QFileInfo(pf).absoluteFilePath(),
            QString("projeto reaberto idêntico: árvore %1 · peças %2 · pastas %3 · encaixes %4 · recentes ok").arg(sameLay).arg(sameParts).arg(sameFolders).arg(conns));
    // edição marca como alterado; desfazer funciona depois de abrir
    doc_->setName(0, "renomeada");
    bool dirty = doc_->modified() && windowTitle().startsWith("●");
    L.check(dirty, "edição depois de abrir marca o projeto como alterado (● no título)");
    doc_->setName(0, std::get<0>(partsBefore[0]));
    QFile junk(pd + "/ruim.fractomi");
    junk.open(QIODevice::WriteOnly);
    junk.write("FRACTOMI lixo");
    junk.close();
    int before = doc_->count();
    bool rejected = !openProject(pd + "/ruim.fractomi", false) && doc_->count() == before;
    L.check(rejected, "projeto corrompido é recusado sem perder o atual");

    // --- exportação em lote: nomes seguros, subpastas, duplicados, relatório
    auto plan = planBatch(Scope::All, true, "stl");
    QStringList rels;
    for (auto& b : plan) rels << (b.relDir.isEmpty() ? "" : b.relDir + "/") + b.fileName;
    L.line("  plano: " + rels.join(" | "));
    bool names = rels.contains("Braços/Braço _esq_.stl") && rels.contains("Braços/Braço _dir_.stl") && rels.contains("_CON.stl") &&
                 rels.contains("Pernas_Pés/Perna.stl") && rels.contains("Pernas_Pés/Dedos/Perna.stl") && rels.contains("Braços/Cabeça_ v2_.stl") &&
                 rels.contains("peca.stl");
    L.check(names && int(plan.size()) == doc_->count(), QString("lote: %1 nomes sanitizados e subpastas corretos").arg(plan.size()));
    QString bd = dir + "/lote";
    QDir(bd).removeRecursively();
    QDir().mkpath(bd);
    auto r1 = exportBatch(bd, io::Format::StlBinary, Scope::All, true, false, 0, 0, true);
    bool filesOk = r1.errors.isEmpty() && r1.written == doc_->count();
    for (auto& f : r1.files) filesOk &= QFileInfo(bd + "/" + f).size() > 80;
    auto r2 = exportBatch(bd, io::Format::StlBinary, Scope::All, true, true, 0, 0, true);  // não sobrescreve
    bool kept = r2.written == doc_->count() && r2.files.contains("_CON (2).stl") && r2.files.contains("Braços/Braço _esq_ (2).stl");
    auto flat = planBatch(Scope::All, false, "obj");
    bool dup = false;
    for (auto& b : flat) dup |= b.fileName == "Perna (2).obj";
    QFile f1(bd + "/Pernas_Pés/Perna.stl");
    f1.open(QIODevice::ReadOnly);
    QByteArray bytes = f1.readAll();
    auto imp = io::importBytes(std::string(bytes.constData(), size_t(bytes.size())), "stl", "x");
    bool reread = imp.ok && imp.parts.size() == 1 && imp.parts[0].mesh.triCount() == 12;
    L.check(filesOk && kept && dup && reread, QString("lote gravado: %1 arquivos · sem sobrescrever %2 · duplicados sem pasta %3 · reimporta %4 · renomeados %5")
                                                  .arg(r1.written).arg(kept).arg(dup).arg(reread).arg(r1.renamed.size()));
    auto r3 = exportBatch(bd + "/hi", io::Format::ThreeMF, Scope::Selected, false, false, 1, 2.0, true);
    L.check(r3.written == int(doc_->selection().size()) && r3.errors.isEmpty() && r3.tris > 12, QString("lote só selecionadas em alta resolução: %1 arquivo(s), %2 tri").arg(r3.written).arg(r3.tris));
    onModal([&](QWidget* w) {
      auto* prev = w->findChild<QLabel*>("batchPreview");
      grabWin(w, "exportar_lote");
      L.check(prev && prev->isVisible() && prev->text().contains("_CON.stl"), "diálogo de exportação em lote com prévia dos nomes");
    });
    exportDialog(true);

    // --- painel direito volta ao topo em toda troca de ferramenta
    {
      auto* sb = panelScroll()->verticalScrollBar();
      QStringList keys = {"select", "plane", "circle", "contour", "brush", "connector", "boolean", "sculpt", "mesh", "check", "measure"};
      int fails = 0, scrolled = 0;
      for (int k = 0; k < keys.size(); ++k) {
        setTool(keys[k]);
        pump(40);
        if (sb->maximum() > 0) { sb->setValue(sb->maximum()); ++scrolled; }
        setTool(keys[(k + 5) % keys.size()]);
        pump(40);
        if (sb->value() != 0) ++fails;
      }
      L.check(fails == 0 && scrolled > 0, QString("rolagem do painel volta ao topo ao trocar de ferramenta (%1 trocas com rolagem, %2 falhas)").arg(scrolled).arg(fails));
    }

    // --- destaque da ferramenta: desliza suave, redireciona sem pular, pula direto com animações reduzidas
    {
      setEffects(true, false);
      setTool("select");
      pump(400);
      auto* hl = toolHighlight();
      QRectF a = hl->current();
      setTool("check");
      bool started = hl->sliding();
      // amostra o primeiro quadro em movimento (passos curtos: não depende da velocidade da máquina)
      QElapsedTimer et;
      et.start();
      QRectF mid = hl->current();
      while (et.elapsed() < 400 && hl->sliding() && std::abs(mid.top() - a.top()) < 2) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(2);
        mid = hl->current();
      }
      qint64 midMs = et.elapsed();
      QRectF goal = hl->targetRect();
      bool between = hl->sliding() && mid.top() > a.top() + 1 && mid.top() < goal.top() - 1 && !mid.isNull();
      if (!between) L.line(QString("  destaque: amostra em %1 ms, topo %2 (de %3 até %4)").arg(midMs).arg(mid.top()).arg(a.top()).arg(goal.top()));
      setTool("plane");  // clique rápido no meio do caminho
      QRectF afterRetarget = hl->current();
      bool continuous = std::abs(afterRetarget.top() - mid.top()) < 3;
      pump(neon::Halo::kSlideMs + 250);
      bool landed = !hl->sliding() && (hl->current().topLeft() - hl->targetRect().topLeft()).manhattanLength() < 0.5 &&
                    hl->targetRect() == QRectF(toolBtns_["plane"]->mapTo(hl->parentWidget(), QPoint(0, 0)), QSizeF(toolBtns_["plane"]->size()));
      setEffects(true, true);
      setTool("measure");
      bool jumped = !hl->sliding() && hl->current() == hl->targetRect();
      setEffects(true, false);
      setTool("select");
      pump(300);
      L.check(started && between && continuous && landed && jumped,
              QString("destaque: desliza %1 · posição intermediária %2 · redireciona sem pular %3 · chega no alvo %4 · reduzido pula direto %5")
                  .arg(started).arg(between).arg(continuous).arg(landed).arg(jumped));
    }
  }

  // 13. v1.2.0 — formas (Adicionar), modo de edição, limpeza interna, saúde da malha
  {
    L.line("== 13. v1.2.0");
    auto* at = static_cast<AddTool*>(toolByKey("add"));
    auto* et = static_cast<EditTool*>(toolByKey("edit"));
    auto* ct = static_cast<CheckTool*>(toolByKey("check"));
    auto cat = [](std::vector<Mesh> list) {
      Mesh out;
      for (auto& m : list) {
        uint32_t o = uint32_t(out.V.size());
        out.V.insert(out.V.end(), m.V.begin(), m.V.end());
        for (auto f : m.F) out.F.push_back(f + o);
      }
      return out;
    };
    auto rep = [&](int i) { doc_->ensureCaches(i); return *doc_->part(i)->report; };
    auto key = [&](int k, const QString& t = {}, Qt::KeyboardModifiers m = Qt::NoModifier) {
      QKeyEvent pe(QEvent::KeyPress, k, m, t);
      QApplication::sendEvent(vp_, &pe);
      QKeyEvent re(QEvent::KeyRelease, k, m, t);
      QApplication::sendEvent(vp_, &re);
      QApplication::processEvents();
    };
    // --- formas
    setTool("select");
    doc_->clear();
    idle();
    setTool("add");
    pump(100);
    int solids = 0, solidsOk = 0, opens = 0, opensOk = 0;
    QStringList bad;
    for (int k = 0; k < int(shapes::Kind::Count); ++k) {
      auto kind = shapes::Kind(k);
      int i = at->addShape(kind);
      if (i < 0) { bad << QString("%1: não criou").arg(k); continue; }
      Report r = rep(i);
      bool solid = shapes::producesSolid(shapes::defaults(kind));
      if (solid) { solids++; if (r.watertight && r.volume > 0 && r.components == 1) solidsOk++; else bad << QString::fromStdString(shapes::kindName(kind)); }
      else { opens++; if (!r.watertight) opensOk++; }
    }
    L.check(solids >= 10 && solids == solidsOk && opensOk == opens && doc_->count() == int(shapes::Kind::Count),
            QString("formas: %1 camadas novas · %2/%3 sólidas fechadas · %4 abertas avisadas %5").arg(doc_->count()).arg(solidsOk).arg(solids).arg(opensOk).arg(bad.join(", ")));
    // ajustar a última operação: cilindro com 8 lados, depois volta com um único desfazer
    int ci = at->addShape(shapes::Kind::Cylinder);
    size_t t0 = doc_->part(ci)->mesh->triCount();
    auto pc = at->lastParams();
    pc.vertices = 8;
    at->adjust(pc);
    pc.vertices = 12;
    at->adjust(pc);
    pc.radius = 15;
    at->adjust(pc);
    size_t t1 = doc_->part(ci)->mesh->triCount();
    Report rc = rep(ci);
    AABB bc = doc_->part(ci)->mesh->bbox();
    bool sized = std::abs(bc.size().x - 30) < 0.01f;
    QString lbl = doc_->undoLabel();
    doc_->undo();
    size_t t2 = doc_->part(ci) ? doc_->part(ci)->mesh->triCount() : 0;
    L.check(rc.watertight && t1 == 12 * 4 - 4 && sized && t2 == t0 && lbl.startsWith("Ajustar"),
            QString("ajustar última operação: %1 → %2 tri (12 lados), Ø %3 mm, um desfazer “%4” volta para %5").arg(t0).arg(t1).arg(bc.size().x, 0, 'f', 1).arg(lbl).arg(t2));
    // Shift+A abre a ferramenta
    setTool("select");
    // usa um booleano com uma forma nova (base para mesclagem)
    {
      doc_->clear();
      setTool("add");
      int a = at->addShape(shapes::Kind::Cube);
      int b = at->addShape(shapes::Kind::UVSphere);
      Mesh sph = doc_->part(b)->mesh->transformed(glm::translate(mat4(1), doc_->part(a)->mesh->bbox().center() - doc_->part(b)->mesh->bbox().center() + vec3(0, 0, 10)));
      auto res = boolean::run(*doc_->part(a)->mesh, sph, boolean::Op::Subtract);
      L.check(res.ok && check(res.mesh).watertight, "formas servem de base para booleanas (cubo − esfera fechado)");
    }
    doc_->clear();
    for (auto kind : {shapes::Kind::Cube, shapes::Kind::Cylinder, shapes::Kind::IcoSphere, shapes::Kind::Torus, shapes::Kind::Capsule, shapes::Kind::Pyramid})
      at->addShape(kind);
    auto pt = at->lastParams();
    at->adjust(pt);
    vp_->frame(false, false);
    idle();
    vp_->clearToasts();
    shot("adicionar_forma");

    // --- modo de edição
    doc_->clear();
    setTool("add");
    int cube = at->addShape(shapes::Kind::Cube);
    AABB b0 = doc_->part(cube)->mesh->bbox();
    doc_->select(cube);
    vp_->frame(false, false);
    idle();
    setTool("edit");
    pump(60);
    bool entered = et->editing() && et->faceCount() == 6 && et->edgeCount() == 12;
    L.check(entered, QString("Tab/editar: cubo com %1 faces, %2 arestas, %3 vértices").arg(et->faceCount()).arg(et->edgeCount()).arg(doc_->part(cube)->mesh->V.size()));
    et->setMode(EditTool::Mode::Face);
    et->selectFaceByNormal(vec3(0, 0, 1));
    bool oneFace = et->selectedCount() == 1 && et->selectedVerts().size() == 4;
    bool ex = et->extrude(10);
    Report r1 = rep(cube);
    AABB b1 = doc_->part(cube)->mesh->bbox();
    L.check(oneFace && ex && r1.watertight && et->faceCount() == 10 && std::abs(b1.hi.z - b0.hi.z - 10) < 1e-3f,
            QString("extrudar face de cima 10 mm: %1 faces, fechada %2, altura %3 → %4").arg(et->faceCount()).arg(r1.watertight).arg(b0.size().z).arg(b1.size().z));
    // G Z 5 Enter (teclado, como no Blender)
    vp_->setFocus();
    key(Qt::Key_G, "g");
    key(Qt::Key_Z, "z");
    key(Qt::Key_5, "5");
    key(Qt::Key_Return);
    AABB b2 = doc_->part(cube)->mesh->bbox();
    L.check(std::abs(b2.hi.z - b1.hi.z - 5) < 1e-3f && rep(cube).watertight, QString("G Z 5 Enter move a face 5 mm (topo %1 → %2)").arg(b1.hi.z).arg(b2.hi.z));
    // E 3 Enter: extruda pela normal; E Esc cancela sem deixar faces duplicadas
    key(Qt::Key_E, "e");
    key(Qt::Key_3, "3");
    key(Qt::Key_Return);
    AABB b3 = doc_->part(cube)->mesh->bbox();
    int f3 = et->faceCount();
    key(Qt::Key_E, "e");
    key(Qt::Key_Escape);
    L.check(std::abs(b3.hi.z - b2.hi.z - 3) < 1e-3f && f3 == 14 && et->faceCount() == 14 && rep(cube).watertight && et->editing(),
            QString("E 3 Enter extruda 3 mm (%1 faces) · E Esc cancela (%2 faces)").arg(f3).arg(et->faceCount()));
    // subdividir a face de cima
    bool sd = et->subdivide();
    L.check(sd && et->faceCount() == 17 && rep(cube).watertight, QString("subdividir: %1 faces, fechada %2").arg(et->faceCount()).arg(rep(cube).watertight));
    // faca: corte horizontal na face +X
    AABB bk = doc_->part(cube)->mesh->bbox();
    float mz = b0.lo.z + b0.size().z * 0.5f;
    int fk = et->faceCount();
    et->setMode(EditTool::Mode::Vert);
    et->selectAll(false);
    bool kn = et->knifeLine(vec3(bk.hi.x, bk.lo.y, mz), vec3(bk.hi.x, bk.hi.y, mz), vec3(-1, 0, 0));
    L.check(kn && et->faceCount() == fk + 1 && rep(cube).watertight, QString("faca divide a face lateral (%1 → %2 faces), fechada %3").arg(fk).arg(et->faceCount()).arg(rep(cube).watertight));
    {  // captura: vista em ângulo, faces de cima (subdivididas) selecionadas
      AABB bb = doc_->part(cube)->mesh->bbox();
      vp_->cam.lookAt(bb.center(), bb.center() + vec3(1.1f, -1.6f, 1.0f) * bb.diag() * 1.6f);
      vp_->frame(false, false);
      std::vector<int> top;
      const Mesh& m = *doc_->part(cube)->mesh;
      for (size_t t = 0; t < m.triCount(); ++t)
        if (m.faceNormal(t).z > 0.9f && m.faceCenter(t).z > bb.hi.z - 1e-3f) top.push_back(et->groups()[t]);
      et->setMode(EditTool::Mode::Face);
      et->selectFaces(top);
      vp_->clearToasts();
      idle();
      shot("modo_edicao");
      et->selectAll(false);
      et->setMode(EditTool::Mode::Vert);
    }
    // ligar 2 vértices da face de baixo (diagonal)
    {
      const Mesh& m = *doc_->part(cube)->mesh;
      std::vector<uint32_t> corners;
      for (vec3 c : {vec3(b0.lo.x, b0.lo.y, b0.lo.z), vec3(b0.hi.x, b0.hi.y, b0.lo.z), vec3(b0.hi.x, b0.lo.y, b0.lo.z), vec3(b0.lo.x, b0.hi.y, b0.lo.z)})
        for (size_t v = 0; v < m.V.size(); ++v)
          if (glm::length(m.V[v] - c) < 1e-4f) { corners.push_back(uint32_t(v)); break; }
      int fj = et->faceCount();
      bool ok = false;
      if (corners.size() == 4) {
        et->selectVerts({corners[0], corners[1]});
        ok = et->connectVerts();
        if (!ok) { et->selectVerts({corners[2], corners[3]}); ok = et->connectVerts(); }
      }
      L.check(ok && et->faceCount() == fj + 1 && rep(cube).watertight, QString("ligar vértices (J) divide a face de baixo (%1 → %2 faces)").arg(fj).arg(et->faceCount()));
      // fundir no centro: os 2 vértices de uma aresta
      size_t nv = doc_->part(cube)->mesh->V.size();
      et->selectVerts({corners[0], corners[2]});
      bool mc = et->mergeCenter();
      L.check(mc && doc_->part(cube)->mesh->V.size() == nv - 1 && rep(cube).watertight, QString("fundir no centro: %1 → %2 vértices, fechada %3").arg(nv).arg(doc_->part(cube)->mesh->V.size()).arg(rep(cube).watertight));
    }
    // seleção em caixa: sem raio-X só pega o que se vê
    et->setMode(EditTool::Mode::Vert);
    QRectF full(0, 0, vp_->width(), vp_->height());
    et->boxSelect(full, false);
    int vis = et->selectedCount();
    et->setXray(true);
    et->boxSelect(full, false);
    int all = et->selectedCount();
    et->setXray(false);
    L.check(vis > 0 && vis < all, QString("seleção em caixa: %1 visíveis · %2 com raio-X").arg(vis).arg(all));
    // dissolver um vértice continua fechado
    {
      et->selectAll(false);
      std::vector<uint32_t> one;
      const Mesh& m = *doc_->part(cube)->mesh;
      for (size_t v = 0; v < m.V.size(); ++v)
        if (std::abs(m.V[v].x - bk.hi.x) < 1e-4f && std::abs(m.V[v].z - mz) < 1e-4f) { one.push_back(uint32_t(v)); break; }
      size_t nv = m.V.size();
      et->selectVerts(one);
      bool dv = !one.empty() && et->dissolve();
      L.check(dv && doc_->part(cube)->mesh->V.size() == nv - 1 && rep(cube).watertight, QString("dissolver vértice: %1 → %2 vértices, fechada %3").arg(nv).arg(doc_->part(cube)->mesh->V.size()).arg(rep(cube).watertight));
    }
    // excluir uma face abre a malha → faixa de aviso → Fechar malha automaticamente
    et->setMode(EditTool::Mode::Face);
    et->selectFaceByNormal(vec3(0, -1, 0));
    bool del = et->deleteSel(2);
    idle();
    updateHealth();
    bool opened = !rep(cube).watertight;
    bool banner = healthBannerVisible();
    auto* fixBtn = vp_->findChild<QPushButton*>("healthAutoClose");
    if (fixBtn) fixBtn->click();
    idle();
    L.check(del && opened && banner && fixBtn && rep(cube).watertight && !healthBannerVisible(),
            QString("excluir face abre a malha (%1) · aviso na vista %2 · “Fechar malha automaticamente” fecha %3").arg(opened).arg(banner).arg(rep(cube).watertight));
    // mesclar por distância: vértices duplicados viram um só
    {
      setTool("select");
      doc_->clear();
      Mesh soup = prims::box(vec3(10));
      Mesh split;  // cada triângulo com vértices próprios (malha "solta")
      for (size_t t = 0; t < soup.triCount(); ++t)
        for (int k = 0; k < 3; ++k) { split.V.push_back(soup.v(t, k)); split.F.push_back(uint32_t(split.F.size())); }
      int si = doc_->addPart(split, "Solta");
      doc_->select(si);
      setTool("edit");
      bool wasOpen = !rep(si).watertight;
      et->selectAll(false);
      bool md = et->mergeDistance(0.01f);
      L.check(wasOpen && md && doc_->part(si)->mesh->V.size() == 8 && rep(si).watertight, QString("fundir por distância: 36 → %1 vértices, fechada %2").arg(doc_->part(si)->mesh->V.size()).arg(rep(si).watertight));
    }
    // desfazer tudo volta ao cubo original
    {
      setTool("select");
      doc_->clear();
      setTool("add");
      int c = at->addShape(shapes::Kind::Cube);
      doc_->select(c);
      setTool("edit");
      et->setMode(EditTool::Mode::Face);
      et->selectFaceByNormal(vec3(0, 0, 1));
      et->extrude(5);
      et->subdivide();
      et->deleteSel(2);
      idle();
      {  // captura: cubo com a face de cima excluída, aviso de malha aberta na vista
        AABB bb = doc_->part(c)->mesh->bbox();
        vp_->cam.lookAt(bb.center(), bb.center() + vec3(1.1f, -1.6f, 1.4f) * bb.diag() * 1.6f);
        vp_->frame(false, false);
        vp_->clearToasts();
        idle();
        L.check(healthBannerVisible(), "aviso de malha aberta aparece ao excluir a face de cima");
        shot("saude_malha");
        panelScroll()->verticalScrollBar()->setValue(panelScroll()->verticalScrollBar()->maximum());
        shot("saude_painel");
        panelScroll()->verticalScrollBar()->setValue(0);
      }
      int n = 0;
      while (doc_->canUndo() && doc_->undoLabel() != "Adicionar Cubo" && n < 10) { doc_->undo(); ++n; }
      pump(50);
      L.check(n == 3 && doc_->part(c)->mesh->triCount() == 12 && et->faceCount() == 6, QString("desfazer no modo de edição: %1 passos de volta ao cubo (%2 faces)").arg(n).arg(et->faceCount()));
      key(Qt::Key_Tab);
      setTool("select");
    }

    // --- limpeza interna
    {
      doc_->clear();
      Mesh outer = prims::box(vec3(40));
      Mesh inner = prims::box(vec3(10), glm::translate(mat4(1), vec3(5, 0, 0)));
      Mesh wall;  // parede solta dentro
      wall.V = {{-15, -15, -10}, {15, -15, -10}, {15, 15, -10}, {-15, 15, -10}};
      wall.F = {0, 1, 2, 0, 2, 3};
      Mesh m = cat({outer, inner, wall});
      int ci2 = doc_->addPart(m, "Com restos");
      doc_->select(ci2);
      vp_->frame(false, false);
      setTool("check");
      ct->analyzeCleanup();
      idle();
      auto* an = ct->cleanupAnalysis();
      bool found = an && an->st.innerShells == 1 && an->st.removedTris == 14;
      cleanup::Stats st0 = an ? an->st : cleanup::Stats{};
      vp_->cam.lookAt(vec3(0), vec3(1.1f, -1.6f, 1.0f) * 110.0f);
      vp_->frame(false, false);
      if (auto* card = panelScroll()->widget()->findChild<QWidget*>("cleanupCard")) panelScroll()->ensureWidgetVisible(card, 0, 0);
      vp_->clearToasts();
      idle();
      shot("limpeza_interna");
      bool ap = ct->applyCleanup();
      Report r = rep(ci2);
      L.check(found && ap && r.watertight && doc_->part(ci2)->mesh->triCount() == 12 && r.components == 1,
              QString("limpeza interna: %1 casca(s) interna(s), %2 tri removidos → %3 tri, fechada %4")
                  .arg(st0.innerShells).arg(st0.removedTris).arg(doc_->part(ci2)->mesh->triCount()).arg(r.watertight));
      doc_->undo();
      L.check(doc_->part(ci2)->mesh->triCount() == 14 + 12 && doc_->undoLabel() != "Limpeza interna", "limpeza interna se desfaz com Ctrl+Z");
      // oco intencional (normais para dentro) é mantido
      Mesh cav = prims::box(vec3(10));
      for (size_t t = 0; t < cav.triCount(); ++t) std::swap(cav.F[3 * t + 1], cav.F[3 * t + 2]);
      doc_->begin("teste");
      doc_->setMesh(ci2, cat({outer, cav}));
      ct->analyzeCleanup();
      idle();
      an = ct->cleanupAnalysis();
      L.check(an && an->nothing() && an->st.cavities == 1, QString("oco intencional é mantido (%1 cavidade)").arg(an ? an->st.cavities : 0));
      // autointerseções + unir partes sobrepostas
      doc_->begin("teste");
      doc_->setMesh(ci2, cat({prims::box(vec3(20)), prims::box(vec3(20), glm::translate(mat4(1), vec3(10, 5, 3)))}));
      ct->findSelfIntersections();
      idle();
      long long n1 = ct->selfIntersections();
      ct->mergeOverlaps();
      idle();
      ct->findSelfIntersections();
      idle();
      long long n2 = ct->selfIntersections();
      Report ru = rep(ci2);
      L.check(n1 > 0 && n2 == 0 && ru.watertight && ru.components == 1,
              QString("autointerseções: %1 pares → unir partes sobrepostas → %2, fechada %3").arg(n1).arg(n2).arg(ru.watertight));
    }

    // --- exportação: aviso de malha aberta + fechar automaticamente (arquivo único e lote)
    {
      setTool("select");
      doc_->clear();
      Mesh open = prims::box(vec3(10));
      open.F.resize(open.F.size() - 3);
      int oi = doc_->addPart(open, "Aberta");
      doc_->addPart(prims::box(vec3(8), glm::translate(mat4(1), vec3(20, 0, 0))), "Fechada");
      doc_->select(oi);
      idle();
      bool g1 = false, g2 = false;
      onModal([&](QWidget* w) {
        auto* hb = w->findChild<QWidget*>("exportHealth");
        auto* ac = w->findChild<Toggle*>("exportAutoClose");
        auto* msg = w->findChild<QLabel*>("exportHealthMsg");
        g1 = hb && hb->isVisible() && ac && ac->isChecked() && msg && msg->text().contains("Aberta");
        grabWin(w, "exportar_saude");
      });
      exportDialog(false);
      onModal([&](QWidget* w) {
        auto* hb = w->findChild<QWidget*>("exportHealth");
        g2 = hb && hb->isVisible();
      });
      exportDialog(true);
      int still = autoCloseParts(partsInScope(Scope::All));
      QString bd = dir + "/lote_saude";
      QDir(bd).removeRecursively();
      auto rb = exportBatch(bd, io::Format::StlBinary, Scope::All, false, false, 0, 0, true);
      bool closedFiles = rb.written == 2;
      for (auto& f : rb.files) {
        QFile q(bd + "/" + f);
        q.open(QIODevice::ReadOnly);
        QByteArray by = q.readAll();
        auto imp = io::importBytes(std::string(by.constData(), size_t(by.size())), "stl", "x");
        closedFiles &= imp.ok && check(weld(imp.parts[0].mesh.V, imp.parts[0].mesh.F)).watertight;
      }
      L.check(g1 && g2 && still == 0 && closedFiles,
              QString("exportação avisa malha aberta (único %1 · lote %2) e fecha automaticamente → arquivos fechados %3").arg(g1).arg(g2).arg(closedFiles));
    }
  }

  // 14. v2.0.0 — barra da esquerda encolhível (só ícones) e borda arrastável do painel da direita
  {
    L.line("== 14. v2.0.0: barra encolhível e painel redimensionável");
    fresh();
    setTool("select");
    const QStringList keys = [&] { QStringList k; for (auto& [key, b] : toolBtns_) k << key; return k; }();
    const int scrW = screen() ? screen()->availableGeometry().width() : 1920;
    const int w0 = width();
    // painel da direita: nada passa da largura visível, sem rolagem horizontal
    auto panelOk = [&](QString& why) {
      QScrollArea* sa = panelScroll_;
      int vw = sa->viewport()->width();
      QWidget* pg = tool_->panel();
      int over = 0;
      for (QWidget* w : pg->findChildren<QWidget*>())
        if (w->isVisibleTo(pg) && w->width() > 0) {
          QPoint tr = w->mapTo(pg, QPoint(w->width(), 0));
          if (tr.x() > pg->width() + 1) ++over;
        }
      bool noH = !sa->horizontalScrollBar()->isVisible();
      bool fit = pg->width() <= vw && sa->widget()->width() <= vw;
      why = QString("%1: viewport %2 · página %3 · fora %4").arg(tool_->key()).arg(vw).arg(pg->width()).arg(over);
      return noH && fit && over == 0;
    };
    auto dragHandle = [&](int dx) {
      QWidget* hd = mainSplit_->handle(1);
      QPoint g0 = hd->mapToGlobal(hd->rect().center());
      mouse(hd, QEvent::MouseButtonPress, hd->mapFromGlobal(g0), Qt::LeftButton, Qt::LeftButton);
      int steps = 8;
      for (int k = 1; k <= steps; ++k) mouse(hd, QEvent::MouseMove, hd->mapFromGlobal(g0 + QPoint(dx * k / steps, 0)), Qt::NoButton, Qt::LeftButton);
      mouse(hd, QEvent::MouseButtonRelease, hd->mapFromGlobal(g0 + QPoint(dx, 0)), Qt::LeftButton, Qt::NoButton);
      pump(250);
    };
    // a) largura padrão, borda arrastável, limites, duplo clique, valor salvo
    resetPanelWidth();
    pump(200);
    int r0 = rightBar_->width();
    int v0 = vp_->width();
    L.check(std::abs(r0 - 344) <= 2, QString("painel da direita começa com 344 px (%1)").arg(r0));
    L.check(mainSplit_->handle(1)->isVisible() && mainSplit_->handle(1)->width() >= 4, "borda entre a vista e o painel da direita existe e é arrastável");
    dragHandle(-170);
    int r1 = rightBar_->width();
    L.check(r1 >= r0 + 150 && r1 <= r0 + 190 && QSettings().value("ui/rightPanelWidth").toInt() == r1 && vp_->width() <= v0 - 150,
            QString("arrastar a borda para a esquerda alarga o painel: %1 → %2 px, vista %3 → %4, largura salva").arg(r0).arg(r1).arg(v0).arg(vp_->width()));
    dragHandle(-900);
    L.check(rightBar_->width() <= 760 && rightBar_->width() >= 700, QString("não passa do máximo de 760 px (%1)").arg(rightBar_->width()));
    dragHandle(+1500);
    L.check(rightBar_->width() >= 300 && rightBar_->width() <= 304, QString("não passa do mínimo de 300 px (%1)").arg(rightBar_->width()));
    L.check(width() == w0 && minimumSizeHint().width() <= scrW, QString("a janela não muda de tamanho com o painel (%1 → %2 px; mínima %3, tela %4)").arg(w0).arg(width()).arg(minimumSizeHint().width()).arg(scrW));
    // b) em todas as ferramentas: sem corte e sem rolagem horizontal, nas larguras mínima, padrão e larga
    for (int target : {300, 344, 620}) {
      resetPanelWidth();
      pump(120);
      int cur = rightBar_->width();
      dragHandle(cur - target);
      bool all = true;
      QStringList bad;
      int maxMin = 0;
      for (const QString& k : keys) {
        setTool(k);
        pump(60);
        QString why;
        if (!panelOk(why)) { all = false; bad << why; }
        maxMin = std::max(maxMin, minimumSizeHint().width());
      }
      L.check(all && width() == w0 && maxMin <= scrW,
              QString("painel com %1 px: %2 ferramentas sem corte nem rolagem horizontal, janela estável (mín. %3)%4")
                  .arg(rightBar_->width()).arg(keys.size()).arg(maxMin).arg(bad.isEmpty() ? QString() : " — " + bad.join("; ")));
    }
    // c) dicas da barra de status não aumentam a largura mínima da janela
    {
      int hmin = static_cast<HintsBar*>(hintsBox_)->minimumSizeHint().width();
      int worst = 0;
      for (const QString& k : keys) { setTool(k); pump(30); worst = std::max(worst, minimumSizeHint().width()); }
      L.check(hmin == 0 && worst <= scrW, QString("dicas da barra de status: largura mínima 0 (%1) e janela ≤ tela (%2 ≤ %3)").arg(hmin).arg(worst).arg(scrW));
    }
    // d) duplo clique na borda volta ao padrão
    dragHandle(-120);
    {
      QWidget* hd = mainSplit_->handle(1);
      QMouseEvent dc(QEvent::MouseButtonDblClick, QPointF(hd->width() / 2.0, hd->height() / 2.0), hd->mapToGlobal(QPointF(hd->width() / 2.0, hd->height() / 2.0)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(hd, &dc);
      pump(200);
    }
    L.check(std::abs(rightBar_->width() - 344) <= 2 && QSettings().value("ui/rightPanelWidth").toInt() == 344,
            QString("duplo clique na borda volta aos 344 px (%1)").arg(rightBar_->width()));
    // captura: painel alargado, na ferramenta Cortes por plano com texto longo
    setTool("plane");
    fresh();
    setTool("plane");
    dragHandle(-190);
    pump(200);
    shot("v20_painel_largo");
    resetPanelWidth();
    pump(150);

    // e) barra da esquerda: encolher / expandir
    QSettings().setValue("ui/leftCollapsed", false);
    setLeftCollapsed(false);
    pump(150);
    int lw0 = leftBar_->width();
    int vw0 = vp_->width();
    L.check(lw0 == 212 && !leftCollapsed_ && collapseBtn_ && collapseBtn_->isVisible(), QString("barra expandida com 212 px e botão de encolher visível (%1)").arg(lw0));
    bool textOk = true;
    for (auto& [k, b] : toolBtns_) textOk &= b->toolButtonStyle() == Qt::ToolButtonTextBesideIcon && !b->text().trimmed().isEmpty();
    L.check(textOk, "expandida: todos os botões mostram ícone + nome");
    setTool("circle");
    pump(150);
    collapseBtn_->click();
    pump(300);
    int lw1 = leftBar_->width();
    bool iconsOnly = true, tipsOk = true, inside = true, visible = true;
    for (auto& [k, b] : toolBtns_) {
      iconsOnly &= b->toolButtonStyle() == Qt::ToolButtonIconOnly;
      QString title = toolByKey(k)->title();
      tipsOk &= b->toolTip().contains(title);
      QRect r(b->mapTo(leftBar_, QPoint(0, 0)), b->size());
      inside &= leftBar_->rect().contains(r);
      visible &= b->isVisible() && !b->icon().isNull();
    }
    iconsOnly &= helpBtn_->toolButtonStyle() == Qt::ToolButtonIconOnly && helpBtn_->toolTip().contains("Ajuda");
    L.check(leftCollapsed_ && lw1 == 58 && iconsOnly && visible, QString("encolhida: barra com 58 px, só ícones (%1 px, ícones %2)").arg(lw1).arg(iconsOnly));
    L.check(tipsOk && inside, QString("encolhida: cada botão tem dica com o nome da ferramenta (%1) e cabe na barra (%2)").arg(tipsOk).arg(inside));
    L.check(vp_->width() >= vw0 + 140 && QSettings().value("ui/leftCollapsed").toBool(),
            QString("a vista ganha o espaço (%1 → %2 px) e o estado fica salvo").arg(vw0).arg(vp_->width()));
    {
      auto* hl = toolHighlight();
      pump(400);
      QRectF want = hl ? hl->targetRect() : QRectF();
      QRectF btn(toolBtns_["circle"]->geometry());
      L.check(hl && toolBtns_["circle"]->isChecked() && std::abs(want.center().y() - btn.center().y()) < 2 && hl->current().intersects(btn) && hl->current().right() <= leftBar_->width() + 1,
              "encolhida: o destaque animado acompanha a ferramenta ativa dentro da barra estreita");
    }
    // trocar de ferramenta clicando num ícone da barra encolhida
    toolBtns_["plane"]->click();
    pump(400);
    {
      auto* hl = toolHighlight();
      QRectF btn(toolBtns_["plane"]->geometry());
      L.check(tool_->key() == "plane" && hl && hl->current().intersects(btn) && std::abs(hl->current().center().y() - btn.center().y()) < 3,
              "encolhida: clicar num ícone troca de ferramenta e o destaque vai até ele");
    }
    shot("v20_barra_encolhida");
    // o painel da direita continua redimensionável com a barra encolhida
    {
      int a = rightBar_->width();
      dragHandle(-100);
      L.check(rightBar_->width() >= a + 90, QString("encolhida: a borda do painel da direita continua arrastando (%1 → %2)").arg(a).arg(rightBar_->width()));
      resetPanelWidth();
    }
    // o estado salvo é restaurado na próxima abertura
    setLeftCollapsed(false, false);
    pump(100);
    restoreLeftState();
    pump(200);
    L.check(leftCollapsed_ && leftBar_->width() == 58, "estado encolhido salvo é restaurado ao abrir");
    // expandir de novo
    collapseBtn_->click();
    pump(300);
    bool backText = true;
    for (auto& [k, b] : toolBtns_) backText &= b->toolButtonStyle() == Qt::ToolButtonTextBesideIcon;
    L.check(!leftCollapsed_ && leftBar_->width() == 212 && backText && !QSettings().value("ui/leftCollapsed").toBool() && vp_->width() <= vw0 + 2 && vp_->width() >= vw0 - 2,
            QString("expandir de novo volta a 212 px com os nomes (%1 px; vista %2)").arg(leftBar_->width()).arg(vp_->width()));
    {
      QString title;
      for (QLabel* l : leftBar_->findChildren<QLabel*>("section")) title += l->text() + "|";
      L.check(title.contains("CORTES") && title.contains("MONTAGEM") && title.contains("ANÁLISE"), "expandida: os títulos dos grupos voltam (" + title + ")");
    }
    setTool("select");
    fresh();
  }

  // 15. v2.1.0 — Fatiamento de objeto: fenda fina na mesma peça (mesma camada)
  {
    L.line("== 15. v2.1.0: fatiamento de objeto");
    setTool("select");
    doc_->clear();
    idle();
    const float R = 20, r = 5;
    shapes::Params tp = shapes::defaults(shapes::Kind::Torus);
    tp.kind = shapes::Kind::Torus;
    tp.major = R;
    tp.minor = r;
    tp.vertices = 96;
    tp.rings = 48;
    Mesh ringM = shapes::make(tp);
    const double A = 0.5 * 48 * r * r * std::sin(6.2831853 / 48);  // seção poligonal do tubo
    // camadas: uma peça antes, a argola dentro de uma pasta, cor própria
    int other = doc_->addPart(shapes::make(shapes::defaults(shapes::Kind::Cube)).transformed(glm::translate(mat4(1), vec3(-60, 0, 0))), "Outra");
    (void)other;
    int fd = doc_->createFolder("Argolas");
    int ri = doc_->addPart(ringM, "Argola");
    int ringId = doc_->part(ri)->id;
    doc_->moveInto({{false, ringId}}, fd);
    doc_->setColor(doc_->indexOf(ringId), QColor("#e05a9a"));
    doc_->clearHistory();
    idle();
    auto ringIdx = [&] { return doc_->indexOf(ringId); };
    const double vol0 = doc_->part(ringIdx())->mesh->volume();
    const size_t tri0 = doc_->part(ringIdx())->mesh->triCount();
    const QColor col0 = doc_->part(ringIdx())->color;
    const int idx0 = ringIdx();
    setTool("slice");
    auto* t = static_cast<SliceTool*>(tool_);
    L.check(t && tool_->key() == "slice" && toolBtns_.count("slice"), "ferramenta “Fatiamento de objeto” existe na barra da esquerda (Cortes)");
    {
      // fica logo depois do Contorno
      QWidget* bc = toolBtns_.count("contour") ? toolBtns_["contour"] : nullptr;
      QWidget* bs = toolBtns_.count("slice") ? toolBtns_["slice"] : nullptr;
      L.check(bc && bs && bs->parentWidget() == bc->parentWidget() && bs->y() > bc->y() && bs->y() - bc->y() < bc->height() * 2 + 8,
              "fatiamento aparece logo abaixo do Contorno");
    }
    // laço em volta do tubo (pontos 3D na superfície, como o Contorno usa)
    auto loopAround = [&](int pi, vec3 c, vec3 a1, vec3 a2, int n, float reach) {
      t->clear();
      doc_->ensureCaches(pi);
      t->partId_ = doc_->part(pi)->id;
      t->mesh_ = doc_->part(pi)->mesh;
      t->sc_ = std::make_unique<SurfaceCut>(*t->mesh_);
      for (int i = 0; i < n; ++i) {
        float a = i / float(n) * 6.2831853f;
        vec3 dir = a1 * std::cos(a) + a2 * std::sin(a);
        Hit h;
        if (doc_->part(pi)->bvh->raycast(c + dir * reach, -dir, h, reach)) t->pts_.push_back({h.p, int(h.tri)});
      }
      t->retrace();
      t->closeLoop();
      pump(60);
      return int(t->pts_.size()) == n && t->closed_;
    };
    const float ang = 0.31f;
    const vec3 rd(std::cos(ang), std::sin(ang), 0), tc = vec3(R * std::cos(ang), R * std::sin(ang), r);
    int runs0 = slice::runCount();
    bool okLoop = loopAround(ringIdx(), tc, rd, vec3(0, 0, 1), 16, 9.0f);
    L.check(okLoop && t->outline_.ok, QString("laço fechado em volta do tubo da argola (%1 pontos, faixa %2)").arg(t->pts_.size()).arg(t->outline_.ok ? "ok" : QString::fromStdString(t->outline_.error)));
    // mexer nos parâmetros só atualiza a faixa (nenhuma booleana)
    QElapsedTimer et;
    et.start();
    for (double g : {0.1, 0.2, 0.5, 1.0, 0.3}) { t->gapF_->setValue(g); t->gap_ = float(g); t->paramsChanged(); pump(10); }
    t->sideSeg_->setIndex(1); t->side_ = slice::Side::A; t->paramsChanged();
    t->sideSeg_->setIndex(0); t->side_ = slice::Side::Center; t->paramsChanged();
    L.check(slice::runCount() == runs0 && doc_->part(ringIdx())->mesh->triCount() == tri0 && !t->running(),
            QString("editar o laço e as opções não calcula nada (0 booleanas, %1 ms) — só a faixa na vista").arg(et.elapsed()));
    L.check(t->outline_.ok && t->outline_.sideA.size() > 20 && std::abs(glm::distance(t->outline_.sideA[0], t->outline_.sideB[0]) - 0.3f) < 0.01f,
            QString("a faixa desenhada tem a largura da abertura (%1 mm)").arg(t->outline_.ok ? glm::distance(t->outline_.sideA[0], t->outline_.sideB[0]) : -1.f, 0, 'f', 3));
    // painel
    {
      QString why;
      QWidget* pg = tool_->panel();
      bool found = pg && pg->findChild<QWidget*>("sliceGap") && pg->findChildren<QPushButton*>("slicePreset").size() == 4;
      L.check(found && t->keepT_ && t->keepT_->isChecked() && std::abs(t->gapF_->value() - 0.3) < 1e-6,
              "painel: abertura 0,3 mm, atalhos 0,1/0,2/0,3/0,5, “Manter como um único objeto” ligado");
    }
    vp_->viewFrom(vec3(0.55f, -1, 0.65f), false);
    vp_->frame(false, false);
    vp_->cam.setTargetDist(tc, 70);
    vp_->update();
    vp_->clearToasts();
    shot("fatiar_painel");
    panelScroll_->verticalScrollBar()->setValue(panelScroll_->verticalScrollBar()->maximum());
    shot("fatiar_opcoes");
    panelScroll_->verticalScrollBar()->setValue(0);
    // Fatiar (Enter) — em segundo plano
    {
      QKeyEvent ev(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
      vp_->setFocus();
      t->key(&ev);
    }
    bool wasRunning = t->running() && busy_;
    idle();
    int i1 = ringIdx();
    Report rp = check(*doc_->part(i1)->mesh);
    double removed = vol0 - rp.volume;
    double expect = 0.3 * A;
    L.check(wasRunning, "Fatiar roda em segundo plano (app ocupado, interface livre)");
    L.check(doc_->count() == 2 && i1 == idx0 && rp.watertight && rp.components == 1,
            QString("argola fatiada: continua 1 camada e 1 objeto, estanque (%1 camadas, %2 casca(s))").arg(doc_->count()).arg(rp.components));
    L.check(std::abs(removed - expect) < 0.04 * expect, QString("volume removido ≈ abertura × seção: %1 mm³ (esperado %2)").arg(removed, 0, 'f', 2).arg(expect, 0, 'f', 2));
    L.check(doc_->part(i1)->name == "Argola" && doc_->part(i1)->color == col0 && doc_->part(i1)->folder == fd && doc_->part(i1)->visible && !doc_->part(i1)->locked,
            "nome, cor, pasta, posição e visibilidade da camada mantidos");
    L.check(t->pts_.empty() && t->resultLbl_ && t->resultLbl_->text().contains("mm³") && t->lastParts_ == 1,
            "painel mostra o volume removido e a quantidade de partes: " + (t->resultLbl_ ? QString(t->resultLbl_->text()).remove(QRegularExpression("<[^>]*>")) : QString()));
    shot("fatiar_argola_resultado");
    // desfazer = um passo só
    doc_->undo();
    idle();
    L.check(doc_->count() == 2 && std::abs(doc_->part(ringIdx())->mesh->volume() - vol0) < 1e-3 && doc_->part(ringIdx())->mesh->triCount() == tri0,
            "desfazer (um passo) devolve a argola original");
    doc_->redo();
    idle();
    L.check(std::abs(doc_->part(ringIdx())->mesh->volume() - (vol0 - removed)) < 1e-3, "refazer aplica o fatiamento de novo");
    doc_->undo();
    idle();
    // profundidade limitada: a fenda entra 2 mm e a peça segue inteira por dentro
    loopAround(ringIdx(), tc, rd, vec3(0, 0, 1), 16, 9.0f);
    t->through_ = false;
    t->depth_ = 2.0f;
    t->depthSeg_->setIndex(1);
    t->depthF_->setValue(2.0);
    t->paramsChanged();
    L.check(t->outline_.ok && !t->outline_.inner.empty() && t->depthF_->isEnabled(), "profundidade limitada: a vista mostra o fundo da fenda");
    t->apply();
    idle();
    {
      Report q = check(*doc_->part(ringIdx())->mesh);
      double rem = vol0 - q.volume;
      double rin = r * std::cos(3.14159265 / 48) - 2.0;  // apótema menos a profundidade
      double exp2 = 0.3 * (A - 3.14159265 * rin * rin);
      L.check(q.watertight && q.components == 1 && doc_->count() == 2 && std::abs(rem - exp2) < 0.12 * exp2,
              QString("fenda de 2 mm: estanque, 1 objeto, removido %1 mm³ (≈ %2)").arg(rem, 0, 'f', 2).arg(exp2, 0, 'f', 2));
    }
    doc_->undo();
    idle();
    t->through_ = true;
    t->depthSeg_->setIndex(0);
    t->paramsChanged();
    // estado do laço é da sessão: trocar de ferramenta e voltar não traz o laço de volta
    loopAround(ringIdx(), tc, rd, vec3(0, 0, 1), 16, 9.0f);
    bool hadPts = !t->pts_.empty();
    setTool("contour");
    pump(50);
    setTool("slice");
    pump(50);
    L.check(hadPts && t->pts_.empty() && !t->closed_ && !t->outline_.ok, "trocar de ferramenta descarta o laço (não volta ao reabrir)");
    // o Contorno da 2.0 continua com o laço dele (sem mistura entre as ferramentas)
    L.check(static_cast<ContourTool*>(toolByKey("contour"))->pts_.empty(), "o laço do fatiamento não aparece no Contorno");

    // barra 10×10×60: com a opção ligada fica 1 camada (2 cascas); desligada vira 2 camadas
    {
      shapes::Params bp = shapes::defaults(shapes::Kind::Cube);
      bp.kind = shapes::Kind::Cube;
      bp.size = vec3(10, 10, 60);
      int bi = doc_->addPart(shapes::make(bp).transformed(glm::translate(mat4(1), vec3(60, 0, 0))), "Barra");
      int barId = doc_->part(bi)->id;
      idle();
      auto barLoop = [&] {
        t->clear();
        int pi = doc_->indexOf(barId);
        doc_->ensureCaches(pi);
        t->partId_ = barId;
        t->mesh_ = doc_->part(pi)->mesh;
        t->sc_ = std::make_unique<SurfaceCut>(*t->mesh_);
        const vec3 c(60, 0, 30);
        const vec3 ns[4] = {{0, -1, 0}, {1, 0, 0}, {0, 1, 0}, {-1, 0, 0}};
        for (int f = 0; f < 4; ++f) {
          vec3 n = ns[f], tg = glm::cross(vec3(0, 0, 1), n);
          for (float s : {-3.0f, 3.0f}) {
            Hit h;
            vec3 o = c + n * 12.0f + tg * s;
            if (doc_->part(pi)->bvh->raycast(o, -n, h, 12.0f)) t->pts_.push_back({h.p, int(h.tri)});
          }
        }
        t->retrace();
        t->closeLoop();
        return t->pts_.size() == 8 && t->closed_ && t->outline_.ok;
      };
      int n0 = doc_->count();
      bool b1 = barLoop();
      t->apply();
      idle();
      int bix = doc_->indexOf(barId);
      Report q = check(*doc_->part(bix)->mesh);
      L.check(b1 && doc_->count() == n0 && q.watertight && q.components == 2 && t->lastParts_ == 2 && std::abs(t->lastRemoved_ - 30.0) < 0.6,
              QString("barra cortada de lado a lado, opção ligada: 1 camada com %1 partes, removido %2 mm³ (≈ 30)").arg(q.components).arg(t->lastRemoved_, 0, 'f', 2));
      doc_->undo();
      idle();
      t->keepT_->setChecked(false);
      t->keepSingle_ = false;
      bool b2 = barLoop();
      t->apply();
      idle();
      L.check(b2 && doc_->count() == n0 + 1 && allSolid(), QString("opção desligada: as partes viram camadas separadas (%1 → %2 camadas), todas estanques").arg(n0).arg(doc_->count()));
      doc_->undo();
      idle();
      L.check(doc_->count() == n0, "desfazer junta as camadas de novo (um passo)");
      t->keepT_->setChecked(true);
      t->keepSingle_ = true;
      // erro claro sem alterar a peça: laço que cruza a si mesmo (visto de frente)
      t->clear();
      int pi = doc_->indexOf(barId);
      t->partId_ = barId;
      t->mesh_ = doc_->part(pi)->mesh;
      t->sc_ = std::make_unique<SurfaceCut>(*t->mesh_);
      auto onFace = [&](vec3 o, vec3 d) { Hit h; if (doc_->part(pi)->bvh->raycast(o, d, h, 20.f)) t->pts_.push_back({h.p, int(h.tri)}); };
      onFace({56, -12, 20}, {0, 1, 0});
      onFace({64, -12, 40}, {0, 1, 0});
      onFace({64, -12, 25}, {0, 1, 0});
      onFace({56, -12, 38}, {0, 1, 0});
      t->retrace();
      t->closeLoop();
      size_t triB = doc_->part(pi)->mesh->triCount();
      int rc = slice::runCount();
      t->apply();
      idle();
      L.check(!t->outline_.ok && QString::fromStdString(t->outline_.error).contains("cruza") && doc_->part(pi)->mesh->triCount() == triB && slice::runCount() == rc,
              "laço com dobra: aviso claro em português e a peça não é alterada (" + QString::fromStdString(t->outline_.error).left(60) + "…)");
      t->clear();
      doc_->removePart(doc_->indexOf(barId));
    }
    // peça aberta: erro claro, nada muda
    {
      Mesh open = ringM;
      open.F.resize(open.F.size() - 3 * 40);  // tira alguns triângulos: deixa de ser fechada
      int oi = doc_->addPart(open.transformed(glm::translate(mat4(1), vec3(0, 70, 0))), "Aberta");
      int oid = doc_->part(oi)->id;
      idle();
      vec3 tc2 = tc + vec3(0, 70, 0);
      loopAround(doc_->indexOf(oid), tc2, rd, vec3(0, 0, 1), 16, 9.0f);
      size_t trB = doc_->part(doc_->indexOf(oid))->mesh->triCount();
      t->apply();
      idle();
      L.check(doc_->part(doc_->indexOf(oid))->mesh->triCount() == trB && t->resultLbl_->text().contains("fechada"),
              "peça aberta: avisa que precisa estar fechada e não altera nada");
      t->clear();
      doc_->removePart(doc_->indexOf(oid));
      idle();
    }
    // malha densa (~1M triângulos): cancelar libera na hora; e fatiar de verdade com a interface respondendo
    {
      shapes::Params dp = tp;
      dp.vertices = 128;
      dp.rings = 64;
      Mesh big = subdivide(subdivide(subdivide(shapes::make(dp), false), false), false);  // 16384 × 64 = 1.048.576 tri
      int gi = doc_->addPart(big.transformed(glm::translate(mat4(1), vec3(0, -70, 0))), "Argola densa");
      int gid = doc_->part(gi)->id;
      idle();
      size_t trB = doc_->part(doc_->indexOf(gid))->mesh->triCount();
      vec3 tc3 = tc + vec3(0, -70, 0);
      bool lp = loopAround(doc_->indexOf(gid), tc3, rd, vec3(0, 0, 1), 16, 9.0f);
      t->apply();
      pump(30);
      bool run1 = t->running();
      QElapsedTimer ct;
      ct.start();
      t->cancelJob();
      qint64 cms = ct.elapsed();
      L.check(lp && run1 && !t->running() && !busy_ && cms < 100, QString("malha de %1 tri: Cancelar libera a interface na hora (%2 ms)").arg(trB).arg(cms));
      pump(4000);
      L.check(doc_->part(doc_->indexOf(gid))->mesh->triCount() == trB, "depois de cancelar, o resultado é descartado e a peça fica igual");
      lp = loopAround(doc_->indexOf(gid), tc3, rd, vec3(0, 0, 1), 16, 9.0f);
      QElapsedTimer ft;
      ft.start();
      t->apply();
      int frames = 0, maxGap = 0;
      QElapsedTimer gap;
      gap.start();
      while (t->running() && ft.elapsed() < 120000) {
        pump(15);
        ++frames;
        maxGap = std::max<int>(maxGap, int(gap.restart()));
      }
      Report q = check(*doc_->part(doc_->indexOf(gid))->mesh);
      L.check(lp && q.watertight && q.components == 1, QString("argola densa (%1 tri) fatiada em %2 s, estanque, 1 objeto").arg(trB).arg(ft.elapsed() / 1000.0, 0, 'f', 1));
      L.check(maxGap < 1500, QString("a interface continua respondendo durante o cálculo (maior espera %1 ms)").arg(maxGap));
      doc_->removePart(doc_->indexOf(gid));
      idle();
    }
    // imagens: argola antes / depois (abertura de 1 mm para aparecer bem na tela)
    {
      setTool("select");
      doc_->clear();
      doc_->addPart(ringM, "Argola");
      idle();
      vp_->viewFrom(vec3(0.75f, -1, 0.8f), false);
      vp_->frame(false, false);
      vp_->cam.setTargetDist(tc, 55);
      setTool("slice");
      loopAround(0, tc, rd, vec3(0, 0, 1), 16, 9.0f);
      t->gap_ = 1.0f;
      t->gapF_->setValue(1.0);
      t->paramsChanged();
      vp_->clearToasts();
      shot("fatiar_argola_antes");
      vp_->clearToasts();
      t->apply();
      idle();
      vp_->update();
      shot("fatiar_argola_depois");
      Report q = check(*doc_->part(0)->mesh);
      L.check(doc_->count() == 1 && q.watertight && q.components == 1, "argola com abertura de 1 mm: 1 objeto, estanque");
      t->gap_ = 0.3f;
      t->gapF_->setValue(0.3);
    }
    setTool("select");
  }

  // 11. desempenho de desenho com malha grande
  {
    fresh();
    Mesh big = subdivide(subdivide(*doc_->part(0)->mesh, true), true);
    size_t nt = big.triCount();
    doc_->begin("teste");
    doc_->setMesh(0, std::move(big));
    idle();
    vp_->repaint();
    QElapsedTimer t;
    t.start();
    for (int k = 0; k < 20; ++k) {
      vp_->cam.yaw += 2;
      (void)vp_->grabFrame();
    }
    double ms = t.elapsed() / 20.0;
    L.line(QString("  desenho de %1 triângulos: %2 ms/quadro (inclui leitura da imagem; renderizador por software llvmpipe neste teste)").arg(nt).arg(ms, 0, 'f', 1));
    shot("malha_grande");
  }

  L.line(QString("tempo total: %1 s — falhas: %2").arg(total.elapsed() / 1000.0, 0, 'f', 1).arg(L.fails));
  return L.fails == 0;
}
