#!/usr/bin/env python3
"""Gera todos os ícones do Fractomi a partir de uma imagem-fonte.

Uso: python3 tools/make_icons.py [fonte.png]
  - sem argumento usa resources/icon/fractomi-source.png; se não existir, desenha um
    ícone provisório (cubo hexagonal neon) só para o build não quebrar.
  - fundo branco ou preto é removido "desmisturando" a cor (mantém o brilho neon);
    fundo transparente é mantido.
Saídas: resources/icon/ (PNGs 16..1024, fractomi.ico com BMP<=48 e PNG>=64),
        resources/icon/favicon/ (favicon.ico, favicon-16/32/48, apple-touch-icon 180, 192, 512),
        resources/icon/palette.txt (cores azul/violeta amostradas).
"""
import io, os, struct, sys
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "icon")
SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]

def placeholder(n=1024):
    import math
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    c = n / 2; R = n * 0.40
    hexp = [(c + R * math.cos(math.radians(90 + 60 * k)), c - R * math.sin(math.radians(90 + 60 * k))) for k in range(6)]
    r2 = R * 0.46
    inner = [(c + r2 * math.cos(math.radians(90 + 60 * k)), c - r2 * math.sin(math.radians(90 + 60 * k))) for k in range(6)]
    segs = [(hexp[k], hexp[(k + 1) % 6]) for k in range(6)]
    segs += [((c, c), hexp[0]), ((c, c), hexp[2]), ((c, c), hexp[4])]
    segs += [(inner[k], inner[(k + 1) % 6]) for k in range(6)]
    segs += [(inner[k], hexp[k]) for k in (1, 3, 5)]
    def layer(w):
        m = Image.new("L", (n, n), 0); d = ImageDraw.Draw(m)
        for a, b in segs: d.line([a, b], fill=255, width=int(w))
        for p in hexp + [(c, c)]: d.ellipse([p[0] - w, p[1] - w, p[0] + w, p[1] + w], fill=255)
        return m
    grad = Image.new("RGBA", (n, n))
    gp = grad.load()
    A, B = (42, 107, 255), (176, 77, 255)
    for y in range(n):
        for x in range(0, n):
            t = min(1, max(0, (x * 0.6 + y * 0.8) / (n * 1.4)))
            gp[x, y] = tuple(int(A[i] + (B[i] - A[i]) * t) for i in range(3)) + (255,)
    out = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    for w, blur, k in [(n * 0.05, n * 0.05, 0.55), (n * 0.028, n * 0.018, 0.8)]:
        m = layer(w).filter(ImageFilter.GaussianBlur(blur)).point(lambda v: int(v * k))
        g = grad.copy(); g.putalpha(m); out = Image.alpha_composite(out, g)
    core = layer(n * 0.014)
    white = Image.new("RGBA", (n, n), (235, 240, 255, 255)); white.putalpha(core.filter(ImageFilter.GaussianBlur(1.5)))
    g = grad.copy(); g.putalpha(layer(n * 0.022).filter(ImageFilter.GaussianBlur(2)))
    out = Image.alpha_composite(out, g)
    out = Image.alpha_composite(out, white)
    return out

def remove_bg(img):
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()
    corners = [px[0, 0], px[w - 1, 0], px[0, h - 1], px[w - 1, h - 1]]
    if all(c[3] < 16 for c in corners):
        print("fundo: transparente (mantido)"); return img
    lum = sum(sum(c[:3]) / 3 for c in corners) / 4
    out = Image.new("RGBA", (w, h)); op = out.load()
    if lum > 200:
        print("fundo: branco -> transparente (regiões brancas grandes = fundo; núcleos brancos finos do neon ficam)")
        import numpy as np
        from scipy import ndimage as ndi
        arr = np.asarray(img).astype(np.float32) / 255.0
        rgb, a0 = arr[..., :3], arr[..., 3]
        d = (1.0 - rgb).max(axis=2)                       # alfa ao desmisturar do branco
        mx, mn = rgb.max(axis=2), rgb.min(axis=2)
        sat = (mx - mn) / np.maximum(mx, 1e-3)
        strong = (sat > 0.45) & (d > 0.25)                 # neon saturado
        r = max(2, int(min(w, h) * 0.01))
        yy, xx = np.mgrid[-r:r + 1, -r:r + 1]
        disk = (xx * xx + yy * yy) <= r * r
        nearNeon = ndi.binary_dilation(strong, structure=disk)
        near = d < 0.10
        seed = ndi.binary_erosion(near & ~nearNeon, structure=disk)
        bg = ndi.binary_propagation(seed, mask=near & ~(nearNeon & (d > 0.02)))
        core = (d < 0.25) & nearNeon & ~bg & (sat < 0.45)  # brilho branco no meio das linhas
        coreS = ndi.gaussian_filter(core.astype(np.float32), 1.0)
        coreS = np.clip(coreS * 1.5, 0, 1)
        al = np.where(bg, 0.0, d)
        un = np.clip((rgb - (1 - al[..., None])) / np.maximum(al[..., None], 1e-3), 0, 1)
        outc = un * (1 - coreS[..., None]) + rgb * coreS[..., None]
        outa = np.maximum(al, coreS) * a0
        outa[outa < 0.02] = 0
        res = np.dstack([outc, outa])
        return Image.fromarray((res * 255 + 0.5).astype(np.uint8), "RGBA")
    elif lum < 50:
        print("fundo: escuro -> transparente (desmistura do preto)")
        for y in range(h):
            for x in range(w):
                r, g, b, a = px[x, y]
                al = max(r, g, b) / 255.0
                if al < 0.03: op[x, y] = (0, 0, 0, 0); continue
                op[x, y] = (min(255, int(r / al)), min(255, int(g / al)), min(255, int(b / al)), int(al * a))
    else:
        print("fundo: colorido (mantido como está)"); return img
    return out

def square(img, pad=0.04):
    bb = img.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox() or (0, 0) + img.size
    img = img.crop(bb)
    s = int(max(img.size) * (1 + 2 * pad))
    sq = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    sq.paste(img, ((s - img.size[0]) // 2, (s - img.size[1]) // 2))
    return sq.resize((1024, 1024), Image.LANCZOS)

def sized(master, n):
    im = master.resize((n, n), Image.LANCZOS)
    if n <= 32:  # ícones pequenos: um pouco mais nítidos e opacos
        im = im.filter(ImageFilter.UnsharpMask(radius=0.6, percent=60, threshold=1))
        a = im.getchannel("A").point(lambda v: min(255, int(v * 1.25)))
        im.putalpha(a)
    return im

def dib(im):
    n = im.size[0]
    hdr = struct.pack("<IiiHHIIiiII", 40, n, n * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    px = im.load(); rows = []
    for y in range(n - 1, -1, -1):
        rows.append(b"".join(struct.pack("BBBB", px[x, y][2], px[x, y][1], px[x, y][0], px[x, y][3]) for x in range(n)))
    stride = ((n + 31) // 32) * 4
    mask = b"\0" * (stride * n)
    return hdr + b"".join(rows) + mask

def write_ico(path, images):
    ents, datas = [], []
    for im in images:
        n = im.size[0]
        if n >= 64:
            b = io.BytesIO(); im.save(b, "PNG", optimize=True); d = b.getvalue()
        else:
            d = dib(im)
        datas.append((n, d))
    off = 6 + 16 * len(datas)
    out = struct.pack("<HHH", 0, 1, len(datas))
    for n, d in datas:
        out += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(d), off); off += len(d)
    out += b"".join(d for _, d in datas)
    open(path, "wb").write(out)

def palette(master):
    px = master.resize((128, 128)).load()
    pts = [(x, px[x, y]) for y in range(128) for x in range(128) if px[x, y][3] > 120 and max(px[x, y][:3]) > 120 and (max(px[x, y][:3]) - min(px[x, y][:3])) > 0.45 * max(px[x, y][:3])]
    if not pts: return None
    pts.sort(key=lambda p: p[0])
    k = max(1, len(pts) // 5)
    avg = lambda L: "#%02x%02x%02x" % tuple(int(sum(p[1][i] for p in L) / len(L)) for i in range(3))
    return avg(pts[:k]), avg(pts[-k:])

def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(OUT, "fractomi-source.png")
    os.makedirs(os.path.join(OUT, "favicon"), exist_ok=True)
    if os.path.exists(src):
        print("fonte:", src); master = square(remove_bg(Image.open(src)))
        prov = False
    else:
        print("AVISO: fonte não encontrada, usando ícone provisório"); master = square(placeholder(), 0.02)
        prov = True
    master.save(os.path.join(OUT, "fractomi-1024.png"), optimize=True)
    for n in SIZES + [512]:
        sized(master, n).save(os.path.join(OUT, f"fractomi-{n}.png"), optimize=True)
    write_ico(os.path.join(OUT, "fractomi.ico"), [sized(master, n) for n in SIZES])
    fav = os.path.join(OUT, "favicon")
    write_ico(os.path.join(fav, "favicon.ico"), [sized(master, n) for n in (16, 32, 48)])
    for n, name in [(16, "favicon-16x16.png"), (32, "favicon-32x32.png"), (48, "favicon-48x48.png"),
                    (180, "apple-touch-icon.png"), (192, "android-chrome-192x192.png"), (512, "android-chrome-512x512.png")]:
        sized(master, n).save(os.path.join(fav, name), optimize=True)
    pal = palette(master)
    with open(os.path.join(OUT, "palette.txt"), "w") as f:
        f.write(("PROVISORIO\n" if prov else "") + (f"azul {pal[0]}\nvioleta {pal[1]}\n" if pal else ""))
    print("paleta:", pal, "| provisório" if prov else "")

if __name__ == "__main__":
    main()
