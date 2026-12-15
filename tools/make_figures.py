#!/usr/bin/env python3
"""Monta as figuras de comparação do README.md a partir dos PNG gravados por
   ./build/monet <img> --gallery output/gallery
   ./build/monet <img> --phong-study output/phong_study
Precisa do Pillow (pip install pillow). Uso: python3 tools/make_figures.py <imagem original>
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "docs", "figures")
G = os.path.join(ROOT, "output", "gallery")
S = os.path.join(ROOT, "output", "phong_study")
CROP = (0.30, 0.45, 0.20, 0.20)  # x, y, largura, altura em frações: um pormenor das rochas


def font(size):
    for f in ("/System/Library/Fonts/Supplemental/Arial.ttf", "/System/Library/Fonts/Helvetica.ttc",
              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def load(path, crop=None, width=420):
    im = Image.open(path).convert("RGB")
    if crop:
        W, H = im.size
        x, y, w, h = crop
        im = im.crop((int(x * W), int(y * H), int((x + w) * W), int((y + h) * H)))
        im = im.resize((width, int(im.size[1] * width / im.size[0])), Image.NEAREST)
    else:
        im = im.resize((width, int(im.size[1] * width / im.size[0])), Image.LANCZOS)
    return im


def sheet(items, cols, name, crop=None, width=420):
    f = font(17)
    ims = [(load(p, crop, width), label) for p, label in items]
    cap = 30
    h = max(i.size[1] for i, _ in ims)
    rows = (len(ims) + cols - 1) // cols
    out = Image.new("RGB", (cols * width + (cols + 1) * 6, rows * (h + cap) + (rows + 1) * 6), (250, 250, 248))
    d = ImageDraw.Draw(out)
    for k, (im, label) in enumerate(ims):
        x = 6 + (k % cols) * (width + 6)
        y = 6 + (k // cols) * (h + cap + 6)
        out.paste(im, (x, y + cap))
        d.text((x + 2, y + 6), label, fill=(30, 30, 30), font=f)
    os.makedirs(OUT, exist_ok=True)
    out.save(os.path.join(OUT, name), optimize=True)
    print("wrote", os.path.join(OUT, name))


def main():
    orig = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "images", "peak.jpg")

    # 1) a luz da variante 4, passo a passo (pormenor ampliado sem interpolar)
    sheet([(orig, "fotografia original"),
           (f"{S}/a_no_relief.png", "a) sem relevo"),
           (f"{S}/b_core_diffuse_relief.png", "b) núcleo: relevo difuso"),
           (f"{S}/c_phong_bristle_brush.png", "c) Phong + pincel de cerdas"),
           (f"{S}/d_phong_palette_knife.png", "d) Phong + espátula (V4)"),
           (f"{S}/term_normals.png", "mapa de normais (Sobel)")],
          3, "v4_steps.png", CROP)

    # 2) os termos de Phong
    sheet([(f"{S}/term_diffuse.png", "termo difuso (ka + kd N·L)"),
           (f"{S}/term_specular.png", "termo especular ks (R·V)^n"),
           (f"{S}/d_phong_palette_knife.png", "resultado")],
          3, "v4_terms.png", CROP)

    # 3) direção da luz
    sheet([(f"{S}/light_az045.png", "luz azimute 45°"), (f"{S}/light_az135.png", "azimute 135°"),
           (f"{S}/light_az225.png", "azimute 225°"), (f"{S}/light_az315.png", "azimute 315°")],
          4, "v4_light_azimuth.png", CROP, 320)
    sheet([(f"{S}/light_el20.png", "elevação 20° (rasante)"), (f"{S}/light_el45.png", "elevação 45°"),
           (f"{S}/light_el70.png", "elevação 70°")],
          3, "v4_light_elevation.png", CROP)

    # 4) brilho n
    sheet([(f"{S}/shininess_008.png", "n = 8 (mate, lobo largo)"), (f"{S}/shininess_020.png", "n = 20 (defeito)"),
           (f"{S}/shininess_080.png", "n = 80 (verniz, lobo estreito)")],
          3, "v4_shininess.png", CROP)

    # 5) derivadas da altura
    sheet([(f"{S}/normals_central_diff.png", "normais por diferenças centrais"),
           (f"{S}/d_phong_palette_knife.png", "normais por Sobel 3×3")],
          2, "v4_normal_operator.png", CROP, 520)

    # 6) imagens inteiras: original, pipeline base e variante 4
    sheet([(orig, "original"), (f"{G}/core_monet.png", "núcleo Monet"),
           (f"{G}/v4_phong_impasto.png", "variante 4 (Phong + espátula)")],
          3, "overview.png", None, 460)

    # 7) todas as variantes
    sheet([(f"{G}/core_monet.png", "núcleo"), (f"{G}/v0_isotropic_kuwahara.png", "V0 Kuwahara isotrópico"),
           (f"{G}/v1_scharr.png", "V1 Scharr"), (f"{G}/v2_layered_underpainting.png", "V2 camadas"),
           (f"{G}/v3_pointillism.png", "V3 pontilhismo"), (f"{G}/v4_phong_impasto.png", "V4 Phong + espátula"),
           (f"{G}/v5_water_ripples.png", "V5 água"), (f"{G}/v6_bilateral.png", "V6 bilateral"),
           (f"{G}/v7_prewitt.png", "V7 Prewitt"), (f"{G}/v8_dawn.png", "V8 alvorada"),
           (f"{G}/v8_sunset.png", "V8 pôr do sol"), (f"{G}/v9_median.png", "V9 mediana")],
          4, "all_variants.png", None, 300)

    # 8) vistas de depuração do pipeline base
    sheet([(f"{G}/flow_lic_Sobel.png", "campo de fluxo (LIC)"), (f"{G}/edges.png", "magnitude do gradiente"),
           (f"{G}/height.png", "altura da tinta")],
          3, "core_diagnostics.png", None, 420)
    sheet([(f"{G}/core_broken_0.png", "cor partida 0"), (f"{G}/core_monet.png", "cor partida 0.5"),
           (f"{G}/core_broken_1.png", "cor partida 1")],
          3, "core_broken_color.png", CROP)
    sheet([(f"{G}/core_brush_small.png", "pincel pequeno"), (f"{G}/core_monet.png", "pincel por defeito"),
           (f"{G}/core_brush_large.png", "pincel grande")],
          3, "core_brush_size.png", (0.2, 0.35, 0.4, 0.4))


if __name__ == "__main__":
    main()
