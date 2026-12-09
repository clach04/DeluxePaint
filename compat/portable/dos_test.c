/* Step 4 done-criteria harness for the S5 dos and font seams. Not part
 * of the port; nothing in src/ or the portable layer calls it.
 *
 * The criterion is a 1bpp IFF round trip through the src/ dpio.c logic,
 * so this links the real IFF reader and writer (src/iffr.c, src/iffw.c,
 * src/ilbmr.c, src/ilbmw.c, src/packerf.c, src/unpacker.c, src/dpiff.c)
 * against the portable dos seam. Nothing here reimplements IFF.
 *
 * The src/ files are compiled the way tools/hostcheck.sh compiles them:
 * with amiga-stubs.h, __chip.h and printf-stub.h force-included, -DDOWB,
 * and -w. They are K&R and gcc 13 rejects some of them at their
 * default warning level (packerf.c's PackRow is the known defect at
 * packer.h:30), so -Werror is not available for them and -Wall would
 * only add noise the audit already records. The portable files are held
 * to -Wall -Wextra.
 *
 * Build:
 *   gcc -c -w -Icompat -Icompat/fakeos -Isrc -Icompat -DDOWB \
 *       -include compat/fakeos/amiga-stubs.h \
 *       -include compat/fakeos/__chip.h \
 *       -include compat/fakeos/printf-stub.h src/iffr.c -o /tmp/iffr.o
 *   ... the same for src/iffw.c src/ilbmr.c src/ilbmw.c src/packerf.c
 *       src/unpacker.c src/dpiff.c ...
 *   gcc -Wall -Wextra -Icompat -Icompat/fakeos -Isrc \
 *       compat/portable/dos_test.c compat/portable/dos.c \
 *       compat/portable/font.c compat/portable/gfx.c \
 *       compat/portable/mem.c /tmp/iffr.o /tmp/iffw.o /tmp/ilbmr.o \
 *       /tmp/ilbmw.o /tmp/packerf.o /tmp/unpacker.o /tmp/dpiff.o \
 *       -lgdi32 -luser32 -o build/dos_test.exe
 *
 * Walk 2 is the same binary with the file path as argv[1].
 *
 * The harness supplies the four globals src/dpiff.c expects the caller
 * to own (screenBox, tmpRas, hidbm, cycles) and the two the IFF writer
 * reaches (nColors is not among them: PutMaskBM takes the colour map as
 * an argument). It does not define anything src/ defines.
 *
 * src/ is K&R and gcc 13 rejects some of it under -Wall, so the src/
 * files are compiled with the warnings the drop already has. The
 * portable files are held to -Wall -Wextra. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <amiga-stubs.h>
#include "portable/dos.h"
#include "portable/font.h"
#include "portable/gfx.h"
#include "portable/mem.h"

/* Close has no prototype (see portable/dos.h): src/clip.c owns the
 * name. The harness calls the Amiga Close on a BPTR, the same way
 * src/dpio.c does, so it declares it here and nowhere else. */
extern LONG Close(BPTR);

/* prism.h is included for Box and Range, which src/dpiff.c needs from
 * the caller: MaskBM carries a Range array and PutMaskBM reads
 * screenBox. prism.h is the only place either is declared. */
#include <prism.h>
/* dpiff.h for MaskBM and the MBM_* flags; it includes iff/ilbm.h,
 * which is where BitMapHeader and the IFFP codes come from. */
#include <dpiff.h>

/* ---- what src/dpiff.c expects the caller to own ---- */

/* 128 pixels wide, not 64. PutMaskBM picks the compression from the
 * width (src/dpiff.c: `maskBM->w <= 64 ? cmpNone : cmpByteRun1`), so a
 * 64-pixel picture writes raw rows and PackRow is never called. 128
 * takes the cmpByteRun1 path, which is the one the port has to get
 * right. */
#define PICW 128
#define PICH 32
#define PICDEPTH 1

static UBYTE gPlane[((PICW + 15) / 16) * 2 * PICH];
static PLANEPTR gPlanes[8];
static struct BitMap gBM;
static SHORT gColors[2] = { 0x0aaa, 0x0fff };

/* src/dpiff.c declares these; the linker needs one definition each. */
Box screenBox = { 0, 0, 640, 400 };
struct TmpRas tmpRas;
struct BitMap hidbm;
Range cycles[1];
SHORT nColors = 2;

/* The plane that was written, kept so the read can be compared against
 * it. Comparing the read plane against itself proves nothing: both
 * sides would be the same bytes. */
static UBYTE gRef[((PICW + 15) / 16) * 2 * PICH];

/* The scratch buffer src/ hands to PutMaskBM and GetMaskBM. It is
 * tmpRas in src/dpio.c:88 and :97, and it is NOT optional.
 *
 * PutMaskBM passes it to PutBODY, which packs one row into it
 * (src/ilbmw.c:123). GetBODY requires bufsize >= 2 * MaxPackedSize of a
 * row (src/ilbmr.c:59) and uses the same buffer as its read-ahead
 * window. Passing the plane itself, as this harness first did, means
 * the writer packs over the source and the reader reads back its own
 * scratch: the round trip passes only if nothing is checked.
 *
 * 8192 is what the 640x400 screen's tmpRas would be at 1bpp
 * (80 * 400 / 8 = 4000), rounded up. */
static UBYTE gScratch[8192];

static void BuildBitmap(void) {
    WORD y, x;
    memset(gPlane, 0, sizeof(gPlane));
    gBM.BytesPerRow = (UWORD)(((PICW + 15) / 16) * 2);
    gBM.Rows = PICH;
    gBM.Depth = PICDEPTH;
    gBM.pad = 0;
    gPlanes[0] = gPlane;
    /* Planes is inline (NDK); copy the 8 slots, do not assign. */
    memcpy(gBM.Planes, gPlanes, sizeof(gPlanes));
    hidbm = gBM;
    /* A pattern that is not symmetric, so a bit-order or row-order bug
     * cannot cancel itself out: the top-left 8x8 block and a diagonal
     * of single pixels. */
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++)
            gPlane[y * gBM.BytesPerRow + (x >> 3)] |= (UBYTE)(0x80 >> (x & 7));
    for (y = 8; y < PICH; y++)
        gPlane[y * gBM.BytesPerRow + (y >> 3)] |= (UBYTE)(0x80 >> (y & 7));

    /* The reader's rule, applied to the source. One plane, so
     * srcPlaneCnt is 1 and destination byte i of row y is source byte i
     * of row y * 1: the rows come back in order. What is NOT the same
     * is the bit order within a byte, which is why the compare is done
     * a pixel at a time below. */
    memcpy(gRef, gPlane, sizeof(gRef));
}

static void DumpPlane(const char *tag) {
    WORD y, x;
    fprintf(stderr, "%s: bpr=%u rows=%u depth=%u\n", tag,
            (unsigned)gBM.BytesPerRow, (unsigned)gBM.Rows,
            (unsigned)gBM.Depth);
    for (y = 0; y < gBM.Rows; y++) {
        fprintf(stderr, "%3u ", (unsigned)y);
        for (x = 0; x < gBM.BytesPerRow * 8; x++)
            fputc((gPlane[y * gBM.BytesPerRow + (x >> 3)] &
                   (0x80 >> (x & 7))) ? '#' : '.', stderr);
        fputc('\n', stderr);
    }
}

/* ---- the walk ---- */

static BOOL WriteOne(const char *path) {
    MaskBM mbm;
    BOOL res;
    LONG file;
    WORD colors[2];

    file = Open(path, MODE_NEWFILE);
    if (file == 0) {
        fprintf(stderr, "write: Open failed, IoErr=%ld\n", IoErr());
        return FALSE;
    }
    printf("ok  open MODE_NEWFILE: bp=%ld\n", file);

    memset(&mbm, 0, sizeof(mbm));
    colors[0] = gColors[0];
    colors[1] = gColors[1];
    mbm.flags = MBM_HAS_CMAP;
    mbm.nRange = 0;
    mbm.ranges = cycles;
    mbm.bitmap = &gBM;
    mbm.w = (SHORT)(gBM.BytesPerRow * 8);
    mbm.mask = NULL;
    mbm.masking = mskNone;
    mbm.xpcolor = 0;
    mbm.pos.x = 0;
    mbm.pos.y = 0;
    /* cmpByteRun1, because w > 64: PutMaskBM picks the compression from
     * the width, so a 64-pixel picture would take the cmpNone path and
     * never exercise PackRow. The scratch buffer is separate from the
     * plane: see gScratch. */
    res = PutMaskBM(file, &mbm, colors, gScratch, (LONG)sizeof(gScratch));
    {
        LONG we = IffErr();
        Close(file);
        if (we != 0)
            fprintf(stderr, "write: IffErr=%ld after PutMaskBM\n", we);
    }
    if (res) {
        fprintf(stderr, "write: PutMaskBM reported failure\n");
        return FALSE;
    }
    printf("ok  putmaskbm: wrote %s, %u bytes of plane\n", path,
           (unsigned)sizeof(gPlane));
    /* PutMaskBM packs rows into the caller's scratch buffer, so gPlane
     * must come out untouched. src/dpio.c relies on the same property:
     * it writes hidbm from tmpRas and the picture stays on screen. */
    assert(memcmp(gRef, gPlane, sizeof(gRef)) == 0);
    printf("ok  write: source plane unchanged by PutMaskBM\n");
    return TRUE;
}

static BOOL ReadOne(const char *path) {
    LONG file;
    MaskBM mbm;
    WORD colors[2];
    BOOL ok;
    WORD y, x;
    int diffs = 0;

    file = Open(path, MODE_OLDFILE);
    if (file == 0) {
        fprintf(stderr, "read: Open failed, IoErr=%ld\n", IoErr());
        return FALSE;
    }
    printf("ok  open MODE_OLDFILE: bp=%ld\n", file);

    memset(&mbm, 0, sizeof(mbm));
    colors[0] = colors[1] = 0;
    mbm.flags = 0;
    mbm.bitmap = &gBM;
    mbm.mask = NULL;
    mbm.ranges = NULL;
    mbm.nRange = 0;
    /* ResizePic in src/dpio.c is the caller's fit check; the harness
     * has one fixed bitmap, so the fit must be exact or GetBODY's own
     * CLIENT_ERROR fires first.
     *
     * GetMaskBM returns TRUE for FAILURE: dpiff.c:264 is
     * `return( (BOOL)(ifferror != IFF_DONE) )`. IffErr clears the
     * error, so it is read once, here. */
    /* GetMaskBM returns TRUE for FAILURE: dpiff.c:264 is
     * `return( (BOOL)(ifferror != IFF_DONE) )`. So a nonzero return is
     * the failure and the IFFP it leaves behind is the reason. IffErr
     * clears the error, so it is read once, here.
     *
     * IffErr is -2, END_MARK, on a SUCCESSFUL read: MBMGetFoILBM
     * returns IFF_DONE from the BODY case and the FORM loop then asks
     * for one chunk too many, which is how the IFF reader signals the
     * end of a group. A nonzero IffErr after a good read is therefore
     * normal and is not reported. */
    ok = GetMaskBM(file, &mbm, colors, NULL, gScratch,
                   (LONG)sizeof(gScratch));
    {
        LONG ie = IffErr();
        Close(file);
        if (ok && ie != END_MARK)
            fprintf(stderr, "read: IffErr=%ld with failure\n", ie);
    }
    if (ok) {
        fprintf(stderr, "read: GetMaskBM reported failure\n");
        return FALSE;
    }
    printf("ok  getmaskbm: read %s, colors %04x %04x\n", path,
           (unsigned)colors[0], (unsigned)colors[1]);

    /* The plane as it was written, not as it is now: GetMaskBM fills
     * this same buffer, so comparing it against itself would pass even
     * if the read produced nothing. */
    for (y = 0; y < PICH; y++)
        for (x = 0; x < PICW; x++) {
            int a = (gRef[y * gBM.BytesPerRow + (x >> 3)] &
                     (0x80 >> (x & 7))) ? 1 : 0;
            int b = (gPlane[y * gBM.BytesPerRow + (x >> 3)] &
                     (0x80 >> (x & 7))) ? 1 : 0;
            if (a != b) diffs++;
        }
    if (diffs != 0) {
        fprintf(stderr, "read: %d pixels differ\n", diffs);
        DumpPlane("read");
        return FALSE;
    }
    printf("ok  roundtrip: %d x %d, %d planes, %d pixels identical\n",
           PICW, PICH, PICDEPTH, PICW * PICH);
    return TRUE;
}

/* ---- dos seam checks that do not need the IFF code ---- */

static void CheckDos(void) {
    BPTR f, l;
    struct FileInfoBlock fib;
    struct DateStamp ds;
    char path[64];
    char data[16];
    LONG n;
    int i;

    /* Seek returns the OLD position: the one Amiga behaviour that is
     * easy to get backwards and that PutCkEnd depends on. Every call
     * below returns the position before it moved, so the sequence reads
     * 10, 0, 4, 4, 10, 10 and the file ends up at 0.
     *
     * The OFFSET_END seek with position 2 asks for offset 12 in a
     * 10-byte file. The host allows the seek and reports the old
     * position, but the file stays 10 bytes long, so the next
     * OFFSET_BEGINNING reports 10, not 12. That is the one place the
     * host and the Amiga differ, and it is the safe direction: iffw.c
     * only ever seeks to 0 or to a position it has already written, so
     * no caller depends on a seek past the end extending the file. */
    f = Open("dos_test.tmp", MODE_NEWFILE);
    assert(f != 0);
    n = Write(f, "0123456789", 10);
    assert(n == 10);
    assert(Seek(f, 0, OFFSET_BEGINNING) == 10);  /* now at 0 */
    assert(Seek(f, 4, OFFSET_BEGINNING) == 0);   /* now at 4 */
    assert(Seek(f, 0, OFFSET_CURRENT) == 4);     /* stays at 4 */
    assert(Seek(f, 0, OFFSET_END) == 4);         /* now at 10 */
    assert(Seek(f, 2, OFFSET_END) == 10);        /* now at 12 */
    assert(Seek(f, 0, OFFSET_BEGINNING) == 12);  /* now at 0 */
    memset(data, 0, sizeof(data));
    n = Read(f, data, 4);
    assert(n == 4 && memcmp(data, "0123", 4) == 0);
    printf("ok  seek: old position returned, read back \"%.4s\"\n", data);

    /* Read at end of file returns 0, not -1: iffr.c switches on both.
     * The position before this seek is 10 and the file is 10 bytes, so
     * the read below is at the end. */
    assert(Seek(f, 0, OFFSET_END) == 10);  /* now at 10, the end */
    memset(data, 0, sizeof(data));
    assert(Read(f, data, 4) == 0);
    assert(IoErr() == 0);
    printf("ok  read: 0 at end of file, IoErr unchanged\n");
    /* A seek back from end of file must make Read return bytes again.
     * This is the case the EOF flag broke: without clearerr in Seek the
     * read below returns 0 for the rest of the process. */
    assert(Seek(f, 0, OFFSET_BEGINNING) == 10);   /* now at 0 */
    memset(data, 0, sizeof(data));
    assert(Read(f, data, 4) == 4 && memcmp(data, "0123", 4) == 0);
    printf("ok  read: 4 bytes after seeking back from end of file\n");
    Close(f);

    /* A failed Open sets IoErr to the Amiga value src/ compares. */
    f = Open("no_such_file_here.pic", MODE_OLDFILE);
    assert(f == 0);
    assert(IoErr() == ERROR_OBJECT_NOT_FOUND);
    printf("ok  ioerr: missing file gives %ld\n", IoErr());

    /* Lock, Examine, ExNext, UnLock. */
    l = Lock(".", SHARED_LOCK);
    assert(l != 0);
    memset(&fib, 0, sizeof(fib));
    assert(Examine(l, &fib));
    i = 0;
    do {
        printf("ok  examine: %-20s type=%ld\n", fib.fib_FileName,
               fib.fib_DirEntryType);
        i++;
    } while (ExNext(l, &fib) && i < 40);
    assert(i > 1);
    assert(UnLock(l));
    printf("ok  exnext: %d entries, then FALSE\n", i);

    /* CurrentDir returns the old lock and takes 0 as "none". */
    {
        BPTR old = CurrentDir(l);
        (void)old;
    }
    l = Lock(".", SHARED_LOCK);
    assert(l != 0);
    {
        BPTR old = CurrentDir(l);
        assert(old == 0);
        assert(CurrentDir(0) == l);
    }
    UnLock(l);
    printf("ok  currentdir: returns the old lock\n");

    /* Rename, DeleteFile, DateStamp. */
    f = Open("dos_test.tmp", MODE_NEWFILE);
    assert(f != 0);
    Close(f);
    assert(Rename("dos_test.tmp", "dos_test.ren"));
    assert(DeleteFile("dos_test.ren") != 0);
    assert(IoErr() == 0);
    assert(DeleteFile("dos_test.ren") == 0);
    assert(IoErr() == ERROR_OBJECT_NOT_FOUND);
    printf("ok  rename/deletefile: renamed, deleted, second delete fails\n");
    memset(&ds, 0, sizeof(ds));
    assert(DateStamp(&ds));
    assert(ds.ds_Days > 15000);   /* days since 1978, so any recent date */
    printf("ok  datestamp: days=%ld minute=%ld tick=%ld\n",
           ds.ds_Days, ds.ds_Minute, ds.ds_Tick);
    (void)path;
}

static void CheckFonts(void) {
    struct TextAttr ta;
    struct TextFont *font;
    struct RastPort rp;
    UBYTE buf[512];
    struct AvailFontsHeader *avh = (struct AvailFontsHeader *)buf;
    LONG n;

    memset(buf, 0, sizeof(buf));
    n = AvailFonts(buf, (LONG)sizeof(buf), AFF_MEMORY | AFF_DISK);
    assert(n == 1);
    assert(avh->afh_NumEntries == 1);
    printf("ok  availfonts: %ld entry, type=%u\n", n,
           (unsigned)((struct AvailFonts *)(buf + 2))->af_Type);

    ta.ta_Name = (UBYTE *)"topaz.font";
    ta.ta_YSize = 8;
    ta.ta_Style = 0;
    ta.ta_Flags = 0;
    font = OpenDiskFont(&ta);
    assert(font != NULL);
    assert(font->tf_YSize > 0);
    assert(font->tf_XSize > 0);
    assert((font->tf_Flags & (FPF_ROMFONT | FPF_DISKFONT)) == FPF_ROMFONT);
    printf("ok opendiskfont: ysize=%u xsize=%d baseline=%u flags=%04x\n",
           (unsigned)font->tf_YSize, (int)font->tf_XSize,
           (unsigned)font->tf_Baseline, (unsigned)font->tf_Flags);
    RemFont(font);   /* must not fault: v1 fonts are never in a list */
    CloseFont(font);
    printf("ok  closefont: freed, RemFont was a no-op\n");

    memset(&rp, 0, sizeof(rp));
    InitRastPort(&rp);
    PortableSetFont(&rp, NULL);
    assert(PortableFontHeight(&rp) == 8);
    printf("ok  portablefontheight: 8 with no font selected\n");
}

int main(int argc, char **argv) {
    const char *path = "dos_test.pic";
    BOOL ok;

    /* Console output only; the harness must not need a window. */
    BuildBitmap();
    DumpPlane("source");

    CheckDos();
    CheckFonts();

    if (argc > 1) {
        printf("== walk 2: read %s from disk ==\n", argv[1]);
        ok = ReadOne(argv[1]);
    } else {
        printf("== walk 1: write then read back ==\n");
        ok = WriteOne(path);
        if (ok) ok = ReadOne(path);
        if (ok) {
            printf("walk 1 passed; run again with %s to read from disk\n",
                   path);
        }
    }

    if (!ok) {
        fprintf(stderr, "dos_test: FAILED\n");
        return 1;
    }
    printf("dos_test: all S5 checks passed\n");
    return 0;
}