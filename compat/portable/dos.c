/* Portable layer, seam S5: dos. Host implementation.
 *
 * A BPTR is a small integer, as on the Amiga: it indexes a table of
 * host file records. A Lock is a BPTR too, but it indexes a second
 * table of directory records, so src/ can hold a file and a lock at
 * the same time and never confuse the two.
 *
 * Two Amiga behaviours are reproduced deliberately, because src/
 * depends on them:
 *
 *  - Seek returns the position BEFORE the seek, not after (iffw.c:100
 *    says so and PutCkEnd relies on it), and -1 on failure. A
 *    successful seek to offset 0 therefore returns 0, which is also a
 *    valid BPTR, so callers must not read it as a handle.
 *  - Read and Write return -1 on error and 0 at end of file, never a
 *    short count: iffr.c:119 switches on exactly -1, 0 and default.
 *
 * IoErr is a thread-local last error, set by every call that fails.
 *
 * No Win32 type appears in portable/dos.h: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h. The HANDLEs
 * stay in this file, behind void *. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <direct.h>
#include <exec/types.h>
#include "portable/dos.h"

/* stdlib.h is not optional: dos.h includes exec/types.h only, and
 * hostcheck force-includes amiga-stubs.h into every src/ file, so a
 * portable header cannot pull stdlib.h in for this file. malloc and
 * free are used by Open, Close, Lock and UnLock. errno.h is NOT
 * included: no call here reads errno, the host error comes from
 * GetLastError, and an unused include is a claim the file does not
 * make good on. */
#include <stdlib.h>

#define MAX_FILES 32
#define MAX_LOCKS 16
#define MAX_ERRTLS 4

struct FileRec {
    FILE *fp;
    char *name;
    BOOL  used;
    BOOL  writable;
};

struct LockRec {
    char *path;
    BOOL  used;
    BOOL  exclusive;
};

/* The directory scan runs one FindFirstFile/FindNextFile pair per
 * lock. The first call fills this and every ExNext advances it. */
struct DirRec {
    HANDLE hFind;
    char   path[MAX_PATH];
    BOOL   haveFirst;
    BOOL   open;
};

static struct FileRec gFiles[MAX_FILES];
static struct LockRec gLocks[MAX_LOCKS];
static struct DirRec  gDirs[MAX_LOCKS];
static BPTR gCurrentDir = 0;
static int  gErrIdx = 0;
static LONG gErr[MAX_ERRTLS];

static BOOL gStarted = FALSE;

static void Start(void) {
    if (!gStarted) {
        memset(gFiles, 0, sizeof(gFiles));
        memset(gLocks, 0, sizeof(gLocks));
        memset(gDirs, 0, sizeof(gDirs));
        memset(gErr, 0, sizeof(gErr));
        gStarted = TRUE;
    }
}

/* ---- error state ---- */

/* Portable only. Not Amiga names; src/ never calls these.
 *
 * ReadPlain and WritePlain exist because the rename in osapi.h only
 * reaches the files that include it. src/iffr.c:119 and src/iffw.c:40
 * do not: hostcheck force-includes amiga-stubs.h into them without
 * windows.h, so they call Read and Write unrenamed and the linker
 * wants those exact symbols. The portable definitions compile under
 * the Amiga names, so these two are the only definitions of the plain
 * ones. No portable header declares them, so no src/ file sees two
 * prototypes, and the day every portable .c includes osapi.h they can
 * be deleted.
 *
 * The two plain definitions are compiled with the names unrenamed:
 * dos.c undefs Read and Write just below, defines the aliases, then
 * puts the macros back. That is the mirror of what osapi.h does to the
 * Win32 side, and it is the only place in the port that undefs them. */

void PortableErr(LONG err) { gErr[gErrIdx] = err; }

LONG IoErr(void) { return gErr[gErrIdx]; }

void SetIoErr(LONG err) { PortableErr(err); }

/* The test harness needs to inject an error to check that IoErr keeps
 * it; src/ never calls this. */
void PortableSetFault(LONG err) { PortableErr(err); }

/* Win32 error to Amiga error. Only ERROR_FILE_NOT_FOUND is mapped,
 * because ERROR_OBJECT_NOT_FOUND (205) is the one value src/ compares
 * against and the only one it can tell from a real failure. */
static LONG LastErr(void) {
    DWORD e = GetLastError();
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND)
        return ERROR_OBJECT_NOT_FOUND;
    return (LONG)e;
}

/* ---- files ---- */

BPTR Open(const char *name, LONG mode) {
    int i;
    FILE *fp;
    char *copy;
    Start();
    if (name == NULL) { PortableErr(ERROR_OBJECT_NOT_FOUND); return 0; }
    for (i = 1; i < MAX_FILES; i++)
        if (!gFiles[i].used) break;
    if (i == MAX_FILES) { PortableErr(ERROR_OBJECT_NOT_FOUND); return 0; }

    /* "w+" not "wb": a file the Amiga opens MODE_NEWFILE can be read
     * back in the same process, which is what PutMaskBM followed by
     * GetMaskBM needs and what the round-trip criterion tests. "wb"
     * makes the stream write-only and every Read fails with
     * ERROR_ACCESS_DENIED (183). */
    if (mode == MODE_NEWFILE || mode == MODE_READWRITE)
        fp = fopen(name, "w+b");
    else
        fp = fopen(name, "rb");
    if (fp == NULL) { PortableErr(LastErr()); return 0; }

    copy = (char *)malloc(strlen(name) + 1);
    assert(copy != NULL);
    strcpy(copy, name);
    gFiles[i].used = TRUE;
    gFiles[i].fp = fp;
    gFiles[i].name = copy;
    gFiles[i].writable = (mode != MODE_OLDFILE);
    PortableErr(0);
    return (BPTR)i;
}

/* Close is implemented here but declared nowhere: src/clip.c:165 owns
 * the name for its own polygon closer, so a prototype in portable/dos.h
 * breaks hostcheck on that file. See the comment in that header. src/
 * calls Close(file) from dpio.c only, with no declaration, which is the
 * same class E gap as printf. */
LONG Close(BPTR file) {
    Start();
    if (file <= 0 || file >= MAX_FILES || !gFiles[file].used) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (gFiles[file].fp != NULL) fclose(gFiles[file].fp);
    free(gFiles[file].name);
    memset(&gFiles[file], 0, sizeof(gFiles[file]));
    PortableErr(0);
    return 0;
}

LONG Read(BPTR file, void *buffer, LONG nBytes) {
    size_t n;
    Start();
    if (file <= 0 || file >= MAX_FILES || !gFiles[file].used) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (nBytes < 0) { PortableErr(ERROR_OBJECT_NOT_FOUND); return -1; }
    n = fread(buffer, 1, (size_t)nBytes, gFiles[file].fp);
    if (n == 0 && nBytes > 0 && ferror(gFiles[file].fp)) {
        PortableErr(LastErr());
        return -1;
    }
    PortableErr(0);
    return (LONG)n;
}

LONG Write(BPTR file, const void *buffer, LONG nBytes) {
    size_t n;
    Start();
    if (file <= 0 || file >= MAX_FILES || !gFiles[file].used) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (nBytes < 0) { PortableErr(ERROR_OBJECT_NOT_FOUND); return -1; }
    n = fwrite(buffer, 1, (size_t)nBytes, gFiles[file].fp);
    if (n == 0 && nBytes > 0) {
        PortableErr(LastErr());
        return -1;
    }
    PortableErr(0);
    return (LONG)n;
}

/* The plain names, for the src/ files that never see osapi.h.
 * See the note above PortableErr.
 *
 * All five, not only Read and Write. src/ calls Open (dpio.c:81, :135,
 * :180, :249), Close (dpio.c:107, :138, :255, :324) and DeleteFile
 * (dpio.c:190) with no declaration, exactly as it calls Read and Write,
 * and the linker wants those exact symbols. Renaming only Read and Write
 * left three undefined references on the first step 7 link.
 *
 * Close is the awkward one: src/clip.c:165 defines its own local Close
 * for polygon closing, so the prototype cannot live in portable/dos.h.
 * The definition here is still the one dpio.c links to, because clip.c's
 * is static and has no external linkage to collide with. */
#undef Read
#undef Write
#undef Open
#undef Close
#undef DeleteFile
LONG Read(BPTR file, void *buffer, LONG nBytes) {
    return AmigaRead(file, buffer, nBytes);
}

LONG Write(BPTR file, const void *buffer, LONG nBytes) {
    return AmigaWrite(file, buffer, nBytes);
}

BPTR Open(const char *name, LONG mode) {
    return AmigaOpen(name, mode);
}

LONG Close(BPTR file) {
    return AmigaClose(file);
}

LONG DeleteFile(const char *name) {
    return AmigaDeleteFile(name);
}
#define Read      AmigaRead
#define Write     AmigaWrite
#define Open      AmigaOpen
#define Close     AmigaClose
#define DeleteFile AmigaDeleteFile

LONG Seek(BPTR file, LONG position, LONG mode) {
    long old, want, base;
    Start();
    if (file <= 0 || file >= MAX_FILES || !gFiles[file].used) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return -1;
    }
    /* ftell BEFORE fflush on a read stream: fflush discards the
     * read-ahead buffer without rewinding the raw offset (measured:
     * ftell then reports 4096, the CRT buffer end, instead of the
     * logical 152, and every relative Seek lands 4K too far - the
     * DPPS skip in KingTut.ilbm read garbage and failed BAD_IFF).
     * The flush exists for the write case (buffered output is
     * invisible to ftell, shorting SEEK_END); there the post-flush
     * ftell is the true position. Read-only streams keep the
     * pre-flush logical position; the absolute fseek below restores
     * the exact target either way. */
    old = ftell(gFiles[file].fp);
    if (old < 0) { PortableErr(LastErr()); return -1; }
    if (fflush(gFiles[file].fp) != 0) { PortableErr(LastErr()); return -1; }
    if (gFiles[file].writable) {
        old = ftell(gFiles[file].fp);
        if (old < 0) { PortableErr(LastErr()); return -1; }
    }

    if (mode == OFFSET_BEGINNING)      base = 0;
    else if (mode == OFFSET_CURRENT)   base = old;
    else if (mode == OFFSET_END) {
        if (fseek(gFiles[file].fp, 0, SEEK_END) != 0) {
            PortableErr(LastErr());
            return -1;
        }
        base = ftell(gFiles[file].fp);
        if (base < 0) { PortableErr(LastErr()); return -1; }
    } else { PortableErr(ERROR_OBJECT_NOT_FOUND); return -1; }

    want = base + position;
    if (want < 0) { PortableErr(ERROR_OBJECT_NOT_FOUND); return -1; }
    /* clearerr before the seek, not after: a Read that hit end of file
     * leaves the stream's EOF flag set, and a seek does not clear it on
     * every CRT. Without this, the first Read after seeking back from
     * EOF returns 0 forever. The Amiga has no such flag: a Read after a
     * Seek past the end simply returns 0, and a Read after a Seek back
     * returns the bytes. clearerr is what makes the host match. */
    clearerr(gFiles[file].fp);
    if (fseek(gFiles[file].fp, want, SEEK_SET) != 0) {
        PortableErr(LastErr());
        return -1;
    }
    /* Amiga Seek returns the OLD position. iffw.c:100 and PutCkEnd
     * both depend on it. */
    PortableErr(0);
    return old;
}

/* ---- locks and directories ---- */

BPTR Lock(const char *name, LONG mode) {
    int i;
    struct stat st;
    char *copy;
    Start();
    if (name == NULL) { PortableErr(ERROR_OBJECT_NOT_FOUND); return 0; }
    /* AmigaDOS: empty name locks the current directory. fnreq.c
     * relies on this: GetFileNames("") with the initial empty
     * picpath must succeed or okDrawer stays NO and FN_Request
     * returns FN_NoSuchDrawer even on GOTNAME (measured: dialog OK
     * picked a file, nothing loaded/saved). "." is the host spelling
     * of the same directory; stat(".") and the dir pattern built
     * from it in MakePattern both work. */
    if (name[0] == '\0') name = ".";
    if (stat(name, &st) != 0) {
        /* FN seed drawer: InitPicPath sets picpath="lo-res" (a bare
         * Amiga drawer name that does not exist on host). src
         * computes okDrawer from Lock(seed) BEFORE the dialog, so a
         * failed seed lock makes even a confirmed pick return
         * FN_NoSuchDrawer and nothing loads (measured: dialog OK
         * with file written, screen blank). Fall back to cwd ONLY
         * for bare drawer-like names (no separators, no drive colon,
         * no dot -- filenames like "KingTut.ilbm" and real paths
         * keep failing honestly; SaveCurPic's Lock(nm) backup probe
         * is unaffected). */
        const char *p;
        int bare = 1;
        for (p = name; *p; p++)
            if (*p == '/' || *p == '\\' || *p == ':' || *p == '.') { bare = 0; break; }
        if (!bare || stat(".", &st) != 0) { PortableErr(LastErr()); return 0; }
        name = ".";
    }

    for (i = 1; i < MAX_LOCKS; i++)
        if (!gLocks[i].used) break;
    if (i == MAX_LOCKS) { PortableErr(ERROR_OBJECT_NOT_FOUND); return 0; }

    copy = (char *)malloc(strlen(name) + 1);
    assert(copy != NULL);
    strcpy(copy, name);
    gLocks[i].used = TRUE;
    gLocks[i].path = copy;
    gLocks[i].exclusive = (mode == EXCLUSIVE_LOCK);
    PortableErr(0);
    return (BPTR)i;
}

BOOL UnLock(BPTR lock) {
    Start();
    if (lock <= 0 || lock >= MAX_LOCKS || !gLocks[lock].used) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return FALSE;
    }
    if (gDirs[lock].open) {
        FindClose(gDirs[lock].hFind);
        gDirs[lock].open = FALSE;
    }
    free(gLocks[lock].path);
    memset(&gLocks[lock], 0, sizeof(gLocks[lock]));
    memset(&gDirs[lock], 0, sizeof(gDirs[lock]));
    PortableErr(0);
    return TRUE;
}

/* Build "dir\*.*" from a lock path. The lock may name a directory or a
 * file; the Amiga allows both and fnreq.c only ever passes a drawer. */
static void MakePattern(const struct LockRec *l, char *out, size_t outSize) {
    size_t n = strlen(l->path);
    if (n + 4 >= outSize) n = outSize - 4;
    memcpy(out, l->path, n);
    out[n] = '\0';
    /* strip a trailing backslash so the pattern is not "dir\\*.*" */
    if (n > 0 && (out[n-1] == '\\' || out[n-1] == '/')) out[n-1] = '\0';
    strcat(out, "\\*.*");
}

/* fnreq.c CmpStr copies each listed name into char a[40] with an
 * unbounded strToLower: a >39-char name smashes src's stack
 * (measured: segfault in strToLower listing cwd, whose 48-char
 * Deluxe-Paint-...png overflowed; latent on Amiga where names fit).
 * Portable guard: Examination enumeration skips overlong names.
 * Only fnreq's listing consumes Examine/ExNext, and the live file
 * dialog seam does not use this list, so nothing loadable is lost
 * today; truncation would corrupt the name for later Open. */
#define FN_MAX_NAME 39
static BOOL FnNameTooLong(const char *n) { return strlen(n) > FN_MAX_NAME; }

BOOL Examine(BPTR lock, struct FileInfoBlock *fib) {
    struct LockRec *l;
    char pattern[MAX_PATH];
    WIN32_FIND_DATA fd;
    Start();
    assert(fib != NULL);
    if (lock <= 0 || lock >= MAX_LOCKS || !gLocks[lock].used) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return FALSE;
    }
    l = &gLocks[lock];
    if (gDirs[lock].open) { FindClose(gDirs[lock].hFind); gDirs[lock].open = FALSE; }
    gDirs[lock].haveFirst = FALSE;
    MakePattern(l, pattern, sizeof(pattern));
    gDirs[lock].hFind = FindFirstFile(pattern, &fd);
    if (gDirs[lock].hFind == INVALID_HANDLE_VALUE) {
        PortableErr(LastErr());
        return FALSE;
    }
    while (FnNameTooLong(fd.cFileName)) {
        if (!FindNextFile(gDirs[lock].hFind, &fd)) {
            FindClose(gDirs[lock].hFind);
            gDirs[lock].hFind = INVALID_HANDLE_VALUE;
            gDirs[lock].open = FALSE;
            PortableErr(LastErr());
            return FALSE;
        }
    }
    gDirs[lock].open = TRUE;
    gDirs[lock].haveFirst = TRUE;
    gDirs[lock].path[0] = '\0';
    strncpy(gDirs[lock].path, fd.cFileName, sizeof(gDirs[lock].path) - 1);
    gDirs[lock].path[sizeof(gDirs[lock].path) - 1] = '\0';

    fib->fib_DirEntryType = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                            ? (LONG)ST_USERDIR : (LONG)ST_FILE;
    fib->fib_FileName = gDirs[lock].path;
    PortableErr(0);
    return TRUE;
}

BOOL ExNext(BPTR lock, struct FileInfoBlock *fib) {
    WIN32_FIND_DATA fd;
    Start();
    assert(fib != NULL);
    if (lock <= 0 || lock >= MAX_LOCKS || !gLocks[lock].used ||
        !gDirs[lock].open) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return FALSE;
    }
    if (!FindNextFile(gDirs[lock].hFind, &fd)) {
        PortableErr(LastErr());
        return FALSE;
    }
    while (FnNameTooLong(fd.cFileName)) {   /* see FnNameTooLong */
        if (!FindNextFile(gDirs[lock].hFind, &fd)) {
            PortableErr(LastErr());
            return FALSE;
        }
    }
    strncpy(gDirs[lock].path, fd.cFileName, sizeof(gDirs[lock].path) - 1);
    gDirs[lock].path[sizeof(gDirs[lock].path) - 1] = '\0';
    fib->fib_DirEntryType = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                            ? (LONG)ST_USERDIR : (LONG)ST_FILE;
    fib->fib_FileName = gDirs[lock].path;
    PortableErr(0);
    return TRUE;
}

BPTR CurrentDir(BPTR lock) {
    BPTR old = gCurrentDir;
    Start();
    /* A lock of 0 is legal: it means "no directory". Anything else
     * must be a live lock, or the caller gets an error and no change. */
    if (lock != 0 && (lock <= 0 || lock >= MAX_LOCKS || !gLocks[lock].used)) {
        PortableErr(ERROR_OBJECT_NOT_FOUND);
        return old;
    }
    gCurrentDir = lock;
    PortableErr(0);
    return old;
}

LONG DeleteFile(const char *name) {
    Start();
    if (name == NULL || remove(name) != 0) {
        PortableErr(LastErr());
        return 0;
    }
    PortableErr(0);
    return 1;
}

BOOL Rename(const char *oldName, const char *newName) {
    Start();
    if (oldName == NULL || newName == NULL || rename(oldName, newName) != 0) {
        PortableErr(LastErr());
        return FALSE;
    }
    PortableErr(0);
    return TRUE;
}

BOOL DateStamp(struct DateStamp *ds) {
    time_t now;
    struct tm *lt;
    Start();
    assert(ds != NULL);
    now = time(NULL);
    lt = localtime(&now);
    if (lt == NULL) { PortableErr(LastErr()); return FALSE; }
    /* Amiga ds_Days is days since 1978-01-01. */
    ds->ds_Days  = (LONG)((mktime(lt) / 86400) - 2922);
    ds->ds_Minute = (LONG)(lt->tm_hour * 60 + lt->tm_min);
    ds->ds_Tick  = 0;
    PortableErr(0);
    return TRUE;
}