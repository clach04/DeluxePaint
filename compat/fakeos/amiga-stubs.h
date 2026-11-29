#ifndef AMIGA_STUBS_H
#define AMIGA_STUBS_H
/* Host-side stand-in for the Amiga NDK headers, force-included by
 * `make hostcheck`. Declares only what src/ actually touches, shaped
 * from the call sites, not from the NDK. Struct layouts are
 * approximations sized to the field list in docs/audit/host-stub-headers.md.
 * Do not use for code generation. */

#include <exec/types.h>

#ifndef NULL
#define NULL 0
#endif
#ifndef VOID
#define VOID void
#endif
/* MAXBODY is not defined anywhere in the source drop nor in any Amiga
 * header. palette.c:890 says 16 bits -> 0..0xFFFF, so 0xffff. */
#ifndef MAXBODY
#define MAXBODY 0xffff
#endif
#define NT_MSGPORT 0
#define NT_INTERRUPT 1
#define MENUVERIFY 0x0004
#define MENUPICK 0x0008
#define PROPGADGET 0x0000
#define SIMPLE_REFRESH 0x0000
#define NOCAREREFRESH 0x0000
#define REPORTMOUSE 0x0001
#define WINDOWDRAG 0x0002
#define TOPAZ_SIXTY 8
#define PRD_DUMPRPORT 1
#define AFF_DISK 0
#define COMMSEQ 0
#define ACTIVATE 0x0001
#define BORDER 0x0002
#define BACKDROP 0x0004

struct Custom { UWORD pad[8]; UWORD potinp; UBYTE dummy[64]; };
struct CIA { UBYTE ciapra; UBYTE dummy[3]; };

/* ---- exec/memory.h ---- */
#define MEMF_PUBLIC 0x0001
#define MEMF_CHIP   0x0002
#define MEMF_CLEAR  0x0004
#define MEMF_ANY    0x0000

typedef UBYTE *PLANEPTR;

/* ---- exec/nodes.h ---- */
struct Node {
    struct Node *ln_Succ;
    struct Node *ln_Pred;
    UBYTE        ln_Type;
    BYTE         ln_Pri;
    char        *ln_Name;
};

/* ---- graphics/rastport.h ---- */
struct BitMap {
    UWORD BytesPerRow;
    UWORD Rows;
    UBYTE Depth;
    UBYTE pad;
    PLANEPTR *Planes;
};

struct AreaInfo {
    WORD   *VctrTbl;
    WORD   *VctrPtr;
    WORD   *FlagTbl;
    WORD   *FlagPtr;
    WORD    Rows;
    WORD    Col;
    UWORD   Vctrctr;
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

/* ---- graphics/gfx.h ---- */
#define JAM1 0
#define JAM2 1
#define COMPLEMENT 2
#define REPOP 0
#define XORMODE 1
#define ORMODE 2
#define ANDMODE 3

/* ---- graphics/view.h ---- */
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

/* ---- graphics/display.h ---- */
#define HIRES 0x8000
#define LACE  0x0004
#define CUSTOMSCREEN 0x0008
#define WBENCHSCREEN 0x0010

/* ---- graphics/regions.h (Border) ---- */
/* fnreq.c:101 takes the address of reqpts in a static initializer, so
 * XY must be a plain pointer, not an array. */
struct Border {
    WORD LeftEdge, TopEdge;
    WORD LeftPick, RightPick;
    UBYTE DrawMode;
    WORD Count;
    WORD *XY;
    struct Border *NextBorder;
};

/* ---- intuition/intuition.h ---- */
struct Screen {
    UWORD LeftEdge, TopEdge, Width, Height;
    struct ViewPort ViewPort;
    struct Layer *BarLayer;
    struct Window *FirstWindow;
    UWORD MouseX, MouseY;
    UBYTE pad[8];
};

/* Field order from the positional initializers in fnreq.c:128 and
 * symreq.c:91: NextGadget, LeftEdge, TopEdge, Width, Height, Flags,
 * Activation, GadgetType, Render, Text, MutualExclude, SpecialInfo,
 * GadgetID, IDCMP. */
struct Gadget {
    struct Gadget *NextGadget;
    WORD LeftEdge, TopEdge, Width, Height;
    UWORD Flags;
    UWORD Activation;
    UWORD GadgetType;
    void *GadgetRender;
    void *GadgetText;
    void *MutualExclude;
    void *SpecialInfo;
    void *UserPointer;
    UWORD GadgetID;
    UWORD IDCMP;
};

/* palette.c:300 passes a pointer as the 6th element, so ImageData is
 * a pointer here (the NDK uses a packed SHORT array; the sources never
 * dereference it as storage). */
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

struct PropInfo {
    UWORD Flags;
    UWORD HorizPot;
    UWORD VertPot;
    UWORD HorizBody;
    UWORD VertBody;
};

struct StringInfo {
    UBYTE *Buffer;
    UBYTE *UndoBuffer;
    WORD   BufferPos;
    WORD   MaxChars;
    WORD   DispPos;
    WORD   HelpKey;
    LONG   LongInt;
};

/* Field order is fixed by the positional initializers in menu.c:40
 * (ITInit, 8 elems: 2 pens, DrawMode, x, y, font, text, next), and
 * symreq.c:49 which passes a pointer as the 7th element. So the
 * text pointer is 7th and there is no separate Height field. */
struct IntuiText {
    UBYTE FrontPen, BackPen;
    UBYTE DrawMode;
    WORD  LeftEdge, TopEdge, Width;
    void *ITextFont;
    char  *IText;
    struct IntuiText *NextText;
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

struct Requester {
    struct Requester *OlderRequester;
    WORD LeftEdge, TopEdge, Width, Height;
    UWORD RelLeft, RelTop, RelWidth, RelHeight;
    struct Gadget *ReqGadget;
    struct Border *ReqBorder;
    struct IntuiText *ReqText;
    UWORD Flags;
    UBYTE pad[2];
    UBYTE BackFill;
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

/* ---- intuition/intuitionbase / gadget flags ---- */
#define GADGIMMEDIATE 0x0001
#define RELVERIFY     0x0002
#define GADGIMAGE     0x0004
#define GADGHCOMP     0x0008
#define GADGHNONE     0x0010
#define GADGHIMAGE    0x0020
#define GADGHREL      0x0040
#define GADGADGET     0x0080
#define ENDGADGET     0x0008
#define CHECKIT       0x0010
#define BOOLGADGET    0x0020
#define GADGDISABLED  0x0040
#define STRGADGET     0x0000
#define REQGADGET     0x0000
#define MENUUP      0x0010
#define SELECTDOWN    0x0001
#define SELECTUP      0x0002
#define MENUENABLED   0x0001
#define CHECKED       0x0002
#define ITEMTEXT      0x0001
#define GRELRIGHT     0x0002
#define GRELBOTTOM    0x0004
#define RMBTRAP       0x0001
#ifndef REFRESHWINDOW
#define REFRESHWINDOW 0x0080
#endif
#define GADGETUP      0x0002
#define GADGETDOWN    0x0004
#define RAWKEY        0x0001
#define MOUSEBUTTONS  0x0002
#define MOUSEMOVE     0x0004
#define NEWSIZE       0x0008
#define CHANGEWINDOW  0x0010
#define ACTIVEWINDOW  0x0100
#define INACTIVEWINDOW 0x0200
#define CLOSEWINDOW   0x0400

/* ---- graphics/gels.h ---- */
struct VSprite { UWORD Flags; WORD *ctab; void *VNext; };

/* ---- graphics/layers.h ---- */
struct Layer { struct RastPort *rp; void *dummy; };

/* ---- libraries/dos.h ---- */
#define MODE_OLDFILE 1005
#define MODE_NEWFILE 1006
#define OFFSET_BEGINNING (-1)
#define OFFSET_CURRENT   0
#define OFFSET_END       1
#define ACCESS_READ  0
#define ACCESS_WRITE 1
#define SHARED_LOCK  0
#define EXCLUSIVE_LOCK 1
struct FileInfoBlock { LONG fib_DirEntryType; char *fib_FileName; UBYTE dummy[64]; };
struct DateStamp { LONG ds_Days, ds_Minute, ds_Tick; };
#define DOS_ERROR 100
struct FileHandle { UBYTE *fh_End; };

/* ---- exec/lists.h, nodes.h (needed before Message/TextFont) ---- */
struct List { struct Node *lh_Head, *lh_Tail, *lh_Pred; UBYTE lh_Type; };
struct MsgPort { struct Node mp_Node; UBYTE mp_Flags; UBYTE mp_SigBit; void *mp_SigTask; struct List *mp_MsgList; UBYTE *wa_Name; LONG wa_Lock; };
struct Message { struct Node mn_Node; struct MsgPort *mn_ReplyPort; UWORD mn_Length; };
struct Library { struct Node lib_Node; UBYTE pad; UBYTE lib_Flags; UWORD lib_NegSize, lib_PosSize, lib_Version, lib_Revision; UBYTE *lib_IdString; };

/* ---- devices/timer.h ---- */
struct timeval { ULONG tv_secs, tv_micro; };
/* those two fields reproduce the access shape. */
struct timerequest {
    struct { struct Message io_Message; UWORD io_Command; } tr_node;
    struct timeval tr_time;
};
#define TIMERNAME "timer.device"
#define UNIT_VBLANK 1
#define TR_ADDREQUEST 2

/* ---- devices/inputevent.h ---- */
struct InputEvent { UBYTE ie_Class; UBYTE ie_SubClass; UWORD ie_Code; UWORD ie_Qualifier; };

/* ---- libraries/diskfont.h ---- */
struct TextFont {
    struct Message tf_Message;
    UBYTE *tf_ToolWindow;
    UWORD tf_YSize;
    WORD  tf_XSize;
    UWORD tf_Baseline;
    UWORD tf_LooseSpacing;
    UWORD tf_PropFont;
    UWORD tf_Flags;
    UBYTE tf_ExtData;
};
struct TextAttr { UBYTE *ta_Name; UWORD ta_YSize; UBYTE ta_Style; UBYTE ta_Flags; };
struct TextAttr_stub { char *ta_Name; UWORD ta_YSize; UBYTE ta_Style; UBYTE ta_Flags; };
struct AvailFonts { UWORD af_Type; struct TextAttr_stub af_Attr; };
struct AvailFontsHeader { UWORD afh_NumEntries; };

/* ---- workbench/startup.h ---- */
struct WBStartup { struct Message sm_Message; struct MsgPort *sm_ArgList; LONG sm_NumArgs; };
#define WB_DISKMAGIC 0xe310
#define WB_DISKVERSION 1
#define WBPROJECT 1
#define WBTOOL 2
#define NO_ICON_POSITION (-1)

/* ---- intuition/intuitionbase ---- */
struct IntuitionBase { struct Library lib; };
struct GfxBase { struct Library lib; };
struct IntuiMessage { struct Message IntuiMessage; UWORD Class; UWORD Code; UWORD Qualifier; void *IAddress; WORD MouseX, MouseY; };
struct Interrupt { struct Node is_Node; void *is_Data; void (*is_Code)(); };
struct Process { struct Node pr_Node; void *pr_WindowPtr; };
#ifndef VOID
#define VOID void
#endif
#ifndef MAXBODY
#define MAXBODY 0xffff
#endif
#define NT_MSGPORT 0
#define NT_INTERRUPT 1
#define MENUVERIFY 0x0004
#define MENUPICK 0x0008
#define PROPGADGET 0x0000
#define SIMPLE_REFRESH 0x0000
#define NOCAREREFRESH 0x0000
#define REPORTMOUSE 0x0001
#define WINDOWDRAG 0x0002
#define TOPAZ_SIXTY 8
#define PRD_DUMPRPORT 1
#define AFF_DISK 0
#define COMMSEQ 0
#define ACTIVATE 0x0001
#define BORDER 0x0002
#define BACKDROP 0x0004
/* ---- devices/printer.h (print.c builds its own IORequest union) ---- */
struct IOStdReq { struct Message io_Message; UWORD io_Command; };
struct IODRPReq { struct Node io_Node; struct MsgPort *io_Message; UWORD io_Command; void *io_RastPort; void *io_ColorMap; ULONG io_Modes; WORD io_SrcX, io_SrcY, io_SrcWidth, io_SrcHeight, io_DestCols, io_DestRows; UWORD io_Special; };
struct IOPrtCmdReq { struct Node io_Node; struct MsgPort *io_Message; UWORD io_Command; };

/* ---- remaining constants referenced by src/ ---- */
#define ITEMENABLED 0x0001
#define HIGHCOMP    0x0000
#define HIGHBOX     0x0020
#define GADGHBOX    0x0050
#define FREEHORIZ   0x0001
#define FREEVERT    0x0002
#define AUTOKNOB    0x0004
#define AREAOUTLINE 0x0008
#define BORDERLESS  0x0001
#define MENUDOWN    0x0020
#define MENUNULL    0x0004
#define FPF_ROMFONT 0x0001
#define FPF_DISKFONT 0x0002
#define AFF_MEMORY  1
#ifndef AFF_DISK
#define AFF_DISK 2
#endif
#define ERROR_OBJECT_NOT_FOUND 205
#define COMMWIDTH   4
#define CHECKWIDTH  4
#define LOWCOMMWIDTH 4
#define LOWCHECKWIDTH 4
/* LONGINT is an Intuition 2.0 Prop Gadget flag; value is irrelevant for a
 * syntax check, 0 keeps the OR expression constant. */
#define LONGINT 0

#include <host-decls.h>
/* prism.h:358 makes dprintf expand to printf, so every dprintf site needs
 * a prototype. It cannot live here: compat/lattice.c includes stdio.h
 * through this header, and a second declaration of printf is an error.
 * The fix belongs in the sources (include stdio.h) or in the vbcc
 * runtime shim. Recorded as a class E gap. */


#endif
