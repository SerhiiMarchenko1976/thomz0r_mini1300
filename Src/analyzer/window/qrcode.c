/*
 * Mini1300 2.4.1 : small QR code encoder (ISO/IEC 18004), byte mode, error correction level M,
 * versions 1 to 6 (one alignment pattern, no version information). Enough for a web address.
 * Licence GPL v3.
 */
#include <string.h>
#include "qrcode.h"

#define N QR_MAX_SIZE

/* error correction M : data codewords per block, number of blocks, ECC codewords per block */
static const uint8_t blkData[7] = { 0, 16, 28, 44, 32, 43, 27 };
static const uint8_t blkNum[7]  = { 0, 1, 1, 1, 2, 2, 4 };
static const uint8_t blkEcc[7]  = { 0, 10, 16, 26, 18, 24, 16 };

static uint8_t mods[N * N], func[N * N];
static int sz;

#define M(x, y) mods[(y) * N + (x)]
#define F(x, y) func[(y) * N + (x)]

static void setf(int x, int y, int dark)
{
    M(x, y) = (uint8_t)dark;
    F(x, y) = 1;
}

static uint8_t gmul(uint8_t x, uint8_t y)
{
    int z = 0;
    for (int i = 7; i >= 0; i--)
    {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        z ^= ((y >> i) & 1) * x;
    }
    return (uint8_t)z;
}

/* Reed-Solomon remainder of data[0..n-1] for degree ecc */
static void rs(const uint8_t *data, int n, int ecc, uint8_t *out)
{
    uint8_t div[30], root = 1;
    memset(div, 0, sizeof(div));
    div[ecc - 1] = 1;
    for (int i = 0; i < ecc; i++)
    {
        for (int j = 0; j < ecc; j++)
        {
            div[j] = gmul(div[j], root);
            if (j + 1 < ecc)
                div[j] ^= div[j + 1];
        }
        root = gmul(root, 2);
    }
    memset(out, 0, (size_t)ecc);
    for (int k = 0; k < n; k++)
    {
        uint8_t f = data[k] ^ out[0];
        memmove(out, out + 1, (size_t)(ecc - 1));
        out[ecc - 1] = 0;
        for (int i = 0; i < ecc; i++)
            out[i] ^= gmul(div[i], f);
    }
}

static void draw_format(int mask)
{
    int data = (0 << 3) | mask, rem = data; /* level M = 00 */
    for (int i = 0; i < 10; i++)
        rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    int bits = ((data << 10) | rem) ^ 0x5412;
    for (int i = 0; i <= 5; i++)
        setf(8, i, (bits >> i) & 1);
    setf(8, 7, (bits >> 6) & 1);
    setf(8, 8, (bits >> 7) & 1);
    setf(7, 8, (bits >> 8) & 1);
    for (int i = 9; i < 15; i++)
        setf(14 - i, 8, (bits >> i) & 1);
    for (int i = 0; i < 8; i++)
        setf(sz - 1 - i, 8, (bits >> i) & 1);
    for (int i = 8; i < 15; i++)
        setf(8, sz - 15 + i, (bits >> i) & 1);
    setf(8, sz - 8, 1); /* dark module */
}

static void draw_functions(int ver)
{
    for (int i = 0; i < sz; i++)
    {
        setf(6, i, i % 2 == 0);
        setf(i, 6, i % 2 == 0);
    }
    const int cx[3] = { 3, sz - 4, 3 }, cy[3] = { 3, 3, sz - 4 };
    for (int f = 0; f < 3; f++)
        for (int dy = -4; dy <= 4; dy++)
            for (int dx = -4; dx <= 4; dx++)
            {
                int x = cx[f] + dx, y = cy[f] + dy;
                if (x < 0 || y < 0 || x >= sz || y >= sz)
                    continue;
                int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy;
                if (e > d) d = e;
                setf(x, y, d != 2 && d != 4);
            }
    if (ver >= 2)
    {
        int c = sz - 7;
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++)
            {
                int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy;
                if (e > d) d = e;
                setf(c + dx, c + dy, d != 1);
            }
    }
    draw_format(0); /* reserves the format areas */
}

static int mask_bit(int m, int x, int y)
{
    switch (m)
    {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

static void apply_mask(int m)
{
    for (int y = 0; y < sz; y++)
        for (int x = 0; x < sz; x++)
            if (!F(x, y) && mask_bit(m, x, y))
                M(x, y) ^= 1;
}

static int penalty(void)
{
    int p = 0, dark = 0;
    for (int pass = 0; pass < 2; pass++) /* rows, then columns */
        for (int a = 0; a < sz; a++)
        {
            int run = 0, last = -1;
            for (int b = 0; b < sz; b++)
            {
                int v = pass ? M(a, b) : M(b, a);
                if (v == last)
                {
                    run++;
                    if (run == 5) p += 3;
                    else if (run > 5) p++;
                }
                else
                {
                    run = 1;
                    last = v;
                }
            }
            for (int b = 0; b + 11 <= sz; b++) /* 1:1:3:1:1 with 4 light modules on one side */
            {
                static const uint8_t pa[11] = { 1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0 };
                int ok1 = 1, ok2 = 1;
                for (int k = 0; k < 11; k++)
                {
                    int v = pass ? M(a, b + k) : M(b + k, a);
                    if (v != pa[k]) ok1 = 0;
                    if (v != pa[10 - k]) ok2 = 0;
                }
                p += 40 * (ok1 + ok2);
            }
        }
    for (int y = 0; y + 1 < sz; y++)
        for (int x = 0; x + 1 < sz; x++)
        {
            int v = M(x, y);
            if (v == M(x + 1, y) && v == M(x, y + 1) && v == M(x + 1, y + 1))
                p += 3;
        }
    for (int i = 0; i < sz; i++)
        for (int j = 0; j < sz; j++)
            dark += M(j, i);
    int total = sz * sz, d = dark * 20 - total * 10;
    if (d < 0) d = -d;
    int k = (d + total - 1) / total - 1;
    if (k > 0)
        p += k * 10;
    return p;
}

int QR_Encode(const char *text, uint8_t *out)
{
    int len = (int)strlen(text), ver;
    for (ver = 1; ver <= 6; ver++)
        if (len + 2 <= blkData[ver] * blkNum[ver]) /* 4 + 8 bits of header, then the bytes */
            break;
    if (ver > 6)
        return 0;
    sz = 17 + 4 * ver;
    int nd = blkData[ver] * blkNum[ver], ne = blkEcc[ver], nb = blkNum[ver], bd = blkData[ver];

    /* data codewords */
    uint8_t data[108], all[172];
    int bit = 0;
    memset(data, 0, sizeof(data));
#define PUT(v, n) for (int q_ = (n) - 1; q_ >= 0; q_--, bit++) if (((v) >> q_) & 1) data[bit >> 3] |= (uint8_t)(0x80 >> (bit & 7))
    PUT(4, 4);
    PUT(len, 8);
    for (int i = 0; i < len; i++)
        PUT((uint8_t)text[i], 8);
    int term = nd * 8 - bit;
    bit += term < 4 ? term : 4;
    bit = (bit + 7) & ~7;
    for (int i = bit / 8, pad = 0xEC; i < nd; i++, pad ^= 0xEC ^ 0x11)
        data[i] = (uint8_t)pad;
#undef PUT

    /* blocks, error correction, interleaving */
    uint8_t ecc[4][30];
    for (int b = 0; b < nb; b++)
        rs(data + b * bd, bd, ne, ecc[b]);
    int n = 0;
    for (int i = 0; i < bd; i++)
        for (int b = 0; b < nb; b++)
            all[n++] = data[b * bd + i];
    for (int i = 0; i < ne; i++)
        for (int b = 0; b < nb; b++)
            all[n++] = ecc[b][i];

    /* matrix */
    memset(mods, 0, sizeof(mods));
    memset(func, 0, sizeof(func));
    draw_functions(ver);
    int i = 0;
    for (int right = sz - 1; right >= 1; right -= 2)
    {
        if (right == 6)
            right = 5;
        for (int v = 0; v < sz; v++)
            for (int j = 0; j < 2; j++)
            {
                int x = right - j, up = ((right + 1) & 2) == 0, y = up ? sz - 1 - v : v;
                if (!F(x, y) && i < n * 8)
                {
                    M(x, y) = (all[i >> 3] >> (7 - (i & 7))) & 1;
                    i++;
                }
            }
    }

    /* best mask */
    int best = 0, bestp = 0x7FFFFFFF;
    for (int m = 0; m < 8; m++)
    {
        apply_mask(m);
        draw_format(m);
        int p = penalty();
        if (p < bestp)
        {
            bestp = p;
            best = m;
        }
        apply_mask(m); /* undo */
    }
    apply_mask(best);
    draw_format(best);

    memset(out, 0, N * N);
    memcpy(out, mods, N * N);
    return sz;
}
