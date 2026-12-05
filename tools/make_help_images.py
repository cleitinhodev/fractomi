#!/usr/bin/env python3
"""Converte capturas do autoteste (--autotest DIR) nas imagens da Ajuda (resources/help/*.png).
Uso: python3 tools/make_help_images.py DIR [nome ...]   (sem nomes: todas)"""
import glob, os, sys
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "help")
MAP = {"interface": "exemplo", "plano": "plano", "plano_curvo": "plano_curvo", "circular": "circular",
       "contorno": "contorno", "contorno_braco": "contorno_braco", "pincel": "pincel",
       "encaixes_colocados": "encaixes_colocados", "encaixes_par": "encaixes_par", "encaixe_livre": "encaixe_livre",
       "booleanas": "booleanas", "esculpir": "esculpir", "malha": "malha", "verificar": "verificar",
       "medir": "medir", "selecao": "selecao", "exportar": "exportar",
       "camadas": "camadas_pastas", "exportar_lote": "exportar_lote",
       "adicionar_forma": "adicionar_forma", "modo_edicao": "modo_edicao", "limpeza_interna": "limpeza_interna",
       "saude_malha": "saude_malha", "exportar_saude": "exportar_saude",
       "contorno_previa": "v13_previa_laco_agudo", "contorno_bojo": "v13_bojo", "contorno_molde": "v13_molde_alcas",
       "contorno_profundidade": "v13_profundidade", "contorno_linha": "v13_linha_faca", "contorno_dica": "v13_erro_dica",
       "contorno_varios": "v14_tres_contornos", "contorno_painel": "v14_painel_contornos",
       "contorno_restantes": "v14_restantes", "contorno_sobreposicao": "v14_sobreposicao",
       "painel_largo": "v15_painel_largo_2_contornos", "fenda_previa": "v15_fenda_previa", "fenda_resultado": "v15_fenda_aplicada",
       "barra_encolhida": "v16_barra_encolhida", "contorno_previa_manual": "v16_previa_manual",
       "contorno_desatualizada": "v16_previa_desatualizada", "pergunta_sair": "v16_pergunta_sair"}
# recortes (frações x0, y0, x1, y1 da captura) para destacar uma parte da janela
CROP = {"camadas": (0.785, 0.475, 1.0, 0.965), "barra_encolhida": (0.0, 0.0, 0.42, 1.0),
        "pergunta_sair": (0.25, 0.25, 0.75, 0.75)}
def main():
    d = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    total = 0
    only = set(sys.argv[2:])
    for name, cap in MAP.items():
        if only and name not in only: continue
        c = sorted(glob.glob(os.path.join(d, f"[0-9][0-9]_{cap}.png")))
        if not c: print("FALTA", cap); continue
        im = Image.open(c[-1]).convert("RGB")
        if name in CROP:
            x0, y0, x1, y1 = CROP[name]
            im = im.crop((round(x0 * im.width), round(y0 * im.height), round(x1 * im.width), round(y1 * im.height)))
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
