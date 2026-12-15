# Desenha a fonte DejaVu Sans Mono (licença Bitstream Vera, pode ir com o trabalho) numa grelha de
# 16 x 14 letras Latin-1 (códigos 32 a 255), usada na lista das teclas da janela.
#   python3 tools/make_font.py [fonte.ttf]   ->  assets/font.png
import os
import sys

from PIL import Image, ImageDraw, ImageFont

FIRST, COLS, ROWS = 32, 16, 14
SIZE = 32                      # tamanho em píxeis; desenha-se a ~13 px e os mipmaps mantêm-na nítida
PAD = 4                        # margem vazia em cada célula: as letras e os mipmaps não se misturam

def default_font():
    import matplotlib
    return os.path.join(os.path.dirname(matplotlib.__file__), "mpl-data/fonts/ttf/DejaVuSansMono.ttf")

font = ImageFont.truetype(sys.argv[1] if len(sys.argv) > 1 else default_font(), SIZE)
ascent, descent = font.getmetrics()
cw = round(font.getlength("M"))          # monoespaçada: todas as letras têm a mesma largura
ch = ascent + descent
img = Image.new("L", (COLS * (cw + 2 * PAD), ROWS * (ch + 2 * PAD)), 0)
d = ImageDraw.Draw(img)
for i in range(COLS * ROWS):
    c = FIRST + i
    if 127 <= c < 160:
        continue                          # caracteres de controlo
    x = (i % COLS) * (cw + 2 * PAD) + PAD
    y = (i // COLS) * (ch + 2 * PAD) + PAD
    d.text((x, y), chr(c), font=font, fill=255)

os.makedirs("assets", exist_ok=True)
img.save("assets/font.png", optimize=True)
print(f"assets/font.png  {img.size[0]}x{img.size[1]}  cell {cw}x{ch} + {PAD} px border")
