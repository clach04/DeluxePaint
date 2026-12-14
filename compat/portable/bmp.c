/* Built-in BMP codec (hash:aae6bfe8). Hand-written, no deps.
 *
 * Format scope (documented limitations):
 *  - Read: BI_RGB uncompressed, 1/4/8bpp indexed (palette) and
 *    24bpp true-colour (quantized to the RGB12 32-colour palette:
 *    each 8-bit channel >>4). RLE/bitfields/OS2 headers rejected.
 *  - Write: 8bpp indexed BI_RGB, palette from the current RGB12
 *    colours expanded to RGB888.
 *  - Dimensions must match the target bitmap exactly (the IFF
 *    ResizePic contract in dpio.c): *badFit set otherwise.
 *  - Bottom-up or top-down (negative height) both read; rows are
 *    padded to 4 bytes per the BMP spec.
 *
 * Amiga plane layout: bit p of pixel colour index lives in
 * Planes[p], MSB first within each byte (pixel 0 = 0x80 of byte 0),
 * matching ReadPixel/WritePixel in gfx.c. Colour index >31 cannot
 * occur: palettes are capped at 32 entries and 24bpp is quantized
 * to RGB12 (values 0..4095 -> index via nearest-palette search is
 * overkill; direct RGB12 value IS the colour, planes hold its bits
 * only for <=5 planes. For depth<5, high bits drop: LoadRGB4 path
 * in src assumes depth matches palette count as with IFF).
 */
#include "portable/osapi.h"
#include "portable/gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portable/bmp.h"

static USHORT Rd16(const UBYTE *p) {
    return (USHORT)(p[0] | ((USHORT)p[1] << 8));
}
static ULONG Rd32(const UBYTE *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) |
           ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}
static LONG RdS32(const UBYTE *p) { return (LONG)Rd32(p); }

static void Wr16(UBYTE *p, UWORD v) {
    p[0] = (UBYTE)(v & 0xffu); p[1] = (UBYTE)(v >> 8);
}
static void Wr32(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)(v & 0xffu); p[1] = (UBYTE)((v >> 8) & 0xffu);
    p[2] = (UBYTE)((v >> 16) & 0xffu); p[3] = (UBYTE)((v >> 24) & 0xffu);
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

BOOL PortableBmpName(const char *name) {
    size_t n;
    if (name == NULL) return FALSE;
    n = strlen(name);
    if (n < 4) return FALSE;
    return _stricmp(name + n - 4, ".bmp") == 0;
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

BOOL PortableBmpLoad(const char *name, struct BitMap *bm,
                     WORD *colors, int nColors, BOOL *badFit) {
    FILE *f;
    UBYTE fh[14], ih[40];
    ULONG dataOff, compression, palColors;
    LONG w, hraw;
    int h, topDown, bpp, i, x, y, depth;
    UBYTE pal[256][4];
    UBYTE *rowbuf;
    ULONG rowBytes, stride;

    if (badFit != NULL) *badFit = FALSE;
    if (name == NULL || bm == NULL || colors == NULL) return FALSE;
    f = fopen(name, "rb");
    if (f == NULL) return FALSE;
    if (fread(fh, 1, 14, f) != 14 || fh[0] != 'B' || fh[1] != 'M') {
        fclose(f); return FALSE;
    }
    dataOff = Rd32(fh + 10);
    if (fread(ih, 1, 40, f) != 40) { fclose(f); return FALSE; }
    {
        ULONG ihSize = Rd32(ih);
        if (ihSize < 40) { fclose(f); return FALSE; }  /* OS/2 etc. */
    }
    w = RdS32(ih + 4);
    hraw = RdS32(ih + 8);
    bpp = (int)Rd16(ih + 14);
    compression = Rd32(ih + 16);
    palColors = Rd32(ih + 32);
    if (compression != 0 || w <= 0 || hraw == 0) { fclose(f); return FALSE; }
    topDown = (hraw < 0);
    h = topDown ? (int)(-hraw) : (int)hraw;
    if (w != (LONG)(bm->BytesPerRow * 8) || h != (int)bm->Rows) {
        if (badFit != NULL) *badFit = TRUE;
        fclose(f); return FALSE;
    }
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24) {
        fclose(f); return FALSE;
    }
    depth = bm->Depth;
    if (depth < 1) depth = 1;

    /* Palette (indexed formats). */
    memset(pal, 0, sizeof(pal));
    if (bpp <= 8) {
        int npal = palColors ? (int)palColors : (1 << bpp);
        UBYTE raw4[4];
        if (fseek(f, 14 + 40, SEEK_SET) != 0) { fclose(f); return FALSE; }
        for (i = 0; i < npal && i < 256; i++) {
            if (fread(raw4, 1, 4, f) != 4) break;
            pal[i][0] = raw4[2]; pal[i][1] = raw4[1];
            pal[i][2] = raw4[0]; pal[i][3] = raw4[3];
        }
        {
            int nc = npal < nColors ? npal : nColors;
            if (nc > 32) nc = 32;
            for (i = 0; i < nc; i++)
                colors[i] = Rgb888To12(pal[i][0], pal[i][1], pal[i][2]);
        }
    }

    rowBytes = (ULONG)(((LONG)bpp * w + 31) / 32 * 4);
    stride = rowBytes;
    rowbuf = (UBYTE *)malloc(rowBytes);
    if (rowbuf == NULL) { fclose(f); return FALSE; }
    if (fseek(f, (LONG)dataOff, SEEK_SET) != 0) {
        free(rowbuf); fclose(f); return FALSE;
    }
    {
        /* 24bpp palette builder: colours append-only in encounter
         * order (reader order), capped at 32 slots / nColors;
         * overflow colours reuse slot 0 (documented quantization).
         * Indexed formats ignore this. */
        int nextSlot = 0;
        int slotCap = nColors < 32 ? nColors : 32;
        for (y = 0; y < h; y++) {
            int sy = topDown ? y : (h - 1 - y);
            if (fread(rowbuf, 1, stride, f) != stride) {
                free(rowbuf); fclose(f); return FALSE;
            }
            (void)sy;
            for (x = 0; x < w; x++) {
                int idx;
                if (bpp == 8) idx = rowbuf[x];
                else if (bpp == 4) {
                    UBYTE b = rowbuf[x >> 1];
                    idx = (x & 1) ? (b & 15) : (b >> 4);
                } else if (bpp == 1) {
                    UBYTE b = rowbuf[x >> 3];
                    idx = (b >> (7 - (x & 7))) & 1;
                } else { /* 24bpp BGR -> RGB12 palette slot */
                    UBYTE bb = rowbuf[x * 3], gg = rowbuf[x * 3 + 1], rr = rowbuf[x * 3 + 2];
                    WORD c12 = (WORD)(Rgb888To12(rr, gg, bb) & 0xfff);
                    idx = -1;
                    for (i = 0; i < nextSlot; i++)
                        if (colors[i] == c12) { idx = i; break; }
                    if (idx < 0) {
                        if (nextSlot < slotCap) {
                            colors[nextSlot] = c12;
                            idx = nextSlot++;
                        } else idx = 0;
                    }
                }
                if (idx >= 32) idx &= 31;
                PutPixel(bm, x, sy, idx);
            }
        }
    }
    free(rowbuf);
    fclose(f);
    return TRUE;
}

BOOL PortableBmpSave(const char *name, struct BitMap *bm,
                     const WORD *colors, int nColors) {
    FILE *f;
    int w, h, x, y, i, depth;
    ULONG stride, imgBytes, fileBytes;
    UBYTE fh[14], ih[40];
    UBYTE *rowbuf;

    if (name == NULL || bm == NULL || colors == NULL) return FALSE;
    w = (int)bm->BytesPerRow * 8;
    h = (int)bm->Rows;
    depth = bm->Depth;
    if (depth < 1) depth = 1;
    stride = (((ULONG)w + 3) / 4) * 4;
    imgBytes = stride * (ULONG)h;
    fileBytes = 14 + 40 + 256 * 4 + imgBytes;

    memset(fh, 0, sizeof(fh));
    fh[0] = 'B'; fh[1] = 'M';
    Wr32(fh + 2, fileBytes);
    Wr32(fh + 10, 14u + 40u + 256u * 4u);
    memset(ih, 0, sizeof(ih));
    Wr32(ih, 40);
    Wr32(ih + 4, (ULONG)w);
    Wr32(ih + 8, (ULONG)h);          /* positive: bottom-up */
    Wr16(ih + 12, 1);
    Wr16(ih + 14, 8);
    Wr32(ih + 16, 0);                /* BI_RGB */
    Wr32(ih + 20, imgBytes);
    Wr32(ih + 32, 256);

    f = fopen(name, "wb");
    if (f == NULL) return FALSE;
    if (fwrite(fh, 1, 14, f) != 14 || fwrite(ih, 1, 40, f) != 40) {
        fclose(f); return FALSE;
    }
    {
        int nc = nColors < 256 ? nColors : 256;
        UBYTE ent[4];
        for (i = 0; i < 256; i++) {
            WORD c = (i < nc) ? colors[i] : 0;
            Rgb12To888(c, &ent[2], &ent[1], &ent[0]);
            ent[3] = 0;
            if (fwrite(ent, 1, 4, f) != 4) { fclose(f); return FALSE; }
        }
    }
    rowbuf = (UBYTE *)calloc(1, stride);
    if (rowbuf == NULL) { fclose(f); return FALSE; }
    for (y = h - 1; y >= 0; y--) {
        memset(rowbuf, 0, stride);
        for (x = 0; x < w; x++) {
            UBYTE bit = (UBYTE)(0x80u >> (x & 7));
            ULONG off = (ULONG)y * bm->BytesPerRow + (ULONG)(x >> 3);
            int idx = 0, p;
            for (p = 0; p < depth; p++)
                if (bm->Planes[p] != NULL && (bm->Planes[p][off] & bit))
                    idx |= (1 << p);
            rowbuf[x] = (UBYTE)idx;
        }
        if (fwrite(rowbuf, 1, stride, f) != stride) {
            free(rowbuf); fclose(f); return FALSE;
        }
    }
    free(rowbuf);
    if (fclose(f) != 0) return FALSE;
    return TRUE;
}
