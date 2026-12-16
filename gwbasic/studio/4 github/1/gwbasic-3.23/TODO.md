# TODO & Roadmap — cruzjomx/gwbasic

## Completed
- [x] Clean-room C99 interpreter (`main.c`, `lexer.c`, `parser.c`, `exec.c`) compatible with GW-BASIC 3.23
- [x] Full-screen console (`screen.c`) with `F1`–`F10` macro bar, CGA colors, and `INKEY$`
- [x] Bidirectional line-by-line and page-by-page scrolling editor for long `LIST` listings
- [x] Automatic window resize reflow (`SIGWINCH` on POSIX / `WINDOW_BUFFER_SIZE_EVENT` on Windows)
- [x] Sequential file I/O (`#1`–`#15`), `FILES`/`KILL`/`NAME`, and authentic tokenized binary `SAVE`/`LOAD`
- [x] CGA graphics (`SCREEN 1/2`, `LINE`, `CIRCLE`, `PAINT`, `DRAW`) and audio (`BEEP`, `SOUND`, `PLAY`) via SDL2
- [x] Complete tactical RPG `vanguard.bas` (~62 KB) with safe auto-initialization of `VANGUARD.HIS`
- [x] Cross-platform support for **Linux**, **macOS**, and **Windows** (MinGW/MSVC + `build_windows.bat` + `NO_SDL2=1`)
- [x] Full English documentation (`README.md`, `INSTALL.md`, `DOCS.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, `LICENSE` GPL-3.0) and multi-OS GitHub Actions CI

---

## Publishing Checklist for https://github.com/cruzjomx

1. Create an empty repository named **`gwbasic`** at `https://github.com/new` (do not initialize README or LICENSE).
2. Inside the extracted `gwbasic-3.23` directory, run:
   ```bash
   git init
   git branch -M main
   git add .
   git commit -m "Initial release: GW-BASIC 3.23 cross-platform (Linux/macOS/Windows)"
   git remote add origin https://github.com/cruzjomx/gwbasic.git
   git push -u origin main
   ```
3. (Optional) Tag the first release for GitHub Releases:
   ```bash
   git tag -a v3.23.0 -m "GW-BASIC 3.23 Cross-Platform (C) 2026 JCV"
   git push origin v3.23.0
   ```

---

## Future Enhancements
- [ ] Random-access file I/O (`FIELD`, `GET`, `PUT`, `LSET`, `RSET`, `CVI/CVS/CVD`, `MKI$/MKS$/MKD$`)
- [ ] Graphics viewport mapping statements (`VIEW`, `WINDOW`, `PMAP`)
- [ ] Hardware-style sprite blitting (`GET (x1,y1)-(x2,y2), array` / `PUT (x,y), array`) in `SCREEN 1/2`
- [ ] Timer interrupt events (`ON TIMER(n) GOSUB`, `TIMER ON/OFF/STOP`)
- [ ] Automated per-statement regression test suite in CI (`tests/`)
