# Torito UI

A local web interface for running Windows binaries with Torito and watching its events. Torito is not a sandbox.

Usage is described in the [wiki](https://github.com/ToritoAgency/ToritoUI/wiki).

Build dependencies: CMake, a C++20 compiler, Node.js/npm, nlohmann/json, OpenSSL, Lua 5.4, Capstone 5 and Unicorn 2. Torito's CMake build can fetch its other dependencies; cpp-httplib is fetched by this project.

```sh
cd web
npm ci
npm run build
cd ..
cmake -S . -B build -DTORITO_SOURCE_DIR=/path/to/Torito
cmake --build build -j3
./build/torito-ui
```

Optionally start with `./build/torito-ui --vfs DIR` to use an existing virtual filesystem. Guest `C:\\` maps to `DIR/C/`; place the required Windows system DLLs in the appropriate guest directories there. Without this option, each engine uses a temporary VFS. The load screen can pick another VFS folder (one with a `C` folder inside) or go back to a temporary one. Files the guest writes into a folder stay there. Loading a program copies it into the VFS as `C:\Windows\Temp\torito-ui-upload.exe`, replacing the previous upload.

Use `--hooks DIR` to keep hook overrides in a directory of your choice; otherwise they live in the server’s private temporary directory. Overrides take effect on the next load. Lua hooks are code you write for your own machine.

The first start asks you to choose a password on the terminal. Then open `http://127.0.0.1:8080/` and sign in; the browser stays signed in until you change the password with `--reset-password`. Use `--port N` for another port. Only a salted hash of the password is stored, in `~/.config/torito-ui/login`. Without `TORITO_SOURCE_DIR`, CMake finds an installed Torito package; set `TORITO_HOOKS_DIR` if its hooks are outside the configured installation data directory. Stop the server with Ctrl+C. Arguments are entered one per line.

The load screen sets the folder and file name the program is dropped as, `%TEMP%` and `torito-ui-upload.exe` by default.

A program started from the UI stops just before it exits, so snapshots can still be restored; resume to let it end. An unhandled exception pauses on the faulting instruction in the same way. The status shows which of the two it is.

The disassembly names the API behind each call and jump, and labels the instructions that set its arguments. Parameter names come from a table of common APIs in `server/Annotate.cpp`.

In the debugger, right-click a `call`, or a `jmp` that leaves the program, to override its return value or patch its arguments; the patch applies each time the call runs and is kept when you load the same program again. "Go to address" accepts an address, `entry` or `+offset`, and right-clicking a return address on the stack shows the call that made it. While paused you can double-click registers and memory bytes to edit them and force the current conditional jump. "Pause on unpack" stops when a program unpacks itself. Files it writes and memory dumps appear under Artifacts, up to 64 items and 16 MiB, and are removed on the next load.

ToritoUI needs a Torito version with `Engine::SetPauseOnCrash` that keeps register writes made while paused.

Run checks with `ctest --test-dir build --output-on-failure`, `npm run check` and `npm run build` in `web/`.

## Releases

`.github/workflows/release.yml` runs only for a release, or by hand from the Actions tab. Pushing a tag `vX.Y.Z` that matches the version in `CMakeLists.txt` builds it and creates a draft release with a Linux x86_64 package and the matching source of Torito, Capstone and Unicorn. Nothing is public until you publish the draft. Unpack the package anywhere and run `bin/torito-ui`; it needs OpenSSL 3.

The workflow builds against Torito's highest version tag, so release Torito first. It skips the call and patching tests, which need Windows DLLs, so run those locally before tagging.

## Versions

The footer shows the ToritoUI version, set in `CMakeLists.txt`, and the version of the Torito library it was built against.

## Development

The HTTP service is split into authentication, route registration, session state, and startup under `server/`;
headers live in `server/include/torito-ui/`. The web client keeps transport, shared types and stores in
`web/src/`, with panels in `web/src/components/`. Global CSS defines theme tokens and shared primitives.

Format server files with `clang-format -i server/*.cpp server/include/torito-ui/*.hpp`. From `web/`, run
`npx prettier --write 'src/**/*.{ts,svelte,css}' .prettierrc.json`; use `--check` to verify formatting.
The security test checks the Linux kernel socket tables, so it requires `/proc/net/tcp` and `/proc/net/tcp6`.

Test programs are generated at build time with Torito's `PeFixtureBuilder`.
