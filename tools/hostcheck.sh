#!/bin/sh
# Host syntax check with stub Amiga headers. Same command as `make hostcheck`
# for hosts without make. See docs/audit/host-stub-headers.md.
#
# Exit 0 means every file parsed. Known source defects are reported per file
# and counted; they are tracked in docs/audit/portable-v1-plan.md.
HOSTCC=${HOSTCC:-gcc}
HOSTINCLUDE=${HOSTINCLUDE:-compat/fakeos}
fail=0
for f in src/*.c compat/*.c; do
  extra=""
  case "$f" in
    compat/lattice.c) extra="" ;;                    # includes stdio.h itself
    *) extra="-include $HOSTINCLUDE/printf-stub.h" ;;
  esac
  out=$("$HOSTCC" -fsyntax-only -Isrc -Icompat -I"$HOSTINCLUDE" -DDOWB \
    -include "$HOSTINCLUDE/amiga-stubs.h" \
    -include "$HOSTINCLUDE/__chip.h" $extra "$f" 2>&1)
  n=$(printf '%s\n' "$out" | grep -c "error:")
  if [ "$n" -gt 0 ]; then
    echo "FAIL $f ($n)"
    printf '%s\n' "$out" | grep "error:"
    fail=$((fail + 1))
  fi
done
if [ "$fail" -gt 0 ]; then
  echo "hostcheck: $fail file(s) with errors"
  exit 1
fi
echo "hostcheck OK"
