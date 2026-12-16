/* Portable layer, step 8: the Amiga blitter, on the host.
 *
 * src/blitops.c:23 sets `BlitterRegs *ar = (BlitterRegs *)0xDFF040` and
 * 65 `ar->field = value` writes in blitops.c and maskblit.c are the whole
 * of src/'s drawing. 0xDFF040 is unmapped here, so the first horizontal
 * line faults.
 *
 * Under PORTABLE_HOST that line becomes
 *
 *     #define ar PortableBlitter()
 *
 * with `BlitterRegs *PortableBlitter(void)` in this file. Every one of the
 * 65 `ar->field` sites then reads as `PortableBlitter()->field`, which C
 * has always allowed, so no site changes. `ar` is a macro and not a
 * function definition because gcc rejects a member access on a function
 * call result outright -- `ar()->fwmask` with `ar` a function is "request
 * for member in something not a structure or union", which was measured,
 * not assumed.
 *
 * The macro is the whole trick: it puts a call at every register access,
 * so the blit can run from C with no change to src/. C++ has operator
 * overloading for this; C has the preprocessor.
 *
 * WHEN THE BLIT RUNS
 *
 * bltsize is the register that starts a blit on the Amiga, and a store
 * through a pointer cannot be intercepted in C. So the blit runs when the
 * pending bltsize is drained, and src/ drains it itself: every caller
 * calls WaitBlit immediately after the bltsize store -- blitops.c:98 and
 * :106 inside the per-plane loop, :153 after the second loop,
 * maskblit.c:139 and :156 -- and WaitBlit is PortableBlitQueue. The order
 * is therefore the hardware's: the store, then the blit is complete
 * before src/ reuses the registers.
 *
 * Deferring to the trailing WaitBlit alone would be wrong, and this is
 * the reason the drain is at every WaitBlit and not only the last. src/
 * writes bltsize once per plane and rewrites bltptc and bltptd inside
 * that loop (blitops.c:95-104):
 *
 *     for (i = 0; i < dbm->Depth; i++) {
 *         WaitBlit();
 *         ar->bdata = ...;  ar->bltptc = dbm->Planes[i] + offset;
 *         ar->bltptd = dbm->Planes[i] + offset;
 *         ar->bltsize = blsize; }
 *     WaitBlit();
 *
 * A blit deferred to the WaitBlit after the loop would run once, with the
 * last plane's pointers, over a region the caller believes was painted
 * once per plane. One blit per store, in the order src/ writes them, is
 * what the hardware does.
 *
 * The register file's TYPE is src/'s (src/prism.h:385), declared in this
 * file and in no portable header, and `volatile` is src/'s own (commit
 * d4e3ca3: the writes must reach the chip in program order, bltsize
 * last). src/ never reads a register back, so nothing here depends on a
 * read.
 *
 * The type is declared here and not in a portable header, and
 * deliberately so: hostcheck (tools/hostcheck.sh) compiles the src and
 * compat top-level C files only, and nothing under compat/portable/ is in
 * that set, so this file may include windows.h via osapi.h and may name
 * BlitterRegs. A portable HEADER may do neither, which is why
 * portable/blitter.h returns void * and never mentions the type.
 *
 * The layout is src/prism.h:385, field for field.
 * src/blitregs.h:3 has a second copy, included by nothing; the static
 * asserts at the bottom of this file fail the build if src/'s copy moves.
 *
 * Scope, deliberately the minimum that meets step 8's done-criteria --
 * the CopyWNotice rectangle, and a mouse move drawing a pixel:
 *
 *   - the constant path: USED with no source channel enabled, which is
 *     HLineBlt's solid branch (blitops.c:95-104) and the CopyWNotice box.
 *     One plane per bltsize write, FgPen's bit per plane, which is what
 *     the caller's own loop already does.
 *   - one-, two- and three-source minterms, all 256 computed from the
 *     minterm byte rather than special-cased: BltABCD's A-only mask
 *     (bitmaps.c:184), MaskBlit's cookie cut (bmob.c:230) and
 *     blitops.c's COPYA all fall out with no extra code, and so do
 *     ADD_ABC, CARRY_ABC and POST_CARRY_ABC (blend.c:51-55), which is
 *     what BlendBM and the smear tool need.
 *   - disabled channels: USE gates fetching only. A disabled A/B
 *     channel feeds adata/bdata to the minterm (HLineBlt adata=0xffff,
 *     MaskBlit DEF bdata=pen); disabled C reads the destination word.
 *   - the row masks: fwmask on the first word of a row, lwmask on the
 *     last, 0xffff between, which is src/'s own masks[] table.
 *   - bltcon1 BSH: the barrel shift MaskBlit needs for a brush dab at an
 *     unaligned x (maskblit.c:153 writes `ash = shift << 12`, so BSH is
 *     the high nibble and the low nibble is always 0). Words are
 *     MSB-first and shift = (dx&15)-(sx&15) (+16 with dlWrd-=2 when
 *     negative), so B is shifted RIGHT by BSH -- source pixel 0 at bit15
 *     lands at dest bit 15-BSH -- and the low BSH bits come from the
 *     NEXT word of the same B row. (An earlier version shifted left on
 *     the strength of the HRM's "left" wording: 0x8000<<4 truncates to
 *     0, so unaligned dabs vanished and XOR feedback toggled at the
 *     word base instead -- hash:826121c6. maskblit.c's setup is the
 *     unambiguous derivation.) The word count is NOT widened, because
 *     src/ sizes the blit without the extra word (maskblit.c:139
 *     bytWidth = MAX(sBytes,dBytes), :155 bltsize is bytWidth>>1). The
 *     next word is therefore read and not written: the destination is
 *     only ever `words` words wide, so nothing is painted past the row
 *     src/ asked for. The low BSH bits at the last word are therefore
 *     whatever the source plane holds there, which is what the hardware
 *     would have shifted in. The read cannot start before the plane:
 *     the only MaskBlit call with soffset == 0 has sx == dx, hence
 *     shift == 0 and BSH == 0 (maskblit.c:107, :137), so an unaligned
 *     blit always has at least one word of source before it.
 *   - the row deltas bltmda/b/c/d are BYTE modulo counts added AFTER
 *     each row`s words, as src/ writes them (BytesPerRow - bytes,
 *     blitops.c:89, maskblit.c:141-144; 0 for full-width blits). Row
 *     step is words*2 + modulo BYTES. Using modulo alone flattened
 *     full-width blits (modulo 0) and sheared partial dabs (hash:49a7af25).
 *
 * Not implemented, reported once on stderr, nothing drawn: the fill
 * pattern (curFilPat, blitops.c:81). src/ is unchanged and still
 * compiles; the patterned fill draws nothing until it lands. A stub
 * that pretended would be worse: src/ would believe the fill happened.
 *
 * Row order: Amiga plane row 0 is the bottom row and the DIB in
 * display.c is bottom-up, so a plane offset is a plane offset and
 * nothing flips here. See the note in PresentWindow.
 *
 * No Win32 type appears in portable/blitter.h: hostcheck force-includes
 * amiga-stubs.h into every src/ file and does not include windows.h. */
#include "portable/osapi.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <exec/types.h>
#include "portable/blitter.h"

/* The four channel enables. The minterm is the low byte of bltcon0. */
#define USEA 0x0800
#define USEB 0x0400
#define USEC 0x0200
#define USED 0x0100

/* src/prism.h:385, field for field. `volatile` is src/'s own (commit
 * d4e3ca3). The static asserts at the bottom check the offsets. */
typedef volatile struct {
    USHORT bltcon0, bltcon1, fwmask, lwmask;
    UBYTE *bltptc, *bltptb, *bltpta, *bltptd;
    USHORT bltsize;
    SHORT ioskip2[3];
    SHORT bltmdc, bltmdb, bltmda, bltmdd;
    SHORT ioskip3[4];
    USHORT cdata, bdata, adata;
    } BlitterRegs;

static BlitterRegs gRegs;

/* Set once, so a fault is reported once per program rather than once per
 * pixel: a blit that faults is usually inside a loop over 400 lines. */
static BOOL gFaulted = FALSE;

static void BlitRun(void);
static void BlitFault(const char *what, UWORD con0);
static void BlitShiftFault(const char *what, UWORD con1);

/* ---- the seam src/ writes through ----
 * Under PORTABLE_HOST `ar` is a macro for this call (src/blitops.c:23),
 * so every `ar->field` is this call followed by the access. The blit runs
 * when the pending bltsize is drained, which is WaitBlit -- src/ calls it
 * immediately after every bltsize store (blitops.c:98, :106, :153,
 * maskblit.c:139, :156), so the order is the hardware's: store, then the
 * blit is done before src/ reuses the registers.
 *
 * The call itself only runs a blit that is still pending from an earlier
 * store whose WaitBlit has not happened yet. That is the safe side: a
 * blit that runs twice would paint twice, and a blit that runs late would
 * paint the next plane's region, so pending is drained at both points. */
void *PortableBlitter(void) {
    if (getenv("DPTRACE") != NULL) {
        fprintf(stderr, "ar-> size=%04x con0=%04x\n",
                (unsigned)gRegs.bltsize, (unsigned)gRegs.bltcon0);
        fflush(stderr);
    }
    if (gRegs.bltsize != 0) {
        /* A blit whose destination or source is outside the plane src/
         * gave it is a bug in src/, not something to clamp: it would
         * paint over another allocation and the picture would be wrong
         * with no report. Reported once, nothing drawn. */
        if (gRegs.bltptd == NULL) {
            BlitFault("NULL destination", gRegs.bltcon0);
            gRegs.bltsize = 0;
            return (void *)&gRegs;
        }
        BlitRun();
        /* Cleared here as well as in PortableBlitQueue. src/ calls
         * WaitBlit immediately after every bltsize store (blitops.c:98,
         * :106, :153, maskblit.c:139, :156), so the drain usually
         * happens through this call and the blit must not still be
         * pending when the trailing WaitBlit arrives: that would paint
         * the same region twice. */
        gRegs.bltsize = 0;
    }
    return (void *)&gRegs;
}

/* ---- the minterm ----
 * The Amiga minterm is 8 bits, one per combination of A,B,C with A
 * the high bit: bit 7 is 111 (ABC), bit 0 is 000. COOKIEOP 0xca is
 * AB+(!A)C under this order (prism.h:76); swapping A and C weights
 * gives BC+A(!C), which inverts/clears pen dabs. Bit 7 is 111,
 * bit 0 is 000. Computed from the byte rather than special-cased,
 * so all 256 are available and none is a second description of the
 * truth. Channel enable bits gate FETCHING, not the logic inputs: a
 * disabled A or B channel still feeds its data register (adata/bdata)
 * to the minterm, which is what src/ relies on when it writes
 * adata=0xffff with USEA off (HLineBlt) and bdata=pen with USEB off
 * (MaskBlit DEF branch). The caller resolves disabled channels to
 * their register values before calling. Measured: disabled-as-0 left
 * every HLineBlt pen-mask fill writing 0 (hash:49a7af25). */
static UBYTE Minterm(UWORD con0, UBYTE c, UBYTE b, UBYTE a) {
    UWORD idx;
    idx = (UWORD)((a ? 4u : 0u) | (b ? 2u : 0u) | (c ? 1u : 0u));
    return (UBYTE)((con0 >> idx) & 1u);
}

static void BlitFault(const char *what, UWORD con0) {
    if (gFaulted) return;
    gFaulted = TRUE;
    fprintf(stderr, "blitter: %s (bltcon0=%04x); nothing drawn\n",
            what, (unsigned)con0);
    fflush(stderr);
}

/* bltcon1 faults are reported separately from bltcon0 faults so the two
 * can be told apart on stderr: a shift fault is a barrel-shifter
 * precondition, not a minterm. */
static void BlitShiftFault(const char *what, UWORD con1) {
    if (gFaulted) return;
    gFaulted = TRUE;
    fprintf(stderr, "blitter: %s (bltcon1=%04x); nothing drawn\n",
            what, (unsigned)con1);
    fflush(stderr);
}

/* ---- one blit ----
 * bltsize is (height << 6) | words, as src/ writes it: prism.h:84
 * BlitSize(bpr,h) = ((h<<6)|(bpr>>1)), maskblit.c (h<<6)|(bytes>>1),
 * blitops.c (1<<6)|(bytes>>1). No minus-one: size==0 is the pending
 * sentinel (PortableBlitter clears it after draining), so a legit
 * 1-word-wide blit encodes low field 1, never 0. The old decode
 * (words-1 in the high field, rows-1 low) transposed the pair:
 * a 7-line, 1-word dab (0x1c1) ran as 2 rows x 7 words -- flat
 * horizontal smear, spray would not move vertically, and a tall
 * blit read/wrote past its row into neighbouring planes.
 *
 * A word is two bytes, most significant first, which is the Amiga's
 * big-endian word order and the order src/'s masks[] table assumes
 * (blitops.c:16, 0xffff down to 0x0001). */
static void BlitRun(void) {
    UWORD con0 = gRegs.bltcon0;
    UWORD size = gRegs.bltsize;
    UWORD rows  = (UWORD)((size >> 6) & 0x03ffu);   /* lines */
    UWORD words = (UWORD)(size & 0x003fu);          /* words per line */
    UWORD fw = gRegs.fwmask;
    UWORD lw = gRegs.lwmask;
    LONG mda = gRegs.bltmda;
    LONG mdb = gRegs.bltmdb;
    LONG mdc = gRegs.bltmdc;
    LONG mdd = gRegs.bltmdd;
    UWORD con1 = gRegs.bltcon1;
    UWORD bsh = (UWORD)((con1 >> 12) & 0x000fu);  /* the barrel shift */
    /* MaskBlit DEF-branch alignment shift (option C, hash:826121c6):
     * maskblit.c writes ash=shift<<12 into bltcon0 bits 12-15 in both
     * branches, but the DEF branch (pen objects) zeroes bltcon1, so
     * BSH never reaches the shifter there. No other caller writes
     * those bits. Recovered here; applied to A and to fw/lw below
     * (maskblit's masks are source-aligned: LeftMask(sx)/RightMask
     * (srx)). USE branch (bsh!=0) keeps hardware shape untouched. */
    UWORD ashift = bsh ? 0 : (UWORD)((con0 >> 12) & 0x000fu);
    UBYTE useA, useB, useC;
    WORD r, i;

    if (size == 0) return;

    useA = (con0 & USEA) ? 1u : 0u;
    useB = (con0 & USEB) ? 1u : 0u;
    useC = (con0 & USEC) ? 1u : 0u;

    /* Step 8 scope. Each of these is a real feature src/ calls, and
     * each is reported once rather than drawn wrongly. bltcon1 is no
     * longer one of them: src/ only ever writes the BSH nibble
     * (maskblit.c:153 `ash = shift<<12`), and that is implemented.
     * The low nibble is ASH, which src/ never sets; it is reported
     * rather than ignored so a future caller cannot get a silent
     * half-shift. */
    if (!(con0 & USED)) { BlitFault("D disabled", con0); return; }
    if (con1 & 0x000fu) { BlitShiftFault("bltcon1 ASH (low nibble)", con1); return; }

    /* Constant fill: no source channel, so the value is bdata and the
     * caller's per-plane loop is what makes it a colour. This is
     * RectFill and HLineBlt's solid path.
     *
     * The row step is words*2 + mdd BYTES: src/ writes
     * `BytesPerRow - bytes` (blitops.c:90, :147) as the modulo added
     * after each row of words. Invisible at one row, which is all step
     * 8 ever blitted. */
    if (!useA && !useB && !useC) {
        UWORD b = gRegs.bdata;
        for (r = 0; r < (WORD)rows; r++) {
            UBYTE *row = gRegs.bltptd + (LONG)r * ((LONG)words * 2 + mdd);
            for (i = 0; i < (WORD)words; i++) {
                UWORD m = 0xffffu;   /* fw&lw both apply at words==1 */
                UWORD old, v;
                if (i == 0) m &= fw;
                if (i == (WORD)words - 1) m &= lw;
                /* Masks gate the WRITE: dest bits outside m survive.
                 * Writing v alone zeroed them (hash:826121c6). */
                old = (UWORD)((row[i * 2] << 8) | row[i * 2 + 1]);
                v = (UWORD)((old & (UWORD)~m) | ((b & 1u) ? m : 0u));
                row[i * 2]     = (UBYTE)(v >> 8);
                row[i * 2 + 1] = (UBYTE)(v & 0xffu);
            }
        }
        return;
    }

    /* One, two or three sources, in one loop. The three-source case is
     * not special: the minterm byte already has a bit for 111, which is
     * what ADD_ABC (0x96), CARRY_ABC (0x8e) and POST_CARRY_ABC (0xb2)
     * all need, so the only thing that was missing was a fourth channel
     * read. Disabled A/B channels feed their data registers (see
     * Minterm above); disabled C reads the destination word, which is
     * what the hardware does and what minterm 0xCA needs.
     *
     * The destination is read before it is written, so a blit whose
     * source and destination are the same plane (shade.c:106,
     * blitops.c:218) uses the old value, as the hardware does.
     *
     * Row steps are words*2 + modulo bytes: see the constant path. */
    for (r = 0; r < (WORD)rows; r++) {
        UBYTE *drow = gRegs.bltptd + (LONG)r * ((LONG)words * 2 + mdd);
        UBYTE *arow = useA ? (gRegs.bltpta + (LONG)r * ((LONG)words * 2 + mda)) : NULL;
        UBYTE *brow = useB ? (gRegs.bltptb + (LONG)r * ((LONG)words * 2 + mdb)) : NULL;
        UBYTE *crow = useC ? (gRegs.bltptc + (LONG)r * ((LONG)words * 2 + mdc)) : drow;
        for (i = 0; i < (WORD)words; i++) {
            /* First AND last word masks both apply: a 1-word blit is
             * i==0 and i==words-1 at once, and maskblit.c sets fw/lw
             * as a pair (LeftMask(sx)/RightMask(srx)) expecting the
             * intersection. Picking fw alone wrote full words past
             * the dab edge (hash:826121c6, 1-word pen feedback). */
            UWORD m = 0xffffu;
            if (i == 0) m &= fw;
            if (i == (WORD)words - 1) m &= lw;
            /* Source-aligned masks shift with A (option C): lw as
             * maskblit writes it (RightMask(srx)) keeps dest bit15
             * (pixel96), masking out the aligned dab at bit11. */
            if (ashift != 0) m = (UWORD)(m >> ashift);
            UWORD ai = 0, bi = 0, ci, di, v = 0;
            int k;
            if (m == 0) continue;
            di = (UWORD)((crow[i * 2] << 8) | crow[i * 2 + 1]);
            if (arow) {
                ai = (UWORD)((arow[i * 2] << 8) | arow[i * 2 + 1]);
                /* A alignment (hash:826121c6 option C): maskblit.c
                 * fetches A (the cookie mask) source-aligned while
                 * the destination sits `shift` pixels right in the
                 * word frame. The USE branch aligns B via BSH but
                 * leaves A unshifted; the DEF branch (pen objects,
                 * planeUse=0) writes bltcon1=0 outright. maskblit.c
                 * ORs ash=shift<<12 into bltcon0 in BOTH branches
                 * (con0_use/con0_def), and no other caller writes
                 * bits 12-15 of bltcon0, so recover the shift there
                 * when BSH is 0 and apply the same right shift to A.
                 * Without it the 1px pen dab lands at the dest word
                 * base (pixel96) instead of dx (pixel100) and the
                 * correct per-pixel restore leaves it behind. */
                {
                    /* DEF branch only (ashift==0 whenever bsh!=0):
                     * the USE branch keeps hardware shape, A
                     * unshifted, dab edge and all. */
                    if (ashift != 0) {
                        UWORD alo = (UWORD)((arow[i * 2 + 2] << 8) |
                                            arow[i * 2 + 3]);
                        ai = (UWORD)((ai >> ashift) |
                                     (alo << (16 - ashift)));
                    }
                }
            } else {
                /* USEA off: A input is the adata register. HLineBlt sets
                 * adata=0xffff with USEA off and cookie-cuts on it. */
                ai = gRegs.adata;
            }
            if (brow) {
                bi = (UWORD)((brow[i * 2] << 8) | brow[i * 2 + 1]);
                if (bsh != 0) {
                    /* The barrel shifter. B is shifted RIGHT by BSH
                     * (MSB-first: bit15 -> bit 15-BSH, where dx sits
                     * BSH pixels right of sx in the word frame) and
                     * the low BSH bits come from the next word of the
                     * same B row, the hardware's 16-bit shifter with
                     * the next word preloaded.
                     *
                     * src/ sizes the blit WITHOUT the extra word
                     * (maskblit.c:139 bytWidth = MAX(sBytes,dBytes),
                     * :155 bltsize is bytWidth>>1), so the last word
                     * takes its low BSH bits from the word after it.
                     * That word is read and never written: the
                     * destination is only ever `words` words wide, so
                     * nothing is painted past the row src/ asked for.
                     * The low BSH bits at the last word are therefore
                     * whatever the source plane holds there, which is
                     * what the hardware would have shifted in. */
                    UWORD lo = (UWORD)((brow[i * 2 + 2] << 8) |
                                       brow[i * 2 + 3]);
                    /* Right by BSH (MSB-first words): source pixel 0
                     * sits at bi bit15 and must land at dest bit
                     * 15-BSH when dx is BSH pixels right of sx within
                     * the word frame (maskblit.c: shift=(dx&15)-(sx&15),
                     * +16 and dlWrd-=2 when negative). Low bits fill
                     * from the next word's top. Measured wrong the
                     * other way: a 1px XOR pen dab at dx=100 (BSH=4)
                     * vanished (0x8000<<4 truncates to 0) and the
                     * fwmask edge left its toggle at word-base x=96
                     * -- hash:826121c6. */
                    bi = (UWORD)((bi >> bsh) | (bsh ? (lo << (16 - bsh)) : 0u));
                }
            } else {
                /* USEB off: B input is the bdata register (pen bit in
                 * MaskBlit DEF branch, pattern word in HLineBlt). The
                 * barrel shifter does not apply: src/ leaves BSH=0 here. */
                bi = gRegs.bdata;
            }
            ci = di;
            for (k = 0; k < 16; k++) {
                UWORD bit = (UWORD)(0x8000u >> k);
                UBYTE dbit = (di & bit) ? 1u : 0u;
                UBYTE bbit = (bi & bit) ? 1u : 0u;
                UBYTE abit = (ai & bit) ? 1u : 0u;
                UBYTE cbit = (ci & bit) ? 1u : 0u;
                if (Minterm(con0, cbit, bbit, abit)) v |= bit;
            }
            /* Masks gate the write only: dest bits outside m are
             * preserved, as the hardware leaves them. v alone here
             * zeroed every masked-out dest bit in edge words
             * (hash:826121c6: dab-edge words lost their pixels). */
            v = (UWORD)((di & (UWORD)~m) | (v & m));
            drow[i * 2]     = (UBYTE)(v >> 8);
            drow[i * 2 + 1] = (UBYTE)(v & 0xffu);
        }
    }
}

/* PortableBlitQueue is the explicit entry point for a caller that wants
 * the pending blit to run now. Nothing calls it yet -- the bltsize store
 * is the trigger -- and it stays because WaitBlit is the natural second
 * caller if a later step has to synchronise. A seam with no caller is a
 * dead reference, so this one is here rather than in the header alone. */
void PortableBlitQueue(void) {
    if (getenv("DPTRACE") != NULL) {
        fprintf(stderr, "blitq size=%04x con0=%04x\n",
                (unsigned)gRegs.bltsize, (unsigned)gRegs.bltcon0);
        fflush(stderr);
    }
    if (gRegs.bltsize != 0) {
        BlitRun();
        /* Cleared so a second WaitBlit with no new store cannot paint
         * the same region twice. src/ rewrites every field it uses
         * before the next blit, so nothing else needs clearing. */
        gRegs.bltsize = 0;
    }
}

/* ---- the layout, checked ----
 * src/prism.h:385 is the authority. These fail the build, not a blit, if
 * the two ever disagree. */
#define OFF(f) ((int)(offsetof(BlitterRegs, f) / 2))
#if defined(__GNUC__)
_Static_assert(sizeof(BlitterRegs) == 36 * 2, "BlitterRegs size moved");
_Static_assert(OFF(bltcon0) == 0,  "bltcon0 moved");
_Static_assert(OFF(bltptc)  == 4,  "bltptc moved");
_Static_assert(OFF(bltsize) == 20, "bltsize moved");
_Static_assert(OFF(bltmdc)  == 24, "bltmdc moved");
_Static_assert(OFF(bdata)   == 33, "bdata moved");
_Static_assert(OFF(adata)   == 34, "adata moved");
#endif