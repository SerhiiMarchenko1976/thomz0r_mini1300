#!/usr/bin/env python3
"""Analyse d'antenne avec un analyseur EU1KY (protocole RigExpert AA-xxx).

Exemples :
  python3 eu1ky.py --debut 13.5 --fin 14.5 --points 101
  python3 eu1ky.py --bande 40m --csv mesure.csv --png mesure.png
"""
import argparse, cmath, math, sys, time, glob
import serial

BANDES = {  # MHz
    "160m": (1.81, 2.0), "80m": (3.5, 3.8), "60m": (5.35, 5.37), "40m": (7.0, 7.2),
    "30m": (10.1, 10.15), "20m": (14.0, 14.35), "17m": (18.068, 18.168),
    "15m": (21.0, 21.45), "12m": (24.89, 24.99), "10m": (28.0, 29.7), "6m": (50.0, 52.0),
}


def trouver_port():
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if not ports:
        sys.exit("Aucun port /dev/cu.usbmodem* : l'analyseur est-il branché (USB ST-Link) ?")
    return ports[0]


class Analyseur:
    def __init__(self, port, baud=38400):
        self.s = serial.Serial(port, baud, timeout=2)
        time.sleep(0.2)
        self.s.reset_input_buffer()

    def envoi(self, texte):
        # octet par octet : le VCP du ST-Link se bloque sous macOS sur les rafales
        for b in texte.encode():
            self.s.write(bytes([b]))
            self.s.flush()
            time.sleep(0.002)

    def cmd(self, c, attente=0.3):
        self.s.reset_input_buffer()
        self.envoi(c + "\r")
        time.sleep(attente)
        return self.s.read(self.s.in_waiting or 1).decode(errors="replace").strip()

    def version(self):
        return self.cmd("VER")

    def balayage(self, f1_hz, f2_hz, points):
        centre, span = (f1_hz + f2_hz) / 2, f2_hz - f1_hz
        self.cmd(f"FQ{int(centre)}")
        self.cmd(f"SW{int(span)}")
        self.s.reset_input_buffer()
        self.envoi(f"FRX{points - 1}\r")
        buf, t0 = b"", time.time()
        while time.time() - t0 < 10 + points * 0.3:
            buf += self.s.read(4096)
            if b"OK" in buf:
                break
        mesures = []
        for ligne in buf.decode(errors="replace").replace("\n", "\r").split("\r"):
            p = ligne.strip().split(",")
            if len(p) == 3:
                try:
                    mesures.append((float(p[0]), float(p[1]), float(p[2])))
                except ValueError:
                    pass
        return mesures  # (MHz, R, X)


def gamma(r, x, z0=50.0):
    z = complex(r, x)
    return (z - z0) / (z + z0)


def ros(r, x, z0=50.0):
    g = abs(gamma(r, x, z0))
    return float("inf") if g >= 1 else (1 + g) / (1 - g)


def adaptation_L(r, x, f_mhz, z0=50.0):
    """Solutions de réseau L (sans pertes) pour adapter R+jX à z0. Retourne une liste de textes."""
    w = 2 * math.pi * f_mhz * 1e6
    def comp(xv):
        if abs(xv) < 1e-9:
            return "rien"
        if xv > 0:
            return f"L {xv / w * 1e6:.3f} µH"
        return f"C {1 / (w * -xv) * 1e12:.1f} pF"
    sols = []
    if r <= 0:
        return sols
    # Cas 1 : élément parallèle côté charge (si R > z0), puis série
    if r > z0 or (r * r + x * x) / r > z0:
        g, b = r / (r * r + x * x), -x / (r * r + x * x)
        for sgn in (1, -1):
            disc = g * (1 / z0 - g)
            if disc < 0:
                continue
            bsh = sgn * math.sqrt(disc) - b  # susceptance ajoutée en parallèle
            yt = complex(g, b + bsh)
            zt = 1 / yt
            xser = -zt.imag
            xsh = -1 / bsh if abs(bsh) > 1e-12 else float("inf")
            sols.append(f"parallèle côté antenne {comp(xsh)}, puis série {comp(xser)}")
    # Cas 2 : élément série côté charge (si R < z0), puis parallèle côté émetteur
    if r < z0:
        for sgn in (1, -1):
            xs = sgn * math.sqrt(r * (z0 - r)) - x
            zt = complex(r, x + xs)
            yt = 1 / zt
            bsh = -yt.imag
            xsh = -1 / bsh if abs(bsh) > 1e-12 else float("inf")
            sols.append(f"série côté antenne {comp(xs)}, puis parallèle côté émetteur {comp(xsh)}")
    return sols


def analyser(mesures, z0=50.0):
    lignes = []
    best = min(mesures, key=lambda m: ros(m[1], m[2], z0))
    f, r, x = best
    lignes.append(f"ROS minimal : {ros(r, x, z0):.2f} à {f:.4f} MHz (R={r:.1f} Ω, X={x:+.1f} Ω)")
    # Résonance : passage de X par zéro
    res = []
    for (f1, _, x1), (f2, _, x2) in zip(mesures, mesures[1:]):
        if x1 == 0 or x1 * x2 < 0:
            res.append(f1 + (f2 - f1) * (-x1) / (x2 - x1) if x2 != x1 else f1)
    if res:
        lignes.append("Résonance(s) (X=0) : " + ", ".join(f"{v:.4f} MHz" for v in res))
    else:
        tendance = "trop longue (résonance plus bas)" if mesures[0][2] > 0 else "trop courte (résonance plus haut)"
        lignes.append(f"Pas de résonance dans la plage. X garde le même signe : antenne probablement {tendance}.")
    # Bande passante ROS < 2
    sous2 = [m[0] for m in mesures if ros(m[1], m[2], z0) < 2]
    if sous2:
        lignes.append(f"ROS < 2 de {min(sous2):.4f} à {max(sous2):.4f} MHz ({(max(sous2) - min(sous2)) * 1000:.0f} kHz)")
    # Diagnostic
    if all(abs(m[1]) < 1 and abs(m[2]) > 1000 for m in mesures):
        lignes.append("Diagnostic : port ouvert (rien de branché, ou coax/antenne coupé).")
    elif all(abs(m[1]) < 2 and abs(m[2]) < 2 for m in mesures):
        lignes.append("Diagnostic : court-circuit au niveau du port.")
    else:
        if res:
            # Proposition de raccourcissement / allongement pour viser le centre de la bande
            pass
        if ros(r, x, z0) > 1.5:
            lignes.append(f"Adaptation en L à {f:.4f} MHz :")
            for s in adaptation_L(r, x, f, z0):
                lignes.append("  - " + s)
    return lignes


def conseil_longueur(f_res, f_cible):
    """Pour un dipôle/verticale : longueur proportionnelle à 1/f."""
    k = f_res / f_cible
    return f"Pour résonner à {f_cible:.3f} MHz, multiplier la longueur rayonnante par {k:.3f} ({(k - 1) * 100:+.1f} %)."


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port")
    ap.add_argument("--bande", choices=BANDES)
    ap.add_argument("--debut", type=float, help="MHz")
    ap.add_argument("--fin", type=float, help="MHz")
    ap.add_argument("--points", type=int, default=101)
    ap.add_argument("--cible", type=float, help="fréquence visée en MHz (défaut : centre de la plage)")
    ap.add_argument("--z0", type=float, default=50.0)
    ap.add_argument("--csv")
    ap.add_argument("--png")
    a = ap.parse_args()

    if a.bande:
        f1, f2 = BANDES[a.bande]
        marge = (f2 - f1) * 0.5
        f1, f2 = max(0.1, f1 - marge), f2 + marge
    elif a.debut and a.fin:
        f1, f2 = a.debut, a.fin
    else:
        ap.error("donner --bande ou --debut/--fin")

    an = Analyseur(a.port or trouver_port())
    print("Analyseur :", an.version())
    m = an.balayage(f1 * 1e6, f2 * 1e6, a.points)
    if not m:
        sys.exit("Aucune donnée reçue.")

    print(f"{'MHz':>10} {'R':>9} {'X':>9} {'ROS':>7}")
    for f, r, x in m:
        print(f"{f:10.4f} {r:9.1f} {x:+9.1f} {ros(r, x, a.z0):7.2f}")
    print()
    for l in analyser(m, a.z0):
        print(l)
    cible = a.cible or (f1 + f2) / 2
    res = [f1_ + (f2_ - f1_) * (-x1) / (x2 - x1) for (f1_, _, x1), (f2_, _, x2) in zip(m, m[1:]) if x1 * x2 < 0]
    if res:
        fres = min(res, key=lambda v: abs(v - cible))
        print(conseil_longueur(fres, cible))

    if a.csv:
        with open(a.csv, "w") as fh:
            fh.write("MHz,R,X,ROS\n")
            for f, r, x in m:
                fh.write(f"{f},{r},{x},{ros(r, x, a.z0):.3f}\n")
    if a.png:
        try:
            import matplotlib
        except ImportError:
            sys.exit("PNG impossible : installer matplotlib (pip3 install matplotlib)")
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        fr = [v[0] for v in m]
        fig, (ax1, ax2) = plt.subplots(2, 1, sharex=True, figsize=(9, 6))
        ax1.plot(fr, [min(ros(v[1], v[2], a.z0), 10) for v in m])
        ax1.set_ylabel("ROS"); ax1.set_ylim(1, 10); ax1.grid(True)
        ax2.plot(fr, [v[1] for v in m], label="R")
        ax2.plot(fr, [v[2] for v in m], label="X")
        ax2.axhline(0, color="k", lw=0.5); ax2.set_ylabel("Ω"); ax2.set_xlabel("MHz")
        ax2.legend(); ax2.grid(True)
        fig.tight_layout(); fig.savefig(a.png, dpi=120)
        print("Graphique :", a.png)


if __name__ == "__main__":
    main()
