[README.md](https://github.com/user-attachments/files/36460752/README.md)
# GW-BASIC 3.23 (Linux / macOS / Windows)

A clean-room **C99** implementation of the classic **Microsoft GW-BASIC 3.23** interpreter, featuring a full-screen interactive console, bidirectional scrolling editor over `LIST`, automatic terminal resize handling, CGA graphics (`SCREEN 1` / `SCREEN 2` via SDL2), and synthesized audio (`BEEP`, `SOUND`, `PLAY` MML).

Author: **JCV** ([github.com/cruzjomx](https://github.com/cruzjomx)) — PhD. Engineer Systems.

---

## Key Features

- **Cross-Platform Native Builds:** compiles cleanly with zero warnings (`-std=c99 -Wall -Wextra -Werror`) on **Linux**, **macOS** (Apple Silicon & Intel), and **Windows** (MinGW-w64, MSYS2, and MSVC `cl.exe`).
- **Full-Screen GW-BASIC Editor:**
  - Classic `F1`–`F10` function key bar (`KEY ON` / `KEY OFF` / `KEY`).
  - Line-by-line (`Up` / `Down`) and page-by-page (`PgUp` / `PgDn`) bidirectional scrolling to edit any line after running `LIST`.
  - Automatic layout reflow on terminal resize (`SIGWINCH` on Linux/macOS and `WINDOW_BUFFER_SIZE_EVENT` on Windows).
- **Complete GW-BASIC 3.23 Engine:**
  - Data types `%` (int16), `!` (float), `#` (double), `$` (255-byte string), `DEFINT`/`DEFSNG`/`DEFDBL`/`DEFSTR`, multi-dimensional `DIM`, `OPTION BASE`, `DEF FN`, `DATA`/`READ`/`RESTORE`, and `PEEK`/`POKE`.
  - Full control flow (`FOR..NEXT`, `WHILE..WEND`, `GOSUB..RETURN`, `ON..GOTO/GOSUB`, `ON ERROR GOTO`, `RESUME`).
  - Authentic tokenized binary `.BAS` format (`SAVE` / `LOAD`) as well as plain ASCII (`SAVE "prog.bas", A`).
- **CGA Graphics & Audio:**
  - `SCREEN 0` (80×25 text), `SCREEN 1` (320×200×4 CGA palettes), `SCREEN 2` (640×200×2).
  - `PSET`, `PRESET`, `LINE`, `CIRCLE`, `PAINT`, `DRAW`, `POINT` via **SDL2**, plus `BEEP`, `SOUND`, and `PLAY` (MML) with native Win32 `Beep()` fallback when built with `NO_SDL2=1`.
- **Included RPG Game (`vanguard.bas`):**
  - Complete tactical sci-fi RPG (~62 KB) featuring 6 sectors, turn-based combat, terminal hacking, gear forging, save files (`VANGUARD.SAV`), highscores (`VANGUARD.HIS`), and optional CGA radar (`SCREEN 1`).

---

## Quick Start

```bash
git clone https://github.com/cruzjomx/gwbasic.git
cd gwbasic
```

### Linux (Ubuntu / Debian)
```bash
sudo apt install -y build-essential pkg-config libsdl2-dev
make
./gwbasic vanguard.bas
```

### macOS
```bash
xcode-select --install
brew install sdl2 pkg-config
make
./gwbasic vanguard.bas
```

### Windows
```bat
build_windows.bat
gwbasic.exe vanguard.bas
```

> Text-only / headless mode without SDL2 on Linux/macOS: `make NO_SDL2=1`. On Windows, `build_windows.bat` automatically uses SDL2 if found or falls back to native Win32 Console + `Beep()` with zero external dependencies.

---

## Repository Structure

| File | Description |
| :--- | :--- |
| `basic.h` | System constants, 3.23 token table, state structs, and prototypes |
| `main.c` | CLI entry point, startup banner, and REPL loop |
| `screen.c` | VT/CP437 console, raw input, scrolling editor, `INKEY$`, and resize handler |
| `lexer.c` | GW-BASIC lexical analyzer and reserved keyword table |
| `parser.c` | Expression evaluator, built-in functions, and L-value assignment |
| `exec.c` | Statement execution engine, control stacks, error trapping, and commands |
| `files.c` | Sequential file I/O, `FILES`, tokenized binary and ASCII `LOAD`/`SAVE` |
| `graphics.c` | CGA framebuffer and square-wave audio in SDL2 (plus `GWBASIC_NO_SDL2` fallback) |
| `Makefile` | Auto-detection for Linux, macOS, and Windows/MinGW + `NO_SDL2=1` target |
| `build_windows.bat` | One-step Windows build script for MinGW-w64 GCC and MSVC `cl.exe` |
| `vanguard.bas` | Full tactical RPG game (~62 KB) |
| `VANGUARD.HIS` | Default Vanguard highscore table (auto-created if missing) |
| `tests/` | Sample BASIC test programs (`ahorcado.bas`, `hoja2d.bas`, `grafico.bas`) |

---

## Documentation

- **[INSTALL.md](INSTALL.md)** — Detailed installation guide per operating system and troubleshooting.
- **[DOCS.md](DOCS.md)** — User manual, GW-BASIC language reference, internal architecture, and `vanguard.bas` guide.
- **[TODO.md](TODO.md)** — Roadmap and GitHub release checklist.
- **[CHANGELOG.md](CHANGELOG.md)** — Release history.
- **[CONTRIBUTING.md](CONTRIBUTING.md)** — Contributor guidelines.
- **[LICENSE](LICENSE)** — GNU General Public License v3.0.

(c) 2026 JCV
