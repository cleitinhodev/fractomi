#include "core/IO.h"
#include <miniz.h>
#include <ufbx.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <map>
#include <sstream>
#include "core/MeshOps.h"

namespace r3d::io {
namespace {
// ---------------- utilidades de texto ----------------
struct Cursor {
  const char *p, *e;
  bool end() const { return p >= e; }
  void skipWs() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\r')) ++p; }
  void skipLine() { while (p < e && *p != '\n') ++p; if (p < e) ++p; }
  std::string_view word() {
    skipWs();
    const char* s = p;
    while (p < e && !std::isspace((unsigned char)*p)) ++p;
    return {s, size_t(p - s)};
  }
  bool num(float& v) {
    skipWs();
    if (p >= e || *p == '\n') return false;
    auto r = std::from_chars(p, e, v);
    if (r.ec != std::errc()) {  // tenta com strtof (ex.: "+1.0")
      char buf[64]; size_t n = 0;
      while (p + n < e && n < 63 && !std::isspace((unsigned char)p[n])) { buf[n] = p[n]; n++; }
      buf[n] = 0; char* endp; v = std::strtof(buf, &endp);
      if (endp == buf) return false;
      p += endp - buf; return true;
    }
    p = r.ptr;
    return true;
  }
};
float rdF(const char* p) { float f; std::memcpy(&f, p, 4); return f; }
uint32_t rdU(const char* p) { uint32_t f; std::memcpy(&f, p, 4); return f; }
void wrF(std::string& s, float f) { char b[4]; std::memcpy(b, &f, 4); s.append(b, 4); }
void wrU(std::string& s, uint32_t f) { char b[4]; std::memcpy(b, &f, 4); s.append(b, 4); }
std::string fmt(float f) { char b[32]; auto r = std::to_chars(b, b + 32, f); return std::string(b, r.ptr); }

// ---------------- STL ----------------
bool readStl(const std::string& d, Mesh& m, std::string& err) {
  std::vector<vec3> V;
  if (d.size() >= 84) {
    uint32_t n = rdU(d.data() + 80);
    if (84 + size_t(n) * 50 == d.size()) {
      V.resize(size_t(n) * 3);
      for (size_t i = 0; i < n; ++i) {
        const char* q = d.data() + 84 + i * 50 + 12;
        for (int k = 0; k < 3; ++k) V[3 * i + k] = vec3(rdF(q + 12 * k), rdF(q + 12 * k + 4), rdF(q + 12 * k + 8));
      }
      m = weld(V);
      return true;
    }
  }
  Cursor c{d.data(), d.data() + d.size()};
  while (!c.end()) {
    auto w = c.word();
    if (w == "vertex") {
      vec3 v;
      if (!c.num(v.x) || !c.num(v.y) || !c.num(v.z)) { err = "STL ASCII inválido"; return false; }
      V.push_back(v);
    } else if (w.empty()) c.skipLine();
  }
  if (V.size() < 3 || V.size() % 3) { err = "STL sem triângulos válidos"; return false; }
  m = weld(V);
  return true;
}

// ---------------- OBJ ----------------
bool readObj(const std::string& d, std::vector<Part>& parts, const std::string& base, std::string& err) {
  std::vector<vec3> V;
  struct G { std::string name; std::vector<uint32_t> F; };
  std::vector<G> groups{{base, {}}};
  Cursor c{d.data(), d.data() + d.size()};
  std::vector<int64_t> poly;
  while (!c.end()) {
    c.skipWs();
    if (c.end()) break;
    if (*c.p == '#' || *c.p == '\n') { c.skipLine(); continue; }
    auto w = c.word();
    if (w == "v") {
      vec3 v(0);
      c.num(v.x); c.num(v.y); c.num(v.z);
      V.push_back(v);
      c.skipLine();
    } else if (w == "f") {
      poly.clear();
      while (true) {
        c.skipWs();
        if (c.end() || *c.p == '\n') break;
        auto tok = c.word();
        int64_t idx = 0;
        auto r = std::from_chars(tok.data(), tok.data() + tok.size(), idx);
        if (r.ec != std::errc()) break;
        if (idx < 0) idx = int64_t(V.size()) + idx; else idx -= 1;
        poly.push_back(idx);
      }
      c.skipLine();
      for (size_t k = 1; k + 1 < poly.size(); ++k) {
        int64_t a = poly[0], b = poly[k], e = poly[k + 1];
        if (a < 0 || b < 0 || e < 0) continue;
        groups.back().F.insert(groups.back().F.end(), {uint32_t(a), uint32_t(b), uint32_t(e)});
      }
    } else if (w == "o") {
      c.skipWs();
      const char* s = c.p;
      while (c.p < c.e && *c.p != '\n' && *c.p != '\r') ++c.p;
      std::string nm(s, c.p);
      if (groups.back().F.empty()) groups.back().name = nm; else groups.push_back({nm, {}});
      c.skipLine();
    } else c.skipLine();
  }
  for (auto& g : groups) {
    if (g.F.empty()) continue;
    for (auto i : g.F) if (i >= V.size()) { err = "OBJ com índice fora do intervalo"; return false; }
    Mesh m = compact(V, g.F);
    parts.push_back({g.name, weld(m.V, m.F)});
  }
  if (parts.empty()) { err = "OBJ sem faces"; return false; }
  return true;
}

// ---------------- PLY ----------------
int plySize(const std::string& t) {
  if (t == "char" || t == "uchar" || t == "int8" || t == "uint8") return 1;
  if (t == "short" || t == "ushort" || t == "int16" || t == "uint16") return 2;
  if (t == "double" || t == "float64") return 8;
  return 4;
}
double plyRead(const char* p, const std::string& t, bool be) {
  char b[8];
  int n = plySize(t);
  std::memcpy(b, p, n);
  if (be) std::reverse(b, b + n);
  if (t == "char" || t == "int8") return (int8_t)b[0];
  if (t == "uchar" || t == "uint8") return (uint8_t)b[0];
  if (t == "short" || t == "int16") { int16_t v; std::memcpy(&v, b, 2); return v; }
  if (t == "ushort" || t == "uint16") { uint16_t v; std::memcpy(&v, b, 2); return v; }
  if (t == "int" || t == "int32") { int32_t v; std::memcpy(&v, b, 4); return v; }
  if (t == "uint" || t == "uint32") { uint32_t v; std::memcpy(&v, b, 4); return v; }
  if (t == "float" || t == "float32") { float v; std::memcpy(&v, b, 4); return v; }
  double v; std::memcpy(&v, b, 8); return v;
}
bool readPly(const std::string& d, Mesh& m, std::string& err) {
  size_t he = d.find("end_header");
  if (d.compare(0, 3, "ply") || he == std::string::npos) { err = "PLY inválido"; return false; }
  std::istringstream hs(d.substr(0, he));
  struct Prop { std::string name, type, countType; bool list = false; };
  struct Elem { std::string name; size_t count; std::vector<Prop> props; };
  std::vector<Elem> els;
  std::string line, fmtS = "ascii";
  while (std::getline(hs, line)) {
    std::istringstream ls(line);
    std::string k; ls >> k;
    if (k == "format") ls >> fmtS;
    else if (k == "element") { Elem e; ls >> e.name >> e.count; els.push_back(e); }
    else if (k == "property" && !els.empty()) {
      Prop p; std::string t; ls >> t;
      if (t == "list") { p.list = true; ls >> p.countType >> p.type >> p.name; } else { p.type = t; ls >> p.name; }
      els.back().props.push_back(p);
    }
  }
  size_t pos = d.find('\n', he);
  if (pos == std::string::npos) { err = "PLY truncado"; return false; }
  pos++;
  bool ascii = fmtS == "ascii", be = fmtS == "binary_big_endian";
  std::vector<vec3> V;
  std::vector<uint32_t> F;
  Cursor c{d.data() + pos, d.data() + d.size()};
  const char* p = d.data() + pos;
  const char* end = d.data() + d.size();
  for (auto& e : els) {
    bool isV = e.name == "vertex", isF = e.name == "face";
    for (size_t i = 0; i < e.count; ++i) {
      vec3 v(0);
      std::vector<int64_t> poly;
      for (auto& pr : e.props) {
        if (pr.list) {
          double cnt;
          if (ascii) { float f; if (!c.num(f)) { err = "PLY truncado"; return false; } cnt = f; }
          else { if (p + plySize(pr.countType) > end) { err = "PLY truncado"; return false; } cnt = plyRead(p, pr.countType, be); p += plySize(pr.countType); }
          for (int j = 0; j < int(cnt); ++j) {
            double x;
            if (ascii) { float f; if (!c.num(f)) { err = "PLY truncado"; return false; } x = f; }
            else { if (p + plySize(pr.type) > end) { err = "PLY truncado"; return false; } x = plyRead(p, pr.type, be); p += plySize(pr.type); }
            if (isF && (pr.name == "vertex_indices" || pr.name == "vertex_index")) poly.push_back(int64_t(x));
          }
        } else {
          double x;
          if (ascii) { float f; if (!c.num(f)) { err = "PLY truncado"; return false; } x = f; }
          else { if (p + plySize(pr.type) > end) { err = "PLY truncado"; return false; } x = plyRead(p, pr.type, be); p += plySize(pr.type); }
          if (isV) { if (pr.name == "x") v.x = float(x); else if (pr.name == "y") v.y = float(x); else if (pr.name == "z") v.z = float(x); }
        }
      }
      if (ascii) c.skipLine();
      if (isV) V.push_back(v);
      for (size_t k = 1; k + 1 < poly.size(); ++k) F.insert(F.end(), {uint32_t(poly[0]), uint32_t(poly[k]), uint32_t(poly[k + 1])});
    }
  }
  for (auto i : F) if (i >= V.size()) { err = "PLY com índice inválido"; return false; }
  if (F.empty()) { err = "PLY sem faces (nuvem de pontos não é suportada)"; return false; }
  m = weld(V, F);
  return true;
}

// ---------------- XML simples (3MF) ----------------
std::string attr(std::string_view tag, const char* name) {
  std::string key = std::string(" ") + name + "=";
  size_t i = tag.find(key);
  if (i == std::string::npos) { key[0] = '\t'; i = tag.find(key); }
  if (i == std::string::npos) { key[0] = '\n'; i = tag.find(key); }
  if (i == std::string::npos) return {};
  i += key.size();
  if (i >= tag.size()) return {};
  char q = tag[i];
  size_t j = tag.find(q, i + 1);
  if (j == std::string::npos) return {};
  return std::string(tag.substr(i + 1, j - i - 1));
}
std::string localName(std::string_view t) {
  size_t s = 1;
  if (t.size() > 1 && t[1] == '/') s = 2;
  size_t e = s;
  while (e < t.size() && !std::isspace((unsigned char)t[e]) && t[e] != '>' && t[e] != '/') ++e;
  std::string n(t.substr(s, e - s));
  size_t c = n.find(':');
  return c == std::string::npos ? n : n.substr(c + 1);
}
mat4 parse3mfMatrix(const std::string& s) {
  mat4 m(1);
  if (s.empty()) return m;
  std::istringstream is(s);
  float v[12];
  for (float& x : v) is >> x;
  // 3MF: m00 m01 m02 m10 m11 m12 m20 m21 m22 m30 m31 m32 (linhas; ponto como vetor-linha)
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 3; ++c) m[r][c] = v[r * 3 + c];
  return m;
}
bool read3mf(const std::string& d, std::vector<Part>& parts, const std::string& base, std::string& err,
             std::vector<std::string>& notes) {
  mz_zip_archive z{};
  if (!mz_zip_reader_init_mem(&z, d.data(), d.size(), 0)) { err = "3MF inválido (não é zip)"; return false; }
  std::string xml;
  for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); ++i) {
    char nm[512];
    mz_zip_reader_get_filename(&z, i, nm, sizeof nm);
    std::string s = nm;
    std::string low = s;
    for (auto& ch : low) ch = (char)std::tolower((unsigned char)ch);
    if (low.size() > 6 && low.substr(low.size() - 6) == ".model" && (xml.empty() || low.find("3d/3dmodel") != std::string::npos)) {
      size_t sz;
      void* p = mz_zip_reader_extract_to_heap(&z, i, &sz, 0);
      if (p) { xml.assign((char*)p, sz); mz_free(p); }
    }
  }
  mz_zip_reader_end(&z);
  if (xml.empty()) { err = "3MF sem modelo 3D"; return false; }
  struct Obj { std::string name; Mesh m; std::vector<std::pair<std::string, mat4>> comps; };
  std::map<std::string, Obj> objs;
  std::vector<std::pair<std::string, mat4>> items;
  float unit = 1;
  std::string cur;
  size_t i = 0;
  while ((i = xml.find('<', i)) != std::string::npos) {
    size_t j = xml.find('>', i);
    if (j == std::string::npos) break;
    std::string_view tag(xml.data() + i, j - i + 1);
    i = j + 1;
    if (tag.size() < 3 || tag[1] == '?' || tag[1] == '!') continue;
    std::string ln = localName(tag);
    bool close = tag[1] == '/';
    if (ln == "model" && !close) {
      std::string u = attr(tag, "unit");
      if (u == "inch") unit = 25.4f; else if (u == "centimeter") unit = 10; else if (u == "meter") unit = 1000;
      else if (u == "micron") unit = 0.001f; else if (u == "foot") unit = 304.8f;
    } else if (ln == "object" && !close) {
      cur = attr(tag, "id");
      objs[cur].name = attr(tag, "name");
    } else if (ln == "vertex" && !cur.empty()) {
      objs[cur].m.V.push_back(vec3(std::strtof(attr(tag, "x").c_str(), nullptr), std::strtof(attr(tag, "y").c_str(), nullptr),
                                   std::strtof(attr(tag, "z").c_str(), nullptr)));
    } else if (ln == "triangle" && !cur.empty()) {
      auto& F = objs[cur].m.F;
      F.push_back((uint32_t)std::strtoul(attr(tag, "v1").c_str(), nullptr, 10));
      F.push_back((uint32_t)std::strtoul(attr(tag, "v2").c_str(), nullptr, 10));
      F.push_back((uint32_t)std::strtoul(attr(tag, "v3").c_str(), nullptr, 10));
    } else if (ln == "component" && !cur.empty()) {
      objs[cur].comps.push_back({attr(tag, "objectid"), parse3mfMatrix(attr(tag, "transform"))});
    } else if (ln == "item") {
      items.push_back({attr(tag, "objectid"), parse3mfMatrix(attr(tag, "transform"))});
    } else if (ln == "object" && close) cur.clear();
  }
  std::function<void(const std::string&, const mat4&, Mesh&, int)> flatten = [&](const std::string& id, const mat4& t, Mesh& out, int depth) {
    auto it = objs.find(id);
    if (it == objs.end() || depth > 16) return;
    if (!it->second.m.F.empty()) {
      for (auto x : it->second.m.F) if (x >= it->second.m.V.size()) return;
      Mesh tm = it->second.m.transformed(t);
      Mesh c = concat({&out, &tm});
      out = std::move(c);
    }
    for (auto& [cid, ct] : it->second.comps) flatten(cid, t * ct, out, depth + 1);
  };
  if (items.empty()) for (auto& [id, o] : objs) if (!o.m.F.empty()) items.push_back({id, mat4(1)});
  int k = 0;
  for (auto& [id, t] : items) {
    Mesh out;
    flatten(id, glm::scale(mat4(1), vec3(unit)) * t, out, 0);
    if (out.F.empty()) continue;
    std::string nm = objs[id].name.empty() ? base + (items.size() > 1 ? " " + std::to_string(++k) : "") : objs[id].name;
    parts.push_back({nm, weld(out.V, out.F)});
  }
  if (unit != 1) notes.push_back("unidade do 3MF convertida para mm");
  if (parts.empty()) { err = "3MF sem malhas"; return false; }
  return true;
}

// ---------------- JSON mínimo (glTF) ----------------
struct J {
  enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
  double n = 0;
  std::string s;
  std::vector<J> a;
  std::vector<std::pair<std::string, J>> o;
  const J& operator[](const char* k) const {
    static J nul;
    for (auto& [kk, v] : o) if (kk == k) return v;
    return nul;
  }
  const J& operator[](size_t i) const { static J nul; return i < a.size() ? a[i] : nul; }
  const J& operator[](int i) const { return (*this)[size_t(i < 0 ? a.size() : size_t(i))]; }
  bool has(const char* k) const { for (auto& [kk, v] : o) if (kk == k) return true; return false; }
  double num(double d = 0) const { return t == Num ? n : d; }
};
struct JP {
  const char *p, *e;
  void ws() { while (p < e && std::isspace((unsigned char)*p)) ++p; }
  bool parse(J& j, int depth = 0) {
    if (depth > 200) return false;
    ws();
    if (p >= e) return false;
    char c = *p;
    if (c == '{') {
      j.t = J::Obj; ++p; ws();
      if (p < e && *p == '}') { ++p; return true; }
      while (true) {
        J k; if (!parse(k, depth + 1) || k.t != J::Str) return false;
        ws(); if (p >= e || *p != ':') return false; ++p;
        J v; if (!parse(v, depth + 1)) return false;
        j.o.push_back({k.s, std::move(v)});
        ws(); if (p < e && *p == ',') { ++p; continue; }
        if (p < e && *p == '}') { ++p; return true; }
        return false;
      }
    }
    if (c == '[') {
      j.t = J::Arr; ++p; ws();
      if (p < e && *p == ']') { ++p; return true; }
      while (true) {
        J v; if (!parse(v, depth + 1)) return false;
        j.a.push_back(std::move(v));
        ws(); if (p < e && *p == ',') { ++p; continue; }
        if (p < e && *p == ']') { ++p; return true; }
        return false;
      }
    }
    if (c == '"') {
      j.t = J::Str; ++p;
      while (p < e && *p != '"') {
        if (*p == '\\' && p + 1 < e) {
          ++p;
          char x = *p;
          if (x == 'n') j.s += '\n'; else if (x == 't') j.s += '\t'; else if (x == 'u') { p += 4; j.s += '?'; } else j.s += x;
          ++p;
        } else j.s += *p++;
      }
      if (p >= e) return false;
      ++p;
      return true;
    }
    if (!std::strncmp(p, "true", std::min<size_t>(4, e - p))) { j.t = J::Bool; j.n = 1; p += 4; return true; }
    if (!std::strncmp(p, "false", std::min<size_t>(5, e - p))) { j.t = J::Bool; p += 5; return true; }
    if (!std::strncmp(p, "null", std::min<size_t>(4, e - p))) { p += 4; return true; }
    char* endp;
    std::string tmp(p, std::min<size_t>(64, e - p));
    j.n = std::strtod(tmp.c_str(), &endp);
    if (endp == tmp.c_str()) return false;
    j.t = J::Num; p += endp - tmp.c_str();
    return true;
  }
};
bool b64(const std::string& in, std::string& out) {
  static int T[256];
  static bool init = false;
  if (!init) {
    std::fill(T, T + 256, -1);
    const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; ++i) T[(unsigned char)a[i]] = i;
    init = true;
  }
  int val = 0, bits = -8;
  for (unsigned char c : in) {
    if (T[c] < 0) continue;
    val = (val << 6) + T[c]; bits += 6;
    if (bits >= 0) { out.push_back(char((val >> bits) & 0xFF)); bits -= 8; }
  }
  return true;
}
mat4 nodeMatrix(const J& n) {
  if (n.has("matrix")) {
    mat4 m; const J& a = n["matrix"];
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) m[c][r] = (float)a[c * 4 + r].num();
    return m;
  }
  mat4 m(1);
  if (n.has("translation")) { auto& t = n["translation"]; m = glm::translate(m, vec3(t[0].num(), t[1].num(), t[2].num())); }
  if (n.has("rotation")) {
    auto& q = n["rotation"];
    float x = q[0].num(), y = q[1].num(), z = q[2].num(), w = q[3].num(1);
    mat4 r(1);
    r[0] = glm::vec4(1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0);
    r[1] = glm::vec4(2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0);
    r[2] = glm::vec4(2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0);
    m = m * r;
  }
  if (n.has("scale")) { auto& s = n["scale"]; m = glm::scale(m, vec3(s[0].num(1), s[1].num(1), s[2].num(1))); }
  return m;
}
bool readGltf(const std::string& d, bool glb, std::vector<Part>& parts, const std::string& base, const Resolver& res,
              std::string& err, std::vector<std::string>& notes) {
  std::string json, bin;
  if (glb) {
    if (d.size() < 20 || d.compare(0, 4, "glTF")) { err = "GLB inválido"; return false; }
    size_t p = 12;
    while (p + 8 <= d.size()) {
      uint32_t len = rdU(d.data() + p), type = rdU(d.data() + p + 4);
      if (p + 8 + len > d.size()) break;
      if (type == 0x4E4F534A) json = d.substr(p + 8, len);
      else if (type == 0x004E4942) bin = d.substr(p + 8, len);
      p += 8 + ((len + 3) & ~3u);
    }
  } else json = d;
  J root;
  JP jp{json.data(), json.data() + json.size()};
  if (!jp.parse(root) || root.t != J::Obj) { err = "JSON do glTF inválido"; return false; }
  std::vector<std::string> buffers;
  for (auto& b : root["buffers"].a) {
    std::string uri = b["uri"].s, data;
    if (uri.empty()) data = bin;
    else if (uri.rfind("data:", 0) == 0) { size_t c = uri.find(','); if (c != std::string::npos) b64(uri.substr(c + 1), data); }
    else if (!res || !res(uri, data)) { err = "arquivo externo não encontrado: " + uri; return false; }
    buffers.push_back(std::move(data));
  }
  auto accessor = [&](int idx, std::vector<vec3>* vout, std::vector<uint32_t>* iout) -> bool {
    const J& a = root["accessors"][idx];
    if (a.t != J::Obj || !a.has("bufferView")) return false;
    const J& bv = root["bufferViews"][(size_t)a["bufferView"].num()];
    size_t bi = (size_t)bv["buffer"].num();
    if (bi >= buffers.size()) return false;
    const std::string& B = buffers[bi];
    size_t off = (size_t)bv["byteOffset"].num() + (size_t)a["byteOffset"].num();
    size_t cnt = (size_t)a["count"].num();
    int ct = (int)a["componentType"].num();
    int cs = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
    if (vout) {
      if (ct != 5126) return false;
      size_t stride = bv.has("byteStride") ? (size_t)bv["byteStride"].num() : 12;
      if (off + (cnt ? (cnt - 1) * stride + 12 : 0) > B.size()) return false;
      vout->resize(cnt);
      for (size_t i = 0; i < cnt; ++i) { const char* q = B.data() + off + i * stride; (*vout)[i] = vec3(rdF(q), rdF(q + 4), rdF(q + 8)); }
    } else {
      size_t stride = bv.has("byteStride") ? (size_t)bv["byteStride"].num() : cs;
      if (off + (cnt ? (cnt - 1) * stride + cs : 0) > B.size()) return false;
      iout->resize(cnt);
      for (size_t i = 0; i < cnt; ++i) {
        const unsigned char* q = (const unsigned char*)B.data() + off + i * stride;
        (*iout)[i] = cs == 4 ? rdU((const char*)q) : cs == 2 ? uint32_t(q[0] | (q[1] << 8)) : q[0];
      }
    }
    return true;
  };
  // glTF: Y para cima, metros -> Z para cima, mm
  mat4 conv(1);
  conv[0] = glm::vec4(1, 0, 0, 0);
  conv[1] = glm::vec4(0, 0, 1, 0);
  conv[2] = glm::vec4(0, -1, 0, 0);
  std::vector<Part> raw;
  std::function<void(int, const mat4&, int)> visit = [&](int ni, const mat4& parent, int depth) {
    const J& n = root["nodes"][(size_t)ni];
    if (n.t != J::Obj || depth > 64) return;
    mat4 w = parent * nodeMatrix(n);
    if (n.has("mesh")) {
      const J& me = root["meshes"][(size_t)n["mesh"].num()];
      Mesh m;
      for (auto& pr : me["primitives"].a) {
        if (pr.has("mode") && pr["mode"].num() != 4) continue;
        std::vector<vec3> P; std::vector<uint32_t> I;
        if (!accessor((int)pr["attributes"]["POSITION"].num(-1), &P, nullptr)) continue;
        if (pr.has("indices")) { if (!accessor((int)pr["indices"].num(), nullptr, &I)) continue; }
        else { I.resize(P.size()); for (size_t i = 0; i < P.size(); ++i) I[i] = (uint32_t)i; }
        bool okI = true;
        for (auto x : I) if (x >= P.size()) okI = false;
        if (!okI) continue;
        uint32_t o = (uint32_t)m.V.size();
        for (auto& p : P) m.V.push_back(vec3(w * glm::vec4(p, 1)));
        for (size_t i = 0; i + 2 < I.size(); i += 3) m.F.insert(m.F.end(), {I[i] + o, I[i + 1] + o, I[i + 2] + o});
      }
      if (glm::determinant(mat3(w)) < 0) for (size_t t = 0; t < m.triCount(); ++t) std::swap(m.F[3 * t + 1], m.F[3 * t + 2]);
      if (!m.F.empty()) raw.push_back({n["name"].s.empty() ? (me["name"].s.empty() ? base : me["name"].s) : n["name"].s, std::move(m)});
    }
    for (auto& c : n["children"].a) visit((int)c.num(), w, depth + 1);
  };
  const J& scenes = root["scenes"];
  size_t si = (size_t)root["scene"].num(0);
  if (scenes.t == J::Arr && si < scenes.a.size()) for (auto& r : scenes[si]["nodes"].a) visit((int)r.num(), conv, 0);
  else for (size_t i = 0; i < root["nodes"].a.size(); ++i) visit((int)i, conv, 0);
  AABB bb;
  for (auto& p : raw) bb.merge(p.mesh.bbox());
  float s = 1000.0f;
  if (bb.diag() * 1000.0f > 20000.0f) { s = 1.0f; notes.push_back("o glTF parece já estar em mm; escala mantida"); }
  else notes.push_back("glTF convertido de metros para mm");
  for (auto& p : raw) {
    for (auto& v : p.mesh.V) v *= s;
    parts.push_back({p.name, weld(p.mesh.V, p.mesh.F)});
  }
  if (parts.empty()) { err = "glTF sem malhas de triângulos"; return false; }
  return true;
}

// ---------------- FBX ----------------
bool readFbx(const std::string& d, std::vector<Part>& parts, const std::string& base, std::string& err) {
  ufbx_load_opts o{};
  o.target_axes = ufbx_axes_right_handed_z_up;
  o.target_unit_meters = 0.001f;
  o.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
  ufbx_error e;
  ufbx_scene* sc = ufbx_load_memory(d.data(), d.size(), &o, &e);
  if (!sc) { err = std::string("FBX inválido: ") + e.description.data; return false; }
  std::vector<uint32_t> tri;
  for (size_t ni = 0; ni < sc->nodes.count; ++ni) {
    ufbx_node* n = sc->nodes.data[ni];
    if (!n->mesh) continue;
    ufbx_mesh* m = n->mesh;
    tri.resize(m->max_face_triangles * 3);
    std::vector<vec3> V;
    for (size_t f = 0; f < m->faces.count; ++f) {
      uint32_t nt = ufbx_triangulate_face(tri.data(), tri.size(), m, m->faces.data[f]);
      for (uint32_t k = 0; k < nt * 3; ++k) {
        ufbx_vec3 p = ufbx_transform_position(&n->geometry_to_world, ufbx_get_vertex_vec3(&m->vertex_position, tri[k]));
        V.push_back(vec3((float)p.x, (float)p.y, (float)p.z));
      }
    }
    if (V.empty()) continue;
    if (n->geometry_to_world.m00 * (n->geometry_to_world.m11 * n->geometry_to_world.m22 - n->geometry_to_world.m12 * n->geometry_to_world.m21) -
            n->geometry_to_world.m01 * (n->geometry_to_world.m10 * n->geometry_to_world.m22 - n->geometry_to_world.m12 * n->geometry_to_world.m20) +
            n->geometry_to_world.m02 * (n->geometry_to_world.m10 * n->geometry_to_world.m21 - n->geometry_to_world.m11 * n->geometry_to_world.m20) < 0)
      for (size_t t = 0; t + 2 < V.size(); t += 3) std::swap(V[t + 1], V[t + 2]);
    parts.push_back({n->name.length ? std::string(n->name.data) : base, weld(V)});
  }
  ufbx_free_scene(sc);
  if (parts.empty()) { err = "FBX sem malhas"; return false; }
  return true;
}
}  // namespace

std::vector<std::string> importExtensions() { return {"stl", "obj", "ply", "3mf", "glb", "gltf", "fbx"}; }

ImportResult importBytes(const std::string& data, const std::string& ext, const std::string& base, const Resolver& res) {
  ImportResult r;
  try {
    if (ext == "stl") { Mesh m; if (readStl(data, m, r.error)) r.parts.push_back({base, std::move(m)}); }
    else if (ext == "obj") readObj(data, r.parts, base, r.error);
    else if (ext == "ply") { Mesh m; if (readPly(data, m, r.error)) r.parts.push_back({base, std::move(m)}); }
    else if (ext == "3mf") read3mf(data, r.parts, base, r.error, r.notes);
    else if (ext == "glb" || ext == "gltf") readGltf(data, ext == "glb" || data.compare(0, 4, "glTF") == 0, r.parts, base, res, r.error, r.notes);
    else if (ext == "fbx") readFbx(data, r.parts, base, r.error);
    else r.error = "formato não suportado: ." + ext;
  } catch (const std::exception& e) {
    r.error = std::string("erro ao ler arquivo: ") + e.what();
  }
  for (auto& p : r.parts) p.mesh = removeDegenerate(std::move(p.mesh));
  r.ok = r.error.empty() && !r.parts.empty();
  if (!r.ok && r.error.empty()) r.error = "arquivo sem malhas";
  return r;
}

const char* formatExt(Format f) {
  switch (f) {
    case Format::StlBinary: case Format::StlAscii: return "stl";
    case Format::Obj: return "obj";
    case Format::Ply: return "ply";
    case Format::ThreeMF: return "3mf";
    case Format::Glb: return "glb";
  }
  return "stl";
}

bool exportBytes(const std::vector<Part>& parts, Format f, std::string& out, std::string* err) {
  out.clear();
  std::vector<const Mesh*> lst;
  for (auto& p : parts) lst.push_back(&p.mesh);
  if (f == Format::StlBinary) {
    Mesh m = concat(lst);
    out.assign(80, 0);
    std::memcpy(out.data(), "Recorte3D STL", 13);
    wrU(out, (uint32_t)m.triCount());
    out.reserve(84 + m.triCount() * 50);
    for (size_t t = 0; t < m.triCount(); ++t) {
      vec3 n = m.faceNormal(t);
      wrF(out, n.x); wrF(out, n.y); wrF(out, n.z);
      for (int k = 0; k < 3; ++k) { auto& v = m.v(t, k); wrF(out, v.x); wrF(out, v.y); wrF(out, v.z); }
      out.append(2, 0);
    }
    return true;
  }
  if (f == Format::StlAscii) {
    for (auto& p : parts) {
      std::string nm = p.name.empty() ? "peca" : p.name;
      for (auto& c : nm) if (std::isspace((unsigned char)c)) c = '_';
      out += "solid " + nm + "\n";
      for (size_t t = 0; t < p.mesh.triCount(); ++t) {
        vec3 n = p.mesh.faceNormal(t);
        out += "  facet normal " + fmt(n.x) + " " + fmt(n.y) + " " + fmt(n.z) + "\n    outer loop\n";
        for (int k = 0; k < 3; ++k) { auto& v = p.mesh.v(t, k); out += "      vertex " + fmt(v.x) + " " + fmt(v.y) + " " + fmt(v.z) + "\n"; }
        out += "    endloop\n  endfacet\n";
      }
      out += "endsolid " + nm + "\n";
    }
    return true;
  }
  if (f == Format::Obj) {
    out += "# Recorte3D\n";
    size_t base = 1;
    for (auto& p : parts) {
      out += "o " + (p.name.empty() ? std::string("peca") : p.name) + "\n";
      for (auto& v : p.mesh.V) out += "v " + fmt(v.x) + " " + fmt(v.y) + " " + fmt(v.z) + "\n";
      for (size_t t = 0; t < p.mesh.triCount(); ++t)
        out += "f " + std::to_string(p.mesh.F[3 * t] + base) + " " + std::to_string(p.mesh.F[3 * t + 1] + base) + " " +
               std::to_string(p.mesh.F[3 * t + 2] + base) + "\n";
      base += p.mesh.V.size();
    }
    return true;
  }
  if (f == Format::Ply) {
    Mesh m = concat(lst);
    out = "ply\nformat binary_little_endian 1.0\ncomment Recorte3D\nelement vertex " + std::to_string(m.V.size()) +
          "\nproperty float x\nproperty float y\nproperty float z\nelement face " + std::to_string(m.triCount()) +
          "\nproperty list uchar uint vertex_indices\nend_header\n";
    for (auto& v : m.V) { wrF(out, v.x); wrF(out, v.y); wrF(out, v.z); }
    for (size_t t = 0; t < m.triCount(); ++t) { out.push_back(3); wrU(out, m.F[3 * t]); wrU(out, m.F[3 * t + 1]); wrU(out, m.F[3 * t + 2]); }
    return true;
  }
  if (f == Format::ThreeMF) {
    std::string model =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<model unit=\"millimeter\" xml:lang=\"pt-BR\" "
        "xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\">\n<resources>\n";
    std::string build = "<build>\n";
    int id = 1;
    for (auto& p : parts) {
      std::string nm;
      for (char c : p.name) { if (c == '"') nm += "&quot;"; else if (c == '&') nm += "&amp;"; else if (c == '<') nm += "&lt;"; else nm += c; }
      model += "<object id=\"" + std::to_string(id) + "\" type=\"model\" name=\"" + nm + "\"><mesh><vertices>\n";
      for (auto& v : p.mesh.V) model += "<vertex x=\"" + fmt(v.x) + "\" y=\"" + fmt(v.y) + "\" z=\"" + fmt(v.z) + "\"/>\n";
      model += "</vertices><triangles>\n";
      for (size_t t = 0; t < p.mesh.triCount(); ++t)
        model += "<triangle v1=\"" + std::to_string(p.mesh.F[3 * t]) + "\" v2=\"" + std::to_string(p.mesh.F[3 * t + 1]) + "\" v3=\"" +
                 std::to_string(p.mesh.F[3 * t + 2]) + "\"/>\n";
      model += "</triangles></mesh></object>\n";
      build += "<item objectid=\"" + std::to_string(id) + "\"/>\n";
      id++;
    }
    model += "</resources>\n" + build + "</build>\n</model>\n";
    const char* ct =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"model\" ContentType=\"application/vnd.ms-package.3dmanufacturing-3dmodel+xml\"/></Types>";
    const char* rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Target=\"/3D/3dmodel.model\" Id=\"rel0\" "
        "Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel\"/></Relationships>";
    mz_zip_archive z{};
    if (!mz_zip_writer_init_heap(&z, 0, model.size() / 4 + 1024)) { if (err) *err = "falha ao criar zip"; return false; }
    bool ok = mz_zip_writer_add_mem(&z, "[Content_Types].xml", ct, std::strlen(ct), MZ_DEFAULT_COMPRESSION) &&
              mz_zip_writer_add_mem(&z, "_rels/.rels", rels, std::strlen(rels), MZ_DEFAULT_COMPRESSION) &&
              mz_zip_writer_add_mem(&z, "3D/3dmodel.model", model.data(), model.size(), MZ_DEFAULT_COMPRESSION);
    void* buf = nullptr; size_t sz = 0;
    ok = ok && mz_zip_writer_finalize_heap_archive(&z, &buf, &sz);
    if (ok) out.assign((char*)buf, sz);
    mz_zip_writer_end(&z);
    if (!ok && err) *err = "falha ao gravar 3MF";
    return ok;
  }
  if (f == Format::Glb) {
    // Z-up mm -> Y-up metros; uma malha/nó por peça
    std::string bin, meshes, nodes, accs, views, sceneNodes;
    int ai = 0, ni = 0;
    for (auto& p : parts) {
      auto& m = p.mesh;
      AABB bb;
      size_t vo = bin.size();
      for (auto& v : m.V) { vec3 g(v.x * 0.001f, v.z * 0.001f, -v.y * 0.001f); bb.add(g); wrF(bin, g.x); wrF(bin, g.y); wrF(bin, g.z); }
      size_t io = bin.size();
      for (auto x : m.F) wrU(bin, x);
      auto sv = [&](size_t off, size_t len, int target) {
        if (!views.empty()) views += ",";
        views += "{\"buffer\":0,\"byteOffset\":" + std::to_string(off) + ",\"byteLength\":" + std::to_string(len) + ",\"target\":" + std::to_string(target) + "}";
      };
      sv(vo, io - vo, 34962);
      sv(io, bin.size() - io, 34963);
      if (!accs.empty()) accs += ",";
      accs += "{\"bufferView\":" + std::to_string(ai) + ",\"componentType\":5126,\"count\":" + std::to_string(m.V.size()) +
              ",\"type\":\"VEC3\",\"min\":[" + fmt(bb.lo.x) + "," + fmt(bb.lo.y) + "," + fmt(bb.lo.z) + "],\"max\":[" + fmt(bb.hi.x) + "," +
              fmt(bb.hi.y) + "," + fmt(bb.hi.z) + "]},";
      accs += "{\"bufferView\":" + std::to_string(ai + 1) + ",\"componentType\":5125,\"count\":" + std::to_string(m.F.size()) + ",\"type\":\"SCALAR\"}";
      std::string nm;
      for (char c : p.name) { if (c == '"' || c == '\\') nm += '\\'; if ((unsigned char)c >= 32) nm += c; }
      if (!meshes.empty()) meshes += ",";
      meshes += "{\"name\":\"" + nm + "\",\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(ai) + "},\"indices\":" +
                std::to_string(ai + 1) + ",\"material\":0}]}";
      if (!nodes.empty()) { nodes += ","; sceneNodes += ","; }
      nodes += "{\"name\":\"" + nm + "\",\"mesh\":" + std::to_string(ni) + "}";
      sceneNodes += std::to_string(ni);
      ai += 2; ni++;
    }
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Recorte3D\"},\"scene\":0,\"scenes\":[{\"nodes\":[" + sceneNodes +
                       "]}],\"nodes\":[" + nodes + "],\"meshes\":[" + meshes +
                       "],\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.8,0.8,0.82,1],\"metallicFactor\":0,\"roughnessFactor\":0.6}}],"
                       "\"accessors\":[" + accs + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (json.size() % 4) json += ' ';
    while (bin.size() % 4) bin.push_back(0);
    out = "glTF";
    wrU(out, 2);
    wrU(out, uint32_t(12 + 8 + json.size() + 8 + bin.size()));
    wrU(out, (uint32_t)json.size()); wrU(out, 0x4E4F534A); out += json;
    wrU(out, (uint32_t)bin.size()); wrU(out, 0x004E4942); out += bin;
    return true;
  }
  if (err) *err = "formato desconhecido";
  return false;
}
}  // namespace r3d::io
