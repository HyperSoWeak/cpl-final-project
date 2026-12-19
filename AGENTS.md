# AGENTS.md

C++23 terminal food-ordering app (course final project). The official rules are in `docs/` (PDF).

## Hard rules (any violation = whole team gets 0)

- C++ only, up to C++23. No other languages, no FFI.
- C++ standard library only. No third-party libraries, including header-only ones.
  - Exception: GoogleTest, and only inside `tests/`. The `app` binary must never include or link gtest.
- No compiler extensions (no inline `asm`, no GNU-specific features).
- No OS APIs: no `<unistd.h>`, `<termios.h>`, `<sys/ioctl.h>`, `<windows.h>`, `<conio.h>`, `_getch()`, etc.
- No external programs: no `std::system()` (not even `"clear"` / `"cls"`).
- No network, sockets, HTTP, or databases. Must run fully offline.
- UI: standard I/O (`std::cin` / `std::getline` / `std::cout`) + ANSI escape sequences only.
- Persistence: `<fstream>` + `<filesystem>` only.
- Code adapted from external sources must cite the source in a comment.

## Build & test

- Linux / macOS: `make && make test`
- Any platform: `cmake -B build && cmake --build build && ctest --test-dir build --output-on-failure`
- Windows: `.\build.ps1 build`

Code must compile without warnings under `-std=c++23 -Wall -Wextra -Wpedantic`.

## Conventions

- Headers in `include/` (`.hpp`), implementations in `src/`. Keep `src/main.cpp` thin so logic is testable from `tests/`.
- Source and data files: UTF-8 without BOM.
- Build paths with `std::filesystem::path` and `/`; never hard-code `/` or `\` separators.
- When reading text files, strip a trailing `\r` (Windows CRLF).
