# Technical Reference & User Manual — GW-BASIC 3.23

**(C) 2026 JCV | Clean-Room C99 Implementation**

---

## 1. Interpreter & Full-Screen Editor Usage

### 1.1. Execution Modes
- **Interactive REPL:**
  ```bash
  ./gwbasic
  ```
- **Load and run a `.BAS` program immediately:**
  ```bash
  ./gwbasic vanguard.bas
  ```

### 1.2. Editor Keyboard Shortcuts
| Key | Action |
| :--- | :--- |
| `Up` / `Down` | Moves cursor row-by-row and continuously scrolls through the entire `LIST` history |
| `PgUp` / `PgDn` | Scrolls up or down by one full viewport page |
| `Left` / `Right` / `Home` / `End` | Horizontal cursor navigation on the active line |
| `Insert` / `Delete` / `Backspace` | Toggle insert/overwrite mode and delete characters |
| `Enter` | Submits/updates the edited BASIC line under the cursor and advances downward |
| `F1` – `F10` | Classic function-key macros: `1 LIST`, `2 RUN`, `3 LOAD"`, `4 SAVE"`, `5 CONT`, `6 ,"LPT1:"`, `7 TRON`, `8 TROFF`, `9 KEY`, `10 SCREEN 0,0,0` |
| `Ctrl+C` | Breaks execution with `Break in <line>` (resumable via `CONT`) |

### 1.3. Dynamic Window Resizing
- On **Linux and macOS**, `SIGWINCH` is captured via `sigaction` and dimensions are read with `TIOCGWINSZ`.
- On **Windows**, `WINDOW_BUFFER_SIZE_EVENT` is polled from the Win32 console input buffer and dimensions are read via `GetConsoleScreenBufferInfo`.
- When resized, wrapped logical lines, cursor coordinates, active line edits, and the bottom function-key bar are dynamically reflowed without losing content.

---

## 2. Supported GW-BASIC Language Reference

### 2.1. Environment & File Management Commands
- `LIST [start][-end]` / `LLIST`, `EDIT <line>`, `AUTO [start][,step]`, `RENUM [new][,old][,step]`, `DELETE [start][-end]`
- `RUN [line]`, `CONT`, `NEW`, `CLEAR`, `TRON`, `TROFF`, `SYSTEM`, `HELP [topic]`
- `LOAD "file"[,R]`, `MERGE "file"`, `SAVE "file"[,A]` (MS 3.23 tokenized binary or ASCII)
- `FILES ["pattern"]`, `KILL "file"`, `NAME "old" AS "new"`, `CHDIR`, `MKDIR`, `RMDIR`

### 2.2. Statements & Control Flow
- Variables & types: `DIM`, `ERASE`, `OPTION BASE 0|1`, `DEFINT`, `DEFSNG`, `DEFDBL`, `DEFSTR`, `DEF FN`, `LET`, `SWAP`, `REM` / `'`
- Control flow: `GOTO`, `GOSUB` / `RETURN`, `IF..THEN..ELSE`, `FOR..TO..STEP..NEXT`, `WHILE..WEND`, `ON expr GOTO|GOSUB`, `STOP`, `END`
- Error handling & tracing: `ON ERROR GOTO <line|0>`, `RESUME [NEXT|line]`, `ERROR <code>`, `ERR`, `ERL`
- Console I/O: `PRINT`, `?`, `PRINT USING`, `LPRINT`, `WRITE`, `INPUT`, `LINE INPUT`, `DATA`, `READ`, `RESTORE`
- Sequential files (`#1`..`#15`): `OPEN mode,#n,file` and `OPEN file FOR INPUT|OUTPUT|APPEND AS #n`, `CLOSE`, `PRINT #n`, `WRITE #n`, `INPUT #n`, `LINE INPUT #n`, `EOF(n)`, `INPUT$(k,#n)`
- Simulated 64 KB RAM: `DEF SEG`, `PEEK(addr)`, `POKE addr, val`

### 2.3. Built-in Functions
- **Strings:** `LEFT$`, `RIGHT$`, `MID$` (expression & L-Value assignment), `INSTR`, `LEN`, `CHR$`, `ASC`, `STR$`, `VAL`, `STRING$`, `SPACE$`, `OCT$`, `HEX$`, `UCASE$`
- **Math:** `ABS`, `INT`, `FIX`, `SGN`, `SQR`, `SIN`, `COS`, `TAN`, `ATN`, `EXP`, `LOG`, `RND`, `RANDOMIZE`, `CINT`, `CSNG`, `CDBL`
- **System & Screen:** `TIMER`, `TIME$`, `DATE$`, `FRE`, `INKEY$`, `CSRLIN`, `POS`, `POINT`, `TAB`, `SPC`

### 2.4. Screen, CGA Graphics & Sound
- Text mode: `CLS`, `LOCATE [row][,[col][,cursor]]`, `COLOR [fg][,[bg][,border]]`, `WIDTH`, `KEY ON|OFF|LIST|n,str`
- Graphics (SDL2): `SCREEN 0|1|2`, `PSET`, `PRESET`, `LINE (x1,y1)-(x2,y2)[,c[,B|BF[,style]]]`, `CIRCLE (x,y),r[,c[,start,end[,aspect]]]`, `PAINT (x,y)[,fill[,border]]`, `DRAW "cmds"`, `POINT(x,y)`
- Audio: `BEEP`, `SOUND freq, ticks`, `PLAY "MML"` (`O`, `L`, `T`, `P`, `A`–`G`, `#`/`+`/`-`, `.`, `N`, `MN`/`ML`/`MS`, `<`/`>`)

---

## 3. Modular C99 Architecture

1. **`basic.h`**: Defines `GWState`, `GWScreenState`, `GWGraphicsState`, the `GW_MS_TOKEN_LIST(X)` binary token table (`0x81..0xF4`, `0xFD`, `0xFE`, `0xFF`), and platform macros (`_WIN32`, `__APPLE__`, Linux).
2. **`screen.c`**: Virtualizes up to `256×128` text cells with a `4096`-row circular history buffer (`SCR_HIST_ROWS`), manages row 25 function keys, and normalizes ANSI/Win32 `KEY_EVENT` input into IBM PC 2-byte extended scan codes (`0x00 + scan`).
3. **`lexer.c` & `parser.c`**: Standalone tokenizer and recursive-descent expression parser supporting full BASIC precedence (`^`, unary, `* /`, `\`, `MOD`, `+ -`, relational, `NOT`, `AND`, `OR`, `XOR`, `EQV`, `IMP`).
4. **`exec.c`**: Line storage sorted by line number, multi-statement execution (`:`), `FOR`/`GOSUB`/`WHILE` stacks, and `ON ERROR` trapping.
5. **`files.c`**: Program serialization in tokenized binary (`0xFF`/`0xFE`) and ASCII modes, plus cross-platform directory/file operations (`glob`/`FindFirstFileA`).
6. **`graphics.c`**: Indexed CGA framebuffer rendered to an `ARGB8888` SDL2 texture and square-wave audio synthesizer, plus `GWBASIC_NO_SDL2` fallback.

---

## 4. `vanguard.bas` Quick Guide

`vanguard.bas` is a complete ~62 KB tactical RPG written in GW-BASIC:

- **Main Menu:** New Mission, Load Game (`VANGUARD.SAV`), Hall of Fame (`VANGUARD.HIS`), Tactical Help, and Quit.
- **Zero-Config Startup:** If `VANGUARD.HIS` is not present in an empty working directory, the game initializes it automatically without raising `File not found`.
- **Exploration Controls:** `W/A/S/D` or arrow keys to move, `I` inventory/equipment, `H` terminal hacking, `F` forge/upgrades, `G` optional CGA radar (`SCREEN 1` protected with `ON ERROR`), `S` save game, `Q` return to menu.
- **Turn-Based Combat:** Direct strike, energy abilities, healing/shield consumables, and tactical retreat.
