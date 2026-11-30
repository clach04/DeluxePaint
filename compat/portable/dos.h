#ifndef PORTABLE_DOS_H
#define PORTABLE_DOS_H
/* Portable layer, seam S5: libraries/dos.h.
 * Implemented in portable/dos.c. Amiga names and Amiga shapes: a BPTR
 * is a small integer, a Lock is an opaque path, Examine/ExNext fill a
 * struct FileInfoBlock.
 *
 * This header must stay free of Win32 types: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h. The host state
 * hangs off incomplete pointers and plain LONGs, never off a HANDLE or
 * a DWORD. portable/dos.c includes portable/osapi.h first and casts. */
#include <exec/types.h>

/* ---- libraries/dos.h: open modes ---- */
#define MODE_OLDFILE 1005
#define MODE_NEWFILE 1006
#define MODE_READWRITE 1007

/* ---- libraries/dos.h: seek modes ---- */
#define OFFSET_BEGINNING (-1)
#define OFFSET_CURRENT   0
#define OFFSET_END       1

/* ---- libraries/dos.h: lock modes ---- */
#define ACCESS_READ  0
#define ACCESS_WRITE 1
#define SHARED_LOCK  0
#define EXCLUSIVE_LOCK 1

/* ---- libraries/dos.h: Examine types ----
 * Positive means a directory, zero or negative a file. src/fnreq.c:596
 * tests `fib_DirEntryType > 0` and appends " (Dir)" to the name. */
#define ST_LINKDIR  2
#define ST_FILE     0
#define ST_ROOT     1
#define ST_USERDIR  2
#define ST_LINKFILE 3

/* ---- libraries/dos.h: error codes ----
 * Only the one src/ compares against IoErr(). The Amiga value, not the
 * Win32 ERROR_OBJECT_NOT_FOUND. winerror.h defines the name as 4312, so
 * the undef is deliberate; src/ is hostchecked without windows.h and
 * never sees the Win32 value. */
#undef ERROR_OBJECT_NOT_FOUND
#define ERROR_OBJECT_NOT_FOUND 205

/* ---- libraries/dos.h ----
 * The host keeps the name in a separate table, so fib_FileName is a
 * pointer and the rest of the block is unused padding. sizeof is what
 * src/fnreq.c:588 allocates with DAlloc. */
struct FileInfoBlock {
    LONG  fib_DirEntryType;
    char *fib_FileName;
    UBYTE dummy[64];
};

struct DateStamp { LONG ds_Days, ds_Minute, ds_Tick; };

/* ---- the calls src/ makes ---- */
BPTR  Open(const char *name, LONG mode);
LONG  Read(BPTR file, void *buffer, LONG nBytes);
LONG  Write(BPTR file, const void *buffer, LONG nBytes);
LONG  Seek(BPTR file, LONG position, LONG mode);
BPTR  Lock(const char *name, LONG mode);
BOOL  UnLock(BPTR lock);
BOOL  Examine(BPTR lock, struct FileInfoBlock *fib);
BOOL  ExNext(BPTR lock, struct FileInfoBlock *fib);
LONG  IoErr(void);
LONG  DeleteFile(const char *name);
BOOL  Rename(const char *oldName, const char *newName);
BPTR  CurrentDir(BPTR lock);
BOOL  DateStamp(struct DateStamp *ds);
void  SetIoErr(LONG err);

/* Close is NOT declared here. src/clip.c:165 defines `local Close()` --
 * its own polygon closer, called at clip.c:199 and 211 -- so a
 * prototype of the Amiga Close is a conflicting-types error in that
 * file and the hostcheck count moves off 2. src/dpio.c:107, 138, 255
 * and 324 call Close(file) with no declaration at all, which is an
 * implicit declaration: a warning under gcc 13, and the same class E
 * gap as printf in host-decls.h.
 *
 * The seam is complete without the declaration: those four dpio.c
 * sites are the only callers and they pass a BPTR, so
 * portable/dos.c's definition is what they will link to. When src/ may
 * be edited, the fix is to rename clip.c's Close to ClosePoly and add
 * the declaration here. Until then this is a known defect, recorded,
 * not absorbed. */

/* Portable only. Not Amiga names; src/ never calls these. */
void  PortableErr(LONG err);
void  PortableSetFault(LONG err);

#endif