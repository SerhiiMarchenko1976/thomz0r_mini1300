#!/usr/bin/python3
"""Génère l'image du menu principal (Src/analyzer/lcd/bitmaps/mainimg.h), style « cyberpunk clean » (style.py).

Usage : /usr/bin/python3 mac/menu/genmenu.py [--apercu fichier.png]

Icônes vectorielles dessinées dans style.py (1.0E ; en 1.0D elles étaient reprises de menu_1.0C.png).
Les tuiles restent sur les zones tactiles de guicontrol.h ; la barre d'état du bas garde les positions
où mainwnd.c écrit la date, l'heure et la tension (fond STATUS_BG, à garder identique dans mainwnd.c).
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ICI = os.path.dirname(os.path.abspath(__file__))
RACINE = os.path.join(ICI, "..", "..")
FONTS = os.path.join(ICI, "..", "fonts")
SORTIE = os.path.join(RACINE, "Src", "analyzer", "lcd", "bitmaps", "mainimg.h")

W, H = 480, 272
SS = 4  # suréchantillonnage pour les formes arrondies

FOND = (11, 15, 21)
TUILE_HAUT = (36, 48, 63)
TUILE_BAS = (25, 34, 46)
BORD = (52, 69, 89)
TEXTE = (236, 241, 247)
TEXTE2 = (140, 154, 171)
ICONE = (214, 226, 240)
STATUS_BG = (10, 15, 24)   # = LCD_RGB(10, 15, 24) dans mainwnd.c
ENTETE = (17, 23, 31)
SECTIONS = [("MEASUREMENT", None), ("TOOLS", None), ("SETUP / SIGNAL GENERATOR", None)]

# zones tactiles (guicontrol.h) et tuiles dessinées
COLS = [(13, 93), (105, 187), (198, 280), (291, 371), (384, 464)]
LIGNES = [(46, 106), (122, 182), (198, 251)]
# rangées de l'ancien menu (icône, libellé) pour reprendre les icônes
ANCIEN = [(47, 81), (123, 157), (199, 232)]
LIBELLES = [["SINGLE FREQ", "SWEEP", "MULTI SWR", "TUNE SWR", "S21 GAIN"],
            ["FIND FREQ", "QUARTZ", "TDR", "L/C METER", "AUDIO DSP"],
            ["SETTINGS", "SNAPSHOTS", "VOICE KEYER", "RF GEN", "WSPR / FT8"]]
ICONES = [["single", "sweep", "multi", "tune", "s21"],
          ["find", "quartz", "tdr", "lc", "dsp"],
          ["settings", "snap", "voice", "rfgen", "wspr"]]


def police(nom, taille):
    return ImageFont.truetype(os.path.join(FONTS, nom), taille)


def icone(ancien, col, ligne):
    """Masque alpha de l'icône de l'ancien menu (traits sombres sur tuile claire)."""
    x0, x1 = COLS[col]
    y0, y1 = ANCIEN[ligne]
    zone = ancien.crop((x0 - 2, y0, x1 + 3, y1)).convert("L")
    m = zone.point(lambda v: max(0, min(255, int((75 - v) * 255 / 55))))
    px = m.load()
    for x in range(m.width):  # traits gris pâles de l'ancien dégradé (pas des traits d'icône)
        col = [px[x, y] for y in range(m.height)]
        if sum(1 for v in col if 0 < v < 200) > 0.5 * m.height and sum(1 for v in col if v >= 200) < 0.2 * m.height:
            for y in range(m.height):
                px[x, y] = 0
    bb = m.getbbox()
    return m.crop(bb) if bb else m


def degrade(w, h, c1, c2):
    g = Image.new("RGB", (1, h))
    for y in range(h):
        t = y / max(1, h - 1)
        g.putpixel((0, y), tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3)))
    return g.resize((w, h))


def main():
    import style as S
    apercu = sys.argv[sys.argv.index("--apercu") + 1] if "--apercu" in sys.argv else None
    img = Image.new("RGB", (W, H), S.FOND)
    S.fond(img)
    d = ImageDraw.Draw(img)
    # en-tête
    d.rectangle((0, 0, W, 29), fill=(9, 13, 22))
    S.texte_espace(d, (10, 15), "MINI 1300", S.police("Roboto-Bold.ttf", 18), S.BLANC, 1.2, anchor="lm")
    S.texte_espace(d, (118, 16), "EU1KY  //  ANTENNA ANALYZER", S.police("Roboto-Medium.ttf", 10), S.CYAN, 1.4, anchor="lm")
    S.texte_espace(d, (393, 16), "FW", S.police("Roboto-Medium.ttf", 10), S.GRIS, 1.0, anchor="lm")
    d.line((0, 30, W, 30), fill=S.CYAN_DOUX)
    d.line((0, 30, 60, 30), fill=S.CYAN)
    d.line((440, 30, W, 30), fill=S.MAGENTA)
    # sections et tuiles
    f_sec = S.police("Roboto-Bold.ttf", 9)
    f_lib = S.police("Roboto-Medium.ttf", 10)
    for li, (ya, yb) in enumerate(LIGNES):
        S.texte_espace(d, (11, ya - 8), "// " + SECTIONS[li][0], f_sec, S.CYAN if li != 1 else S.MAGENTA, 1.5, anchor="lm")
        for ci, (xa, xb) in enumerate(COLS):
            S.tuile(img, xa - 3, ya, xb + 3, yb)
            S.icone(img, ICONES[li][ci], (xa + xb) / 2, ya + (yb - ya - 16) / 2 + 3, hauteur=29)
            S.texte_espace(d, ((xa + xb) / 2, yb - 9), LIBELLES[li][ci], f_lib, S.BLANC, 0.6)
    # barre d'état
    d.rectangle((0, 254, W, H), fill=STATUS_BG)
    d.line((0, 253, W, 253), fill=S.CYAN_DOUX)
    d.ellipse((8, 258, 20, 270), outline=S.GRIS, width=1)
    d.text((14, 264), "i", font=S.police("Roboto-Bold.ttf", 9), fill=S.GRIS, anchor="mm")
    d.ellipse((202, 257, 214, 269), outline=S.GRIS, width=1)
    d.line((208, 260, 208, 263), fill=S.GRIS); d.line((208, 263, 211, 265), fill=S.GRIS)
    d.rectangle((376, 258, 392, 268), outline=S.GRIS, width=1)
    d.rectangle((393, 261, 394, 265), fill=S.GRIS)
    d.rectangle((378, 260, 386, 266), fill=S.CYAN_DOUX)

    if apercu:
        img.resize((W * 2, H * 2), Image.NEAREST).save(apercu)
    pal = img.quantize(colors=256, method=Image.MEDIANCUT, dither=Image.NONE)
    tmp = SORTIE + ".bmp"
    pal.save(tmp, "BMP")
    data = open(tmp, "rb").read()
    os.remove(tmp)
    lignes = ["//Generated by mac/menu/genmenu.py (8 bpp BMP, 480x272)", "const unsigned char mainimg_bmp[] =", "{"]
    for i in range(0, len(data), 16):
        lignes.append("    " + ", ".join("0x%02X" % b for b in data[i:i + 16]) + ",")
    lignes += ["};", "const unsigned int mainimg_bmp_size = %d;" % len(data), ""]
    open(SORTIE, "w").write("\n".join(lignes))
    print("mainimg.h : %d octets" % len(data))


if __name__ == "__main__":
    main()
