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
#include "core/Bvh.h"
#include "core/SurfaceCut.h"
#include "core/Subdivide.h"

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
    grab().save(fn);
    L.line("captura: " + QFileInfo(fn).fileName());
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

  L.line("Recorte3D — verificação automática");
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

  // 3. encaixes na face de corte (corte reto)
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
      setTool("connector");
      auto* t = static_cast<ConnectorTool*>(tool_);
      doc_->ensureCaches(lo);
      AABB b = doc_->part(lo)->mesh->bbox();
      t->conns_.clear();
      t->pinId_ = doc_->part(lo)->id;
      t->holeId_ = doc_->part(hi)->id;
      t->fromPanel();
      for (float dx : {-5.0f, 5.0f}) {
        Hit h;
        vec3 c = b.center();
        if (doc_->part(lo)->bvh->raycast(vec3(c.x + dx, c.y, b.hi.z + 1), vec3(0, 0, -1), h, 3)) {
          Connector cn = t->proto_;
          cn.p = h.p;
          cn.n = vec3(0, 0, 1);
          t->conns_.push_back(cn);
        }
      }
      t->sel_ = 0;
      t->ghostDirty_ = true;
      t->syncPanel();
      vp_->viewFrom(vec3(0.5f, -1, 0.9f), false);
      vp_->update();
      L.check(t->conns_.size() == 2, "dois pinos posicionados na face");
      shot("encaixes");
      t->apply();
      idle();
      L.check(doc_->count() == 2 && allSolid(), "encaixes aplicados (pino + furo com folga), peças estanques");
      doc_->setVisible(hi, false);
      shot("encaixe_pino");
      doc_->setVisible(hi, true);
      doc_->setVisible(lo, false);
      vp_->viewFrom(vec3(0.5f, -1, -0.9f), false);
      shot("encaixe_furo");
      doc_->setVisible(lo, true);
    }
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

  // 9b. janelas de ajuda e de exportação
  {
    auto grabModal = [&](const QString& name) {
      QTimer::singleShot(700, this, [&, name] {
        if (QWidget* w = QApplication::activeModalWidget()) {
          QString fn = QString("%1/%2_%3.png").arg(dir).arg(++shotN, 2, 10, QChar('0')).arg(name);
          w->grab().save(fn);
          L.line("captura: " + QFileInfo(fn).fileName());
          w->close();
        }
      });
    };
    grabModal("ajuda");
    showHelp();
    doc_->selectOnly({0});
    grabModal("exportar");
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
