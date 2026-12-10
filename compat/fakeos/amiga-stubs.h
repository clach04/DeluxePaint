#ifndef AMIGA_STUBS_H
#define AMIGA_STUBS_H
/* Host-side stand-in for the Amiga NDK headers, force-included by
 * `make hostcheck`. Declares only what src/ actually touches, shaped
 * from the call sites, not from the NDK. Struct layouts are
 * approximations sized to the field list in docs/audit/host-stub-headers.md.
 * Do not use for code generation. */

#include <exec/types.h>

/* ---- the portable layer, included FIRST ----
 * Seams S1-S6 are implemented under compat/portable/ and declared in
 * portable/{mem,gfx,display,input,dos,font,exec}.h. This header used to
 * carry a second copy of those structs, hand-shaped from the call
 * sites; two definitions of one struct in one program is a latent
 * segfault and it fired (S4 bring-up). The portable headers are now the
 * only definition, so src/ and the portable .c files see one layout.
 *
 * portable/exec.h is here for the prototypes, not for a struct: src/
 * calls OpenLibrary, CloseLibrary, OpenDevice, CloseDevice, DoIO,
 * SendIO, AddIntServer and RemIntServer with no declaration of its own
 * (8 call sites in 5 files), which without this include is the same
 * class E implicit-declaration gap as printf. It costs no struct and no
 * constant that src/ does not already have.
 *
 * Order matters, twice over.
 *
 * display.h includes gfx.h, and input.h forward-declares Node, List,
 * MsgPort, Message and Process, which are defined below: input.h needs
 * List, and List needs Node, so those portable headers come first and
 * the exec structs second.
 *
 * font.h is the other way round: struct TextFont holds a struct Message
 * by value, as the NDK does, and Message is defined here in terms of
 * Node. font.h is therefore included after the exec structs, at the
 * "libraries/diskfont.h" marker further down. Keep it there.
 *
 * No portable header names a Win32 type: hostcheck force-includes this
 * file into every src/ file and does not include windows.h. display.h
 * therefore uses void * for its two host entry points. */
#include "portable/mem.h"
#include "portable/gfx.h"
#include "portable/display.h"
#include "portable/input.h"
#include "portable/dos.h"
#include "portable/exec.h"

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
/* MENUVERIFY/MENUPICK live in portable/display.h (NDK IDCMP values:
 * 0x0400/0x0080). A second copy here had MENUVERIFY at 0x0004, the
 * MOUSEMOVE bit, which froze input; do not reintroduce it. */
#define PROPGADGET 0x0000
#define SIMPLE_REFRESH 0x0000
#define NOCAREREFRESH 0x0000
#define REPORTMOUSE 0x0001
#define WINDOWDRAG 0x0002
#define TOPAZ_SIXTY 8
#define PRD_DUMPRPORT 1

struct Custom { UWORD pad[8]; UWORD potinp; UBYTE dummy[64]; };
struct CIA { UBYTE ciapra; UBYTE dummy[3]; };

/* ---- exec/memory.h ----
 * MEMF_* and AllocMem/FreeMem/AvailMem/CopyMem come from portable/mem.h,
 * included at the top. */

/* ---- exec/nodes.h ---- */
struct Node {
    struct Node *ln_Succ;
    struct Node *ln_Pred;
    UBYTE        ln_Type;
    BYTE         ln_Pri;
    char        *ln_Name;
};

/* ---- graphics/rastport.h, graphics/gfx.h, graphics/view.h,
 * graphics/display.h ----
 * PLANEPTR, BitMap, AreaInfo, TmpRas, RastPort, ColorMap, ViewPort,
 * Layer, the draw and pen modes, MEMF_* and the display mode constants
 * (HIRES, LACE, CUSTOMSCREEN, WBENCHSCREEN) come from portable/gfx.h
 * and portable/display.h, included at the top.
 *
 * Nothing is redeclared here. The portable headers carry the real
 * prototypes, and a prototype always wins over the K&R
 * empty-parameter declarations src/ has of its own (fill.c:17
 * ReadPixel, palette.c:14 GetMsg, palette.c:20 SetRast, dpinit.c:28-30
 * OpenWindow/Intuition/OpenScreen), so gcc 13 rejects those files. That
 * is the correct outcome: the portable prototype is the only
 * declaration, and the empty-parameter redeclaration in src/ is the
 * defect. It is listed in docs/audit/PLAN.md under "Known defects" and
 * must be fixed in src/, not absorbed here. An empty-parameter
 * declaration here instead would be rejected by every file that also
 * includes a portable header, which is all of them. */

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

/* ---- intuition/intuition.h ----
 * Screen, Gadget, Image, IntuiText, MenuItem, Menu, Window, NewWindow
 * and NewScreen come from portable/display.h, included at the top. That
 * header carries two extra trailing fields (Screen.portable,
 * Window.portable) which src/ never names, so the Amiga field list and
 * its order are unchanged. The order is the one the positional
 * initializers in src/ fix: dpinit.c:61 NewScreen, palette.c:340
 * NewWindow, menu.c:40 IntuiText, fnreq.c:128 Gadget, symreq.c:91
 * Gadget, palette.c:300 Image.
 *
 * Requester is still defined only here: the three requesters are a v1
 * cut, so the portable layer has no seam for it yet. */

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

/* IntuiText, MenuItem and Menu come from portable/display.h, included
 * at the top; their field order is fixed there by the same positional
 * initializers (menu.c:40, symreq.c:49). */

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

/* Window, NewWindow and NewScreen come from portable/display.h,
 * included at the top. */

/* ---- intuition/intuitionbase / gadget flags ----
 * The flag sets portable/display.h owns (the IDCMP set, the window
 * flags, the gadget, menu and Prop flags, the draw modes, MEMF) are not
 * repeated here: a same-value redefinition is legal, but a second copy
 * is how the two halves drift. Only the names display.h does not
 * define are left. */
#define CHECKIT       0x0010
/* GADGETUP/GADGETDOWN are in portable/display.h now (NDK 0x0020/0x0010);
 * stubs copies at 0x0002/0x0004 collided with MOUSEBUTTONS/MOUSEMOVE. */

/* ---- libraries/dos.h ----
 * The modes, the seek modes, the lock modes, FileInfoBlock, DateStamp
 * and ERROR_OBJECT_NOT_FOUND come from portable/dos.h, included at the
 * top. DOS_ERROR and FileHandle have no portable counterpart: DOS_ERROR
 * is an IFF error code (iff.h defines its own) and FileHandle is only
 * reachable through BADDR, which the host does not have. */
#define DOS_ERROR 100
struct FileHandle { UBYTE *fh_End; };

/* ---- exec/lists.h, nodes.h ----
 * Node is defined above. List, MsgPort and Message are defined here and
 * nowhere else: portable/input.h only forward-declares them, so the
 * portable .c files and src/ share this one definition. */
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

/* ---- libraries/diskfont.h ----
 * portable/font.h is included HERE, not at the top with the others:
 * struct TextFont holds a struct Message by value, as the NDK does, and
 * struct Message is defined above in terms of Node. TextAttr,
 * AvailFonts, AvailFontsHeader, FPF_ROMFONT, FPF_DISKFONT, AFF_MEMORY
 * and AFF_DISK come from it too. The copies that used to live here had
 * already drifted (AFF_DISK was 0 here, 2 in the value fontinit.c
 * expects) and TextAttr_stub existed only to dodge that drift. */
#include "portable/font.h"

/* ---- workbench/startup.h ---- */
struct WBStartup { struct Message sm_Message; struct MsgPort *sm_ArgList; LONG sm_NumArgs; };
#define WB_DISKMAGIC 0xe310
#define WB_DISKVERSION 1
#define WBPROJECT 1
#define WBTOOL 2
#define NO_ICON_POSITION (-1)

/* ---- intuition/intuitionbase ----
 * IntuiMessage and Process are defined here and nowhere else;
 * portable/input.h forward-declares both. */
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
/* NT_TASK is in no header in the drop; input.c needs it for the one
 * host Process. NT_MSGPORT is src/hook.c:20. Values are the OS 2.0
 * ones; only equality against ln_Type is ever tested. */
#define NT_TASK      1
#define NT_MSGPORT   0
#define NT_INTERRUPT 1
#define TOPAZ_SIXTY 8
#define PRD_DUMPRPORT 1
/* ---- devices/printer.h (print.c builds its own IORequest union) ---- */
struct IOStdReq { struct Message io_Message; UWORD io_Command; };
struct IODRPReq { struct Node io_Node; struct MsgPort *io_Message; UWORD io_Command; void *io_RastPort; void *io_ColorMap; ULONG io_Modes; WORD io_SrcX, io_SrcY, io_SrcWidth, io_SrcHeight, io_DestCols, io_DestRows; UWORD io_Special; };
struct IOPrtCmdReq { struct Node io_Node; struct MsgPort *io_Message; UWORD io_Command; };

/* ---- remaining constants referenced by src/ ----
 * Only names portable/display.h does not already define are listed
 * here. Values are the Amiga ones. The font and dos constants
 * (FPF_ROMFONT, FPF_DISKFONT, AFF_MEMORY, AFF_DISK and
 * ERROR_OBJECT_NOT_FOUND) come from portable/font.h and portable/dos.h
 * at the top; the copies that used to be here had drifted, AFF_DISK
 * being 0 here and 2 in the value fontinit.c expects. */
#define GADGHBOX    0x0050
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
