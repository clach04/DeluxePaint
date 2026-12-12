Step 3 (S4 input) needs WndProc to feed the message port, but Wait blocks
the thread that WndProc must run on. Two options:

A. A pump thread that runs GetMessage/DispatchMessage while the main thread
   sits in Wait.
B. No thread: Wait calls PeekMessage/DispatchMessage itself before blocking
   on the port events.

Chosen: B.

Reasons:
- The host is single-threaded everywhere else (input.c's Forbid/Permit are
  no-ops precisely because there is nothing to exclude). A thread would make
  that comment false and introduce a real race on the port table.
- src/ is Amiga-shaped and single-threaded; the port's Wait is the only
  blocking point. Pumping there keeps one thread.
- A pump thread would also need to own the DIB present path, since
  PresentWindow runs on the thread that paints.

Consequence: Wait must not block indefinitely while messages are pending. It
drains the queue, then waits on the port events with a bounded timeout so the
window stays responsive (WM_PAINT, WM_CLOSE).

Rejected: a timer-based pump (WM_TIMER) - it adds a second wakeup source and
still needs a message loop.