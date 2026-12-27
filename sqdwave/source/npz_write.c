#include "npz_write.h"
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_table[256];
static int crc_ready;

static void crc_init(void) {
    uint32_t i, j;
    if (crc_ready) return;
    for (i = 0; i < 256; i++) {
        uint32_t c = i;
        for (j = 0; j < 8; j++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc_table[i] = c;
    }
    crc_ready = 1;
}

static uint32_t crc_update(uint32_t crc, const uint8_t *data, size_t n) {
    size_t i;
    crc_init();
    crc = ~crc;
    for (i = 0; i < n; i++) crc = crc_table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

static int wr(FILE *fp, const void *data, size_t n) {
    return n == 0 || fwrite(data, 1, n, fp) == n;
}

static void put_u16(uint8_t *p, unsigned v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int npy_header(uint8_t *dst, int cap, const char *descr, uint32_t count, int scalar) {
    char body[180];
    int blen, pad, total, i;
    if (scalar) blen = snprintf(body, sizeof body, "{'descr': '%s', 'fortran_order': False, 'shape': (), }", descr);
    else blen = snprintf(body, sizeof body, "{'descr': '%s', 'fortran_order': False, 'shape': (%u,), }", descr, count);
    if (blen < 0 || blen >= (int)sizeof body) return -1;
    pad = (64 - ((10 + blen + 1) % 64)) % 64;
    total = blen + pad + 1;
    if (10 + total > cap) return -1;
    memcpy(dst, "\x93NUMPY", 6);
    dst[6] = 1;
    dst[7] = 0;
    dst[8] = (uint8_t)(total & 0xFF);
    dst[9] = (uint8_t)((total >> 8) & 0xFF);
    memcpy(dst + 10, body, (size_t)blen);
    for (i = 0; i < pad; i++) dst[10 + blen + i] = ' ';
    dst[10 + blen + pad] = '\n';
    return 10 + total;
}

typedef struct {
    FILE *fp;
    uint32_t crc;
    uint32_t comp;
    uint32_t raw;
} Store;

static int store_bytes(Store *s, const uint8_t *data, size_t n, int final) {
    size_t i = 0;
    if (n == 0) {
        if (!final) return 1;
        {
            uint8_t b[5] = {1, 0, 0, 0xFF, 0xFF};
            if (!wr(s->fp, b, 5)) return 0;
            s->comp += 5;
        }
        return 1;
    }
    while (i < n) {
        size_t take = n - i;
        uint8_t hdr[5];
        int last;
        if (take > 65535u) take = 65535u;
        last = final && (i + take == n);
        hdr[0] = last ? 1 : 0;
        hdr[1] = (uint8_t)(take & 0xFF);
        hdr[2] = (uint8_t)((take >> 8) & 0xFF);
        hdr[3] = (uint8_t)((take ^ 0xFFFFu) & 0xFF);
        hdr[4] = (uint8_t)(((take ^ 0xFFFFu) >> 8) & 0xFF);
        if (!wr(s->fp, hdr, 5) || !wr(s->fp, data + i, take)) return 0;
        s->crc = crc_update(s->crc, data + i, take);
        s->comp += (uint32_t)(5 + take);
        s->raw += (uint32_t)take;
        i += take;
    }
    return 1;
}

static int begin_file(FILE *fp, const char *name, long *offset) {
    uint8_t h[30];
    unsigned nlen = (unsigned)strlen(name);
    *offset = ftell(fp);
    if (*offset < 0) return 0;
    put_u32(h, 0x04034B50u);
    put_u16(h + 4, 20);
    put_u16(h + 6, 0);
    put_u16(h + 8, 8);
    put_u16(h + 10, 0);
    put_u16(h + 12, 0);
    put_u32(h + 14, 0);
    put_u32(h + 18, 0);
    put_u32(h + 22, 0);
    put_u16(h + 26, nlen);
    put_u16(h + 28, 0);
    return wr(fp, h, 30) && wr(fp, name, nlen);
}

static int patch_file(FILE *fp, long offset, const Store *s) {
    uint8_t fix[12];
    long back = ftell(fp);
    if (back < 0) return 0;
    put_u32(fix, s->crc);
    put_u32(fix + 4, s->comp);
    put_u32(fix + 8, s->raw);
    if (fseek(fp, offset + 14, SEEK_SET) != 0) return 0;
    if (!wr(fp, fix, 12)) return 0;
    return fseek(fp, back, SEEK_SET) == 0;
}

static int central(FILE *fp, const char *name, long offset, const Store *s) {
    uint8_t h[46];
    unsigned nlen = (unsigned)strlen(name);
    put_u32(h, 0x02014B50u);
    put_u16(h + 4, 20);
    put_u16(h + 6, 20);
    put_u16(h + 8, 0);
    put_u16(h + 10, 8);
    put_u16(h + 12, 0);
    put_u16(h + 14, 0);
    put_u32(h + 16, s->crc);
    put_u32(h + 20, s->comp);
    put_u32(h + 24, s->raw);
    put_u16(h + 28, nlen);
    put_u16(h + 30, 0);
    put_u16(h + 32, 0);
    put_u16(h + 34, 0);
    put_u16(h + 36, 0);
    put_u32(h + 38, 0);
    put_u32(h + 42, (uint32_t)offset);
    return wr(fp, h, 46) && wr(fp, name, nlen);
}

static void set_err(char *err, int err_n, const char *text) {
    if (err && err_n > 1) snprintf(err, (size_t)err_n, "%s", text);
}

static int write_codes(FILE *fp, const char *name, const char *descr, const int32_t *src, uint32_t count,
                       long *offset, Store *s) {
    uint8_t header[128];
    uint8_t chunk[65532];
    int hlen;
    uint32_t i = 0;
    memset(s, 0, sizeof *s);
    hlen = npy_header(header, (int)sizeof header, descr, count, 0);
    if (hlen < 0 || !begin_file(fp, name, offset)) return 0;
    s->fp = fp;
    if (!store_bytes(s, header, (size_t)hlen, count == 0)) return 0;
    while (i < count) {
        uint32_t n = count - i;
        uint32_t k;
        int final;
        if (n > sizeof chunk / 4) n = (uint32_t)(sizeof chunk / 4);
        for (k = 0; k < n; k++) {
            uint32_t v = (uint32_t)src[i + k];
            chunk[k * 4] = (uint8_t)v;
            chunk[k * 4 + 1] = (uint8_t)(v >> 8);
            chunk[k * 4 + 2] = (uint8_t)(v >> 16);
            chunk[k * 4 + 3] = (uint8_t)(v >> 24);
        }
        i += n;
        final = i == count;
        if (!store_bytes(s, chunk, (size_t)n * 4, final)) return 0;
    }
    return patch_file(fp, *offset, s);
}

static int write_index(FILE *fp, const uint32_t *raw, uint32_t count, long *offset, Store *s) {
    uint8_t header[128];
    uint8_t chunk[65528];
    int hlen;
    uint32_t i = 0;
    memset(s, 0, sizeof *s);
    hlen = npy_header(header, (int)sizeof header, "<u8", count, 0);
    if (hlen < 0 || !begin_file(fp, "sample_index.npy", offset)) return 0;
    s->fp = fp;
    if (!store_bytes(s, header, (size_t)hlen, count == 0)) return 0;
    while (i < count) {
        uint32_t n = count - i;
        uint32_t k;
        if (n > sizeof chunk / 8) n = (uint32_t)(sizeof chunk / 8);
        for (k = 0; k < n; k++) {
            uint64_t v = raw[i + k];
            int b;
            for (b = 0; b < 8; b++) chunk[k * 8 + b] = (uint8_t)((v >> (8 * b)) & 0xFF);
        }
        i += n;
        if (!store_bytes(s, chunk, (size_t)n * 8, i == count)) return 0;
    }
    return patch_file(fp, *offset, s);
}

int npz_write(const wchar_t *path, int64_t sample_rate, uint32_t count,
              const uint32_t *raw, const int32_t *adc, const int32_t *demod, const int32_t *integral,
              char *err, int err_n) {
    FILE *fp;
    uint8_t header[128];
    uint8_t rate_file[160];
    int hlen, e;
    long offsets[5];
    Store stores[5];
    long central_at;
    uint32_t central_bytes = 0;
    const char *names[5] = {"sample_rate.npy", "sample_index.npy", "adc.npy", "demod.npy", "integral.npy"};
    const int32_t *cols[3];
    uint8_t eocd[22];
    fp = _wfopen(path, L"wb");
    if (!fp) {
        set_err(err, err_n, "无法创建 NPZ 文件");
        return 0;
    }
    hlen = npy_header(header, (int)sizeof header, "<i8", 0, 1);
    if (hlen < 0) goto fail;
    memcpy(rate_file, header, (size_t)hlen);
    for (e = 0; e < 8; e++) rate_file[hlen + e] = (uint8_t)(((uint64_t)sample_rate >> (8 * e)) & 0xFF);
    if (!begin_file(fp, names[0], &offsets[0])) goto fail;
    memset(&stores[0], 0, sizeof stores[0]);
    stores[0].fp = fp;
    if (!store_bytes(&stores[0], rate_file, (size_t)hlen + 8, 1)) goto fail;
    if (!patch_file(fp, offsets[0], &stores[0])) goto fail;

    if (!write_index(fp, raw, count, &offsets[1], &stores[1])) goto fail;
    cols[0] = adc;
    cols[1] = demod;
    cols[2] = integral;
    for (e = 0; e < 3; e++) {
        if (!write_codes(fp, names[e + 2], "<i4", cols[e], count, &offsets[e + 2], &stores[e + 2])) goto fail;
    }
    central_at = ftell(fp);
    if (central_at < 0) goto fail;
    for (e = 0; e < 5; e++) {
        if (!central(fp, names[e], offsets[e], &stores[e])) goto fail;
        central_bytes += 46u + (uint32_t)strlen(names[e]);
    }
    put_u32(eocd, 0x06054B50u);
    put_u16(eocd + 4, 0);
    put_u16(eocd + 6, 0);
    put_u16(eocd + 8, 5);
    put_u16(eocd + 10, 5);
    put_u32(eocd + 12, central_bytes);
    put_u32(eocd + 16, (uint32_t)central_at);
    put_u16(eocd + 20, 0);
    if (!wr(fp, eocd, 22)) goto fail;
    if (fclose(fp) != 0) {
        set_err(err, err_n, "NPZ 关闭失败");
        return 0;
    }
    return 1;
fail:
    fclose(fp);
    set_err(err, err_n, "NPZ 写入失败");
    return 0;
}
