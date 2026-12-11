#!/usr/bin/env python3
"""Pont TCP <-> port série pour utiliser le Mini1300 (firmware 1.0C+) avec NanoVNA-Saver.

NanoVNA-Saver ne liste que les vrais NanoVNA (USB 0483:5740) ; le ST-Link du Mini1300
(0483:374B) n'apparaît pas. On passe donc par son mode TCP :
  1. python3 nanovna_pont.py            (laisser tourner)
  2. dans NanoVNA-Saver : cocher « TCP », port = 127.0.0.1:5025, puis Connect.
"""
import argparse, glob, socket, sys, threading, time
import serial


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", help="port série (défaut : /dev/cu.usbmodem*)")
    ap.add_argument("--baud", type=int, default=38400)
    ap.add_argument("--tcp", type=int, default=5025)
    ap.add_argument("--gap", type=float, default=0.002, help="pause entre octets envoyés (s)")
    a = ap.parse_args()
    port = a.port or (sorted(glob.glob("/dev/cu.usbmodem*")) or [None])[0]
    if not port:
        sys.exit("Analyseur introuvable (/dev/cu.usbmodem*)")
    ser = serial.Serial(port, a.baud, timeout=0.05)
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", a.tcp))
    srv.listen(1)
    print(f"Pont {port} @ {a.baud} <-> 127.0.0.1:{a.tcp} (Ctrl-C pour arrêter)")
    while True:
        conn, addr = srv.accept()
        print("Connexion de", addr)
        stop = threading.Event()

        def ser_to_tcp():
            # Le ST-Link découpe les réponses en paquets USB de 32 octets : on ne transmet
            # que des lignes complètes (ou l'invite « ch> »), sinon NanoVNA-Saver lit des
            # demi-lignes quand son délai de lecture tombe entre deux paquets.
            buf, last = b"", time.time()
            while not stop.is_set():
                data = ser.read(4096)
                if data:
                    buf += data
                    last = time.time()
                cut = buf.rfind(b"\n") + 1
                if buf.endswith(b"ch> ") or buf.endswith(b"\r") or time.time() - last > 0.3:
                    cut = len(buf)
                if cut:
                    try:
                        conn.sendall(buf[:cut])
                    except OSError:
                        break
                    buf = buf[cut:]

        t = threading.Thread(target=ser_to_tcp, daemon=True)
        t.start()
        try:
            while True:
                data = conn.recv(4096)
                if not data:
                    break
                for b in data:  # octet par octet : le VCP du ST-Link se bloque sous macOS sur les rafales
                    ser.write(bytes([b]))
                    ser.flush()
                    time.sleep(a.gap)
        except OSError:
            pass
        stop.set()
        t.join()
        conn.close()
        print("Déconnecté")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
