# Design

## HTTP API

The server prints a URL with a per-process token in its fragment. The client removes the fragment from the address bar and sends the token in `X-Torito-Token`. `POST /api/session` exchanges it for an HttpOnly, SameSite=Strict cookie scoped to `/api/events`; the event stream uses that cookie. All other API calls require the header. JSON errors have an `error` field.

- `POST /api/load`: multipart `binary` and `args` (JSON array of strings); the whole request is limited to 32 MiB.
- `POST /api/run`: JSON `{ "seconds": 60 }`, zero means unlimited.
- `POST /api/pause`, `/api/resume`, `/api/stop`: empty JSON objects.
- `POST /api/stdin`: JSON `{ "input": "..." }`.
- `GET /api/status`: state, error, and latest inventory snapshot.
- `GET /api/events`: SSE, with monotonic event IDs, `Last-Event-ID` on reconnect, and `dropped` messages when the requested history has expired. `after` can specify an initial sequence.

The event buffer holds 10,000 entries and streams batches of at most 500. The browser also retains at most 10,000 and renders only visible rows. Output and registry observations are drawn from this same bounded history and can therefore expire.

## Threads and data

HTTP commands are serialized. One worker owns the running scheduler; only Torito's documented thread-safe pause, resume, stop, stdin, and state methods are called concurrently. Event callbacks append under a mutex. Resource getters are called after load and after the scheduler returns, never concurrently with execution; the UI labels this as the last snapshot. Torito exposes loaded module ranges, currently open handles, and loaded files, not a complete history of every file touched. Registry activity is shown only from categorized events; there is no public registry inventory. Events and descriptions can be truncated by Torito.

## Security

The listener binds only IPv4 loopback on an ephemeral port. Host must exactly match the loopback address and port; an Origin, if present, must match the HTTP origin. API requests require a random 256-bit token, and the URL fragment is not sent in HTTP requests. Static content has a restrictive CSP and untrusted guest strings are rendered as text. Uploads are written under a server-created private directory with a fixed server-selected name and copied to Torito's temporary VFS. No API accepts a host path. Files are removed on normal termination or SIGINT/SIGTERM. Torito is not a sandbox; local users with access to the process or its printed token are within the trust boundary. A forced kill or crash can leave temporary files.

## Debugger

Inspection, snapshots and edits are accepted only while the engine reports paused, under the session mutex, matching the pattern Torito's own tests use. Register, memory and branch edits are validated on the server. Argument and return overrides are accepted only at an API stop, because Torito queues them without checking. Addresses travel as hexadecimal strings. Breakpoints are limited to 256 and snapshots to 4.

## Call patches

A patch puts breakpoints on a call and on the instruction after it. Torito delivers breakpoint events on the execution thread before it parks, so the server writes the arguments or the return value there and resumes. Patches are stored as image offsets, so they survive relocation, and are dropped when a different program is loaded. User breakpoints at the same address still stop.

A patched jump has no instruction after it to stop on. When it runs, the server reads the return address from the stack, breaks there and replaces the return value once the stack pointer matches.

## API comments

The server names a call or jump target through the engine's export lookup, following an import pointer or one jump thunk. Argument labels come from scanning back over the instructions before the call, so they are a hint: values assigned through another register or across a branch are not followed. When execution is stopped on the call, values are read from registers and the stack.

## Artifacts

Dump and file callbacks store bytes in the private directory under server-chosen identifiers. The guest path or dump address is kept as a label only. The store is capped at 64 items and 16 MiB, cleared on load and exit, and served as an attachment.

## Hooks

A saved hook is an override script per API, joined into the user script for the next load. Built-in hook files are never modified.
