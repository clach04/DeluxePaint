# AGENTS.md

ASCII-FIRST HARD RULE:
Use 7-bit ASCII for all agent-authored instructions, code comments, logs, and prose.

UTF-8 EXCEPTION:
Allow non-ASCII only when the file's data semantics require it
(e.g., person/place names, translations, fixtures, external-source text).
Do not alter existing non-ASCII data unless explicitly asked.

For each task, decide whether to continue this session or start fresh. Optimize for quality first, cost second. State your decision and reason before starting

Be ultra-concise and precise across all outputs. Prefer brevity over grammar.
Grill-ask rounds are the exception (hash:fe4d3708): `ask_user_question`
bodies and option descriptions carry enough detail for the user to choose
without a follow-up "explain more" round. Brevity still applies to prose
outside those cards.

If anything is unclear, ask a question before implementing.

Prefer assertions with descriptive messages over try/catch.
Use explicit type checks with no silent fallbacks; log actual vs expected types.
Add TODO comments only for unresolved assumptions that affect correctness.
Fail fast on unexpected input; log full technical context, but redact secrets.
Include stack trace plus semantic context (example: "Failed at model comparison step 2/5").
Use trace-level logs for major steps when debugging is enabled.

NEVER `git push` without explicit user confirmation, each and EVERY time.
NEVER `git commit` unless explicitly asked by the user.
NEVER use `git add -A` or `git add .`; always list files explicitly in `git add`.

set path using setenv.bat to setpathto gcc

## Debug/test techniques (measured on this host)

Probes are test-only .c files in build/ (gitignored), linked with the
host objects from /tmp/build-host-objs.txt (written by
tools/build-host.sh). Never put probes in the tree.

    gcc -mwindows -O1 -o build/probe.exe @/tmp/build-host-objs.txt \
        build/probe.c -lgdi32 -luser32

- Constructor thread: __attribute__((constructor)) starts a thread;
  Sleep(3000), FindWindowA("DeluxePaintPortable", NULL) (class, not
  title), PostMessage WM_COMMAND/WM_KEYDOWN, then log IsWindow +
  IsHungAppWindow + SendMessageTimeout(WM_NULL). One menu id per run:
  a crash kills the process. Env var DP_PROBE selects id or K<hex VK>.
- Clean quit signature: no post-check line + exit 0 (main thread
  exit() kills the probe thread mid-Sleep after WM_CLOSE/Quit).
  Hang signature: alive + WM_NULL ok + ignores WM_CLOSE and Quit.
- Crash location: gdb -batch -ex "set environment DP_PROBE=<id>" \
  -ex run -ex bt build/probe.exe . Builds have no -g; recompile the
  one src file with -g -O0 into build/dbg/ and link it in place of
  host-objs/src/<name>.o to get file:line. objdump -d on the .o shows
  ABI faults (e.g. 32-bit movl stores from unprototyped calls).
- Menu state: GetMenu + GetMenuItemInfoA(MIIM_STATE) per top-level
  item (state 0x3 = disabled+grayed). Rebuild events (SetMenuStrip)
  reset states and can mask enable bugs.
- Pixels: capture client with BitBlt to a compatible bitmap +
  GetDIBits (BITMAPINFO fields are under bmiHeader), diff bytes.
- timeout(1) exit 124 = still running when killed (hang);
  139 = segfault. Tool calls cap at 60s: keep runs short, one or two
  probe runs per bash call, kill strays with taskkill //IM probe.exe //F.
