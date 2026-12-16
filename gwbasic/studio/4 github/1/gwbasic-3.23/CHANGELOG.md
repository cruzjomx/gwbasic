# Changelog

All notable changes to **GW-BASIC 3.23 Cross-Platform** are documented in this file.

## [3.23.0] - 2026-12-16
### Added
- Full cross-platform support for **Linux**, **macOS** (`__APPLE__` / `_DARWIN_C_SOURCE`), and **Windows** (`_WIN32` Win32 Console + VT + CP437 + `GetLocalTime` + `FindFirstFileA`).
- `build_windows.bat` build script with automatic detection of MinGW-w64 `gcc`, MSVC `cl.exe`, and SDL2.
- Optional `NO_SDL2=1` (`-DGWBASIC_NO_SDL2`) build mode with native Win32 `Beep()` sound fallback.
- Complete tactical RPG game `vanguard.bas` (~62 KB) with automatic initialization of `VANGUARD.HIS`.
- Full GitHub repository documentation (`README.md`, `INSTALL.md`, `DOCS.md`, `TODO.md`, `CONTRIBUTING.md`, GPL-3.0 `LICENSE`) and multi-OS `.github/workflows/ci.yml`.
- Copyright notice updated to `2026 JCV`.

### Improved
- Bidirectional scrolling in the full-screen editor after `LIST` (`Up`, `Down`, `PgUp`, `PgDn`) to edit programs of any length line by line.
- Automatic screen reflow on terminal resize (`SIGWINCH` and `WINDOW_BUFFER_SIZE_EVENT`) preserving wrapped lines and cursor position.
