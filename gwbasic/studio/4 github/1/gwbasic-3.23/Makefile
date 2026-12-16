CC      ?= gcc
CFLAGS  := -std=c99 -Wall -Wextra -O2

ifeq ($(OS),Windows_NT)
    UNAME_S := Windows_NT
else
    UNAME_S := $(shell uname -s 2>/dev/null || echo Linux)
endif

IS_WIN := 0
ifeq ($(UNAME_S),Windows_NT)
    IS_WIN := 1
else ifneq (,$(findstring MINGW,$(UNAME_S))$(findstring MSYS,$(UNAME_S))$(findstring CYGWIN,$(UNAME_S)))
    IS_WIN := 1
endif

ifeq ($(IS_WIN),1)
    TARGET  := gwbasic.exe
    LDFLAGS := -lm
else ifeq ($(UNAME_S),Darwin)
    TARGET  := gwbasic
    CFLAGS  += -D_POSIX_C_SOURCE=200809L -D_DARWIN_C_SOURCE
    LDFLAGS := -lm
else
    TARGET  := gwbasic
    CFLAGS  += -D_POSIX_C_SOURCE=200809L
    LDFLAGS := -lm
endif

ifeq ($(NO_SDL2),1)
    SDL_CFLAGS := -DGWBASIC_NO_SDL2
    SDL_LIBS   :=
else ifeq ($(IS_WIN),1)
    SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags 2>/dev/null || echo "")
    SDL_LIBS   := $(filter-out -mwindows -lSDL2main -lmingw32,$(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs 2>/dev/null || echo "-lSDL2"))
else ifeq ($(UNAME_S),Darwin)
    SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags 2>/dev/null || \
        if [ -d /opt/homebrew/include/SDL2 ]; then echo "-I/opt/homebrew/include -I/opt/homebrew/include/SDL2"; \
        elif [ -d /usr/local/include/SDL2 ]; then echo "-I/usr/local/include -I/usr/local/include/SDL2"; \
        elif [ -d /Library/Frameworks/SDL2.framework/Headers ]; then echo "-F/Library/Frameworks -I/Library/Frameworks/SDL2.framework/Headers"; \
        else echo "-I/usr/local/include"; fi)
    SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs 2>/dev/null || \
        if [ -d /opt/homebrew/lib ]; then echo "-L/opt/homebrew/lib -lSDL2"; \
        elif [ -d /usr/local/lib ]; then echo "-L/usr/local/lib -lSDL2"; \
        elif [ -d /Library/Frameworks/SDL2.framework ]; then echo "-F/Library/Frameworks -framework SDL2"; \
        else echo "-lSDL2"; fi)
else
    SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags 2>/dev/null || echo "-I/usr/include/SDL2 -D_REENTRANT")
    SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs 2>/dev/null || echo "-lSDL2")
endif

LDFLAGS := $(SDL_LIBS) $(LDFLAGS)

SRCS    := main.c screen.c lexer.c parser.c exec.c files.c graphics.c
OBJS    := $(SRCS:.c=.o)
HDRS    := basic.h

.PHONY: all clean no-sdl2 phase1 phase2

all: $(TARGET)

no-sdl2:
	$(MAKE) NO_SDL2=1

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c $< -o $@

phase1: screen.o
	@echo "Phase 1 built successfully (screen.o)."

phase2: screen.o lexer.o parser.o
	@echo "Phase 2 built successfully (screen.o lexer.o parser.o)."

clean:
	rm -f $(OBJS) gwbasic gwbasic.exe
