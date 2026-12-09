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
    bm->Planes[0] = (PLANEPTR)AllocMem((ULONG)bm->BytesPerRow * rows, MEMF_CLEAR);
    assert(bm->Planes[0] != NULL);
    memset(bm->Planes[0], 0, (size_t)bm->BytesPerRow * rows);
    return bm;
}

static void kfree(struct BitMap *bm) {
    if (bm == NULL) return;
    /* Planes is inline now; only plane buffers are owned. */
    if (bm->Planes[0] != NULL) FreeMem(bm->Planes[0], (ULONG)bm->BytesPerRow * bm->Rows);
    FreeMem(bm, sizeof(*bm));
}

/* Defect 1: every column of every 16-pixel group, not just 0..7. */
static void test_all_columns(void) {
    struct BitMap *bm = mk(64, 8);
    struct RastPort rp;
    WORD x;
    InitRastPort(&rp);
    rp.BitMap = bm;
    rp.FgPen = 1;   /* WritePixel honours FgPen now */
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
    rp.FgPen = 1;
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

/* Defect 5: BltBitMap must honour the minterm (B=source, C=dest)
 * and the plane mask. Found via panel icons at 640x400: MagBits
 * stretched with shifted OROP passes; mint-blind copy smeared them
 * into solid blocks. */
static void test_bltbitmap_minterm(void) {
    struct BitMap *s = mk(16, 2);
    struct BitMap *d = mk(16, 2);
    struct RastPort sr, dr;
    sr.BitMap = s; dr.BitMap = d;
    sr.FgPen = 1; dr.FgPen = 1;
    /* src row0: 1010..., dst row0 preset 0101... via direct writes. */
    WritePixel(&sr, 0, 0); WritePixel(&sr, 2, 0);
    WritePixel(&dr, 1, 0); WritePixel(&dr, 3, 0);
    /* OROP (B+C): union = x0..3 all set. */
    BltBitMap(s, 0, 0, d, 0, 0, 16, 2, OROP, 0xffff, NULL);
    if (!(ReadPixel(&dr,0,0)==1 && ReadPixel(&dr,1,0)==1 &&
          ReadPixel(&dr,2,0)==1 && ReadPixel(&dr,3,0)==1)) {
        printf("FAIL bltbitmap OROP union\n"); assert(0);
    }
    /* XOROP (B^C): overlapping pattern distinguishes it from OR.
     * Reset dst to {1,3}, add src x1 -> expect {0,2,3} set, x1 clear. */
    memset(d->Planes[0], 0, (size_t)d->BytesPerRow * 2);
    WritePixel(&dr, 1, 0); WritePixel(&dr, 3, 0);
    WritePixel(&sr, 1, 0);
    BltBitMap(s, 0, 0, d, 0, 0, 16, 2, XOROP, 0xffff, NULL);
    if (!(ReadPixel(&dr,0,0)==1 && ReadPixel(&dr,1,0)==0 &&
          ReadPixel(&dr,2,0)==1 && ReadPixel(&dr,3,0)==1)) {
        printf("FAIL bltbitmap XOROP got %d%d%d%d\n",
               ReadPixel(&dr,0,0), ReadPixel(&dr,1,0), ReadPixel(&dr,2,0), ReadPixel(&dr,3,0));
        assert(0);
    }
    /* Plane mask 0x01 with Depth 2: plane 1 untouched. */
    s->Depth = 2; d->Depth = 2;
    s->Planes[1] = (PLANEPTR)AllocMem((ULONG)s->BytesPerRow * 2, MEMF_CLEAR);
    d->Planes[1] = (PLANEPTR)AllocMem((ULONG)d->BytesPerRow * 2, MEMF_CLEAR);
    memset(s->Planes[1], 0xff, (size_t)s->BytesPerRow * 2);
    BltBitMap(s, 0, 0, d, 0, 0, 16, 2, REPOP, 0x01, NULL);
    if (d->Planes[1][0] != 0) {
        printf("FAIL bltbitmap plane mask: plane1 touched\n"); assert(0);
    }
    FreeMem(s->Planes[1], (ULONG)s->BytesPerRow * 2);
    FreeMem(d->Planes[1], (ULONG)d->BytesPerRow * 2);
    s->Depth = 1; d->Depth = 1;
    kfree(d); kfree(s);
    printf("ok  bltbitmap_minterm: OROP union, XOROP, plane mask\n");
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
    sr.FgPen = 1;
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

/* Defect 4: WritePixel/RectFill must honour FgPen. Pen 0 clears,
 * pen bits land per-plane. (Found via panel screenshot: RectFill
 * whitewashed every black panel background.) */
static void test_pen_semantics(void) {
    struct BitMap *bm = mk(16, 4);
    struct RastPort rp;
    WORD x, y;
    bm->Depth = 3;
    bm->Planes[1] = (PLANEPTR)AllocMem((ULONG)bm->BytesPerRow * 4, MEMF_CLEAR);
    bm->Planes[2] = (PLANEPTR)AllocMem((ULONG)bm->BytesPerRow * 4, MEMF_CLEAR);
    assert(bm->Planes[1] != NULL && bm->Planes[2] != NULL);
    InitRastPort(&rp);
    rp.BitMap = bm;
    /* Pre-fill plane 0..2 white via direct plane writes. */
    for (y = 0; y < 4; y++)
        for (x = 0; x < 16; x++) {
            bm->Planes[0][y*bm->BytesPerRow+(x>>3)] |= (UBYTE)(0x80>>(x&7));
            bm->Planes[1][y*bm->BytesPerRow+(x>>3)] |= (UBYTE)(0x80>>(x&7));
            bm->Planes[2][y*bm->BytesPerRow+(x>>3)] |= (UBYTE)(0x80>>(x&7));
        }
    rp.FgPen = 0;
    RectFill(&rp, 2, 1, 5, 2);
    for (y = 1; y <= 2; y++)
        for (x = 2; x <= 5; x++)
            if (ReadPixel(&rp, x, y) != 0) {
                printf("FAIL pen0 RectFill x=%d y=%d got %d\n", x, y, ReadPixel(&rp,x,y));
                assert(0);
            }
    if (ReadPixel(&rp, 1, 1) != 7 || ReadPixel(&rp, 6, 1) != 7) {
        printf("FAIL pen0 RectFill leaked outside box\n");
        assert(0);
    }
    /* Pen 5 (101b): planes 0 and 2 set, plane 1 clear. */
    rp.FgPen = 5;
    WritePixel(&rp, 3, 1);
    if (ReadPixel(&rp, 3, 1) != 5) {
        printf("FAIL pen5 WritePixel got %d\n", ReadPixel(&rp,3,1));
        assert(0);
    }
    FreeMem(bm->Planes[1], (ULONG)bm->BytesPerRow * 4);
    FreeMem(bm->Planes[2], (ULONG)bm->BytesPerRow * 4);
    kfree(bm);
    printf("ok  pen_semantics: pen0 clears box only, pen5 lands in planes 0+2\n");
}

int main(void) {
    test_all_columns();
    test_blt_template();
    test_bltbitmaptopdown();
    test_pen_semantics();
    test_bltbitmap_minterm();
    printf("gfx_test: all S2 checks passed\n");
    return 0;
}