#ifndef PORTABLE_GFX_H
#define PORTABLE_GFX_H
/* Portable layer, seam S2: graphics/gfx.h, rastport.h, clip.h, regions.h.
 * Implemented in portable/gfx.c. Amiga names and struct shapes; the
 * blits go into a plain memory surface.
 *
 * Field order in the structs below is fixed by the positional
 * initializers in src/ (see docs/audit/host-stub-headers.md). */
#include <exec/types.h>
#include "portable/mem.h"

typedef UBYTE *PLANEPTR;

/* Planes is INLINE, exactly as the NDK declares it. src/ writes
 * Planes[i] on stack BitMaps before InitBitMap (magbits.c:56
 * tmpBM.Planes[0]=0, ctrpan.c:203/288/324, shade.c:142) and copies
 * whole structs (bitmaps.c:111 setmem sizeof, :131 movmem). A
 * pointer-to-array (the step-8 shape) segfaults on the first such
 * store through stack garbage - measured at 640x400 (NX=NY=2 in
 * MagBits); LORES never reached it because NX=NY=1 returns early. */
struct BitMap {
    UWORD BytesPerRow;
    UWORD Rows;
    UBYTE Depth;
    UBYTE pad;
    PLANEPTR Planes[8];
};

struct AreaInfo {
    WORD  *VctrTbl;
    WORD  *VctrPtr;
    WORD  *FlagTbl;
    WORD  *FlagPtr;
    WORD   Rows;
    WORD   Col;
    UWORD  Vctrctr;
};

struct TmpRas {
    void *RasPtr;
    LONG  Size;
};

struct RastPort {
    struct BitMap  *BitMap;
    WORD            FgPen;
    WORD            BgPen;
    UBYTE           DrawMode;
    UBYTE           pad0;
    UWORD          *AreaPtrn;
    struct AreaInfo *AreaInfo;
    UWORD           AreaPtSz;
    UWORD          *minterms;
    WORD            TxHeight;
    WORD            TxWidth;
    WORD            TxBaseline;
    WORD            AOlPen;
    UWORD           Flags;
    struct TmpRas  *TmpRas;
};

/* Draw modes and pen modes. Values match the Amiga; the portable
 * implementation only distinguishes the ones src/ uses. */
#define JAM1 0
#define JAM2 1
#define COMPLEMENT 2
/* BltBitMap minterms, values from src/prism.h:68-72 (the old REPOP 0
 * here was wrong and only harmless while BltBitMap ignored mint). */
#define REPOP  0xCC   /* B: copy source */
#define NOTOP  0x33
#define XOROP  0x66   /* B xor C */
#define OROP   0xEE   /* B+C */
#define ANDOP  0x88   /* BC */
#define XORMODE 1
#define ORMODE 2
#define ANDMODE 3

void  InitBitMap(struct BitMap *bm, UBYTE depth, WORD width, WORD rows);
void  InitRastPort(struct RastPort *rp);
void  SetRast(struct RastPort *rp, WORD color);
void  SetAPen(struct RastPort *rp, WORD pen);
void  SetBPen(struct RastPort *rp, WORD pen);
void  SetDrMd(struct RastPort *rp, UBYTE mode);
void  SetAfPt(struct RastPort *rp, UWORD *pattern, WORD size);
void  SetOPen(struct RastPort *rp, UWORD op);
void  Move(struct RastPort *rp, WORD x, WORD y);
void  Text(struct RastPort *rp, const char *str, WORD len);
WORD  TextLength(struct RastPort *rp, const char *str, WORD len);
void  RectFill(struct RastPort *rp, WORD x0, WORD y0, WORD x1, WORD y1);
void  Draw(struct RastPort *rp, WORD x, WORD y);
void  DrawImage(struct RastPort *rp, void *image, WORD x, WORD y);
void  WritePixel(struct RastPort *rp, WORD x, WORD y);
WORD  ReadPixel(struct RastPort *rp, WORD x, WORD y);
void  AreaMove(struct RastPort *rp, WORD x, WORD y);
void  AreaDraw(struct RastPort *rp, WORD x, WORD y);
void  AreaEnd(struct RastPort *rp);
void  InitArea(struct AreaInfo *ai, WORD *buf, WORD n);
void  BltClear(void *addr, ULONG size, UBYTE flags);
void  BltTemplate(const void *src, WORD srcX, WORD srcMod,
                  struct RastPort *rp, WORD x, WORD y,
                  WORD w, WORD h);
void  BltBitMap(struct BitMap *src, WORD sx, WORD sy,
                struct BitMap *dst, WORD dx, WORD dy,
                WORD w, WORD h, UBYTE mint, UWORD mask, void *tmp);
void  WaitBlit(void);
void  OwnBlitter(void);
void  DisownBlitter(void);
void  ClipBlit(struct RastPort *src, WORD sx, WORD sy,
               struct RastPort *dst, WORD dx, WORD dy,
               WORD w, WORD h, UBYTE mint);

#endif