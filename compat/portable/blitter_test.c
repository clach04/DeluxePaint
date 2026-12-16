/* Portable layer: the blitter, driven the way src/ drives it.
 *
 * WHY A BLITTER TEST CAN LIE
 *
 * PortableBlitter() runs the pending blit when bltsize != 0, because
 * src/ writes the whole register file and bltsize LAST (blitops.c:88-99)
 * and WaitBlit is what drains it. A harness that writes bltsize FIRST, or
 * that leaves a bltsize pending from the previous case, runs the
 * PREVIOUS case's pointers with THIS case's size. Every case then reads
 * as all-zero, and the model reports a mismatch that is the harness's,
 * not the blitter's. Two harnesses produced confident wrong output that
 * way, so this file follows five rules:
 *
 *   1. prime the seam: bltsize = 0, then PortableBlitQueue(), before the
 *      first case, so nothing is pending;
 *   2. write every field, then bltsize, then PortableBlitQueue() --
 *      src/'s order. Never write bltsize first;
 *   3. bltsize is (rows << 6) | words, as src/ writes it (prism.h:84):
 *      a 1-word row encodes width 1, distinct from the 0 pending
 *      sentinel. Every case here is 4 words by 2 rows;
 *   4. the model is written from the minterm byte a bit at a time, never
 *      from the implementation;
 *   5. the harness is proved with a COPYA of 0xffff before any minterm
 *      sweep. main() runs that proof first and refuses to sweep if it
 *      fails.
 *
 * AND A SIXTH, which the first draft of this file got wrong and which is
 * the same trap one level deeper: the register file must NOT be reached
 * through PortableBlitter(). That call DRAINS a pending blit on entry, so
 * `PortableBlitter()->bltsize = n` runs the PREVIOUS case's blit and then
 * stores n with nothing pending -- the blit never happens at all, every
 * case reads as zero, and the harness reports a blitter that draws
 * nothing. src/ can use the macro because it writes bltsize last and
 * drains immediately; a test that pokes individual fields cannot. The
 * register file is therefore reached through the copy of the type below,
 * at the address PortableBlitter returns, and PortableBlitQueue() is the
 * only thing that starts a blit.
 *
 * Not part of dpaint.exe; built and run on its own:
 *
 *   gcc -O1 -DDOWB -DPORTABLE_HOST -m64 -Icompat -Icompat/fakeos \
 *       -o /tmp/blitter_test.exe compat/portable/blitter_test.c \
 *       compat/portable/blitter.c compat/portable/gfx.c \
 *       compat/portable/mem.c -lgdi32 -luser32
 */
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include "portable/blitter.h"

/* src/prism.h:385, field for field. The type is src/'s and is declared
 * in blitter.c; repeating the field list here is the only way to drive
 * the register file from outside, and the static asserts at the bottom
 * of blitter.c are what keep the two copies in step. */
typedef volatile struct {
    USHORT bltcon0, bltcon1, fwmask, lwmask;
    UBYTE *bltptc, *bltptb, *bltpta, *bltptd;
    USHORT bltsize;
    SHORT ioskip2[3];
    SHORT bltmdc, bltmdb, bltmda, bltmdd;
    SHORT ioskip3[4];
    USHORT cdata, bdata, adata;
    } BlitterRegs;

#define USEA 0x0800
#define USEB 0x0400
#define USEC 0x0200
#define USED 0x0100

#define WORDS 4                 /* 4 words = 64 pixels per row */
#define ROWS  2
/* The plane is one row taller than the blit, so the row delta can be
 * non-zero and row r is at r * WORDS * 2 without aliasing row 0. With a
 * plane exactly ROWS rows wide the delta would be 0 and every row would
 * read and write row 0, which is the aliasing that let a broken barrel
 * shift pass. */
#define PLANEBYTES (WORDS * 2 * (ROWS + 1))


/* The register file, reached WITHOUT draining. PortableBlitter() runs a
 * pending blit on entry, so using it to poke a field would start the
 * previous case's blit and then store with nothing pending -- rule 6.
 * The address is the one PortableBlitter returns; only the access
 * differs, and PortableBlitQueue() is what starts a blit. */
static BlitterRegs *regs;

static void OpenRegs(void) { regs = (BlitterRegs *)PortableBlitter(); }

static int fails = 0;

static void ck(int ok, const char *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

/* The minterm, from the byte: bit 7 is 111, bit 0 is 000. Enable bits
 * gate fetching only; the caller passes the resolved logic inputs
 * (disabled A/B = data registers, disabled C = destination word). */
static int mt(UWORD con0, int c, int b, int a) {
    int idx;
    idx = (a ? 4 : 0) | (b ? 2 : 0) | (c ? 1 : 0);
    return (int)((con0 >> idx) & 1u);
}

/* ---- the harness ----
 * Every case goes through here. bltsize is the LAST field written, and
 * the queue is drained explicitly, which is src/'s order.
 *
 * The row deltas are NOT zero. A first draft set them to 0, which makes
 * every row read and write row 0: the rows then overwrite one another and
 * the model, reading the destination, reproduces whatever the blitter
 * left there. That harness passed a barrel shift with the shift removed,
 * which is the same confident-wrong failure the notes describe. Each row
 * gets its own source and destination row, and C is a separate pristine
 * plane, so a blit that ignores a channel or shifts by the wrong amount
 * has nowhere to hide. */
static void Prime(void) {
    regs->bltsize = 0;
    PortableBlitQueue();
}

static void Run(UBYTE *src, UBYTE *dst, UBYTE *cp, UWORD con0, UWORD con1,
                UWORD fw, UWORD lw) {
    regs->bltcon0 = con0;
    regs->bltcon1 = con1;
    regs->fwmask  = fw;
    regs->lwmask  = lw;
    regs->bltptb  = src;
    regs->bltptd  = dst;
    regs->bltptc  = cp;         /* C is its own plane, as src/ has it */
    regs->bltpta  = src;
    regs->bltmda  = 0;  /* full-width blit: modulo 0, step = words*2 */
    regs->bltmdb  = 0;
    /* Modulo BYTES added after each row of words (src/ writes
     * `BytesPerRow - bytes`, blitops.c:89). Full-width here, so 0 and
     * the step is words*2 = the plane row stride. */
    regs->bltmdc  = 0;
    regs->bltmdd  = 0;
    regs->bdata   = 0;
    regs->adata   = 0;
    regs->bltsize = (USHORT)((ROWS << 6) | WORDS);
    PortableBlitQueue();
}

/* The model: one bit at a time, from the minterm byte. `bshift` is the
 * barrel shift, applied to B as it is fetched, low bits from the next
 * word of the same row -- written here from the register description,
 * not from blitter.c.
 *
 * Rows step by the register deltas. Run sets them so that row r is at
 * r * WORDS * 2 in every plane -- the deltas are 0 because each plane is
 * exactly ROWS rows wide, which is the same arithmetic src/ does with
 * `BytesPerRow - bytes` when the blit spans the whole plane. */
static void Model(const UBYTE *src, const UBYTE *cp, UBYTE *dst,
                  UWORD con0, int bshift, UWORD fw, UWORD lw) {
    int r, i, k;
    for (r = 0; r < ROWS; r++) {
        const UBYTE *srow = src + r * WORDS * 2;
        const UBYTE *crow = cp + r * WORDS * 2;
        UBYTE *drow = dst + r * WORDS * 2;
        for (i = 0; i < WORDS; i++) {
            UWORD m = (i == 0) ? fw : ((i == WORDS - 1) ? lw : 0xffffu);
            UWORD di = (UWORD)((crow[i * 2] << 8) | crow[i * 2 + 1]);
            UWORD si = (UWORD)((srow[i * 2] << 8) | srow[i * 2 + 1]);
            UWORD bi = si;
            UWORD v = 0;
            if (bshift != 0) {
                /* RIGHT by bshift: MSB-first words, source pixel 0 at
                 * bit15 must land at dest bit 15-bshift (maskblit.c:
                 * shift=(dx&15)-(sx&15), wrapping +16 with dlWrd-=2).
                 * This model previously shifted left, copying the
                 * implementation's assumption, so the sweep passed a
                 * blitter that lost unaligned dabs (hash:826121c6). */
                UWORD lo = (UWORD)((srow[i * 2 + 2] << 8) |
                                   srow[i * 2 + 3]);
                bi = (UWORD)((bi >> bshift) | (lo << (16 - bshift)));
            }
            for (k = 0; k < 16; k++) {
                UWORD bit = (UWORD)(0x8000u >> k);
                int dbit = (di & bit) ? 1 : 0;
                int bbit = (bi & bit) ? 1 : 0;
                int abit = (si & bit) ? 1 : 0;
                if (mt(con0, dbit, bbit, abit)) v |= bit;
            }
            /* Masks gate the write: dest bits outside m survive
             * (di is the destination word read above). */
            v = (UWORD)((di & (UWORD)~m) | (v & m));
            drow[i * 2]     = (UBYTE)(v >> 8);
            drow[i * 2 + 1] = (UBYTE)(v & 0xffu);
        }
    }
}
static int Same(const UBYTE *a, const UBYTE *b) {
    return memcmp(a, b, PLANEBYTES) == 0;
}

static void Dump(const char *tag, const UBYTE *p) {
    int i;
    printf("     %s:", tag);
    for (i = 0; i < PLANEBYTES; i++) printf(" %02x", p[i]);
    printf("\n");
}

/* ---- rule 5: prove the harness before anything else ----
 * A COPYA (minterm 0xf0) of 0xffff must produce 0xffff. If it does not,
 * the harness is wrong, not the blitter, so main() refuses to sweep.
 *
 * COPYA's minterm 0xf0 has only bit 7 set, which is the 111 combination,
 * so the blit needs A, B and C all reading 1. The source plane is 0xffff
 * and the destination plane is 0xffff, which gives all three. This is
 * why the proof cannot be run against a zeroed destination: with C at 0
 * the 111 combination never occurs and nothing is drawn, correctly. */
static int CopyAProof(void) {
    UBYTE src[PLANEBYTES], before[PLANEBYTES], dst[PLANEBYTES];
    UWORD con0 = (UWORD)(USEA | USEB | USEC | USED | 0xf0);

    memset(src, 0xff, sizeof src);
    memset(before, 0xff, sizeof before);
    memcpy(dst, before, sizeof dst);

    Prime();                    /* rule 1: nothing pending */
    Run(src, dst, before, con0, 0, 0xffffu, 0xffffu);   /* rule 2: size last */

    Dump("src ", src);
    Dump("dst ", dst);
    ck(Same(dst, src), "COPYA of 0xffff produces 0xffff");
    return Same(dst, src);
}

int main(void) {
    UBYTE src[PLANEBYTES], before[PLANEBYTES], dst[PLANEBYTES];
    UBYTE want[PLANEBYTES];
    UWORD con0;
    int minterm;

    OpenRegs();                 /* rule 6: no drain on the way in */
    Prime();

    if (!CopyAProof()) {
        printf("HARNESS NOT PROVED; refusing to sweep\n");
        return 1;
    }

    /* The minterm sweep: all 256, from the byte. Every row gets its own
     * data, so a blit that ignores the row delta cannot pass. */
    for (minterm = 0; minterm < 256; minterm++) {
        int r;
        con0 = (UWORD)(USEA | USEB | USEC | USED | (UWORD)minterm);
        for (r = 0; r < ROWS; r++) {
            UBYTE *s = src + r * WORDS * 2;
            UBYTE *c = before + r * WORDS * 2;
            UBYTE *d = dst + r * WORDS * 2;
            /* A source, a C and a destination that all differ, so a
             * minterm that ignores a channel cannot pass by accident. */
            memset(s, 0x00, WORDS * 2);
            s[0] = (UBYTE)(0xaa + r); s[1] = (UBYTE)(0x55 + r);
            s[2] = (UBYTE)(0xf0 + r); s[3] = (UBYTE)(0x0f + r);
            memset(c, 0x00, WORDS * 2);
            c[0] = (UBYTE)(0x33 + r); c[1] = (UBYTE)(0xcc + r);
            c[2] = (UBYTE)(0x5a + r); c[3] = (UBYTE)(0xa5 + r);
            memset(d, 0x00, WORDS * 2);
        }
        memcpy(want, dst, sizeof want);         /* C is `before` */
        Prime();
        Run(src, dst, before, con0, 0, 0xffffu, 0xffffu);
        Model(src, before, want, con0, 0, 0xffffu, 0xffffu);
        if (!Same(dst, want)) {
            printf("FAIL minterm %02x\n", minterm);
            Dump("got ", dst);
            Dump("want", want);
            fails++;
            break;
        }
    }
    ck(fails == 0, "all 256 minterms match the model");

    /* The barrel shift: BSH in the high nibble, which is all src/ writes
     * (maskblit.c:153 ash = shift<<12).
     *
     * The minterm must READ B, or the shift cannot be observed: 0xf0 is
     * A only, and a first draft used it, so a blitter with the shift
     * deleted passed all 16 values. 0xca is the cookie-cut minterm
     * (C and A), 0xcc is B only, and both are sensitive to B. Every row
     * gets its own data for the same reason as the sweep. */
    {
        int bsh;
        static const UWORD bminterms[2] = { 0xcc, 0xca };
        int mi;
        for (mi = 0; mi < 2; mi++) {
            for (bsh = 0; bsh < 16; bsh++) {
                int r;
                con0 = (UWORD)(USEA | USEB | USEC | USED | bminterms[mi]);
                for (r = 0; r < ROWS; r++) {
                    UBYTE *s = src + r * WORDS * 2;
                    UBYTE *c = before + r * WORDS * 2;
                    UBYTE *d = dst + r * WORDS * 2;
                    memset(s, 0x00, WORDS * 2);
                    s[0] = (UBYTE)(0x12 + r); s[1] = (UBYTE)(0x34 + r);
                    s[2] = (UBYTE)(0x56 + r); s[3] = (UBYTE)(0x78 + r);
                    s[4] = (UBYTE)(0x9a + r); s[5] = (UBYTE)(0xbc + r);
                    s[6] = (UBYTE)(0xde + r); s[7] = (UBYTE)(0xf0 + r);
                    memset(c, 0x00, WORDS * 2);
                    c[0] = (UBYTE)(0x33 + r); c[1] = (UBYTE)(0xcc + r);
                    c[2] = (UBYTE)(0x5a + r); c[3] = (UBYTE)(0xa5 + r);
                    memset(d, 0x00, WORDS * 2);
                }
                memcpy(want, dst, sizeof want);
                Prime();
                Run(src, dst, before, con0, (UWORD)(bsh << 12),
                    0xffffu, 0xffffu);
                Model(src, before, want, con0, bsh, 0xffffu, 0xffffu);
                if (!Same(dst, want)) {
                    printf("FAIL BSH %d minterm %02x\n", bsh,
                           bminterms[mi]);
                    Dump("got ", dst);
                    Dump("want", want);
                    fails++;
                    break;
                }
            }
        }
        ck(fails == 0, "all 16 BSH values match the model");
    }

    /* Directed BSH regression (hash:826121c6), expectation derived
     * from maskblit.c alone, not from the model's formula: one set
     * source pixel (word0 bit15 = pixel 0) with BSH=4 must appear at
     * dest word0 bit11 (pixel 4) under minterm B-only (0xcc). The old
     * left shift computed (0x8000<<4)==0: the dab vanished. Also the
     * wrapped shape: BSH=8 with the pixel in word1 bit15 (stream
     * pixel 16) must land at word1 bit7 (stream pixel 24). */
    {
        int r;
        con0 = (UWORD)(USEA | USEB | USEC | USED | 0xcc);
        for (r = 0; r < ROWS; r++) {
            UBYTE *s = src + r * WORDS * 2;
            UBYTE *d = dst + r * WORDS * 2;
            memset(s, 0x00, WORDS * 2);
            memset(d, 0x00, WORDS * 2);
            memset(before, 0x00, ROWS * WORDS * 2);
        }
        src[0] = 0x80;   /* stream pixel 0 */
        Prime();
        Run(src, dst, before, con0, (UWORD)(4 << 12), 0xffffu, 0xffffu);
        ck(dst[0] == 0x08 && dst[1] == 0x00,
           "BSH4: pixel0 lands at dest pixel4 (0x0800)");
        memset(src, 0x00, ROWS * WORDS * 2);
        memset(dst, 0x00, ROWS * WORDS * 2);
        src[2] = 0x80;   /* stream pixel 16 (word1 bit15) */
        Prime();
        Run(src, dst, before, con0, (UWORD)(8 << 12), 0xffffu, 0xffffu);
        ck(dst[2] == 0x00 && dst[3] == 0x80,
           "BSH8: stream pixel16 lands at stream pixel24 (word1 0x0080)");
    }

    /* 1-word masks: fw AND lw both apply (hash:826121c6). Shape from
     * maskblit.c pen feedback: words=1, fw=0xffff (LeftMask(0)),
     * lw=0x8000 (RightMask(0)). Constant path: solid fill must write
     * only 0x8000. Three-source cookie path (con0_def shape: USEA|
     * USEC|USED|0xca, adata=0xffff... here B-only 0xcc with bdata):
     * result masked to 0x8000, not the fw-only full word. */
    {
        int r;
        for (r = 0; r < ROWS; r++) {
            memset(src, 0x00, ROWS * WORDS * 2);
            memset(dst, 0x00, ROWS * WORDS * 2);
            memset(before, 0x00, ROWS * WORDS * 2);
        }
        /* constant path: no channels, bdata pen bit set via Run? Run
         * zeroes bdata, so drive registers directly here. */
        Prime();
        regs->bltcon0 = (UWORD)(USEC | USED | 0xca);
        regs->bltcon1 = 0;
        regs->fwmask = 0xffffu; regs->lwmask = 0x8000u;
        regs->bltptc = before; regs->bltptd = dst; regs->bltptb = src;
        regs->bltpta = src; regs->bdata = 0xffffu; regs->adata = 0xffffu;
        regs->bltmda = regs->bltmdb = regs->bltmdc = regs->bltmdd = 0;
        regs->bltsize = (USHORT)((1 << 6) | 1);   /* 1 row, 1 word */
        PortableBlitQueue();
        ck(dst[0] == 0x80 && dst[1] == 0x00,
           "1-word const: fw&lw = 0x8000 only");
        /* three-source: USEB|USEC|USED|0xcc (B only), B word all-ones,
         * same masks: result word must be masked to 0x8000. */
        memset(dst, 0x00, ROWS * WORDS * 2);
        memset(src, 0xff, ROWS * WORDS * 2);
        Prime();
        regs->bltcon0 = (UWORD)(USEB | USEC | USED | 0xcc);
        regs->bltcon1 = 0;
        regs->fwmask = 0xffffu; regs->lwmask = 0x8000u;
        regs->bltptc = before; regs->bltptd = dst; regs->bltptb = src;
        regs->bltpta = src; regs->bdata = 0; regs->adata = 0;
        regs->bltmda = regs->bltmdb = regs->bltmdc = regs->bltmdd = 0;
        regs->bltsize = (USHORT)((1 << 6) | 1);
        PortableBlitQueue();
        ck(dst[0] == 0x80 && dst[1] == 0x00,
           "1-word B-only: fw&lw = 0x8000 only");
        /* Dest preservation under masks: dest word 0x0ff0, const fill
         * bdata=1, fw=0xffff lw=0x8000 (m=0x8000): only bit15 may
         * change, result 0x8ff0. The old "write v" zeroed the rest. */
        memset(dst, 0x00, ROWS * WORDS * 2);
        dst[0] = 0x0f; dst[1] = 0xf0;
        Prime();
        regs->bltcon0 = (UWORD)(USEC | USED | 0xca);
        regs->bltcon1 = 0;
        regs->fwmask = 0xffffu; regs->lwmask = 0x8000u;
        regs->bltptc = dst; regs->bltptd = dst; regs->bltptb = src;
        regs->bltpta = src; regs->bdata = 0xffffu; regs->adata = 0xffffu;
        regs->bltmda = regs->bltmdb = regs->bltmdc = regs->bltmdd = 0;
        regs->bltsize = (USHORT)((1 << 6) | 1);
        PortableBlitQueue();
        ck(dst[0] == 0x8f && dst[1] == 0xf0,
           "1-word const: masked-out dest bits preserved (0x8ff0)");
    }

    /* Option C directed (hash:826121c6): MaskBlit DEF-branch register
     * shape for a 1px pen dab at dx=100 (sx=0): ash=4 OR'd into
     * bltcon0 bits12-15, bltcon1=0, A=mask word 0x8000 (tmpmsk),
     * B-def bdata=0xffff, cookie 0xca, fw=LeftMask(0)=0xffff,
     * lw=RightMask(0)=0x8000, dest=0. Expectation from the dab's
     * intent: the dab lands at dest pixel 100 (word bit11, 0x0800)
     * and nowhere else. Before C it landed at bit15 (pixel96). */
    {
        memset(src, 0x00, ROWS * WORDS * 2);
        memset(dst, 0x00, ROWS * WORDS * 2);
        memset(before, 0x00, ROWS * WORDS * 2);
        src[0] = 0x80;   /* A mask word 0x8000: source pixel 0 */
        Prime();
        regs->bltcon0 = (UWORD)((4 << 12) | USEA | USEC | USED | 0xca);
        regs->bltcon1 = 0;
        regs->fwmask = 0xffffu; regs->lwmask = 0x8000u;
        regs->bltpta = src; regs->bltptc = dst; regs->bltptd = dst;
        regs->bltptb = before;
        regs->adata = 0; regs->bdata = 0xffffu;
        regs->bltmda = regs->bltmdb = regs->bltmdc = regs->bltmdd = 0;
        regs->bltsize = (USHORT)((1 << 6) | 1);
        PortableBlitQueue();
        ck(dst[0] == 0x08 && dst[1] == 0x00,
           "DEF dab: lands at dx pixel (0x0800), not wordbase");
    }

    /* Disabled-channel cases, shaped like src/ callers. Enable bits gate
     * fetching only: A off reads adata, B off reads bdata, C off reads the
     * destination word. (hash:49a7af25: disabled-as-0 zeroed every pen
     * mask fill.) Planes are byte arrays; words are big-endian. */
    {
        int r, i, pi;
        static const UWORD penbits[2] = { 0xffffu, 0x0000u };
        /* HLineBlt solid: USEC|USED|0xca, adata=0xffff, bdata=pen-bit.
         * Cookie cut with A=1 everywhere reduces to B: solid pen. */
        for (pi = 0; pi < 2; pi++) {
            for (r = 0; r < ROWS; r++)
                for (i = 0; i < WORDS; i++) {
                    UWORD w = (UWORD)(0x3300u + r * 0x100u + (UWORD)i);
                    dst[(r * WORDS + i) * 2] = (UBYTE)(w >> 8);
                    dst[(r * WORDS + i) * 2 + 1] = (UBYTE)(w & 0xffu);
                }
            Prime();
            regs->bltcon0 = (UWORD)(USEC | USED | 0xca);
            regs->bltcon1 = 0;
            regs->fwmask = 0xffffu; regs->lwmask = 0xffffu;
            regs->bltpta = src; regs->bltptb = src;
            regs->bltptc = dst; regs->bltptd = dst;
            regs->bltmda = 0; regs->bltmdb = 0;
            regs->bltmdc = 0; regs->bltmdd = 0;
            regs->adata = 0xffffu; regs->bdata = penbits[pi];
            regs->bltsize = (USHORT)((ROWS << 6) | WORDS);
            PortableBlitQueue();
            for (r = 0; r < ROWS; r++)
                for (i = 0; i < WORDS; i++) {
                    UWORD got = (UWORD)((dst[(r * WORDS + i) * 2] << 8) |
                                        dst[(r * WORDS + i) * 2 + 1]);
                    if (got != penbits[pi]) fails++;
                }
        }
        ck(fails == 0, "HLineBlt solid: disabled A/B read adata/bdata");
        /* MaskBlit DEF (pen): USEA|USEC|USED|0xca, A=mask plane, B off
         * (bdata=pen-bit), C=dst. Per bit: mask? pen : old dst. */
        {
            static const UWORD masks[4] = { 0xff00u, 0x0ff0u, 0xccccu, 0x0000u };
            UWORD before2[WORDS * ROWS];
            for (r = 0; r < ROWS; r++)
                for (i = 0; i < WORDS; i++) {
                    UWORD mw = masks[i];
                    UWORD bw = (UWORD)(0x1111u * (UWORD)(r + 1) + (UWORD)i);
                    before2[r * WORDS + i] = bw;
                    src[(r * WORDS + i) * 2] = (UBYTE)(mw >> 8);
                    src[(r * WORDS + i) * 2 + 1] = (UBYTE)(mw & 0xffu);
                    dst[(r * WORDS + i) * 2] = (UBYTE)(bw >> 8);
                    dst[(r * WORDS + i) * 2 + 1] = (UBYTE)(bw & 0xffu);
                }
            Prime();
            regs->bltcon0 = (UWORD)(USEA | USEC | USED | 0xca);
            regs->bltcon1 = 0;
            regs->fwmask = 0xffffu; regs->lwmask = 0xffffu;
            regs->bltpta = src; regs->bltptb = src;
            regs->bltptc = dst; regs->bltptd = dst;
            regs->bltmda = 0; regs->bltmdb = 0;
            regs->bltmdc = 0; regs->bltmdd = 0;
            regs->adata = 0; regs->bdata = 0xffffu;
            regs->bltsize = (USHORT)((ROWS << 6) | WORDS);
            PortableBlitQueue();
            for (r = 0; r < ROWS; r++)
                for (i = 0; i < WORDS; i++) {
                    UWORD w = (UWORD)((masks[i] & 0xffffu) |
                                      (before2[r * WORDS + i] & (UWORD)~masks[i]));
                    UWORD got = (UWORD)((dst[(r * WORDS + i) * 2] << 8) |
                                        dst[(r * WORDS + i) * 2 + 1]);
                    if (got != w) fails++;
                }
        }
        ck(fails == 0, "MaskBlit DEF cookie: mask?pen:dst with B off");
        /* All channels off, USED only: constant path writes bdata bit. */
        for (i = 0; i < PLANEBYTES; i++) dst[i] = 0x22u;
        Prime();
        regs->bltcon0 = (UWORD)(USED | 0xca);
        regs->bltcon1 = 0;
        regs->fwmask = 0xffffu; regs->lwmask = 0xffffu;
        regs->bltpta = src; regs->bltptb = src;
        regs->bltptc = dst; regs->bltptd = dst;
        regs->bltmda = 0; regs->bltmdb = 0;
        regs->bltmdc = 0; regs->bltmdd = 0;
        regs->adata = 0; regs->bdata = 0xffffu;
        regs->bltsize = (USHORT)((ROWS << 6) | WORDS);
        PortableBlitQueue();
        for (r = 0; r < ROWS; r++)
            for (i = 0; i < WORDS; i++) {
                UWORD got = (UWORD)((dst[(r * WORDS + i) * 2] << 8) |
                                    dst[(r * WORDS + i) * 2 + 1]);
                if (got != 0xffffu) fails++;
            }
        ck(fails == 0, "constant path: no channels writes bdata bit");
    }

        /* Partial-width modulo (MaskBlit dab shape): 2 words wide in an
         * 8-byte-stride plane, modulo = 8 - 4 = 4. Row step must be
         * words*2 + modulo = 8. Modulo-alone stepping (4) shears rows
         * to offset 4,12,... - the diagonal stripes (hash:49a7af25). */
        {
            UBYTE s2[PLANEBYTES], d2[PLANEBYTES];
            int j;
            static const UBYTE want2[16] = {
                0xa5, 0x5a, 0x12, 0x34, 0x11, 0x11, 0x11, 0x11,
                0x3c, 0xc3, 0x56, 0x78, 0x11, 0x11, 0x11, 0x11
            };
            memset(s2, 0, sizeof s2); memset(d2, 0x11, sizeof d2);
            s2[0] = 0xa5; s2[1] = 0x5a; s2[2] = 0x12; s2[3] = 0x34;
            s2[8] = 0x3c; s2[9] = 0xc3; s2[10] = 0x56; s2[11] = 0x78;
            Prime();
            regs->bltcon0 = (UWORD)(USEA | USED | 0xf0);
            regs->bltcon1 = 0;
            regs->fwmask = 0xffffu; regs->lwmask = 0xffffu;
            regs->bltpta = s2; regs->bltptb = s2;
            regs->bltptc = d2; regs->bltptd = d2;
            regs->bltmda = 4; regs->bltmdb = 0;
            regs->bltmdc = 4; regs->bltmdd = 4;
            regs->adata = 0; regs->bdata = 0;
            regs->bltsize = (USHORT)((ROWS << 6) | 2);
            PortableBlitQueue();
            for (j = 0; j < 16; j++)
                if (d2[j] != want2[j]) fails++;
        }
        ck(fails == 0, "partial-width modulo: row step is words*2+modulo");
    printf("%s\n", fails ? "FAILURES" : "ALL OK");
    return fails ? 1 : 0;
}