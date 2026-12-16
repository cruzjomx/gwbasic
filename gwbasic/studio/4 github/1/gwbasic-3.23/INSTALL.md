# Installation Guide — GW-BASIC 3.23 Cross-Platform

This manual explains step by step how to compile, install, and run **GW-BASIC 3.23** on **Linux**, **macOS**, and **Windows**, both with full **SDL2** graphics/audio and in standalone console mode (**without SDL2**).

---

## 1. Requirements

- A **C99**-compatible compiler (`gcc`, `clang`, or Microsoft Visual C++ `cl.exe`).
- **Optional (recommended for `SCREEN 1` / `SCREEN 2` and synthesized audio):** **SDL2** development libraries.
- An ANSI/VT100-capable terminal (any standard terminal on Linux/macOS, **Windows Terminal**, or **conhost** on Windows 10/11).

---

## 2. Clone the Repository

```bash
git clone https://github.com/cruzjomx/gwbasic.git
cd gwbasic
```

---

## 3. Linux Installation

### 3.1. Debian / Ubuntu / Linux Mint / Pop!_OS
```bash
sudo apt update
sudo apt install -y build-essential pkg-config libsdl2-dev
make
./gwbasic vanguard.bas
```

### 3.2. Fedora / RHEL / Rocky / AlmaLinux
```bash
sudo dnf install -y gcc make pkgconf-pkg-config SDL2-devel
make
./gwbasic vanguard.bas
```

### 3.3. Arch Linux / Manjaro
```bash
sudo pacman -S --needed base-devel pkgconf sdl2
make
./gwbasic vanguard.bas
```

### 3.4. Build Without SDL2 (Headless / SSH / Console Only)
```bash
make NO_SDL2=1
./gwbasic vanguard.bas
```

### 3.5. Optional System-Wide Install
```bash
sudo cp gwbasic /usr/local/bin/gwbasic
```

---

## 4. macOS Installation (Apple Silicon & Intel)

### 4.1. Install Apple Command Line Tools
```bash
xcode-select --install
```

### 4.2. Install SDL2 via Homebrew (Recommended)
```bash
brew install sdl2 pkg-config
```

### 4.3. Build & Run
The `Makefile` automatically detects `Darwin` and locates SDL2 via `pkg-config`, `/opt/homebrew` (Apple Silicon), `/usr/local` (Intel), or `/Library/Frameworks/SDL2.framework`.
```bash
make
./gwbasic vanguard.bas
```

### 4.4. Build Without SDL2 on macOS
```bash
make NO_SDL2=1
./gwbasic vanguard.bas
```

---

## 5. Windows Installation (Windows 10 / 11)

### Option A — Automated Script `build_windows.bat` (MinGW-w64 GCC or MSVC)

1. Open **Command Prompt (`cmd.exe`)** or **x64 Native Tools Command Prompt for VS** in the project directory.
2. If you downloaded SDL2 development libraries manually, optionally set `SDL2_DIR`:
   ```bat
   set SDL2_DIR=C:\SDL2
   ```
   *(If you use MSYS2 under `C:\msys64\mingw64` or `C:\msys64\ucrt64`, `build_windows.bat` detects SDL2 automatically.)*
3. Run:
   ```bat
   build_windows.bat
   ```
   - With SDL2 detected: builds `gwbasic.exe` with CGA graphics (`SCREEN 1`/`2`) and SDL2 audio.
   - Without SDL2: builds `gwbasic.exe` in native Win32 Console mode with `Beep()` audio (`-DGWBASIC_NO_SDL2`).
4. If built with SDL2, ensure `SDL2.dll` is in the same folder as `gwbasic.exe` (or in your `PATH`).
5. Launch the interpreter or game:
   ```bat
   gwbasic.exe
   gwbasic.exe vanguard.bas
   ```

### Option B — MSYS2 MinGW64 Shell (`make` + SDL2)

1. Install [MSYS2](https://www.msys2.org/) and open **MSYS2 MINGW64**.
2. Install packages:
   ```bash
   pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2 make pkgconf
   ```
3. Build and run:
   ```bash
   make
   ./gwbasic.exe vanguard.bas
   ```

---

## 6. Quick Verification

Run the included sample programs from the repository root:

```bash
./gwbasic tests/hoja2d.bas
./gwbasic tests/ahorcado.bas
./gwbasic tests/grafico.bas
./gwbasic vanguard.bas
```

*(On Windows, replace `./gwbasic` with `gwbasic.exe`.)*

---

## 7. Troubleshooting

| Issue | Probable Cause | Solution |
| :--- | :--- | :--- |
| `SDL2/SDL.h: No such file or directory` | SDL2 development headers are not installed | Install `libsdl2-dev` / `brew install sdl2` or build with `make NO_SDL2=1` |
| `Neither gcc nor cl was found` on Windows | Compiler not in `PATH` | Run inside **MSYS2 MINGW64** or **Developer Command Prompt for VS** |
| `gwbasic.exe` fails to start when linked with SDL2 | `SDL2.dll` not found at runtime | Copy `SDL2.dll` next to `gwbasic.exe` |
| `Illegal function call` on `SCREEN 1` | Binary built with `NO_SDL2=1` or headless environment | Rebuild with SDL2 in a graphical session; `vanguard.bas` catches this cleanly via `ON ERROR` |
| Box-drawing artifacts in legacy Windows console | Console font lacks CP437/VT glyphs | Use **Windows Terminal** or set `cmd.exe` font to **Consolas** or **Lucida Console** |
