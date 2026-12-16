#ifdef __APPLE__
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#endif

#include "basic.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#define isatty _isatty
#ifndef STDIN_FILENO
#define STDIN_FILENO 0
#endif
#ifndef STDOUT_FILENO
#define STDOUT_FILENO 1
#endif
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#ifndef DISABLE_NEWLINE_AUTO_WRAP
#define DISABLE_NEWLINE_AUTO_WRAP 0x0008
#endif

static HANDLE s_win_hin  = INVALID_HANDLE_VALUE;
static HANDLE s_win_hout = INVALID_HANDLE_VALUE;
static DWORD  s_orig_in_mode  = 0;
static DWORD  s_orig_out_mode = 0;
static UINT   s_orig_out_cp   = 0;
static bool   s_win_console_saved = false;
#else
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

/* Estado de terminal POSIX guardado para restauracion limpia */
static struct termios s_orig_termios;
static bool           s_termios_saved = false;
#endif

static bool           s_atexit_registered = false;

/* Punteros/banderas atomicas usadas por SIGINT/Ctrl+C y SIGWINCH/Console resize */
static volatile sig_atomic_t *s_sig_flag_ptr = NULL;
static volatile sig_atomic_t  s_winch_requested = 0;

typedef struct {
    bool fullscreen;
    bool line_loaded;
    int  abs_start;
    int  span;
    int  start_col;
    int  pos;
    int  len;
} GWEditCtx;

static GWEditCtx *s_active_edit = NULL;

/* =========================================================================
 * MAPEO DE COLORES CGA (0..15) A CODIGOS SGR ANSI
 * ========================================================================= */
static int cga_to_ansi_fg(uint8_t cga) {
    static const int map[16] = {
        30, /* 0  Black */
        34, /* 1  Blue */
        32, /* 2  Green */
        36, /* 3  Cyan */
        31, /* 4  Red */
        35, /* 5  Magenta */
        33, /* 6  Brown/Yellow */
        37, /* 7  Light Gray */
        90, /* 8  Dark Gray */
        94, /* 9  Light Blue */
        92, /* 10 Light Green */
        96, /* 11 Light Cyan */
        91, /* 12 Light Red */
        95, /* 13 Light Magenta */
        93, /* 14 Yellow */
        97  /* 15 Bright White */
    };
    return map[cga & 0x0F];
}

static int cga_to_ansi_bg(uint8_t cga) {
    static const int map[16] = {
        40,  /* 0  Black */
        44,  /* 1  Blue */
        42,  /* 2  Green */
        46,  /* 3  Cyan */
        41,  /* 4  Red */
        45,  /* 5  Magenta */
        43,  /* 6  Brown */
        47,  /* 7  Light Gray */
        100, /* 8  Dark Gray */
        104, /* 9  Light Blue */
        102, /* 10 Light Green */
        106, /* 11 Light Cyan */
        101, /* 12 Light Red */
        105, /* 13 Light Magenta */
        103, /* 14 Yellow */
        107  /* 15 White */
    };
    return map[cga & 0x0F];
}

static void apply_ansi_colors(uint8_t fg, uint8_t bg) {
    int blink = (fg >= 16) ? 1 : 0;
    if (blink) {
        printf("\033[0;5;%d;%dm", cga_to_ansi_fg(fg), cga_to_ansi_bg(bg));
    } else {
        printf("\033[0;%d;%dm", cga_to_ansi_fg(fg), cga_to_ansi_bg(bg));
    }
}

static void move_ansi_cursor(int row, int col) {
    if (row < 1) row = 1;
    if (row > SCR_ROWS) row = SCR_ROWS;
    if (col < 1) col = 1;
    if (col > SCR_COLS) col = SCR_COLS;
    printf("\033[%d;%dH", row, col);
}

static void init_hist_row(GWScreenRow *row, uint8_t fg, uint8_t bg) {
    for (int c = 0; c < SCR_MAX_COLS; c++) {
        row->cells[c].ch = ' ';
        row->cells[c].fg = fg;
        row->cells[c].bg = bg;
    }
    row->wrapped = false;
}

static int trimmed_row_len_cols(const GWScreenRow *row, int cols) {
    int last = cols - 1;
    if (last >= SCR_MAX_COLS) last = SCR_MAX_COLS - 1;
    while (last >= 0 && row->cells[last].ch == ' ') {
        last--;
    }
    return last + 1;
}

static void query_terminal_size(int *out_cols, int *out_rows) {
    int c = SCR_DEFAULT_COLS;
    int r = SCR_DEFAULT_ROWS;
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE && hOut != NULL) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
            int wc = (int)(csbi.srWindow.Right - csbi.srWindow.Left + 1);
            int wr = (int)(csbi.srWindow.Bottom - csbi.srWindow.Top + 1);
            if (wc > 0) c = wc;
            if (wr > 0) r = wr;
        }
    }
#else
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 ||
        ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0) c = (int)ws.ws_col;
        if (ws.ws_row > 0) r = (int)ws.ws_row;
    }
#endif
    if (c < 20) c = 20;
    if (c > SCR_MAX_COLS) c = SCR_MAX_COLS;
    if (r < 5) r = 5;
    if (r > SCR_MAX_ROWS) r = SCR_MAX_ROWS;
    if (out_cols) *out_cols = c;
    if (out_rows) *out_rows = r;
}

static int max_view_top(const GWScreenState *scr) {
    int m = scr->hist_count - scr->max_text_row;
    return (m > 0) ? m : 0;
}

static void render_viewport(void) {
    GWScreenState *scr = &g_gw.screen;
    if (!scr->initialized) return;

    int mvt = max_view_top(scr);
    if (scr->view_top < 0) scr->view_top = 0;
    if (scr->view_top > mvt) scr->view_top = mvt;

    printf("\033[?25l");
    uint8_t cur_fg = 0xFF;
    uint8_t cur_bg = 0xFF;

    for (int r = 0; r < scr->max_text_row; r++) {
        int hi = scr->view_top + r;
        if (hi < scr->hist_count) {
            memcpy(scr->cells[r], scr->hist[hi].cells, sizeof(scr->cells[0]));
        } else {
            for (int c = 0; c < SCR_MAX_COLS; c++) {
                scr->cells[r][c].ch = ' ';
                scr->cells[r][c].fg = scr->fg_color;
                scr->cells[r][c].bg = scr->bg_color;
            }
        }
        move_ansi_cursor(r + 1, 1);
        for (int c = 0; c < SCR_COLS; c++) {
            uint8_t fg = scr->cells[r][c].fg;
            uint8_t bg = scr->cells[r][c].bg;
            if (fg != cur_fg || bg != cur_bg) {
                apply_ansi_colors(fg, bg);
                cur_fg = fg;
                cur_bg = bg;
            }
            putchar((int)scr->cells[r][c].ch);
        }
    }

    apply_ansi_colors(scr->fg_color, scr->bg_color);
    move_ansi_cursor(scr->cur_row, scr->cur_col);
    if (scr->cursor_visible) {
        printf("\033[?25h");
    }
    fflush(stdout);
}

static void record_bottom_cursor(void) {
    GWScreenState *scr = &g_gw.screen;
    scr->bot_abs_row = scr->view_top + (scr->cur_row - 1);
    scr->bot_col     = scr->cur_col;
}

void screen_scroll_to_bottom(void) {
    GWScreenState *scr = &g_gw.screen;
    if (!scr->initialized) return;
    int mvt = max_view_top(scr);
    if (scr->view_top != mvt) {
        scr->view_top = mvt;
        int r = (scr->bot_abs_row - mvt) + 1;
        if (r < 1) r = 1;
        if (r > scr->max_text_row) r = scr->max_text_row;
        scr->cur_row = r;
        scr->cur_col = (scr->bot_col >= 1 && scr->bot_col <= SCR_COLS) ? scr->bot_col : 1;
        render_viewport();
    }
}

static void snap_to_bottom_for_output(void) {
    screen_scroll_to_bottom();
}

static void sync_scroll_region(void) {
    int bottom = g_gw.screen.key_bar_visible ? SCR_TEXT_ROWS : SCR_ROWS;
    g_gw.screen.max_text_row = bottom;
    if (g_gw.screen.hist_count < bottom) {
        while (g_gw.screen.hist_count < bottom && g_gw.screen.hist_count < SCR_HIST_ROWS) {
            init_hist_row(&g_gw.screen.hist[g_gw.screen.hist_count++],
                          g_gw.screen.fg_color, g_gw.screen.bg_color);
        }
    }
    int mvt = max_view_top(&g_gw.screen);
    if (g_gw.screen.view_top > mvt) {
        g_gw.screen.view_top = mvt;
    }
    printf("\033[1;%dr", bottom);
    move_ansi_cursor(g_gw.screen.cur_row, g_gw.screen.cur_col);
    fflush(stdout);
}

/* =========================================================================
 * MANEJADOR DE SENAL SIGINT (CTRL+C) / WIN32 CTRL HANDLER
 * ========================================================================= */
#ifdef _WIN32
static BOOL WINAPI win_ctrl_handler(DWORD ctrl_type) {
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT) {
        if (s_sig_flag_ptr) {
            *s_sig_flag_ptr = 1;
        }
        g_gw.break_requested = 1;
        return TRUE;
    }
    return FALSE;
}

void screen_install_signal_handlers(void) {
    s_sig_flag_ptr = &g_gw.break_requested;
    SetConsoleCtrlHandler(win_ctrl_handler, TRUE);
}
#else
static void sigint_handler(int signo) {
    (void)signo;
    if (s_sig_flag_ptr) {
        *s_sig_flag_ptr = 1;
    }
    g_gw.break_requested = 1;
}

static void sigwinch_handler(int signo) {
    (void)signo;
    s_winch_requested = 1;
}

void screen_install_signal_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    /* Sin SA_RESTART para interrumpir inmediatamente read() bloqueantes */
    sa.sa_flags = 0;
    s_sig_flag_ptr = &g_gw.break_requested;
    sigaction(SIGINT, &sa, NULL);

    struct sigaction sa_winch;
    memset(&sa_winch, 0, sizeof(sa_winch));
    sa_winch.sa_handler = sigwinch_handler;
    sigemptyset(&sa_winch.sa_mask);
    sa_winch.sa_flags = 0;
    sigaction(SIGWINCH, &sa_winch, NULL);
}
#endif

bool screen_check_break(void) {
    return g_gw.break_requested != 0;
}

void screen_clear_break(void) {
    g_gw.break_requested = 0;
}

/* =========================================================================
 * CONFIGURACION DE TERMINAL (POSIX TERMIOS / WIN32 CONSOLE) Y ALT BUFFER
 * ========================================================================= */
static void restore_terminal_atexit(void) {
    if (g_gw.screen.initialized) {
        screen_shutdown();
    } else {
#ifdef _WIN32
        if (s_win_console_saved && isatty(STDIN_FILENO)) {
            if (s_win_hin != INVALID_HANDLE_VALUE) {
                SetConsoleMode(s_win_hin, s_orig_in_mode);
            }
            if (s_win_hout != INVALID_HANDLE_VALUE) {
                SetConsoleMode(s_win_hout, s_orig_out_mode);
            }
            if (s_orig_out_cp != 0) {
                SetConsoleOutputCP(s_orig_out_cp);
            }
        }
#else
        if (s_termios_saved) {
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &s_orig_termios);
        }
#endif
    }
}

static void enable_raw_mode(void) {
    if (!isatty(STDIN_FILENO)) {
        return;
    }
#ifdef _WIN32
    s_win_hin  = GetStdHandle(STD_INPUT_HANDLE);
    s_win_hout = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!s_win_console_saved) {
        if (s_win_hin != INVALID_HANDLE_VALUE) {
            GetConsoleMode(s_win_hin, &s_orig_in_mode);
        }
        if (s_win_hout != INVALID_HANDLE_VALUE) {
            GetConsoleMode(s_win_hout, &s_orig_out_mode);
        }
        s_orig_out_cp = GetConsoleOutputCP();
        s_win_console_saved = true;
    }
    if (s_win_hout != INVALID_HANDLE_VALUE) {
        DWORD out_mode = s_orig_out_mode |
                         ENABLE_VIRTUAL_TERMINAL_PROCESSING |
                         ENABLE_PROCESSED_OUTPUT |
                         DISABLE_NEWLINE_AUTO_WRAP;
        SetConsoleMode(s_win_hout, out_mode);
        SetConsoleOutputCP(437);
    }
    if (s_win_hin != INVALID_HANDLE_VALUE) {
        DWORD in_mode = ENABLE_WINDOW_INPUT | ENABLE_PROCESSED_INPUT;
        SetConsoleMode(s_win_hin, in_mode);
    }
#else
    if (!s_termios_saved) {
        if (tcgetattr(STDIN_FILENO, &s_orig_termios) == 0) {
            s_termios_saved = true;
        }
    }
    if (s_termios_saved) {
        struct termios raw = s_orig_termios;
        /* Mantener ISIG activo para que Ctrl+C dispare SIGINT sin cerrar */
        raw.c_iflag &= (tcflag_t)~(IXON | ICRNL | INPCK | ISTRIP);
        raw.c_lflag &= (tcflag_t)~(ICANON | ECHO | IEXTEN);
        raw.c_cflag |= (CS8);
        raw.c_cc[VMIN]  = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    }
#endif
}

static void init_default_fkeys(void) {
    static const char *defaults[GW_NUM_FKEYS] = {
        "LIST ",
        "RUN\r",
        "LOAD\"",
        "SAVE\"",
        "CONT\r",
        ",\"LPT1:\"\r",
        "TRON\r",
        "TROFF\r",
        "KEY ",
        "SCREEN 0,0,0\r"
    };
    for (int i = 0; i < GW_NUM_FKEYS; i++) {
        snprintf(g_gw.screen.fkeys[i], sizeof(g_gw.screen.fkeys[i]), "%s", defaults[i]);
    }
}

void screen_init(void) {
    GWScreenState *scr = &g_gw.screen;
    if (scr->initialized) {
        return;
    }

    memset(scr, 0, sizeof(*scr));
    query_terminal_size(&scr->cols, &scr->rows);
    scr->fg_color        = 7; /* Blanco grisaceo clasico DOS/CGA */
    scr->bg_color        = 0; /* Negro */
    scr->border_color    = 0;
    scr->cur_row         = 1;
    scr->cur_col         = 1;
    scr->key_bar_visible = true;
    scr->cursor_visible  = true;
    scr->insert_mode     = false;
    scr->max_text_row    = SCR_TEXT_ROWS;

    init_default_fkeys();

    for (int r = 0; r < SCR_MAX_ROWS; r++) {
        for (int c = 0; c < SCR_MAX_COLS; c++) {
            scr->cells[r][c].ch = ' ';
            scr->cells[r][c].fg = scr->fg_color;
            scr->cells[r][c].bg = scr->bg_color;
        }
    }
    for (int r = 0; r < SCR_HIST_ROWS; r++) {
        init_hist_row(&scr->hist[r], scr->fg_color, scr->bg_color);
    }
    scr->hist_count  = SCR_TEXT_ROWS;
    scr->view_top    = 0;
    scr->bot_abs_row = 0;
    scr->bot_col     = 1;

    enable_raw_mode();
    if (!s_atexit_registered) {
        atexit(restore_terminal_atexit);
        s_atexit_registered = true;
    }

    screen_install_signal_handlers();

    /* Entrar al buffer alternativo ANSI, limpiar y fijar region 1..max_text_row */
    printf("\033[?1049h");
    apply_ansi_colors(scr->fg_color, scr->bg_color);
    printf("\033[2J\033[?25h");
    scr->initialized = true;

    sync_scroll_region();
    screen_draw_keybar();
    move_ansi_cursor(1, 1);
    fflush(stdout);
}

void screen_shutdown(void) {
    if (!g_gw.screen.initialized) {
        return;
    }
    /* Restaurar region de scroll completa, colores, cursor y salir del buffer alt */
    printf("\033[r\033[0m\033[?25h\033[?1049l");
    fflush(stdout);

#ifdef _WIN32
    if (s_win_console_saved && isatty(STDIN_FILENO)) {
        if (s_win_hin != INVALID_HANDLE_VALUE) {
            SetConsoleMode(s_win_hin, s_orig_in_mode);
        }
        if (s_win_hout != INVALID_HANDLE_VALUE) {
            SetConsoleMode(s_win_hout, s_orig_out_mode);
        }
        if (s_orig_out_cp != 0) {
            SetConsoleOutputCP(s_orig_out_cp);
        }
    }
#else
    if (s_termios_saved && isatty(STDIN_FILENO)) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &s_orig_termios);
    }
#endif
    g_gw.screen.initialized = false;
}

/* =========================================================================
 * CONTROL DE CURSOR, COLOR Y LIMPIEZA (CLS / LOCATE / COLOR)
 * ========================================================================= */
void screen_cls(int mode) {
    GWScreenState *scr = &g_gw.screen;
    (void)mode; /* En modo texto 0 limpia el area de texto */

    if (s_winch_requested) {
        screen_check_resize();
    }

    int rows_to_clear = scr->key_bar_visible ? SCR_TEXT_ROWS : SCR_ROWS;
    apply_ansi_colors(scr->fg_color, scr->bg_color);

    for (int r = 0; r < rows_to_clear; r++) {
        init_hist_row(&scr->hist[r], scr->fg_color, scr->bg_color);
        move_ansi_cursor(r + 1, 1);
        for (int c = 0; c < SCR_COLS; c++) {
            scr->cells[r][c].ch = ' ';
            scr->cells[r][c].fg = scr->fg_color;
            scr->cells[r][c].bg = scr->bg_color;
            putchar(' ');
        }
    }
    scr->hist_count  = rows_to_clear;
    scr->view_top    = 0;
    scr->bot_abs_row = 0;
    scr->bot_col     = 1;

    scr->cur_row = 1;
    scr->cur_col = 1;
    if (scr->key_bar_visible) {
        screen_draw_keybar();
    }
    move_ansi_cursor(1, 1);
    fflush(stdout);
}

void screen_locate(int row, int col, int cursor_vis) {
    GWScreenState *scr = &g_gw.screen;
    if (s_winch_requested) {
        screen_check_resize();
    }
    if (row >= 1) {
        int max_r = (scr->max_text_row > 0) ? scr->max_text_row : SCR_ROWS;
        if (row > max_r) row = max_r;
        scr->cur_row = row;
    }
    if (col >= 1) {
        if (col > SCR_COLS) col = SCR_COLS;
        scr->cur_col = col;
    }
    if (cursor_vis == 0) {
        scr->cursor_visible = false;
        printf("\033[?25l");
    } else if (cursor_vis == 1) {
        scr->cursor_visible = true;
        printf("\033[?25h");
    }
    move_ansi_cursor(scr->cur_row, scr->cur_col);
    fflush(stdout);
}

void screen_color(int fg, int bg, int border) {
    GWScreenState *scr = &g_gw.screen;
    if (fg >= 0 && fg <= 31) {
        scr->fg_color = (uint8_t)fg;
    }
    if (bg >= 0 && bg <= 15) {
        scr->bg_color = (uint8_t)bg;
    }
    if (border >= 0 && border <= 15) {
        scr->border_color = (uint8_t)border;
    }
    apply_ansi_colors(scr->fg_color, scr->bg_color);
    fflush(stdout);
}

int screen_get_row(void) {
    return g_gw.screen.cur_row;
}

int screen_get_col(void) {
    return g_gw.screen.cur_col;
}

int screen_char_at(int row, int col, int color_flag) {
    if (row < 1 || row > SCR_ROWS || col < 1 || col > SCR_COLS) {
        return -1;
    }
    GWCell *cell = &g_gw.screen.cells[row - 1][col - 1];
    if (color_flag != 0) {
        return (int)((cell->bg << 4) | (cell->fg & 0x0F));
    }
    return (int)cell->ch;
}

/* =========================================================================
 * SCROLL Y SALIDA DE CARACTERES EN CONSOLA 80x25
 * ========================================================================= */
static void scroll_up_one_line(void) {
    GWScreenState *scr = &g_gw.screen;
    int max_r = scr->max_text_row;

    snap_to_bottom_for_output();

    if (scr->hist_count >= SCR_HIST_ROWS) {
        memmove(&scr->hist[0], &scr->hist[1],
                (size_t)(SCR_HIST_ROWS - 1) * sizeof(GWScreenRow));
        scr->hist_count = SCR_HIST_ROWS - 1;
    }
    init_hist_row(&scr->hist[scr->hist_count], scr->fg_color, scr->bg_color);
    scr->hist_count++;
    scr->view_top = max_view_top(scr);
    scr->bot_abs_row = scr->view_top + (max_r - 1);
    scr->bot_col = scr->cur_col;

    for (int r = 0; r < max_r; r++) {
        memcpy(scr->cells[r], scr->hist[scr->view_top + r].cells, sizeof(scr->cells[0]));
    }

    /* Emitir scroll dentro de la region ANSI y limpiar la ultima linea activa */
    apply_ansi_colors(scr->fg_color, scr->bg_color);
    move_ansi_cursor(max_r, 1);
    putchar('\n');
    move_ansi_cursor(max_r, 1);
    printf("\033[2K");
    if (scr->key_bar_visible) {
        screen_draw_keybar();
    }
}

void screen_newline(void) {
    GWScreenState *scr = &g_gw.screen;
    if (s_winch_requested) {
        screen_check_resize();
    }
    snap_to_bottom_for_output();
    int abs_r = scr->view_top + (scr->cur_row - 1);
    if (abs_r >= 0 && abs_r < scr->hist_count) {
        scr->hist[abs_r].wrapped = false;
    }
    scr->cur_col = 1;
    if (scr->cur_row < scr->max_text_row) {
        scr->cur_row++;
        move_ansi_cursor(scr->cur_row, scr->cur_col);
    } else {
        scroll_up_one_line();
        scr->cur_row = scr->max_text_row;
        move_ansi_cursor(scr->cur_row, scr->cur_col);
    }
    record_bottom_cursor();
    fflush(stdout);
}

void screen_putchar(char c) {
    GWScreenState *scr = &g_gw.screen;
    unsigned char uc = (unsigned char)c;

    if (!scr->initialized) {
        putchar(c);
        return;
    }

    if (s_winch_requested) {
        screen_check_resize();
    }

    if (uc == '\a') {
        putchar('\a');
        fflush(stdout);
        return;
    }

    snap_to_bottom_for_output();

    if (uc == '\r') {
        scr->cur_col = 1;
        move_ansi_cursor(scr->cur_row, scr->cur_col);
        fflush(stdout);
        return;
    }
    if (uc == '\n') {
        screen_newline();
        return;
    }
    if (uc == '\b') {
        if (scr->cur_col > 1) {
            scr->cur_col--;
            move_ansi_cursor(scr->cur_row, scr->cur_col);
        }
        fflush(stdout);
        return;
    }
    if (uc == '\t') {
        int next_tab = ((scr->cur_col - 1) / 8 + 1) * 8 + 1;
        if (next_tab > SCR_COLS) {
            screen_newline();
        } else {
            while (scr->cur_col < next_tab) {
                screen_putchar(' ');
            }
        }
        return;
    }

    /* Caracter imprimible (ASCII y CP437 basico mapeado seguro) */
    uint8_t out_ch = (uc < 32) ? ' ' : uc;
    int r = scr->cur_row - 1;
    int col = scr->cur_col - 1;
    if (r >= 0 && r < SCR_ROWS && col >= 0 && col < SCR_COLS) {
        scr->cells[r][col].ch = out_ch;
        scr->cells[r][col].fg = scr->fg_color;
        scr->cells[r][col].bg = scr->bg_color;
        int abs_r = scr->view_top + r;
        if (abs_r >= 0 && abs_r < scr->hist_count) {
            scr->hist[abs_r].cells[col] = scr->cells[r][col];
        }
    }

    apply_ansi_colors(scr->fg_color, scr->bg_color);
    move_ansi_cursor(scr->cur_row, scr->cur_col);
    putchar((int)out_ch);

    if (scr->cur_col >= SCR_COLS) {
        /* Envolver al llegar a la columna 80 sin depender de auto-wrap */
        int abs_r = scr->view_top + (scr->cur_row - 1);
        if (abs_r >= 0 && abs_r < scr->hist_count) {
            scr->hist[abs_r].wrapped = true;
        }
        scr->cur_col = 1;
        if (scr->cur_row < scr->max_text_row) {
            scr->cur_row++;
        } else {
            scroll_up_one_line();
            scr->cur_row = scr->max_text_row;
        }
        move_ansi_cursor(scr->cur_row, scr->cur_col);
    } else {
        scr->cur_col++;
    }
    record_bottom_cursor();
}

void screen_puts(const char *s) {
    if (!s) return;
    while (*s) {
        screen_putchar(*s++);
    }
    fflush(stdout);
}

void screen_printf(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    screen_puts(buf);
}

/* =========================================================================
 * BARRA DE TECLAS DE FUNCION LINEA 25 (F1-F10) Y COMANDO KEY
 * ========================================================================= */
static void format_fkey_label(const char *src, char *dst, size_t max_chars) {
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j < max_chars; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\r' || c == '\n') {
            break;
        }
        dst[j++] = (c < 32) ? ' ' : (char)c;
    }
    while (j < max_chars) {
        dst[j++] = ' ';
    }
    dst[max_chars] = '\0';
}

void screen_draw_keybar(void) {
    GWScreenState *scr = &g_gw.screen;
    if (!scr->initialized || !scr->key_bar_visible) {
        return;
    }

    /* Etiquetas exactas de GW-BASIC 3.23 en 80 columnas:
       1LIST 2RUN 3LOAD" 4SAVE" 5CONT 6LPT1 7TRON 8TROFF 9KEY 10SCREEN */
    move_ansi_cursor(SCR_ROWS, 1);

    int col = 0;
    for (int i = 0; i < GW_NUM_FKEYS && col < SCR_COLS; i++) {
        char num_buf[4];
        snprintf(num_buf, sizeof(num_buf), "%d", i + 1);
        int nlen = (int)strlen(num_buf);

        /* Numero de tecla en video normal */
        apply_ansi_colors(scr->fg_color, scr->bg_color);
        for (int k = 0; k < nlen && col < SCR_COLS; k++) {
            putchar(num_buf[k]);
            scr->cells[SCR_ROWS - 1][col].ch = (uint8_t)num_buf[k];
            scr->cells[SCR_ROWS - 1][col].fg = scr->fg_color;
            scr->cells[SCR_ROWS - 1][col].bg = scr->bg_color;
            col++;
        }

        /* Etiqueta de macro en video inverso (6 chars para F1-F9, resto para F10) */
        char lbl[8];
        if (i == 5 && strcmp(scr->fkeys[5], ",\"LPT1:\"\r") == 0) {
            /* Presentacion clasica "LPT1 " mientras la macro real sigue fiel */
            snprintf(lbl, sizeof(lbl), "%-6s", "LPT1");
        } else if (i == 9 && strcmp(scr->fkeys[9], "SCREEN 0,0,0\r") == 0) {
            snprintf(lbl, sizeof(lbl), "%-6s", "SCREEN");
        } else {
            format_fkey_label(scr->fkeys[i], lbl, 6);
        }

        /* Video inverso: fondo = fg, frente = bg */
        apply_ansi_colors(scr->bg_color, scr->fg_color & 0x07);
        int max_lbl = (i == 9) ? (SCR_COLS - col) : 6;
        if (max_lbl > 6) max_lbl = 6;
        for (int k = 0; k < max_lbl && col < SCR_COLS; k++) {
            putchar(lbl[k]);
            scr->cells[SCR_ROWS - 1][col].ch = (uint8_t)lbl[k];
            scr->cells[SCR_ROWS - 1][col].fg = scr->bg_color;
            scr->cells[SCR_ROWS - 1][col].bg = scr->fg_color & 0x07;
            col++;
        }

        /* Separador 1 espacio en video normal entre teclas F1..F9 */
        if (i < GW_NUM_FKEYS - 1 && col < SCR_COLS) {
            apply_ansi_colors(scr->fg_color, scr->bg_color);
            putchar(' ');
            scr->cells[SCR_ROWS - 1][col].ch = ' ';
            scr->cells[SCR_ROWS - 1][col].fg = scr->fg_color;
            scr->cells[SCR_ROWS - 1][col].bg = scr->bg_color;
            col++;
        }
    }

    while (col < SCR_COLS) {
        apply_ansi_colors(scr->fg_color, scr->bg_color);
        putchar(' ');
        scr->cells[SCR_ROWS - 1][col].ch = ' ';
        col++;
    }

    apply_ansi_colors(scr->fg_color, scr->bg_color);
    move_ansi_cursor(scr->cur_row, scr->cur_col);
    fflush(stdout);
}

void screen_key_on(void) {
    g_gw.screen.key_bar_visible = true;
    if (g_gw.screen.cur_row >= SCR_ROWS) {
        g_gw.screen.cur_row = SCR_TEXT_ROWS;
    }
    sync_scroll_region();
    screen_draw_keybar();
}

void screen_key_off(void) {
    GWScreenState *scr = &g_gw.screen;
    scr->key_bar_visible = false;
    sync_scroll_region();
    apply_ansi_colors(scr->fg_color, scr->bg_color);
    move_ansi_cursor(SCR_ROWS, 1);
    for (int c = 0; c < SCR_COLS; c++) {
        scr->cells[SCR_ROWS - 1][c].ch = ' ';
        scr->cells[SCR_ROWS - 1][c].fg = scr->fg_color;
        scr->cells[SCR_ROWS - 1][c].bg = scr->bg_color;
        putchar(' ');
    }
    move_ansi_cursor(scr->cur_row, scr->cur_col);
    fflush(stdout);
}

void screen_key_set(int key_num, const char *str) {
    if (key_num < 1 || key_num > GW_NUM_FKEYS || !str) {
        return;
    }
    snprintf(g_gw.screen.fkeys[key_num - 1],
             sizeof(g_gw.screen.fkeys[key_num - 1]),
             "%.*s", GW_FKEY_MAX_LEN, str);
    if (g_gw.screen.key_bar_visible) {
        screen_draw_keybar();
    }
}

void screen_key_list(void) {
    for (int i = 0; i < GW_NUM_FKEYS; i++) {
        char display[GW_FKEY_MAX_LEN + 2];
        size_t d = 0;
        for (size_t j = 0; g_gw.screen.fkeys[i][j] != '\0' && d < GW_FKEY_MAX_LEN; j++) {
            char ch = g_gw.screen.fkeys[i][j];
            if (ch == '\r') {
                continue;
            }
            display[d++] = ch;
        }
        display[d] = '\0';
        screen_printf("F%-2d %s\n", i + 1, display);
    }
}

/* =========================================================================
 * LECTURA NO BLOQUEANTE INKEY$ Y DECODIFICACION DE SECUENCIAS ANSI
 * ========================================================================= */
void screen_push_inkey(const char *seq, int len) {
    GWScreenState *scr = &g_gw.screen;
    for (int i = 0; i < len; i++) {
        int next = (scr->inkey_tail + 1) % (int)sizeof(scr->inkey_queue);
        if (next == scr->inkey_head) {
            break;
        }
        scr->inkey_queue[scr->inkey_tail] = seq[i];
        scr->inkey_tail = next;
    }
}

#ifdef _WIN32
static void win_poll_console_events(void) {
    if (s_win_hin == INVALID_HANDLE_VALUE || !isatty(STDIN_FILENO)) {
        return;
    }
    INPUT_RECORD ir;
    DWORD avail = 0;
    while (PeekConsoleInputA(s_win_hin, &ir, 1, &avail) && avail > 0) {
        DWORD got = 0;
        if (!ReadConsoleInputA(s_win_hin, &ir, 1, &got) || got == 0) {
            break;
        }
        if (ir.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            s_winch_requested = 1;
        } else if (ir.EventType == KEY_EVENT && ir.Event.KeyEvent.bKeyDown) {
            WORD vk = ir.Event.KeyEvent.wVirtualKeyCode;
            DWORD mods = ir.Event.KeyEvent.dwControlKeyState;
            char asc = ir.Event.KeyEvent.uChar.AsciiChar;
            if ((vk == 'C' && (mods & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED))) || asc == 3) {
                g_gw.break_requested = 1;
                continue;
            }
            char seq[2] = { 0, 0 };
            char scan = 0;
            switch (vk) {
                case VK_UP:     scan = 72; break;
                case VK_DOWN:   scan = 80; break;
                case VK_LEFT:   scan = 75; break;
                case VK_RIGHT:  scan = 77; break;
                case VK_HOME:   scan = 71; break;
                case VK_END:    scan = 79; break;
                case VK_PRIOR:  scan = 73; break;
                case VK_NEXT:   scan = 81; break;
                case VK_INSERT: scan = 82; break;
                case VK_DELETE: scan = 83; break;
                default:
                    if (vk >= VK_F1 && vk <= VK_F10) {
                        scan = (char)(59 + (int)(vk - VK_F1));
                    }
                    break;
            }
            if (scan != 0) {
                seq[0] = '\0';
                seq[1] = scan;
                screen_push_inkey(seq, 2);
            } else if (asc != 0) {
                if ((unsigned char)asc == 0x7F) {
                    asc = '\b';
                } else if (asc == '\n') {
                    asc = '\r';
                }
                seq[0] = asc;
                screen_push_inkey(seq, 1);
            }
        }
    }
}
#else
static bool wait_stdin_byte(uint8_t *out, int timeout_ms) {
    fd_set rfds;
    struct timeval tv;
    FD_ZERO(&rfds);
    FD_SET(STDIN_FILENO, &rfds);
    tv.tv_sec  = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;

    int r = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
    if (r > 0 && FD_ISSET(STDIN_FILENO, &rfds)) {
        ssize_t n = read(STDIN_FILENO, out, 1);
        return n == 1;
    }
    return false;
}

/* Traduce teclas especiales ANSI a codigos extendidos de 2 bytes IBM PC (0x00 + scan) */
static int decode_escape_sequence(char *out_buf, size_t max_len) {
    uint8_t b1 = 0;
    if (!wait_stdin_byte(&b1, 15)) {
        /* Tecla ESC solitaria */
        if (max_len >= 1) {
            out_buf[0] = 0x1B;
            return 1;
        }
        return 0;
    }

    char scan = 0;
    if (b1 == 'O') {
        uint8_t b2 = 0;
        if (wait_stdin_byte(&b2, 15)) {
            switch (b2) {
                case 'A': scan = 72; break; /* Up */
                case 'B': scan = 80; break; /* Down */
                case 'C': scan = 77; break; /* Right */
                case 'D': scan = 75; break; /* Left */
                case 'H': scan = 71; break; /* Home */
                case 'F': scan = 79; break; /* End */
                case 'P': scan = 59; break; /* F1 */
                case 'Q': scan = 60; break; /* F2 */
                case 'R': scan = 61; break; /* F3 */
                case 'S': scan = 62; break; /* F4 */
                default: break;
            }
        }
    } else if (b1 == '[') {
        char seq[16];
        int  slen = 0;
        uint8_t ch = 0;
        while (slen < 15 && wait_stdin_byte(&ch, 15)) {
            seq[slen++] = (char)ch;
            if ((ch >= 'A' && ch <= 'Z') || ch == '~') {
                break;
            }
        }
        seq[slen] = '\0';

        if (slen == 1) {
            switch (seq[0]) {
                case 'A': scan = 72; break; /* Up */
                case 'B': scan = 80; break; /* Down */
                case 'C': scan = 77; break; /* Right */
                case 'D': scan = 75; break; /* Left */
                case 'H': scan = 71; break; /* Home */
                case 'F': scan = 79; break; /* End */
                default: break;
            }
        } else if (slen > 1 && seq[slen - 1] == '~') {
            int code = atoi(seq);
            switch (code) {
                case 1:  scan = 71; break; /* Home */
                case 2:  scan = 82; break; /* Insert */
                case 3:  scan = 83; break; /* Delete */
                case 4:  scan = 79; break; /* End */
                case 5:  scan = 73; break; /* PgUp */
                case 6:  scan = 81; break; /* PgDn */
                case 11: scan = 59; break; /* F1 */
                case 12: scan = 60; break; /* F2 */
                case 13: scan = 61; break; /* F3 */
                case 14: scan = 62; break; /* F4 */
                case 15: scan = 63; break; /* F5 */
                case 17: scan = 64; break; /* F6 */
                case 18: scan = 65; break; /* F7 */
                case 19: scan = 66; break; /* F8 */
                case 20: scan = 67; break; /* F9 */
                case 21: scan = 68; break; /* F10 */
                default: break;
            }
        }
    }

    if (scan != 0 && max_len >= 2) {
        out_buf[0] = '\0';
        out_buf[1] = scan;
        return 2;
    }

    if (max_len >= 1) {
        out_buf[0] = 0x1B;
        return 1;
    }
    return 0;
}
#endif

int screen_inkey(char *out_buf, size_t max_len) {
    GWScreenState *scr = &g_gw.screen;
    if (!out_buf || max_len == 0) {
        return 0;
    }

#ifdef _WIN32
    if (scr->inkey_head == scr->inkey_tail && isatty(STDIN_FILENO)) {
        win_poll_console_events();
    }
#endif

    /* 1. Verificar cola inyectada (p.ej. desde ventana SDL2 o Win32 Console) */
    if (scr->inkey_head != scr->inkey_tail) {
        char c = scr->inkey_queue[scr->inkey_head];
        scr->inkey_head = (scr->inkey_head + 1) % (int)sizeof(scr->inkey_queue);
        if (c == '\0' && scr->inkey_head != scr->inkey_tail && max_len >= 2) {
            out_buf[0] = '\0';
            out_buf[1] = scr->inkey_queue[scr->inkey_head];
            scr->inkey_head = (scr->inkey_head + 1) % (int)sizeof(scr->inkey_queue);
            return 2;
        }
        out_buf[0] = c;
        return 1;
    }

#ifdef _WIN32
    if (!isatty(STDIN_FILENO)) {
        DWORD avail = 0;
        HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
        if (h != INVALID_HANDLE_VALUE && PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL) && avail > 0) {
            DWORD got = 0;
            uint8_t ch = 0;
            if (ReadFile(h, &ch, 1, &got, NULL) && got == 1) {
                if (ch == 0x7F) ch = '\b';
                else if (ch == '\n') ch = '\r';
                out_buf[0] = (char)ch;
                return 1;
            }
        }
    }
    return 0;
#else
    /* 2. Lectura directa POSIX no bloqueante con VMIN=0, VTIME=0 */
    uint8_t ch = 0;
    ssize_t n = read(STDIN_FILENO, &ch, 1);
    if (n <= 0) {
        return 0;
    }

    if (ch == 0x1B) {
        return decode_escape_sequence(out_buf, max_len);
    }

    /* Normalizar DEL (0x7F) a BS (0x08) y LF (0x0A) a CR (0x0D) como MS-DOS */
    if (ch == 0x7F) {
        ch = '\b';
    } else if (ch == '\n') {
        ch = '\r';
    }

    out_buf[0] = (char)ch;
    return 1;
#endif
}

/* =========================================================================
 * EDITOR DE LINEA / PANTALLA COMPLETA CON SCROLL BIDIRECCIONAL (REPL Y INPUT)
 * ========================================================================= */
static void hist_insert_blank_row_at(int idx) {
    GWScreenState *scr = &g_gw.screen;
    if (idx < 0) idx = 0;
    if (idx > scr->hist_count) idx = scr->hist_count;
    if (scr->hist_count >= SCR_HIST_ROWS) {
        if (idx > 0) {
            memmove(&scr->hist[0], &scr->hist[1], (size_t)(idx - 1) * sizeof(GWScreenRow));
            idx--;
            if (scr->view_top > 0) scr->view_top--;
            if (scr->bot_abs_row > 0) scr->bot_abs_row--;
        }
        scr->hist_count = SCR_HIST_ROWS - 1;
    }
    if (idx < scr->hist_count) {
        memmove(&scr->hist[idx + 1], &scr->hist[idx],
                (size_t)(scr->hist_count - idx) * sizeof(GWScreenRow));
    }
    init_hist_row(&scr->hist[idx], scr->fg_color, scr->bg_color);
    scr->hist_count++;
    if (idx <= scr->bot_abs_row && scr->bot_abs_row + 1 < scr->hist_count) {
        scr->bot_abs_row++;
    }
}

static void hist_delete_row_at(int idx) {
    GWScreenState *scr = &g_gw.screen;
    if (idx < 0 || idx >= scr->hist_count) return;
    if (scr->hist_count <= scr->max_text_row) {
        init_hist_row(&scr->hist[idx], scr->fg_color, scr->bg_color);
        return;
    }
    if (idx + 1 < scr->hist_count) {
        memmove(&scr->hist[idx], &scr->hist[idx + 1],
                (size_t)(scr->hist_count - idx - 1) * sizeof(GWScreenRow));
    }
    scr->hist_count--;
    if (idx < scr->bot_abs_row && scr->bot_abs_row > 0) {
        scr->bot_abs_row--;
    }
    int mvt = max_view_top(scr);
    if (scr->view_top > mvt) scr->view_top = mvt;
}

static int trimmed_row_len(const GWScreenRow *row) {
    return trimmed_row_len_cols(row, SCR_COLS);
}

void screen_check_resize(void) {
    GWScreenState *scr = &g_gw.screen;
    if (!scr->initialized) {
        s_winch_requested = 0;
        return;
    }

    s_winch_requested = 0;

    int new_cols = scr->cols;
    int new_rows = scr->rows;
    query_terminal_size(&new_cols, &new_rows);
    if (new_cols == scr->cols && new_rows == scr->rows) {
        return;
    }

    static GWScreenRow s_tmp_hist[SCR_HIST_ROWS];
    static GWCell      s_line_buf[4096];

    int old_cols      = scr->cols;
    int old_mvt       = max_view_top(scr);
    bool was_at_bottom = (scr->view_top >= old_mvt);
    int old_cur_abs   = scr->view_top + (scr->cur_row - 1);
    int old_cur_col   = scr->cur_col;
    int old_top_abs   = scr->view_top;
    int old_bot_abs   = scr->bot_abs_row;
    int old_bot_col   = scr->bot_col;

    int used_old_rows = 0;
    for (int r = scr->hist_count - 1; r >= 0; r--) {
        if (trimmed_row_len_cols(&scr->hist[r], old_cols) > 0 ||
            scr->hist[r].wrapped ||
            r <= old_cur_abs ||
            r <= old_bot_abs ||
            (s_active_edit && r < s_active_edit->abs_start + s_active_edit->span)) {
            used_old_rows = r + 1;
            break;
        }
    }
    if (used_old_rows < 1) used_old_rows = 1;

    int new_count        = 0;
    int new_cur_abs      = 0;
    int new_cur_col      = 1;
    int new_top_abs      = 0;
    int new_bot_abs      = 0;
    int new_bot_col      = 1;
    int new_ed_abs_start = s_active_edit ? s_active_edit->abs_start : 0;
    int new_ed_span      = s_active_edit ? s_active_edit->span : 1;
    int new_ed_start_col = s_active_edit ? s_active_edit->start_col : 1;

    for (int start = 0; start < used_old_rows; ) {
        int end = start;
        while (end + 1 < used_old_rows && scr->hist[end].wrapped) {
            end++;
        }

        int trimmed_end = trimmed_row_len_cols(&scr->hist[end], old_cols);
        int line_cells  = 0;
        for (int r = start; r <= end; r++) {
            int rlen = (r == end) ? trimmed_end : old_cols;
            for (int c = 0; c < rlen && line_cells < (int)(sizeof(s_line_buf) / sizeof(s_line_buf[0])); c++) {
                s_line_buf[line_cells++] = scr->hist[r].cells[c];
            }
        }

        bool edit_here = (s_active_edit &&
                          s_active_edit->abs_start >= start &&
                          s_active_edit->abs_start <= end);
        if (edit_here && (s_active_edit->line_loaded || !s_active_edit->fullscreen)) {
            int po = s_active_edit->fullscreen
                     ? 0
                     : ((s_active_edit->abs_start - start) * old_cols + (s_active_edit->start_col - 1));
            int need_len = po + ((s_active_edit->pos > s_active_edit->len)
                                 ? s_active_edit->pos : s_active_edit->len);
            if (need_len > (int)(sizeof(s_line_buf) / sizeof(s_line_buf[0]))) {
                need_len = (int)(sizeof(s_line_buf) / sizeof(s_line_buf[0]));
            }
            while (line_cells < need_len) {
                s_line_buf[line_cells].ch = ' ';
                s_line_buf[line_cells].fg = scr->fg_color;
                s_line_buf[line_cells].bg = scr->bg_color;
                line_cells++;
            }
        }

        int needed_rows = (line_cells > 0) ? (((line_cells - 1) / new_cols) + 1) : 1;
        if (new_count + needed_rows > SCR_HIST_ROWS) {
            int drop = (new_count + needed_rows) - SCR_HIST_ROWS;
            if (drop > new_count) drop = new_count;
            if (drop > 0) {
                memmove(&s_tmp_hist[0], &s_tmp_hist[drop],
                        (size_t)(new_count - drop) * sizeof(GWScreenRow));
                new_count -= drop;
                new_cur_abs = (new_cur_abs > drop) ? (new_cur_abs - drop) : 0;
                new_top_abs = (new_top_abs > drop) ? (new_top_abs - drop) : 0;
                new_bot_abs = (new_bot_abs > drop) ? (new_bot_abs - drop) : 0;
                new_ed_abs_start = (new_ed_abs_start > drop) ? (new_ed_abs_start - drop) : 0;
            }
            if (needed_rows > SCR_HIST_ROWS) needed_rows = SCR_HIST_ROWS;
        }

        int line_new_start = new_count;
        for (int rr = 0; rr < needed_rows; rr++) {
            init_hist_row(&s_tmp_hist[new_count], scr->fg_color, scr->bg_color);
            int base = rr * new_cols;
            for (int c = 0; c < new_cols && (base + c) < line_cells; c++) {
                s_tmp_hist[new_count].cells[c] = s_line_buf[base + c];
            }
            s_tmp_hist[new_count].wrapped = (rr + 1 < needed_rows);
            new_count++;
        }

        if (old_top_abs >= start && old_top_abs <= end) {
            int toff = (old_top_abs - start) * old_cols;
            if (line_cells == 0) {
                new_top_abs = line_new_start;
            } else {
                if (toff >= line_cells) toff = line_cells - 1;
                new_top_abs = line_new_start + (toff / new_cols);
            }
        }

        if (old_cur_abs >= start && old_cur_abs <= end) {
            if (edit_here && (s_active_edit->line_loaded || !s_active_edit->fullscreen)) {
                int po = s_active_edit->fullscreen
                         ? 0
                         : ((s_active_edit->abs_start - start) * old_cols + (s_active_edit->start_col - 1));
                int coff = po + s_active_edit->pos;
                new_cur_abs = line_new_start + (coff / new_cols);
                new_cur_col = (coff % new_cols) + 1;
            } else if (line_cells == 0) {
                new_cur_abs = line_new_start;
                new_cur_col = (old_cur_col <= new_cols) ? old_cur_col : new_cols;
            } else {
                int coff = (old_cur_abs - start) * old_cols + (old_cur_col - 1);
                if (coff < line_cells) {
                    new_cur_abs = line_new_start + (coff / new_cols);
                    new_cur_col = (coff % new_cols) + 1;
                } else {
                    new_cur_abs = line_new_start + needed_rows - 1;
                    int last_len = line_cells - (needed_rows - 1) * new_cols;
                    if (old_cur_abs == end && old_cur_col > trimmed_end) {
                        new_cur_col = last_len + (old_cur_col - trimmed_end);
                    } else {
                        new_cur_col = old_cur_col;
                    }
                    if (new_cur_col > new_cols) new_cur_col = new_cols;
                    if (new_cur_col < 1) new_cur_col = 1;
                }
            }
        }

        if (old_bot_abs >= start && old_bot_abs <= end) {
            int boff = (old_bot_abs - start) * old_cols + (old_bot_col - 1);
            if (line_cells == 0) {
                new_bot_abs = line_new_start;
                new_bot_col = (old_bot_col <= new_cols) ? old_bot_col : new_cols;
            } else if (boff < line_cells) {
                new_bot_abs = line_new_start + (boff / new_cols);
                new_bot_col = (boff % new_cols) + 1;
            } else {
                new_bot_abs = line_new_start + needed_rows - 1;
                new_bot_col = (old_bot_col <= new_cols) ? old_bot_col : new_cols;
            }
        }

        if (edit_here) {
            if (s_active_edit->fullscreen) {
                new_ed_abs_start = line_new_start;
                new_ed_span      = needed_rows;
                new_ed_start_col = 1;
            } else {
                int po = (s_active_edit->abs_start - start) * old_cols + (s_active_edit->start_col - 1);
                new_ed_abs_start = line_new_start + (po / new_cols);
                new_ed_start_col = (po % new_cols) + 1;
                new_ed_span      = needed_rows - (po / new_cols);
                if (new_ed_span < 1) new_ed_span = 1;
            }
        }

        start = end + 1;
    }

    scr->cols = new_cols;
    scr->rows = new_rows;
    scr->max_text_row = scr->key_bar_visible ? (new_rows - 1) : new_rows;

    while (new_count < scr->max_text_row && new_count < SCR_HIST_ROWS) {
        init_hist_row(&s_tmp_hist[new_count++], scr->fg_color, scr->bg_color);
    }

    memcpy(scr->hist, s_tmp_hist, (size_t)new_count * sizeof(GWScreenRow));
    for (int r = new_count; r < SCR_HIST_ROWS; r++) {
        init_hist_row(&scr->hist[r], scr->fg_color, scr->bg_color);
    }
    scr->hist_count = new_count;

    int new_mvt = max_view_top(scr);
    scr->view_top = was_at_bottom ? new_mvt : new_top_abs;
    if (scr->view_top < 0) scr->view_top = 0;
    if (scr->view_top > new_mvt) scr->view_top = new_mvt;

    if (new_cur_abs >= scr->hist_count) new_cur_abs = scr->hist_count - 1;
    if (new_cur_abs < 0) new_cur_abs = 0;

    if (new_cur_abs < scr->view_top) {
        scr->view_top = new_cur_abs;
    } else if (new_cur_abs >= scr->view_top + scr->max_text_row) {
        scr->view_top = new_cur_abs - scr->max_text_row + 1;
    }
    if (scr->view_top > new_mvt) scr->view_top = new_mvt;
    if (scr->view_top < 0) scr->view_top = 0;

    int cr = (new_cur_abs - scr->view_top) + 1;
    if (cr < 1) cr = 1;
    if (cr > scr->max_text_row) cr = scr->max_text_row;
    scr->cur_row = cr;
    if (new_cur_col < 1) new_cur_col = 1;
    if (new_cur_col > scr->cols) new_cur_col = scr->cols;
    scr->cur_col = new_cur_col;

    if (new_bot_abs >= scr->hist_count) new_bot_abs = scr->hist_count - 1;
    if (new_bot_abs < 0) new_bot_abs = 0;
    scr->bot_abs_row = new_bot_abs;
    if (new_bot_col < 1) new_bot_col = 1;
    if (new_bot_col > scr->cols) new_bot_col = scr->cols;
    scr->bot_col = new_bot_col;

    if (s_active_edit) {
        s_active_edit->abs_start = new_ed_abs_start;
        s_active_edit->span      = new_ed_span;
        s_active_edit->start_col = new_ed_start_col;
    }

    for (int r = 0; r < SCR_MAX_ROWS; r++) {
        for (int c = 0; c < SCR_MAX_COLS; c++) {
            scr->cells[r][c].ch = ' ';
            scr->cells[r][c].fg = scr->fg_color;
            scr->cells[r][c].bg = scr->bg_color;
        }
    }

    printf("\033[r");
    apply_ansi_colors(scr->fg_color, scr->bg_color);
    printf("\033[2J");
    printf("\033[1;%dr", scr->max_text_row);
    if (scr->key_bar_visible) {
        screen_draw_keybar();
    }
    render_viewport();
}

static void extract_logical_line_at_view_row(int view_row, char *out, size_t max_len,
                                             int *out_abs_start, int *out_span) {
    GWScreenState *scr = &g_gw.screen;
    if (view_row < 1) view_row = 1;
    if (view_row > scr->max_text_row) view_row = scr->max_text_row;

    int abs_r = scr->view_top + (view_row - 1);
    if (abs_r < 0) abs_r = 0;
    if (abs_r >= scr->hist_count) abs_r = scr->hist_count - 1;

    int start = abs_r;
    while (start > 0 && scr->hist[start - 1].wrapped) {
        start--;
    }
    int end = abs_r;
    while (end + 1 < scr->hist_count && scr->hist[end].wrapped) {
        end++;
    }

    size_t o = 0;
    for (int r = start; r <= end && o + 1 < max_len; r++) {
        int rlen = (r == end) ? trimmed_row_len(&scr->hist[r]) : SCR_COLS;
        for (int c = 0; c < rlen && o + 1 < max_len; c++) {
            out[o++] = (char)scr->hist[r].cells[c].ch;
        }
    }
    out[o] = '\0';

    if (out_abs_start) *out_abs_start = start;
    if (out_span) *out_span = (end - start) + 1;
}

static void redraw_line_in_hist(int *edit_abs_start_ptr, int *edit_span_ptr,
                                int start_col, const char *buf, int len,
                                int prev_len, int cursor_pos, bool insert_rows_on_wrap) {
    GWScreenState *scr = &g_gw.screen;
    int prev_view_top = scr->view_top;
    int prev_span = *edit_span_ptr;
    int abs_start = *edit_abs_start_ptr;
    int end_offset = (start_col - 1) + ((len > 0) ? (len - 1) : 0);
    int needed_rows = (end_offset / SCR_COLS) + 1;
    if (needed_rows < 1) needed_rows = 1;

    if (insert_rows_on_wrap && start_col == 1) {
        while (needed_rows > *edit_span_ptr) {
            hist_insert_blank_row_at(abs_start + *edit_span_ptr);
            (*edit_span_ptr)++;
        }
        while (needed_rows < *edit_span_ptr && *edit_span_ptr > 1) {
            hist_delete_row_at(abs_start + *edit_span_ptr - 1);
            (*edit_span_ptr)--;
        }
    } else {
        while (abs_start + needed_rows > scr->hist_count) {
            if (scr->hist_count >= SCR_HIST_ROWS) {
                memmove(&scr->hist[0], &scr->hist[1],
                        (size_t)(SCR_HIST_ROWS - 1) * sizeof(GWScreenRow));
                scr->hist_count = SCR_HIST_ROWS - 1;
                if (abs_start > 0) abs_start--;
                if (scr->view_top > 0) scr->view_top--;
                *edit_abs_start_ptr = abs_start;
            }
            init_hist_row(&scr->hist[scr->hist_count], scr->fg_color, scr->bg_color);
            scr->hist_count++;
        }
        *edit_span_ptr = needed_rows;
    }

    for (int rr = 0; rr < needed_rows && (abs_start + rr) < scr->hist_count; rr++) {
        scr->hist[abs_start + rr].wrapped = (rr + 1 < needed_rows);
    }

    int clear_rows = needed_rows;
    int cur_abs = abs_start;
    int cur_c = start_col - 1;
    int total_cells;
    if (insert_rows_on_wrap && start_col == 1) {
        total_cells = needed_rows * SCR_COLS;
    } else {
        int max_draw = (prev_len > len) ? prev_len : len;
        total_cells = max_draw;
        int clear_end_offset = (start_col - 1) + max_draw;
        clear_rows = (clear_end_offset > 0) ? (((clear_end_offset - 1) / SCR_COLS) + 1) : 1;
        if (clear_rows < needed_rows) clear_rows = needed_rows;
        for (int rr = needed_rows; rr < clear_rows && (abs_start + rr) < scr->hist_count; rr++) {
            scr->hist[abs_start + rr].wrapped = false;
        }
    }
    for (int i = 0; i < total_cells && cur_abs < scr->hist_count; i++) {
        char ch = (i < len) ? buf[i] : ' ';
        scr->hist[cur_abs].cells[cur_c].ch = (uint8_t)ch;
        scr->hist[cur_abs].cells[cur_c].fg = scr->fg_color;
        scr->hist[cur_abs].cells[cur_c].bg = scr->bg_color;
        cur_c++;
        if (cur_c >= SCR_COLS) {
            cur_c = 0;
            cur_abs++;
        }
    }

    int target_offset = (start_col - 1) + cursor_pos;
    int target_abs = abs_start + (target_offset / SCR_COLS);
    int target_col = (target_offset % SCR_COLS) + 1;

    if (target_abs >= scr->view_top + scr->max_text_row) {
        scr->view_top = target_abs - scr->max_text_row + 1;
    } else if (target_abs < scr->view_top) {
        scr->view_top = target_abs;
    }

    int cur_r = (target_abs - scr->view_top) + 1;
    if (cur_r < 1) cur_r = 1;
    if (cur_r > scr->max_text_row) cur_r = scr->max_text_row;

    scr->cur_row = cur_r;
    scr->cur_col = target_col;

    if (scr->view_top == prev_view_top && *edit_span_ptr == prev_span) {
        printf("\033[?25l");
        uint8_t cur_fg = 0xFF;
        uint8_t cur_bg = 0xFF;
        for (int rr = 0; rr < clear_rows; rr++) {
            int hi = abs_start + rr;
            int vr = hi - scr->view_top;
            if (vr < 0 || vr >= scr->max_text_row || hi >= scr->hist_count) continue;
            memcpy(scr->cells[vr], scr->hist[hi].cells, sizeof(scr->cells[0]));
            move_ansi_cursor(vr + 1, 1);
            for (int c = 0; c < SCR_COLS; c++) {
                uint8_t fg = scr->cells[vr][c].fg;
                uint8_t bg = scr->cells[vr][c].bg;
                if (fg != cur_fg || bg != cur_bg) {
                    apply_ansi_colors(fg, bg);
                    cur_fg = fg;
                    cur_bg = bg;
                }
                putchar((int)scr->cells[vr][c].ch);
            }
        }
        apply_ansi_colors(scr->fg_color, scr->bg_color);
        move_ansi_cursor(scr->cur_row, scr->cur_col);
        if (scr->cursor_visible) {
            printf("\033[?25h");
        }
        fflush(stdout);
    } else {
        render_viewport();
    }
}

int screen_readline(char *buf, size_t max_len, bool allow_fullscreen_edit) {
    if (!buf || max_len == 0) {
        return -1;
    }

    /* Soporte limpio si stdin viene redirigido desde archivo o pipe */
    if (!isatty(STDIN_FILENO)) {
        if (!fgets(buf, (int)max_len, stdin)) {
            return -1;
        }
        size_t l = strlen(buf);
        while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) {
            buf[--l] = '\0';
        }
        return (int)l;
    }

    GWScreenState *scr = &g_gw.screen;
    GWEditCtx ed;
    ed.fullscreen  = allow_fullscreen_edit;
    ed.line_loaded = false;
    ed.abs_start   = scr->view_top + (scr->cur_row - 1);
    ed.span        = 1;
    ed.start_col   = scr->cur_col;
    ed.pos         = 0;
    ed.len         = 0;
    s_active_edit  = &ed;
    buf[0] = '\0';

    while (1) {
        if (s_winch_requested) {
            screen_check_resize();
        }

        if (screen_check_break()) {
            screen_clear_break();
            buf[0] = '\0';
            s_active_edit = NULL;
            screen_scroll_to_bottom();
            screen_puts("^C\n");
            return -2; /* Senal de interrupcion Ctrl+C */
        }

        if (g_gw.gfx.window_open) {
            graphics_poll_events();
        }

        /* Esperar brevemente hasta que haya entrada, Ctrl+C/SIGINT o cambio de tamano */
#ifdef _WIN32
        if (scr->inkey_head == scr->inkey_tail && s_win_hin != INVALID_HANDLE_VALUE) {
            WaitForSingleObject(s_win_hin, 30);
        }
        win_poll_console_events();
#else
        fd_set rfds;
        struct timeval tv;
        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        tv.tv_sec  = 0;
        tv.tv_usec = 30000;
        int sr = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
        if (sr < 0) {
            if (errno == EINTR) {
                continue;
            }
            s_active_edit = NULL;
            return -1;
        }
#endif

        if (s_winch_requested) {
            screen_check_resize();
        }

        char kbuf[4];
        int klen = screen_inkey(kbuf, sizeof(kbuf));
        if (klen == 0) {
            continue;
        }

        if (klen == 1) {
            unsigned char ch = (unsigned char)kbuf[0];

            if (ch == '\r') {
                if (allow_fullscreen_edit) {
                    if (!ed.line_loaded) {
                        extract_logical_line_at_view_row(scr->cur_row, buf, max_len,
                                                         &ed.abs_start, &ed.span);
                        ed.len = (int)strlen(buf);
                    }
                    buf[ed.len] = '\0';

                    int next_abs = ed.abs_start + ed.span;
                    int bottom_vis = scr->view_top + scr->max_text_row - 1;
                    if (next_abs <= bottom_vis) {
                        scr->cur_row = (next_abs - scr->view_top) + 1;
                        scr->cur_col = 1;
                        move_ansi_cursor(scr->cur_row, scr->cur_col);
                        fflush(stdout);
                    } else if (scr->view_top < max_view_top(scr)) {
                        int delta = next_abs - bottom_vis;
                        int mvt = max_view_top(scr);
                        scr->view_top += delta;
                        if (scr->view_top > mvt) {
                            scr->view_top = mvt;
                        }
                        scr->cur_row = (next_abs - scr->view_top) + 1;
                        if (scr->cur_row > scr->max_text_row) {
                            scr->cur_row = scr->max_text_row;
                        }
                        scr->cur_col = 1;
                        render_viewport();
                    } else {
                        scroll_up_one_line();
                        scr->cur_row = scr->max_text_row;
                        scr->cur_col = 1;
                        move_ansi_cursor(scr->cur_row, scr->cur_col);
                        fflush(stdout);
                    }
                    s_active_edit = NULL;
                    return ed.len;
                }
                s_active_edit = NULL;
                screen_newline();
                buf[ed.len] = '\0';
                return ed.len;
            }

            if (ch == '\b') {
                if (allow_fullscreen_edit && !ed.line_loaded) {
                    extract_logical_line_at_view_row(scr->cur_row, buf, max_len,
                                                     &ed.abs_start, &ed.span);
                    ed.len = (int)strlen(buf);
                    int abs_cur = scr->view_top + (scr->cur_row - 1);
                    ed.pos = (abs_cur - ed.abs_start) * SCR_COLS + (scr->cur_col - 1);
                    if (ed.pos < 0) ed.pos = 0;
                    if (ed.pos > ed.len) ed.pos = ed.len;
                    ed.start_col = 1;
                    ed.line_loaded = true;
                }
                if (ed.pos > 0) {
                    int prev_len = ed.len;
                    memmove(&buf[ed.pos - 1], &buf[ed.pos], (size_t)(ed.len - ed.pos));
                    ed.len--;
                    ed.pos--;
                    buf[ed.len] = '\0';
                    redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                        buf, ed.len, prev_len, ed.pos, allow_fullscreen_edit);
                }
                continue;
            }

            if (ch >= 32 && ch < 127) {
                if (allow_fullscreen_edit && !ed.line_loaded) {
                    extract_logical_line_at_view_row(scr->cur_row, buf, max_len,
                                                     &ed.abs_start, &ed.span);
                    ed.len = (int)strlen(buf);
                    int abs_cur = scr->view_top + (scr->cur_row - 1);
                    ed.pos = (abs_cur - ed.abs_start) * SCR_COLS + (scr->cur_col - 1);
                    if (ed.pos < 0) ed.pos = 0;
                    if ((size_t)ed.pos >= max_len) ed.pos = (int)max_len - 2;
                    while (ed.len < ed.pos && (size_t)ed.len + 1 < max_len) {
                        buf[ed.len++] = ' ';
                    }
                    ed.start_col = 1;
                    ed.line_loaded = true;
                }
                if ((size_t)ed.len + 1 < max_len) {
                    int prev_len = ed.len;
                    if (scr->insert_mode || ed.pos == ed.len) {
                        memmove(&buf[ed.pos + 1], &buf[ed.pos], (size_t)(ed.len - ed.pos));
                        buf[ed.pos] = (char)ch;
                        ed.len++;
                        ed.pos++;
                    } else {
                        buf[ed.pos] = (char)ch;
                        ed.pos++;
                    }
                    buf[ed.len] = '\0';
                    redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                        buf, ed.len, prev_len, ed.pos, allow_fullscreen_edit);
                }
            }
        } else if (klen == 2 && kbuf[0] == '\0') {
            unsigned char scan = (unsigned char)kbuf[1];

            /* F1 - F10 (scan codes 59..68) */
            if (scan >= 59 && scan <= 68) {
                if (allow_fullscreen_edit && !ed.line_loaded) {
                    extract_logical_line_at_view_row(scr->cur_row, buf, max_len,
                                                     &ed.abs_start, &ed.span);
                    ed.len = (int)strlen(buf);
                    int abs_cur = scr->view_top + (scr->cur_row - 1);
                    ed.pos = (abs_cur - ed.abs_start) * SCR_COLS + (scr->cur_col - 1);
                    if (ed.pos < 0) ed.pos = 0;
                    if (ed.pos > ed.len) ed.pos = ed.len;
                    ed.start_col = 1;
                    ed.line_loaded = true;
                }
                const char *macro = scr->fkeys[scan - 59];
                int prev_len = ed.len;
                bool submit = false;
                for (size_t i = 0; macro[i] != '\0'; i++) {
                    if (macro[i] == '\r') {
                        submit = true;
                        break;
                    }
                    if ((size_t)ed.len + 1 < max_len) {
                        memmove(&buf[ed.pos + 1], &buf[ed.pos], (size_t)(ed.len - ed.pos));
                        buf[ed.pos] = macro[i];
                        ed.len++;
                        ed.pos++;
                    }
                }
                buf[ed.len] = '\0';
                redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                    buf, ed.len, prev_len, ed.pos, allow_fullscreen_edit);
                if (submit) {
                    s_active_edit = NULL;
                    screen_newline();
                    return ed.len;
                }
                continue;
            }

            switch (scan) {
                case 75: /* Left */
                    if (allow_fullscreen_edit && !ed.line_loaded) {
                        if (scr->cur_col > 1) {
                            screen_locate(scr->cur_row, scr->cur_col - 1, -1);
                        }
                    } else if (ed.pos > 0) {
                        ed.pos--;
                        redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                            buf, ed.len, ed.len, ed.pos, allow_fullscreen_edit);
                    }
                    break;

                case 77: /* Right */
                    if (allow_fullscreen_edit && !ed.line_loaded) {
                        if (scr->cur_col < SCR_COLS) {
                            screen_locate(scr->cur_row, scr->cur_col + 1, -1);
                        }
                    } else if (ed.pos < ed.len) {
                        ed.pos++;
                        redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                            buf, ed.len, ed.len, ed.pos, allow_fullscreen_edit);
                    }
                    break;

                case 71: /* Home */
                    if (allow_fullscreen_edit && !ed.line_loaded) {
                        screen_locate(scr->cur_row, 1, -1);
                    } else {
                        ed.pos = 0;
                        redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                            buf, ed.len, ed.len, ed.pos, allow_fullscreen_edit);
                    }
                    break;

                case 79: /* End */
                    if (allow_fullscreen_edit && !ed.line_loaded) {
                        int abs_r = scr->view_top + (scr->cur_row - 1);
                        int tlen = (abs_r >= 0 && abs_r < scr->hist_count)
                                   ? trimmed_row_len(&scr->hist[abs_r]) : 0;
                        int tc = tlen + 1;
                        if (tc > SCR_COLS) tc = SCR_COLS;
                        screen_locate(scr->cur_row, tc, -1);
                    } else {
                        ed.pos = ed.len;
                        redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                            buf, ed.len, ed.len, ed.pos, allow_fullscreen_edit);
                    }
                    break;

                case 82: /* Insert */
                    scr->insert_mode = !scr->insert_mode;
                    break;

                case 83: /* Delete */
                    if (allow_fullscreen_edit && !ed.line_loaded) {
                        extract_logical_line_at_view_row(scr->cur_row, buf, max_len,
                                                         &ed.abs_start, &ed.span);
                        ed.len = (int)strlen(buf);
                        int abs_cur = scr->view_top + (scr->cur_row - 1);
                        ed.pos = (abs_cur - ed.abs_start) * SCR_COLS + (scr->cur_col - 1);
                        if (ed.pos < 0) ed.pos = 0;
                        if (ed.pos > ed.len) ed.pos = ed.len;
                        ed.start_col = 1;
                        ed.line_loaded = true;
                    }
                    if (ed.pos < ed.len) {
                        int prev_len = ed.len;
                        memmove(&buf[ed.pos], &buf[ed.pos + 1], (size_t)(ed.len - ed.pos - 1));
                        ed.len--;
                        buf[ed.len] = '\0';
                        redraw_line_in_hist(&ed.abs_start, &ed.span, ed.start_col,
                                            buf, ed.len, prev_len, ed.pos, allow_fullscreen_edit);
                    }
                    break;

                case 72: /* Up: renglon por renglon con scroll hacia arriba */
                    if (allow_fullscreen_edit) {
                        ed.line_loaded = false;
                        ed.len = 0;
                        ed.pos = 0;
                        ed.start_col = 1;
                        buf[0] = '\0';
                        if (scr->cur_row > 1) {
                            screen_locate(scr->cur_row - 1, scr->cur_col, -1);
                        } else if (scr->view_top > 0) {
                            scr->view_top--;
                            render_viewport();
                        }
                    }
                    break;

                case 80: /* Down: renglon por renglon con scroll hacia abajo */
                    if (allow_fullscreen_edit) {
                        ed.line_loaded = false;
                        ed.len = 0;
                        ed.pos = 0;
                        ed.start_col = 1;
                        buf[0] = '\0';
                        if (scr->cur_row < scr->max_text_row) {
                            screen_locate(scr->cur_row + 1, scr->cur_col, -1);
                        } else if (scr->view_top < max_view_top(scr)) {
                            scr->view_top++;
                            render_viewport();
                        }
                    }
                    break;

                case 73: /* PgUp: retrocede una pantalla completa */
                    if (allow_fullscreen_edit) {
                        ed.line_loaded = false;
                        ed.len = 0;
                        ed.pos = 0;
                        ed.start_col = 1;
                        buf[0] = '\0';
                        if (scr->view_top > 0) {
                            int step = scr->max_text_row - 1;
                            if (step < 1) step = 1;
                            scr->view_top -= step;
                            if (scr->view_top < 0) scr->view_top = 0;
                            render_viewport();
                        } else {
                            screen_locate(1, scr->cur_col, -1);
                        }
                    }
                    break;

                case 81: /* PgDn: avanza una pantalla completa */
                    if (allow_fullscreen_edit) {
                        int mvt = max_view_top(scr);
                        ed.line_loaded = false;
                        ed.len = 0;
                        ed.pos = 0;
                        ed.start_col = 1;
                        buf[0] = '\0';
                        if (scr->view_top < mvt) {
                            int step = scr->max_text_row - 1;
                            if (step < 1) step = 1;
                            scr->view_top += step;
                            if (scr->view_top > mvt) scr->view_top = mvt;
                            render_viewport();
                        } else {
                            screen_locate(scr->max_text_row, scr->cur_col, -1);
                        }
                    }
                    break;

                default:
                    break;
            }
        }
    }
}
