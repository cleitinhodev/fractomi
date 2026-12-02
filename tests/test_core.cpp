// Testes de geometria do núcleo (sem interface)
#include <chrono>
#include <cmath>
#include <cstdio>
#include "core/Bool.h"
#include "core/Bvh.h"
#include "core/Connectors.h"
#include "core/Cuts.h"
#include "core/FileNames.h"
#include "core/Project.h"
#include "core/IO.h"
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
  std::printf("\n%d ok, %d falhas (%.1f s)\n", passes, fails, now() - t0);
  return fails ? 1 : 0;
}
