#pragma once
// Nomes de arquivo/pasta seguros para Windows, macOS e Linux (exportação em lote).
#include <set>
#include <string>

namespace r3d::names {
/// Torna um nome (UTF-8) válido como arquivo ou pasta no Windows:
/// troca < > : " / \ | ? * e caracteres de controle por "_", remove espaços/pontos no fim,
/// protege nomes reservados (CON, PRN, AUX, NUL, COM1–9, LPT1–9), limita o tamanho
/// e usa `fallback` quando o resultado fica vazio.
std::string sanitize(const std::string& utf8, const std::string& fallback = "peca", size_t maxBytes = 120);
/// true se o nome (sem extensão) é reservado no Windows
bool isReserved(const std::string& name);
/// Devolve "base.ext", "base (2).ext", "base (3).ext"... sem repetir (comparação sem
/// diferenciar maiúsculas, como no Windows) e registra o escolhido em `used`.
std::string uniqueName(const std::string& base, const std::string& ext, std::set<std::string>& used);
/// minúsculas ASCII (comparação de nomes no estilo Windows)
std::string lowerAscii(std::string s);
}  // namespace r3d::names
