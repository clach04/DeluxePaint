/* Portable layer, seam S5: fonts. Host implementation.
 *
 * An Amiga TextFont is a Message plus metrics, and the diskfont.library
 * call opens one by TextAttr. The host does the same with a Win32 font,
 * but the Win32 font is kept behind tf_ToolWindow, which src/ never
 * names, so no Win32 type reaches portable/font.h.
 *
 * v1 opens fixed-pitch system fonts at the requested height.
 * AvailFonts reports two substitute faces (topaz/garnet names) - the
 * count matters: fontinit.c checks a second menu item unconditionally,
 * so a 1-font report segfaults. Named-face resolution beyond the two
 * substitutes, and user-provided fonts, are tracked TODOs. That is the
 * same cut as Text staying a no-op in gfx.c: TextLength is still
 * len * 8, and PortableFontHeight exists so the text step can make
 * both real in one place.
 *
 * A TextFont starts with struct Message, and struct Message is defined
 * in amiga-stubs.h. This file includes amiga-stubs.h for that one
 * definition, the same route portable/input.c uses. The alternative,
 * a second copy of struct Message here, is the latent segfault step 6
 * removed; do not reintroduce it. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <amiga-stubs.h>
#include "portable/mem.h"
#include "portable/gfx.h"
#include "portable/font.h"

/* The font table. src/ keeps a TextFont pointer for as long as it is
 * current, so the TextFont itself is heap allocated and freed by
 * CloseFont. */
#define MAX_FONTS 8
static struct TextFont *gFonts[MAX_FONTS];
static int gNFonts = 0;
static BOOL gStarted = FALSE;

/* The current font lives on the RastPort, not in a side table.
 *
 * The Amiga RastPort has no font pointer either: SetFont copies the
 * metrics out of the TextFont into rp->TxHeight, TxWidth and TxBaseline,
 * and that is all src/ ever reads. text.c:110 GetTextSizeParams reads
 * exactly those three fields, and nothing in src/ dereferences a
 * RastPort font pointer. So a side table keyed by RastPort address was
 * solving a problem the Amiga layout does not have, and it was wrong in
 * the same way: it needed a slot per RastPort, and a RastPort that was
 * never registered silently reported the 8x8 default.
 *
 * PortableFontOf is kept for step 8, which will need the TextFont to
 * draw glyphs, and it is derived from the metrics rather than stored:
 * a RastPort whose TxHeight is 0 has no font, which is the same test
 * the Amiga makes. */
static void Start(void) {
    if (!gStarted) {
        memset(gFonts, 0, sizeof(gFonts));
        gStarted = TRUE;
    }
}

/* ---- built-in 8x8 bitmap font (topaz metrics) ----
 * src opens its fonts at ta_YSize=8 (TXHEIGHT in prism.c/menu.c).
 * A GDI substitute at that size (Courier New) measures 5px advance
 * with ~5px caps - glyphs occupy 60% of the 8px cell and rasterise
 * blobby (measured; legibility, not layout, was the complaint).
 * This table gives exact topaz metrics: advance 8, height 8,
 * baseline 7 (descenders in row 7). Glyphs are original simple
 * 8x8 designs, ASCII 32..126, bit7 = leftmost pixel. A TextFont
 * using it has tf_ToolWindow == NULL (GDI fonts always carry an
 * HFONT there); any other size still goes through GDI. */
static const UBYTE gFont8x8[95][8] = {
/* 0x20 space */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
/* 0x21 ! */ {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00},
/* 0x22 " */ {0x24,0x24,0x24,0x00,0x00,0x00,0x00,0x00},
/* 0x23 # */ {0x48,0x48,0x7E,0x48,0x48,0x7E,0x48,0x00},
/* 0x24 $ */ {0x18,0x3E,0x36,0x1E,0x0C,0x7C,0x18,0x00},
/* 0x25 % */ {0x62,0x64,0x08,0x10,0x20,0x4C,0x8E,0x00},
/* 0x26 & */ {0x1C,0x22,0x22,0x1C,0x2A,0x31,0x00,0x00},
/* 0x27 ' */ {0x10,0x10,0x20,0x00,0x00,0x00,0x00,0x00},
/* 0x28 ( */ {0x08,0x14,0x22,0x22,0x22,0x22,0x14,0x08},
/* 0x29 ) */ {0x20,0x28,0x44,0x44,0x44,0x44,0x28,0x20},
/* 0x2A * */ {0x00,0x49,0x2A,0x3B,0x3B,0x2A,0x49,0x00},
/* 0x2B + */ {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00},
/* 0x2C , */ {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x20},
/* 0x2D - */ {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00},
/* 0x2E . */ {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00},
/* 0x2F / */ {0x02,0x04,0x04,0x08,0x10,0x20,0x40,0x40},
/* 0x30 0 */ {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00},
/* 0x31 1 */ {0x18,0x38,0x18,0x18,0x18,0x18,0x3C,0x00},
/* 0x32 2 */ {0x3C,0x66,0x06,0x0C,0x18,0x30,0x7E,0x00},
/* 0x33 3 */ {0x3C,0x66,0x06,0x3C,0x06,0x66,0x3C,0x00},
/* 0x34 4 */ {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00},
/* 0x35 5 */ {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00},
/* 0x36 6 */ {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00},
/* 0x37 7 */ {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00},
/* 0x38 8 */ {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00},
/* 0x39 9 */ {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00},
/* 0x3A : */ {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00},
/* 0x3B ; */ {0x00,0x18,0x18,0x00,0x18,0x18,0x20,0x00},
/* 0x3C < */ {0x08,0x14,0x22,0x41,0x22,0x14,0x08,0x00},
/* 0x3D = */ {0x00,0x7E,0x00,0x7E,0x00,0x00,0x00,0x00},
/* 0x3E > */ {0x20,0x28,0x44,0x82,0x44,0x28,0x20,0x00},
/* 0x3F ? */ {0x3C,0x66,0x06,0x0C,0x18,0x00,0x18,0x00},
/* 0x40 @ */ {0x3C,0x66,0x6E,0x72,0x7E,0x60,0x3C,0x00},
/* 0x41 A */ {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00},
/* 0x42 B */ {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00},
/* 0x43 C */ {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00},
/* 0x44 D */ {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00},
/* 0x45 E */ {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00},
/* 0x46 F */ {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00},
/* 0x47 G */ {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00},
/* 0x48 H */ {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00},
/* 0x49 I */ {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00},
/* 0x4A J */ {0x3E,0x06,0x06,0x06,0x06,0x66,0x3C,0x00},
/* 0x4B K */ {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00},
/* 0x4C L */ {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00},
/* 0x4D M */ {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00},
/* 0x4E N */ {0x66,0x76,0x7E,0x7A,0x66,0x66,0x66,0x00},
/* 0x4F O */ {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00},
/* 0x50 P */ {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00},
/* 0x51 Q */ {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x3E,0x02},
/* 0x52 R */ {0x7C,0x66,0x66,0x7C,0x78,0x6C,0x66,0x00},
/* 0x53 S */ {0x3E,0x6C,0x60,0x3C,0x06,0x66,0x3E,0x00},
/* 0x54 T */ {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00},
/* 0x55 U */ {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00},
/* 0x56 V */ {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00},
/* 0x57 W */ {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
/* 0x58 X */ {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00},
/* 0x59 Y */ {0x66,0x66,0x3C,0x18,0x18,0x18,0x18,0x00},
/* 0x5A Z */ {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00},
/* 0x5B [ */ {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00},
/* 0x5C \ */ {0x40,0x40,0x20,0x10,0x08,0x04,0x04,0x02},
/* 0x5D ] */ {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00},
/* 0x5E ^ */ {0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00},
/* 0x5F _ */ {0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00},
/* 0x60 ` */ {0x10,0x10,0x08,0x00,0x00,0x00,0x00,0x00},
/* 0x61 a */ {0x00,0x00,0x3C,0x06,0x3E,0x66,0x3F,0x00},
/* 0x62 b */ {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00},
/* 0x63 c */ {0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00},
/* 0x64 d */ {0x06,0x06,0x3E,0x66,0x66,0x66,0x3F,0x00},
/* 0x65 e */ {0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00},
/* 0x66 f */ {0x1C,0x30,0x7E,0x30,0x30,0x30,0x30,0x00},
/* 0x67 g */ {0x00,0x00,0x3F,0x66,0x66,0x3F,0x06,0x3C},
/* 0x68 h */ {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00},
/* 0x69 i */ {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00},
/* 0x6A j */ {0x0C,0x00,0x1C,0x0C,0x0C,0x4C,0x4C,0x38},
/* 0x6B k */ {0x60,0x60,0x6C,0x78,0x70,0x78,0x6C,0x00},
/* 0x6C l */ {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00},
/* 0x6D m */ {0x00,0x00,0x6B,0x7F,0x7F,0x63,0x63,0x00},
/* 0x6E n */ {0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00},
/* 0x6F o */ {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00},
/* 0x70 p */ {0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60},
/* 0x71 q */ {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06},
/* 0x72 r */ {0x00,0x00,0x7C,0x66,0x60,0x60,0x60,0x00},
/* 0x73 s */ {0x00,0x00,0x3E,0x60,0x3C,0x06,0x7E,0x00},
/* 0x74 t */ {0x30,0x30,0x7E,0x30,0x30,0x36,0x1C,0x00},
/* 0x75 u */ {0x00,0x00,0x66,0x66,0x66,0x66,0x3F,0x00},
/* 0x76 v */ {0x00,0x00,0x66,0x66,0x66,0x66,0x3C,0x18},
/* 0x77 w */ {0x00,0x00,0x63,0x63,0x63,0x7F,0x77,0x63},
/* 0x78 x */ {0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00},
/* 0x79 y */ {0x00,0x00,0x66,0x66,0x66,0x3F,0x06,0x3C},
/* 0x7A z */ {0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00},
/* 0x7B { */ {0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00},
/* 0x7C | */ {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00},
/* 0x7D } */ {0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00},
/* 0x7E ~ */ {0x00,0x00,0x00,0x31,0x4C,0x00,0x00,0x00},
/* 0x7F DEL (missing-glyph box) */ {0x7E,0x42,0x42,0x42,0x42,0x42,0x7E,0x00},
};

static BOOL IsBitmapFont(struct TextFont *tf) {
    return tf != NULL && tf->tf_ToolWindow == NULL;
}

/* ---- the host font ---- */

/* Metrics come from a memory DC with the candidate font selected into
 * it: GetTextMetrics and GetTextExtentPoint32 take an HDC, not an
 * HFONT. The DC is screen-compatible and is created per OpenFont, which
 * happens once per font, not per glyph. */
static HFONT MakeHFont(const struct TextAttr *ta, HDC *phdc) {
    LOGFONT lf;
    HFONT h;
    HDC dc;
    assert(ta != NULL);
    memset(&lf, 0, sizeof(lf));
    /* A negative height means "character height" to CreateFontIndirect,
     * which is what ta_YSize is. */
    lf.lfHeight = -(LONG)ta->ta_YSize;
    lf.lfWidth  = 0;
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    /* The Amiga name is "topaz.font" or (second entry) "garnet.font";
     * the host faces are system fixed-pitch fonts. Resolution is by
     * name prefix only in v1: user-supplied faces and real Amiga font
     * loading are a tracked TODO, not this cut. Anything unknown falls
     * back to Courier New rather than failing the open. */
    if (ta->ta_Name != NULL && strncmp((const char *)ta->ta_Name, "garnet", 6) == 0)
        strcpy(lf.lfFaceName, "Consolas");
    else
        strcpy(lf.lfFaceName, "Courier New");
    h = CreateFontIndirect(&lf);
    if (h == NULL) return NULL;
    dc = GetDC(NULL);
    if (dc == NULL) { DeleteObject(h); return NULL; }
    *phdc = dc;
    return h;
}

static void FillMetrics(struct TextFont *tf, HDC dc) {
    HFONT h = (HFONT)tf->tf_ToolWindow;
    TEXTMETRIC tm;
    SIZE sz;
    HFONT old;
    memset(&tm, 0, sizeof(tm));
    old = (HFONT)SelectObject(dc, h);
    GetTextMetrics(dc, &tm);
    tf->tf_YSize    = (UWORD)tm.tmHeight;
    tf->tf_XSize    = (WORD)tm.tmMaxCharWidth;
    tf->tf_Baseline = (UWORD)tm.tmAscent;
    tf->tf_LooseSpacing = 0;
    tf->tf_PropFont = 0;
    /* ROMFONT: the host font is not a diskfont.library font, so
     * MyCloseFont in src/prism.c:155 must not call RemFont. */
    tf->tf_Flags = FPF_ROMFONT;
    tf->tf_ExtData = 0;
    if (GetTextExtentPoint32(dc, "M", 1, &sz)) {
        /* keep the extent call exercised; tf_XSize is the metric */
        (void)sz;
    }
    SelectObject(dc, old);
}

/* ---- the calls src/ makes ---- */

struct TextFont *OpenFont(struct TextAttr *ta) {
    struct TextFont *tf;
    HFONT h;
    HDC dc = NULL;
    Start();
    if (ta == NULL) { assert(ta != NULL); return NULL; }
    /* YSize 8 is src's topaz size (TXHEIGHT): serve the built-in
     * 8x8 bitmap font with exact topaz metrics. No HFONT (NULL
     * tf_ToolWindow is the marker IsBitmapFont tests). */
    if (ta->ta_YSize == 8) {
        tf = (struct TextFont *)AllocMem(sizeof(*tf), MEMF_CLEAR);
        if (tf == NULL) return NULL;
        tf->tf_ToolWindow = NULL;
        tf->tf_YSize = 8;
        tf->tf_XSize = 8;
        tf->tf_Baseline = 7;
        tf->tf_Flags = FPF_ROMFONT;
        if (gNFonts < MAX_FONTS) gFonts[gNFonts++] = tf;
        return tf;
    }
    h = MakeHFont(ta, &dc);
    if (h == NULL) return NULL;
    tf = (struct TextFont *)AllocMem(sizeof(*tf), MEMF_CLEAR);
    if (tf == NULL) { DeleteObject(h); ReleaseDC(NULL, dc); return NULL; }
    tf->tf_ToolWindow = (UBYTE *)h;
    FillMetrics(tf, dc);
    ReleaseDC(NULL, dc);
    if (gNFonts < MAX_FONTS) gFonts[gNFonts++] = tf;
    return tf;
}

struct TextFont *OpenDiskFont(struct TextAttr *ta) {
    /* v1: one face, so the disk font and the ROM font are the same. */
    return OpenFont(ta);
}

void CloseFont(struct TextFont *font) {
    int i;
    Start();
    if (font == NULL) return;
    if (font->tf_ToolWindow != NULL)
        DeleteObject((HFONT)font->tf_ToolWindow);
    for (i = 0; i < gNFonts; i++)
        if (gFonts[i] == font) gFonts[i] = NULL;
    FreeMem(font, sizeof(*font));
}

void RemFont(struct TextFont *font) {
    /* The host font is not in a diskfont list, so there is nothing to
     * unlink. src/prism.c only calls this when tf_Flags says DISKFONT,
     * which v1 never sets. */
    (void)font;
}

LONG AvailFonts(void *buffer, LONG bufSize, LONG fontType) {
    struct AvailFontsHeader *avh;
    struct AvailFonts *af;
    char *base;
    /* Two substitute faces, named for the two Amiga ROM fonts. The
     * count is not vanity: src/fontinit.c InitFontMenu checks the
     * SECOND item (FirstItem->NextItem->Flags |= CHECKED) with no NULL
     * test, so a 1-font report segfaults (measured, id 96). Faces are
     * system substitutes - a real user-font source is a tracked TODO. */
    static const char name0[] = "topaz.font";
    static const char name1[] = "garnet.font";
    Start();
    assert(buffer != NULL);
    (void)fontType;
    base = (char *)buffer;
    /* fontinit.c:66 reads the count from the first UWORD and the entries
     * from offset 2, so the layout is fixed. */
    memset(base, 0, (size_t)bufSize);
    avh = (struct AvailFontsHeader *)base;
    avh->afh_NumEntries = 2;
    if (bufSize < (LONG)(2 + 2 * sizeof(struct AvailFonts))) {
        avh->afh_NumEntries = 1;
        if (bufSize < (LONG)(2 + sizeof(struct AvailFonts))) return 0;
    }
    af = (struct AvailFonts *)(base + 2);
    af->af_Type = AFF_DISK;
    af->af_Attr.ta_Name = (UBYTE *)name0;
    af->af_Attr.ta_YSize = 8;
    if (avh->afh_NumEntries == 2) {
        af[1].af_Type = AFF_DISK;
        af[1].af_Attr.ta_Name = (UBYTE *)name1;
        af[1].af_Attr.ta_YSize = 8;
    }
    af->af_Attr.ta_Style = 0;
    af->af_Attr.ta_Flags = 0;
    if (avh->afh_NumEntries == 2) {
        af[1].af_Attr.ta_Style = 0;
        af[1].af_Attr.ta_Flags = 0;
        return 2;
    }
    return 1;
}

/* ---- portable only ---- */

/* Per-RastPort cursor + font side table. Defined here, above SetFont,
 * because SetFont records into it. The full rationale is with the
 * rasteriser below. */
struct TextSlot {
    struct RastPort *rp;
    struct TextFont *font;
    WORD x, y;   /* cursor; y is the baseline */
};
static struct TextSlot *FontSlot(struct RastPort *rp);

/* SetFont is an Amiga call, not a portable one: src/dpinit.c:125 and
 * src/text.c:173 both call it, and it is declared in
 * graphics/text.h. It copies the metrics out of the TextFont onto the
 * RastPort, which is the whole of what the Amiga SetFont does and the
 * whole of what src/ reads back. */
void SetFont(struct RastPort *rp, struct TextFont *font) {
    Start();
    assert(rp != NULL);
    if (font == NULL) {
        /* The Amiga would fault. v1 has one font and it is never NULL
         * when src/ gets here, so this is a guard, not a fallback: the
         * RastPort keeps whatever metrics it had rather than being
         * zeroed into an unreadable state. */
        return;
    }
    rp->TxHeight   = (WORD)font->tf_YSize;
    rp->TxWidth    = font->tf_XSize;
    rp->TxBaseline = (WORD)font->tf_Baseline;
    FontSlot(rp)->font = font;
}

/* ---- text cursor + rasteriser ----
 * The Amiga RastPort cursor (cp_x/cp_y) and font pointer have no
 * fields in the portable RastPort (field order is fixed by src/
 * initializers), so both live in a side table keyed by RastPort,
 * like gfx.c's AreaInfo pool. gfx.c Text/TextLength/Move forward
 * here because this file owns the HFONTs; Win32 types stay out of
 * gfx.c and the headers.
 *
 * Rasterising: TextOutA into a 1bpp memory DC (white on black, so a
 * set bit is glyph coverage), read back with GetDIBits, then merged
 * into the Amiga planes honouring DrawMode:
 *   JAM1       glyph bits take pen bits, other bits untouched
 *   JAM2       glyph bits take FgPen bits, other bits take BgPen bits
 *   COMPLEMENT glyph bits inverted in every plane
 * Pen bit for plane p is (pen >> p) & 1, as HLineBlt's solid path.
 * Cursor y is the BASELINE, as on the Amiga: the mask row for glyph
 * row r lands at cursorY - tmAscent + r.
 *
 * TextLength is the GDI extent of the exact string, and Text
 * advances the cursor by that same extent, so the two agree by
 * construction. Measured substitutes at YSize 8: Courier New
 * (topaz) advance 5px/char avg, height 8, ascent 6; Consolas
 * (garnet) height 9, ascent 7. src layout that assumed len*8 gets
 * real (smaller) widths; Move-placed text (CopyWNotice) still fits
 * its box. */

#define MAX_TEXT_RPS 16
static struct TextSlot gTextSlots[MAX_TEXT_RPS];
static struct TextFont *gDefaultFont = NULL;

static struct TextSlot *FontSlot(struct RastPort *rp) {
    int i;
    struct TextSlot *freeSlot = NULL;
    assert(rp != NULL);
    for (i = 0; i < MAX_TEXT_RPS; i++) {
        if (gTextSlots[i].rp == rp) return &gTextSlots[i];
        if (freeSlot == NULL && gTextSlots[i].rp == NULL) freeSlot = &gTextSlots[i];
    }
    assert(freeSlot != NULL && "text slot table full");
    freeSlot->rp = rp;
    freeSlot->font = NULL;
    freeSlot->x = 0;
    freeSlot->y = 0;
    return freeSlot;
}

static struct TextFont *DefaultFont(void) {
    struct TextAttr ta;
    if (gDefaultFont != NULL) return gDefaultFont;
    memset(&ta, 0, sizeof(ta));
    ta.ta_Name = (UBYTE *)"topaz.font";
    ta.ta_YSize = 8;
    gDefaultFont = OpenFont(&ta);
    assert(gDefaultFont != NULL && "default substitute font failed to open");
    return gDefaultFont;
}

struct TextFont *PortableFontOf(struct RastPort *rp) {
    struct TextSlot *s;
    Start();
    assert(rp != NULL);
    s = FontSlot(rp);
    if (s->font != NULL) return s->font;
    s->font = DefaultFont();
    /* Adopt the default's metrics so TxHeight/Width/Baseline src/
     * reads are real, as after a SetFont. */
    rp->TxHeight   = (WORD)s->font->tf_YSize;
    rp->TxWidth    = s->font->tf_XSize;
    rp->TxBaseline = (WORD)s->font->tf_Baseline;
    return s->font;
}

void PortableMove(struct RastPort *rp, WORD x, WORD y) {
    struct TextSlot *s;
    Start();
    assert(rp != NULL);
    s = FontSlot(rp);
    s->x = x;
    s->y = y;
}

void PortableCursor(struct RastPort *rp, WORD *x, WORD *y) {
    struct TextSlot *s;
    Start();
    assert(rp != NULL && x != NULL && y != NULL);
    s = FontSlot(rp);
    *x = s->x;
    *y = s->y;
}

WORD PortableTextLength(struct RastPort *rp, const char *str, WORD len) {
    struct TextFont *tf;
    HDC dc;
    HFONT h, old;
    SIZE sz;
    Start();
    assert(rp != NULL);
    if (str == NULL || len == 0) return 0;
    tf = PortableFontOf(rp);
    /* Built-in 8x8: fixed advance, exact and GDI-free. */
    if (IsBitmapFont(tf)) return (WORD)(len * 8);
    h = (HFONT)tf->tf_ToolWindow;
    assert(h != NULL);
    dc = GetDC(NULL);
    assert(dc != NULL);
    old = (HFONT)SelectObject(dc, h);
    if (!GetTextExtentPoint32A(dc, str, len, &sz)) sz.cx = (LONG)len * 8;
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    return (WORD)sz.cx;
}

void PortableText(struct RastPort *rp, const char *str, WORD len) {
    struct TextSlot *s;
    struct TextFont *tf;
    struct BitMap *bm;
    HDC dc, mem;
    HFONT h, oldh;
    HBITMAP hb, oldb;
    TEXTMETRIC tm;
    SIZE sz;
    UBYTE *mask;
    ULONG stride;
    WORD adv;
    int r, c, p;
    int bw, bh;   /* padded mask size; see below */
    Start();
    assert(rp != NULL);
    if (str == NULL || len == 0) return;
    s = FontSlot(rp);
    tf = PortableFontOf(rp);
    adv = PortableTextLength(rp, str, len);
    bm = rp->BitMap;
    if (bm == NULL || bm->Planes[0] == NULL) {
        s->x = (WORD)(s->x + adv);
        return;
    }
    /* Built-in 8x8 path: glyph rows from the table, advance 8,
     * baseline at row 7 (ty = cursorY - 7 + r). Same JAM merge as
     * the GDI path below. Out-of-range chars use the box glyph. */
    if (IsBitmapFont(tf)) {
        int ci;
        for (ci = 0; ci < len; ci++) {
            unsigned char ch = (unsigned char)str[ci];
            const UBYTE *g = (ch >= 32 && ch <= 126)
                ? gFont8x8[ch - 32] : gFont8x8[94];
            for (r = 0; r < 8; r++) {
                WORD ty = (WORD)(s->y - 7 + r);
                UBYTE grow = g[r];
                if (ty < 0 || ty >= (WORD)bm->Rows) continue;
                for (c = 0; c < 8; c++) {
                    WORD tx = (WORD)(s->x + ci * 8 + c);
                    int glyph;
                    if (tx < 0 || tx >= (WORD)(bm->BytesPerRow * 8)) continue;
                    glyph = (grow & (UBYTE)(0x80u >> c)) != 0;
                    for (p = 0; p < bm->Depth; p++) {
                        UBYTE *plane = bm->Planes[p];
                        UBYTE *dst;
                        UBYTE bit;
                        int fgbit, bgbit;
                        if (plane == NULL) continue;
                        dst = &plane[(ULONG)ty * bm->BytesPerRow + (tx >> 3)];
                        bit = (UBYTE)(0x80u >> (tx & 7));
                        fgbit = (rp->FgPen >> p) & 1;
                        bgbit = (rp->BgPen >> p) & 1;
                        if (rp->DrawMode == JAM2) {
                            if (glyph ? fgbit : bgbit) *dst |= bit;
                            else *dst &= (UBYTE)~bit;
                        } else if (rp->DrawMode == COMPLEMENT) {
                            if (glyph) *dst ^= bit;
                        } else {   /* JAM1 */
                            if (glyph) {
                                if (fgbit) *dst |= bit;
                                else *dst &= (UBYTE)~bit;
                            }
                        }
                    }
                }
            }
        }
        s->x = (WORD)(s->x + adv);
        return;
    }
    h = (HFONT)tf->tf_ToolWindow;
    assert(h != NULL);
    dc = GetDC(NULL);
    assert(dc != NULL);
    oldh = (HFONT)SelectObject(dc, h);
    GetTextMetrics(dc, &tm);
    if (!GetTextExtentPoint32A(dc, str, len, &sz)) sz.cx = adv;
    SelectObject(dc, oldh);
    if (sz.cx <= 0 || tm.tmHeight <= 0) { ReleaseDC(NULL, dc); s->x = (WORD)(s->x + adv); return; }

    mem = CreateCompatibleDC(dc);
    assert(mem != NULL);
    /* Pad the mask bitmap on every side and draw inside it. Measured
     * on this host: TextOut into a bitmap exactly extent-by-height
     * keeps only the top glyph row (standalone GDI probe, same
     * result); padding by the font height draws the full glyph. */
    bw = (int)sz.cx + 2 * (int)tm.tmHeight;
    bh = 3 * (int)tm.tmHeight;
    hb = CreateBitmap(bw, bh, 1, 1, NULL);
    assert(hb != NULL);
    oldb = (HBITMAP)SelectObject(mem, hb);
    oldh = (HFONT)SelectObject(mem, h);
    SetTextColor(mem, RGB(255,255,255));
    SetBkColor(mem, RGB(0,0,0));
    SetBkMode(mem, OPAQUE);
    /* TA_BASELINE is load-bearing: default TA_TOP puts the glyphs
     * tmHeight-ish pixels off (measured bufrows shift by 4-6px).
     * With it, TextOut's y is the baseline and glyph row r of the
     * tmHeight box sits at bitmap y = pad + r. */
    SetTextAlign(mem, TA_LEFT | TA_BASELINE);
    TextOutA(mem, (int)tm.tmHeight, (int)tm.tmHeight + (int)tm.tmAscent, str, len);
    SelectObject(mem, oldh);

    /* GetBitmapBits, not GetDIBits: a 1bpp DIB needs a 2-entry colour
     * table in the BITMAPINFO, and a header-only struct let GDI write
     * past it (measured: only the first mask row survived). DDB bits
     * are bottom-up with WORD-aligned rows, so glyph row r (from top)
     * is mask row (bh-1-(tmHeight+r)). */
    stride = (ULONG)(((bw + 15) / 16) * 2);
    mask = (UBYTE *)AllocMem(stride * (ULONG)bh, MEMF_CLEAR);
    assert(mask != NULL);
    if (GetBitmapBits(hb, stride * (ULONG)bh, mask) != 0) {
        for (r = 0; r < (int)tm.tmHeight; r++) {
            WORD ty = (WORD)(s->y - tm.tmAscent + r);
            UBYTE *mrow = mask + (ULONG)(bh - 1 - ((int)tm.tmHeight + r)) * stride;
            if (ty < 0 || ty >= (WORD)bm->Rows) continue;
            for (c = 0; c < (int)sz.cx; c++) {
                WORD tx = (WORD)(s->x + c);
                int glyph;
                int mc = c + (int)tm.tmHeight;   /* padded mask column */
                if (tx < 0 || tx >= (WORD)(bm->BytesPerRow * 8)) continue;
                glyph = (mrow[(ULONG)(mc >> 3)] &
                         (UBYTE)(0x80u >> (mc & 7))) != 0;
                for (p = 0; p < bm->Depth; p++) {
                    UBYTE *plane = bm->Planes[p];
                    UBYTE *dst;
                    UBYTE bit;
                    int fgbit, bgbit;
                    if (plane == NULL) continue;
                    dst = &plane[(ULONG)ty * bm->BytesPerRow + (tx >> 3)];
                    bit = (UBYTE)(0x80u >> (tx & 7));
                    fgbit = (rp->FgPen >> p) & 1;
                    bgbit = (rp->BgPen >> p) & 1;
                    if (rp->DrawMode == JAM2) {
                        if (glyph ? fgbit : bgbit) *dst |= bit;
                        else *dst &= (UBYTE)~bit;
                    } else if (rp->DrawMode == COMPLEMENT) {
                        if (glyph) *dst ^= bit;
                    } else {   /* JAM1 */
                        if (glyph) {
                            if (fgbit) *dst |= bit;
                            else *dst &= (UBYTE)~bit;
                        }
                    }
                }
            }
        }
    }
    FreeMem(mask, stride * (ULONG)bh);
    SelectObject(mem, oldb);
    DeleteObject(hb);
    DeleteDC(mem);
    ReleaseDC(NULL, dc);
    s->x = (WORD)(s->x + adv);
}

void PortableSetFont(struct RastPort *rp, struct TextFont *font) {
    SetFont(rp, font);
}

WORD PortableFontHeight(struct RastPort *rp) {
    Start();
    assert(rp != NULL);
    /* The metrics on the RastPort are the truth, because SetFont put
     * them there. No font selected means TxHeight is 0, and the
     * sources assume topaz 8x8 in that case. */
    if (rp->TxHeight > 0) return (WORD)rp->TxHeight;
    return 8;
}