/* Portable layer, seam S5: fonts. Host implementation.
 *
 * An Amiga TextFont is a Message plus metrics, and the diskfont.library
 * call opens one by TextAttr. The host does the same with a Win32 font,
 * but the Win32 font is kept behind tf_ToolWindow, which src/ never
 * names, so no Win32 type reaches portable/font.h.
 *
 * v1 opens one face only: the fixed-pitch system font at the requested
 * height. Named faces ("topaz.font" and the rest) are not resolved, so
 * AvailFonts reports exactly one entry and the font menu has one item.
 * That is the same cut as Text staying a no-op in gfx.c: TextLength is
 * still len * 8, and PortableFontHeight exists so step 8 can make both
 * real in one place.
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

/* RastPort has no font field in the Amiga layout, so the current font
 * is a side table keyed by RastPort address. src/ has three RastPorts
 * that ever set a font (screenRP, mainRP, curRP) and a handful of
 * transient ones, so a small table is enough. */
#define MAX_RPFONTS 8
struct RpFontRec { struct RastPort *rp; struct TextFont *font; };
static struct RpFontRec gRpFonts[MAX_RPFONTS];

static void Start(void) {
    if (!gStarted) {
        memset(gFonts, 0, sizeof(gFonts));
        memset(gRpFonts, 0, sizeof(gRpFonts));
        gStarted = TRUE;
    }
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
    /* The Amiga name is "topaz.font"; the host face is whatever the
     * system fixed-pitch font is. The name is not resolved in v1. */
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
    static const char name[] = "topaz.font";
    Start();
    assert(buffer != NULL);
    (void)fontType;
    base = (char *)buffer;
    /* fontinit.c:66 reads the count from the first UWORD and the entries
     * from offset 2, so the layout is fixed. */
    memset(base, 0, (size_t)bufSize);
    avh = (struct AvailFontsHeader *)base;
    avh->afh_NumEntries = 1;
    if (bufSize < (LONG)(2 + sizeof(struct AvailFonts))) return 0;
    af = (struct AvailFonts *)(base + 2);
    af->af_Type = AFF_DISK;
    af->af_Attr.ta_Name = (UBYTE *)name;
    af->af_Attr.ta_YSize = 8;
    af->af_Attr.ta_Style = 0;
    af->af_Attr.ta_Flags = 0;
    return 1;
}

/* ---- portable only ---- */

void PortableSetFont(struct RastPort *rp, struct TextFont *font) {
    int i;
    Start();
    assert(rp != NULL);
    for (i = 0; i < MAX_RPFONTS; i++) {
        if (gRpFonts[i].rp == rp) {
            gRpFonts[i].font = font;
            return;
        }
    }
    for (i = 0; i < MAX_RPFONTS; i++) {
        if (gRpFonts[i].rp == NULL) {
            gRpFonts[i].rp = rp;
            gRpFonts[i].font = font;
            return;
        }
    }
    /* Table full: overwrite the first slot rather than lose the call. */
    gRpFonts[0].font = font;
}

struct TextFont *PortableFontOf(struct RastPort *rp) {
    int i;
    Start();
    for (i = 0; i < MAX_RPFONTS; i++)
        if (gRpFonts[i].rp == rp) return gRpFonts[i].font;
    return NULL;
}

WORD PortableFontHeight(struct RastPort *rp) {
    struct TextFont *tf = PortableFontOf(rp);
    Start();
    if (tf != NULL) return (WORD)tf->tf_YSize;
    /* No font selected: the topaz 8x8 the sources assume. */
    (void)rp;
    return 8;
}