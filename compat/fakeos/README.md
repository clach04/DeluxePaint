# fakeos: stub Amiga headers for host syntax checks

Empty or near-empty stand-ins for the NDK headers `src/` includes, plus
`amiga-stubs.h` (force-included) carrying the typedefs, constants and
struct layouts the sources actually touch.

    ./tools/hostcheck.sh          # or: make hostcheck

Not ABI-accurate, not linkable. Struct layouts are reverse-engineered
from the call sites and the positional initializers, so field ORDER is
the part that matters; sizes are padded to whatever compiles.

When a real NDK appears, point HOSTINCLUDE at it and delete this dir.
