#!/usr/bin/python3
"""Génère l'image du menu principal (Src/analyzer/lcd/bitmaps/mainimg.h), thème sombre moderne.

Usage : /usr/bin/python3 mac/menu/genmenu.py [--apercu fichier.png]

Les icônes sont reprises de l'ancien menu (menu_1.0C.png, capture de l'écran 1.0C) et recolorées.
Les tuiles restent sur les zones tactiles de guicontrol.h ; la barre d'état du bas garde les positions
où mainwnd.c écrit la date, l'heure et la tension (fond STATUS_BG, à garder identique dans mainwnd.c).
"""
import os, sys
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
STATUS_BG = (24, 31, 41)   # = LCD_RGB(24, 31, 41) dans mainwnd.c
ENTETE = (17, 23, 31)
SECTIONS = [("MEASUREMENT", (64, 182, 255)), ("TOOLS", (255, 180, 67)), ("SETTINGS / SIGNAL GENERATOR", (76, 211, 138))]

# zones tactiles (guicontrol.h) et tuiles dessinées
COLS = [(13, 93), (105, 187), (198, 280), (291, 371), (384, 464)]
LIGNES = [(46, 106), (122, 182), (198, 251)]
# rangées de l'ancien menu (icône, libellé) pour reprendre les icônes
ANCIEN = [(47, 81), (123, 157), (199, 232)]
LIBELLES = [["Single Freq.", "Freq. Sweep", "Multi SWR", "Tune SWR", "S21 Gain"],
            ["Find Freq.", "Quartz Data", "TDR", "L/C Meter", "Audio DSP"],
            ["Settings", "Snapshots", "Voice Keyer", "RF Generator", "WSPR/FT8"]]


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
    apercu = sys.argv[sys.argv.index("--apercu") + 1] if "--apercu" in sys.argv else None
    ancien = Image.open(os.path.join(ICI, "menu_1.0C.png")).convert("RGB")

    # formes arrondies en haute résolution
    big = Image.new("RGB", (W * SS, H * SS), FOND)
    d = ImageDraw.Draw(big)
    d.rectangle((0, 0, W * SS, 30 * SS), fill=ENTETE)
    d.rectangle((0, 254 * SS, W * SS, H * SS), fill=STATUS_BG)
    masque = Image.new("L", (W * SS, H * SS), 0)
    dm = ImageDraw.Draw(masque)
    for li, (ya, yb) in enumerate(LIGNES):
        for (xa, xb) in COLS:
            r = (xa - 3) * SS, ya * SS, (xb + 3) * SS, yb * SS
            d.rounded_rectangle(r, radius=8 * SS, fill=BORD)
            dm.rounded_rectangle((r[0] + SS, r[1] + SS, r[2] - SS, r[3] - SS), radius=7 * SS, fill=255)
    tuiles = degrade(W * SS, H * SS, (0, 0, 0), (0, 0, 0))
    for li, (ya, yb) in enumerate(LIGNES):
        g = degrade(W * SS, (yb - ya) * SS, TUILE_HAUT, TUILE_BAS)
        tuiles.paste(g, (0, ya * SS))
    big.paste(tuiles, (0, 0), masque)
    # barre de couleur de section en haut de chaque tuile
    for li, (ya, yb) in enumerate(LIGNES):
        coul = SECTIONS[li][1]
        for (xa, xb) in COLS:
            d.rounded_rectangle(((xa + 8) * SS, (ya + 2) * SS, (xb - 8) * SS, (ya + 4) * SS), radius=SS, fill=coul)
    img = big.resize((W, H), Image.LANCZOS)

    d = ImageDraw.Draw(img)
    # en-tête
    d.text((10, 15), "Mini1300", font=police("Roboto-Bold.ttf", 18), fill=TEXTE, anchor="lm")
    d.text((98, 16), "Antenna Analyzer  ·  EU1KY v3 / DH1AKF / KD8CEC", font=police("Roboto-Regular.ttf", 12),
           fill=TEXTE2, anchor="lm")
    d.text((385, 16), "ver", font=police("Roboto-Regular.ttf", 12), fill=TEXTE2, anchor="lm")
    # titres de section, sur la marge au-dessus de chaque rangée
    f_sec = police("Roboto-Bold.ttf", 10)
    for li, (nom, coul) in enumerate(SECTIONS):
        y = LIGNES[li][0] - 8
        d.text((11, y), nom, font=f_sec, fill=coul, anchor="lm")
    # icônes et libellés
    f_lib = police("Roboto-Medium.ttf", 12)
    for li, (ya, yb) in enumerate(LIGNES):
        for ci, (xa, xb) in enumerate(COLS):
            m = icone(ancien, ci, li)
            zone_h = (yb - ya) - 22
            cx, cy = (xa + xb) // 2, ya + 5 + zone_h // 2
            if m.height > zone_h - 4:
                m = m.resize((max(1, m.width * (zone_h - 4) // m.height), zone_h - 4), Image.LANCZOS)
            img.paste(ICONE, (cx - m.width // 2, cy - m.height // 2), m)
            d.text((cx, yb - 10), LIBELLES[li][ci], font=f_lib, fill=TEXTE, anchor="mm")
    # barre d'état : petites icônes (horloge, batterie)
    d.ellipse((202, 257, 214, 269), outline=TEXTE2, width=2)
    d.line((208, 260, 208, 263), fill=TEXTE2, width=1)
    d.line((208, 263, 211, 265), fill=TEXTE2, width=1)
    d.rounded_rectangle((376, 258, 392, 268), radius=2, outline=TEXTE2, width=2)
    d.rectangle((393, 261, 394, 265), fill=TEXTE2)
    d.rectangle((379, 261, 386, 265), fill=TEXTE2)
    d.ellipse((8, 258, 20, 270), outline=TEXTE2, width=2)
    d.text((14, 264), "i", font=police("Roboto-Bold.ttf", 9), fill=TEXTE2, anchor="mm")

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
