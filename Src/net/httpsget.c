/*
 * Mini1300 2.4 : client HTTPS minimal, voir httpsget.h.
 * Licence GPL v3 (Mbed TLS : Apache 2.0, voir Src/mbedtls/LICENSE).
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "mbedtls/build_info.h"
#include "mbedtls/platform.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "ff.h"
#include "tlsio.h"
#include "httpsget.h"

#ifndef HG_HOST_TEST
#include "stm32f7xx_hal.h"
#include "ntpclient.h"
#include "config.h"
#define HG_TICK() HAL_GetTick()
#define ARENA_SECTION __attribute__((section(".user_sdram"), aligned(32)))
#else
#include "host_shim.h"
#define ARENA_SECTION
#endif

#define ARENA_SIZE    (640 * 1024)
#define IO_TIMEOUT    20000      /* ms sans aucune donnée */
#define CONN_TIMEOUT  10000
#define MAX_REDIR     4
#define URL_MAX       1536

static uint8_t ARENA_SECTION arena[ARENA_SIZE];

extern const struct { const uint8_t *der; size_t len; } HG_BuiltinRoots[];
extern const int HG_BuiltinRootsCount;

static int active;
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;
static mbedtls_x509_crt roots;
static int nroots, rootsSD;
static int lastTls;
static uint32_t lastFlags;
static uint32_t contentLength;
static mbedtls_ssl_context ssl;
static mbedtls_ssl_config conf;

/* ---------- heure et aléa ---------- */

static int timeKnown(uint32_t *utc)
{
#ifndef HG_HOST_TEST
    return NTP_UtcNow(utc);
#else
    *utc = (uint32_t)time(NULL);
    return 1;
#endif
}

int HG_TimeKnown(void)
{
    uint32_t t;
    return timeKnown(&t);
}

mbedtls_time_t mini1300_time(mbedtls_time_t *t)
{
    uint32_t u = 0;
    if (!timeKnown(&u))
        u = 1798761600u; /* 2027-01-01 : sert seulement si l'heure est inconnue (dates ignorées, voir verify_cb) */
    if (t)
        *t = (mbedtls_time_t)u;
    return (mbedtls_time_t)u;
}

#ifndef HG_HOST_TEST
mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t)HAL_GetTick();
}

/* générateur matériel du STM32F7 (horloge 48 MHz du PLLQ) */
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    (void)data;
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR |= RNG_CR_RNGEN;
    size_t i = 0;
    while (i < len)
    {
        uint32_t t0 = HAL_GetTick();
        while (!(RNG->SR & RNG_SR_DRDY))
        {
            if (RNG->SR & (RNG_SR_SEIS | RNG_SR_CEIS))
            {   /* erreur de graine : on relance le générateur */
                RNG->SR &= ~(RNG_SR_SEIS | RNG_SR_CEIS);
                RNG->CR &= ~RNG_CR_RNGEN;
                RNG->CR |= RNG_CR_RNGEN;
            }
            if (HAL_GetTick() - t0 > 50)
            {
                *olen = i;
                return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
            }
        }
        uint32_t v = RNG->DR;
        for (int k = 0; k < 4 && i < len; k++, v >>= 8)
            output[i++] = (unsigned char)v;
    }
    *olen = len;
    return 0;
}
#endif

/* ---------- racines ---------- */

/* Lecture d'un gros fichier par blocs de 4 Ko via la RAM interne : une lecture d'un seul tenant
   vers la SDRAM (DMA de la carte SD + cache du M7) a donné des données abîmées sur l'appareil. */
static int read_chunked(FIL *f, uint8_t *dst, uint32_t sz)
{
    static uint8_t bounce[4096] __attribute__((aligned(32)));
    uint32_t done = 0;
    while (done < sz)
    {
        UINT want = (UINT)(sz - done < sizeof(bounce) ? sz - done : sizeof(bounce)), br = 0;
        if (f_read(f, bounce, want, &br) != FR_OK || br != want)
            return -1;
        memcpy(dst + done, bounce, br);
        done += br;
    }
    return 0;
}

/* racines intégrées (GitHub, Let's Encrypt, Sectigo, DigiCert) : carte sans ROOTS.PEM, ou fichier abîmé */
static void load_builtin(void)
{
    mbedtls_x509_crt_free(&roots);
    mbedtls_x509_crt_init(&roots);
    nroots = 0;
    rootsSD = 0;
    for (int i = 0; i < HG_BuiltinRootsCount; i++)
        if (mbedtls_x509_crt_parse_der_nocopy(&roots, HG_BuiltinRoots[i].der, HG_BuiltinRoots[i].len) == 0)
            nroots++;
}

static int load_roots(void)
{
    FIL f;
    nroots = 0;
    rootsSD = 0;
    if (f_open(&f, HG_ROOTS_FILE, FA_READ) == FR_OK)
    {
        uint32_t sz = f_size(&f);
        if (sz > 1000 && sz < 400 * 1024)
        {
            uint8_t *buf = mbedtls_calloc(1, sz + 1);
            if (buf && read_chunked(&f, buf, sz) == 0)
            {
                buf[sz] = 0;
                int r = mbedtls_x509_crt_parse(&roots, buf, sz + 1);
                if (r >= 0)
                {
                    int n = 0;
                    for (mbedtls_x509_crt *c = &roots; c && c->raw.len; c = c->next)
                        n++;
                    if (n >= 20)
                    {
                        nroots = n;
                        rootsSD = 1;
                    }
                }
            }
            if (buf)
                mbedtls_free(buf);
        }
        f_close(&f);
    }
    if (!rootsSD)
        load_builtin();
    return nroots;
}

int HG_UseBuiltinRoots(void)
{
    if (!active)
        return -1;
    load_builtin();
    return nroots;
}

int HG_RootsCount(void) { return nroots; }
int HG_RootsFromSD(void) { return rootsSD; }
uint32_t HG_ContentLength(void) { return contentLength; }
int HG_LastTls(void) { return lastTls; }
uint32_t HG_LastFlags(void) { return lastFlags; }

int HG_CheckPemFile(const char *path)
{   /* à appeler hors session (HG_End fait) : la zone mémoire sert entière à cette lecture */
    if (active)
        return -1;
    FIL f;
    int n = -1;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return -1;
    uint32_t sz = f_size(&f);
    mbedtls_memory_buffer_alloc_init(arena, sizeof(arena));
    uint8_t *pem = (sz > 1000 && sz < 400 * 1024) ? mbedtls_calloc(1, sz + 1) : NULL;
    if (pem && read_chunked(&f, pem, sz) == 0)
    {
        mbedtls_x509_crt t;
        mbedtls_x509_crt_init(&t);
        n = 0;
        if (mbedtls_x509_crt_parse(&t, pem, sz + 1) >= 0)
            for (mbedtls_x509_crt *c = &t; c && c->raw.len; c = c->next)
                n++;
        mbedtls_x509_crt_free(&t);
    }
    f_close(&f);
    if (pem)
        mbedtls_free(pem);
    mbedtls_memory_buffer_alloc_free();
    return n;
}

int HG_Begin(void)
{
    if (active)
        HG_End();
    mbedtls_memory_buffer_alloc_init(arena, sizeof(arena));
    mbedtls_platform_set_time(mini1300_time);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_x509_crt_init(&roots);
    active = 1;
    static const char pers[] = "Mini1300 update";
    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)pers, sizeof(pers) - 1) != 0)
    {
        HG_End();
        return HG_ERR_INIT;
    }
    if (load_roots() <= 0)
    {
        HG_End();
        return HG_ERR_INIT;
    }
    return nroots;
}

void HG_End(void)
{
    if (!active)
        return;
    TIO_Close();
    mbedtls_x509_crt_free(&roots);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_memory_buffer_alloc_free();
    active = 0;
}

/* ---------- liaison Mbed TLS <-> TCP ---------- */

static uint32_t lastIo;

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    (void)ctx;
    int r = TIO_Send(buf, len);
    if (r > 0)
    {
        lastIo = HG_TICK();
        return r;
    }
    if (r == 0)
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int bio_recv(void *ctx, unsigned char *buf, size_t len)
{
    (void)ctx;
    int r = TIO_Recv(buf, len);
    if (r > 0)
    {
        lastIo = HG_TICK();
        return r;
    }
    if (r == 0)
        return MBEDTLS_ERR_SSL_WANT_READ;
    return 0; /* fin de connexion */
}

/* quand l'heure n'est pas connue (pas de réponse NTP), les dates des certificats sont ignorées */
static int verify_cb(void *data, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
    (void)data; (void)crt; (void)depth;
    if (!HG_TimeKnown())
        *flags &= ~(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE);
    return 0;
}

/* attente commune : NET_Poll, arrêt demandé, délai */
static int wait_io(void)
{
    if (TIO_Idle())
        return TIO_ERR_ABORT;
    if (HG_TICK() - lastIo > IO_TIMEOUT)
        return HG_ERR_TIMEOUT;
    return 0;
}

static int tls_write_all(const uint8_t *b, size_t n)
{
    while (n)
    {
        int r = mbedtls_ssl_write(&ssl, b, n);
        if (r > 0)
        {
            b += r;
            n -= (size_t)r;
            continue;
        }
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            lastTls = r;
            return HG_ERR_TLS;
        }
        int w = wait_io();
        if (w)
            return w;
    }
    return 0;
}

/* lecture : > 0 octets, 0 fin, < 0 erreur */
static int tls_read(uint8_t *b, size_t n)
{
    for (;;)
    {
        int r = mbedtls_ssl_read(&ssl, b, n);
        if (r > 0)
            return r;
        if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
            return 0;
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            lastTls = r;
            return HG_ERR_SHORT;
        }
        int w = wait_io();
        if (w)
            return w;
    }
}

/* petit tampon de lecture pour les en-têtes et les tailles de blocs */
static uint8_t rbuf[2048];
static int rpos, rlen;

static int rd_byte(void)
{
    if (rpos >= rlen)
    {
        int r = tls_read(rbuf, sizeof(rbuf));
        if (r <= 0)
            return r == 0 ? -1 : r;
        rpos = 0;
        rlen = r;
    }
    return rbuf[rpos++];
}

static int rd_line(char *s, int max)
{
    int n = 0;
    for (;;)
    {
        int c = rd_byte();
        if (c < 0)
            return c == -1 ? HG_ERR_HTTP : c;
        if (c == '\n')
            break;
        if (c != '\r' && n < max - 1)
            s[n++] = (char)c;
    }
    s[n] = 0;
    return n;
}

/* lit jusqu'à n octets du corps (le tampon d'abord) */
static int rd_body(uint8_t *b, int n)
{
    if (rpos < rlen)
    {
        int k = rlen - rpos < n ? rlen - rpos : n;
        memcpy(b, rbuf + rpos, (size_t)k);
        rpos += k;
        return k;
    }
    return tls_read(b, (size_t)n);
}

static int starts_ci(const char *s, const char *p)
{
    while (*p)
    {
        char a = *s++, b = *p++;
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b)
            return 0;
    }
    return 1;
}

static int split_url(const char *url, char *host, int hmax, const char **path)
{
    if (strncmp(url, "https://", 8) != 0)
        return HG_ERR_URL;
    const char *h = url + 8, *p = strchr(h, '/');
    int n = p ? (int)(p - h) : (int)strlen(h);
    if (n <= 0 || n >= hmax)
        return HG_ERR_URL;
    memcpy(host, h, (size_t)n);
    host[n] = 0;
    *path = p ? p : "/";
    return 0;
}

/* une requête ; *loc reçoit l'adresse d'une redirection */
static int get_once(const char *url, HG_Sink sink, void *ctx, uint32_t maxLen, char *loc)
{
    char host[96];
    const char *path;
    int r = split_url(url, host, sizeof(host), &path);
    if (r)
        return r;
    contentLength = 0;
    r = TIO_Open(host, 443, CONN_TIMEOUT);
    if (r)
        return r;

    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    int ret = HG_ERR_TLS;
    if (mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT) != 0)
        goto out;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&conf, &roots, NULL);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_verify(&conf, verify_cb, NULL);
    if ((lastTls = mbedtls_ssl_setup(&ssl, &conf)) != 0 || (lastTls = mbedtls_ssl_set_hostname(&ssl, host)) != 0)
        goto out;
    mbedtls_ssl_set_bio(&ssl, NULL, bio_send, bio_recv, NULL);

    lastIo = HG_TICK();
    for (;;)
    {
        int h = mbedtls_ssl_handshake(&ssl);
        if (h == 0)
            break;
        if (h != MBEDTLS_ERR_SSL_WANT_READ && h != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            lastTls = h;
            lastFlags = mbedtls_ssl_get_verify_result(&ssl);
            ret = (h == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) ? HG_ERR_CERT : HG_ERR_TLS;
            goto out;
        }
        int w = wait_io();
        if (w)
        {
            ret = w;
            goto out;
        }
    }
    lastFlags = 0;

    {
        static char req[URL_MAX + 200];
        int n = snprintf(req, sizeof(req),
                         "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Mini1300/%s\r\n"
                         "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                         path, host,
#ifndef HG_HOST_TEST
                         AAVERSION_CECV
#else
                         "host-test"
#endif
                         );
        if (n <= 0 || n >= (int)sizeof(req))
        {
            ret = HG_ERR_URL;
            goto out;
        }
        if ((ret = tls_write_all((const uint8_t *)req, (size_t)n)) != 0)
            goto out;
    }

    {   /* réponse : ligne d'état et en-têtes */
        static char line[URL_MAX + 32];
        int status = 0, chunked = 0, haveLen = 0;
        rpos = rlen = 0;
        int l = rd_line(line, sizeof(line));
        if (l < 0)
        {
            ret = l;
            goto out;
        }
        if (strncmp(line, "HTTP/1.", 7) != 0 || strlen(line) < 12)
        {
            ret = HG_ERR_HTTP;
            goto out;
        }
        status = atoi(line + 9);
        for (;;)
        {
            l = rd_line(line, sizeof(line));
            if (l < 0)
            {
                ret = l;
                goto out;
            }
            if (l == 0)
                break;
            if (starts_ci(line, "content-length:"))
            {
                contentLength = (uint32_t)strtoul(line + 15, NULL, 10);
                haveLen = 1;
            }
            else if (starts_ci(line, "transfer-encoding:") && strstr(line, "chunked"))
                chunked = 1;
            else if (starts_ci(line, "location:") && loc)
            {
                const char *v = line + 9;
                while (*v == ' ')
                    v++;
                strncpy(loc, v, URL_MAX - 1);
                loc[URL_MAX - 1] = 0;
            }
        }
        if (status != 200)
        {
            ret = status;
            goto out;
        }
        if (haveLen && contentLength > maxLen)
        {
            ret = HG_ERR_TOOBIG;
            goto out;
        }

        /* corps */
        static uint8_t body[4096];
        uint32_t got = 0;
        for (;;)
        {
            uint32_t want; /* octets restants dans ce bloc (ou tout le corps) */
            if (chunked)
            {
                if ((l = rd_line(line, 32)) < 0)
                {
                    ret = l;
                    goto out;
                }
                want = (uint32_t)strtoul(line, NULL, 16);
                if (want == 0)
                    break;
            }
            else
                want = haveLen ? contentLength - got : 0xFFFFFFFFu;
            while (want)
            {
                int k = rd_body(body, want < sizeof(body) ? (int)want : (int)sizeof(body));
                if (k < 0)
                {
                    ret = k;
                    goto out;
                }
                if (k == 0)
                {
                    if (!chunked && !haveLen)
                        goto done;          /* corps terminé par la fermeture */
                    ret = HG_ERR_SHORT;
                    goto out;
                }
                got += (uint32_t)k;
                if (got > maxLen)
                {
                    ret = HG_ERR_TOOBIG;
                    goto out;
                }
                if (sink(ctx, body, (uint32_t)k) < 0)
                {
                    ret = HG_ERR_SINK;
                    goto out;
                }
                want -= (uint32_t)k;
            }
            if (!chunked)
                break;
            if ((l = rd_line(line, 8)) < 0) /* fin de ligne après le bloc */
            {
                ret = l;
                goto out;
            }
        }
    done:
        ret = 200;
    }
out:
    if (ret == 200)
        mbedtls_ssl_close_notify(&ssl);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    TIO_Close();
    return ret;
}

int HG_Get(const char *url, HG_Sink sink, void *ctx, uint32_t maxLen)
{
    static char cur[URL_MAX], loc[URL_MAX];
    if (!active)
        return HG_ERR_INIT;
    strncpy(cur, url, URL_MAX - 1);
    cur[URL_MAX - 1] = 0;
    for (int i = 0; i <= MAX_REDIR; i++)
    {
        loc[0] = 0;
        int r = get_once(cur, sink, ctx, maxLen, loc);
        if ((r == 301 || r == 302 || r == 303 || r == 307 || r == 308) && loc[0])
        {
            if (loc[0] == '/')
            {   /* adresse relative : même serveur */
                char host[96];
                const char *p;
                if (split_url(cur, host, sizeof(host), &p))
                    return HG_ERR_URL;
                snprintf(cur, URL_MAX, "https://%s%s", host, loc);
            }
            else
                strcpy(cur, loc);
            continue;
        }
        return r;
    }
    return HG_ERR_REDIR;
}

const char *HG_ErrText(int e)
{
    switch (e)
    {
    case TIO_ERR_NONET:   return "No network (Ethernet cable?)";
    case TIO_ERR_DNS:     return "Server name not found (DNS)";
    case TIO_ERR_CONNECT: return "Cannot connect to the server";
    case TIO_ERR_TIMEOUT:
    case HG_ERR_TIMEOUT:  return "The server stopped answering";
    case TIO_ERR_CLOSED:
    case HG_ERR_SHORT:    return "Connection closed too early";
    case TIO_ERR_MEM:     return "Out of network memory";
    case TIO_ERR_ABORT:   return "Stopped";
    case HG_ERR_URL:      return "Bad address";
    case HG_ERR_INIT:     return "TLS start failed (memory, random, certificates)";
    case HG_ERR_TLS:      return "Secure connection failed";
    case HG_ERR_CERT:     return "Server certificate refused";
    case HG_ERR_HTTP:     return "Unexpected answer from the server";
    case HG_ERR_TOOBIG:   return "File too big";
    case HG_ERR_REDIR:    return "Too many redirections";
    case HG_ERR_SINK:     return "SD card write error";
    case 404:             return "File not found on the server (404)";
    }
    return e >= 300 ? "Server error" : "Error";
}
