@echo off
setlocal enabledelayedexpansion

set "SRCS=main.c screen.c lexer.c parser.c exec.c files.c graphics.c"
set "OUT=gwbasic.exe"

echo ==================================================
echo  Building GW-BASIC 3.23 for Windows
echo ==================================================

where gcc >nul 2>&1
if %errorlevel%==0 (
    set "SDL_INC="
    set "SDL_LIB="
    if defined SDL2_DIR (
        if exist "%SDL2_DIR%\include\SDL2\SDL.h" (
            set "SDL_INC=-I"%SDL2_DIR%\include""
            if exist "%SDL2_DIR%\lib\x64\SDL2.lib" (
                set "SDL_LIB=-L"%SDL2_DIR%\lib\x64" -lSDL2"
            ) else (
                set "SDL_LIB=-L"%SDL2_DIR%\lib" -lSDL2"
            )
        )
    ) else if exist "C:\msys64\mingw64\include\SDL2\SDL.h" (
        set "SDL_INC=-IC:\msys64\mingw64\include"
        set "SDL_LIB=-LC:\msys64\mingw64\lib -lSDL2"
    ) else if exist "C:\msys64\ucrt64\include\SDL2\SDL.h" (
        set "SDL_INC=-IC:\msys64\ucrt64\include"
        set "SDL_LIB=-LC:\msys64\ucrt64\lib -lSDL2"
    )

    if defined SDL_LIB (
        echo [GCC] SDL2 found: building with CGA graphics and SDL2 audio...
        gcc -std=c99 -Wall -Wextra -O2 %SDL_INC% %SRCS% -o %OUT% %SDL_LIB% -lm
    ) else (
        echo [GCC] SDL2 not found: building console mode + native Win32 Beep...
        echo       ^(Set SDL2_DIR to enable SCREEN 1/2 with SDL2^)
        gcc -std=c99 -Wall -Wextra -O2 -DGWBASIC_NO_SDL2 %SRCS% -o %OUT% -lm
    )
    if errorlevel 1 exit /b 1
    echo Done! Run: %OUT% vanguard.bas
    exit /b 0
)

where cl >nul 2>&1
if %errorlevel%==0 (
    set "SDL_INC="
    set "SDL_LIB="
    if defined SDL2_DIR (
        if exist "%SDL2_DIR%\include\SDL2\SDL.h" (
            set "SDL_INC=/I"%SDL2_DIR%\include""
            if exist "%SDL2_DIR%\lib\x64\SDL2.lib" (
                set "SDL_LIB="%SDL2_DIR%\lib\x64\SDL2.lib""
            ) else (
                set "SDL_LIB="%SDL2_DIR%\lib\SDL2.lib""
            )
        )
    )
    if defined SDL_LIB (
        echo [MSVC] SDL2 found: building with CGA graphics and SDL2 audio...
        cl /nologo /O2 /W3 /D_CRT_SECURE_NO_WARNINGS %SDL_INC% %SRCS% /Fe:%OUT% /link %SDL_LIB%
    ) else (
        echo [MSVC] SDL2 not found: building console mode + native Win32 Beep...
        cl /nologo /O2 /W3 /D_CRT_SECURE_NO_WARNINGS /DGWBASIC_NO_SDL2 %SRCS% /Fe:%OUT%
    )
    if errorlevel 1 exit /b 1
    echo Done! Run: %OUT% vanguard.bas
    exit /b 0
)

echo ERROR: Neither gcc ^(MinGW-w64 / MSYS2^) nor cl ^(Visual Studio^) was found.
echo Install MSYS2 ^(https://www.msys2.org^) or Visual Studio Build Tools.
exit /b 1
