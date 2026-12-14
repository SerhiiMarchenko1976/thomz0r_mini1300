#!/usr/bin/python3
"""Génère Src/analyzer/lcd/aafonts.c / aafonts.h : polices lissées (anti-aliasing 4 bits) pour le Mini1300.

Usage (Python avec Pillow, ex. /usr/bin/python3 du Mac) :  /usr/bin/python3 mac/genfonts.py [--apercu dossier]

Format d'un glyphe : octet 0 = largeur en pixels, puis `hauteur` lignes de ceil(largeur/2) octets,
4 bits par pixel (quartet de poids fort = pixel de gauche), 0 = transparent, 15 = opaque.
Seuls les caractères 32..126 sont dessinés ; les autres codes pointent sur l'espace.
Chaque police garde la hauteur de cellule de l'ancienne police bitmap qu'elle remplace,
pour que la mise en page des écrans ne bouge pas.
"""
import os, re, sys
from PIL import Image, ImageDraw, ImageFont

ICI = os.path.dirname(os.path.abspath(__file__))
LCD = os.path.join(ICI, "..", "Src", "analyzer", "lcd")
F = os.path.join(ICI, "fonts")

# nom C, ancienne police, fichier TTF, hauteur de cellule, mode, espacement, jeu de caractères
#  mode "encre" : glyphe rogné à son encre + espacement fixe, comme les anciennes polices (même largeur
#                 de texte qu'avant, la taille est choisie pour ne pas dépasser l'ancienne largeur) ;
#  mode "avance" : chasse normale de la police (chiffres à largeur fixe), espacement 0.
ASCII = [chr(c) for c in range(32, 127)]
# 2.3 (aide) : lettres accentuées et signes du code Windows-1252 (octets 128..255) pour les textes d'aide
# en français, allemand, espagnol... Le texte est converti en Windows-1252 avant d'être affiché.
CP1252 = [bytes([c]).decode("cp1252") for c in range(128, 256) if c not in (0x81, 0x8D, 0x8F, 0x90, 0x9D)]
LATIN = ASCII + [c for c in CP1252 if c.isprintable() and c.strip()]
POLICES = [
    ("aa_fran",    "fran",    "Roboto-Medium.ttf",      16, "encre",  0, LATIN),
    ("aa_franbig", "franbig", "Roboto-Medium.ttf",      32, "encre",  1, LATIN),
    ("aa_bdigits", "bdigits", "Roboto-Medium.ttf",      45, "avance", 0, list(" !+,-./0123456789:DFHQmnpu")),
    ("aa_sdigits", None,      "Roboto-Medium.ttf",      10, "encre",  1, ASCII),  # 2.3 (maquette) : remplace sdigits (5 px)
]
ECHANTILLON = "Frequency Sweep 14.074 MHz SWR 1.52 R=50.0 X=-12.3 Configuration"
GAMMA = 0.85  # <1 : bords un peu plus pleins, plus lisibles sur l'écran TFT


def encre(f, jeu):
    jeu = [c for c in jeu if ord(c) < 127]  # la taille se règle sur l'ASCII ; les majuscules accentuées peuvent être rognées
    top = min(f.getbbox(c, anchor="ls")[1] for c in jeu if c.strip())
    bot = max(f.getbbox(c, anchor="ls")[3] for c in jeu if c.strip())
    return top, bot


def taille(ttf, h, mode, sp, jeu, ancien):
    """Plus grande taille dont l'encre tient dans h pixels et, en mode encre, dont le texte
    d'échantillon n'est pas plus large qu'avec l'ancienne police."""
    best = None
    for s in range(6, 120):
        f = ImageFont.truetype(ttf, s)
        top, bot = encre(f, jeu)
        if bot - top > h:
            break
        test = "".join(c for c in ECHANTILLON if c in jeu)
        w = sum(largeur(f, c, mode) for c in test) + sp * (len(test) - 1)
        if ancien and w > 1.05 * largeur_ancienne(ancien, test):
            break
        best = s
    s = best
    f = ImageFont.truetype(ttf, s)
    top, bot = encre(f, jeu)
    base = -top + (h - (bot - top)) // 2  # centre verticalement l'encre dans la cellule
    return f, base


def largeur(f, c, mode):
    x0, _, x1, _ = f.getbbox(c, anchor="ls")
    if mode == "encre":
        return max(1, x1 - x0) if c.strip() else max(3, int(round(f.getlength(c) * 0.8)))
    return max(int(round(f.getlength(c))), x1 - min(0, x0), 1)


def glyphe(f, base, h, c, mode):
    x0, _, x1, _ = f.getbbox(c, anchor="ls")
    w = largeur(f, c, mode)
    dx = -x0 if mode == "encre" else max(0, -x0)
    im = Image.new("L", (w, h), 0)
    ImageDraw.Draw(im).text((dx, base), c, font=f, fill=255, anchor="ls")
    px = im.load()
    out = [w]
    for y in range(h):
        for x in range(0, w, 2):
            q = []
            for xx in (x, x + 1):
                v = px[xx, y] if xx < w else 0
                q.append(int(round(15 * (v / 255.0) ** GAMMA)))
            out.append((q[0] << 4) | q[1])
    return out, im


def largeur_ancienne(nom, texte):
    """Largeur d'un texte avec l'ancienne police bitmap (pour comparer)."""
    src = open(os.path.join(LCD, nom + ".c"), encoding="latin-1").read()
    tab = re.search(r"\b%s\s*\[256\]\s*=\s*\{(.*?)\}" % nom, src, re.S).group(1)
    noms = [t.strip() for t in tab.split(",") if t.strip()]
    larg = {}
    for m in re.finditer(r"TCDATA\s+(\w+)\s*\[\d*\]\s*=\s*\{\s*(\d+)", src):
        larg[m.group(1)] = int(m.group(2))
    sp = int(re.search(r"%s_spacing\s*=\s*(\d+)" % nom, src).group(1))
    return sum(larg.get(noms[ord(c)], 0) for c in texte) + sp * (len(texte) - 1)


def main():
    apercu = sys.argv[sys.argv.index("--apercu") + 1] if "--apercu" in sys.argv else None
    c_out = ['// Généré par mac/genfonts.py : ne pas modifier à la main.',
             '// Polices Roboto / Roboto Mono (Apache 2.0), lissage 4 bits par pixel.',
             '#include "aafonts.h"', '']
    h_out = ['// Généré par mac/genfonts.py', '#ifndef AAFONTS_H_', '#define AAFONTS_H_',
             '#include <stdint.h>', '']
    total = 0
    for cnom, ancien, ttf, h, mode, sp, jeu in POLICES:
        f, base = taille(os.path.join(F, ttf), h, mode, sp, jeu, ancien)
        noms = {}
        feuille = Image.new("L", (16 * (h + 8), 6 * (h + 4)), 0)
        for i, c in enumerate(jeu):
            data, im = glyphe(f, base, h, c, mode)
            code = ord(c) if ord(c) < 128 else c.encode("cp1252")[0]
            n = "%s_%d" % (cnom, code)
            noms[code] = n
            total += len(data)
            c_out.append("static const uint8_t %s[%d] = {%s};" % (n, len(data), ",".join(str(b) for b in data)))
            if i < 96:
                feuille.paste(im, ((i % 16) * (h + 8), (i // 16) * (h + 4)))
        c_out.append("const uint8_t %s_height = %d;" % (cnom, h))
        c_out.append("const uint8_t %s_spacing = %d;" % (cnom, sp))
        c_out.append("const uint8_t* const %s[256] = {" % cnom)
        c_out.append(",".join(noms.get(i, noms[32]) for i in range(256)))
        c_out.append("};\n")
        h_out += ["extern const uint8_t* const %s[256];" % cnom,
                  "extern const uint8_t %s_height;" % cnom,
                  "extern const uint8_t %s_spacing;" % cnom]
        test = "".join(c for c in ECHANTILLON if c in jeu)
        nouveau = sum(largeur(f, c, mode) for c in test) + sp * (len(test) - 1)
        print("%-12s taille %2d px, cellule %d, largeur échantillon %3d px (ancienne %3d)" %
              (cnom, f.size, h, nouveau, largeur_ancienne(ancien, test) if ancien else 0))
        if apercu:
            os.makedirs(apercu, exist_ok=True)
            feuille.save(os.path.join(apercu, cnom + ".png"))
    h_out += ["", "#endif"]
    open(os.path.join(LCD, "aafonts.c"), "w").write("\n".join(c_out) + "\n")
    open(os.path.join(LCD, "aafonts.h"), "w").write("\n".join(h_out) + "\n")
    print("aafonts.c : %d octets de glyphes" % total)


if __name__ == "__main__":
    main()
