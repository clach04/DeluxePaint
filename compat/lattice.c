/* Lattice C runtime and missing-object replacements for the vbcc port.
 *
 * The original build (src/prism.txt) linked lfmult.o, bootit.o, lc.lib
 * and debug.lib, none of which are in the source drop.
 */

#include <exec/types.h>
#include <string.h>
#include <stdio.h>

/* 16.16 fixed-point multiply (originally lfmult.o, assembly). */
LONG LFMULT(a, b)
LONG a, b;
{
    return (LONG)(((long long)a * (long long)b) >> 16);
}

/* Lattice movmem: (from, to, length) -- note src-first argument order. */
void movmem(from, to, length)
char *from, *to;
unsigned length;
{
    memmove(to, from, length);
}

/* Lattice setmem: (ptr, length, value). */
void setmem(ptr, length, value)
char *ptr;
unsigned length;
int value;
{
    memset(ptr, value, length);
}

/* Lattice stcu_d: unsigned to decimal string, returns length.
 * The third (buffer length) argument is accepted but unused; callers
 * right-justify the result themselves (see dispnum.c strpad). */
int stcu_d(out, val, len)
char *out;
unsigned val;
int len;
{
    return sprintf(out, "%u", val);
}

/* Lattice stscmp: strcmp semantics. */
int stscmp(a, b)
char *a, *b;
{
    return strcmp(a, b);
}

/* Debug log to a file on the mounted project dir; flushed per line so
 * the trail survives a crash. Fixed arity: K&R callers pass all args on
 * the stack, extra ones are simply ignored by the format string. */
static FILE *dbglog;

void DbgLog(fmt, a, b, c, d, e, f)
char *fmt;
long a, b, c, d, e, f;
{
    long ds[3];		/* struct DateStamp: days, minutes, ticks (1/50s) */
    if (dbglog == NULL)
	dbglog = fopen("DRIVE:dpaint.log", "w");
    if (dbglog != NULL) {
	DateStamp(ds);
	fprintf(dbglog, "%ld.%02ld ", ds[1], ds[2]);
	fprintf(dbglog, fmt, a, b, c, d, e, f);
	fflush(dbglog);
    }
}

/* Serial debug output (originally debug.lib). No-op; route to DbgLog
 * when debugging. */
void KPrintF(fmt, a, b, c, d)
char *fmt;
long a, b, c, d;
{
}

/* BootIT lived in bootit.o (not in the source drop): DPaint's floppy
 * copy-protection check, run when not started from Workbench. No-op. */
void BootIT()
{
}
