/*
 * Mini1300 2.4.1 : small QR code encoder (byte mode, error correction M, versions 1 to 6).
 * Licence GPL v3.
 */
#ifndef QRCODE_H
#define QRCODE_H
#include <stdint.h>

#define QR_MAX_SIZE 41  /* version 6 */

/* Encodes text (up to 106 bytes). out[y * QR_MAX_SIZE + x] = 1 for a dark module.
   Returns the number of modules per side, 0 if the text is too long. */
int QR_Encode(const char *text, uint8_t *out);

#endif
