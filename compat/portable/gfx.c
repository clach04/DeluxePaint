/* Portable layer, seam S2: graphics. Host implementation.
 * A BitMap is a set of bit planes, exactly as on the Amiga: one
 * PLANEPTR per depth, each Rows * BytesPerRow bytes. Blits are
 * per-pixel on the host; speed is not a v1 goal. */
#include "portable/gfx.h"
#include "portable/blitter.h"
#include "portable/display.h"   /* struct Image for DrawImage
                                   (hash:edfc454c); gfx.h stays light */

/* font.h cannot be included here: it needs struct Message complete
 * (amiga-stubs.h), which this file deliberately does not pull in.
 * The three Portable text entry points are declared in font.h for
 * other callers; repeat their prototypes here (no Win32 types). */
void  PortableMove(struct RastPort *rp, WORD x, WORD y);
void  PortableCursor(struct RastPort *rp, WORD *x, WORD *y);
void  PortableText(struct RastPort *rp, const char *str, WORD len);
WORD  PortableTextLength(struct RastPort *rp, const char *str, WORD len);
#include <assert.h>
#include <string.h>

/* ---- construction ---- */

void InitBitMap(struct BitMap *bm, UBYTE depth, WORD width, WORD rows) {
    bm->BytesPerRow = (UWORD)(((width + 15) / 16) * 2);
    bm->Rows        = (UWORD)rows;
    bm->Depth       = depth;
    bm->pad         = 0;
    /* Planes is inline (NDK); zero it so a fresh BitMap reads empty,
     * matching the old AllocMem(MEMF_CLEAR) array. */
    memset(bm->Planes, 0, sizeof(bm->Planes));
    }

/* Each RastPort gets its own AreaInfo, because src/ uses AreaInfo as
 * blitter scratch and not only for polygon fills.
 *
 * HLineBlt (src/blitops.c:63) writes ar->fwmask, ar->bltcon0 and the
 * rest on every horizontal line it draws, where ar is rp->AreaInfo. So a
 * RastPort with a NULL AreaInfo faults on the first line of the first
 * paint, which is what happened: screenRP was InitRastPort'd and given a
 * BitMap but never an AreaInfo, because the only InitArea call in src/ is
 * polyf.c:149, reached when the polygon tool is first used.
 *
 * The storage is a pool, handed out one per InitRastPort and never
 * reclaimed: a RastPort is initialised once and lives as long as the
 * program, and src/ re-InitRastPort's a RastPort only to change its
 * BitMap. A pool that is exhausted reuses slot 0 rather than returning a
 * NULL AreaInfo, because a NULL here is the fault this exists to avoid. */
#define MAX_RASTPORTS 16
#define AREA_WORDS 64
static struct AreaInfo gAreaInfos[MAX_RASTPORTS];
static WORD gAreaBufs[MAX_RASTPORTS][AREA_WORDS * 2];
static UWORD gMinterms[MAX_RASTPORTS][8];
static int gNRastPorts = 0;

void InitRastPort(struct RastPort *rp) {
    int i;
    assert(rp != NULL);
    memset(rp, 0, sizeof(*rp));
    rp->DrawMode = JAM1;
    i = gNRastPorts;
    if (i >= MAX_RASTPORTS) i = 0;
    else gNRastPorts++;
    InitArea(&gAreaInfos[i], gAreaBufs[i], AREA_WORDS);
    rp->AreaInfo = &gAreaInfos[i];
    /* The Amiga's RastPort keeps a minterms array, one byte per plane,
     * and src/ writes it without ever allocating it: SetXorFgPen
     * (prism.c:317, palette.c:687) does rp->minterms[i] for i in
     * 0..BitMap->Depth. Nothing in the drop allocates one, so on the
     * Amiga it was a static the original build carried, the same class
     * of loss as the five Planes arrays in dpinit.c. 8 is the Depth the
     * format table allows (fmtMode/MaxDepth) and the array is never read
     * back by src/, only written, so one per RastPort is enough. */
    rp->minterms = &gMinterms[i][0];
    {
        int p;
        /* Normal fill: copy the source bit. SetXorFgPen overwrites
         * these per plane; SetDrMd (below) restores them. */
        for (p = 0; p < 8; p++) gMinterms[i][p] = REPOP;
    }
    }

/* ---- state ---- */

void SetRast(struct RastPort *rp, WORD color) {
    /* Amiga SetRast fills the whole bitmap with the color (bit p
     * of color into plane p) and sets FgPen. The stub that only
     * recorded the pen left hidbm (backing store) black/garbage
     * while the screen was filled by accident elsewhere, so the
     * first mainRefresh (hidbm -> screen REPOP) wiped the picture
     * - measured: 21 consecutive full-screen hidbm copies after
     * tool use, canvas black, icons ghosted. Fill every plane. */
    struct BitMap *bm = rp->BitMap;
    int p;
    rp->FgPen = color;
    if (bm == NULL) return;
    for (p = 0; p < bm->Depth; p++) {
        if (bm->Planes[p] == NULL) continue;
        memset(bm->Planes[p], ((color >> p) & 1) ? 0xff : 0x00,
               (size_t)bm->BytesPerRow * bm->Rows);
    }
    }

void SetAPen(struct RastPort *rp, WORD pen) { rp->FgPen = pen; }
void SetBPen(struct RastPort *rp, WORD pen) { rp->BgPen = pen; }
void SetDrMd(struct RastPort *rp, UBYTE mode) {
    rp->DrawMode = mode;
    /* On the Amiga, graphics.lib keeps the per-plane minterms in
     * step with the draw mode: SetXorFgPen (prism.c:312,
     * palette.c:682) writes 0x6A/0xAA into rp->minterms for one
     * XOR fill, and every caller follows it with SetDrMd back to
     * JAM1/JAM2 (ctrpan.c:80, palette.c:727, symreq.c:291). src/
     * never resets minterms itself, so this is the reset: normal
     * fill copies the source bit (REPOP) in every plane. COMPLEMENT
     * needs no minterm here; RectFill handles it directly. */
    if (rp->minterms != NULL) {
        int p;
        for (p = 0; p < 8; p++) rp->minterms[p] = REPOP;
    }
    }

void SetAfPt(struct RastPort *rp, UWORD *pattern, WORD size) {
    rp->AreaPtrn = pattern;
    /* AreaPtSz is the pattern height as 2^size rows (src sets 0 for
     * the 1-row solidpat, 3 for checkpat; pgraph.c:127). */
    rp->AreaPtSz = (UWORD)(size < 0 ? 0 : size);
    }

void SetOPen(struct RastPort *rp, UWORD op) { (void)rp; (void)op; }

/* ---- pixels ---- */

/* WritePixel writes the FgPen colour in every plane (bit p = pen>>p
 * & 1), as on the Amiga; ReadPixel assembles the colour back. The old
 * version always SET plane 0 - pen-blind - so TempColWrPix colour
 * writes lit regardless of pen, and RectFill (which delegated here)
 * whitewashed black panel backgrounds (measured: control panel
 * solid white in both formats).
 *
 * Byte-wide mask: 0x80 >> (x & 7). A 16-bit 0x8000 >> (x & 15)
 * truncated with >> 8 loses columns 8..15 of every group. */
void WritePixel(struct RastPort *rp, WORD x, WORD y) {
    struct BitMap *bm = rp->BitMap;
    UBYTE bit;
    int p;
    if (bm == NULL || x < 0 || y < 0 || x >= bm->BytesPerRow * 8 || y >= bm->Rows)
        return;
    bit = (UBYTE)(0x80u >> (x & 7));
    for (p = 0; p < bm->Depth; p++) {
        UBYTE *dst;
        if (bm->Planes[p] == NULL) continue;
        dst = &bm->Planes[p][(ULONG)y * bm->BytesPerRow + (x >> 3)];
        if (rp->DrawMode == COMPLEMENT) {
            /* XOR feedback (TempXOR/PInvertXHair via Move/Draw):
             * toggle every plane bit. Draw() routes here, so
             * ignoring COMPLEMENT made erase redraw pen-white
             * instead of toggling off -- crosshairs accumulated
             * full-screen (measured hash:96cc1ced). RectFill
             * already flips; WritePixel must agree. */
            *dst ^= bit;
        }
        else if ((rp->FgPen >> p) & 1) *dst |= bit;
        else *dst &= (UBYTE)~bit;
    }
    }

WORD ReadPixel(struct RastPort *rp, WORD x, WORD y) {
    struct BitMap *bm = rp->BitMap;
    UBYTE bit;
    WORD colour = 0;
    int p;
    if (bm == NULL || x < 0 || y < 0 || x >= bm->BytesPerRow * 8 || y >= bm->Rows)
        return 0;
    bit = (UBYTE)(0x80u >> (x & 7));
    for (p = 0; p < bm->Depth; p++) {
        if (bm->Planes[p] == NULL) continue;
        if (bm->Planes[p][(ULONG)y * bm->BytesPerRow + (x >> 3)] & bit)
            colour |= (WORD)(1u << p);
    }
    return colour;
    }

/* ---- area fill ---- */

void InitArea(struct AreaInfo *ai, WORD *buf, WORD n) {
    memset(ai, 0, sizeof(*ai));
    ai->VctrTbl = buf;
    ai->VctrPtr = buf;
    ai->FlagTbl = buf + n;
    ai->FlagPtr = buf + n;
    ai->Rows = 0;
    ai->Col = 0;
    ai->Vctrctr = 0;
    }

void AreaMove(struct RastPort *rp, WORD x, WORD y) {
    struct AreaInfo *ai = rp->AreaInfo;
    if (ai == NULL || ai->VctrPtr == NULL) return;
    *ai->VctrPtr++ = x;
    *ai->VctrPtr++ = y;
    ai->Vctrctr++;
    }

void AreaDraw(struct RastPort *rp, WORD x, WORD y) {
    AreaMove(rp, x, y);
    }

void AreaEnd(struct RastPort *rp) {
    struct AreaInfo *ai = rp->AreaInfo;
    if (ai == NULL) return;
    /* v1: the area is recorded but not filled. FillArea in src/fill.c
     * drives the flood fill; recording is enough to keep it from
     * crashing. */
    ai->Vctrctr = 0;
    }

/* ---- rectangles, lines, text ---- */

/* RectFill: pen fill through the RastPort's per-plane minterms.
 * Channel map (C,B,A) = (1, source, dest) - the assignment under
 * which SetXorFgPen's values mean what prism.c:310 says (checked
 * against all four dest/source combinations):
 *   0xCC REPOP   -> source            (normal fill; SetDrMd default)
 *   0xAA NOOP    -> dest              (plane untouched)
 *   0x6A XORMASK -> dest XOR source   (press highlight: flip twice
 *                                      restores, which is why the
 *                                      button icon survives a click)
 * Note this differs from BltBitMap's map below (A=C=dest): both give
 * the same answers for REPOP/OROP/XOROP, but only this one makes
 * 0xAA identity and 0x6A a flip, which is what area fill needs.
 * The old RectFill delegated to WritePixel, which writes FgPen bits
 * unconditionally, so DOWN and UP both painted pen 1 and the icon
 * stayed solid white. Source bit per pixel: the area pattern bit
 * (AreaPtrn row y & (2^AreaPtSz - 1), column x & 15) when a pattern
 * is set, else 1; combined with the pen bits the way the disabled
 * HLineBlt in blitops.c did (pattern word where the FgPen bit is set,
 * inverted pattern where the BgPen bit is set) - i.e. JAM2 paints
 * FgPen/BgPen per pixel, JAM1 paints FgPen where the pattern bit is
 * set and leaves the pixel alone where it is not. COMPLEMENT (set by
 * TempXOR/PInvertBox) ignores pens, pattern and minterms and flips
 * every plane, per prism.c:310. Clipped to the bitmap. */
void RectFill(struct RastPort *rp, WORD x0, WORD y0, WORD x1, WORD y1) {
    struct BitMap *bm = rp->BitMap;
    WORD x, y;
    int p;
    if (bm == NULL) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (WORD)(bm->BytesPerRow * 8)) x1 = (WORD)(bm->BytesPerRow * 8 - 1);
    if (y1 >= (WORD)bm->Rows) y1 = (WORD)(bm->Rows - 1);
    for (y = y0; y <= y1; y++) {
        UWORD patword = 0xffffu;
        int havepat = (rp->AreaPtrn != NULL);
        if (havepat) {
            UWORD rows = (UWORD)(1u << (rp->AreaPtSz & 15u));
            patword = rp->AreaPtrn[y & (WORD)(rows - 1u)];
        }
        for (x = x0; x <= x1; x++) {
            UBYTE bit = (UBYTE)(0x80u >> (x & 7));
            int pbit = havepat ?
                ((patword >> (15 - (x & 15))) & 1u) : 1;
            for (p = 0; p < bm->Depth; p++) {
                UBYTE *dst;
                int src, db;
                UWORD idx;
                if (bm->Planes[p] == NULL) continue;
                dst = &bm->Planes[p][(ULONG)y * bm->BytesPerRow + (x >> 3)];
                db = (*dst & bit) != 0;
                if (rp->DrawMode == COMPLEMENT) {
                    if (db) *dst &= (UBYTE)~bit;
                    else *dst |= bit;
                    continue;
                }
                if (rp->DrawMode == JAM2 && havepat)
                    src = pbit ? ((rp->FgPen >> p) & 1) :
                                 ((rp->BgPen >> p) & 1);
                else if (!pbit)
                    src = db;   /* JAM1 pattern hole: leave alone */
                else
                    src = (rp->FgPen >> p) & 1;
                /* (C,B,A) = (1, source, dest): see header comment. */
                idx = (UWORD)(4u | (src ? 2u : 0u) | (db ? 1u : 0u));
                if (rp->minterms == NULL) {
                    if (src) *dst |= bit; else *dst &= (UBYTE)~bit;
                } else if ((rp->minterms[p] >> idx) & 1u) *dst |= bit;
                else *dst &= (UBYTE)~bit;
            }
        }
    }
    }

/* Move/Text/TextLength forward to font.c, which owns the HFONTs and
 * the per-RastPort cursor/font side tables. Declared in font.h (no
 * Win32 types). The old Move stub wrote TxBaseline = x+y-x-y (i.e. 0)
 * and no cursor was kept at all; nothing in src/ depends on that. */
void Move(struct RastPort *rp, WORD x, WORD y) {
    PortableMove(rp, x, y);
    }

void Text(struct RastPort *rp, const char *str, WORD len) {
    PortableText(rp, str, len);
    }

WORD TextLength(struct RastPort *rp, const char *str, WORD len) {
    return PortableTextLength(rp, str, len);
    }

void Draw(struct RastPort *rp, WORD x, WORD y) {
    /* Amiga Draw lines from the cursor to (x,y) and moves the cursor.
     * The old stub wrote a single pixel, so PLine (geom.c:50, used by
     * the draw tool with usePen==0) left endpoints only: drags showed
     * +1 net bit. Bresenham here; cursor read via PortableCursor. */
    WORD cx, cy;
    int x0, y0, x1, y1, dx, dy, err, sx, sy, e2;
    PortableCursor(rp, &cx, &cy);
    x0 = cx; y0 = cy; x1 = x; y1 = y;
    dx = x1 >= x0 ? x1 - x0 : x0 - x1;
    dy = y1 >= y0 ? y0 - y1 : y1 - y0;
    sx = x0 < x1 ? 1 : -1;
    sy = y0 < y1 ? 1 : -1;
    err = dx + dy;
    for (;;) {
        WritePixel(rp, (WORD)x0, (WORD)y0);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { if (x0 == x1) break; err += dy; x0 += sx; }
        if (e2 <= dx) { if (y0 == y1) break; err += dx; y0 += sy; }
    }
    PortableMove(rp, x, y);
    }

/* Intuition DrawImage (hash:edfc454c). ImageData is Depth planes of
 * WORD rows (row = Width rounded up to 16 bits), MSB-first, planes
 * back to back. PlaneOnOff==0: set bits take FgPen (all planes),
 * clear bits transparent unless JAM2 (then BgPen) -- the prop-knob
 * shape. PlaneOnOff!=0: picked source planes OR into the dest
 * planes named by PlaneOnOff. Palette color chips have no
 * ImageData and never reach here (RefreshGadgets fills pens). */
void DrawImage(struct RastPort *rp, void *image, WORD x, WORD y) {
    struct Image *im = (struct Image *)image;
    struct BitMap *bm;
    WORD rowBytes, i, j;
    int p;
    if (rp == NULL || im == NULL || im->ImageData == NULL ||
        im->Width <= 0 || im->Height <= 0)
        return;
    bm = rp->BitMap;
    if (bm == NULL || bm->Planes[0] == NULL) return;
    rowBytes = (WORD)(((im->Width + 15) / 16) * 2);
    for (j = 0; j < im->Height; j++) {
        WORD py = (WORD)(y + j);
        if (py < 0 || py >= bm->Rows) continue;
        for (i = 0; i < im->Width; i++) {
            WORD px = (WORD)(x + i);
            UBYTE sbit = (UBYTE)(0x80u >> (i & 7));
            UBYTE dbit = (UBYTE)(0x80u >> (px & 7));
            ULONG byteOff = (px >> 3);
            if (px < 0 || px >= bm->BytesPerRow * 8) continue;
            if (im->PlaneOnOff == 0) {
                ULONG off = (ULONG)j * rowBytes + (i >> 3);
                int on = (im->ImageData[off] & sbit) != 0;
                WORD pen;
                if (on) pen = rp->FgPen;
                else if (rp->DrawMode == JAM2) pen = rp->BgPen;
                else continue;
                for (p = 0; p < bm->Depth; p++) {
                    UBYTE *dp = &bm->Planes[p][(ULONG)py * bm->BytesPerRow + byteOff];
                    if (pen & (1 << p)) *dp |= dbit; else *dp &= (UBYTE)~dbit;
                }
            } else {
                int any = 0;
                for (p = 0; p < im->Depth && p < 8; p++) {
                    ULONG off;
                    if (!((im->PlanePick >> p) & 1)) continue;
                    off = (ULONG)p * im->Height * rowBytes +
                          (ULONG)j * rowBytes + (i >> 3);
                    if (im->ImageData[off] & sbit) any = 1;
                }
                for (p = 0; p < bm->Depth && p < 8; p++) {
                    UBYTE *dp;
                    if (!((im->PlaneOnOff >> p) & 1)) continue;
                    dp = &bm->Planes[p][(ULONG)py * bm->BytesPerRow + byteOff];
                    if (any) *dp |= dbit; else *dp &= (UBYTE)~dbit;
                }
            }
        }
    }
}

/* ---- blits ---- */

void BltClear(void *addr, ULONG size, UBYTE flags) {
    /* The size is the Amiga's blit size word pair, not a byte count:
     * (rows << 16) | bytesPerRow, which is what both callers pass
     * (bitmaps.c:101 ClearBitMap, blitops.c:215). Taken as a byte count
     * it is 7077892 for a 640x400 5-plane screen and memset runs off the
     * allocation, which is the SIGSEGV gdb put here. */
    ULONG rows = (size >> 16) & 0xffffu;
    ULONG bpr  = size & 0xffffu;
    (void)flags;
    if (rows == 0 || bpr == 0) return;
    memset(addr, 0, (size_t)(rows * bpr));
    }

void BltTemplate(const void *src, WORD srcX, WORD srcMod,
                 struct RastPort *rp, WORD x, WORD y, WORD w, WORD h) {
    /* A template bit selects the pen: set means FgPen, clear means
     * BgPen. The first version had identical if/else branches, which
     * made BltTemplate a RectFill. The pen is applied here rather than
     * through WritePixel so JAM2 can be honoured without a second pass
     * over the plane. */
    const UBYTE *s = (const UBYTE *)src;
    struct BitMap *bm = rp->BitMap;
    WORD i, j;
    if (bm == NULL || bm->Planes[0] == NULL) return;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            UBYTE sbit = (UBYTE)(0x80u >> ((srcX + i) & 7));
            WORD  px = (WORD)(x + i);
            WORD  py = (WORD)(y + j);
            UBYTE dbit;
            UBYTE *p;
            WORD  on;
            if (px < 0 || py < 0 || px >= bm->BytesPerRow * 8 || py >= bm->Rows)
                continue;
            on = (s[(j * srcMod) + ((srcX + i) >> 3)] & sbit) ? 1 : 0;
            dbit = (UBYTE)(0x80u >> (px & 7));
            p = &bm->Planes[0][(ULONG)py * bm->BytesPerRow + (px >> 3)];
            if (on) {
                *p |= dbit;
                /* JAM2: a set pixel also clears the same bit in the
                 * planes above, so the pixel is FgPen and not a
                 * combination. v1 only has plane 0. */
            } else {
                *p &= (UBYTE)~dbit;
            }
        }
    }

/* BltBitMap with a real minterm. Channel mapping (prism.h op names
 * decode it: REPOP 0xCC is "B", OROP 0xEE is "B+C"): B=source bit,
 * A=C=destination bit. (A=0 degenerates OROP to copy-B; A=B=source
 * fails case src=0,dst=1 - both measured in gfx_test. A=C=dst makes
 * REPOP/OROP/XOROP/ANDOP all decode correctly.)
 * The old version ignored mint and mask and always copied plane 0,
 * which corrupted every OROP accumulate - visible as solid blocks
 * in the control panel at 640x400, where MagBits stretches icons
 * with shifted OROP passes (magbits.c:83).
 * mask here is the Amiga plane mask (0xff/0xffff = all planes).
 *
 * BytesPerRow==0 in the source is honoured as written (MagBits'
 * vertical-stretch trick): row index multiplies by 0, so one source
 * row is emitted h times; the caller advances Planes[] between
 * calls. Destination is read before write per pixel. */
void BltBitMap(struct BitMap *src, WORD sx, WORD sy,
               struct BitMap *dst, WORD dx, WORD dy,
               WORD w, WORD h, UBYTE mint, UWORD mask, void *tmp) {
    WORD i, j;
    int p;
    (void)tmp;
    if (src == NULL || dst == NULL) return;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            WORD tx = (WORD)(dx + i);
            WORD ty = (WORD)(dy + j);
            UBYTE sbit = (UBYTE)(0x80u >> ((sx + i) & 7));
            UBYTE dbit = (UBYTE)(0x80u >> ((dx + i) & 7));
            if (tx < 0 || tx >= (WORD)(dst->BytesPerRow * 8) ||
                ty < 0 || ty >= (WORD)dst->Rows) continue;
            for (p = 0; p < dst->Depth; p++) {
                UBYTE *d;
                UBYTE sb, db;
                UWORD idx;
                /* Amiga plane mask: bit p clear = plane untouched.
                 * Callers pass 0xff/0xffff (all) or 0x01 (plane 0). */
                if (!((mask >> p) & 1u)) continue;
                if (src->Planes[p] == NULL || dst->Planes[p] == NULL) continue;
                d = &dst->Planes[p][(ULONG)ty * dst->BytesPerRow + (tx >> 3)];
                sb = (src->Planes[p][(LONG)(sy + j) * (LONG)src->BytesPerRow +
                                     ((sx + i) >> 3)] & sbit) != 0;
                db = (*d & dbit) != 0;
                idx = (UWORD)((db ? 4u : 0u) | (sb ? 2u : 0u) | (db ? 1u : 0u));
                if ((mint >> idx) & 1u) *d |= dbit;
                else *d &= (UBYTE)~dbit;
            }
        }
    }

void ClipBlit(struct RastPort *src, WORD sx, WORD sy,
              struct RastPort *dst, WORD dx, WORD dy, WORD w, WORD h, UBYTE mint) {
    BltBitMap(src->BitMap, sx, sy, dst->BitMap, dx, dy, w, h, mint, 0xffff, NULL);
    }

/* ---- blitter arbitration: single-threaded host, nothing to own ---- */

/* WaitBlit is where the portable blitter runs. src/ calls it after every
 * blit and before it reuses the registers (blitops.c:62, :92,
 * maskblit.c:106, :155), so running the pending blit here is the same
 * order the hardware gives: the write to bltsize starts it, the next
 * WaitBlit is when it is done. portable/blitter.c owns the queue. */
void WaitBlit(void) { PortableBlitQueue(); }
void OwnBlitter(void) {}
void DisownBlitter(void) {}