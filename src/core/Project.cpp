#include "core/Project.h"
#include <miniz.h>
#include <cstring>

namespace r3d::project {
namespace {
constexpr char kMagic[8] = {'F', 'R', 'A', 'C', 'T', 'O', 'M', 'I'};
constexpr uint32_t tag(const char (&s)[5]) { return uint32_t(s[0]) | uint32_t(s[1]) << 8 | uint32_t(s[2]) << 16 | uint32_t(s[3]) << 24; }
constexpr uint32_t TAG_META = tag("META"), TAG_FOLD = tag("FOLD"), TAG_PART = tag("PART"), TAG_CONN = tag("CONN");

struct W {
  std::string b;
  template <class T> void pod(const T& v) { b.append(reinterpret_cast<const char*>(&v), sizeof(T)); }
  void u32(uint32_t v) { pod(v); }
  void i32(int32_t v) { pod(v); }
  void u8(uint8_t v) { pod(v); }
  void f32(float v) { pod(v); }
  void str(const std::string& s) { u32(uint32_t(s.size())); b += s; }
  void raw(const void* p, size_t n) { b.append(static_cast<const char*>(p), n); }
};
struct R {
  const char* p;
  size_t n, i = 0;
  bool bad = false;
  bool need(size_t k) { if (bad || n - i < k) { bad = true; return false; } return true; }
  template <class T> T pod() { T v{}; if (need(sizeof(T))) { std::memcpy(&v, p + i, sizeof(T)); i += sizeof(T); } return v; }
  uint32_t u32() { return pod<uint32_t>(); }
  int32_t i32() { return pod<int32_t>(); }
  uint8_t u8() { return pod<uint8_t>(); }
  float f32() { return pod<float>(); }
  uint64_t u64() { return pod<uint64_t>(); }
  std::string str() { uint32_t k = u32(); if (!need(k)) return {}; std::string s(p + i, k); i += k; return s; }
  bool raw(void* dst, size_t k) { if (!need(k)) return false; std::memcpy(dst, p + i, k); i += k; return true; }
};
void chunk(W& w, uint32_t t, const std::string& body) {
  w.u32(t);
  w.pod(uint64_t(body.size()));
  w.b += body;
}
bool fail(std::string* err, const std::string& m) { if (err) *err = m; return false; }
}  // namespace

bool looksLikeProject(const std::string& head) { return head.size() >= 8 && std::memcmp(head.data(), kMagic, 8) == 0; }

bool save(const Data& d, std::string& out, std::string* err, bool compress) {
  W body;
  {  // metadados
    W c;
    c.u32(uint32_t(d.meta.size()));
    for (auto& [k, v] : d.meta) { c.str(k); c.str(v); }
    chunk(body, TAG_META, c.b);
  }
  {  // pastas
    W c;
    c.u32(uint32_t(d.folders.size()));
    for (auto& f : d.folders) {
      c.i32(f.id); c.str(f.name); c.i32(f.parent); c.i32(f.order);
      c.u8(uint8_t(f.visible) | uint8_t(f.locked) << 1 | uint8_t(f.collapsed) << 2);
    }
    chunk(body, TAG_FOLD, c.b);
  }
  for (auto& p : d.parts) {  // uma peça por bloco
    if (!p.mesh) return fail(err, "peça sem malha: " + p.name);
    W c;
    c.i32(p.id); c.str(p.name); c.u32(p.rgba); c.i32(p.folder); c.i32(p.order);
    c.u8(uint8_t(p.visible) | uint8_t(p.locked) << 1);
    const Mesh& m = *p.mesh;
    c.u32(uint32_t(m.V.size()));
    c.u32(uint32_t(m.F.size()));
    c.raw(m.V.data(), m.V.size() * sizeof(vec3));
    c.raw(m.F.data(), m.F.size() * sizeof(uint32_t));
    chunk(body, TAG_PART, c.b);
  }
  {  // encaixes em edição
    W c;
    c.u32(uint32_t(d.connectors.size()));
    for (auto& k : d.connectors) {
      c.raw(&k.pos, sizeof(vec3));
      c.raw(&k.rot, sizeof(mat3));
      c.u8(uint8_t(k.shape));
      c.f32(k.sizeX); c.f32(k.sizeY); c.f32(k.above); c.f32(k.below); c.f32(k.taper);
    }
    chunk(body, TAG_CONN, c.b);
  }
  const std::string& raw = body.b;
  // mz_ulong tem 32 bits no Windows: projetos gigantes (> ~4 GB) são gravados sem compressão
  if (raw.size() >= 0xF0000000ull) compress = false;
  uint32_t crc = uint32_t(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(raw.data()), raw.size()));
  W h;
  h.raw(kMagic, 8);
  h.u32(kVersion);
  h.u32(compress ? 1u : 0u);
  h.pod(uint64_t(raw.size()));
  h.u32(crc);
  if (compress) {
    mz_ulong cap = mz_compressBound(mz_ulong(raw.size()));
    std::string z(size_t(cap), '\0');
    if (mz_compress2(reinterpret_cast<unsigned char*>(z.data()), &cap, reinterpret_cast<const unsigned char*>(raw.data()), mz_ulong(raw.size()), 3) != MZ_OK)
      return fail(err, "falha ao compactar o projeto");
    z.resize(size_t(cap));
    out = std::move(h.b);
    out += z;
  } else {
    out = std::move(h.b);
    out += raw;
  }
  return true;
}

bool load(const std::string& bytes, Data& d, std::string* err) {
  d = Data{};
  if (!looksLikeProject(bytes)) return fail(err, "não é um arquivo de projeto do Fractomi");
  R h{bytes.data(), bytes.size(), 8};
  uint32_t ver = h.u32(), flags = h.u32();
  uint64_t rawSize = h.u64();
  uint32_t crc = h.u32();
  if (h.bad) return fail(err, "arquivo de projeto truncado");
  if (ver == 0 || ver > kVersion)
    return fail(err, "projeto criado por uma versão mais nova do Fractomi (formato " + std::to_string(ver) + ")");
  if (rawSize > (uint64_t(1) << 40)) return fail(err, "tamanho inválido no cabeçalho");
  std::string raw;
  if (flags & 1) {
    if (rawSize >= 0xF0000000ull) return fail(err, "tamanho inválido no cabeçalho");
    raw.resize(size_t(rawSize));
    mz_ulong n = mz_ulong(rawSize);
    int rc = mz_uncompress(reinterpret_cast<unsigned char*>(raw.data()), &n, reinterpret_cast<const unsigned char*>(bytes.data() + h.i), mz_ulong(bytes.size() - h.i));
    if (rc != MZ_OK || n != rawSize) return fail(err, "dados do projeto corrompidos (descompactação)");
  } else {
    raw = bytes.substr(h.i);
    if (raw.size() != rawSize) return fail(err, "arquivo de projeto truncado");
  }
  if (uint32_t(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(raw.data()), raw.size())) != crc)
    return fail(err, "dados do projeto corrompidos (CRC)");

  R r{raw.data(), raw.size()};
  while (r.i < r.n) {
    uint32_t t = r.u32();
    uint64_t len = r.u64();
    if (r.bad || len > r.n - r.i) return fail(err, "bloco inválido no projeto");
    R c{raw.data() + r.i, size_t(len)};
    r.i += size_t(len);
    if (t == TAG_META) {
      uint32_t k = c.u32();
      for (uint32_t i = 0; i < k && !c.bad; ++i) { std::string a = c.str(); d.meta[a] = c.str(); }
    } else if (t == TAG_FOLD) {
      uint32_t k = c.u32();
      for (uint32_t i = 0; i < k && !c.bad; ++i) {
        Folder f;
        f.id = c.i32(); f.name = c.str(); f.parent = c.i32(); f.order = c.i32();
        uint8_t fl = c.u8();
        f.visible = fl & 1; f.locked = fl & 2; f.collapsed = fl & 4;
        d.folders.push_back(std::move(f));
      }
    } else if (t == TAG_PART) {
      Part p;
      p.id = c.i32(); p.name = c.str(); p.rgba = c.u32(); p.folder = c.i32(); p.order = c.i32();
      uint8_t fl = c.u8();
      p.visible = fl & 1; p.locked = fl & 2;
      uint32_t nv = c.u32(), nf = c.u32();
      if (c.bad || uint64_t(nv) * sizeof(vec3) + uint64_t(nf) * 4 > c.n - c.i || nf % 3) return fail(err, "malha inválida na peça " + p.name);
      Mesh m;
      m.V.resize(nv);
      m.F.resize(nf);
      c.raw(m.V.data(), size_t(nv) * sizeof(vec3));
      c.raw(m.F.data(), size_t(nf) * 4);
      for (uint32_t v : m.F) if (v >= nv) return fail(err, "índices inválidos na peça " + p.name);
      p.mesh = share(std::move(m));
      d.parts.push_back(std::move(p));
    } else if (t == TAG_CONN) {
      uint32_t k = c.u32();
      for (uint32_t i = 0; i < k && !c.bad; ++i) {
        ConnObj o;
        c.raw(&o.pos, sizeof(vec3));
        c.raw(&o.rot, sizeof(mat3));
        o.shape = ConnShape(std::min<uint8_t>(c.u8(), uint8_t(ConnShape::Sphere)));
        o.sizeX = c.f32(); o.sizeY = c.f32(); o.above = c.f32(); o.below = c.f32(); o.taper = c.f32();
        if (!c.bad) d.connectors.push_back(o);
      }
    }  // outros blocos: ignorados (versões futuras)
    if (c.bad) return fail(err, "bloco truncado no projeto");
  }
  // referências de pasta inexistentes vão para a raiz; ciclos são quebrados
  auto has = [&](int id) { for (auto& f : d.folders) if (f.id == id) return true; return false; };
  for (auto& p : d.parts) if (p.folder && !has(p.folder)) p.folder = 0;
  for (auto& f : d.folders) {
    if (f.parent == f.id || (f.parent && !has(f.parent))) { f.parent = 0; continue; }
    int cur = f.parent, steps = 0;
    while (cur && steps++ <= int(d.folders.size())) {
      int nx = 0;
      for (auto& g : d.folders) if (g.id == cur) nx = g.parent;
      if (nx == f.id) { f.parent = 0; break; }
      cur = nx;
    }
  }
  return true;
}
}  // namespace r3d::project
