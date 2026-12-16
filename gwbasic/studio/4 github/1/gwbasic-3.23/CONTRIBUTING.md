# Contributing Guide — cruzjomx/gwbasic

Contributions, bug reports, and Pull Requests at [github.com/cruzjomx/gwbasic](https://github.com/cruzjomx/gwbasic) are welcome!

## Style & Build Requirements

1. All interpreter source code must strictly target **C99** (`-std=c99`).
2. Changes must compile with **zero warnings** under:
   ```bash
   make clean && make CFLAGS="-std=c99 -Wall -Wextra -Werror -O2"
   make clean && make NO_SDL2=1 CFLAGS="-std=c99 -Wall -Wextra -Werror -O2"
   ```
3. Keep compatibility across **Linux**, **macOS**, and **Windows** (`_WIN32` and `__APPLE__`), guarding OS-specific APIs with `#ifdef`.
4. Do not commit compiled binaries or object files (`*.o`, `gwbasic`, `gwbasic.exe`).
5. All contributions are licensed under the project's **GNU GPL v3.0** license (`LICENSE`).

## Pull Request Workflow

1. Fork `https://github.com/cruzjomx/gwbasic` and create a feature branch (`git checkout -b feat/my-change`).
2. Build and test both with SDL2 enabled and with `NO_SDL2=1`.
3. Verify `tests/` and `vanguard.bas` run cleanly.
4. Update `DOCS.md` or `TODO.md` when adding new statements or commands.
5. Open a Pull Request targeting the `main` branch.

(c) 2026 JCV
