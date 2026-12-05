#!/bin/sh
# Instala o Fractomi para o usuário atual (~/.local) — sem sudo.
set -e
D="$(cd "$(dirname "$0")" && pwd)"
P="${PREFIX:-$HOME/.local}"
install -Dm755 "$D/Fractomi" "$P/bin/Fractomi"
install -Dm644 "$D/fractomi.desktop" "$P/share/applications/fractomi.desktop"
for s in 16 32 48 64 128 256 512; do
  install -Dm644 "$D/icons/fractomi-$s.png" "$P/share/icons/hicolor/${s}x${s}/apps/fractomi.png"
done
command -v update-desktop-database >/dev/null && update-desktop-database "$P/share/applications" 2>/dev/null || true
command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q "$P/share/icons/hicolor" 2>/dev/null || true
echo "Fractomi instalado em $P/bin/Fractomi (certifique-se de que $P/bin está no PATH)."
