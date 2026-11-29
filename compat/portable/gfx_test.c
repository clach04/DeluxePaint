/* Step 2 done-criteria harness for the S2 graphics seam. Not part of
 * the port; nothing in src/ or the portable layer calls it.
 *
 * Covers the three defects found while bringing up the S3 display seam:
 *   1. WritePixel/ReadPixel/BltBitMap dropped columns 8..15 of every
 *      16-pixel group (a 16-bit mask truncated with >> 8).
 *   2. BltTemplate had identical if/else branches, so it ignored the
 *      template bits and behaved as RectFill.
 *   3. BltBitMap had no row-order contract. It stays a straight copy:
 *      Amiga plane row 0 is the bottom row on both sides, and the flip
 *      to a top-down device surface belongs to the present path in
 *      display.c, not here.
 *
 * Build:
 *   gcc -Wall -Wextra -Icompat -Icompat/fakeos \
 *       compat/portable/gfx_test.c compat/portable/gfx.c \
 *       compat/portable/mem.c -o build/gfx_test.exe
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "portable/gfx.h"

static struct BitMap *mk(WORD width, WORD rows) {
    struct BitMap *bm = (struct BitMap *)AllocMem(sizeof(*bm), MEMF_CLEAR);
    assert(bm != NULL);
    InitBitMap(bm, 1, width, rows);
    assert(bm->Planes != NULL);
    bm->Planes[0] = (PLANEPTR)AllocMem((ULONG)bm->BytesPerRow * rows, MEMF_CLEAR);
    assert(bm->Planes[0] != NULL);
    memset(bm->Planes[0], 0, (size_t)bm->BytesPerRow * rows);
    return bm;
}

static void kfree(struct BitMap *bm) {
    if (bm == NULL) return;
    if (bm->Planes != NULL) {
        if (bm->Planes[0] != NULL) FreeMem(bm->Planes[0], (ULONG)bm->BytesPerRow * bm->Rows);
        FreeMem(bm->Planes, sizeof(PLANEPTR) * 8);
    }
    FreeMem(bm, sizeof(*bm));
}

/* Defect 1: every column of every 16-pixel group, not just 0..7. */
static void test_all_columns(void) {
    struct BitMap *bm = mk(64, 8);
    struct RastPort rp;
    WORD x;
    InitRastPort(&rp);
    rp.BitMap = bm;
    for (x = 0; x < 64; x++) WritePixel(&rp, x, 3);
    for (x = 0; x < 64; x++) {
        if (ReadPixel(&rp, x, 3) != 1) {
            printf("FAIL all_columns: x=%d read %d\n", x, ReadPixel(&rp, x, 3));
            assert(0);
        }
    }
    /* A cleared pixel must stay cleared across a group boundary. */
    WritePixel(&rp, 9, 4);
    assert(ReadPixel(&rp, 9, 4) == 1);
    assert(ReadPixel(&rp, 8, 4) == 0);
    assert(ReadPixel(&rp, 10, 4) == 0);
    kfree(bm);
    printf("ok  all_columns: 64/64 writable, group boundary clean\n");
}

/* Defect 2: a clear template bit must clear, not set. */
static void test_blt_template(void) {
    /* 8x2 template: 1,0,1,0,1,0,1,0 / 0,1,0,1,0,1,0,1 */
    static const UBYTE tmpl[2] = { 0xAA, 0x55 };
    struct BitMap *bm = mk(16, 4);
    struct RastPort rp;
    WORD x, y;
    InitRastPort(&rp);
    rp.BitMap = bm;
    /* Pre-fill so a clear bit has something to clear. */
    for (y = 0; y < 4; y++)
        for (x = 0; x < 16; x++)
            WritePixel(&rp, x, y);
    BltTemplate(tmpl, 0, 1, &rp, 0, 1, 8, 2);
    for (x = 0; x < 8; x++) {
        int want = (x & 1) ? 0 : 1;   /* row 0 of the template is 0xAA */
        if (ReadPixel(&rp, x, 1) != want) {
            printf("FAIL blt_template row0 x=%d want %d got %d\n",
                   x, want, ReadPixel(&rp, x, 1));
            assert(0);
        }
        want = (x & 1) ? 1 : 0;       /* row 1 is 0x55 */
        if (ReadPixel(&rp, x, 2) != want) {
            printf("FAIL blt_template row1 x=%d want %d got %d\n",
                   x, want, ReadPixel(&rp, x, 2));
            assert(0);
        }
    }
    /* Outside the template rectangle nothing changed. */
    assert(ReadPixel(&rp, 0, 0) == 1);
    assert(ReadPixel(&rp, 9, 1) == 1);
    kfree(bm);
    printf("ok  blt_template: set and clear bits both honoured\n");
}

/* Defect 3: BltBitMap copies, it does not flip. Plane row 0 stays row
 * 0 on both sides; the flip to a top-down device surface belongs to
 * the present path in display.c. */
static void test_bltbitmaptopdown(void) {
    struct BitMap *s = mk(16, 4);
    struct BitMap *d = mk(16, 4);
    struct RastPort sr, dr;
    WORD x;
    InitRastPort(&sr);
    InitRastPort(&dr);
    sr.BitMap = s;
    dr.BitMap = d;
    /* Source row 0 has only x=0 set; row 3 has only x=15. */
    WritePixel(&sr, 0, 0);
    WritePixel(&sr, 15, 3);
    BltBitMap(s, 0, 0, d, 0, 0, 16, 4, REPOP, 0xffff, NULL);
    assert(ReadPixel(&dr, 0, 0) == 1);     /* row 0 -> row 0 */
    assert(ReadPixel(&dr, 15, 3) == 1);    /* row 3 -> row 3 */
    assert(ReadPixel(&dr, 15, 0) == 0);
    assert(ReadPixel(&dr, 0, 3) == 0);
    /* Every column of the copied row, not just 0..7. */
    for (x = 0; x < 16; x++) {
        WritePixel(&sr, x, 1);
        if (ReadPixel(&sr, x, 1) != 1) { assert(0); }
    }
    BltBitMap(s, 0, 0, d, 0, 0, 16, 4, REPOP, 0xffff, NULL);
    for (x = 0; x < 16; x++)
        if (ReadPixel(&dr, x, 1) != 1) {
            printf("FAIL bltbitmaptopdown: x=%d\n", x);
            assert(0);
        }
    kfree(d);
    kfree(s);
    printf("ok  bltbitmaptopdown: row order preserved, all 16 columns\n");
}

int main(void) {
    test_all_columns();
    test_blt_template();
    test_bltbitmaptopdown();
    printf("gfx_test: all S2 checks passed\n");
    return 0;
}