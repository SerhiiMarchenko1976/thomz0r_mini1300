/*
 * Mini1300 2.4 : mises à jour depuis GitHub, voir updater.h et docs/UPDATE.md.
 *
 * Carte SD :
 *   /UPDATE/ROOTS.PEM    certificats racines (installé comme les autres fichiers, vérifié avant usage)
 *   /UPDATE/STATE.TXT    fichiers installés : "<sha256> <taille> <chemin SD>"
 *   /UPDATE/LATEST.TXT   dernière version de firmware publiée (ligne 1) et sa note (ligne 2)
 *   /UPDATE/SOURCE.TXT   (facultatif) autre adresse de base que UPD_BASE_URL, pour un fork ou des essais
 *   /UPDATE/DL.TMP       téléchargement en cours
 * Le firmware n'écrit que sous /HELP, /MANUAL et /UPDATE (jamais /aa ni la configuration).
 * Chaque fichier est vérifié (taille et SHA-256 du manifeste) avant de remplacer l'ancien.
 * Licence GPL v3.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "mbedtls/sha256.h"
#include "mbedtls/platform.h"
#include "ff.h"
#include "tlsio.h"
#include "httpsget.h"
#include "updater.h"

#ifndef HG_HOST_TEST
#include "stm32f7xx_hal.h"
#include "netmain.h"
#include "ntpclient.h"
#include "config.h"
#include "touch.h"
#define TICK() HAL_GetTick()
#define SDRAM_SECTION __attribute__((section(".user_sdram"), aligned(32)))
#define FW_VERSION AAVERSION_CECV
#else
#include "host_shim.h"
#define TICK() host_tick()
#define SDRAM_SECTION
#define FW_VERSION "2.4-dev"
static void NET_Poll(void) {}
#endif

#define STATE_FILE   UPD_DIR "/STATE.TXT"
#define STATE_MAGIC  "mini1300-state 2"
#define LATEST_FILE  UPD_DIR "/LATEST.TXT"
#define SOURCE_FILE  UPD_DIR "/SOURCE.TXT"
#define TMP_FILE     UPD_DIR "/DL.TMP"
#define ROOTS_NEW    UPD_DIR "/ROOTS.NEW"
#define MAN_MAX      (128 * 1024)
#define MAX_FILES    600
#define PATH_MAX_SD  40
#define FILE_MAX     (4u * 1024u * 1024u)
#define UPD_ERR_DIFF (-120)  /* reçu différent du manifeste */
#define ROOTS_MIN    20     /* un paquet de racines doit en contenir au moins autant */

typedef struct {
    char sha[65];
    uint32_t size;
    char path[PATH_MAX_SD];
} Entry;

static char SDRAM_SECTION man[MAN_MAX + 1];
static Entry SDRAM_SECTION inst[MAX_FILES];       /* d'après STATE.TXT */
static int ninst;
static uint8_t fbuf[8192] __attribute__((aligned(32)));   /* RAM interne (lectures SD par DMA) */

static UPD_Status st;
static UPD_ProgressFn progFn;
static int stopTouch, aborted;
static uint32_t lastProg;
static char base[160];
static char firstErr[96];
static char rootsSha[65];
static uint32_t rootsSize;

const UPD_Status *UPD_GetStatus(void) { return &st; }
int UPD_FirmwareAvailable(void) { return st.fwNewer; }

/* ---------- versions : "2.4" > "2.4-dev" ; "2.2-1" > "2.2" ---------- */

static void ver_parse(const char *s, int v[4])
{
    v[0] = v[1] = v[2] = 0;
    v[3] = 0;
    int i = 0;
    while (*s && i < 3)
    {
        if (*s >= '0' && *s <= '9')
        {
            v[i++] = (int)strtol(s, (char **)&s, 10);
            if (*s == '.' || *s == '-')
            {
                if (*s == '-' && !(s[1] >= '0' && s[1] <= '9'))
                {   /* suffixe texte (-dev, -rc) : avant la version sans suffixe */
                    v[3] = -1;
                    return;
                }
                s++;
                if (i == 2 && s[-1] == '.')
                    continue;
            }
            else
                return;
        }
        else
            return;
    }
}

int UPD_VersionCmp(const char *a, const char *b)
{
    int x[4], y[4];
    ver_parse(a, x);
    ver_parse(b, y);
    for (int i = 0; i < 4; i++)
        if (x[i] != y[i])
            return x[i] < y[i] ? -1 : 1;
    return 0;
}

/* ---------- petits outils carte SD ---------- */

static void mkdirs(const char *path)
{   /* crée les dossiers de "/A/B/C.TXT" */
    char p[PATH_MAX_SD];
    strncpy(p, path, sizeof(p) - 1);
    p[sizeof(p) - 1] = 0;
    for (char *s = p + 1; *s; s++)
        if (*s == '/')
        {
            *s = 0;
            f_mkdir(p);
            *s = '/';
        }
}

static int read_small(const char *path, char *buf, int max)
{
    FIL f;
    UINT br = 0;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return -1;
    f_read(&f, buf, (UINT)(max - 1), &br);
    f_close(&f);
    buf[br] = 0;
    return (int)br;
}

static int write_small(const char *path, const char *buf, int len)
{
    FIL f;
    UINT bw = 0;
    mkdirs(path);
    if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return -1;
    f_write(&f, buf, (UINT)len, &bw);
    f_close(&f);
    return bw == (UINT)len ? 0 : -1;
}

static void hex(const uint8_t *h, char *out)
{
    static const char d[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++)
    {
        out[2 * i] = d[h[i] >> 4];
        out[2 * i + 1] = d[h[i] & 15];
    }
    out[64] = 0;
}

/* SHA-256 d'un fichier de la carte ; 0 si lu en entier */
static int sha_file(const char *path, uint32_t size, char *out)
{
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return -1;
    if (f_size(&f) != size)
    {
        f_close(&f);
        return -1;
    }
    mbedtls_sha256_context c;
    mbedtls_sha256_init(&c);
    mbedtls_sha256_starts(&c, 0);
    uint32_t left = size;
    while (left)
    {
        UINT br = 0;
        if (f_read(&f, fbuf, sizeof(fbuf), &br) != FR_OK || br == 0)
            break;
        mbedtls_sha256_update(&c, fbuf, br);
        left -= br < left ? br : left;
    }
    f_close(&f);
    uint8_t h[32];
    mbedtls_sha256_finish(&c, h);
    mbedtls_sha256_free(&c);
    hex(h, out);
    return left ? -1 : 0;
}

/* ---------- contrôles des chemins ---------- */

static int ok_component(const char *s, int n)
{   /* nom 8.3 en majuscules : la carte est lue sans noms longs */
    int dot = -1;
    if (n <= 0)
        return 0;
    for (int i = 0; i < n; i++)
    {
        char c = s[i];
        if (c == '.')
        {
            if (dot >= 0 || i == 0)
                return 0;
            dot = i;
        }
        else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    if (dot < 0)
        return n <= 8;
    return dot <= 8 && n - dot - 1 >= 1 && n - dot - 1 <= 3;
}

static int ok_sd_path(const char *p)
{
    if (strlen(p) >= PATH_MAX_SD)
        return 0;
    if (strncmp(p, "/HELP/", 6) && strncmp(p, "/MANUAL/", 8) && strncmp(p, "/UPDATE/", 8))
        return 0;
    if (!strcmp(p, STATE_FILE) || !strcmp(p, LATEST_FILE) || !strcmp(p, SOURCE_FILE) || !strcmp(p, TMP_FILE) || !strcmp(p, ROOTS_NEW))
        return 0;
    const char *s = p + 1;
    int depth = 0;
    for (;;)
    {
        const char *e = strchr(s, '/');
        int n = e ? (int)(e - s) : (int)strlen(s);
        if (!ok_component(s, n) || ++depth > 3)
            return 0;
        if (!e)
            return 1;
        s = e + 1;
    }
}

static int ok_repo_path(const char *p)
{
    if (!*p || *p == '/' || strstr(p, "..") || strlen(p) > 120)
        return 0;
    for (; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
              *p == '/' || *p == '.' || *p == '_' || *p == '-'))
            return 0;
    return 1;
}

static int ok_sha(const char *s)
{
    if (strlen(s) != 64)
        return 0;
    for (; *s; s++)
        if (!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f')))
            return 0;
    return 1;
}

/* ---------- état installé ---------- */

static void state_line(char *line)
{
    Entry e;
    char path[PATH_MAX_SD + 8];
    unsigned long sz;
    if (ninst < MAX_FILES && sscanf(line, "%64s %lu %47s", e.sha, &sz, path) == 3 && strlen(path) < PATH_MAX_SD)
    {
        e.size = (uint32_t)sz;
        strcpy(e.path, path);
        inst[ninst++] = e;
    }
}

static void state_load(void)
{
    ninst = 0;
    FIL f;
    if (f_open(&f, STATE_FILE, FA_READ) != FR_OK)
        return;
    char line[160];
    int n = 0, first = 1;
    UINT br;
    while (f_read(&f, fbuf, sizeof(fbuf), &br) == FR_OK && br > 0)
        for (UINT i = 0; i < br; i++)
        {
            char c = (char)fbuf[i];
            if (c == '\n')
            {
                line[n] = 0;
                if (first && strcmp(line, STATE_MAGIC))
                {   /* ancien format (2.4-dev, écritures parfois abîmées) : tout sera revérifié */
                    f_close(&f);
                    ninst = 0;
                    return;
                }
                if (!first)
                    state_line(line);
                first = 0;
                n = 0;
            }
            else if (c != '\r' && n < (int)sizeof(line) - 1)
                line[n++] = c;
        }
    if (n && !first)
    {
        line[n] = 0;
        state_line(line);
    }
    f_close(&f);
}

static Entry *state_find(const char *path)
{
    for (int i = 0; i < ninst; i++)
        if (!strcmp(inst[i].path, path))
            return &inst[i];
    return NULL;
}

static void state_set(const char *sha, uint32_t size, const char *path)
{
    Entry *e = state_find(path);
    if (!e)
    {
        if (ninst >= MAX_FILES)
            return;
        e = &inst[ninst++];
        strcpy(e->path, path);
    }
    strcpy(e->sha, sha);
    e->size = size;
}

static int state_save(void)
{
    FIL f;
    UINT bw;
    mkdirs(STATE_FILE);
    if (f_open(&f, STATE_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return -1;
    f_write(&f, STATE_MAGIC "\n", sizeof(STATE_MAGIC), &bw);
    for (int i = 0; i < ninst; i++)
    {
        char line[128];
        int n = snprintf(line, sizeof(line), "%s %lu %s\n", inst[i].sha, (unsigned long)inst[i].size, inst[i].path);
        f_write(&f, line, (UINT)n, &bw);
    }
    f_close(&f);
    return 0;
}

/* ---------- affichage et arrêt ---------- */

static int progress(int force)
{
    if (aborted)
        return 1;
    if (progFn && (force || TICK() - lastProg >= 200))
    {
        lastProg = TICK();
        if (progFn(&st))
            aborted = 1;
    }
    return aborted;
}

static int idle(void)
{
    NET_Poll();
#ifndef HG_HOST_TEST
    if (stopTouch && TOUCH_IsPressed())
        aborted = 1;
#endif
    return progress(0);
}

/* ---------- téléchargements ---------- */

typedef struct {
    char *buf;      /* en mémoire (manifeste) */
    uint32_t len, max;
    FIL *f;         /* ou dans un fichier */
    mbedtls_sha256_context *sha;
} Sink;

static uint8_t stage[4096] __attribute__((aligned(32)));
static uint32_t stageLen;

static int stage_flush(FIL *f)
{
    UINT bw = 0;
    if (!stageLen)
        return 0;
    FRESULT fr = f_write(f, stage, stageLen, &bw);
    int ok = fr == FR_OK && bw == stageLen;
    stageLen = 0;
    return ok ? 0 : -1;
}

static int sink(void *ctx, const uint8_t *d, uint32_t n)
{
    Sink *s = (Sink *)ctx;
    if (s->buf)
    {
        if (s->len + n > s->max)
            return -1;
        memcpy(s->buf + s->len, d, n);
    }
    else
    {   /* écriture par blocs de 4 Ko alignés : le DMA de la carte SD lit des mots de 32 bits,
           une adresse source non alignée donnait un fichier abîmé */
        mbedtls_sha256_update(s->sha, d, n);
        while (n)
        {
            uint32_t k = sizeof(stage) - stageLen < n ? sizeof(stage) - stageLen : n;
            memcpy(stage + stageLen, d, k);
            stageLen += k;
            d += k;
            n -= k;
            s->len += k;
            if (stageLen == sizeof(stage) && stage_flush(s->f) != 0)
                return -1;
        }
        st.dlDone = s->len;
        st.dlTotal = HG_ContentLength();
        return progress(0) ? -1 : 0;
    }
    s->len += n;
    st.dlDone = s->len;
    st.dlTotal = HG_ContentLength();
    return progress(0) ? -1 : 0;
}

static void set_msg(const char *m)
{
    strncpy(st.msg, m, sizeof(st.msg) - 1);
    st.msg[sizeof(st.msg) - 1] = 0;
}

static void err_msg(const char *what, int r)
{
    if (aborted)
    {
        set_msg("Stopped.");
        return;
    }
    snprintf(st.msg, sizeof(st.msg), "%s: %s", what,
             r == UPD_ERR_DIFF ? "differs from the manifest (GitHub updating? try later)" : HG_ErrText(r));
    if (r == HG_ERR_CERT)
        snprintf(st.msg + strlen(st.msg), sizeof(st.msg) - strlen(st.msg), " (%lx%s)",
                 (unsigned long)HG_LastFlags(), HG_TimeKnown() ? "" : ", no NTP time");
    else if (r == HG_ERR_TLS)
        snprintf(st.msg + strlen(st.msg), sizeof(st.msg) - strlen(st.msg), " (-%04x)", -HG_LastTls());
}

/* télécharge un fichier du dépôt vers la carte, vérifie taille et SHA-256, puis remplace l'ancien */
static int fetch_file(const char *repo, const char *sd, uint32_t size, const char *sha)
{
    char url[300];
    snprintf(url, sizeof(url), "%s%s", base, repo);
    FIL f;
    mkdirs(TMP_FILE);
    if (f_open(&f, TMP_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return HG_ERR_SINK;
    mbedtls_sha256_context c;
    mbedtls_sha256_init(&c);
    mbedtls_sha256_starts(&c, 0);
    Sink s = { 0 };
    s.f = &f;
    s.sha = &c;
    stageLen = 0;
    int r = HG_Get(url, sink, &s, size);
    if (r == 200 && stage_flush(&f) != 0)
        r = HG_ERR_SINK;
    stageLen = 0;
    f_close(&f);
    uint8_t h[32];
    char hx[65];
    mbedtls_sha256_finish(&c, h);
    mbedtls_sha256_free(&c);
    hex(h, hx);
    if (r == 200 && (s.len != size || strcmp(hx, sha)))
        r = UPD_ERR_DIFF;      /* fichier différent du manifeste (dépôt en cours de mise à jour ?) */
    if (r == 200 && (sha_file(TMP_FILE, size, hx) != 0 || strcmp(hx, sha)))
        r = HG_ERR_SINK;       /* relu sur la carte : différent de ce qui a été reçu */
    if (r == 200 && !strcmp(sd, HG_ROOTS_FILE))
    {   /* nouveau paquet de racines : vérifié en fin de session (UPD_Run), avant de remplacer l'ancien */
        f_unlink(ROOTS_NEW);
        if (f_rename(TMP_FILE, ROOTS_NEW) != FR_OK)
            r = HG_ERR_SINK;
        else
        {
            strcpy(rootsSha, sha);
            rootsSize = size;
            return 201;
        }
    }
    if (r != 200)
    {
        f_unlink(TMP_FILE);
        return r;
    }
    mkdirs(sd);
    f_unlink(sd);
    if (f_rename(TMP_FILE, sd) != FR_OK)
        return HG_ERR_SINK;
    return 200;
}

/* ---------- manifeste ---------- */

static char *next_line(char **p)
{
    char *s = *p;
    if (!*s)
        return NULL;
    char *e = strchr(s, '\n');
    if (e)
    {
        *e = 0;
        *p = e + 1;
    }
    else
        *p = s + strlen(s);
    int n = (int)strlen(s);
    while (n && (s[n - 1] == '\r' || s[n - 1] == ' '))
        s[--n] = 0;
    return s;
}

static void save_latest(void)
{
    char b[360];
    int n = snprintf(b, sizeof(b), "%s\n%s\n%s\n%s\n", st.fwLatest, st.fwNote, st.fwPath, st.fwFlasher);
    char old[360];
    if (read_small(LATEST_FILE, old, sizeof(old)) == n && !memcmp(old, b, (size_t)n))
        return;
    write_small(LATEST_FILE, b, n);
}

void UPD_Init(void)
{
    char b[360];
    memset(&st, 0, sizeof(st));
    strcpy(st.fwFlasher, UPD_FLASHER_URL);
    if (read_small(LATEST_FILE, b, sizeof(b)) > 0)
    {
        char *p = b, *l;
        if ((l = next_line(&p)))
            strncpy(st.fwLatest, l, sizeof(st.fwLatest) - 1);
        if ((l = next_line(&p)))
            strncpy(st.fwNote, l, sizeof(st.fwNote) - 1);
        if ((l = next_line(&p)))
            strncpy(st.fwPath, l, sizeof(st.fwPath) - 1);
        if ((l = next_line(&p)) && !strncmp(l, "https://", 8) && strlen(l) < sizeof(st.fwFlasher))
            strcpy(st.fwFlasher, l);
        st.fwNewer = st.fwLatest[0] && UPD_VersionCmp(st.fwLatest, FW_VERSION) > 0;
    }
}

int UPD_Run(UPD_ProgressFn fn, int stopOnTouch)
{
    progFn = fn;
    stopTouch = stopOnTouch;
    aborted = 0;
    lastProg = 0;
    st.state = UPD_BUSY;
    st.files = st.filesOk = st.filesNew = st.filesFailed = 0;
    st.rootsNew = 0;
    st.dlDone = st.dlTotal = 0;
    st.dlName[0] = 0;
    firstErr[0] = 0;
    rootsSha[0] = 0;

    /* adresse de base : SOURCE.TXT ou celle du dépôt officiel */
    strcpy(base, UPD_BASE_URL);
    char src[200];
    if (read_small(SOURCE_FILE, src, sizeof(src)) > 10)
    {
        char *p = src, *l = next_line(&p);
        if (l && !strncmp(l, "https://", 8) && strlen(l) < sizeof(base) - 2)
        {
            strcpy(base, l);
            if (base[strlen(base) - 1] != '/')
                strcat(base, "/");
        }
    }

    TIO_SetIdle(idle);
#ifndef HG_HOST_TEST
    if (!HG_TimeKnown() && NTP_State() != NTP_DNS && NTP_State() != NTP_WAIT)
    {   /* heure inconnue (case NTP décochée) : on la demande, pour vérifier les dates des certificats */
        set_msg("Asking the time (NTP)...");
        progress(1);
        NTP_RequestQuiet();
    }
    uint32_t t0 = TICK();
    while (!HG_TimeKnown() && (NTP_State() == NTP_DNS || NTP_State() == NTP_WAIT) && TICK() - t0 < 8000)
        if (idle())
            break;
#endif
    set_msg("Connecting to GitHub...");
    progress(1);
    int r = HG_Begin();
    st.roots = HG_RootsCount();
    st.rootsSD = HG_RootsFromSD();
    if (r < 0)
    {
        err_msg("Start", r);
        goto fail;
    }

    {   /* manifeste */
        char url[300];
        snprintf(url, sizeof(url), "%s%s", base, UPD_MANIFEST);
        Sink s = { 0 };
        s.buf = man;
        s.max = MAN_MAX;
        strcpy(st.dlName, "manifest.txt");
        r = HG_Get(url, sink, &s, MAN_MAX);
        if (r == HG_ERR_CERT && HG_RootsFromSD() && !aborted)
        {   /* ROOTS.PEM de la carte abîmé ou incomplet : nouvel essai avec les racines intégrées,
               le manifeste réinstallera un ROOTS.PEM correct */
            HG_UseBuiltinRoots();
            st.roots = HG_RootsCount();
            st.rootsSD = 0;
            s.len = 0;
            r = HG_Get(url, sink, &s, MAN_MAX);
        }
        if (r != 200)
        {
            err_msg("Manifest", r);
            goto fail;
        }
        man[s.len] = 0;
    }

    {
        char *p = man, *l = next_line(&p);
        if (!l || strncmp(l, "mini1300-manifest 1", 19) != 0)
        {
            set_msg("Manifest: unknown format (newer firmware needed?)");
            goto fail;
        }
        st.fwLatest[0] = st.fwNote[0] = st.fwPath[0] = 0;
        strcpy(st.fwFlasher, UPD_FLASHER_URL); /* 2.4.1 : sauf ligne « flasher » */
        state_load();
        int dirty = 0;
        /* premier passage : firmware, note, nombre de fichiers */
        char *q = p;
        while ((l = next_line(&q)))
        {
            char a[24], b[130];
            unsigned long sz;
            char sha[80];
            if (sscanf(l, "firmware %23s %129s %lu %79s", a, b, &sz, sha) == 4)
            {
                strncpy(st.fwLatest, a, sizeof(st.fwLatest) - 1);
                strncpy(st.fwPath, b, sizeof(st.fwPath) - 1);
            }
            else if (!strncmp(l, "note ", 5))
                strncpy(st.fwNote, l + 5, sizeof(st.fwNote) - 1);
            else if (!strncmp(l, "flasher https://", 16) && strlen(l + 8) < sizeof(st.fwFlasher) && !strchr(l + 8, ' '))
                strcpy(st.fwFlasher, l + 8); /* 2.4.1 */
            else if (!strncmp(l, "file ", 5))
                st.files++;
        }
        st.fwNewer = st.fwLatest[0] && UPD_VersionCmp(st.fwLatest, FW_VERSION) > 0;
        int fwAhead = st.fwLatest[0] && UPD_VersionCmp(st.fwLatest, FW_VERSION) < 0;
        save_latest();

        /* le texte du manifeste a été découpé (zéros) : on relit ligne par ligne jusqu'à la fin */
        for (char *t = p; t < q; )
        {
            l = t;
            t += strlen(t) + 1;
            char sha[80], repo[130], sd[64];
            unsigned long sz;
            if (strncmp(l, "file ", 5) || sscanf(l, "file %79s %lu %129s %63s", sha, &sz, repo, sd) != 4)
                continue;
            if (!ok_sha(sha) || !ok_repo_path(repo) || !ok_sd_path(sd) || sz > FILE_MAX)
            {
                st.filesFailed++;
                continue;
            }
            Entry *e = state_find(sd);
            char cur[65];
            FILINFO fi;
            int exists = f_stat(sd, &fi) == FR_OK;
            int present = exists && fi.fsize == sz;
            if (fwAhead && exists && strncmp(sd, "/UPDATE/", 8))
            {   /* 2.4.6 : this firmware is newer than the published one : keep its own help and manual */
                st.filesOk++;
                continue;
            }
            if (present && e && e->size == sz && !strcmp(e->sha, sha))
            {
                st.filesOk++;
                continue;
            }
            if (present && sha_file(sd, (uint32_t)sz, cur) == 0 && !strcmp(cur, sha))
            {   /* déjà sur la carte (copié à la main) */
                state_set(sha, (uint32_t)sz, sd);
                dirty = 1;
                st.filesOk++;
                continue;
            }
            const char *nm = strrchr(sd, '/');
            snprintf(st.dlName, sizeof(st.dlName), "%s", sd);
            snprintf(st.msg, sizeof(st.msg), "Downloading %s", nm ? nm + 1 : sd);
            st.dlDone = 0;
            st.dlTotal = (uint32_t)sz;
            progress(1);
            r = fetch_file(repo, sd, (uint32_t)sz, sha);
            if (r == 201)
                continue;       /* racines : voir plus bas */
            if (r == 200)
            {
                state_set(sha, (uint32_t)sz, sd);
                dirty = 1;
                st.filesNew++;
            }
            else
            {
                st.filesFailed++;
                err_msg(nm ? nm + 1 : sd, r);
                if (!firstErr[0])
                    strcpy(firstErr, st.msg);
                if (aborted || r == TIO_ERR_NONET)
                    break;
            }
        }
        HG_End();
        if (rootsSha[0])
        {   /* le nouveau paquet doit se lire (au moins ROOTS_MIN certificats) avant de remplacer l'ancien */
            int n = HG_CheckPemFile(ROOTS_NEW);
            if (n >= ROOTS_MIN)
            {
                f_unlink(HG_ROOTS_FILE);
                if (f_rename(ROOTS_NEW, HG_ROOTS_FILE) == FR_OK)
                {
                    state_set(rootsSha, rootsSize, HG_ROOTS_FILE);
                    dirty = 1;
                    st.filesNew++;
                    st.rootsNew = n;
                }
                else
                    st.filesFailed++;
            }
            else
            {
                f_unlink(ROOTS_NEW);
                st.filesFailed++;
                if (!firstErr[0])
                    strcpy(firstErr, "ROOTS.PEM: unreadable certificates");
            }
            rootsSha[0] = 0;
        }
        if (dirty)
            state_save();
    }
    HG_End();
    TIO_SetIdle(NULL);
    st.dlName[0] = 0;
    if (aborted)
    {
        set_msg("Stopped.");
        st.state = UPD_FAIL;
        progress(1);
        return UPD_FAIL;
    }
    if (st.filesFailed == 0)
    {
        if (st.filesNew)
            snprintf(st.msg, sizeof(st.msg), "Done: %d file%s updated.", st.filesNew, st.filesNew > 1 ? "s" : "");
        else
            set_msg("Everything is up to date.");
    }
    else if (firstErr[0])
        snprintf(st.msg, sizeof(st.msg), "%d failed. %s", st.filesFailed, firstErr);
    else
        snprintf(st.msg, sizeof(st.msg), "%d file%s refused (bad name or size).", st.filesFailed, st.filesFailed > 1 ? "s" : "");
    st.lastOkTick = TICK() | 1;
    st.state = st.filesFailed ? UPD_FAIL : UPD_OK;
    aborted = 0;
    progress(1);
    return st.state;

fail:
    HG_End();
    TIO_SetIdle(NULL);
    st.state = UPD_FAIL;
    aborted = 0;
    progress(1);
    return UPD_FAIL;
}

/* ---------- vérification automatique (menu principal) ---------- */

#ifndef HG_HOST_TEST
static uint32_t upSince, nextTry;
static int wasUp, doneThisLink;

int UPD_AutoPoll(void)
{
    int up = NET_IsUp();
    uint32_t now = HAL_GetTick();
    if (!up)
    {
        wasUp = 0;
        doneThisLink = 0;
        return 0;
    }
    if (!wasUp)
    {
        wasUp = 1;
        upSince = now;
    }
    if (!CFG_GetParam(CFG_PARAM_UPD_AUTO) || st.state == UPD_BUSY)
        return 0;
    if (doneThisLink && (int32_t)(now - nextTry) < 0)
        return 0;
    /* attendre l'heure NTP (dates des certificats), 20 s au plus après le branchement */
    int ntp = NTP_State();
    if (!doneThisLink && ntp != NTP_OK && ntp != NTP_FAIL && now - upSince < 20000)
        return 0;
    if (TOUCH_IsPressed())
        return 0;
    doneThisLink = 1;
    int had = st.fwNewer;
    int r = UPD_Run(NULL, 1);
    if (r == UPD_OK)
        nextTry = now + 24ul * 3600ul * 1000ul;       /* une fois par jour */
    else if (!strcmp(st.msg, "Stopped."))
        nextTry = HAL_GetTick() + 2ul * 60ul * 1000ul; /* écran touché : on reprend plus tard */
    else
        nextTry = HAL_GetTick() + 30ul * 60ul * 1000ul;
    return had != st.fwNewer || st.filesNew;
}
#endif
