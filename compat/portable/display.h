#ifndef PORTABLE_DISPLAY_H
#define PORTABLE_DISPLAY_H
/* Portable layer, seam S3: intuition/intuition.h and graphics/display.h.
 * Host implementation in portable/display.c. Amiga names and Amiga
 * struct shapes; the screen is a 1bpp DIB, the window a Win32 window.
 *
 * Struct field order is fixed by the positional initializers in src/
 * (dpinit.c:61 NewScreen, palette.c:340 NewWindow, menu.c:40
 * IntuiText, dispnum.c:73 Image). Do not reorder; see
 * docs/audit/host-stub-headers.md. Host state hangs off incomplete
 * pointers appended after the Amiga field list. */
#include <exec/types.h>
#include "portable/gfx.h"

/* ---- graphics/display.h ---- */
#define HIRES         0x8000
#define LACE          0x0004
#define CUSTOMSCREEN  0x0008
#define WBENCHSCREEN  0x0010

/* ---- intuition/intuition.h: window flags ---- */
#define ACTIVATE       0x0001
#define BORDER         0x0002
#define BACKDROP       0x0004
#define BORDERLESS     0x0001
#define RMBTRAP        0x0001
#define REPORTMOUSE    0x0001
#define WINDOWDRAG     0x0002
#define SIMPLE_REFRESH 0x0000
#define NOCAREREFRESH  0x0000

/* ---- intuition/intuition.h: IDCMP flags ----
 * One namespace serves both IDCMPFlags bits and IntuiMessage.Class:
 * the bit you subscribe with is the Class you receive. Values are the
 * NDK's. The old block here had MOUSEMOVE == MENUVERIFY == 0x0004,
 * so every WM_MOUSEMOVE posted Class 0x0004, DoMessage took
 * `case MENUVERIFY: inMenu = YES`, and CallMouseProc never ran again:
 * tools dead, panel frozen, measured with inMenu sampled in-process.
 * GADGETDOWN/GADGETUP stay in amiga-stubs.h (0x0010/0x0020 here too). */
#define SIZEWINDOW     0x0001
#define REFRESHWINDOW  0x0002
#define MOUSEBUTTONS   0x0004
#define MOUSEMOVE      0x0008
#define GADGETDOWN     0x0010
#define GADGETUP       0x0020
#define REQSET         0x0040
#define MENUPICK       0x0080
#define CLOSEWINDOW    0x0100
#define NEWSIZE        0x0200
#define MENUVERIFY     0x0400
#define INTUITICKS     0x0800
#define ACTIVEWINDOW   0x1000
#define INACTIVEWINDOW 0x2000
#define RAWKEY         0x4000
#define CHANGEWINDOW   0x8000

/* ---- intuition/intuition.h: menu and gadget flags ---- */
#define MENUENABLED    0x0001
#define CHECKED        0x0002
#define ITEMTEXT       0x0001
#define ITEMENABLED    0x0001
#define HIGHCOMP       0x0000
#define HIGHBOX        0x0020
#define COMMSEQ        0x0004
#define MENUNULL       0x0004
#define MENUUP         0x0010
#define MENUDOWN       0x0020

/* ---- the menu code, as src/menu.c packs and unpacks it ----
 * DoMenEvent (src/menu.c:393) receives a code in IntuiMessage.Code and
 * calls ITEMNUM, SUBNUM and MENUNUM on it. Those three are used but
 * never defined anywhere in the drop and have no NDK equivalent
 * (docs/audit/amiga-api-gaps.md, class C), so the definition is here.
 *
 * The packing is fixed by two things in the drop that already agree:
 * SetMenuEnabled in display.c does `menunum >> 5`, and src/menu.c's own
 * comment numbers an item as (menunum << 5) + item. So the item is the
 * low 5 bits and the menu starts at bit 5. The subitem goes above the
 * menu, at bit 10.
 *
 * src/ has 5 menus, at most 8 items each (picMI[8]) and 8 subitems, so
 * 5 bits per field is ample. MENUNULL is 0x0004, which is menu 0 item 4:
 * DoMenEvent compares the whole code against it before decoding, so the
 * value is a sentinel, not a decoded field.
 *
 * BuildMenu packs (menu << 5) | item to match. It used to pack
 * (menu << 8) | item, which decodes under these macros to a menu that
 * does not exist: item 6 of menu 1 became 0x0106, whose MENUNUM is 8. */
#define MENU_BITS 5
#define MENU_ITEM_MASK 0x001f
#define ITEMNUM(code)  ((code) & MENU_ITEM_MASK)
#define MENUNUM(code)  (((code) >> MENU_BITS) & MENU_ITEM_MASK)
#define SUBNUM(code)   ((code) >> (MENU_BITS * 2))

/* The Project menu's Quit item, as src/ numbers it: menu 0, item 7
 * (src/menu.c:125, MIInit(NULL,&itQuit) is the 8th entry in picMI).
 * The close box posts this so src/ takes its own PaneStop path; see
 * WM_CLOSE in display.c. */
#define QUIT_MENU_ITEM 7

#define SELECTDOWN     0x0001
#define SELECTUP       0x0002
#define GADGIMMEDIATE  0x0001
#define RELVERIFY      0x0002
#define GADGIMAGE      0x0004
#define GADGHCOMP      0x0008
#define ENDGADGET      0x0008
#define GADGHNONE      0x0010
#define GADGHIMAGE     0x0020
#define GADGHREL       0x0040
#define GADGADGET      0x0080
#define GADGHBOX       0x0050
#define REQGADGET      0x0000
#define STRGADGET      0x0000
#define PROPGADGET     0x0000
#define BOOLGADGET     0x0020
#define GADGDISABLED   0x0040
#define GRELRIGHT      0x0002
#define GRELBOTTOM     0x0004
#define FREEHORIZ      0x0001
#define FREEVERT       0x0002
#define AUTOKNOB       0x0004
#define AREAOUTLINE    0x0008

struct PortableScreen;
struct PortableWindow;
struct Gadget;
struct Image;
struct TagItem;
struct NewScreen;

struct Layer {
    struct RastPort *rp;
    void *reserved;
};

struct ColorMap {
    UWORD Count;
    UWORD *Table;
    LONG  ColorMapExtra;
};

struct ViewPort {
    struct RastPort *RPort;
    struct ColorMap *ColorMap;
    UWORD Modes;
    UWORD pad;
};

struct Screen {
    UWORD LeftEdge, TopEdge, Width, Height;
    struct ViewPort ViewPort;
    struct Layer *BarLayer;
    struct Window *FirstWindow;
    UWORD MouseX, MouseY;
    UBYTE pad[8];
    struct PortableScreen *portable;
};

struct Window {
    struct Window *NextWindow;
    struct Screen *WScreen;
    struct Layer *RPort;
    struct MsgPort *UserPort;
    WORD LeftEdge, TopEdge, Width, Height;
    WORD MouseX, MouseY;
    UWORD Flags;
    UWORD IDCMPFlags;
    struct Window *Parent;
    struct PortableWindow *portable;
};

/* Field order from the positional initializers in fnreq.c:128,
 * symreq.c:90, makeicon.c:110 and the palette.c CGadInit macro.
 * Every initializer has 15 slots: Next, edges/size, Flags,
 * Activation, GadgetType, GadgetRender, SelectRender, GadgetText,
 * MutualExclude, SpecialInfo, GadgetID, UserPointer. The previous
 * layout omitted SelectRender, shifting GadgetText/MutualExclude/
 * SpecialInfo one slot early: GadgetID (slot 14) still matched by
 * luck, but SpecialInfo read the initializer's MutualExclude 0 and
 * the StringInfo/PropInfo pointer landed in UserPointer --
 * measured: FN chain dump id=12 si=NULL (dialog picked a file,
 * nothing written back, blank load). palette.c:1078 also names
 * SelectRender/UserData in dead comments. MutualExclude is a
 * UWORD bitmask in the NDK (fontinit.c:144 assigns a mask);
 * void* here only because initializers put 0/NULL there. */
struct Gadget {
    struct Gadget *NextGadget;
    WORD LeftEdge, TopEdge, Width, Height;
    UWORD Flags;
    UWORD Activation;
    UWORD GadgetType;
    void *GadgetRender;
    void *SelectRender;
    void *GadgetText;
    void *MutualExclude;
    void *SpecialInfo;
    UWORD GadgetID;
    void *UserPointer;
};

/* palette.c:300 passes a pointer as the 6th element, so ImageData is a
 * pointer here, not the packed SHORT array of the NDK. */
struct Image {
    WORD LeftEdge, TopEdge, Width, Height;
    UWORD pad;
    UWORD *ImageData;
    UBYTE Depth;
    UBYTE pad2;
    UWORD PlanePick;
    UWORD PlaneOnOff;
    struct Image *NextImage;
};

struct NewWindow {
    WORD LeftEdge, TopEdge, Width, Height;
    UBYTE DetailPen, BlockPen;
    UWORD IDCMPFlags;
    UWORD Flags;
    struct Gadget *FirstGadget;
    UBYTE Type;
    struct Image *CheckMark;
    UBYTE *Title;
    struct Screen *Screen;
    struct NewScreen *NewScreen;
    struct TagItem *ExtNewWindow;
};

struct NewScreen {
    WORD LeftEdge, TopEdge, Width, Height;
    UBYTE Depth;
    UBYTE DetailPen, BlockPen;
    UWORD ViewModes;
    UWORD pad;
    UBYTE *DefaultTitle;
    struct Gadget *DefaultGadget;
};

/* Field order fixed by the positional initializers in src/, which pass
 * SEVEN values: menu.c:40 ITInit is {0,1,JAM1,0,1,NOFONT,name,NULL} and
 * symreq.c:49 titleText is {0,1,JAM1,36,3,NOFONT,title,&ordText}. So the
 * 6th value is the string and the 7th is NextText:
 *
 *     FrontPen, BackPen, DrawMode, LeftEdge, TopEdge, Width,
 *     IText, NextText
 *
 * ITextFont is LAST, after NextText, and that position is the whole
 * point. The NDK puts it 6th, before IText, and this header did too: the
 * string then landed on ITextFont and IText was left NULL, so the first
 * strlen(it->IText) in MaxMiLength faulted on the first menu item. No
 * positional initializer in src/ reaches past 7 values, so a field after
 * NextText is invisible to all of them and still there for the seven
 * places that assign it by name (menu.c:433, dpinit2.c:56, fnreq.c:409
 * and four more). */
struct IntuiText {
    UBYTE FrontPen, BackPen;
    UBYTE DrawMode;
    WORD  LeftEdge, TopEdge, Width;
    char  *IText;
    struct IntuiText *NextText;
    void  *ITextFont;
};

struct MenuItem {
    struct MenuItem *NextItem;
    struct Menu *NextMenu;
    UBYTE LeftEdge, TopEdge, Width, Height;
    UWORD Flags;
    void *ItemFill;
    struct IntuiText *SelectFill;
    UBYTE *Command;
    struct MenuItem *SubItem;
    UWORD ItemFillWidth;
    void *MutualExclude;
};

struct Menu {
    struct Menu *NextMenu;
    WORD LeftEdge, TopEdge, Width, Height;
    UWORD Flags;
    UBYTE *MenuName;
    struct MenuItem *FirstItem;
    WORD MenuFillTop;
};

/* ---- the calls src/ makes ---- */
struct Screen *OpenScreen(struct NewScreen *ns);
void  CloseScreen(struct Screen *s);
struct Window *OpenWindow(struct NewWindow *nw);
void  CloseWindow(struct Window *w);
void  MoveWindow(struct Window *w, WORD x, WORD y);
void  SizeWindow(struct Window *w, WORD dx, WORD dy);
void  ShowTitle(struct Screen *s, BOOL showIt);
void  SetMenuStrip(struct Window *w, struct Menu *menu);
void  ClearMenuStrip(struct Window *w);
void  OnMenu(struct Window *w, WORD menunum);
void  OffMenu(struct Window *w, WORD menunum);
void  SetPointer(struct Window *w, UWORD *sprite, WORD height,
                 WORD width, WORD xoffs, WORD yoffs);
void  ClearPointer(struct Window *w);

/* Portable only. Not Amiga names; the seam keeps them out of src/.
 *
 * These are declared here, not in display.c, because step 6a makes
 * amiga-stubs.h include this header and hostcheck does not include
 * windows.h. Win32 types are therefore kept out of this header: the
 * two entry points take and return void *, and display.c casts. */
void  PortablePump(void);
void  PortablePresentAll(void);
BOOL  PortableDone(void);
void  PortableQuit(void);
WORD  PortableMenuPick(void);
void  PortableInit(void *hInstance);
void *PortableHwnd(struct Window *w);
/* Register an Intuition gadget on a window for click synthesis
 * (cuts.c AddGadget forwards here). */
void PortableAddGadget(void *window, void *gadget);

#endif