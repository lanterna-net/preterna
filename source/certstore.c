#include "certstore.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t id, flag, size, pos; // pos: absolute offset of the data in the file
} Entry;

static uint32_t rd32(const unsigned char *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void wr32(unsigned char *p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

// The file comes from the console or the SD: check every bound before trusting it.
static Entry *parse(const unsigned char *d, size_t len, uint32_t *count) {
    if (len < 8 || memcmp(d, "sslT", 4) != 0)
        return NULL;
    uint32_t n = rd32(d + 4);
    if (n == 0 || n > 4096 || 8 + (size_t)n * 16 > len)
        return NULL;
    Entry *e = calloc(n, sizeof *e);
    if (!e)
        return NULL;
    for (uint32_t i = 0; i < n; i++) {
        const unsigned char *t = d + 8 + (size_t)i * 16;
        e[i] = (Entry){rd32(t), rd32(t + 4), rd32(t + 8), 8 + rd32(t + 12)};
        if (e[i].pos < 8 || e[i].pos > len || e[i].size > len - e[i].pos) {
            free(e);
            return NULL;
        }
    }
    *count = n;
    return e;
}

static size_t align4(size_t v) { return (v + 3) & ~(size_t)3; }

// Repacks every entry of orig plus (new id, flag 1, blob), like build-certstore.py's pack().
static unsigned char *append(const unsigned char *orig, const Entry *e, uint32_t n,
                             const unsigned char *blob, size_t blob_len, size_t *out_len) {
    size_t table = (size_t)(n + 1) * 16, rel = table;
    for (uint32_t i = 0; i < n; i++)
        rel = align4(rel) + e[i].size;
    rel = align4(rel) + blob_len;
    size_t total = align4(8 + rel);
    unsigned char *out = calloc(1, total);
    if (!out)
        return NULL;
    memcpy(out, "sslT", 4);
    wr32(out + 4, n + 1);
    uint32_t max_id = 0;
    rel = table;
    for (uint32_t i = 0; i <= n; i++) {
        uint32_t id = i < n ? e[i].id : max_id + 1, flag = i < n ? e[i].flag : 1;
        size_t size = i < n ? e[i].size : blob_len;
        const unsigned char *src = i < n ? orig + e[i].pos : blob;
        if (i < n && id > max_id)
            max_id = id;
        rel = align4(rel);
        unsigned char *t = out + 8 + (size_t)i * 16;
        wr32(t, id);
        wr32(t + 4, flag);
        wr32(t + 8, (uint32_t)size);
        wr32(t + 12, (uint32_t)rel);
        memcpy(out + 8 + rel, src, size);
        rel += size;
    }
    *out_len = total;
    return out;
}

static unsigned char *copy(const unsigned char *d, size_t len, size_t *out_len) {
    unsigned char *c = malloc(len);
    if (c) {
        memcpy(c, d, len);
        *out_len = len;
    }
    return c;
}

int bdf_has_der(const unsigned char *bdf, size_t len, const unsigned char *der, size_t der_len) {
    uint32_t n;
    Entry *e = parse(bdf, len, &n);
    int found = 0;
    for (uint32_t i = 0; e && i < n && !found; i++)
        found = e[i].size == der_len && memcmp(bdf + e[i].pos, der, der_len) == 0;
    free(e);
    return found;
}

unsigned char *bdf_add_ca(const unsigned char *orig, size_t len, const unsigned char *der,
                          size_t der_len, size_t *out_len, int *added) {
    uint32_t n;
    Entry *e = parse(orig, len, &n);
    if (!e)
        return NULL;
    unsigned char *out;
    *added = !bdf_has_der(orig, len, der, der_len);
    out = *added ? append(orig, e, n, der, der_len, out_len) : copy(orig, len, out_len);
    free(e);
    return out;
}

unsigned char *bdf_add_fingerprint(const unsigned char *orig, size_t len,
                                   const unsigned char sha256[32], size_t *out_len, int *added) {
    uint32_t n;
    Entry *e = parse(orig, len, &n);
    if (!e)
        return NULL;
    unsigned char item[32 + sizeof EV_OID]; // sizeof counts the NUL that ends the OID
    memcpy(item, sha256, 32);
    memcpy(item + 32, EV_OID, sizeof EV_OID);
    *added = 1;
    for (uint32_t i = 0; i < n && *added; i++)
        *added = !(e[i].size >= 32 && memcmp(orig + e[i].pos, sha256, 32) == 0);
    unsigned char *out = *added ? append(orig, e, n, item, sizeof item, out_len)
                                : copy(orig, len, out_len);
    free(e);
    return out;
}
