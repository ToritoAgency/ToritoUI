<div align="center">

<br><br>

<img src=".github/assets/icon.svg" width="96" alt="">

<br><br>

<img src=".github/assets/title.svg" width="600" alt="Torito UI">
<br>
<img src=".github/assets/tagline.svg" width="700" alt="The official UI for the Torito platform.">

<br><br>

<a href="https://github.com/ToritoAgency/ToritoUI/actions/workflows/release.yml"><img src="https://img.shields.io/github/actions/workflow/status/ToritoAgency/ToritoUI/release.yml?label=build&style=flat-square&labelColor=2b2f33" alt="Build"></a>
<img src="https://img.shields.io/badge/status-in_development-505760?style=flat-square&labelColor=2b2f33" alt="Status: in development">
<img src="https://img.shields.io/badge/C%2B%2B-20-505760?style=flat-square&labelColor=2b2f33" alt="C++20">
<img src="https://img.shields.io/badge/platform-linux_x86__64-505760?style=flat-square&labelColor=2b2f33" alt="Platform: Linux x86_64">
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--2.0--only-505760?style=flat-square&labelColor=2b2f33" alt="License: GPL-2.0-only"></a>

[Wiki](https://github.com/ToritoAgency/ToritoUI/wiki)

<br>

</div>

ToritoUI is the official UI for [Torito](https://github.com/ToritoAgency/Torito). It runs in your browser: load a Windows program, run
it, stop it where you like, change what it sees and watch what it does.

## Overview

| | |
|---|---|
| Execution | Run, pause, step and step to the next API call; held at exit and on a crash |
| Disassembly | API names and argument comments |
| Patching | Return values and arguments on calls and jumps, registers, flags and memory |
| Breakpoints | APIs, addresses, TLS callbacks and unpacking |
| Snapshots | Capture the program state and return to it |
| Hooks | Edit or wrap Torito's API hooks in Lua |
| Artifacts | Download files the program wrote and memory dumps |

## Building

You need CMake, a C++20 compiler, Node.js 18 or newer, nlohmann/json, OpenSSL, Lua 5.4, Capstone 5, Unicorn 2 and
a Torito source tree.

```bash
cd web && npm ci && npm run build && cd ..
cmake -S . -B build -DTORITO_SOURCE_DIR=/path/to/Torito
cmake --build build --parallel
./build/torito-ui
```

The first start asks you to choose a password. Then open `http://127.0.0.1:8080/` and sign in. The server listens on
your machine only.

See [Getting started](https://github.com/ToritoAgency/ToritoUI/wiki/Getting-started) for the options and for
[preparing the file system](https://github.com/ToritoAgency/ToritoUI/wiki/Virtual-file-system) that real programs need.

To build against an installed Torito package instead, leave out `TORITO_SOURCE_DIR`, and set `TORITO_HOOKS_DIR` if
its hooks are not under the installation data directory.

## Development

The server is in `server/`, the Svelte and TypeScript page in `web/src/`.

```bash
TORITO_VFS=/path/to/vfs ctest --test-dir build --output-on-failure
cd web && npm run check && npx prettier --check 'src/**/*.{ts,svelte,css}'
```

The call and patching tests need `TORITO_VFS`, a folder with the Windows DLLs. C++ follows `.clang-format`.

A release is built when a `vX.Y.Z` tag is pushed, matching the version in `CMakeLists.txt`. It uses Torito's highest
version tag, so release Torito first. The release holds the ToritoUI package, the Torito library it was built with
and their checksums.

## License

Copyright (C) 2026 Christian Leone. ToritoUI is free software under the GNU General Public License, version 2 only ([GPL-2.0-only](LICENSE)).

## Third party

| Component | License |
|---|---|
| [Torito](https://github.com/ToritoAgency/Torito) | GPL-2.0 |
| [Unicorn](https://github.com/unicorn-engine/unicorn) | GPL-2.0 |
| [Capstone](https://github.com/capstone-engine/capstone) | BSD-3-Clause |
| [cpp-httplib](https://github.com/yhirose/cpp-httplib) | MIT |
| [nlohmann/json](https://github.com/nlohmann/json) | MIT |
| [OpenSSL](https://www.openssl.org/) | Apache-2.0 |
| [Lua](https://www.lua.org/) | MIT, © Lua.org, PUC-Rio |
| [Svelte](https://svelte.dev/) | MIT |
| [CodeMirror](https://codemirror.net/) | MIT |
| [Instrument Sans](web/public/fonts/InstrumentSans-OFL.txt), [JetBrains Mono](web/public/fonts/JetBrainsMono-OFL.txt) | OFL-1.1 |

---

<div align="center">

[GPL-2.0-only](LICENSE) · [Wiki](https://github.com/ToritoAgency/ToritoUI/wiki)

</div>
