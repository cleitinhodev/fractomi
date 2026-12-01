#!/usr/bin/env python3
"""Converte capturas do autoteste (--autotest DIR) nas imagens da Ajuda (resources/help/*.png).
Uso: python3 tools/make_help_images.py DIR"""
import glob, os, sys
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "help")
MAP = {"interface": "exemplo", "plano": "plano", "plano_curvo": "plano_curvo", "circular": "circular",
       "contorno": "contorno", "contorno_braco": "contorno_braco", "pincel": "pincel",
       "encaixes_colocados": "encaixes_colocados", "encaixes_par": "encaixes_par", "encaixe_livre": "encaixe_livre",
       "booleanas": "booleanas", "esculpir": "esculpir", "malha": "malha", "verificar": "verificar",
       "medir": "medir", "selecao": "selecao", "exportar": "exportar"}
def main():
    d = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    total = 0
    for name, cap in MAP.items():
        c = sorted(glob.glob(os.path.join(d, f"[0-9][0-9]_{cap}.png")))
        if not c: print("FALTA", cap); continue
        im = Image.open(c[-1]).convert("RGB")
        w = 720 if im.width > 900 else im.width
        im = im.resize((w, round(im.height * w / im.width)), Image.LANCZOS)
        q = im.quantize(colors=256, method=Image.Quantize.FASTOCTREE, kmeans=2, dither=Image.Dither.FLOYDSTEINBERG)
        fn = os.path.join(OUT, name + ".png")
        q.save(fn, optimize=True)
        total += os.path.getsize(fn)
    with open(os.path.join(ROOT, "resources", "help.qrc"), "w") as f:
        f.write('<RCC><qresource prefix="/help">\n')
        for name in MAP:
            if os.path.exists(os.path.join(OUT, name + ".png")): f.write(f'  <file alias="{name}.png">help/{name}.png</file>\n')
        f.write("</qresource></RCC>\n")
    print("imagens da ajuda: %d KB" % (total // 1024))
main()
