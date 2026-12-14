#!/usr/bin/env python3
# Génère les croquis PNG de l'aide (un jeu par langue) et les paquets help-xx.zip.
# Usage : python3 docs/help/build_help.py   (depuis la racine du dépôt)
# Les textes sont dans docs/help/<LANG>/*.TXT (UTF-8). Résultat : docs/help/dist/help-<lang>.zip
# contenant HELP/<LANG>/..., à décompresser à la racine de la carte microSD.
import os, sys, zipfile
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, '..', '..', 'mac', 'fonts', 'Roboto-Medium.ttf')

BG = (18, 20, 26); CARD = (30, 33, 42); LINE = (170, 176, 190); TXT = (230, 233, 240)
ACC = (100, 181, 246); GOOD = (102, 187, 106); WARN = (255, 167, 38); BAD = (239, 83, 80); GRID = (72, 78, 94)

L = {
    'FR': dict(analyser='Mini1300', cable='câble de mesure', short='court-circuit', load='charge 50 ohms',
               open='circuit ouvert', step='1, 2, 3 : un étalon à la fois au bout du câble',
               dut='élément mesuré', dut2='filtre, atténuateur...', fault='défaut', dist='distance',
               tdr_note='le curseur donne la distance jusqu’au défaut', sd='carte microSD',
               langf='nom de la langue', pages='une page par écran', pics='croquis et photos',
               s21note='Étalonnage : ANT et VNA reliées par un câble court, sans l’élément.'),
    'EN': dict(analyser='Mini1300', cable='test cable', short='short', load='50 ohm load',
               open='open', step='1, 2, 3: one standard at a time at the cable end',
               dut='device under test', dut2='filter, attenuator...', fault='fault', dist='distance',
               tdr_note='the cursor gives the distance to the fault', sd='microSD card',
               langf='language name', pages='one page per screen', pics='sketches and photos',
               s21note='Calibration: ANT and VNA joined by a short cable, without the device.'),
}

def font(sz):
    return ImageFont.truetype(FONT, sz)

def new(w=460, h=176):
    im = Image.new('RGB', (w, h), BG)
    return im, ImageDraw.Draw(im)

def box(d, x0, y0, x1, y1, title, col=LINE, fill=CARD):
    d.rounded_rectangle((x0, y0, x1, y1), 6, fill=fill, outline=col, width=2)
    if title:
        f = font(15)
        w = d.textlength(title, font=f)
        d.text(((x0 + x1 - w) / 2, (y0 + y1) / 2 - 9), title, font=f, fill=TXT)

def port(d, x, y, name):
    d.ellipse((x - 7, y - 7, x + 7, y + 7), outline=ACC, width=2)
    d.text((x + 10, y + 4), name, font=font(12), fill=ACC)

def label(d, x, y, s, col=LINE, sz=13, center=False):
    f = font(sz)
    if center:
        x -= d.textlength(s, font=f) / 2
    d.text((x, y), s, font=f, fill=col)

def osl(t):
    im, d = new()
    box(d, 10, 40, 120, 120, t['analyser'])
    port(d, 120, 80, 'ANT')
    d.line((127, 80, 230, 80), fill=LINE, width=3)
    label(d, 150, 58, t['cable'], sz=12)
    d.rectangle((230, 72, 246, 88), outline=LINE, width=2)
    # trois étalons
    ys = [30, 80, 130]; names = [t['short'], t['open'], t['load']]; cols = [BAD, WARN, GOOD]  # ordre de l'assistant
    for i, (y, n, c) in enumerate(zip(ys, names, cols)):
        d.line((250, 80, 290, y), fill=GRID, width=1)
        d.rounded_rectangle((292, y - 13, 320, y + 13), 4, outline=c, width=2)
        label(d, 306, y - 8, str(i + 1), c, 13, center=True)
        label(d, 330, y - 9, n, TXT, 14)
    label(d, 10, 152, t['step'], LINE, 12)
    return im

def s21(t):
    im, d = new()
    box(d, 10, 30, 130, 130, t['analyser'])
    port(d, 130, 60, 'ANT')
    port(d, 130, 105, 'VNA')
    d.line((137, 60, 260, 60), fill=LINE, width=3)
    d.line((137, 105, 260, 105), fill=LINE, width=3)
    box(d, 260, 40, 440, 125, '', ACC)
    label(d, 350, 62, t['dut'], TXT, 15, center=True)
    label(d, 350, 86, t['dut2'], LINE, 12, center=True)
    label(d, 10, 150, t['s21note'], LINE, 12)
    return im

def tdr(t):
    im, d = new()
    box(d, 10, 20, 100, 70, t['analyser'])
    port(d, 100, 45, 'ANT')
    d.line((107, 45, 330, 45), fill=LINE, width=3)
    # défaut
    d.line((330, 33, 345, 57), fill=BAD, width=3); d.line((345, 33, 330, 57), fill=BAD, width=3)
    label(d, 338, 62, t['fault'], BAD, 12, center=True)
    d.line((350, 45, 440, 45), fill=GRID, width=3)
    # courbe
    gx0, gy0, gx1, gy1 = 30, 88, 440, 150
    d.rectangle((gx0, gy0, gx1, gy1), outline=GRID, width=1)
    pts = []
    for x in range(gx0, gx1):
        y = 128
        if 330 <= x < 336:
            y = 128 - (x - 330) * 6
        elif x >= 336:
            y = 92 + min(20, (x - 336) // 3)
        pts.append((x, y))
    d.line(pts, fill=ACC, width=2)
    d.line((337, gy0, 337, gy1), fill=WARN, width=1)
    d.line((107, 160, 335, 160), fill=LINE, width=1)
    d.polygon([(335, 160), (327, 156), (327, 164)], fill=LINE)
    label(d, 120, 158, '', LINE)
    label(d, 220, 160, t['dist'], LINE, 12, center=True)
    label(d, 30, 160, '', LINE)
    label(d, 30, 4, t['tdr_note'], LINE, 12)
    return im

def sdcard(t, lang):
    im, d = new(460, 150)
    f = font(14)
    rows = [(0, t['sd'], LINE, ''), (1, '/HELP', ACC, ''), (2, '/' + lang, ACC, ''),
            (3, 'LANG.TXT', TXT, t['langf']), (3, 'SINGLE.TXT, SWEEP.TXT...', TXT, t['pages']),
            (3, 'OSL.PNG, TDR.PNG...', TXT, t['pics']), (2, '/EN, /DE...', LINE, '')]
    for i, (lv, s, c, note) in enumerate(rows):
        x = 14 + lv * 26; y = 6 + i * 20
        if lv:
            d.line((x - 16, y + 9, x - 4, y + 9), fill=GRID)
            d.line((x - 16, y - 8, x - 16, y + 9), fill=GRID)
        d.text((x, y), s, font=f, fill=c)
        if note:
            d.text((300, y + 1), note, font=font(12), fill=LINE)
    return im

def main():
    dist = os.path.join(HERE, 'dist')
    os.makedirs(dist, exist_ok=True)
    for lang, t in L.items():
        folder = os.path.join(HERE, lang)
        if not os.path.isdir(folder):
            continue
        for name, im in (('OSL', osl(t)), ('S21', s21(t)), ('TDR', tdr(t)), ('SDCARD', sdcard(t, lang))):
            assert im.width <= 476 and im.height <= 190
            im.save(os.path.join(folder, name + '.PNG'), optimize=True)
        z = os.path.join(dist, 'help-%s.zip' % lang.lower())
        with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as zf:
            for fn in sorted(os.listdir(folder)):
                base, ext = os.path.splitext(fn)
                assert len(base) <= 8 and len(ext) <= 4 and fn == fn.upper(), fn  # FatFs sans LFN : 8.3
                zf.write(os.path.join(folder, fn), 'HELP/%s/%s' % (lang, fn))
        print(z, os.path.getsize(z))

if __name__ == '__main__':
    main()
