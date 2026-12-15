/* Built-in PNG codec (hash:6725b3cc). Hand-written, no deps:
 * no libpng/zlib link, so the codec stays usable from either the
 * gcc host build or a vbcc Amiga build.
 *
 * Format scope (documented limitations):
 *  - Read: indexed colour type 3 only, bit depths 1/2/4/8,
 *    non-interlaced, compression/filter methods 0. All five row
 *    filters (None/Sub/Up/Average/Paeth) decoded. IDAT data is
 *    inflated by the built-in inflate below (stored, fixed-Huffman
 *    and dynamic-Huffman DEFLATE blocks; a puff-class decoder built
 *    on the RFC 1951 model, written for this file). Palettes over
 *    32 entries: only the first nColors (<=32) entries load, and
 *    pixel indices >= nColors wrap (&31) into the loaded range,
 *    the same truncation BMP applies to over-deep indices.
 *  - Write: indexed 8bpp (colour type 3 + PLTE from the current
 *    RGB12 colours expanded to RGB888), filter byte 0 per row,
 *    zlib stream of stored DEFLATE blocks (valid PNG,
 *    uncompressed, file size ~= raw size + overhead).
 *  - Dimensions must match the target bitmap exactly (the IFF
 *    ResizePic contract in dpio.c): *badFit set otherwise.
 *  - CRCs are computed on write and verified on read; a bad CRC is
 *    a load failure, never a silent pass.
 *
 * Amiga plane layout: bit p of pixel colour index lives in
 * Planes[p], MSB first within each byte (pixel 0 = 0x80 of byte 0),
 * matching ReadPixel/WritePixel in gfx.c. Written here directly,
 * the same packing bmp.c uses; no gfx.c calls, so this file links
 * standalone into test harnesses.
 */
#include "portable/osapi.h"
#include "portable/gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portable/png.h"

/* ---------- little helpers ---------- */

static ULONG RdBE32(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) |
           ((ULONG)p[2] << 8) | (ULONG)p[3];
}
static void WrBE32(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)(v >> 24); p[1] = (UBYTE)(v >> 16);
    p[2] = (UBYTE)(v >> 8);  p[3] = (UBYTE)v;
}

/* RGB12 (0x0RGB) -> RGB888 bytes. */
static void Rgb12To888(WORD c, UBYTE *r, UBYTE *g, UBYTE *b) {
    *r = (UBYTE)(((c >> 8) & 15u) * 17u);
    *g = (UBYTE)(((c >> 4) & 15u) * 17u);
    *b = (UBYTE)((c & 15u) * 17u);
}
/* RGB888 -> RGB12. */
static WORD Rgb888To12(UBYTE r, UBYTE g, UBYTE b) {
    return (WORD)(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
}

BOOL PortablePngName(const char *name) {
    size_t n;
    if (name == NULL) return FALSE;
    n = strlen(name);
    if (n < 4) return FALSE;
    return _stricmp(name + n - 4, ".png") == 0;
}

static void PutPixel(struct BitMap *bm, int x, int y, int idx) {
    UBYTE bit = (UBYTE)(0x80u >> (x & 7));
    ULONG off = (ULONG)y * bm->BytesPerRow + (ULONG)(x >> 3);
    int p;
    for (p = 0; p < bm->Depth; p++) {
        UBYTE *pl = bm->Planes[p];
        if (pl == NULL) continue;
        if ((idx >> p) & 1) pl[off] |= bit;
        else pl[off] &= (UBYTE)~bit;
    }
}

/* ---------- CRC32 (PNG polynomial, reflected) ---------- */

static ULONG crcTable[256];
static int crcTableBuilt = 0;

static void CrcBuild(void) {
    int n, k;
    if (crcTableBuilt) return;
    for (n = 0; n < 256; n++) {
        ULONG c = (ULONG)n;
        for (k = 0; k < 8; k++)
            c = (c & 1) ? (0xedb88320UL ^ (c >> 1)) : (c >> 1);
        crcTable[n] = c;
    }
    crcTableBuilt = 1;
}

static ULONG CrcUpdate(ULONG crc, const UBYTE *buf, size_t len) {
    size_t i;
    CrcBuild();
    crc = ~crc;
    for (i = 0; i < len; i++)
        crc = crcTable[(crc ^ buf[i]) & 0xffu] ^ (crc >> 8);
    return ~crc;
}

/* ---------- inflate (RFC 1951; puff-class decoder) ---------- */
/* Bit reader over a byte buffer, LSB-first within bytes. Returns
 * -1 on overrun; every caller checks. */

struct Bits {
    const UBYTE *next;   /* next byte to load */
    const UBYTE *end;    /* one past last byte */
    ULONG hold;          /* bit accumulator */
    int nbits;           /* bits currently in hold */
};

static int BitsNeed(struct Bits *b, int need) {
    while (b->nbits < need) {
        if (b->next >= b->end) return -1;
        b->hold |= (ULONG)(*b->next++) << b->nbits;
        b->nbits += 8;
    }
    return 0;
}

/* Read n bits (n <= 16), LSB-first (DEFLATE packs Huffman codes
 * MSB-first but numeric fields LSB-first; Huffman decode below
 * consumes bit by bit, this one consumes a whole field). */
static int BitsGet(struct Bits *b, int n) {
    ULONG v;
    if (n == 0) return 0;
    if (BitsNeed(b, n) != 0) return -1;
    v = b->hold & ((1UL << n) - 1UL);
    b->hold >>= n;
    b->nbits -= n;
    return (int)v;
}

/* Canonical Huffman: codes of each length sorted by symbol.
 * counts[len] = codes of that length; symbols sorted ascending.
 * HuffDecode accumulates the code MSB-first. */
struct Huff {
    int counts[16];
    int symbols[288];
};

static int HuffBuild(struct Huff *h, const UBYTE *lengths, int n) {
    int i, len;
    int offs[16];
    memset(h->counts, 0, sizeof(h->counts));
    for (i = 0; i < n; i++) {
        if (lengths[i] > 15) return -1;
        h->counts[lengths[i]]++;
    }
    if (h->counts[0] == n) return -1;    /* no symbols at all */
    /* Over-subscribed sets are invalid DEFLATE. Incomplete sets
     * are accepted: the fixed tables themselves are incomplete
     * (30 of 32 length-5 distance codes), and HuffDecode's
     * canonical range test falls through to -1 on bit patterns
     * in the gaps, so no bogus symbol can be produced. */
    {
        int left = 1;
        for (len = 1; len <= 15; len++) {
            left <<= 1;
            left -= h->counts[len];
            if (left < 0) return -1;
        }
    }
    offs[1] = 0;
    for (len = 1; len < 15; len++)
        offs[len + 1] = offs[len] + h->counts[len];
    for (i = 0; i < n; i++)
        if (lengths[i] != 0)
            h->symbols[offs[lengths[i]]++] = i;
    return 0;
}

/* Decode one symbol, one bit at a time (codes are <=15 bits and
 * images are screen-sized; speed is irrelevant here). -1 on
 * overrun or a code not in the table. */
static int HuffDecode(struct Bits *b, struct Huff *h) {
    int code = 0, first = 0, index = 0, len;
    for (len = 1; len <= 15; len++) {
        int bit = BitsGet(b, 1);
        int count;
        if (bit < 0) return -1;
        code |= bit;
        count = h->counts[len];
        if (code - first < count)
            return h->symbols[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

static const int kLenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const int kLenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const int kDistBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
    8193, 12289, 16385, 24577
};
static const int kDistExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

/* Append one code-length value to the lit/dist length arrays at
 * *pos (lit ends at litN, dist follows). -1 on overflow. */
static int LenAppend(UBYTE *litLen, UBYTE *distLen, int *pos,
                     UBYTE v, int litN, int total) {
    if (*pos >= total) return -1;
    if (*pos < litN) litLen[*pos] = v;
    else distLen[*pos - litN] = v;
    (*pos)++;
    return 0;
}

/* One compressed block (fixed or dynamic Huffman). dest/destLen
 * describe the output capacity; *outPos advances. Returns 0 ok. */
static int InflateBlock(struct Bits *b, UBYTE *dest, ULONG destLen,
                        ULONG *outPos, int fixed) {
    UBYTE litLen[288];
    UBYTE distLen[32];
    struct Huff litHuff, distHuff;
    int i;

    if (fixed) {
        for (i = 0; i < 144; i++) litLen[i] = 8;
        for (i = 144; i < 256; i++) litLen[i] = 9;
        for (i = 256; i < 280; i++) litLen[i] = 7;
        for (i = 280; i < 288; i++) litLen[i] = 8;
        for (i = 0; i < 30; i++) distLen[i] = 5;
    } else {
        static const UBYTE kOrder[19] = {
            16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
        };
        UBYTE codeLen[19];
        struct Huff codeHuff;
        int hclip, sym, hlit, hdist, total, pos = 0;
        hlit = BitsGet(b, 5);
        hdist = BitsGet(b, 5);
        hclip = BitsGet(b, 4);
        if (hlit < 0 || hdist < 0 || hclip < 0) return -1;
        hlit += 257;
        hdist += 1;
        hclip += 4;
        /* encoder emits exactly hlit+hdist lengths; entries past
         * them stay zero from the memset below */
        total = hlit + hdist;
        if (hdist > 32) hdist = 32;
        memset(codeLen, 0, sizeof(codeLen));
        for (i = 0; i < hclip; i++) {
            int v = BitsGet(b, 3);
            if (v < 0) return -1;
            codeLen[kOrder[i]] = (UBYTE)v;
        }
        if (HuffBuild(&codeHuff, codeLen, 19) != 0) return -1;
        memset(litLen, 0, sizeof(litLen));
        memset(distLen, 0, sizeof(distLen));
        while (pos < total) {
            int rep, prev, k;
            sym = HuffDecode(b, &codeHuff);
            if (sym < 0) return -1;
            if (sym < 16) {
                if (LenAppend(litLen, distLen, &pos,
                              (UBYTE)sym, hlit, total) != 0) return -1;
            } else if (sym == 16) {
                if (pos == 0) return -1;
                prev = (pos <= hlit) ? litLen[pos - 1]
                                     : distLen[pos - hlit - 1];
                rep = BitsGet(b, 2);
                if (rep < 0) return -1;
                rep += 3;
                for (k = 0; k < rep; k++)
                    if (LenAppend(litLen, distLen, &pos, prev,
                                  hlit, total) != 0) return -1;
            } else if (sym == 17) {
                rep = BitsGet(b, 3);
                if (rep < 0) return -1;
                rep += 3;
                for (k = 0; k < rep; k++)
                    if (LenAppend(litLen, distLen, &pos, 0,
                                  hlit, total) != 0) return -1;
            } else { /* 18 */
                rep = BitsGet(b, 7);
                if (rep < 0) return -1;
                rep += 11;
                for (k = 0; k < rep; k++)
                    if (LenAppend(litLen, distLen, &pos, 0,
                                  hlit, total) != 0) return -1;
            }
        }
    }
    if (HuffBuild(&litHuff, litLen, 288) != 0) return -1;
    if (HuffBuild(&distHuff, distLen, 32) != 0) return -1;

    for (;;) {
        int sym = HuffDecode(b, &litHuff);
        if (sym < 0) return -1;
        if (sym == 256) return 0;                 /* end of block */
        if (sym < 256) {
            if (*outPos >= destLen) return -1;
            dest[(*outPos)++] = (UBYTE)sym;
        } else {
            int lenIdx = sym - 257;
            int length, extra, distSym, dist, k;
            ULONG from;
            if (lenIdx < 0 || lenIdx >= 29) return -1;
            extra = BitsGet(b, kLenExtra[lenIdx]);
            if (extra < 0) return -1;
            length = kLenBase[lenIdx] + extra;
            distSym = HuffDecode(b, &distHuff);
            if (distSym < 0 || distSym >= 30) return -1;
            extra = BitsGet(b, kDistExtra[distSym]);
            if (extra < 0) return -1;
            dist = kDistBase[distSym] + extra;
            if ((ULONG)dist > *outPos) return -1;
            if (*outPos + (ULONG)length > destLen) return -1;
            from = *outPos - (ULONG)dist;
            for (k = 0; k < length; k++)
                dest[(*outPos)++] = dest[from + (ULONG)k];
        }
    }
}

/* Inflate a complete zlib stream (2-byte header + DEFLATE blocks +
 * Adler-32). dest holds destLen bytes capacity; on success *outLen
 * is the produced length. Returns 0 ok, -1 on any format error
 * (bad header, bad block, overrun, Adler mismatch). */
static int ZInflate(const UBYTE *src, ULONG srcLen, UBYTE *dest,
                    ULONG destLen, ULONG *outLen) {
    struct Bits b;
    ULONG pos = 0, i;
    int final = 0;
    ULONG adlerWant, a, bb;
    if (srcLen < 6) return -1;
    if ((src[0] & 0x0f) != 8) return -1;                 /* CM=deflate */
    if ((((ULONG)src[0] << 8) | src[1]) % 31 != 0) return -1;
    if (src[1] & 0x20) return -1;                        /* preset dict */
    b.next = src + 2;
    b.end = src + srcLen - 4;
    b.hold = 0;
    b.nbits = 0;
    while (!final) {
        int type;
        final = BitsGet(&b, 1);
        if (final < 0) return -1;
        type = BitsGet(&b, 2);
        if (type < 0) return -1;
        if (type == 0) {
            /* stored: discard bits to byte boundary, LEN/NLEN */
            ULONG len, nlen;
            b.hold = 0; b.nbits = 0;
            if ((ULONG)(b.end - b.next) < 4) return -1;
            len = (ULONG)b.next[0] | ((ULONG)b.next[1] << 8);
            nlen = (ULONG)b.next[2] | ((ULONG)b.next[3] << 8);
            b.next += 4;
            if (len != (~nlen & 0xffffu)) return -1;
            if ((ULONG)(b.end - b.next) < len) return -1;
            if (pos + len > destLen) return -1;
            memcpy(dest + pos, b.next, len);
            pos += len;
            b.next += len;
        } else if (type == 1) {
            if (InflateBlock(&b, dest, destLen, &pos, 1) != 0) return -1;
        } else if (type == 2) {
            if (InflateBlock(&b, dest, destLen, &pos, 0) != 0) return -1;
        } else {
            return -1;                                   /* reserved */
        }
    }
    adlerWant = RdBE32(src + srcLen - 4);
    a = 1; bb = 0;
    for (i = 0; i < pos; i++) {
        a = (a + dest[i]) % 65521UL;
        bb = (bb + a) % 65521UL;
    }
    if (((bb << 16) | a) != adlerWant) return -1;
    *outLen = pos;
    return 0;
}

/* ---------- read ---------- */

static int PaethPred(int a, int b, int c) {
    int p = a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

BOOL PortablePngLoad(const char *name, struct BitMap *bm,
                     WORD *colors, int nColors, BOOL *badFit) {
    FILE *f;
    UBYTE sig[8];
    static const UBYTE kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    int seenIHDR = 0, seenPLTE = 0, seenIDAT = 0, seenIEND = 0;
    int firstChunk = 1, ended = 0;
    ULONG width = 0, height = 0;
    int bitDepth = 0, colorType = -1, interlace = 0;
    int palEntries = 0;
    UBYTE pal[256][3];
    UBYTE *zdata = NULL;
    ULONG zlen = 0, zcap = 0;
    UBYTE *raw = NULL;
    ULONG rawLen = 0, rowBytes = 0;
    int ok = 0;

    if (badFit != NULL) *badFit = FALSE;
    if (name == NULL || bm == NULL || colors == NULL) return FALSE;
    memset(pal, 0, sizeof(pal));
    f = fopen(name, "rb");
    if (f == NULL) return FALSE;
    if (fread(sig, 1, 8, f) != 8 || memcmp(sig, kSig, 8) != 0)
        goto done;

    while (!ended) {
        UBYTE hdr[8], type[5], cc[4];
        ULONG len, crc, wantCrc;
        UBYTE *chunk = NULL;
        int isIHDR, isPLTE, isIDAT, isIEND;
        if (fread(hdr, 1, 8, f) != 8) goto done;
        len = RdBE32(hdr);
        memcpy(type, hdr + 4, 4);
        type[4] = 0;
        isIHDR = memcmp(type, "IHDR", 4) == 0;
        isPLTE = memcmp(type, "PLTE", 4) == 0;
        isIDAT = memcmp(type, "IDAT", 4) == 0;
        isIEND = memcmp(type, "IEND", 4) == 0;
        if (firstChunk && !isIHDR) goto done;
        firstChunk = 0;
        if (isIEND) {
            if (len != 0) goto done;
            if (fread(cc, 1, 4, f) != 4) goto done;
            crc = CrcUpdate(0, (UBYTE *)"IEND", 4);
            if (crc != RdBE32(cc)) goto done;
            seenIEND = 1;
            ended = 1;
            break;
        }
        chunk = (UBYTE *)malloc(len ? len : 1);
        if (chunk == NULL) goto done;
        if (len != 0 && fread(chunk, 1, len, f) != len) {
            free(chunk); goto done;
        }
        if (fread(cc, 1, 4, f) != 4) { free(chunk); goto done; }
        crc = CrcUpdate(0, type, 4);
        if (len != 0) crc = CrcUpdate(crc, chunk, len);
        wantCrc = RdBE32(cc);
        if (crc != wantCrc) { free(chunk); goto done; }

        if (isIHDR) {
            if (seenIHDR || len != 13) { free(chunk); goto done; }
            seenIHDR = 1;
            width = RdBE32(chunk);
            height = RdBE32(chunk + 4);
            bitDepth = chunk[8];
            colorType = chunk[9];
            interlace = chunk[12];
            free(chunk);
            if (width != (ULONG)bm->BytesPerRow * 8 ||
                height != (ULONG)bm->Rows) {
                if (badFit != NULL) *badFit = TRUE;
                goto done;
            }
            /* exact-size contract met: expected raw size is now
             * bounded by the screen bitmap, allocation is safe */
            rowBytes = (width * (ULONG)bitDepth + 7) / 8;
            rawLen = height * (1 + rowBytes);
        } else if (isPLTE) {
            ULONG n, k;
            if (!seenIHDR || seenPLTE || seenIDAT) {
                free(chunk); goto done;
            }
            if (len == 0 || (len % 3) != 0 || len / 3 > 256) {
                free(chunk); goto done;
            }
            seenPLTE = 1;
            palEntries = (int)(len / 3);
            n = len;
            for (k = 0; k < n; k += 3) {
                pal[k / 3][0] = chunk[k];
                pal[k / 3][1] = chunk[k + 1];
                pal[k / 3][2] = chunk[k + 2];
            }
            free(chunk);
        } else if (isIDAT) {
            if (!seenIHDR || !seenPLTE) { free(chunk); goto done; }
            seenIDAT = 1;
            if (len != 0) {
                /* a valid zlib stream cannot exceed the raw size
                 * plus stored-block overhead (+5 per 65535 bytes);
                 * cap IDAT growth there so a bogus Length field
                 * cannot force an unbounded allocation */
                ULONG cap = rawLen + (rawLen / 65535 + 1) * 5 + 1024;
                if (zlen + len > cap) { free(chunk); goto done; }
                if (zlen + len > zcap) {
                    ULONG ncap = zcap ? zcap * 2 : 8192;
                    UBYTE *nz;
                    while (ncap < zlen + len) ncap *= 2;
                    nz = (UBYTE *)realloc(zdata, ncap);
                    if (nz == NULL) { free(chunk); goto done; }
                    zdata = nz;
                    zcap = ncap;
                }
                memcpy(zdata + zlen, chunk, len);
                zlen += len;
            }
            free(chunk);
        } else {
            /* ancillary chunk: skipped (CRC already verified) */
            free(chunk);
        }
    }

    if (!seenIEND || !seenIHDR || !seenPLTE || !seenIDAT) goto done;
    if (colorType != 3) goto done;            /* indexed only */
    if (bitDepth != 1 && bitDepth != 2 && bitDepth != 4 && bitDepth != 8)
        goto done;
    if (interlace != 0) goto done;            /* Adam7: rejected */

    raw = (UBYTE *)malloc(rawLen ? rawLen : 1);
    if (raw == NULL) goto done;
    {
        ULONG outLen = 0;
        int nc, i, x, y;
        ULONG rowStride = 1 + rowBytes;
        if (ZInflate(zdata, zlen, raw, rawLen, &outLen) != 0) goto done;
        if (outLen != rawLen) goto done;

        nc = palEntries < nColors ? palEntries : nColors;
        if (nc > 32) nc = 32;
        for (i = 0; i < nc; i++)
            colors[i] = Rgb888To12(pal[i][0], pal[i][1], pal[i][2]);

        for (y = 0; y < (int)height; y++) {
            UBYTE *row = raw + (ULONG)y * rowStride;
            UBYTE ftype = row[0];
            UBYTE *prior = (y > 0) ? raw + (ULONG)(y - 1) * rowStride + 1
                                   : NULL;
            ULONG j;
            if (ftype > 4) goto done;
            /* bytes-per-pixel for filtering is 1 at <=8bpp */
            for (j = 0; j < rowBytes; j++) {
                int a = (j >= 1) ? row[1 + j - 1] : 0;
                int b = (prior != NULL) ? prior[j] : 0;
                int c = (prior != NULL && j >= 1) ? prior[j - 1] : 0;
                int pred = 0;
                switch (ftype) {
                case 0: pred = 0; break;
                case 1: pred = a; break;
                case 2: pred = b; break;
                case 3: pred = (a + b) >> 1; break;
                default: pred = PaethPred(a, b, c); break;
                }
                row[1 + j] = (UBYTE)(row[1 + j] + pred);
            }
            if (bitDepth == 8) {
                for (x = 0; x < (int)width; x++) {
                    int idx = row[1 + x] & 31;
                    PutPixel(bm, x, y, idx);
                }
            } else {
                int perByte = 8 / bitDepth;
                int mask = (1 << bitDepth) - 1;
                for (x = 0; x < (int)width; x++) {
                    int byteIdx = x / perByte;
                    int shift = 8 - bitDepth * ((x % perByte) + 1);
                    int idx = (row[1 + byteIdx] >> shift) & mask;
                    PutPixel(bm, x, y, idx & 31);
                }
            }
        }
    }
    ok = 1;
done:
    free(raw);
    free(zdata);
    fclose(f);
    return ok ? TRUE : FALSE;
}

/* ---------- write ---------- */

/* Write one PNG chunk: length BE, type, data, CRC BE. */
static int WriteChunk(FILE *f, const char *type,
                      const UBYTE *data, ULONG len) {
    UBYTE hdr[8], cc[4];
    ULONG crc;
    WrBE32(hdr, len);
    memcpy(hdr + 4, type, 4);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len != 0 && fwrite(data, 1, len, f) != len) return -1;
    crc = CrcUpdate(0, (UBYTE *)type, 4);
    if (len != 0) crc = CrcUpdate(crc, data, len);
    WrBE32(cc, crc);
    if (fwrite(cc, 1, 4, f) != 4) return -1;
    return 0;
}

BOOL PortablePngSave(const char *name, struct BitMap *bm,
                     const WORD *colors, int nColors) {
    static const UBYTE kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    FILE *f;
    int w, h, x, y, depth, palCount, i;
    ULONG rawLen, rowStride, zlen, pos, remaining;
    UBYTE *raw = NULL, *zdata = NULL;
    ULONG a, b, adler;
    int result = FALSE;

    if (name == NULL || bm == NULL || colors == NULL) return FALSE;
    w = (int)bm->BytesPerRow * 8;
    h = (int)bm->Rows;
    depth = bm->Depth;
    if (depth < 1 || depth > 5) return FALSE;
    palCount = nColors < 1 ? 1 : (nColors > 32 ? 32 : nColors);
    if (palCount < (1 << depth)) palCount = 1 << depth;

    rowStride = 1 + (ULONG)w;
    rawLen = rowStride * (ULONG)h;
    raw = (UBYTE *)malloc(rawLen ? rawLen : 1);
    /* zlib: 2 header + stored blocks (5 overhead each) + 4 Adler */
    zlen = rawLen + ((rawLen / 65535) + 1) * 5 + 6;
    zdata = (UBYTE *)malloc(zlen ? zlen : 1);
    if (raw == NULL || zdata == NULL) goto done_save;

    for (y = 0; y < h; y++) {
        UBYTE *row = raw + (ULONG)y * rowStride;
        row[0] = 0;    /* filter None */
        for (x = 0; x < w; x++) {
            UBYTE bit = (UBYTE)(0x80u >> (x & 7));
            ULONG off = (ULONG)y * bm->BytesPerRow + (ULONG)(x >> 3);
            int idx = 0, p;
            for (p = 0; p < depth; p++)
                if (bm->Planes[p] != NULL && (bm->Planes[p][off] & bit))
                    idx |= (1 << p);
            row[1 + x] = (UBYTE)idx;
        }
    }

    /* zlib stream of stored DEFLATE blocks */
    pos = 0;
    zdata[pos++] = 0x78;
    zdata[pos++] = 0x01;
    remaining = rawLen;
    {
        const UBYTE *srcp = raw;
        while (remaining > 0) {
            ULONG block = remaining > 65535UL ? 65535UL : remaining;
            int last = (block == remaining);
            zdata[pos++] = last ? 1 : 0;   /* BFINAL, BTYPE=00 */
            zdata[pos++] = (UBYTE)(block & 0xffu);
            zdata[pos++] = (UBYTE)((block >> 8) & 0xffu);
            zdata[pos++] = (UBYTE)(~block & 0xffu);
            zdata[pos++] = (UBYTE)((~block >> 8) & 0xffu);
            memcpy(zdata + pos, srcp, block);
            pos += block;
            srcp += block;
            remaining -= block;
        }
        if (rawLen == 0) {
            zdata[pos++] = 1;
            zdata[pos++] = 0; zdata[pos++] = 0;
            zdata[pos++] = 0xff; zdata[pos++] = 0xff;
        }
    }
    a = 1; b = 0;
    for (i = 0; (ULONG)i < rawLen; i++) {
        a = (a + raw[i]) % 65521UL;
        b = (b + a) % 65521UL;
    }
    adler = (b << 16) | a;
    WrBE32(zdata + pos, adler);
    pos += 4;

    f = fopen(name, "wb");
    if (f == NULL) goto done_save;
    if (fwrite(kSig, 1, 8, f) != 8) { fclose(f); goto done_save; }
    {
        UBYTE ihdr[13];
        UBYTE plte[96];
        WrBE32(ihdr, (ULONG)w);
        WrBE32(ihdr + 4, (ULONG)h);
        ihdr[8] = 8;          /* bit depth */
        ihdr[9] = 3;          /* colour type indexed */
        ihdr[10] = 0;         /* compression */
        ihdr[11] = 0;         /* filter */
        ihdr[12] = 0;         /* interlace */
        if (WriteChunk(f, "IHDR", ihdr, 13) != 0) {
            fclose(f); goto done_save;
        }
        for (i = 0; i < palCount; i++) {
            WORD c = (i < nColors) ? colors[i] : 0;
            Rgb12To888(c, &plte[i * 3], &plte[i * 3 + 1],
                       &plte[i * 3 + 2]);
        }
        if (WriteChunk(f, "PLTE", plte, (ULONG)palCount * 3) != 0) {
            fclose(f); goto done_save;
        }
        if (WriteChunk(f, "IDAT", zdata, pos) != 0) {
            fclose(f); goto done_save;
        }
        if (WriteChunk(f, "IEND", NULL, 0) != 0) {
            fclose(f); goto done_save;
        }
    }
    if (fclose(f) != 0) goto done_save;
    result = TRUE;
done_save:
    free(raw);
    free(zdata);
    return result ? TRUE : FALSE;
}
