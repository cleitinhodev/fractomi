#include "core/FileNames.h"
#include <algorithm>
#include <cctype>

namespace r3d::names {

std::string lowerAscii(std::string s) {
  for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

bool isReserved(const std::string& name) {
  // o Windows ignora a extensão e espaços/pontos finais: "con.txt" e "NUL " também são reservados
  std::string b = name.substr(0, name.find('.'));
  while (!b.empty() && (b.back() == ' ' || b.back() == '.')) b.pop_back();
  b = lowerAscii(b);
  static const char* fixed[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};
  for (auto* f : fixed) if (b == f) return true;
  if (b.size() == 4 && (b.rfind("com", 0) == 0 || b.rfind("lpt", 0) == 0) && b[3] >= '0' && b[3] <= '9') return true;
  return false;
}

// corta em `maxBytes` sem partir um caractere UTF-8 ao meio
static void truncateUtf8(std::string& s, size_t maxBytes) {
  if (s.size() <= maxBytes) return;
  size_t n = maxBytes;
  while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
  s.resize(n);
}

std::string sanitize(const std::string& in, const std::string& fallback, size_t maxBytes) {
  std::string s;
  s.reserve(in.size());
  for (unsigned char c : in) {
    if (c < 0x20 || c == 0x7F) { s += '_'; continue; }
    switch (c) {
      case '<': case '>': case ':': case '"': case '/': case '\\': case '|': case '?': case '*': s += '_'; break;
      default: s += char(c);
    }
  }
  auto trim = [](std::string& x) {
    size_t a = 0;
    while (a < x.size() && x[a] == ' ') ++a;
    x.erase(0, a);
    while (!x.empty() && (x.back() == ' ' || x.back() == '.')) x.pop_back();
  };
  trim(s);
  truncateUtf8(s, maxBytes);
  trim(s);
  bool meaningful = std::any_of(s.begin(), s.end(), [](char c) { return c != '_' && c != '.' && c != ' '; });
  if (s.empty() || !meaningful) {
    if (fallback.empty() || fallback == in) return "peca";
    return sanitize(fallback, "peca", maxBytes);
  }
  if (isReserved(s)) s = "_" + s;
  return s;
}

std::string uniqueName(const std::string& base, const std::string& ext, std::set<std::string>& used) {
  std::string e = ext.empty() ? "" : "." + ext;
  std::string name = base + e;
  for (int k = 2; used.count(lowerAscii(name)); ++k) name = base + " (" + std::to_string(k) + ")" + e;
  used.insert(lowerAscii(name));
  return name;
}
}  // namespace r3d::names
