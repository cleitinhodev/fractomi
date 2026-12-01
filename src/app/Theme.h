#pragma once
#include <QColor>
#include <QIcon>
#include <QString>

namespace theme {
// Paleta (escuro, azul de destaque)
inline const QColor bg("#121418");
inline const QColor panel("#1a1d23");
inline const QColor panel2("#21252d");
inline const QColor border("#2b303a");
inline const QColor accent("#4a7dff");   // azul do ícone (claro o bastante para texto)
inline const QColor accent2("#b04dff");  // violeta do ícone
inline const QColor text("#e6e8ee");
inline const QColor text2("#9aa3b2");
inline const QColor ok("#3ecf8e");
inline const QColor warn("#f5b544");
inline const QColor bad("#ff5d6c");

/// Folha de estilo; `neon` acrescenta gradientes e brilhos nas cores do ícone
QString styleSheet(bool neon = true);
/// Ícone do programa (todos os tamanhos embutidos)
QIcon appIcon();
/// Ícone vetorial (traços estilo "lucide") pelo nome
QIcon icon(const QString& name, const QColor& c = text, int px = 20);
QPixmap pixmap(const QString& name, const QColor& c, int px, qreal dpr = 2.0);
/// Cor de peça por índice (tons agradáveis, distintos)
QColor partColor(int i);
}  // namespace theme
