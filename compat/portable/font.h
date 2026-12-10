#ifndef PORTABLE_FONT_H
#define PORTABLE_FONT_H
/* Portable layer, seam S5: libraries/diskfont.h and graphics/text.h.
 * Implemented in portable/font.c. Amiga names and Amiga shapes: a
 * TextFont starts with a Message, a TextAttr is a name plus a height.
 *
 * This header must stay free of Win32 types: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h. The Win32 font
 * hangs off tf_ToolWindow, which src/ never names; font.c casts.
 *
 * struct Message is NOT declared here and must not be: struct TextFont
 * holds one by value, as the NDK does, so this header is included from
 * amiga-stubs.h AFTER the exec structs, not at the top with the other
 * portable headers. portable/input.h can forward-declare because it
 * only ever holds pointers. */
#include <exec/types.h>

/* ---- libraries/diskfont.h ---- */
#define FPF_ROMFONT   0x0001
#define FPF_DISKFONT  0x0002
#define FPF_PROPORTIONAL 0x0100
#define FPF_DESIGNONLY   0x0200

#define AFB_MEMORY 0
#define AFF_MEMORY 1
#define AFB_DISK   1
#define AFF_DISK   2

/* The sources spell the name UBYTE * (prism.c:148, menu.c:28,
 * palette.c:240, fnreq.c:69); the NDK says STRPTR. Same address. */
struct TextAttr {
    UBYTE *ta_Name;
    UWORD  ta_YSize;
    UBYTE  ta_Style;
    UBYTE  ta_Flags;
};

/* Field list and order from the NDK, including the inline Message.
 * src/ names tf_Message, tf_YSize, tf_XSize, tf_Baseline and tf_Flags
 * only, plus the DBGFONT-only tf_Accessors, which v1 does not define
 * (text.c:159 keeps that block out of the build). */
struct TextFont {
    struct Message tf_Message;
    UBYTE *tf_ToolWindow;   /* the host font, as an opaque pointer */
    UWORD  tf_YSize;
    WORD   tf_XSize;
    UWORD  tf_Baseline;
    UWORD  tf_LooseSpacing;
    UWORD  tf_PropFont;
    UWORD  tf_Flags;
    UBYTE  tf_ExtData;
};

/* fontinit.c declares this inside #ifdef junkjunkjunkjunk, so it is
 * never compiled; the NDK field list is the authority.
 * fontinit.c:66 casts tmpRas.RasPtr to this and reads afh_NumEntries,
 * so the count is the first UWORD of the buffer. */
struct AvailFonts {
    UWORD af_Type;
    struct TextAttr af_Attr;
};

struct AvailFontsHeader { UWORD afh_NumEntries; };

/* ---- libraries/diskfont.h ---- */
struct TextFont *OpenDiskFont(struct TextAttr *ta);
struct TextFont *OpenFont(struct TextAttr *ta);
void  CloseFont(struct TextFont *font);
void  RemFont(struct TextFont *font);
LONG  AvailFonts(void *buffer, LONG bufSize, LONG fontType);

/* SetFont is an Amiga call, not a portable one: src/dpinit.c:125 and
 * src/text.c:173 call it, and graphics/text.h declares it. It copies
 * the metrics out of the TextFont onto the RastPort. */
void  SetFont(struct RastPort *rp, struct TextFont *font);

/* Portable only. Not Amiga names; src/ never calls these.
 * PortableSetFont is the portable spelling of SetFont, kept because
 * dos_test.c calls it; both do the same thing.
 *
 * The text rasteriser lives in font.c (it owns the HFONTs) behind
 * these three; gfx.c Text/TextLength/Move forward here. SetFont
 * records the font per RastPort in a side table. A RastPort with no
 * recorded font gets a lazily opened topaz substitute (the Amiga
 * always has a default ROM font), never a silent NULL.
 * PortableFontOf exposes the recorded font for the rasteriser. */
WORD  PortableFontHeight(struct RastPort *rp);
void  PortableSetFont(struct RastPort *rp, struct TextFont *font);
struct TextFont *PortableFontOf(struct RastPort *rp);
void  PortableMove(struct RastPort *rp, WORD x, WORD y);
void  PortableCursor(struct RastPort *rp, WORD *x, WORD *y);
void  PortableText(struct RastPort *rp, const char *str, WORD len);
WORD  PortableTextLength(struct RastPort *rp, const char *str, WORD len);

#endif