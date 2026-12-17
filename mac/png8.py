"""PNG 8 bits à palette en un seul bloc IDAT, pour les images plein écran du firmware (2.4.4).
Un seul IDAT : LCD_DrawPng le décompresse directement depuis la flash, sans copie en SDRAM."""
import struct, zlib


def png8(img):
    """img : image PIL en mode "P" (palette) -> octets du fichier PNG."""
    w, h = img.size
    pal = img.getpalette()[:768]
    pal += [0] * (768 - len(pal))
    px = img.tobytes()
    raw = b"".join(b"\0" + px[y * w:(y + 1) * w] for y in range(h))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
            + chunk(b"PLTE", bytes(pal)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
