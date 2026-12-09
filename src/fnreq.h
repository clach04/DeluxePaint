/** fnreq.h ******************************************************************/
/*                                                                           */
/* A module that opens and handles a file name requester.                    */
/*                                                                           */
/*                                                                           */
/*****************************************************************************/

/* Error values returned :*/
#define	FN_OK		0
#define FN_Cancel 	1
#define FN_NoSuchDrawer 2

#ifdef PORTABLE_HOST
/* fnreq.h declares no prototype for FN_Request, so dpio.c calls it
 * unprototyped. On the 32-bit m68k that passed pointers and NULLs
 * harmlessly; on Win64 the compiler stores the NULL arguments with
 * 32-bit movl (objdump of DoFnReq) and the callee reads stack garbage
 * in the high halves - measured as cancelverb=0x7ffd00000000 reaching
 * strlen in FN_Request (Save As segfault, Load/Save hang by luck).
 * A correct prototype makes the caller pass full-width pointers. The
 * K&R definition in fnreq.c is unchanged. */
struct Window;
extern BOOL FN_Request(struct Window *w, SHORT x, SHORT y,
    UBYTE *drawername, UBYTE *filename, UBYTE *extension,
    UBYTE *title, UBYTE *cancelverb, UBYTE *doverb);
#endif
