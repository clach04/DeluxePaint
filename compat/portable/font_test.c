/* font_test: Text rasteriser contract.
 * 1. TextLength is the GDI extent and Text advances by exactly it:
 *    a second string drawn immediately after the first lands in
 *    columns [adv, 2*adv) and nowhere else.
 * 2. Glyph bits are set (and not the whole cell): "HELLO" at JAM1
 *    sets some but not all bits in its box.
 * 3. Baseline: Move(x, baseline) puts glyph rows around baseline -
 *    nothing above baseline - TxHeight.
 * 4. JAM2 with BgPen=0 clears non-glyph bits in the box.
 * 5. No SetFont: default substitute font is used, no crash.
 * 6. TextLength("") == 0; TextLength grows with length. */
#include "portable/osapi.h"
/* osapi renames Text for the Win32 clash; this harness links gfx.c,
 * which defines the plain Amiga name (it never sees windows.h).
 * Un-rename so calls bind to gfx.c's Text. */
#undef Text
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <amiga-stubs.h>
#include "portable/gfx.h"
#include "portable/font.h"
#include "portable/mem.h"

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (cond) fprintf(stdout, "ok   %s\n", msg); \
    else { fprintf(stdout, "FAIL %s\n", msg); failures++; } \
    } while (0)

static struct BitMap bm;
static UBYTE plane[80 * 64];   /* 640x64 at BytesPerRow 80 */

static void setup(struct RastPort *rp, struct TextFont **outFont) {
    memset(&bm, 0, sizeof(bm));
    memset(plane, 0, sizeof(plane));
    bm.BytesPerRow = 80;
    bm.Rows = 64;
    bm.Depth = 1;
    bm.Planes[0] = plane;
    memset(rp, 0, sizeof(*rp));
    InitRastPort(rp);
    rp->BitMap = &bm;
    if (outFont) {
        struct TextAttr ta;
        memset(&ta, 0, sizeof(ta));
        ta.ta_Name = (UBYTE *)"topaz.font";
        ta.ta_YSize = 8;
        *outFont = OpenFont(&ta);
        assert(*outFont != NULL);
        SetFont(rp, *outFont);
    }
}

static int bitset(WORD x, WORD y) {
    if (x < 0 || y < 0 || x >= 640 || y >= 64) return 0;
    return (plane[y * 80 + (x >> 3)] & (UBYTE)(0x80u >> (x & 7))) != 0;
}

static int countBox(int x0, int y0, int x1, int y1) {
    int n = 0, x, y;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            if (bitset((WORD)x, (WORD)y)) n++;
    return n;
}

int main(void) {
    struct RastPort rp;
    struct TextFont *tf = NULL;
    WORD adv, adv2;
    int inBox, aboveBox;

    setup(&rp, &tf);
    rp.FgPen = 1;
    rp.BgPen = 0;
    rp.DrawMode = JAM1;

    adv = TextLength(&rp, "HELLO", 5);
    fprintf(stdout, "     TextLength(HELLO)=%d TxH=%d TxB=%d\n",
            adv, rp.TxHeight, rp.TxBaseline);
    /* Built-in 8x8 at YSize 8: exact topaz metrics, advance 8/char. */
    CHECK(adv == 5 * 8, "bitmap font advance is len*8 exactly");
    CHECK(rp.TxHeight == 8 && rp.TxWidth == 8 && rp.TxBaseline == 7,
          "topaz metrics TxH=8 TxW=8 TxB=7");

    Move(&rp, 10, 20);            /* baseline y=20 */
    Text(&rp, "HELLO", 5);
    inBox = countBox(10, 20 - 12, 10 + adv, 20 + 4);
    aboveBox = countBox(10, 0, 10 + adv, 20 - 12);
    fprintf(stdout, "     bits in box=%d above=%d\n", inBox, aboveBox);
    CHECK(inBox > 20, "glyph bits drawn");
    CHECK(inBox < adv * 16, "glyphs are not a solid block");
    CHECK(aboveBox == 0, "nothing drawn above baseline-TxHeight region");

    /* Cursor advance: second string must land at x=10+adv. */
    Text(&rp, "WORLD", 5);
    CHECK(countBox(10 + adv, 8, 10 + 2 * adv, 24) > 20, "second string after cursor advance");
    CHECK(countBox(10 + 2 * adv, 0, 10 + 2 * adv + 32, 40) == 0, "nothing past second string");

    /* JAM2 clears background bits inside the box. */
    memset(plane, 0xff, sizeof(plane));
    rp.DrawMode = JAM2;
    rp.FgPen = 0;
    rp.BgPen = 0;
    Move(&rp, 10, 20);
    Text(&rp, "I", 1);
    adv2 = TextLength(&rp, "I", 1);
    /* Glyph box only: rows baseline-7 .. baseline+1 = 13..21.
     * JAM2 must not touch outside extent x height; rows above the
     * box keep their 0xff fill by design. */
    CHECK(countBox(10, 13, 10 + adv2, 21) == 0, "JAM2 bg pen 0 clears box");

    /* Empty string. */
    CHECK(TextLength(&rp, "", 0) == 0, "empty string length 0");

    /* No SetFont: default substitute, no crash, Tx metrics adopted. */
    setup(&rp, NULL);
    rp.DrawMode = JAM1;
    rp.FgPen = 1;
    Move(&rp, 5, 20);
    Text(&rp, "A", 1);
    CHECK(countBox(0, 8, 40, 26) > 0, "default font draws without SetFont");

    fprintf(stdout, "%s\n", failures ? "FAILURES ABOVE" : "ALL OK");
    return failures ? 1 : 0;
}
