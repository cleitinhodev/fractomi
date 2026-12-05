// Testes de geometria do núcleo (sem interface)
#include <chrono>
#include <cmath>
#include <cstdio>
#include "core/Bool.h"
#include "core/Cleanup.h"
#include "core/EditMesh.h"
#include "core/Shapes.h"
#include "core/Bvh.h"
#include "core/Connectors.h"
#include "core/Cuts.h"
#include "core/FileNames.h"
#include "core/Project.h"
#include "core/IO.h"
#include "core/LoopCut.h"
#include "core/MeshOps.h"
#include "core/Prims.h"
#include "core/Sample.h"
#include "core/Sculpt.h"
#include "core/Subdivide.h"
#include "core/SurfaceCut.h"

using namespace r3d;
static int fails = 0, passes = 0;
#define CHECK(c, ...)                                                   \
  do {                                                                  \
    if (c) passes++;                                                    \
    else { fails++; std::printf("  FALHOU %s:%d: %s ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } \
  } while (0)

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static bool solid(const Mesh& m, const char* what) {
  auto r = check(m);
  if (!r.watertight || r.volume <= 0)
    std::printf("  [%s] tris=%zu bordas=%zu nm=%zu inv=%zu vol=%.3f comps=%zu\n", what, r.tris, r.boundaryEdges, r.nonManifoldEdges, r.flippedEdges, r.volume, r.components);
  return r.watertight && r.volume > 0;
}

int main() {
  double t0 = now();
  std::printf("== primitivas\n");
  {
    CHECK(solid(prims::box(vec3(10)), "box"), "");
    CHECK(std::abs(prims::box(vec3(10)).volume() - 1000) < 1e-3, "vol box");
    CHECK(solid(prims::sphere(10), "sphere"), "");
    CHECK(solid(prims::capsule(5, 20), "capsule"), "");
    CHECK(solid(prims::frustum(5, 3, 0, 10, 6), "frustum"), "");
    CHECK(solid(prims::bentSlab(50, 50, 60, 0, 200, mat4(1)), "slab bend x"), "");
    CHECK(solid(prims::bentSlab(50, 50, -90, 45, 200, mat4(1)), "slab bend xy"), "");
  }
  std::printf("== boneco de exemplo\n");
  double ts = now();
  Mesh doll = sampleCharacter();
  std::printf("  boneco: %zu tris em %.0f ms\n", doll.triCount(), (now() - ts) * 1000);
  CHECK(solid(doll, "boneco"), "");
  CHECK(splitComponents(doll).size() == 1, "boneco em 1 peça");
  double dvol = doll.volume();

  std::printf("== booleanas\n");
  {
    Mesh a = prims::box(vec3(20)), b = prims::box(vec3(20), glm::translate(mat4(1), vec3(10, 0, 0)));
    auto u = boolean::run(a, b, boolean::Op::Union);
    CHECK(u.ok && std::abs(u.mesh.volume() - 12000) < 1e-2, "união %s %.3f", u.error.c_str(), u.mesh.volume());
    auto s = boolean::run(a, b, boolean::Op::Subtract);
    CHECK(s.ok && std::abs(s.mesh.volume() - 4000) < 1e-2, "subtração");
    auto i = boolean::run(a, b, boolean::Op::Intersect);
    CHECK(i.ok && std::abs(i.mesh.volume() - 4000) < 1e-2, "interseção");
    CHECK(solid(u.mesh, "u") && solid(s.mesh, "s") && solid(i.mesh, "i"), "");
    Mesh open = a; open.F.resize(open.F.size() - 3);
    auto bad = boolean::run(open, b, boolean::Op::Union);
    CHECK(!bad.ok && !bad.error.empty(), "rejeita malha aberta");
  }
  std::printf("== corte por plano (reto e curvo)\n");
  {
    cuts::Plane p;
    p.xform = glm::translate(mat4(1), vec3(0, 0, 60));
    auto r = cuts::planeCut(doll, p);
    CHECK(r.ok && solid(r.a, "cima") && solid(r.b, "baixo"), "%s", r.error.c_str());
    CHECK(std::abs(r.a.volume() + r.b.volume() - dvol) < dvol * 1e-4, "volume conservado");
    p.bendX = 70; p.bendY = 30; p.w = 60; p.h = 60;
    auto rb = cuts::planeCut(doll, p);
    CHECK(rb.ok && solid(rb.a, "curvo a") && solid(rb.b, "curvo b"), "%s", rb.error.c_str());
    CHECK(std::abs(rb.a.volume() + rb.b.volume() - dvol) < dvol * 1e-3, "volume conservado curvo %.2f %.2f", rb.a.volume() + rb.b.volume(), dvol);
    auto rr = boolean::run(rb.a, rb.b, boolean::Op::Intersect);
    CHECK(rr.ok && std::abs(rr.mesh.volume()) < dvol * 1e-4, "partes não se sobrepõem %.4f", rr.mesh.volume());
  }
  std::printf("== corte circular\n");
  {
    Mesh b = prims::box(vec3(40));
    auto c = cuts::circularCut(b, cuts::Circle::Cylinder, glm::translate(mat4(1), vec3(0, 0, -30)), 5, 60);
    CHECK(c.ok && solid(c.a, "miolo") && solid(c.b, "furado"), "");
    double cyl = 3.14159265 * 25 * 40;
    CHECK(std::abs(c.a.volume() - cyl) < cyl * 0.01, "volume do miolo %.2f vs %.2f", c.a.volume(), cyl);
    CHECK(check(c.b).components == 1, "furado em 1 peça");
    auto s = cuts::circularCut(b, cuts::Circle::Sphere, glm::translate(mat4(1), vec3(20, 0, 0)), 8, 0);
    CHECK(s.ok && solid(s.a, "esfera") && solid(s.b, "cavidade"), "");
  }
  std::printf("== corte por contorno na superfície (laço fechado)\n");
  Mesh armPiece, rest;
  {
    // contorno em volta do braço direito (capsula inclinada em x=+22, z=82)
    vec3 c(22, 0, 82);
    vec3 axis = vec3(glm::rotate(mat4(1), glm::radians(145.0f), vec3(0, 1, 0)) * glm::vec4(0, 0, 1, 0));
    vec3 ctr = c + axis * 8.0f;
    vec3 u = glm::normalize(glm::cross(axis, vec3(0, 1, 0))), v = glm::cross(axis, u);
    Bvh bvh;
    auto dp = share(doll);
    bvh.build(dp);
    std::vector<vec3> pts;
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a);
      Hit h;
      // raio de fora para dentro
      if (bvh.raycast(ctr + dir * 9.0f, -dir, h, 9.0f)) pts.push_back(h.p);
    }
    CHECK(pts.size() == 12, "raios no braço %zu", pts.size());
    double tc = now();
    auto r = surfaceLoopCut(doll, pts);
    std::printf("  corte em %.0f ms\n", (now() - tc) * 1000);
    CHECK(r.ok, "%s", r.error.c_str());
    if (r.ok) {
      CHECK(solid(r.piece, "braço") && solid(r.rest, "resto"), "");
      CHECK(std::abs(r.piece.volume() + r.rest.volume() - dvol) < dvol * 2e-3, "volume conservado %.2f vs %.2f",
            r.piece.volume() + r.rest.volume(), dvol);
      CHECK(r.piece.volume() < r.rest.volume() * 0.2, "recorte é o braço (menor)");
      std::string e1, e2;
      CHECK(boolean::isSolid(r.piece, &e1) && boolean::isSolid(r.rest, &e2), "aceito pelo motor booleano %s %s", e1.c_str(), e2.c_str());
      armPiece = r.piece; rest = r.rest;
    }
    // contorno aberto: não pode cortar
    SurfaceCut sc(doll);
    std::vector<int> T;
    for (auto& q : pts) T.push_back(nearestTri(doll, q, 5));
    std::vector<vec3> half(pts.begin(), pts.begin() + 6);
    std::vector<int> halfT(T.begin(), T.begin() + 6);
    auto tr = sc.trace(half, halfT, false);
    CHECK(tr.ok, "traço aberto segue a superfície");
    auto cut = sc.cut(tr.nodes);
    CHECK(!cut.ok, "contorno aberto NÃO corta");
    std::printf("  msg contorno aberto: %s\n", cut.error.c_str());
    // contorno fechado que não separa (região que não envolve nada não pode existir; testar laço pequeno no peito = recorta disco)
    std::vector<vec3> chest;
    Bvh b2; b2.build(dp);
    for (int i = 0; i < 8; ++i) {
      float a = i / 8.0f * 6.2831853f;
      Hit h;
      if (b2.raycast(vec3(4 * std::cos(a), -40, 75 + 4 * std::sin(a)), vec3(0, 1, 0), h)) chest.push_back(h.p);
    }
    auto rc = surfaceLoopCut(doll, chest);
    CHECK(rc.ok && solid(rc.piece, "disco") && solid(rc.rest, "resto2"), "%s", rc.error.c_str());
  }
  std::printf("== contorno v1.3: prévia editável (loopcut)\n");
  {
    auto dp = share(doll);
    Bvh bvh;
    bvh.build(dp);
    loopcut::Context ctx(dp);
    vec3 c(22, 0, 82);
    vec3 axis = vec3(glm::rotate(mat4(1), glm::radians(145.0f), vec3(0, 1, 0)) * glm::vec4(0, 0, 1, 0));
    vec3 u = glm::normalize(glm::cross(axis, vec3(0, 1, 0))), v = glm::cross(axis, u);
    // laço irregular com cantos agudos (zigue-zague forte em volta do braço) — falhava no corte antigo
    std::vector<loopcut::Ctrl> zz;
    for (int i = 0; i < 8; ++i) {
      float a = i / 8.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a), cc = c + axis * (8.0f + (i % 2 ? 9.0f : -7.0f));
      Hit h;
      if (bvh.raycast(cc + dir * 12.0f, -dir, h, 12.0f)) zz.push_back({h.p, h.tri});
    }
    // estrela aguda no peito — também falhava
    std::vector<loopcut::Ctrl> star;
    for (int i = 0; i < 14; ++i) {
      float a = i / 14.0f * 6.2831853f, r = i % 2 ? 2.5f : 15.0f;
      Hit h;
      if (bvh.raycast(vec3(r * std::cos(a), -60, 72 + r * std::sin(a)), vec3(0, 1, 0), h)) star.push_back({h.p, h.tri});
    }
    CHECK(zz.size() == 8 && star.size() >= 13, "pontos dos laços %zu %zu", zz.size(), star.size());
    auto raw = [](const std::vector<loopcut::Ctrl>& q) { std::vector<vec3> P; for (auto& x : q) P.push_back(x.p); return P; };
    auto oldZ = surfaceLoopCut(doll, raw(zz));
    auto oldS = surfaceLoopCut(doll, raw(star));
    std::printf("  antigo: zigue-zague=%d (%s) estrela=%d (%s)\n", oldZ.ok, oldZ.error.c_str(), oldS.ok, oldS.error.c_str());
    CHECK(!oldZ.ok || !oldS.ok, "caso de regressão: o corte antigo (retas) falhava em pelo menos um laço agudo");
    auto good = [&](const loopcut::Result& r, const char* nm, bool vol = true) {
      CHECK(r.ok, "%s: %s | %s", nm, r.error.c_str(), r.hint.c_str());
      if (!r.ok) return;
      CHECK(r.pieceSolid && r.restSolid, "%s: partes fechadas", nm);
      std::string e1, e2;
      CHECK(boolean::isSolid(r.piece, &e1) && boolean::isSolid(r.rest, &e2), "%s: sólidas p/ booleanas %s %s", nm, e1.c_str(), e2.c_str());
      if (vol) CHECK(std::abs(r.piece.volume() + r.rest.volume() - dvol) < dvol * 3e-3, "%s: volume conservado %.1f+%.1f vs %.1f", nm, r.piece.volume(), r.rest.volume(), dvol);
    };
    loopcut::Params pr;  // padrão: pela superfície
    double t0 = now();
    auto rz = loopcut::compute(ctx, zz, pr);
    std::printf("  zigue-zague pela superfície em %.0f ms\n", (now() - t0) * 1000);
    good(rz, "zigue-zague (novo)");
    if (rz.ok) CHECK(rz.piece.volume() < rz.rest.volume() * 0.1, "recorte é a mão/antebraço");
    good(loopcut::compute(ctx, star, pr), "estrela aguda (novo)");
    // caminho reto = comportamento antigo intacto
    std::vector<vec3> ring;
    std::vector<loopcut::Ctrl> ringC;
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a);
      Hit h;
      if (bvh.raycast(c + axis * 8.0f + dir * 9.0f, -dir, h, 9.0f)) ringC.push_back({h.p, h.tri});
    }
    loopcut::Params ps; ps.path = loopcut::Path::Straight;
    auto rs = loopcut::compute(ctx, ringC, ps);
    auto ro = surfaceLoopCut(doll, raw(ringC));
    good(rs, "reto");
    CHECK(rs.ok && ro.ok && std::abs(rs.piece.volume() - ro.piece.volume()) < 1e-3, "reto = corte antigo (mesmo volume)");
    // molde (spline) + suavização
    loopcut::Params pm; pm.path = loopcut::Path::Smooth; pm.smooth = 0.8f;
    good(loopcut::compute(ctx, zz, pm), "molde suave");
    // tampas: abaulada para fora/dentro e seguindo os pontos
    loopcut::Params pd; pd.cap = loopcut::Cap::Dome; pd.bulge = 0.35f;
    auto rFlat = loopcut::compute(ctx, ringC, pr);
    auto rOut = loopcut::compute(ctx, ringC, pd);
    pd.bulge = -0.35f;
    auto rIn = loopcut::compute(ctx, ringC, pd);
    good(rOut, "domo +"); good(rIn, "domo −");
    if (rFlat.ok && rOut.ok && rIn.ok)
      CHECK(rOut.piece.volume() > rFlat.piece.volume() && rIn.piece.volume() < rFlat.piece.volume(), "bojo muda o volume no sentido certo %.1f < %.1f < %.1f",
            rIn.piece.volume(), rFlat.piece.volume(), rOut.piece.volume());
    CHECK(rOut.ok && rOut.cutter.triCount() > 50, "prévia da tampa disponível");
    pd.cap = loopcut::Cap::Follow; pd.bulge = 0;
    good(loopcut::compute(ctx, zz, pd), "tampa seguindo pontos");
    for (float b : {0.0f, 0.6f, -0.6f}) {
      auto cm = loopcut::makeCap(raw(ringC), axis, b == 0 ? loopcut::Cap::Flat : loopcut::Cap::Dome, b);
      CHECK(cm.ok && !cm.tris.empty(), "makeCap bojo %.1f", b);
    }
    // deslocamento (crescer/encolher)
    loopcut::Params po; po.offset = 1.5f;
    good(loopcut::compute(ctx, ringC, po), "deslocar +1.5");
    po.offset = -1.5f;
    good(loopcut::compute(ctx, ringC, po), "deslocar −1.5");
    // atravessar tudo / até profundidade / folga / lado
    loopcut::Params pt; pt.mode = loopcut::Mode::Through; pt.dir = vec3(0, -1, 0);
    auto rt = loopcut::compute(ctx, star, pt);
    good(rt, "atravessar tudo");
    pt.flip = true;
    auto rtf = loopcut::compute(ctx, star, pt);
    good(rtf, "atravessar invertido");
    if (rt.ok && rtf.ok) CHECK(std::abs(rt.piece.volume() - rtf.rest.volume()) < 1e-2, "inverter troca as partes");
    pt.flip = false; pt.kerf = 0.4f;
    auto rk = loopcut::compute(ctx, star, pt);
    good(rk, "folga 0.4", false);
    if (rk.ok && rt.ok) CHECK(rk.piece.volume() + rk.rest.volume() < rt.piece.volume() + rt.rest.volume() - 1e-3, "folga remove material");
    loopcut::Params pp; pp.mode = loopcut::Mode::Depth; pp.depth = 6; pp.dir = vec3(0, -1, 0);
    auto rd = loopcut::compute(ctx, star, pp);
    good(rd, "até profundidade 6");
    if (rd.ok && rt.ok) CHECK(rd.piece.volume() < rt.piece.volume(), "profundidade < atravessar");
    pp.bulge = 0.4f;
    good(loopcut::compute(ctx, star, pp), "profundidade com fundo abaulado");
    // linha aberta: faca curva que atravessa a peça
    std::vector<loopcut::Ctrl> line;
    for (int i = 0; i < 5; ++i) { Hit h; if (bvh.raycast(vec3(-12 + i * 6, -60, 60 + (i % 2) * 6), vec3(0, 1, 0), h)) line.push_back({h.p, h.tri}); }
    loopcut::Params pl; pl.closed = false; pl.mode = loopcut::Mode::Through;
    good(loopcut::compute(ctx, line, pl), "linha aberta atravessando");
    pl.mode = loopcut::Mode::Surface;
    auto rl = loopcut::compute(ctx, line, pl);
    CHECK(!rl.ok && !rl.hint.empty(), "linha aberta na superfície explica o motivo");
    // laço em 8: sem desembaraçar acusa o trecho; com desembaraçar corta
    std::vector<loopcut::Ctrl> eight;
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f;
      Hit h;
      if (bvh.raycast(vec3(10 * std::sin(a), -60, 72 + 6 * std::sin(2 * a)), vec3(0, 1, 0), h)) eight.push_back({h.p, h.tri});
    }
    loopcut::Params pu; pu.untangle = false;
    auto r8 = loopcut::compute(ctx, eight, pu);
    CHECK(!r8.ok && !r8.path.badSegs.empty() && !r8.path.marks.empty() && !r8.hint.empty(), "cruzamento destacado com dica");
    pu.untangle = true;
    auto r9 = loopcut::compute(ctx, eight, pu);
    good(r9, "laço em 8 desembaraçado");
    CHECK(r9.path.untangled > 0, "desembaraçou");
    // espelho (simetria em X): braço esquerdo
    auto mir = loopcut::mirrored(ctx, ringC, 0, 0.0f);
    CHECK(mir.size() == ringC.size(), "espelho mantém os pontos");
    auto rm = loopcut::compute(ctx, mir, pr);
    good(rm, "espelhado");
    if (rm.ok && rFlat.ok) CHECK(std::abs(rm.piece.volume() - rFlat.piece.volume()) < rFlat.piece.volume() * 0.1, "espelho ≈ mesmo volume");
    CHECK(!loopcut::hintFor("o contorno cruza a mesma aresta duas vezes", pr).empty(), "dica para erro");
    // caminho: pela superfície fica colado à malha
    auto path = loopcut::buildPath(ctx, zz, pr);
    float maxd = 0;
    for (auto& q : path.pts) { vec3 sp; ctx.closest(q, 5, &sp); maxd = std::max(maxd, glm::distance(sp, q)); }
    CHECK(path.ok && maxd < 1e-3f, "caminho na superfície (desvio %.5f)", maxd);
  }
  std::printf("== v1.4: vários contornos (recorte em sequência)\n");
  {
    auto dp = share(doll);
    Bvh bvh;
    bvh.build(dp);
    loopcut::Context ctx(dp);
    vec3 c(22, 0, 82);
    vec3 axis = vec3(glm::rotate(mat4(1), glm::radians(145.0f), vec3(0, 1, 0)) * glm::vec4(0, 0, 1, 0));
    vec3 u = glm::normalize(glm::cross(axis, vec3(0, 1, 0))), v = glm::cross(axis, u);
    std::vector<loopcut::Ctrl> armR, chest, chest2;
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a);
      Hit h;
      if (bvh.raycast(c + axis * 8.0f + dir * 9.0f, -dir, h, 9.0f)) armR.push_back({h.p, h.tri});
    }
    auto armL = loopcut::mirrored(ctx, armR, 0, 0.0f);
    for (int i = 0; i < 12; ++i) {
      float a = i / 12.0f * 6.2831853f, r = i % 2 ? 3.0f : 8.0f;
      Hit h;
      if (bvh.raycast(vec3(r * std::cos(a), -60, 66 + r * std::sin(a)), vec3(0, 1, 0), h)) chest.push_back({h.p, h.tri});
    }
    for (int i = 0; i < 10; ++i) {  // laço que sobrepõe a estrela
      float a = i / 10.0f * 6.2831853f;
      Hit h;
      if (bvh.raycast(vec3(5 + 6 * std::cos(a), -60, 66 + 6 * std::sin(a)), vec3(0, 1, 0), h)) chest2.push_back({h.p, h.tri});
    }
    CHECK(armR.size() == 12 && armL.size() == 12 && chest.size() == 12 && chest2.size() == 10, "pontos dos 3 contornos");
    loopcut::Params pA, pB, pC;
    pB.cap = loopcut::Cap::Dome; pB.bulge = 0.3f;                     // braço esquerdo abaulado
    pC.mode = loopcut::Mode::Depth; pC.depth = 4; pC.dir = vec3(0, -1, 0);  // rebaixo em estrela no peito
    std::vector<loopcut::Job> jobs = {{armR, pA, 0}, {armL, pB, 1}, {chest, pC, 2}};
    double t0 = now();
    auto m = loopcut::computeMany(ctx, jobs);
    std::printf("  3 contornos em %.0f ms\n", (now() - t0) * 1000);
    CHECK(m.ok, "3 contornos cortam: %s", m.error.c_str());
    CHECK(m.parts.size() == 4, "resto + 3 recortes (%zu peças)", m.parts.size());
    double vs = 0;
    bool allSolidP = true;
    for (auto& pt : m.parts) { vs += pt.mesh.volume(); allSolidP &= check(pt.mesh).watertight; }
    CHECK(allSolidP, "todas as peças fechadas");
    CHECK(std::abs(vs - dvol) < dvol * 4e-3, "volume conservado %.1f vs %.1f", vs, dvol);
    CHECK(m.parts.size() == 4 && m.parts[0].from == -1 && m.parts[1].from == 0 && m.parts[2].from == 1 && m.parts[3].from == 2, "ordem: resto, recortes 1-2-3");
    bool noOverlap = true;
    for (auto& o : m.overlap) noOverlap &= o.empty();
    CHECK(noOverlap, "contornos separados não acusam sobreposição");
    // só o selecionado (estrela)
    auto one = loopcut::computeMany(ctx, {jobs[2]});
    CHECK(one.ok && one.parts.size() == 2, "recortar só o selecionado: 2 peças");
    // um contorno só = igual ao corte simples
    auto single = loopcut::compute(ctx, armR, pA);
    auto many1 = loopcut::computeMany(ctx, {jobs[0]});
    CHECK(single.ok && many1.ok && many1.parts.size() == 2 && std::abs(many1.parts[1].mesh.volume() - single.piece.volume()) < 1e-3 &&
              std::abs(many1.parts[0].mesh.volume() - single.rest.volume()) < 1e-3, "um contorno: idêntico ao corte simples");
    // sobreposição: avisa e processa em sequência
    loopcut::Params pS;
    auto ov = loopcut::computeMany(ctx, {{chest, pS, 0}, {chest2, pS, 1}});
    std::printf("  sobreposição: ok=%d %s | avisos %zu\n", ov.ok, ov.error.c_str(), ov.overlap.size() > 1 ? ov.overlap[1].size() : 0);
    CHECK(ov.overlap.size() == 2 && !ov.overlap[1].empty(), "sobreposição detectada no contorno 2");
    if (ov.ok) {
      double v2 = 0;
      bool s2 = true;
      for (auto& pt : ov.parts) { v2 += pt.mesh.volume(); s2 &= check(pt.mesh).watertight; }
      CHECK(s2 && std::abs(v2 - dvol) < dvol * 4e-3, "sobrepostos em sequência: peças fechadas, volume conservado");
    } else CHECK(!ov.per[1].hint.empty() || !ov.per[0].hint.empty(), "sobreposição que falha explica o motivo");
    // manter só o resto no 1º: o 2º continua cortando o resto
    loopcut::Params pk; pk.keep = loopcut::Keep::Outside;
    auto kk = loopcut::computeMany(ctx, {{armR, pk, 0}, {chest, pC, 1}});
    CHECK(kk.ok && kk.parts.size() == 2, "manter só o resto no contorno 1 → resto + recorte 2 (%zu)", kk.parts.size());
    // contorno sobre parte descartada: erro claro
    loopcut::Params pi; pi.keep = loopcut::Keep::Outside;
    std::vector<loopcut::Ctrl> armR2;
    for (int i = 0; i < 10; ++i) {
      float a = i / 10.0f * 6.2831853f;
      vec3 dir = u * std::cos(a) + v * std::sin(a);
      Hit h;
      if (bvh.raycast(c + axis * 16.0f + dir * 9.0f, -dir, h, 9.0f)) armR2.push_back({h.p, h.tri});
    }
    auto dd = loopcut::computeMany(ctx, {{armR, pi, 0}, {armR2, pA, 1}});
    CHECK(!dd.ok && !dd.per[1].ok && !dd.per[1].hint.empty(), "contorno em parte descartada: motivo + dica (%s)", dd.per.size() > 1 ? dd.per[1].error.c_str() : "");
  }
  std::printf("== v1.5: fenda (recorte sem separar)\n");
  {
    auto box = [](vec3 lo, vec3 hi) {
      Mesh m;
      for (int k = 0; k < 8; ++k) m.V.push_back(vec3((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z));
      m.F = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
      return subdivide(subdivide(m, false), false);
    };
    auto ctrlsAt = [](const loopcut::Context& cx, const std::vector<vec3>& P) {
      std::vector<loopcut::Ctrl> c;
      for (auto& q : P) {
        vec3 sp;
        int t = cx.closest(q, 2.0f, &sp);
        if (t >= 0) c.push_back({sp, t});
      }
      return c;
    };
    // a) "braços colados": dois blocos encostados (viram um sólido); fenda entre eles até perto do ombro
    Mesh A = box(vec3(0, 0, 0), vec3(10, 10, 40)), B = box(vec3(10, 0, 0), vec3(20, 10, 40));
    auto U = boolean::unionAll({&A, &B});
    CHECK(U.ok && components(U.mesh) == 1 && check(U.mesh).watertight, "braços encostados = 1 sólido");
    auto up = share(U.mesh);
    loopcut::Context cu(up);
    auto c1 = ctrlsAt(cu, {vec3(10, 0, 1), vec3(10, 0, 10), vec3(10, 0, 19), vec3(10, 0, 28)});
    loopcut::Params ps;
    ps.slit = true; ps.closed = false; ps.mode = loopcut::Mode::Through; ps.dir = vec3(0, 1, 0);
    ps.slitGap = 0.2f; ps.slitMarginA = -3; ps.slitRound = false; ps.path = loopcut::Path::Straight;
    auto r1 = loopcut::compute(cu, c1, ps);
    double v0 = U.mesh.volume(), dv1 = r1.ok ? v0 - r1.rest.volume() : 0;
    std::printf("  braços: ok=%d %s | componentes %d→%d | removido %.1f mm³ (esperado ~56)\n", r1.ok, r1.error.c_str(), r1.compBefore, r1.compAfter, dv1);
    CHECK(c1.size() == 4 && r1.ok && r1.slit && !r1.separates && r1.compAfter == 1, "fenda entre os braços: continua 1 peça");
    CHECK(r1.ok && r1.restSolid && check(r1.rest).watertight, "peça com fenda fechada (faces dos dois lados tampadas)");
    CHECK(r1.ok && std::abs(dv1 - 56.0) < 56.0 * 0.15, "volume removido ≈ área × folga (%.1f)", dv1);
    CHECK(r1.ok && std::abs(r1.piece.volume() - dv1) < 1.0, "material removido = lâmina da prévia");
    {  // o ponto no meio da fenda ficou vazio (as faces dos braços estão separadas)
      Bvh bv;
      bv.build(share(r1.rest));
      Hit h1, h2;
      bool a = bv.raycast(vec3(5, 5, 15), vec3(1, 0, 0), h1, 20);
      bool b = bv.raycast(vec3(15, 5, 15), vec3(-1, 0, 0), h2, 20);
      CHECK(a && b && h1.p.x < 10 && h2.p.x > 10 && h2.p.x - h1.p.x > 0.15f && h2.p.x - h1.p.x < 0.25f,
            "faces individuais com folga de %.2f mm entre os braços", (a && b) ? h2.p.x - h1.p.x : -1.0f);
    }
    // b) "faca" que fatia metade da peça: a outra metade continua junta
    Mesh K = box(vec3(0, 0, 0), vec3(40, 20, 20));
    auto kp = share(K);
    loopcut::Context ck(kp);
    auto c2 = ctrlsAt(ck, {vec3(1, 10, 20), vec3(7, 10, 20), vec3(13, 10, 20), vec3(20, 10, 20)});
    loopcut::Params pk = ps;
    pk.dir = vec3(0, 0, 1);
    auto r2 = loopcut::compute(ck, c2, pk);
    double dv2 = r2.ok ? K.volume() - r2.rest.volume() : 0;
    std::printf("  meia faca: ok=%d %s | removido %.1f mm³ (área 400 × 0.2 = 80)\n", r2.ok, r2.error.c_str(), dv2);
    CHECK(r2.ok && !r2.separates && components(r2.rest) == 1 && check(r2.rest).watertight, "meia faca: peça continua inteira e fechada");
    CHECK(r2.ok && std::abs(dv2 - 80.0) < 80.0 * 0.12, "meia faca: volume cai ≈ área × espessura (%.1f)", dv2);
    // folga ajustável
    loopcut::Params pk2 = pk;
    pk2.slitGap = 0.5f;
    auto r2b = loopcut::compute(ck, c2, pk2);
    double dv2b = r2b.ok ? K.volume() - r2b.rest.volume() : 0;
    CHECK(r2b.ok && std::abs(dv2b - 200.0) < 200.0 * 0.12, "folga da fenda 0,5 mm: remove %.1f mm³ (~200)", dv2b);
    // ponta arredondada com alívio: remove um pouco mais e continua unida
    loopcut::Params pk3 = pk;
    pk3.slitRound = true; pk3.slitRelief = 1.0f;
    auto r2c = loopcut::compute(ck, c2, pk3);
    double dv2c = r2c.ok ? K.volume() - r2c.rest.volume() : 0;
    CHECK(r2c.ok && !r2c.separates && check(r2c.rest).watertight && dv2c > dv2 + 20, "ponta arredondada com alívio (%.1f mm³)", dv2c);
    // profundidade: só 6 mm a partir da superfície
    loopcut::Params pk4 = pk;
    pk4.mode = loopcut::Mode::Depth; pk4.depth = 6;
    auto r2d = loopcut::compute(ck, c2, pk4);
    double dv2d = r2d.ok ? K.volume() - r2d.rest.volume() : 0;
    CHECK(r2d.ok && !r2d.separates && std::abs(dv2d - 0.2 * 20 * 6) < 0.2 * 20 * 6 * 0.2, "fenda até 6 mm de profundidade (%.1f mm³ ~24)", dv2d);
    // c) faca inteira separaria: avisa e "manter unido" reduz até ficar inteira
    auto c3 = ctrlsAt(ck, {vec3(1, 10, 20), vec3(20, 10, 20), vec3(39, 10, 20)});
    loopcut::Params pf = pk;
    pf.slitMarginB = -3;
    auto r3 = loopcut::compute(ck, c3, pf);
    CHECK(r3.ok && r3.separates && r3.compAfter == 2 && !r3.notes.empty(), "fenda de ponta a ponta: detecta que separaria (%d partes)", r3.compAfter);
    auto mj = loopcut::computeMany(ck, {{c3, pf, 0}});
    CHECK(!mj.ok && mj.error.find("separaria") != std::string::npos, "recortar bloqueado com “manter unido”: %s", mj.error.c_str());
    auto fit = loopcut::fitJoined(ck, c3, pf);
    std::printf("  manter unido: %s\n", fit.note.c_str());
    CHECK(fit.ok && !fit.result.separates && components(fit.result.rest) == 1, "reduzir até ficar unido: %s", fit.note.c_str());
    // d) fenda + corte normal juntos (um passo)
    auto c4 = ctrlsAt(ck, {vec3(28, 4, 20), vec3(36, 4, 20), vec3(36, 16, 20), vec3(28, 16, 20)});
    loopcut::Params pc;
    pc.mode = loopcut::Mode::Through; pc.dir = vec3(0, 0, 1); pc.path = loopcut::Path::Straight;
    auto mm = loopcut::computeMany(ck, {{c2, pk, 0}, {c4, pc, 1}});
    double vt = 0;
    for (auto& pt : mm.parts) vt += pt.mesh.volume();
    CHECK(mm.ok && mm.parts.size() == 2 && mm.slabs.size() == 1 && std::abs(vt + dv2 - K.volume()) < 2.0,
          "fenda + corte normal juntos: %zu peças, 1 lâmina, volume ok", mm.parts.size());
  }
  std::printf("== v1.6: progresso e cancelamento da prévia\n");
  {
    Mesh K = refineUniform(prims::box(vec3(40)), 3.0f);
    loopcut::Context ck(std::make_shared<Mesh>(K));
    auto ctrlsAt = [&](const std::vector<vec3>& ps) {
      std::vector<loopcut::Ctrl> c;
      for (auto& p : ps) { vec3 sp; int t = ck.closest(p, 50, &sp); c.push_back({sp, t}); }
      return c;
    };
    loopcut::Params pc;
    pc.mode = loopcut::Mode::Through; pc.dir = vec3(0, 0, 1); pc.path = loopcut::Path::Straight;
    auto a = ctrlsAt({vec3(-16, -16, 20), vec3(-8, -16, 20), vec3(-8, -8, 20), vec3(-16, -8, 20)});
    auto b = ctrlsAt({vec3(8, 8, 20), vec3(16, 8, 20), vec3(16, 16, 20), vec3(8, 16, 20)});
    std::vector<std::pair<int, int>> calls;
    auto all = loopcut::computeMany(ck, {{a, pc, 0}, {b, pc, 1}}, {}, [&](int k, int n) { calls.push_back({k, n}); return true; });
    CHECK(all.ok && !all.cancelled && calls.size() == 2 && calls[0] == std::make_pair(0, 2) && calls[1] == std::make_pair(1, 2) && all.parts.size() == 3,
          "progresso chamado antes de cada contorno (%zu chamadas) e o resultado sai igual", calls.size());
    auto cut = loopcut::computeMany(ck, {{a, pc, 0}, {b, pc, 1}}, {}, [&](int k, int) { return k < 1; });
    CHECK(!cut.ok && cut.cancelled && cut.parts.empty(), "devolver false cancela no meio (cancelado, sem peças)");
  }
  std::printf("== pincel (região pintada)\n");
  {
    Mesh m = refineUniform(prims::box(vec3(40)), 3.0f);
    std::vector<uint8_t> sel(m.V.size(), 0);
    for (size_t i = 0; i < m.V.size(); ++i) if (m.V[i].z > 12) sel[i] = 1;  // topo + faixa
    auto r = brushRegionCut(m, sel);
    CHECK(r.ok && solid(r.piece, "pincel a") && solid(r.rest, "pincel b"), "%s", r.error.c_str());
    std::vector<uint8_t> none(m.V.size(), 0);
    CHECK(!brushRegionCut(m, none).ok, "sem pintura não corta");
  }
  std::printf("== encaixes\n");
  {
    cuts::Plane p;
    p.xform = glm::translate(mat4(1), vec3(0, 0, 60));
    auto r = cuts::planeCut(doll, p);
    for (auto shape : {ConnShape::Cylinder, ConnShape::Square, ConnShape::Hex, ConnShape::Cone}) {
      Connector c;
      c.p = vec3(0, 0, 60); c.n = vec3(0, 0, -1);  // pino na parte de cima, entra na de baixo
      c.shape = shape; c.size = 6; c.depth = 8; c.clearance = 0.2f;
      auto cr = applyConnectors(r.a, r.b, {c});
      CHECK(cr.ok && solid(cr.pin, "pino") && solid(cr.hole, "furo"), "%s", cr.error.c_str());
      auto inter = boolean::run(cr.pin, cr.hole, boolean::Op::Intersect);
      CHECK(inter.ok && inter.mesh.volume() < 1e-3, "pino não colide com o furo (folga) %.5f", inter.mesh.volume());
      CHECK(cr.pin.volume() > r.a.volume(), "pino adicionado");
      CHECK(cr.hole.volume() < r.b.volume(), "furo subtraído");
    }
    Connector d; d.p = vec3(0, 0, 60); d.n = vec3(0, 0, -1); d.mode = ConnMode::Dowel;
    auto dr = applyConnectors(r.a, r.b, {d});
    CHECK(dr.ok && dr.dowels.size() == 1 && solid(dr.dowels[0], "pino solto"), "");
    auto i1 = boolean::run(dr.dowels[0], dr.pin, boolean::Op::Intersect);
    CHECK(i1.ok && i1.mesh.volume() < 1e-3, "pino solto cabe com folga");
  }
  std::printf("== encaixes editáveis (v3.1)\n");
  {
    cuts::Plane p;
    p.xform = glm::translate(mat4(1), vec3(0, 0, 60));
    auto r = cuts::planeCut(doll, p);  // a = cima, b = baixo
    // clique na face de corte da peça de baixo (normal para fora = +Z)
    ConnObj proto;
    proto.sizeX = proto.sizeY = 6; proto.above = 8; proto.below = 5;
    ConnObj c0 = connectorAt(vec3(0, 0, 60), vec3(0, 0, 1), proto);
    CHECK(glm::length(c0.rot[2] - vec3(0, 0, 1)) < 1e-5f && std::abs(glm::dot(c0.rot[0], c0.rot[2])) < 1e-5f, "encaixe alinhado à normal da face");
    CHECK(solid(connObjMesh(c0), "malha do encaixe"), "");
    for (auto shape : {ConnShape::Cylinder, ConnShape::Square, ConnShape::Hex, ConnShape::Cone, ConnShape::Sphere}) {
      ConnObj c = c0;
      c.shape = shape;
      if (shape == ConnShape::Square) { c.sizeX = 6; c.sizeY = 4; }
      c.rot = mat3(glm::rotate(mat4(1), 0.4f, vec3(0, 0, 1))) * c.rot;  // girado
      ConnObj c2 = c;
      c2.pos += vec3(0, 6, 0);
      auto pr = connApplyPair(r.b, r.a, {c, c2}, 0.2f, false);
      CHECK(pr.ok && solid(pr.a, "pino (baixo)") && solid(pr.b, "encaixada (cima)"), "par forma %d: %s", int(shape), pr.error.c_str());
      if (!pr.ok) continue;
      auto inter = boolean::run(pr.a, pr.b, boolean::Op::Intersect);
      CHECK(inter.ok && inter.mesh.volume() < 1e-3, "par forma %d: sem sobreposição (%.5f mm³)", int(shape), inter.ok ? inter.mesh.volume() : -1.0);
      double added = pr.a.volume() - r.b.volume(), removed = r.a.volume() - pr.b.volume();
      CHECK(added > 1 && removed > added * 1.02, "par forma %d: folga (adicionado %.1f, removido %.1f mm³)", int(shape), added, removed);
    }
    {
      auto lr = connApplyPair(r.b, r.a, {c0}, 0.2f, true);
      CHECK(lr.ok && lr.loose.size() == 1 && solid(lr.a, "furo a") && solid(lr.b, "furo b") && solid(lr.loose[0], "pino solto"), "pino solto: %s", lr.error.c_str());
      if (lr.ok) {
        auto i1 = boolean::run(lr.loose[0], lr.a, boolean::Op::Intersect), i2 = boolean::run(lr.loose[0], lr.b, boolean::Op::Intersect);
        CHECK(i1.ok && i2.ok && i1.mesh.volume() < 1e-3 && i2.mesh.volume() < 1e-3, "pino solto cabe com folga nas duas");
      }
    }
    // livre: adicionar e subtrair numa peça só (peito do boneco, visto de frente)
    Bvh bvh;
    auto dp = share(doll);
    bvh.build(dp);
    Hit h;
    CHECK(bvh.raycast(vec3(0, -100, 75), vec3(0, 1, 0), h), "raio no peito");
    vec3 n = doll.faceNormal(h.tri);
    ConnObj f = connectorAt(h.p, n, proto);
    auto add = connApplyFree(doll, {f}, false, 0);
    CHECK(add.ok && solid(add.mesh, "livre +") && add.mesh.volume() > doll.volume() + 10, "livre: adicionar (%.0f → %.0f)", doll.volume(), add.ok ? add.mesh.volume() : 0.0);
    f.shape = ConnShape::Hex;
    auto sub = connApplyFree(doll, {f}, true, 0.2f);
    CHECK(sub.ok && solid(sub.mesh, "livre -") && sub.mesh.volume() < doll.volume() - 10, "livre: subtrair (furo)");
  }
  std::printf("== verificação / reparo\n");
  {
    Mesh b = prims::box(vec3(10));
    Mesh broken = b;
    broken.F.resize(broken.F.size() - 6);  // remove uma face inteira
    std::swap(broken.F[0], broken.F[1]);    // inverte um triângulo
    auto rep = check(broken);
    CHECK(!rep.watertight && rep.holes >= 1, "detecta buraco");
    std::vector<std::string> log;
    Mesh fixed = repair(broken, log);
    CHECK(solid(fixed, "reparado"), "");
    CHECK(std::abs(fixed.volume() - 1000) < 1e-2, "volume após reparo %.3f", fixed.volume());
    for (auto& l : log) std::printf("  log: %s\n", l.c_str());
    // sopa de triângulos (STL) soldada
    Mesh soup;
    for (size_t t = 0; t < b.triCount(); ++t) for (int k = 0; k < 3; ++k) soup.V.push_back(b.v(t, k));
    for (uint32_t i = 0; i < soup.V.size(); ++i) soup.F.push_back(i);
    CHECK(solid(repair(soup, log), "sopa"), "");
  }
  std::printf("== subdivisão e escultura\n");
  {
    Mesh s = subdivide(prims::box(vec3(10)), true);
    CHECK(solid(s, "subdiv") && s.triCount() == 48, "");
    Mesh d2 = subdivide(doll, true);
    CHECK(solid(d2, "subdiv boneco") && d2.triCount() == doll.triCount() * 4, "");
    Mesh fl = subdivide(prims::box(vec3(10)), false);
    CHECK(std::abs(fl.volume() - 1000) < 1e-3, "subdivisão plana mantém forma");
    Mesh hi = refineUniform(doll, 1.0f);
    CHECK(solid(hi, "alta res") && hi.triCount() > doll.triCount() && std::abs(hi.volume() - dvol) < 1e-3 * dvol, "alta resolução");
    SculptSession ss;
    ss.begin(doll, 4);
    vec3 c(0, -10, 75);
    Bvh bv; bv.build(share(doll)); Hit h;
    bv.raycast(vec3(0, -50, 75), vec3(0, 1, 0), h);
    double tsc = now();
    ss.strokeBegin(h.p, 5, true);
    for (int i = 0; i < 20; ++i) ss.dab(SculptBrush::Draw, h.p + vec3(i * 0.3f, 0, 0), h.n, 5, 0.5f, false, true);
    for (int i = 0; i < 5; ++i) ss.dab(SculptBrush::Smooth, h.p, h.n, 5, 0.5f, false, false);
    ss.strokeBegin(h.p, 5, false);
    ss.grab(h.n * 3.0f, false);
    std::printf("  escultura em %.0f ms (%zu tris)\n", (now() - tsc) * 1000, ss.mesh().triCount());
    CHECK(check(ss.mesh()).watertight, "escultura mantém malha fechada");
    CHECK(ss.mesh().volume() > dvol, "desenhar aumentou o volume");
    (void)c;
  }
  std::printf("== importar / exportar\n");
  {
    std::vector<io::Part> parts{{"bone co", doll}, {"cubo", prims::box(vec3(10), glm::translate(mat4(1), vec3(60, 0, 0)))}};
    using F = io::Format;
    for (F f : {F::StlBinary, F::StlAscii, F::Obj, F::Ply, F::ThreeMF, F::Glb}) {
      std::string bytes, err;
      bool ok = io::exportBytes(parts, f, bytes, &err);
      CHECK(ok && !bytes.empty(), "export %s", io::formatExt(f));
      auto r = io::importBytes(bytes, io::formatExt(f), "teste");
      CHECK(r.ok, "import %s: %s", io::formatExt(f), r.error.c_str());
      size_t tris = 0; double vol = 0;
      for (auto& p : r.parts) { tris += p.mesh.triCount(); vol += p.mesh.volume(); }
      double want = dvol + 1000;
      CHECK(tris == doll.triCount() + 12, "%s tris %zu", io::formatExt(f), tris);
      CHECK(std::abs(vol - want) < want * 1e-3, "%s vol %.2f vs %.2f", io::formatExt(f), vol, want);
      if (f != F::StlBinary && f != F::StlAscii && f != F::Ply) CHECK(r.parts.size() == 2, "%s mantém peças (%zu)", io::formatExt(f), r.parts.size());
      std::printf("  %-4s %s %8zu bytes ok\n", io::formatExt(f), f == F::StlAscii ? "ascii" : "     ", bytes.size());
    }
    CHECK(!io::importBytes("lixo", "stl", "x").ok, "rejeita arquivo inválido");
  }

  std::printf("== nomes de arquivo (exportação em lote)\n");
  {
    using namespace names;
    CHECK(sanitize("Braço <esq>: v2?") == "Braço _esq__ v2_", "%s", sanitize("Braço <esq>: v2?").c_str());
    CHECK(sanitize("a/b\\c|d*e\"f") == "a_b_c_d_e_f", "barras e símbolos");
    CHECK(sanitize(std::string("tab\there\x01")) == "tab_here_", "controle");
    CHECK(sanitize("  peça final.  . ") == "peça final", "espaços/pontos no fim: [%s]", sanitize("  peça final.  . ").c_str());
    CHECK(sanitize("CON") == "_CON" && sanitize("nul") == "_nul" && sanitize("com3") == "_com3" && sanitize("LPT9") == "_LPT9", "reservados");
    CHECK(sanitize("con.stl") == "_con.stl" && sanitize("Console") == "Console" && sanitize("COM10") == "COM10", "reservados com extensão / parecidos");
    CHECK(sanitize("") == "peca" && sanitize("   ") == "peca" && sanitize("???") == "peca" && sanitize("...") == "peca", "vazio");
    CHECK(sanitize("", "Pasta") == "Pasta", "fallback");
    std::string longName(300, 'x');
    longName += "ção";
    CHECK(sanitize(longName).size() <= 120, "limite de tamanho");
    std::string cut = sanitize(std::string(119, 'a') + "ç");  // ç = 2 bytes: não pode partir ao meio
    CHECK(cut.size() == 119, "corta sem partir UTF-8 (%zu)", cut.size());
    std::set<std::string> used;
    CHECK(uniqueName("Peça", "stl", used) == "Peça.stl", "único 1");
    CHECK(uniqueName("Peça", "stl", used) == "Peça (2).stl", "duplicado 2");
    CHECK(uniqueName("peça", "stl", used) == "peça (3).stl", "duplicado sem diferenciar maiúsculas");
    CHECK(uniqueName("Outra", "", used) == "Outra" && uniqueName("OUTRA", "", used) == "OUTRA (2)", "pastas");
  }
  std::printf("== projeto (.fractomi)\n");
  {
    project::Data d;
    d.meta["app"] = "Fractomi teste";
    d.folders.push_back({7, "Braços", 0, 0, true, false, true});
    d.folders.push_back({8, "Mão <dir>", 7, 1, false, true, false});
    d.parts.push_back({1, "Corpo", 0xff3366ccu, 0, 1, true, false, share(doll)});
    d.parts.push_back({2, "Cubo", 0x80112233u, 8, 0, false, true, share(prims::box(vec3(10)))});
    ConnObj c;
    c.pos = vec3(1, 2, 3);
    c.shape = ConnShape::Hex;
    c.sizeX = 7.5f;
    c.rot = mat3(glm::rotate(mat4(1), 0.5f, vec3(0, 0, 1)));
    d.connectors.push_back(c);
    for (bool z : {true, false}) {
      std::string bytes, err;
      double t1 = now();
      CHECK(project::save(d, bytes, &err, z), "salvar %s", err.c_str());
      project::Data e;
      CHECK(project::load(bytes, e, &err), "abrir %s", err.c_str());
      std::printf("  projeto %s: %zu bytes, ida e volta em %.0f ms\n", z ? "compactado" : "bruto   ", bytes.size(), (now() - t1) * 1000);
      CHECK(e.parts.size() == 2 && e.folders.size() == 2 && e.connectors.size() == 1, "contagens");
      if (e.parts.size() == 2 && e.folders.size() == 2 && e.connectors.size() == 1) {
        CHECK(e.parts[0].mesh->V == doll.V && e.parts[0].mesh->F == doll.F, "malha idêntica");
        CHECK(e.parts[1].name == "Cubo" && e.parts[1].rgba == 0x80112233u && e.parts[1].folder == 8 && !e.parts[1].visible && e.parts[1].locked, "atributos da peça");
        CHECK(e.folders[1].name == "Mão <dir>" && e.folders[1].parent == 7 && !e.folders[1].visible && e.folders[1].locked && e.folders[0].collapsed, "pastas");
        CHECK(e.connectors[0].shape == ConnShape::Hex && e.connectors[0].sizeX == 7.5f && e.connectors[0].pos == c.pos && e.connectors[0].rot == c.rot, "encaixe");
        CHECK(e.meta["app"] == "Fractomi teste", "metadados");
      }
      if (z) {
        std::string bad = bytes;
        bad[bad.size() / 2] ^= 0x5a;
        project::Data x;
        CHECK(!project::load(bad, x, &err), "detecta corrupção");
        CHECK(!project::load(bytes.substr(0, bytes.size() / 3), x, &err), "detecta arquivo truncado");
        std::string newer = bytes;
        newer[8] = 99;
        CHECK(!project::load(newer, x, &err) && err.find("mais nova") != std::string::npos, "recusa versão futura");
      }
    }
    project::Data x;
    CHECK(!project::load("solid stl", x), "rejeita arquivo que não é projeto");
    project::Data cyc;  // pasta-mãe inexistente e ciclo são corrigidos
    cyc.folders = {{1, "a", 2, 0}, {2, "b", 1, 0}, {3, "c", 99, 0}};
    cyc.parts.push_back({1, "p", 0, 42, 0, true, false, share(prims::box(vec3(1)))});
    std::string b2;
    project::save(cyc, b2);
    project::load(b2, x);
    bool rootOk = x.parts.size() == 1 && x.parts[0].folder == 0;
    int roots = 0;
    for (auto& f : x.folders) roots += f.parent == 0;
    CHECK(rootOk && roots >= 2, "referências inválidas vão para a raiz (%d)", roots);
  }

  std::printf("== formas (Adicionar)\n");
  {
    using namespace shapes;
    for (int k = 0; k < int(Kind::Count); ++k) {
      Params p = defaults(Kind(k));
      std::string w;
      Mesh m = make(p, &w);
      bool sol = producesSolid(p);
      if (sol) {
        CHECK(solid(m, kindName(Kind(k))), "%s fechado", kindName(Kind(k)));
        CHECK(w.empty(), "%s sem aviso (%s)", kindName(Kind(k)), w.c_str());
        auto b = m.bbox();
        CHECK(std::abs(b.lo.z) < 1e-4f, "%s apoiado em z=0 (%.4f)", kindName(Kind(k)), b.lo.z);
      } else {
        auto r = check(m);
        CHECK(!r.watertight && !w.empty(), "%s aberto avisa", kindName(Kind(k)));
      }
    }
    Params c = defaults(Kind::Cube);
    c.size = vec3(10, 20, 30);
    c.segX = 3; c.segY = 2; c.segZ = 4;
    Mesh cube = make(c);
    CHECK(solid(cube, "cubo subdividido") && std::abs(cube.volume() - 6000) < 0.05, "cubo subdividido vol %.3f", cube.volume());
    CHECK(cube.triCount() == size_t(2 * 2 * (3 * 2 + 2 * 4 + 3 * 4)), "tris do cubo subdividido %zu", cube.triCount());
    Params cy = defaults(Kind::Cylinder);
    cy.radius = 5; cy.depth = 10; cy.vertices = 64;
    for (int cap = 0; cap < 2; ++cap) {
      cy.cap = Cap(cap);
      Mesh m = make(cy);
      double exact = 3.14159265 * 25 * 10, poly = 0.5 * 64 * 25 * std::sin(2 * 3.14159265 / 64) * 10;
      CHECK(solid(m, "cilindro") && std::abs(m.volume() - poly) < 0.01 && m.volume() < exact, "cilindro tampa %d vol %.3f", cap, m.volume());
    }
    cy.cap = Cap::None;
    CHECK(!producesSolid(cy) && !check(make(cy)).watertight, "cilindro sem tampa é aberto");
    Params sp = defaults(Kind::UVSphere);
    sp.radius = 10; sp.vertices = 96; sp.rings = 48;
    Mesh sm = make(sp);
    CHECK(solid(sm, "esfera") && std::abs(sm.volume() - 4188.79) / 4188.79 < 0.01, "esfera vol %.1f", sm.volume());
    Params ic = defaults(Kind::IcoSphere);
    ic.subdiv = 4; ic.radius = 10;
    Mesh im = make(ic);
    CHECK(solid(im, "icosfera") && im.triCount() == 20u * 256u && std::abs(im.volume() - 4188.79) / 4188.79 < 0.01, "icosfera %zu tri vol %.1f", im.triCount(), im.volume());
    Params to = defaults(Kind::Torus);
    to.major = 20; to.minor = 5; to.vertices = 128; to.rings = 64;
    Mesh tm = make(to);
    double tv = 2 * 3.14159265 * 3.14159265 * 20 * 25;
    CHECK(solid(tm, "toro") && std::abs(tm.volume() - tv) / tv < 0.01, "toro vol %.1f/%.1f", tm.volume(), tv);
    to.minor = 30;
    std::string w;
    CHECK(solid(make(to, &w), "toro ajustado") && !w.empty(), "toro com raio menor grande é ajustado com aviso");
    Params tu = defaults(Kind::Tube);
    tu.radius = 10; tu.inner = 8; tu.depth = 5; tu.vertices = 128;
    Mesh tb = make(tu);
    CHECK(solid(tb, "tubo") && std::abs(tb.volume() - 3.14159265 * 36 * 5) / (3.14159265 * 36 * 5) < 0.01, "tubo vol %.1f", tb.volume());
    Params ci = defaults(Kind::Circle);
    ci.ring = true; ci.thickness = 2;
    CHECK(solid(make(ci), "arruela"), "arruela (anel com espessura)");
    ci.thickness = 0;
    CHECK(!check(make(ci)).watertight, "anel sem espessura é superfície");
    Params pl = defaults(Kind::Plane);
    pl.thickness = 3; pl.segX = 4; pl.segY = 5;
    CHECK(solid(make(pl), "placa"), "plano com espessura vira placa");
    Params py = defaults(Kind::Pyramid);
    py.size = vec3(10, 20, 9);
    Mesh pm = make(py);
    CHECK(solid(pm, "pirâmide") && std::abs(pm.volume() - 600) < 0.01 && std::abs(pm.bbox().size().x - 10) < 1e-4f, "pirâmide retangular vol %.3f", pm.volume());
    Params ca = defaults(Kind::Capsule);
    Mesh cm = make(ca);
    CHECK(std::abs(cm.bbox().size().z - ca.depth) < 1e-3f, "cápsula com comprimento total");
    auto u = boolean::run(make(defaults(Kind::Cube)), make(defaults(Kind::Cylinder)).transformed(glm::translate(mat4(1), vec3(8, 0, 5))), boolean::Op::Union);
    CHECK(u.ok && solid(u.mesh, "cubo ∪ cilindro"), "formas funcionam nas booleanas");
  }

  std::printf("== modo de edição\n");
  {
    using namespace edit;
    Mesh box = prims::box(vec3(10));
    auto g = planarGroups(box);
    int ng = *std::max_element(g.begin(), g.end()) + 1;
    CHECK(ng == 6, "cubo tem 6 faces (%d)", ng);
    CHECK(polyEdges(box, g).size() == 12, "cubo tem 12 arestas visíveis (%zu)", polyEdges(box, g).size());
    // face de cima
    int top = -1;
    for (size_t t = 0; t < box.triCount(); ++t) if (box.faceNormal(t).z > 0.9f) top = g[t];
    auto topTris = trisOfGroups(g, {top});
    CHECK(topTris.size() == 2, "face de cima = 2 triângulos");
    auto ex = extrude(box, g, topTris, 5);
    CHECK(ex.ok && solid(ex.mesh, "extrusão") && std::abs(ex.mesh.volume() - 1500) < 0.01, "extrudar face +5 mm: vol %.2f", ex.mesh.volume());
    CHECK(ex.selVerts.size() == 4 && std::abs(ex.normal.z - 1) < 1e-5f, "extrusão seleciona os 4 vértices novos");
    int ng2 = *std::max_element(ex.groups.begin(), ex.groups.end()) + 1;
    CHECK(ng2 == 10, "extrusão cria 4 paredes (faces: %d)", ng2);
    auto ex0 = extrude(box, g, topTris, 0);
    Mesh moved = transformVerts(ex0.mesh, ex0.selVerts, glm::translate(mat4(1), ex0.normal * 3.0f));
    CHECK(solid(moved, "extrusão + mover") && std::abs(moved.volume() - 1300) < 0.01, "extrusão 0 + mover pela normal (vol %.2f)", moved.volume());
    auto sd = subdivide(box, g, topTris);
    int ng3 = *std::max_element(sd.groups.begin(), sd.groups.end()) + 1;
    CHECK(sd.ok && solid(sd.mesh, "subdividir") && std::abs(sd.mesh.volume() - 1000) < 0.01 && ng3 == 9, "subdividir face: 4 quadriláteros, sem fendas (faces %d)", ng3);
    std::vector<uint32_t> all(box.triCount());
    for (size_t i = 0; i < all.size(); ++i) all[i] = uint32_t(i);
    auto sd2 = subdivide(box, g, all);
    int ng4 = *std::max_element(sd2.groups.begin(), sd2.groups.end()) + 1;
    CHECK(sd2.ok && solid(sd2.mesh, "subdividir tudo") && ng4 == 24 && sd2.mesh.triCount() == 48, "subdividir o cubo inteiro: 24 faces, 48 tri");
    // faca atravessando a face de cima em x = 1
    KnifePlane kp{vec3(1, 0, 0), 1.0f, vec3(1, -6, 10), vec3(1, 6, 10)};
    std::vector<uint8_t> allow(box.triCount(), 0);
    for (uint32_t t : topTris) allow[t] = 1;
    auto kn = knife(box, g, kp, &allow, -1);
    int ng5 = kn.ok ? *std::max_element(kn.groups.begin(), kn.groups.end()) + 1 : 0;
    CHECK(kn.ok && solid(kn.mesh, "faca") && ng5 == 7 && kn.selVerts.size() >= 2, "faca divide a face de cima em 2 (faces %d, novos %zu)", ng5, kn.selVerts.size());
    {  // pontos exatamente nas quinas da face: só ela é dividida (as vizinhas que só encostam ficam inteiras)
      AABB bb = box.bbox();
      KnifePlane kc{vec3(1, 0, 0), 1.0f, vec3(1, bb.lo.y, bb.hi.z), vec3(1, bb.hi.y, bb.hi.z)};
      auto kq = knife(box, g, kc, nullptr, int(topTris[0]));
      int ngq = kq.ok ? *std::max_element(kq.groups.begin(), kq.groups.end()) + 1 : 0;
      CHECK(kq.ok && solid(kq.mesh, "faca nas quinas") && ngq == 7, "faca de borda a borda divide só a face clicada (faces %d)", ngq);
    }
    auto knAll = knife(box, g, KnifePlane{vec3(0, 0, 1), 4.0f, vec3(0), vec3(0)}, nullptr, -1);
    int ng6 = knAll.ok ? *std::max_element(knAll.groups.begin(), knAll.groups.end()) + 1 : 0;
    CHECK(knAll.ok && solid(knAll.mesh, "faca em volta") && ng6 == 10, "faca em volta do cubo: 4 laterais divididas (faces %d)", ng6);
    // ligar vértices opostos da face de cima pela outra diagonal
    std::vector<uint32_t> tv = vertsOfTris(box, topTris);
    uint32_t va = tv[0], vb = tv[0];
    for (uint32_t v : tv) {
      bool edge = false;
      for (size_t t = 0; t < box.triCount(); ++t)
        for (int k = 0; k < 3; ++k)
          if ((box.F[3 * t + k] == va && box.F[3 * t + (k + 1) % 3] == v) || (box.F[3 * t + k] == v && box.F[3 * t + (k + 1) % 3] == va)) edge = true;
      if (v != va && !edge) vb = v;
    }
    auto cn = connect(box, g, va, vb);
    CHECK(!cn.ok, "ligar vértices já ligados (diagonal) recusa: %s", cn.error.c_str());
    auto kd = knife(box, g, kp, &allow, -1);
    auto cn2 = connect(kd.mesh, kd.groups, kd.selVerts[0], vertsOfTris(kd.mesh, trisOfGroups(kd.groups, {kd.groups[0]}))[0]);
    (void)cn2;
    // ligar dois vértices novos de lados opostos de uma face subdividida
    auto sub = subdivide(box, g, topTris);
    std::vector<uint32_t> mids;
    for (uint32_t v = uint32_t(box.V.size()); v < sub.mesh.V.size(); ++v) mids.push_back(v);
    // excluir face → abre buraco; fechar buracos devolve sólido
    std::vector<uint8_t> mask(box.triCount(), 0);
    for (uint32_t t : topTris) mask[t] = 1;
    auto rm = removeTris(box, g, mask);
    auto rr = check(rm.mesh);
    CHECK(rm.ok && !rr.watertight && rr.holes == 1, "excluir face abre 1 buraco");
    int filled = 0;
    CHECK(solid(fixOrientation(fillHoles(rm.mesh, &filled)), "fechar") && filled == 1, "fechar malha automaticamente depois de excluir");
    // dissolver vértice do centro de uma face subdividida (volta a ser plana)
    uint32_t center = uint32_t(sub.mesh.V.size() - 1);
    auto dv = dissolveVerts(sub.mesh, sub.groups, {center});
    CHECK(dv.ok && solid(dv.mesh, "dissolver") && dv.mesh.V.size() == sub.mesh.V.size() - 1 && std::abs(dv.mesh.volume() - 1000) < 0.01, "dissolver vértice mantém fechada");
    auto dvc = dissolveVerts(box, g, {0});
    CHECK(dvc.ok ? solid(dvc.mesh, "dissolver canto") : !dvc.error.empty(), "dissolver canto: fechada ou recusa com motivo");
    // fundir por distância: duas caixas encostadas (vértices duplicados) viram uma
    Mesh a = prims::box(vec3(10)), b = prims::box(vec3(10)).transformed(glm::translate(mat4(1), vec3(10.0004f, 0, 0)));
    Mesh two = concat({&a, &b});
    auto md = mergeByDistance(two, {}, {}, 0.001f);
    CHECK(md.ok && md.count == 4 && solid(md.mesh, "fundir"), "fundir por distância junta 4 vértices e remove a parede dupla (%d)", md.count);
    auto mc = mergeAtCenter(box, g, {tv[0], tv[1]});
    CHECK(mc.ok && mc.mesh.V.size() == box.V.size() - 1, "fundir no centro");
    auto dfz = dissolveFaces(sd.mesh, sd.groups, trisOfGroups(sd.groups, {sd.groups[sd.selTris[0]], sd.groups[sd.selTris.back()]}));
    CHECK(dfz.ok && dfz.count == 2, "juntar faces");
    auto lk = linkedTris(two, {0});
    CHECK(lk.size() == 12, "selecionar conectados (%zu)", lk.size());
  }

  std::printf("== limpeza interna e autointerseções\n");
  {
    Mesh outer = prims::box(vec3(40));
    Mesh inner = prims::box(vec3(10)).transformed(glm::translate(mat4(1), vec3(-8, -8, 8)));  // casca escondida dentro
    Mesh cav = prims::sphere(5, 24, 12, glm::translate(mat4(1), vec3(10, 10, 0)));
    for (size_t t = 0; t < cav.triCount(); ++t) std::swap(cav.F[3 * t + 1], cav.F[3 * t + 2]);  // oco intencional
    // parede interna solta (dois triângulos no meio)
    Mesh wall;
    wall.V = {{-15, 0, -15}, {15, 0, -15}, {15, 0, 15}, {-15, 0, 15}};  // prims::box é centrada na origem
    wall.F = {0, 1, 2, 0, 2, 3};
    Mesh dup = prims::box(vec3(40));  // face duplicada
    Mesh oneFace;
    oneFace.V = dup.V;
    oneFace.F = {dup.F[0], dup.F[1], dup.F[2]};
    Mesh degen;
    degen.V = {{-20, -20, 0}, {-20, -20, 0}, {0, 0, 0}};
    degen.F = {0, 1, 2};
    Mesh all = concat({&outer, &inner, &cav, &wall, &oneFace, &degen});
    all.V.push_back(vec3(1, 2, 3));  // vértice solto
    auto A = cleanup::analyze(all);
    CHECK(A.st.innerShells == 2 && A.st.innerShellTris == 14, "casca interna e parede solta detectadas (%zu, %zu tri)", A.st.innerShells, A.st.innerShellTris);
    CHECK(A.st.cavities == 1, "oco intencional (normais para dentro) é mantido");
    {  // parede diagonal presa nas arestas da caixa (mesmo componente, arestas não-manifold)
      Mesh bx = prims::box(vec3(40)), dw;
      dw.V = {{-20, -20, -20}, {20, 20, -20}, {20, 20, 20}, {-20, -20, 20}};
      dw.F = {0, 1, 2, 0, 2, 3};
      Mesh both = concat({&bx, &dw});
      auto W = cleanup::analyze(both);
      CHECK(W.st.internalFaces == 2 && W.st.innerShells == 0, "parede interna presa na casca detectada (%zu)", W.st.internalFaces);
      CHECK(check(cleanup::apply(W)).watertight, "sem a parede a caixa volta a ser estanque");
    }
    CHECK(A.st.duplicateFaces == 1, "face duplicada (%zu)", A.st.duplicateFaces);
    CHECK(A.st.degenerate >= 1 && A.st.looseVerts >= 1, "degenerado e vértice solto");
    Mesh clean = cleanup::apply(A);
    Mesh expect = concat({&outer, &cav});
    auto rc = check(clean);
    CHECK(rc.watertight && clean.triCount() == expect.triCount() && std::abs(clean.volume() - expect.volume()) < 0.01, "depois da limpeza só ficam a superfície externa e o oco (%zu tri)", clean.triCount());
    CHECK(cleanup::removedPart(A).triCount() == A.st.innerShellTris + A.st.internalFaces + A.st.duplicateFaces, "prévia do que será removido");
    auto B = cleanup::analyze(prims::box(vec3(10)));
    CHECK(B.nothing(), "peça limpa: nada a remover");
    Mesh s1 = prims::sphere(10, 32, 16), s2 = prims::sphere(10, 32, 16, glm::translate(mat4(1), vec3(12, 0, 0)));
    Mesh cross = concat({&s1, &s2});
    std::vector<vec3> segs;
    long long si = cleanup::selfIntersections(cross, &segs);
    CHECK(si > 0 && !segs.empty(), "autointerseção detectada entre partes sobrepostas (%lld)", si);
    CHECK(cleanup::selfIntersections(s1) == 0, "esfera simples sem autointerseção");
    CHECK(cleanup::analyze(cross).st.innerShells == 0, "partes que se cruzam não são removidas como internas");
  }
  std::printf("\n%d ok, %d falhas (%.1f s)\n", passes, fails, now() - t0);
  return fails ? 1 : 0;
}
