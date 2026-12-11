"""Style « cyberpunk clean » commun au menu principal et aux boutons-images (1.0E).

Fond nuit, grille discrète, tuiles à coins coupés, néon cyan, petites touches magenta,
icônes vectorielles dessinées ici (traits fins + léger halo)."""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops

ICI = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(ICI, "..", "fonts")
SS = 4

FOND = (7, 10, 17)
GRILLE = (13, 20, 32)
TUILE_HAUT = (20, 30, 46)
TUILE_BAS = (11, 17, 27)
CYAN = (40, 215, 255)
CYAN_DOUX = (30, 120, 160)
MAGENTA = (255, 50, 190)
BLANC = (232, 242, 250)
GRIS = (120, 140, 160)


def police(nom, taille):
    return ImageFont.truetype(os.path.join(FONTS, nom), taille)


def degrade(w, h, c1, c2):
    g = Image.new("RGB", (1, h))
    for y in range(h):
        t = y / max(1, h - 1)
        g.putpixel((0, y), tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3)))
    return g.resize((w, h))


def fond(img, x0=0, y0=0, x1=None, y1=None, pas=16):
    """Fond nuit + grille très discrète."""
    d = ImageDraw.Draw(img)
    x1 = img.width if x1 is None else x1
    y1 = img.height if y1 is None else y1
    d.rectangle((x0, y0, x1, y1), fill=FOND)
    for x in range(x0 + pas // 2, x1, pas):
        d.line((x, y0, x, y1), fill=GRILLE)
    for y in range(y0 + pas // 2, y1, pas):
        d.line((x0, y, x1, y), fill=GRILLE)


def poly_coupe(x0, y0, x1, y1, c):
    """Rectangle aux coins haut-gauche et bas-droit coupés en biseau de c pixels."""
    return [(x0 + c, y0), (x1, y0), (x1, y1 - c), (x1 - c, y1), (x0, y1), (x0, y0 + c)]


def tuile(img, x0, y0, x1, y1, coupe=8, accent=MAGENTA, bord=CYAN_DOUX, haut=TUILE_HAUT, bas=TUILE_BAS):
    """Dessine une tuile à coins coupés (anti-aliasée par suréchantillonnage) sur img (RGB)."""
    w, h = x1 - x0 + 1, y1 - y0 + 1
    big = img.crop((x0, y0, x1 + 1, y1 + 1)).resize((w * SS, h * SS), Image.NEAREST)
    m_ext = Image.new("L", big.size, 0)
    m_int = Image.new("L", big.size, 0)
    s = SS
    ImageDraw.Draw(m_ext).polygon([(a * s, b * s) for a, b in poly_coupe(0, 0, w - 1 + 0.99, h - 1 + 0.99, coupe)], fill=255)
    ImageDraw.Draw(m_int).polygon([(a * s, b * s) for a, b in poly_coupe(1, 1, w - 2 + 0.99, h - 2 + 0.99, coupe - 0.6)], fill=255)
    big.paste(Image.new("RGB", big.size, bord), (0, 0), m_ext)
    big.paste(degrade(big.width, big.height, haut, bas), (0, 0), m_int)
    d = ImageDraw.Draw(big)
    # biseaux en néon cyan, petite marque magenta en bas à gauche
    d.line([(0, coupe * s), (coupe * s, 0)], fill=CYAN, width=int(1.3 * s))
    d.line([((w - coupe) * s, h * s), (w * s, (h - coupe) * s)], fill=CYAN, width=int(1.3 * s))
    if accent:
        d.line([(1.5 * s, (h - 2) * s), (11 * s, (h - 2) * s)], fill=accent, width=int(1.2 * s))
    img.paste(big.resize((w, h), Image.LANCZOS), (x0, y0))


# ------------------------------------------------------------------ icônes vectorielles
# Chaque icône est dessinée dans une boîte 40 x 28 (unités), sur deux calques : trait (cyan) et accent (magenta).

def _icones():
    import math

    def sinus(d, x0, y0, w, a, per=1.0, pts=40, **k):
        P = [(x0 + w * i / pts, y0 - a * math.sin(2 * math.pi * per * i / pts)) for i in range(pts + 1)]
        d.line(P, **k)

    def single(t, a):
        t.ellipse((22, 4, 38, 20), width=2); t.line((30, 1, 30, 23), width=2); t.line((19, 12, 41, 12), width=2)
        a.ellipse((28, 10, 32, 14), fill=255)
        sinus(t, 0, 18, 18, 5, 1.5, width=2)

    def sweep(t, a):
        t.line((2, 2, 2, 26, 39, 26), width=2)
        P = [(4, 6), (10, 7), (15, 10), (19, 17), (21, 22), (23, 17), (27, 10), (32, 7), (38, 6)]
        a.line(P, width=2, joint="curve")

    def multi(t, a):
        for i, (x, k) in enumerate([(7, 9), (17, 17), (27, 7), (36, 14)]):
            t.line((x, 2, x, 26), width=2)
            (a if i % 2 else t).rectangle((x - 3, k - 2, x + 3, k + 2), fill=255)

    def tune(t, a):
        t.arc((2, 4, 38, 40), 200, 340, width=2)
        for ang in range(205, 340, 22):
            r1, r2 = 18, 15
            c = (20, 22)
            t.line((c[0] + r1 * math.cos(math.radians(ang)), c[1] + r1 * math.sin(math.radians(ang)),
                    c[0] + r2 * math.cos(math.radians(ang)), c[1] + r2 * math.sin(math.radians(ang))), width=1)
        a.line((20, 22, 29, 8), width=2)
        t.ellipse((17, 19, 23, 25), fill=255)

    def s21(t, a):
        t.line((1, 14, 10, 14), width=2); t.line((30, 14, 39, 14), width=2)
        t.polygon([(11, 4), (11, 24), (29, 14)], outline=255, width=2)
        a.line((14, 10, 14, 18), width=2); a.line((10, 14, 18, 14), width=2)

    def find(t, a):
        for i, h in enumerate([4, 8, 6, 14, 20, 12, 7, 5, 9, 4]):
            t.line((2 + i * 3, 24, 2 + i * 3, 24 - h), width=2)
        a.ellipse((25, 2, 37, 14), width=2); a.line((35, 13, 39, 18), width=2)

    def quartz(t, a):
        t.line((1, 14, 10, 14), width=2); t.line((30, 14, 39, 14), width=2)
        t.line((11, 5, 11, 23), width=2); t.line((29, 5, 29, 23), width=2)
        a.rectangle((15, 3, 25, 25), outline=255, width=2)

    def tdr(t, a):
        t.line((1, 22, 8, 22, 8, 6, 22, 6, 22, 22, 39, 22), width=2)
        a.line((26, 22, 29, 16, 32, 22), width=2)
        t.line((1, 26, 39, 26), width=1)

    def lc(t, a):
        for i in range(3):
            t.arc((2 + i * 6, 8, 10 + i * 6, 20), 180, 360, width=2)
        t.line((0, 14, 2, 14), width=2); t.line((20, 14, 24, 14), width=2)
        a.line((26, 5, 26, 23), width=2); a.line((31, 5, 31, 23), width=2)
        t.line((31, 14, 39, 14), width=2)

    def dsp(t, a):
        t.rectangle((10, 3, 30, 25), outline=255, width=2)
        for y in (7, 12, 16, 21):
            t.line((5, y, 9, y), width=1); t.line((31, y, 35, y), width=1)
        sinus(a, 13, 14, 14, 5, 1.5, width=2)

    def settings(t, a):
        c, r1, r2 = (20, 14), 12, 9
        P = []
        for i in range(16):
            ang = math.radians(i * 22.5 + 11.25)
            r = r1 if (i // 1) % 2 == 0 else r2
            P.append((c[0] + r * math.cos(ang), c[1] + r * math.sin(ang)))
        t.polygon(P, outline=255, width=2)
        a.ellipse((16, 10, 24, 18), width=2)

    def snap(t, a):
        t.rounded_rectangle((5, 7, 35, 26), radius=3, width=2); t.line((13, 7, 16, 3, 24, 3, 27, 7), width=2)
        a.ellipse((14, 10, 26, 22), width=2)

    def voice(t, a):
        t.rounded_rectangle((14, 1, 26, 18), radius=6, width=2)
        t.arc((9, 6, 31, 23), 0, 180, width=2); t.line((20, 23, 20, 27), width=2)
        for i, x in enumerate((31, 35, 39)):
            a.arc((x - 6, 6, x, 18), 300, 60, width=1 if i else 2)

    def rfgen(t, a):
        t.rectangle((1, 6, 17, 22), outline=255, width=2)
        sinus(t, 4, 14, 11, 4, 1, width=1)
        a.line((19, 14, 26, 14), width=2); a.polygon([(26, 10), (31, 14), (26, 18)], fill=255)
        sinus(t, 31, 14, 9, 5, 1, width=2)

    def wspr(t, a):
        t.line((20, 10, 13, 27), width=2); t.line((20, 10, 27, 27), width=2); t.line((16, 20, 24, 20), width=1)
        a.ellipse((18, 8, 22, 12), fill=255)
        for r in (6, 11):
            t.arc((20 - r, 10 - r, 20 + r, 10 + r), 200, 250, width=2)
            t.arc((20 - r, 10 - r, 20 + r, 10 + r), 290, 340, width=2)

    def home(t, a):
        t.line((3, 14, 20, 2, 37, 14), width=2); t.rectangle((8, 13, 32, 26), outline=255, width=2)
        a.rectangle((17, 18, 23, 26), fill=255)

    def zoomin(t, a):
        t.ellipse((6, 2, 28, 24), width=2); t.line((25, 21, 34, 27), width=3)
        a.line((12, 13, 22, 13), width=2); a.line((17, 8, 17, 18), width=2)

    def zoomout(t, a):
        t.ellipse((6, 2, 28, 24), width=2); t.line((25, 21, 34, 27), width=3)
        a.line((12, 13, 22, 13), width=2)

    def scan(t, a):
        for i, h in enumerate([2, 5, 9, 14, 20, 14, 9, 5, 2]):
            (a if i == 4 else t).line((4 + i * 4, 14 - h / 2, 4 + i * 4, 14 + h / 2), width=2)

    def freq(t, a):
        t.ellipse((6, 1, 32, 27), width=2); t.ellipse((14, 1, 24, 27), width=1)
        t.line((6, 14, 32, 14), width=1)
        a.arc((6, -6, 32, 14), 30, 150, width=1); a.arc((6, 14, 32, 34), 210, 330, width=1)

    return dict(single=single, sweep=sweep, multi=multi, tune=tune, s21=s21, find=find, quartz=quartz, tdr=tdr,
                lc=lc, dsp=dsp, settings=settings, snap=snap, voice=voice, rfgen=rfgen, wspr=wspr,
                home=home, zoomin=zoomin, zoomout=zoomout, scan=scan, capture=snap, freq=freq)


ICONES = _icones()


class _Echelle:
    """Proxy ImageDraw qui met les coordonnées (unités 40x28) à l'échelle."""
    def __init__(self, d, k):
        self.d, self.k = d, k

    def _p(self, xy):
        if isinstance(xy[0], (tuple, list)):
            return [(x * self.k, y * self.k) for x, y in xy]
        return [v * self.k for v in xy]

    def __getattr__(self, nom):
        f = getattr(self.d, nom)

        def g(xy, *args, **kw):
            if "width" in kw:
                kw["width"] = max(1, int(round(kw["width"] * self.k / 1.8)))
            if "radius" in kw:
                kw["radius"] = kw["radius"] * self.k
            if nom in ("line", "arc") and "fill" not in kw:
                kw["fill"] = 255
            if nom in ("ellipse", "rectangle", "rounded_rectangle", "polygon") and "fill" not in kw and "outline" not in kw:
                kw["outline"] = 255
            return f(self._p(xy), *args, **kw)
        return g


def icone(img, nom, cx, cy, hauteur=28, couleur=CYAN, accent=MAGENTA, halo=True):
    """Dessine l'icône nom centrée en (cx, cy) ; hauteur en pixels pour la boîte de 28 unités."""
    k = hauteur / 28.0 * SS
    W, H = int(44 * k), int(32 * k)
    t = Image.new("L", (W, H), 0)
    a = Image.new("L", (W, H), 0)
    dt, da = ImageDraw.Draw(t), ImageDraw.Draw(a)
    # marge de 2 unités autour de la boîte 40x28
    class Dec:
        def __init__(s, d): s.d = d
        def __getattr__(s, n):
            f = getattr(s.d, n)
            def g(xy, *ar, **kw):
                if isinstance(xy[0], (tuple, list)):
                    xy = [(x + 2, y + 2) for x, y in xy]
                else:
                    xy = [v + 2 for v in xy]
                return f(xy, *ar, **kw)
            return g
    ICONES[nom](Dec(_Echelle(dt, k)), Dec(_Echelle(da, k)))
    w, h = int(44 * k / SS), int(32 * k / SS)
    t = t.resize((w, h), Image.LANCZOS)
    a = a.resize((w, h), Image.LANCZOS)
    x0, y0 = int(cx - w / 2), int(cy - h / 2)
    if halo:
        glow = ImageChops.lighter(t, a).filter(ImageFilter.GaussianBlur(2.2)).point(lambda v: int(v * 0.55))
        img.paste(Image.new("RGB", (w, h), CYAN_DOUX), (x0, y0), glow)
    img.paste(Image.new("RGB", (w, h), couleur), (x0, y0), t)
    img.paste(Image.new("RGB", (w, h), accent), (x0, y0), a)


def texte_espace(d, xy, txt, font, fill, espace=1.0, anchor="mm"):
    """Texte avec un léger espacement des lettres (look technique), centré sur xy."""
    largeurs = [font.getlength(c) for c in txt]
    total = sum(largeurs) + espace * (len(txt) - 1)
    x = xy[0] - total / 2 if anchor[0] == "m" else xy[0]
    for c, lw in zip(txt, largeurs):
        d.text((x, xy[1]), c, font=font, fill=fill, anchor="l" + anchor[1])
        x += lw + espace


# ------------------------------------------------------------------ thème A (1.0F) : une couleur vive par fonction
A_FOND = (18, 20, 26)
A_BARRE = (30, 33, 42)        # en-tête et barre d'état (= STATUS_BG de mainwnd.c)
A_TEXTE2 = (170, 176, 190)
A_COULEURS = [[(33, 150, 243), (0, 150, 136), (103, 58, 183), (233, 30, 99), (255, 152, 0)],
              [(76, 175, 80), (121, 85, 72), (0, 188, 212), (255, 87, 34), (156, 39, 176)],
              [(96, 125, 139), (63, 81, 181), (244, 67, 54), (175, 190, 40), (3, 169, 244)]]
A_BOUTON = (55, 71, 79)       # boutons « vides » des sous-écrans (gris bleuté)


def clair(c, f):
    return tuple(min(255, int(v + (255 - v) * f)) for v in c)


def sombre(c, f):
    return tuple(int(v * (1 - f)) for v in c)


def tuile_ronde(img, x0, y0, x1, y1, couleur, r=8):
    """Tuile pleine arrondie avec léger dégradé vertical, coins lissés sur le fond existant."""
    w, h = x1 - x0 + 1, y1 - y0 + 1
    big = img.crop((x0, y0, x1 + 1, y1 + 1)).resize((w * SS, h * SS), Image.NEAREST)
    m = Image.new("L", big.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), radius=r * SS, fill=255)
    big.paste(degrade(big.width, big.height, clair(couleur, .08), sombre(couleur, .25)), (0, 0), m)
    img.paste(big.resize((w, h), Image.LANCZOS), (x0, y0))
