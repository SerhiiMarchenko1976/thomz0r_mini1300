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
               s21note='Étalonnage : ANT et VNA reliées par un câble court, sans l’élément.',
               end='bout du câble', s21cal=['Câble court', 'entre VNA et ANT,', 'puis Start.'], s21cal2='Retirez-le à la fin.',
               chk1='1. Débranchez la charge', chk2='2. Rebranchez-la, serrez', chk3='3. Measure : les valeurs',
               chk4='    ne doivent pas bouger',
               hw=['Cavalier', 'Scan', 'Plausible ?', 'Save', 'Retirer le', 'cavalier'], hwnote='puis refaites l’étalonnage OSL au bout du câble',
               hwno='non : Discard, rien ne change', hwmode='mode HW', hwmode2='posé',
               cal_h=['Étalonnage', 'Quand', 'À brancher'],
               cal_r=[('OSL', 'nouveau câble ou adaptateur', 'court, ouvert, charge'),
                      ('|S21| Gain', 'une fois, après un HW', 'câble ANT - VNA'),
                      ('HW', 'carte neuve ou réparée', 'cavalier HW'),
                      ('Fréquence', 'une fois, ou si Find Freq. décale', 'talkie, sans câble'),
                      ('Oscillator Test', 'nouveau Si5351', 'rien')]),
    'EN': dict(analyser='Mini1300', cable='test cable', short='short', load='50 ohm load',
               open='open', step='1, 2, 3: one standard at a time at the cable end',
               dut='device under test', dut2='filter, attenuator...', fault='fault', dist='distance',
               tdr_note='the cursor gives the distance to the fault', sd='microSD card',
               langf='language name', pages='one page per screen', pics='sketches and photos',
               s21note='Calibration: ANT and VNA joined by a short cable, without the device.',
               end='cable end', s21cal=['Short cable', 'from VNA to ANT,', 'then Start.'], s21cal2='Remove it at the end.',
               chk1='1. Unplug the load', chk2='2. Plug it back, tighten', chk3='3. Measure: the values',
               chk4='    must not move',
               hw=['Jumper', 'Scan', 'Plausible?', 'Save', 'Remove the', 'jumper'], hwnote='then redo the OSL calibration at the cable end',
               hwno='no: Discard, nothing changes', hwmode='HW mode', hwmode2='set',
               cal_h=['Calibration', 'When', 'Connect'],
               cal_r=[('OSL', 'new cable or adapter', 'short, open, load'),
                      ('|S21| Gain', 'once, after a HW one', 'cable ANT - VNA'),
                      ('HW', 'new or repaired board', 'HW jumper'),
                      ('Frequency', 'once, or if Find Freq. is off', 'PMR446 talkie on air'),
                      ('Oscillator Test', 'new Si5351', 'nothing')]),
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

CASE = (24, 24, 28); SCREEN = (16, 32, 64); GOLD = (212, 175, 55); STEEL = (190, 190, 190); COAX = (196, 150, 110)

def mini(d, x, y, w=150, h=96):
    """Mini1300 seen from the front, sockets on the top edge. Returns (vna_x, ant_x, top_y)."""
    d.rounded_rectangle((x, y, x + w, y + h), 7, fill=CASE, outline=LINE, width=2)
    label(d, x + w / 2, y + 4, 'Mini1300', TXT, 11, center=True)
    d.rectangle((x + 22, y + 20, x + w - 10, y + h - 10), fill=SCREEN, outline=LINE)
    for k in range(3):
        d.rectangle((x + 6, y + 22 + k * 22, x + 16, y + 36 + k * 22), outline=GRID)
    vx, ax = x + 0.28 * w, x + 0.62 * w
    d.rectangle((vx - 4, y - 12, vx + 4, y), fill=GOLD)                 # SMA
    d.rectangle((ax - 10, y - 14, ax + 10, y), fill=STEEL)              # N
    d.rectangle((ax - 7, y - 17, ax + 7, y - 14), fill=(150, 150, 150))
    label(d, vx - 30, y - 16, 'VNA', ACC, 12)
    label(d, ax + 13, y - 16, 'ANT', ACC, 12)
    return vx, ax, y - 17

def osl2(t):
    im, d = new(460, 180)
    vx, ax, ty = mini(d, 12, 70)
    # cable from ANT to the right, then the cable end
    d.line([(ax, ty), (ax, 30), (250, 30)], fill=COAX, width=4, joint='curve')
    d.rectangle((250, 22, 264, 38), fill=STEEL)
    label(d, 222, 6, t['end'], LINE, 12, center=True)
    ys = [40, 90, 140]; names = [t['short'], t['open'], t['load']]; cols = [BAD, WARN, GOOD]
    for i, (y, n, c) in enumerate(zip(ys, names, cols)):
        d.line((266, 30, 300, y), fill=GRID, width=1)
        d.rounded_rectangle((302, y - 13, 330, y + 13), 4, outline=c, width=2)
        label(d, 316, y - 8, str(i + 1), c, 13, center=True)
        label(d, 338, y - 9, n, TXT, 14)
    label(d, 12, 168 - 4, t['step'], LINE, 12)
    return im

def oslchk(t):
    im, d = new(460, 150)
    vx, ax, ty = mini(d, 12, 44)
    d.line([(ax, ty), (ax, 14), (190, 14)], fill=COAX, width=4)
    d.rectangle((190, 6, 204, 22), fill=STEEL)
    d.rounded_rectangle((214, 2, 242, 26), 4, outline=GOOD, width=2)
    label(d, 228, 5, '50', GOOD, 12, center=True)
    d.line((206, 34, 240, 34), fill=WARN, width=2); d.polygon([(206, 34), (213, 30), (213, 38)], fill=WARN)
    d.polygon([(240, 34), (233, 30), (233, 38)], fill=WARN)
    for i, k in enumerate(('chk1', 'chk2', 'chk3', 'chk4')):
        label(d, 200, 56 + i * 20, t[k], TXT if i < 3 else TXT, 14)
    return im

def s21cal(t):
    im, d = new(460, 160)
    vx, ax, ty = mini(d, 20, 56, 170, 96)
    # loop from VNA to ANT
    d.arc((vx, ty - 40, ax, ty + 40), 180, 360, fill=COAX, width=4)
    for i, l in enumerate(t['s21cal']):
        label(d, 240, 40 + i * 22, l, TXT, 15)
    label(d, 240, 112, t['s21cal2'], LINE, 13)
    return im

def hwcal(t):
    im, d = new(460, 150)
    w = t['hw']
    xs = [4, 97, 190, 283, 376]
    labels = [(w[0], t['hwmode2']), (w[1], ''), (w[2], ''), (w[3], ''), (w[4], w[5])]
    cols = [WARN, ACC, LINE, GOOD, WARN]
    for i, ((a, b), x, c) in enumerate(zip(labels, xs, cols)):
        bw = 80
        d.rounded_rectangle((x, 34, x + bw, 84), 6, fill=CARD, outline=c, width=2)
        label(d, x + bw / 2, 40 if b else 50, a, TXT, 13, center=True)
        if b:
            label(d, x + bw / 2, 60, b, TXT, 13, center=True)
        if i < 4:
            nx = xs[i + 1]
            d.line((x + bw + 2, 59, nx - 4, 59), fill=LINE, width=2)
            d.polygon([(nx - 3, 59), (nx - 10, 55), (nx - 10, 63)], fill=LINE)
    label(d, 224, 92, t['hwno'], BAD, 12, center=True)
    label(d, 8, 122, t['hwnote'], LINE, 13)
    return im

def calib(t):
    im, d = new(460, 146) #148 max, else the help puts it alone on page 2
    xs = [8, 136, 330]
    for x, h in zip(xs, t['cal_h']):
        label(d, x, 6, h, ACC, 13)
    d.line((8, 26, 452, 26), fill=GRID)
    for i, (a, b, c) in enumerate(t['cal_r']):
        y = 32 + i * 22
        label(d, xs[0], y, a, TXT, 14)
        label(d, xs[1], y + 1, b, LINE, 13)
        label(d, xs[2], y + 1, c, LINE, 13)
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
        for name, im in (('OSL', osl2(t)), ('OSLCHK', oslchk(t)), ('S21', s21(t)), ('S21CAL', s21cal(t)), ('HWCAL', hwcal(t)),
                         ('CALIB', calib(t)), ('TDR', tdr(t)), ('SDCARD', sdcard(t, lang))):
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
