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
#include <QListWidget>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif
#include <ctime>
#include <QThreadPool>
#include <QMessageBox>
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
  // v1.6: a prévia é manual — os testes antigos pedem a prévia (como o botão Prévia) quando ela está desatualizada
  auto kickPrev = [&](ContourTool* t) {
    if (!t || busy_ || t->computing_ || t->prevGen_ == t->gen_ || (t->debounce_ && t->debounce_->isActive())) return;
    bool any = false;
    for (auto& c : t->states()) any |= c.visible && ContourTool::ready(c);
    if (any) t->requestPreview();
    else {  // nada pronto: sem prévia (como na 1.5)
      t->prevGen_ = t->gen_;
      t->many_.reset();
      t->prev_.reset();
      t->gpuHas_ = false;
    }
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
    L.check(hw && hw->isVisible() && hw->sectionCount() >= 31, QString("ajuda aberta com %1 seções").arg(hw ? hw->sectionCount() : 0));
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

  // 14. v1.3.0 — contorno/linha com prévia editável (caminho pela superfície, bojo, molde, profundidade, linha, dicas)
  {
    L.line("== v1.3.0: contorno com prévia editável");
    auto key = [&](int k, Qt::KeyboardModifiers m = Qt::NoModifier) {
      QKeyEvent ev(QEvent::KeyPress, k, m);
      QApplication::sendEvent(vp_, &ev);
      pump(30);
    };
    ContourTool* t = nullptr;
    auto waitPrev = [&] {
      QElapsedTimer w;
      w.start();
      do { pump(30); if (t->previewActive()) kickPrev(t); }
      while (t->previewActive() && (t->computing_ || (t->debounce_ && t->debounce_->isActive()) || t->prevGen_ != t->gen_ || !t->prev_) &&
             w.elapsed() < 60000);
      pump(250);
      return t->prev_ && t->prevGen_ == t->gen_;
    };
    auto setDirect = [&](const std::vector<vec3>& origins, const std::vector<vec3>& dirs, float maxd) {
      t->clear();
      t->partId_ = doc_->part(0)->id;
      t->mesh_ = doc_->part(0)->mesh;
      for (size_t i = 0; i < origins.size(); ++i) {
        Hit h;
        if (doc_->part(0)->bvh->raycast(origins[i], dirs[i], h, maxd)) t->pts_.push_back({h.p, int(h.tri)});
      }
      t->retrace();
    };
    auto surf = [&](vec3 p) {  // ponto da frente da peça (raio +Y) — clicar nele independe da perspectiva
      Hit h;
      if (doc_->count() && doc_->part(0)->bvh && doc_->part(0)->bvh->raycast(p, vec3(0, 1, 0), h)) return h.p;
      return p;
    };
    vec3 c(22, 0, 82);
    vec3 axis = vec3(glm::rotate(mat4(1), glm::radians(145.0f), vec3(0, 1, 0)) * glm::vec4(0, 0, 1, 0));
    vec3 u = glm::normalize(glm::cross(axis, vec3(0, 1, 0))), v = glm::cross(axis, u);
    // a) laço irregular com cantos agudos em volta do braço (falhava no corte antigo)
    fresh();
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    doc_->ensureCaches(0);
    {
      std::vector<vec3> O, D;
      for (int i = 0; i < 8; ++i) {
        float a = i / 8.0f * 6.2831853f;
        vec3 dir = u * std::cos(a) + v * std::sin(a), cc = c + axis * (8.0f + (i % 2 ? 9.0f : -7.0f));
        O.push_back(cc + dir * 12.0f);
        D.push_back(-dir);
      }
      setDirect(O, D, 12.0f);
    }
    L.check(t->pts_.size() == 8, QString("zigue-zague no braço: %1 pontos").arg(t->pts_.size()));
    {
      std::vector<vec3> P;
      for (auto& q : t->pts_) P.push_back(q.p);
      auto old = surfaceLoopCut(*doc_->part(0)->mesh, P);
      L.check(!old.ok, "caminho reto (antigo) não corta este laço: " + QString::fromStdString(old.error));
    }
    t->closeLoop();
    bool got = waitPrev();
    L.check(got && t->prev_->ok && t->prev_->pieceSolid && t->prev_->restSolid,
            "prévia do laço agudo pela superfície: recorte e resto fechados " + (got && !t->prev_->ok ? QString::fromStdString(t->prev_->error) : QString()));
    L.check(t->gpuHas_ || (pump(200), t->gpuHas_), "prévia desenhada (resto + recorte laranja + superfície de corte)");
    vp_->viewFrom(vec3(1, -1, 0.4f), false);
    vp_->cam.setTargetDist(c + axis * 8.0f, 95);
    idle(150);
    double flatVol = got && t->prev_->ok ? t->prev_->piece.volume() : 0;
    shot("v13_previa_laco_agudo");
    // b) bojo (tampa abaulada)
    t->bulge_->setValue(45, false);
    got = waitPrev();
    L.check(t->prm_.cap == loopcut::Cap::Dome && got && t->prev_->ok && std::abs(t->prev_->piece.volume() - flatVol) > 1.0,
            QString("bojo +45%: tampa abaulada muda o recorte (%1 → %2 mm³)").arg(flatVol, 0, 'f', 0).arg(got ? t->prev_->piece.volume() : 0, 0, 'f', 0));
    shot("v13_bojo");
    t->bulge_->setValue(0, false);
    t->capSeg_->setIndex(0, false);
    // c) molde: alças arrastáveis
    t->pathSeg_->setIndex(2, false);
    got = waitPrev();
    L.check(got && t->prev_->ok, "molde (curva suave) corta");
    vec3 hw;
    bool hasH = t->handlePos(3, hw);
    QPointF hs = proj(hw), ps = proj(t->pts_[1].p);
    L.check(hasH, "alças do molde visíveis");
    if (hasH) {
      QPointF to = hs + (hs - ps) * 0.8;
      mouse(vp_, QEvent::MouseMove, hs, Qt::NoButton, Qt::NoButton);
      mouse(vp_, QEvent::MouseButtonPress, hs, Qt::LeftButton, Qt::LeftButton);
      for (int k = 1; k <= 6; ++k) mouse(vp_, QEvent::MouseMove, hs + (to - hs) * (k / 6.0), Qt::NoButton, Qt::LeftButton);
      mouse(vp_, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
      got = waitPrev();
      L.check(t->pts_[1].custom && got && t->prev_->ok, "arrastar alça edita a curva e a prévia acompanha");
    }
    shot("v13_molde_alcas");
    bool cust = t->pts_[1].custom;
    bool u1 = t->localUndo(false);
    bool afterUndo = t->pts_[1].custom;
    bool r1 = t->localUndo(true);
    L.check(cust && u1 && !afterUndo && r1 && t->pts_[1].custom, "desfazer/refazer dentro da sessão do contorno");
    // d) Enter aplica exatamente a prévia
    got = waitPrev();
    double pv = got && t->prev_->ok ? t->prev_->piece.volume() : -1, rv = got && t->prev_->ok ? t->prev_->rest.volume() : -1;
    key(Qt::Key_Return);
    idle();
    bool same = false;
    if (doc_->count() == 2) {
      double a = doc_->part(0)->mesh->volume(), b = doc_->part(1)->mesh->volume();
      same = (std::abs(a - rv) < 1e-3 && std::abs(b - pv) < 1e-3) || (std::abs(a - pv) < 1e-3 && std::abs(b - rv) < 1e-3);
    }
    L.check(doc_->count() == 2 && allSolid() && same, "Recortar (Enter) aplica exatamente a prévia; peças estanques");
    doc_->undo();
    idle();
    L.check(doc_->count() == 1, "desfazer volta a peça inteira");

    t->pathSeg_->setIndex(1, false);
    // e) estrela no peito clicada, até profundidade, inverter lado, folga
    fresh();
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    vp_->viewFrom(vec3(0, -1, 0), false);
    vp_->cam.setTargetDist(vec3(0, -40, 72), 90);  // perto do peito: pontos bem separados na tela
    idle(200);
    doc_->ensureCaches(0);
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f, r = i % 2 ? 3.0f : 8.5f;
      click(vp_, proj(surf(vec3(r * std::cos(a), -60, 72 + r * std::sin(a)))));
    }
    click(vp_, proj(surf(vec3(8.5f, -60, 72))));
    L.check(t->closed_ && t->pts_.size() == 12, QString("estrela clicada e fechada (%1 pontos)").arg(t->pts_.size()));
    got = waitPrev();
    L.check(got && t->prev_->ok, "estrela aguda: prévia ok");
    // duplo clique no traço insere 1 ponto (desfazer na sessão remove); duplo clique no ponto alterna canto
    size_t n0 = t->pts_.size();
    QPointF mid;
    bool found = false;
    for (auto& sg : t->segs_) {
      if (sg.size() < 3) continue;
      QPointF s = proj(sg[sg.size() / 2]);
      if (t->pointAt(s) < 0 && t->segmentAt(s, nullptr) >= 0) { mid = s; found = true; break; }
    }
    if (found) {
      click(vp_, mid);
      mouse(vp_, QEvent::MouseButtonDblClick, mid, Qt::LeftButton, Qt::LeftButton);
      mouse(vp_, QEvent::MouseButtonRelease, mid, Qt::LeftButton, Qt::NoButton);
    }
    L.check(found && t->pts_.size() == n0 + 1, QString("duplo clique no traço insere um ponto (%1 → %2)").arg(n0).arg(t->pts_.size()));
    t->localUndo(false);
    got = waitPrev();
    L.check(t->pts_.size() == n0, "Ctrl+Z da sessão remove o ponto inserido");
    t->depthSeg_->setIndex(2, false);
    t->depth_->setValue(5, false);
    got = waitPrev();
    double dv = got && t->prev_->ok ? t->prev_->piece.volume() : 0;
    L.check(got && t->prev_->ok && t->prev_->pieceSolid && t->prev_->restSolid, "até profundidade 5 mm: rebaixo fechado");
    vp_->viewFrom(vec3(0.5f, -1, 0.3f), false);
    shot("v13_profundidade");
    key(Qt::Key_I);
    got = waitPrev();
    L.check(got && t->prev_->ok && std::abs(t->prev_->rest.volume() - dv) < 1e-2, "inverter lado (I) troca recorte e resto");
    key(Qt::Key_I);
    t->kerf_->setValue(0.3, false);
    got = waitPrev();
    L.check(got && t->prev_->ok && t->prev_->piece.volume() < dv, "folga 0.3 mm entre as partes");
    t->kerf_->setValue(0, false);
    t->keepSeg_->setIndex(1, false);
    got = waitPrev();
    t->apply();
    idle();
    L.check(doc_->count() == 1 && allSolid() && std::abs(doc_->part(0)->mesh->volume() - dv) < 1e-2, "manter só o recorte");
    t->keepSeg_->setIndex(0, false);
    t->depthSeg_->setIndex(0, false);

    // f) linha aberta = faca curva (Shift+Enter)
    fresh();
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(200);
    doc_->ensureCaches(0);
    vp_->cam.setTargetDist(vec3(0, -40, 60), 130);
    idle(150);
    for (int i = 0; i < 5; ++i) click(vp_, proj(surf(vec3(-8 + i * 4, -60, 58 + (i % 2) * 4))));
    L.check(t->pts_.size() == 5, QString("linha com %1 pontos").arg(t->pts_.size()));
    key(Qt::Key_Return, Qt::ShiftModifier);
    L.check(t->lineDone_ && t->prm_.mode == loopcut::Mode::Through, "Shift+Enter termina a linha (modo atravessar)");
    got = waitPrev();
    L.check(got && t->prev_->ok && t->prev_->pieceSolid && t->prev_->restSolid, "linha: prévia da faca curva com as duas partes fechadas");
    vp_->viewFrom(vec3(0.6f, -1, 0.25f), false);
    shot("v13_linha_faca");
    t->apply();
    idle();
    L.check(doc_->count() == 2 && allSolid(), "linha corta a peça em duas, estanques");

    // g) laço que se cruza: aviso + dica; desembaraçar resolve
    fresh();
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    doc_->ensureCaches(0);
    {
      std::vector<vec3> O, D;
      for (int i = 0; i < 12; ++i) {
        float a = i / 12.0f * 6.2831853f;
        O.push_back(vec3(10 * std::sin(a), -60, 72 + 6 * std::sin(2 * a)));
        D.push_back(vec3(0, 1, 0));
      }
      setDirect(O, D, 1e9f);
    }
    t->untangle_->setChecked(false);
    t->closeLoop();
    got = waitPrev();
    L.check(got && !t->prev_->ok && !t->path_.badSegs.empty() && t->diag_->text().contains("Dica:"), "laço cruzado: trecho em vermelho + motivo e sugestão");
    vp_->viewFrom(vec3(0, -1, 0.1f), false);
    vp_->frame(false, false);
    mouse(vp_, QEvent::MouseMove, proj(vec3(0, -60, 72)), Qt::NoButton, Qt::NoButton);
    shot("v13_erro_dica");
    t->untangle_->setChecked(true);
    got = waitPrev();
    L.check(got && t->prev_->ok, "desembaraçar automaticamente resolve o cruzamento");
    // h) salvar/abrir contorno, espelhar
    QString cf = dir + "/contorno_v13.json";
    size_t np = t->pts_.size();
    bool sv = t->saveTo(cf);
    t->clear();
    doc_->select(0);
    bool ld = t->loadFrom(cf);
    L.check(sv && ld && t->pts_.size() == np && t->closed_, "salvar e abrir contorno (.json)");
    QFile::remove(cf);
    {
      std::vector<vec3> O, D;
      for (int i = 0; i < 12; ++i) {
        float a = i / 12.0f * 6.2831853f;
        vec3 dir = u * std::cos(a) + v * std::sin(a);
        O.push_back(c + axis * 8.0f + dir * 9.0f);
        D.push_back(-dir);
      }
      setDirect(O, D, 9.0f);
    }
    t->closeLoop();
    t->mirror(0);
    bool left = !t->pts_.empty() && t->pts_[0].p.x < -10;
    got = waitPrev();
    L.check(left && got && t->prev_->ok, "espelhar em X leva o contorno para o outro braço e corta");
    int pi = t->pointAt(proj(t->pts_[0].p));
    if (pi >= 0) {
      QPointF s = proj(t->pts_[pi].p);
      click(vp_, s);
      mouse(vp_, QEvent::MouseButtonDblClick, s, Qt::LeftButton, Qt::LeftButton);
      mouse(vp_, QEvent::MouseButtonRelease, s, Qt::LeftButton, Qt::NoButton);
    }
    L.check(pi >= 0 && t->pts_[pi].corner, "duplo clique no ponto vira canto vivo");
    // j) encaixe em vértices
    t->clear();
    vp_->viewFrom(vec3(0, -1, 0), false);
    idle(150);
    t->snapT_->setChecked(true);
    click(vp_, proj(surf(vec3(3, -60, 70))));
    bool onVert = false;
    if (!t->pts_.empty()) {
      const Mesh& M = *doc_->part(0)->mesh;
      int tri = t->pts_[0].tri;
      for (int k = 0; k < 3 && tri >= 0; ++k) onVert |= glm::distance(M.V[M.F[3 * tri + k]], t->pts_[0].p) < 1e-4f;
      if (!onVert && tri >= 0)
        for (int k = 0; k < 3; ++k) {
          vec3 a = M.V[M.F[3 * tri + k]], b = M.V[M.F[3 * tri + (k + 1) % 3]];
          vec3 q = t->pts_[0].p;
          onVert |= glm::length(glm::cross(b - a, q - a)) / std::max(1e-9f, glm::length(b - a)) < 1e-3f;
        }
    }
    L.check(onVert, "encaixe: ponto cai num vértice ou aresta da malha");
    t->snapT_->setChecked(false);
    t->clear();
  }

  // 15. v1.4.0 — vários contornos (cada um com seus ajustes; isolamento ao fechar; recortar todos/selecionado)
  {
    L.line("== v1.4.0: vários contornos");
    auto key = [&](int k, Qt::KeyboardModifiers m = Qt::NoModifier) {
      QKeyEvent ev(QEvent::KeyPress, k, m);
      QApplication::sendEvent(vp_, &ev);
      pump(30);
    };
    ContourTool* t = nullptr;
    auto waitMany = [&] {
      QElapsedTimer w;
      w.start();
      do { pump(30); kickPrev(t); }
      while ((t->computing_ || (t->debounce_ && t->debounce_->isActive()) || t->prevGen_ != t->gen_) && w.elapsed() < 90000);
      pump(250);
      return t->many_ && t->prevGen_ == t->gen_;
    };
    auto allOk = [&] {
      if (!t->many_) return false;
      for (auto& r : t->many_->per)
        if (!r.ok) return false;
      return !t->many_->per.empty();
    };
    auto surf = [&](vec3 p) {
      Hit h;
      if (doc_->count() && doc_->part(0)->bvh && doc_->part(0)->bvh->raycast(p, vec3(0, 1, 0), h)) return h.p;
      return p;
    };
    auto hexPt = [&](float cx, float cz, float r, float i) {
      float a = i / 6.0f * 6.2831853f;
      return surf(vec3(cx + r * std::cos(a), -60, cz + r * std::sin(a)));
    };
    vec3 c(22, 0, 82);
    vec3 axis = vec3(glm::rotate(mat4(1), glm::radians(145.0f), vec3(0, 1, 0)) * glm::vec4(0, 0, 1, 0));
    vec3 u = glm::normalize(glm::cross(axis, vec3(0, 1, 0))), v = glm::cross(axis, u);
    fresh();
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    doc_->ensureCaches(0);
    double vol0 = doc_->part(0)->mesh->volume();
    vp_->viewFrom(vec3(0, -1, 0), false);
    vp_->cam.setTargetDist(vec3(0, -40, 72), 90);
    idle(200);
    t->prm_ = loopcut::Params();  // ajustes padrão (a seção anterior deixou "Atravessar")
    t->syncPanel();
    const float ax = -5.5f, bx = 5.5f, cz = 72, hr = 3.5f;
    // a) contorno 1: hexágono à esquerda do peito, fechado no 1º ponto
    for (int i = 0; i < 6; ++i) click(vp_, proj(hexPt(ax, cz, hr, i)));
    click(vp_, proj(hexPt(ax, cz, hr, 0)));
    L.check(t->closed_ && t->pts_.size() == 6 && t->contourCount() == 1, QString("contorno 1 fechado (%1 pontos)").arg(t->pts_.size()));
    std::vector<vec3> c1;
    for (auto& q : t->pts_) c1.push_back(q.p);
    // b) clicar na peça fora do contorno pronto começa o contorno 2 (sem perder o 1)
    click(vp_, proj(hexPt(bx, cz, hr, 0)));
    L.check(t->contourCount() == 2 && t->current() == 1 && t->pts_.size() == 1 && t->cs_[0].closed && t->cs_[0].pts.size() == 6,
            "clicar fora do contorno pronto começa o Contorno 2 e mantém o Contorno 1");
    click(vp_, proj(hexPt(bx, cz, hr, 1)));
    click(vp_, proj(hexPt(bx, cz, hr, 2)));
    // c) ISOLAMENTO: clicar exatamente sobre o 1º ponto (e o traço) do Contorno 1 só adiciona pontos ao Contorno 2
    click(vp_, proj(c1[0]));
    bool iso1 = t->current() == 1 && t->pts_.size() == 4 && !t->closed_ && t->cs_[0].pts.size() == 6 && t->cs_[0].closed;
    QPointF mid1 = proj(glm::mix(c1[2], c1[3], 0.5f));
    click(vp_, mid1);
    bool iso2 = t->current() == 1 && t->pts_.size() == 5 && !t->closed_ && t->cs_[0].pts.size() == 6;
    bool same1 = true;
    for (size_t i = 0; i < 6; ++i) same1 &= glm::distance(t->cs_[0].pts[i].p, c1[i]) < 1e-5f;
    L.check(iso1 && iso2 && same1, "isolamento: clique no 1º ponto/traço do Contorno 1 vira ponto do Contorno 2; o 1 não muda nem fecha o 2");
    key(Qt::Key_Backspace);
    key(Qt::Key_Backspace);
    for (int i = 3; i < 6; ++i) click(vp_, proj(hexPt(bx, cz, hr, i)));
    L.check(!t->closed_ && t->pts_.size() == 6, "Contorno 2 segue aberto com 6 pontos");
    click(vp_, proj(c1[0]));  // de novo no 1º ponto do Contorno 1: não fecha o 2
    bool notClosedByOther = !t->closed_ && t->pts_.size() == 7;
    key(Qt::Key_Backspace);
    click(vp_, proj(hexPt(bx, cz, hr, 0)));  // o próprio 1º ponto fecha
    L.check(notClosedByOther && t->closed_ && t->pts_.size() == 6 && t->cs_[0].pts.size() == 6,
            "Contorno 2 fecha só no próprio 1º ponto (o 1º ponto do Contorno 1 não fecha o 2)");
    // d) laço livre também isolado: soltar sobre o 1º ponto do Contorno 1 não fecha o contorno novo
    t->modeSeg_->setIndex(1, false);
    {
      std::vector<QPointF> path;
      vec3 a(0, -60, 62), b(c1[0].x, -60, c1[0].z);
      for (int k = 0; k <= 24; ++k) path.push_back(proj(surf(glm::mix(a, b, k / 24.0f) + vec3(std::sin(k * 0.4f) * 2.5f, 0, 0))));
      path.push_back(proj(c1[0]));
      stroke(vp_, path);
      L.line(QString("  laço: %1 pontos de mouse, %2 pontos no contorno").arg(path.size()).arg(t->pts_.size()));
    }
    pump(100);
    L.check(t->contourCount() == 3 && t->current() == 2 && !t->closed_ && t->pts_.size() >= 3 && t->cs_[0].pts.size() == 6 && t->cs_[0].closed,
            QString("laço livre do Contorno 3 não fecha no ponto de outro contorno (%1 pontos)").arg(t->pts_.size()));
    key(Qt::Key_Escape);
    L.check(t->contourCount() == 2 && t->cs_[1].closed, "Esc exclui só o contorno selecionado (ficam 2)");
    t->modeSeg_->setIndex(0, false);
    // e) ajustes próprios por contorno: 1 = profundidade 4 mm, 2 = tampa abaulada
    t->list_->setCurrentRow(0);
    pump(50);
    L.check(t->current() == 0, "selecionar Contorno 1 na lista");
    t->depthSeg_->setIndex(2, false);
    t->depth_->setValue(4, false);
    t->list_->setCurrentRow(1);
    pump(50);
    bool own = t->current() == 1 && t->prm_.mode == loopcut::Mode::Surface && t->cs_[0].prm.mode == loopcut::Mode::Depth;
    t->capSeg_->setIndex(1, false);
    t->bulge_->setValue(40, false);
    L.check(own && t->depthSeg_->index() == 0 && t->cs_[0].prm.cap == loopcut::Cap::Flat,
            QString("cada contorno guarda os próprios ajustes (o painel edita o selecionado) [cur %1 modo %2/%3 seg %4 tampa1 %5]")
                .arg(t->current()).arg(int(t->prm_.mode)).arg(int(t->cs_[0].prm.mode)).arg(t->depthSeg_->index()).arg(int(t->cs_[0].prm.cap)));
    // f) clicar num contorno na peça seleciona
    click(vp_, proj(c1[1]));
    L.check(t->current() == 0 && t->depthSeg_->index() == 2, "clicar no Contorno 1 na peça o seleciona (painel mostra os ajustes dele)");
    // g) contorno 3 em outra área (braço direito), com Shift+N
    key(Qt::Key_N, Qt::ShiftModifier);
    L.check(t->contourCount() == 3 && t->current() == 2 && t->pts_.empty(), "Shift+N começa o Contorno 3");
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a);
      Hit h;
      if (doc_->part(0)->bvh->raycast(c + axis * 8.0f + dir * 9.0f, -dir, h, 9.0f)) t->pts_.push_back({h.p, int(h.tri)});
    }
    t->closeLoop();
    t->depthSeg_->setIndex(0, false);
    t->capSeg_->setIndex(0, false);
    t->renameContour(2, "Braço direito");
    bool got = waitMany();
    L.check(got && t->many_->per.size() == 3 && allOk(), "prévia dos 3 contornos juntos: todos ok " + (got ? QString::fromStdString(t->many_->error) : QString()));
    L.check(t->nameOf(2) == "Braço direito" && t->list_->item(2)->text() == "Braço direito", "renomear contorno");
    L.check(t->gpuHas_ && t->pieceN_ == 3 && t->pieceCol_[0] != t->pieceCol_[1] && t->pieceCol_[1] != t->pieceCol_[2], "cada recorte na cor do seu contorno");
    bool noOv = true;
    for (auto& o : t->many_->overlap) noOv &= o.empty();
    L.check(noOv && t->diag_->text().contains("Todos os contornos"), "diagnóstico por contorno, sem sobreposição");
    vp_->viewFrom(vec3(0.35f, -1, 0.25f), false);
    vp_->cam.setTargetDist(vec3(10, -20, 76), 120);
    idle(200);
    shot("v14_tres_contornos");
    {  // painel da direita (lista de contornos + diagnóstico por contorno)
      QWidget* w = t->list_;
      while (w->parentWidget() && !qobject_cast<QScrollArea*>(w->parentWidget()->parentWidget())) w = w->parentWidget();
      pump(150);
      QString fn = QString("%1/%2_v14_painel_contornos.png").arg(dir).arg(++shotN, 2, 10, QChar('0'));
      w->grab().save(fn);
      L.line("captura: " + QFileInfo(fn).fileName());
    }
    // h) duplicar espelhado, excluir, desfazer/refazer na sessão, mostrar/ocultar
    t->duplicateActive(true);
    bool dup = t->contourCount() == 4 && t->current() == 3 && !t->pts_.empty() && t->pts_[0].p.x < -10;
    t->removeActive();
    bool del = t->contourCount() == 3;
    t->localUndo(false);
    bool und = t->contourCount() == 4;
    t->localUndo(true);
    L.check(dup && del && und && t->contourCount() == 3, "duplicar espelhado, excluir e desfazer/refazer com vários contornos");
    t->setContourVisible(1, false);
    got = waitMany();
    L.check(got && t->many_->per.size() == 2 && t->list_->item(1)->checkState() == Qt::Unchecked, "ocultar contorno tira ele da prévia e do recorte");
    t->list_->item(1)->setCheckState(Qt::Checked);
    got = waitMany();
    L.check(got && t->many_->per.size() == 3 && allOk(), "mostrar de novo (pela lista)");
    // i) salvar/abrir os 3 contornos (.json versão 2)
    QString cf = dir + "/contornos_v14.json";
    bool sv = t->saveTo(cf);
    // j) recortar todos (Enter): um único passo de desfazer
    t->selectContour(0);
    key(Qt::Key_Return);
    idle();
    double vs = 0;
    for (auto& p : doc_->parts()) vs += p.mesh->volume();
    L.check(doc_->count() == 4 && allSolid() && std::abs(vs - vol0) < vol0 * 5e-3,
            QString("Recortar todos: resto + 3 recortes, peças fechadas, volume conservado (%1 peças)").arg(doc_->count()));
    bool names = doc_->count() == 4 && doc_->part(3)->name.contains("Braço direito");
    L.check(names, "peças nomeadas pelo contorno");
    shot("v14_recortado_todos");
    doc_->undo();
    idle();
    L.check(doc_->count() == 1, "um Ctrl+Z desfaz o recorte dos 3 contornos");
    // k) abrir de novo e recortar só o selecionado; os outros passam para a peça que fica
    doc_->select(0);
    bool ld = t->loadFrom(cf);
    QFile::remove(cf);
    L.check(sv && ld && t->contourCount() == 3 && t->nameOf(2) == "Braço direito" && t->cs_[0].prm.mode == loopcut::Mode::Depth &&
                t->cs_[1].prm.cap == loopcut::Cap::Dome,
            "salvar e abrir vários contornos (.json v2) com nomes e ajustes");
    got = waitMany();
    t->selectContour(1);
    t->applySelected();
    idle();
    pump(200);
    L.check(doc_->count() == 2 && t->contourCount() == 2 && t->nameOf(0) == "Contorno 1" && t->nameOf(1) == "Braço direito" &&
                t->partId_ == doc_->part(0)->id,
            QString("Recortar só o selecionado: 2 peças; os outros %1 contornos continuam na peça").arg(t->contourCount()));
    got = waitMany();
    L.check(got && t->many_->per.size() == 2 && allOk(), "contornos restantes seguem prontos na peça nova");
    shot("v14_restantes");
    key(Qt::Key_Return);
    idle();
    L.check(doc_->count() == 4 && allSolid(), "depois recorta os restantes: 4 peças fechadas");
    doc_->undo();
    idle();
    doc_->undo();
    idle();
    L.check(doc_->count() == 1, "desfazer volta a peça inteira");
    // l) sobreposição: avisa no contorno e recorta em sequência
    t->clear();
    vp_->viewFrom(vec3(0, -1, 0), false);
    vp_->cam.setTargetDist(vec3(0, -40, 72), 90);
    idle(200);
    for (int i = 0; i < 6; ++i) click(vp_, proj(hexPt(-2.5f, cz, 4.5f, i)));
    click(vp_, proj(hexPt(-2.5f, cz, 4.5f, 0)));
    t->newContour();
    for (int i = 0; i < 6; ++i) click(vp_, proj(hexPt(2.5f, cz, 4.5f, i + 0.5f)));
    click(vp_, proj(hexPt(2.5f, cz, 4.5f, 0.5f)));
    got = waitMany();
    bool ov = got && t->many_->overlap.size() == 2 && !t->many_->overlap[1].empty();
    L.check(ov && t->diag_->text().contains("sobrep") && t->contourCount() == 2 && t->closed_,
            "contornos sobrepostos: aviso no diagnóstico do contorno");
    shot("v14_sobreposicao");
    L.check(got && (t->many_->ok || !t->many_->error.empty()), "sobreposição: recorte em sequência ou motivo claro");
    // m) aplicar os mesmos ajustes a todos
    t->depthSeg_->setIndex(1, false);
    t->applyToAll();
    L.check(t->cs_[0].prm.mode == loopcut::Mode::Through && t->cs_[1].prm.mode == loopcut::Mode::Through, "aplicar estes ajustes a todos");
    t->clear();
    L.check(t->contourCount() == 1 && t->pts_.empty(), "descartar tudo volta a um contorno vazio");
  }

  // 16. v1.5.0 — painel da direita redimensionável (sem estouro com vários contornos) + Fenda (recorte sem separar)
  {
    L.line("== v1.5.0: painel redimensionável e fenda");
    auto key = [&](int k, Qt::KeyboardModifiers m = Qt::NoModifier) {
      QKeyEvent ev(QEvent::KeyPress, k, m);
      QApplication::sendEvent(vp_, &ev);
      pump(30);
    };
    ContourTool* t = nullptr;
    auto waitMany = [&] {
      QElapsedTimer w;
      w.start();
      do { pump(30); kickPrev(t); }
      while ((busy_ || t->computing_ || (t->debounce_ && t->debounce_->isActive()) || t->prevGen_ != t->gen_) && w.elapsed() < 90000);
      pump(250);
      return t->many_ && t->prevGen_ == t->gen_;
    };
    auto surf = [&](vec3 p) {
      Hit h;
      if (doc_->count() && doc_->part(0)->bvh && doc_->part(0)->bvh->raycast(p, vec3(0, 1, 0), h)) return h.p;
      return p;
    };
    auto hexPt = [&](float cx, float cz, float r, float i) {
      float a = i / 6.0f * 6.2831853f;
      return surf(vec3(cx + r * std::cos(a), -60, cz + r * std::sin(a)));
    };
    int w0 = width();
    int scrW = screen() ? screen()->availableGeometry().width() : 1920;
    auto panelOk = [&](QString& why) {
      QScrollArea* sa = panelScroll_;
      int vw = sa->viewport()->width();
      QWidget* pg = t->panel();
      int over = 0;
      for (QWidget* w : pg->findChildren<QWidget*>())
        if (w->isVisibleTo(pg) && w->width() > 0) {
          QPoint tr = w->mapTo(pg, QPoint(w->width(), 0));
          if (tr.x() > pg->width() + 1) ++over;
        }
      bool noH = !sa->horizontalScrollBar()->isVisible();
      bool fit = pg->width() <= vw && sa->widget()->width() <= vw && pg->minimumSizeHint().width() <= vw;
      bool win = minimumSizeHint().width() <= scrW && width() == w0;
      why = QString("viewport %1 · página %2 (mín %3) · fora %4 · janela %5 (mín %6)")
                .arg(vw).arg(pg->width()).arg(pg->minimumSizeHint().width()).arg(over).arg(width()).arg(minimumSizeHint().width());
      return noH && fit && over == 0 && win;
    };
    fresh();
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    t->prm_ = loopcut::Params();
    t->syncPanel();
    doc_->ensureCaches(0);
    vp_->viewFrom(vec3(0, -1, 0), false);
    vp_->cam.setTargetDist(vec3(0, -40, 72), 90);
    idle(200);
    // a) 1, 2 e 3 contornos: nada passa da largura do painel, sem rolagem horizontal, a janela não cresce
    int mn0 = minimumSizeHint().width();
    const float xs[3] = {-6.0f, 6.0f, 0.0f}, zs[3] = {72, 72, 60};
    bool allFit = true;
    for (int n = 0; n < 3; ++n) {
      if (n > 0) t->newContour();
      for (int i = 0; i < 6; ++i) click(vp_, proj(hexPt(xs[n], zs[n], 3.0f, i)));
      click(vp_, proj(hexPt(xs[n], zs[n], 3.0f, 0)));
      if (n == 1) t->renameContour(1, "Contorno com um nome bem comprido para testar a quebra de linha no painel");
      waitMany();
      pump(200);
      QString why;
      bool ok = panelOk(why);
      allFit &= ok;
      L.check(ok && t->contourCount() == n + 1, QString("%1 contorno(s): painel cabe na largura, sem rolagem horizontal (%2)").arg(n + 1).arg(why));
    }
    // a janela não ultrapassa a tela por causa das dicas da barra de status
    L.check(minimumSizeHint().width() <= mn0 && minimumSizeHint().width() <= scrW,
            QString("largura mínima da janela não cresce com as dicas dos contornos (%1 → %2 px, tela %3)").arg(mn0).arg(minimumSizeHint().width()).arg(scrW));
    // b) arrastar a borda do painel direito: alarga, salva e o conteúdo acompanha
    t->selectContour(2);
    t->removeActive();  // fica com 2 contornos (um de nome comprido) para a captura
    t->selectContour(1);
    pump(100);
    int r0 = rightBar_->width();
    {
      QWidget* hd = mainSplit_->handle(2);
      QPoint g0 = hd->mapToGlobal(hd->rect().center());
      mouse(hd, QEvent::MouseButtonPress, hd->mapFromGlobal(g0), Qt::LeftButton, Qt::LeftButton);
      for (int k = 1; k <= 6; ++k) mouse(hd, QEvent::MouseMove, hd->mapFromGlobal(g0 - QPoint(30 * k, 0)), Qt::NoButton, Qt::LeftButton);
      mouse(hd, QEvent::MouseButtonRelease, hd->mapFromGlobal(g0 - QPoint(180, 0)), Qt::LeftButton, Qt::NoButton);
      pump(250);
    }
    int r1 = rightBar_->width();
    QString why;
    bool okWide = panelOk(why);
    L.check(r1 >= r0 + 150 && r1 <= r0 + 210 && QSettings().value("ui/rightPanelWidth").toInt() == r1 && okWide,
            QString("arrastar a borda do painel direito: %1 → %2 px, largura salva, conteúdo acompanha (%3)").arg(r0).arg(r1).arg(why));
    vp_->cam.setTargetDist(vec3(0, -40, 68), 80);
    idle(150);
    shot("v15_painel_largo_2_contornos");
    {
      QWidget* hd = mainSplit_->handle(1);
      QPoint g0 = hd->mapToGlobal(hd->rect().center());
      int l0 = leftBar_->width();
      mouse(hd, QEvent::MouseButtonPress, hd->mapFromGlobal(g0), Qt::LeftButton, Qt::LeftButton);
      for (int k = 1; k <= 4; ++k) mouse(hd, QEvent::MouseMove, hd->mapFromGlobal(g0 + QPoint(15 * k, 0)), Qt::NoButton, Qt::LeftButton);
      mouse(hd, QEvent::MouseButtonRelease, hd->mapFromGlobal(g0 + QPoint(60, 0)), Qt::LeftButton, Qt::NoButton);
      pump(200);
      L.check(leftBar_->width() >= l0 + 40 && QSettings().value("ui/leftPanelWidth").toInt() == leftBar_->width(),
              QString("borda do painel esquerdo também arrasta (%1 → %2 px)").arg(l0).arg(leftBar_->width()));
    }
    resetPanelWidth(0);
    resetPanelWidth(2);
    pump(200);
    L.check(std::abs(rightBar_->width() - 344) <= 2 && std::abs(leftBar_->width() - 212) <= 2 && QSettings().value("ui/rightPanelWidth").toInt() == 344,
            "duplo clique na borda volta à largura padrão");
    t->clear();
    // c) FENDA: dois blocos encostados ("braços colados") — fenda entre eles sem separar a peça
    auto box = [](vec3 lo, vec3 hi) {
      Mesh m;
      for (int k = 0; k < 8; ++k) m.V.push_back(vec3((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z));
      m.F = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
      return subdivide(subdivide(m, false), false);
    };
    Mesh bA = box(vec3(0, 0, 0), vec3(10, 10, 40)), bB = box(vec3(10, 0, 0), vec3(20, 10, 40));
    auto un = boolean::unionAll({&bA, &bB});
    setTool("select");
    doc_->clear();
    doc_->addPart(un.mesh, "Braços colados");
    idle();
    doc_->ensureCaches(0);
    setTool("contour");
    t = static_cast<ContourTool*>(tool_);
    t->prm_ = loopcut::Params();
    t->syncPanel();
    vp_->viewFrom(vec3(0, -1, 0), false);
    vp_->cam.setTargetDist(vec3(10, 0, 20), 75);
    idle(200);
    int pid = doc_->part(0)->id;
    QColor pcol = doc_->part(0)->color;
    double vol0 = doc_->part(0)->mesh->volume();
    for (float z : {1.0f, 10.0f, 19.0f, 28.0f}) click(vp_, proj(vec3(10, 0, z)));
    key(Qt::Key_Return, Qt::ShiftModifier);  // terminar linha (atravessa na direção da vista)
    t->typeSeg_->setIndex(1, false);
    t->marginA_->setValue(-3, false);
    bool got = waitMany();
    t->setEditOpen(true);  // v1.6: as opções da prévia ficam em "Editar prévia"
    pump(50);
    double rem1 = got && t->prev_ && t->prev_->ok ? t->prev_->piece.volume() : 0;
    L.check(got && t->prev_ && t->prev_->ok && t->prev_->slit && !t->prev_->separates && t->prev_->compAfter == 1 && t->slitBox_->isVisible(),
            QString("prévia da fenda entre os braços: a peça continua 1 só (lâmina %1 mm³)").arg(rem1, 0, 'f', 1));
    L.check(t->gpuHas_ && t->pieceN_ == 1 && t->diag_->text().contains("continua inteira"), "lâmina removida destacada na prévia + diagnóstico");
    vp_->viewFrom(vec3(0.5f, -1, 0.35f), false);
    vp_->cam.setTargetDist(vec3(10, 0, 18), 70);
    panelScroll_->ensureWidgetVisible(t->slitBox_, 0, 0);
    idle(150);
    shot("v15_fenda_previa");
    // folga ajustável ao vivo
    t->gap_->setValue(0.4, false);
    got = waitMany();
    double rem2 = got && t->prev_->ok ? t->prev_->piece.volume() : 0;
    L.check(got && rem2 > rem1 * 1.6 && !t->prev_->separates, QString("folga da fenda 0,4 mm na prévia: lâmina %1 → %2 mm³").arg(rem1, 0, 'f', 1).arg(rem2, 0, 'f', 1));
    t->gap_->setValue(0.2, false);
    got = waitMany();
    // aplicar: a MESMA peça (id, nome, cor) recebe a fenda; continua inteira e fechada
    key(Qt::Key_Return);
    idle();
    pump(200);
    const Part* P0 = doc_->count() ? doc_->part(0) : nullptr;
    double vol1 = P0 ? P0->mesh->volume() : 0;
    L.check(doc_->count() == 1 && P0 && P0->id == pid && P0->name == "Braços colados" && P0->color == pcol && components(*P0->mesh) == 1 && allSolid(),
            QString("Recortar com fenda: mesma peça e camada, 1 componente, fechada (volume %1 → %2)").arg(vol0, 0, 'f', 0).arg(vol1, 0, 'f', 1));
    {
      Bvh bv;
      bv.build(P0->mesh);
      Hit h1, h2;
      bool a = bv.raycast(vec3(5, 5, 15), vec3(1, 0, 0), h1, 20), b = bv.raycast(vec3(15, 5, 15), vec3(-1, 0, 0), h2, 20);
      float g = (a && b) ? h2.p.x - h1.p.x : -1;
      L.check(g > 0.15f && g < 0.25f && std::abs((vol0 - vol1) - rem1) < 1.0, QString("faces individuais dos braços com folga de %1 mm (encaixam certinho)").arg(g, 0, 'f', 2));
    }
    L.check(t->isApplied() && t->pts_.size() == 4 && t->cutBtn2_->text().contains("Reaplicar"), "depois de aplicar, o contorno continua editável (Reaplicar fenda)");
    panelScroll_->ensureWidgetVisible(t->diag_, 0, 40);
    idle(100);
    shot("v15_fenda_aplicada");
    // reajustar depois de aplicar
    t->gap_->setValue(0.3, false);
    got = waitMany();
    key(Qt::Key_Return);
    idle();
    pump(200);
    double vol2 = doc_->part(0)->mesh->volume();
    L.check(doc_->count() == 1 && doc_->part(0)->id == pid && doc_->undoLabel() == "Reajustar fenda" && vol2 < vol1 - 20 && components(*doc_->part(0)->mesh) == 1,
            QString("reajustar a folga e reaplicar na mesma peça (%1 → %2 mm³)").arg(vol1, 0, 'f', 1).arg(vol2, 0, 'f', 1));
    doc_->undo();
    idle();
    doc_->undo();
    idle();
    pump(200);
    L.check(doc_->count() == 1 && std::abs(doc_->part(0)->mesh->volume() - vol0) < 1e-3 && t->pts_.size() == 4 && t->prm_.slit,
            "desfazer volta a peça original e mantém o contorno da fenda para ajustar");
    // d) fenda + corte normal no mesmo recorte (um passo de desfazer); desfazer devolve os contornos
    t->gap_->setValue(0.2, false);
    waitMany();
    vp_->viewFrom(vec3(0, -1, 0), false);
    vp_->cam.setTargetDist(vec3(10, 0, 20), 75);
    idle(150);
    for (vec3 q : {vec3(2, 0, 33), vec3(7, 0, 33), vec3(7, 0, 38), vec3(2, 0, 38)}) click(vp_, proj(q));
    click(vp_, proj(vec3(2, 0, 33)));
    t->typeSeg_->setIndex(0, false);
    got = waitMany();
    L.check(t->contourCount() == 2 && t->closed_ && !t->prm_.slit && t->cs_[0].prm.slit && got && t->many_->per.size() == 2 && t->many_->ok,
            "contorno 1 = fenda, contorno 2 = corte normal (cada um com o seu tipo)");
    key(Qt::Key_Return);
    idle();
    pump(200);
    L.check(doc_->count() == 2 && allSolid() && components(*doc_->part(0)->mesh) == 1, QString("fenda + corte juntos: %1 peças fechadas").arg(doc_->count()));
    doc_->undo();
    idle();
    pump(200);
    L.check(doc_->count() == 1 && t->contourCount() == 2 && t->cs_[0].prm.slit, "um Ctrl+Z desfaz os dois e devolve os contornos para ajustar");
    // e) faca de ponta a ponta separaria: avisa; "Reduzir até ficar unida" resolve
    t->clear();
    for (float x : {1.0f, 10.0f, 19.0f}) click(vp_, proj(vec3(x, 0, 35)));
    key(Qt::Key_Return, Qt::ShiftModifier);
    t->typeSeg_->setIndex(1, false);
    t->marginA_->setValue(-3, false);
    t->marginB_->setValue(-3, false);
    got = waitMany();
    t->setEditOpen(true);
    pump(50);
    L.check(got && t->prev_->ok && t->prev_->separates && t->diag_->text().contains("separaria") && t->fitBtn_->isVisible() && t->normalBtn_->isVisible(),
            "fenda que separaria a peça: aviso + opções reduzir / corte normal");
    key(Qt::Key_Return);
    idle();
    L.check(doc_->count() == 1 && std::abs(doc_->part(0)->mesh->volume() - vol0) < 1e-3, "com “manter unido”, não aplica a fenda que separaria");
    t->fitActive();
    idle();
    got = waitMany();
    L.check(got && t->prev_->ok && !t->prev_->separates && t->prm_.mode == loopcut::Mode::Depth, QString("reduzir até ficar unida: profundidade %1 mm").arg(t->prm_.depth, 0, 'f', 1));
    t->normalBtn_->click();
    L.check(!t->prm_.slit && t->typeSeg_->index() == 0, "usar corte normal troca o tipo do contorno");
    t->clear();
  }

  // 17. v1.6.0 — sessão do contorno (sem "ressuscitar"), prévia manual, barra da esquerda encolhível, CPU parada
  {
    L.line("== v1.6.0: sessão do contorno, prévia manual e barra encolhível");
    auto key = [&](int k, Qt::KeyboardModifiers m = Qt::NoModifier) {
      QKeyEvent ev(QEvent::KeyPress, k, m);
      QApplication::sendEvent(vp_, &ev);
      pump(30);
    };
    ContourTool* t = static_cast<ContourTool*>(toolByKey("contour"));
    auto waitPrev = [&] {
      QElapsedTimer w;
      w.start();
      do pump(30);
      while ((busy_ || t->computing_) && w.elapsed() < 90000);
      pump(200);
      return t->previewFresh();
    };
    auto surf = [&](vec3 p) {
      Hit h;
      if (doc_->count() && doc_->part(0)->bvh && doc_->part(0)->bvh->raycast(p, vec3(0, 1, 0), h)) return h.p;
      return p;
    };
    auto hexPt = [&](float cx, float cz, float r, float i) {
      float a = i / 6.0f * 6.2831853f;
      return surf(vec3(cx + r * std::cos(a), -60, cz + r * std::sin(a)));
    };
    auto drawHex = [&](float cx, float cz, float r) {
      for (int i = 0; i < 6; ++i) click(vp_, proj(hexPt(cx, cz, r, i)));
      click(vp_, proj(hexPt(cx, cz, r, 0)));
      pump(60);
    };
    auto start = [&] {
      fresh();
      setTool("contour");
      t->prm_ = loopcut::Params();
      t->syncPanel();
      doc_->ensureCaches(0);
      vp_->viewFrom(vec3(0, -1, 0), false);
      vp_->cam.setTargetDist(vec3(0, -40, 70), 90);
      idle(150);
    };
    // a) o caso do usuário: recortar, Ctrl+Z (contornos voltam na sessão), excluir os dois, trocar de ferramenta e voltar
    start();
    drawHex(-6, 72, 3);
    t->newContour();
    drawHex(6, 72, 3);
    L.check(t->contourCount() == 2 && t->previewComputes() == 0 && !t->many_, "dois contornos fechados: nenhuma prévia calculada sozinha");
    key(Qt::Key_Return);
    idle();
    pump(200);
    int nCut = doc_->count();
    L.check(nCut == 3 && !t->anyPts() && t->contourCount() == 1, QString("recortar sem prévia funciona e limpa os contornos (%1 peças)").arg(nCut));
    doc_->undo();
    idle();
    pump(100);
    L.check(doc_->count() == 1 && t->contourCount() == 2 && t->anyPts(), "Ctrl+Z dentro da sessão: a peça volta e os contornos também (para ajustar)");
    t->removeActive();
    t->removeActive();
    pump(100);
    L.check(!t->anyPts() && t->contourCount() == 1, "excluir os dois contornos");
    int lp0 = leavePrompts_;
    setTool("select");
    setTool("contour");
    pump(150);
    L.check(!t->anyPts() && t->contourCount() == 1 && t->stash_.partId < 0 && !t->many_ && leavePrompts_ == lp0,
            "trocar de ferramenta e voltar: continua vazio (os contornos excluídos não voltam) e sem pergunta");
    doc_->redo();
    idle();
    doc_->undo();
    idle();
    pump(100);
    L.check(doc_->count() == 1 && !t->anyPts() && t->previewComputes() == 0, "refazer/desfazer o recorte depois disso não ressuscita os contornos");
    // depois de sair da ferramenta, o Ctrl+Z global só devolve a malha
    drawHex(0, 64, 3.5f);
    key(Qt::Key_Return);
    idle();
    pump(150);
    int nAfter = doc_->count();
    setTool("select");
    setTool("contour");
    doc_->undo();
    idle();
    pump(150);
    L.check(nAfter == 2 && doc_->count() == 1 && !t->anyPts() && t->stash_.partId < 0,
            "recortar, sair e voltar, Ctrl+Z: só a malha volta — nenhum contorno reaparece");
    // b) pergunta ao sair com contornos: as duas escolhas
    drawHex(0, 64, 3.5f);
    leaveAsk_ = true;
    QString qtext;
    int lp1 = leavePrompts_;
    onModal([&](QWidget* w) {
      auto* mb = qobject_cast<QMessageBox*>(w);
      if (!mb) return;
      qtext = mb->text();
      shot("v16_pergunta_sair");
      for (auto* b : mb->buttons())
        if (b->text() == "Continuar no contorno") b->click();
    });
    bool sw = setTool("select");
    pump(100);
    L.check(!sw && tool_ == t && t->anyPts() && toolBtns_["contour"]->isChecked() && leavePrompts_ == lp1 + 1 && qtext == "Deseja descartar os contornos?",
            "sair com contornos pergunta “Deseja descartar os contornos?” — Continuar no contorno cancela a troca");
    onModal([&](QWidget* w) {
      if (auto* mb = qobject_cast<QMessageBox*>(w))
        for (auto* b : mb->buttons())
          if (b->text() == "Continuar no contorno") b->click();
    });
    int nb = doc_->count();
    newProject();
    pump(100);
    L.check(doc_->count() == nb && tool_ == t && t->anyPts(), "Novo projeto com contornos também pergunta (continuar mantém tudo)");
    onModal([&](QWidget* w) {
      if (auto* mb = qobject_cast<QMessageBox*>(w))
        for (auto* b : mb->buttons())
          if (b->text() == "Descartar") b->click();
    });
    sw = setTool("plane");
    pump(100);
    bool wentPlane = sw && tool_ == toolByKey("plane");
    setTool("contour");
    pump(100);
    L.check(wentPlane && !t->anyPts() && t->contourCount() == 1, "Descartar troca de ferramenta; ao voltar, o contorno começa do zero");
    leaveAsk_ = false;
    // c) prévia manual: mover pontos não calcula nada; o botão Prévia calcula; desatualizada
    start();
    drawHex(0, 64, 3.5f);
    pump(400);
    L.check(t->previewComputes() == 0 && !t->computing_ && !t->many_ && t->prevBtn_->isEnabled() && t->prevBtn2_->isVisible(),
            "fechar o laço não calcula a prévia (botão Prévia no painel e na barra de baixo)");
    t->prevBtn_->click();
    bool got = waitPrev();
    int c1 = t->previewComputes();
    L.check(got && c1 == 1 && t->prev_ && t->prev_->ok && t->overrideGpu(0) && t->editBtn_->isVisible() && t->editBtn2_->isVisible(),
            "botão Prévia calcula (em segundo plano) e mostra “Editar prévia”");
    t->setEditOpen(true);
    pump(100);
    L.check(t->editCard_->isVisible() && t->bulge_->isVisible(), "Editar prévia abre as opções (bojo, tampa, profundidade, folga…)");
    vp_->cam.setTargetDist(vec3(0, -40, 66), 70);
    idle(150);
    pump(60);
    panelScroll_->verticalScrollBar()->setValue(t->prevCard_->mapTo(panelScroll_->widget(), QPoint(0, 0)).y() - 6);
    idle(120);
    shot("v16_previa_manual");
    // arrastar um ponto: só as linhas mudam
    {
      QPointF a = proj(t->pts_[0].p), b = proj(hexPt(0, 64, 5.0f, 0));
      mouse(vp_, QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
      for (int k = 1; k <= 8; ++k) mouse(vp_, QEvent::MouseMove, a + (b - a) * (k / 8.0), Qt::NoButton, Qt::LeftButton);
      mouse(vp_, QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
      pump(600);
    }
    L.check(t->previewComputes() == c1 && !t->computing_ && t->previewStale() && !t->overrideGpu(0) && t->diag_->text().contains("desatualizada") &&
                t->prevBtn_->text().contains("Atualizar"),
            QString("mover um ponto não recalcula (cálculos: %1) — prévia marcada como desatualizada").arg(t->previewComputes()));
    pump(60);
    panelScroll_->verticalScrollBar()->setValue(t->prevCard_->mapTo(panelScroll_->widget(), QPoint(0, 0)).y() - 6);
    idle(120);
    shot("v16_previa_desatualizada");
    t->bulge_->setValue(40, false);
    pump(400);
    L.check(t->previewComputes() == c1 && t->previewStale(), "mudar o bojo em Editar prévia também só marca como desatualizada");
    key(Qt::Key_F5);
    got = waitPrev();
    L.check(got && t->previewComputes() == c1 + 1 && t->prev_->ok, "Atualizar prévia (F5) recalcula uma vez");
    t->setAutoPreview(true);
    t->bulge_->setValue(20, false);
    got = waitPrev();
    pump(300);
    got = waitPrev();
    L.check(got && t->previewComputes() == c1 + 2, "“Atualizar automaticamente” (opcional) recalcula sozinho");
    t->setAutoPreview(false);
    L.check(!t->autoT_->isChecked() && !t->autoPreview_, "“Atualizar automaticamente” vem desligado e desliga de novo");
    // cancelar
    t->bulge_->setValue(10, false);
    auto oldMany = t->many_;
    t->requestPreview();
    bool wasComputing = t->computing_;
    t->cancelPreview();
    idle(1500);
    L.check(wasComputing && !t->computing_ && t->many_ == oldMany && t->previewStale(), "cancelar a prévia: o resultado é descartado");
    // d) CPU parada: nada roda sozinho
    {
      int cc = t->previewComputes();
      pump(300);
      int f0 = vp_->paintCount_;
      auto cpuNow = [] {  // tempo de CPU do processo (no Windows, clock() conta o tempo de relógio)
#ifdef _WIN32
        FILETIME a, b, k, u;
        GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
        auto ft = [](const FILETIME& f) { return ((unsigned long long)f.dwHighDateTime << 32 | f.dwLowDateTime) / 1e7; };
        return ft(k) + ft(u);
#else
        timespec ts;
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
        return ts.tv_sec + ts.tv_nsec / 1e9;
#endif
      };
      double c0 = cpuNow();
      QElapsedTimer w;
      w.start();
      while (w.elapsed() < 2000) pump(50);
      double cpu = cpuNow() - c0, wall = w.elapsed() / 1000.0;
      bool timers = t->debounce_ && t->debounce_->isActive();
      int frames = vp_->paintCount_ - f0;
      L.check(t->previewComputes() == cc && !t->computing_ && !timers && QThreadPool::globalInstance()->activeThreadCount() == 0 && frames <= 2 && cpu / wall < 0.6,
              QString("parado na ferramenta: nenhum cálculo, temporizador de prévia ou redesenho da vista (%1 quadros em 2 s; CPU %2% de um núcleo, "
                      "só o brilho animado da interface)").arg(frames).arg(cpu / wall * 100, 0, 'f', 0));
    }
    // e) recortar com prévia desatualizada calcula na hora e limpa os contornos
    key(Qt::Key_Return);
    idle();
    pump(200);
    L.check(doc_->count() == 2 && allSolid() && !t->anyPts(), "Recortar com a prévia desatualizada: calcula na hora, recorta e limpa os contornos");
    // f) barra da esquerda encolhível
    setTool("select");
    int lw0 = leftBar_->width();
    collapseBtn_->click();
    idle(450);
    bool icons = true, tips = true;
    for (auto& [k, b] : toolBtns_) {
      icons &= b->toolButtonStyle() == Qt::ToolButtonIconOnly;
      tips &= b->toolTip().contains(toolByKey(k)->title());
    }
    QRectF hr = toolHalo_->current(), tr = toolHalo_->targetRect();
    L.check(leftBar_->width() <= 62 && icons && tips && QSettings().value("ui/leftCollapsed").toBool() &&
                toolHalo_->target() == toolBtns_["select"] && std::abs(hr.center().x() - tr.center().x()) < 3 && std::abs(hr.width() - tr.width()) < 3,
            QString("encolher a barra: só ícones (%1 → %2 px), nomes nas dicas, destaque acompanha").arg(lw0).arg(leftBar_->width()));
    toolBtns_["plane"]->click();
    idle(450);
    hr = toolHalo_->current();
    tr = toolHalo_->targetRect();
    L.check(tool_ == toolByKey("plane") && toolHalo_->target() == toolBtns_["plane"] && std::abs(hr.center().y() - tr.center().y()) < 3,
            "encolhida, os ícones trocam de ferramenta e o destaque desliza até o novo ícone");
    shot("v16_barra_encolhida");
    setLeftCollapsed(false, false);  // como se o programa fosse aberto de novo: lê o estado salvo
    restoreLeftState();
    pump(150);
    L.check(leftCollapsed() && leftBar_->width() <= 62, "estado encolhido fica salvo (ao abrir de novo continua só com ícones)");
    collapseBtn_->click();
    idle(450);
    bool texts = true;
    for (auto& [k, b] : toolBtns_) texts &= b->toolButtonStyle() == Qt::ToolButtonTextBesideIcon;
    L.check(!leftCollapsed() && leftBar_->width() >= 180 && texts && !QSettings().value("ui/leftCollapsed").toBool(),
            QString("clicar de novo expande (%1 px) com os nomes").arg(leftBar_->width()));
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
