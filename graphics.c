#include "basic.h"

#ifndef GWBASIC_NO_SDL2
#define SDL_MAIN_HANDLED
#if defined(__has_include)
#  if __has_include(<SDL2/SDL.h>)
#    include <SDL2/SDL.h>
#  elif __has_include(<SDL.h>)
#    include <SDL.h>
#  else
#    include <SDL2/SDL.h>
#  endif
#else
#  include <SDL2/SDL.h>
#endif
#else
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>
#endif
#endif

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GWBASIC_NO_SDL2
/* =========================================================================
 * ESTADO INTERNO SDL2 (VIDEO CGA Y AUDIO SINTETIZADO)
 * ========================================================================= */
static SDL_Window       *s_win       = NULL;
static SDL_Renderer     *s_ren       = NULL;
static SDL_Texture      *s_tex       = NULL;
static uint32_t         *s_argb_fb   = NULL;
static uint8_t          *s_idx_fb    = NULL;
static bool              s_sdl_video_inited = false;

static SDL_AudioDeviceID s_audio_dev = 0;
static bool              s_sdl_audio_inited = false;

/* Paleta estandar CGA de 16 colores (ARGB8888) */
static const uint32_t s_cga16[16] = {
    0xFF000000u, /* 0  Black */
    0xFF0000AAu, /* 1  Blue */
    0xFF00AA00u, /* 2  Green */
    0xFF00AAAAu, /* 3  Cyan */
    0xFFAA0000u, /* 4  Red */
    0xFFAA00AAu, /* 5  Magenta */
    0xFFAA5500u, /* 6  Brown */
    0xFFAAAAAAu, /* 7  Light Gray */
    0xFF555555u, /* 8  Dark Gray */
    0xFF5555FFu, /* 9  Light Blue */
    0xFF55FF55u, /* 10 Light Green */
    0xFF55FFFFu, /* 11 Light Cyan */
    0xFFFF5555u, /* 12 Light Red */
    0xFFFF55FFu, /* 13 Light Magenta */
    0xFFFFFF55u, /* 14 Yellow */
    0xFFFFFFFFu  /* 15 Bright White */
};

static uint32_t cga_resolve_pixel_argb(int idx) {
    if (g_gw.gfx.mode == 2) {
        return (idx & 1) ? 0xFFFFFFFFu : 0xFF000000u;
    }
    int c = idx & 3;
    if (c == 0) {
        return s_cga16[g_gw.gfx.bg_color & 0x0F];
    }
    if (g_gw.gfx.palette == 0) {
        /* Paleta 0: Verde, Rojo, Marron/Amarillo */
        static const int p0[4] = { 0, 2, 4, 6 };
        return s_cga16[p0[c]];
    }
    /* Paleta 1: Cian brillante, Magenta brillante, Blanco */
    static const int p1[4] = { 0, 11, 13, 15 };
    return s_cga16[p1[c]];
}

static int sanitize_color(int c) {
    if (g_gw.gfx.mode == 2) return c & 1;
    return c & 3;
}

static void refresh_palette_fb(void) {
    if (!s_argb_fb || !s_idx_fb) return;
    size_t total = (size_t)g_gw.gfx.width * (size_t)g_gw.gfx.height;
    for (size_t i = 0; i < total; i++) {
        s_argb_fb[i] = cga_resolve_pixel_argb(s_idx_fb[i]);
    }
}

static void present_fb(void) {
    if (!g_gw.gfx.window_open || !s_tex || !s_ren || !s_argb_fb) return;
    refresh_palette_fb();
    SDL_UpdateTexture(s_tex, NULL, s_argb_fb, g_gw.gfx.width * (int)sizeof(uint32_t));
    SDL_RenderClear(s_ren);
    SDL_RenderCopy(s_ren, s_tex, NULL, NULL);
    SDL_RenderPresent(s_ren);
}

static void put_pixel_raw(int x, int y, int col) {
    if (!s_idx_fb || !s_argb_fb) return;
    if (x < 0 || x >= g_gw.gfx.width || y < 0 || y >= g_gw.gfx.height) return;
    int sc = sanitize_color(col);
    size_t off = (size_t)y * (size_t)g_gw.gfx.width + (size_t)x;
    s_idx_fb[off] = (uint8_t)sc;
    s_argb_fb[off] = cga_resolve_pixel_argb(sc);
}

static int get_pixel_raw(int x, int y) {
    if (!s_idx_fb) return -1;
    if (x < 0 || x >= g_gw.gfx.width || y < 0 || y >= g_gw.gfx.height) return -1;
    return (int)s_idx_fb[(size_t)y * (size_t)g_gw.gfx.width + (size_t)x];
}
#endif /* !GWBASIC_NO_SDL2 */

/* =========================================================================
 * CICLO DE VIDA Y EVENTOS (SDL2 / FALLBACK SIN SDL2)
 * ========================================================================= */
void graphics_init(void) {
    g_gw.gfx.mode = 0;
    g_gw.gfx.width = 0;
    g_gw.gfx.height = 0;
    g_gw.gfx.fg_color = 3;
    g_gw.gfx.bg_color = 0;
    g_gw.gfx.palette = 1;
    g_gw.gfx.draw_scale = 4;
    g_gw.gfx.draw_angle = 0;
    g_gw.gfx.draw_color = 3;
    g_gw.gfx.play_tempo = 120;
    g_gw.gfx.play_octave = 4;
    g_gw.gfx.play_length = 4;
    g_gw.gfx.play_style = 7;
    g_gw.gfx.window_open = false;
}

#ifndef GWBASIC_NO_SDL2

static void close_window_resources(void) {
    if (s_tex) { SDL_DestroyTexture(s_tex); s_tex = NULL; }
    if (s_ren) { SDL_DestroyRenderer(s_ren); s_ren = NULL; }
    if (s_win) { SDL_DestroyWindow(s_win); s_win = NULL; }
    free(s_argb_fb); s_argb_fb = NULL;
    free(s_idx_fb);  s_idx_fb = NULL;
    g_gw.gfx.window_open = false;
}

void graphics_shutdown(void) {
    close_window_resources();
    if (s_audio_dev != 0) {
        SDL_CloseAudioDevice(s_audio_dev);
        s_audio_dev = 0;
    }
    if (s_sdl_video_inited || s_sdl_audio_inited) {
        SDL_Quit();
        s_sdl_video_inited = false;
        s_sdl_audio_inited = false;
    }
}

void graphics_poll_events(void) {
    if (!s_sdl_video_inited) return;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            close_window_resources();
            g_gw.gfx.mode = 0;
        } else if (ev.type == SDL_TEXTINPUT) {
            const char *t = ev.text.text;
            if (t && t[0]) {
                screen_push_inkey(t, (int)strlen(t));
            }
        } else if (ev.type == SDL_KEYDOWN) {
            SDL_Keycode sym = ev.key.keysym.sym;
            if ((ev.key.keysym.mod & KMOD_CTRL) && sym == SDLK_c) {
                g_gw.break_requested = 1;
                continue;
            }
            char seq[2] = { 0, 0 };
            switch (sym) {
                case SDLK_RETURN:
                case SDLK_KP_ENTER: seq[0] = '\r'; screen_push_inkey(seq, 1); break;
                case SDLK_BACKSPACE:seq[0] = '\b'; screen_push_inkey(seq, 1); break;
                case SDLK_ESCAPE:   seq[0] = 0x1B; screen_push_inkey(seq, 1); break;
                case SDLK_UP:       seq[0] = 0; seq[1] = 72; screen_push_inkey(seq, 2); break;
                case SDLK_DOWN:     seq[0] = 0; seq[1] = 80; screen_push_inkey(seq, 2); break;
                case SDLK_LEFT:     seq[0] = 0; seq[1] = 75; screen_push_inkey(seq, 2); break;
                case SDLK_RIGHT:    seq[0] = 0; seq[1] = 77; screen_push_inkey(seq, 2); break;
                case SDLK_F1:       seq[0] = 0; seq[1] = 59; screen_push_inkey(seq, 2); break;
                case SDLK_F2:       seq[0] = 0; seq[1] = 60; screen_push_inkey(seq, 2); break;
                case SDLK_F3:       seq[0] = 0; seq[1] = 61; screen_push_inkey(seq, 2); break;
                case SDLK_F4:       seq[0] = 0; seq[1] = 62; screen_push_inkey(seq, 2); break;
                case SDLK_F5:       seq[0] = 0; seq[1] = 63; screen_push_inkey(seq, 2); break;
                case SDLK_F6:       seq[0] = 0; seq[1] = 64; screen_push_inkey(seq, 2); break;
                case SDLK_F7:       seq[0] = 0; seq[1] = 65; screen_push_inkey(seq, 2); break;
                case SDLK_F8:       seq[0] = 0; seq[1] = 66; screen_push_inkey(seq, 2); break;
                case SDLK_F9:       seq[0] = 0; seq[1] = 67; screen_push_inkey(seq, 2); break;
                case SDLK_F10:      seq[0] = 0; seq[1] = 68; screen_push_inkey(seq, 2); break;
                default: break;
            }
        }
    }
}

bool graphics_set_screen(int mode, int colorswitch, int apage, int vpage) {
    (void)colorswitch;
    (void)apage;
    (void)vpage;

    if (mode < 0 || mode > 2) return false;

    if (mode == 0) {
        close_window_resources();
        g_gw.gfx.mode = 0;
        g_gw.gfx.width = 0;
        g_gw.gfx.height = 0;
        return true;
    }

    int w = (mode == 1) ? 320 : 640;
    int h = 200;

    if (!s_sdl_video_inited) {
        if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
            return false;
        }
        s_sdl_video_inited = true;
    }

    close_window_resources();

    char title[64];
    snprintf(title, sizeof(title), "GW-BASIC 3.23 - SCREEN %d (%dx%d CGA)", mode, w, h);
    s_win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             640, 400, SDL_WINDOW_SHOWN);
    if (!s_win) return false;

    s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!s_ren) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
    if (!s_ren) { close_window_resources(); return false; }

    s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888,
                              SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!s_tex) { close_window_resources(); return false; }

    s_argb_fb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    s_idx_fb  = (uint8_t *)calloc((size_t)w * (size_t)h, sizeof(uint8_t));
    if (!s_argb_fb || !s_idx_fb) {
        close_window_resources();
        return false;
    }

    g_gw.gfx.mode = mode;
    g_gw.gfx.width = w;
    g_gw.gfx.height = h;
    g_gw.gfx.fg_color = (mode == 1) ? 3 : 1;
    g_gw.gfx.draw_color = g_gw.gfx.fg_color;
    g_gw.gfx.last_x = w / 2.0;
    g_gw.gfx.last_y = h / 2.0;
    g_gw.gfx.window_open = true;

    SDL_StartTextInput();
    present_fb();
    return true;
}

void graphics_cls(void) {
    if (!g_gw.gfx.window_open || !s_idx_fb) return;
    memset(s_idx_fb, 0, (size_t)g_gw.gfx.width * (size_t)g_gw.gfx.height);
    present_fb();
}

/* =========================================================================
 * PRIMITIVAS GRAFICAS: PSET / PRESET / LINE / CIRCLE / PAINT / POINT / DRAW
 * ========================================================================= */
void graphics_pset(double x, double y, int color, bool is_preset) {
    if (!g_gw.gfx.window_open) return;
    (void)is_preset;
    int ix = (int)llround(x);
    int iy = (int)llround(y);
    put_pixel_raw(ix, iy, color);
    g_gw.gfx.last_x = x;
    g_gw.gfx.last_y = y;
    present_fb();
}

int graphics_point(double x, double y) {
    if (!g_gw.gfx.window_open) return -1;
    return get_pixel_raw((int)llround(x), (int)llround(y));
}

static void draw_bresenham_line(int x0, int y0, int x1, int y1, int color, uint16_t style) {
    int dx = abs(x1 - x0);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    int bit = 15;

    while (1) {
        if ((style >> bit) & 1u) {
            put_pixel_raw(x0, y0, color);
        }
        bit = (bit == 0) ? 15 : (bit - 1);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void graphics_line(double x1, double y1, double x2, double y2, int color, int box_mode, uint16_t style) {
    if (!g_gw.gfx.window_open) return;
    int ix1 = (int)llround(x1), iy1 = (int)llround(y1);
    int ix2 = (int)llround(x2), iy2 = (int)llround(y2);

    if (box_mode == 1) {
        draw_bresenham_line(ix1, iy1, ix2, iy1, color, style);
        draw_bresenham_line(ix2, iy1, ix2, iy2, color, style);
        draw_bresenham_line(ix2, iy2, ix1, iy2, color, style);
        draw_bresenham_line(ix1, iy2, ix1, iy1, color, style);
    } else if (box_mode == 2) {
        int lx = (ix1 < ix2) ? ix1 : ix2;
        int rx = (ix1 > ix2) ? ix1 : ix2;
        int ty = (iy1 < iy2) ? iy1 : iy2;
        int by = (iy1 > iy2) ? iy1 : iy2;
        for (int yy = ty; yy <= by; yy++) {
            for (int xx = lx; xx <= rx; xx++) {
                put_pixel_raw(xx, yy, color);
            }
        }
    } else {
        draw_bresenham_line(ix1, iy1, ix2, iy2, color, style);
    }

    g_gw.gfx.last_x = x2;
    g_gw.gfx.last_y = y2;
    present_fb();
}

void graphics_circle(double cx, double cy, double r, int color,
                     double start_ang, double end_ang, double aspect) {
    if (!g_gw.gfx.window_open || r < 0.0) return;
    if (aspect <= 0.0) aspect = 1.0;

    double rx = (aspect <= 1.0) ? r : (r / aspect);
    double ry = (aspect <= 1.0) ? (r * aspect) : r;

    bool line_start = (start_ang < 0.0);
    bool line_end = (end_ang < 0.0);
    double sa = fabs(start_ang);
    double ea = fabs(end_ang);
    const double two_pi = 6.283185307179586;
    if (ea < sa) ea += two_pi;

    double max_rad = (rx > ry) ? rx : ry;
    int steps = (int)(max_rad * 8.0);
    if (steps < 32) steps = 32;
    if (steps > 4096) steps = 4096;

    double span = ea - sa;
    for (int i = 0; i <= steps; i++) {
        double ang = sa + (span * (double)i) / (double)steps;
        int px = (int)llround(cx + rx * cos(ang));
        int py = (int)llround(cy - ry * sin(ang));
        put_pixel_raw(px, py, color);
    }

    if (line_start) {
        int px = (int)llround(cx + rx * cos(sa));
        int py = (int)llround(cy - ry * sin(sa));
        draw_bresenham_line((int)llround(cx), (int)llround(cy), px, py, color, 0xFFFFu);
    }
    if (line_end) {
        int px = (int)llround(cx + rx * cos(ea));
        int py = (int)llround(cy - ry * sin(ea));
        draw_bresenham_line((int)llround(cx), (int)llround(cy), px, py, color, 0xFFFFu);
    }

    g_gw.gfx.last_x = cx;
    g_gw.gfx.last_y = cy;
    present_fb();
}

void graphics_paint(double x, double y, int fill_color, int border_color) {
    if (!g_gw.gfx.window_open || !s_idx_fb) return;
    int sx = (int)llround(x);
    int sy = (int)llround(y);
    int w = g_gw.gfx.width;
    int h = g_gw.gfx.height;
    if (sx < 0 || sx >= w || sy < 0 || sy >= h) return;

    int fc = sanitize_color(fill_color);
    int bc = (border_color >= 0) ? sanitize_color(border_color) : fc;
    int start_c = get_pixel_raw(sx, sy);
    if (start_c == fc || start_c == bc) return;

    size_t max_q = (size_t)w * (size_t)h;
    int32_t *qx = (int32_t *)malloc(max_q * sizeof(int32_t));
    int32_t *qy = (int32_t *)malloc(max_q * sizeof(int32_t));
    if (!qx || !qy) {
        free(qx);
        free(qy);
        return;
    }

    size_t head = 0, tail = 0;
    put_pixel_raw(sx, sy, fc);
    qx[tail] = sx;
    qy[tail] = sy;
    tail++;

    static const int dx4[4] = { 1, -1, 0, 0 };
    static const int dy4[4] = { 0, 0, 1, -1 };

    while (head < tail) {
        int cx = qx[head];
        int cy = qy[head];
        head++;
        for (int k = 0; k < 4; k++) {
            int nx = cx + dx4[k];
            int ny = cy + dy4[k];
            if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
            int pc = get_pixel_raw(nx, ny);
            if (pc != fc && pc != bc) {
                put_pixel_raw(nx, ny, fc);
                qx[tail] = nx;
                qy[tail] = ny;
                tail++;
            }
        }
    }

    free(qx);
    free(qy);
    present_fb();
}
#endif /* !GWBASIC_NO_SDL2 */

static int parse_draw_int(const char *s, size_t *pos, int def_val) {
    while (s[*pos] == ' ') (*pos)++;
    if (s[*pos] == '+' || s[*pos] == '-' || isdigit((unsigned char)s[*pos])) {
        char *ep = NULL;
        long v = strtol(s + *pos, &ep, 10);
        *pos = (size_t)(ep - s);
        return (int)v;
    }
    return def_val;
}

#ifndef GWBASIC_NO_SDL2

void graphics_draw(const char *cmd) {
    if (!g_gw.gfx.window_open || !cmd) return;
    size_t i = 0;
    size_t len = strlen(cmd);

    while (i < len) {
        char ch = (char)toupper((unsigned char)cmd[i]);
        if (ch == ' ' || ch == ';') { i++; continue; }

        bool blank = false;
        bool return_pos = false;
        while (ch == 'B' || ch == 'N') {
            if (ch == 'B') blank = true;
            else return_pos = true;
            i++;
            if (i >= len) break;
            ch = (char)toupper((unsigned char)cmd[i]);
        }
        if (i >= len) break;
        i++;

        double dx = 0.0, dy = 0.0;
        double scale = (double)g_gw.gfx.draw_scale / 4.0;
        bool is_move = false;

        switch (ch) {
            case 'U': dy = -parse_draw_int(cmd, &i, 1); is_move = true; break;
            case 'D': dy =  parse_draw_int(cmd, &i, 1); is_move = true; break;
            case 'L': dx = -parse_draw_int(cmd, &i, 1); is_move = true; break;
            case 'R': dx =  parse_draw_int(cmd, &i, 1); is_move = true; break;
            case 'E': { int d = parse_draw_int(cmd, &i, 1); dx =  d; dy = -d; is_move = true; break; }
            case 'F': { int d = parse_draw_int(cmd, &i, 1); dx =  d; dy =  d; is_move = true; break; }
            case 'G': { int d = parse_draw_int(cmd, &i, 1); dx = -d; dy =  d; is_move = true; break; }
            case 'H': { int d = parse_draw_int(cmd, &i, 1); dx = -d; dy = -d; is_move = true; break; }
            case 'C':
                g_gw.gfx.draw_color = parse_draw_int(cmd, &i, g_gw.gfx.fg_color);
                break;
            case 'S':
                g_gw.gfx.draw_scale = parse_draw_int(cmd, &i, 4);
                break;
            case 'A':
                g_gw.gfx.draw_angle = parse_draw_int(cmd, &i, 0) & 3;
                break;
            case 'M': {
                while (cmd[i] == ' ') i++;
                bool rel = (cmd[i] == '+' || cmd[i] == '-');
                int mx = parse_draw_int(cmd, &i, 0);
                while (cmd[i] == ' ' || cmd[i] == ',') i++;
                int my = parse_draw_int(cmd, &i, 0);
                double nx = rel ? (g_gw.gfx.last_x + mx * scale) : (double)mx;
                double ny = rel ? (g_gw.gfx.last_y + my * scale) : (double)my;
                double ox = g_gw.gfx.last_x, oy = g_gw.gfx.last_y;
                if (!blank) {
                    draw_bresenham_line((int)llround(ox), (int)llround(oy),
                                        (int)llround(nx), (int)llround(ny),
                                        g_gw.gfx.draw_color, 0xFFFFu);
                }
                if (!return_pos) {
                    g_gw.gfx.last_x = nx;
                    g_gw.gfx.last_y = ny;
                }
                break;
            }
            default:
                break;
        }

        if (is_move) {
            dx *= scale;
            dy *= scale;
            double rdx = dx, rdy = dy;
            switch (g_gw.gfx.draw_angle) {
                case 1: rdx =  dy; rdy = -dx; break;
                case 2: rdx = -dx; rdy = -dy; break;
                case 3: rdx = -dy; rdy =  dx; break;
                default: break;
            }
            double ox = g_gw.gfx.last_x, oy = g_gw.gfx.last_y;
            double nx = ox + rdx, ny = oy + rdy;
            if (!blank) {
                draw_bresenham_line((int)llround(ox), (int)llround(oy),
                                    (int)llround(nx), (int)llround(ny),
                                    g_gw.gfx.draw_color, 0xFFFFu);
            }
            if (!return_pos) {
                g_gw.gfx.last_x = nx;
                g_gw.gfx.last_y = ny;
            }
        }
    }
    present_fb();
}

/* =========================================================================
 * AUDIO SDL2: BEEP / SOUND / PLAY (MML)
 * ========================================================================= */
static bool ensure_audio_open(void) {
    if (s_audio_dev != 0) return true;
    if (!s_sdl_audio_inited) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            return false;
        }
        s_sdl_audio_inited = true;
    }
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    s_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (s_audio_dev == 0) return false;
    SDL_PauseAudioDevice(s_audio_dev, 0);
    return true;
}

static void play_square_tone(double freq_hz, double duration_ms) {
    if (duration_ms <= 0.0) return;
    if (!ensure_audio_open()) {
        SDL_Delay((Uint32)duration_ms);
        return;
    }

    int sample_rate = 44100;
    int total_samples = (int)((duration_ms / 1000.0) * sample_rate);
    if (total_samples <= 0) return;

    int16_t *pcm = (int16_t *)malloc((size_t)total_samples * sizeof(int16_t));
    if (!pcm) return;

    if (freq_hz < 37.0 || freq_hz >= 20000.0) {
        memset(pcm, 0, (size_t)total_samples * sizeof(int16_t));
    } else {
        double half_period = (double)sample_rate / (2.0 * freq_hz);
        for (int i = 0; i < total_samples; i++) {
            int phase = (int)((double)i / half_period) & 1;
            pcm[i] = phase ? 3500 : -3500;
        }
    }

    SDL_QueueAudio(s_audio_dev, pcm, (Uint32)((size_t)total_samples * sizeof(int16_t)));
    free(pcm);

    uint32_t waited = 0;
    while (SDL_GetQueuedAudioSize(s_audio_dev) > 0 && waited < (uint32_t)duration_ms + 500u) {
        if (screen_check_break()) {
            SDL_ClearQueuedAudio(s_audio_dev);
            break;
        }
        if (g_gw.gfx.window_open) graphics_poll_events();
        SDL_Delay(10);
        waited += 10;
    }
}

void graphics_beep(void) {
    if (ensure_audio_open()) {
        play_square_tone(800.0, 250.0);
    } else {
        screen_putchar('\a');
    }
}

void graphics_sound(double freq_hz, double duration_ticks) {
    double ms = (duration_ticks * 1000.0) / 18.2;
    if (ms <= 0.0) return;
    play_square_tone((freq_hz >= 32767.0) ? 0.0 : freq_hz, ms);
}
#else
/* Modo sin SDL2: stubs de video + audio nativo (Win32 Beep / espera POSIX) */
void graphics_shutdown(void) {
    g_gw.gfx.window_open = false;
    g_gw.gfx.mode = 0;
}

void graphics_poll_events(void) {
}

bool graphics_set_screen(int mode, int colorswitch, int apage, int vpage) {
    (void)colorswitch;
    (void)apage;
    (void)vpage;
    if (mode == 0) {
        g_gw.gfx.mode = 0;
        g_gw.gfx.width = 0;
        g_gw.gfx.height = 0;
        g_gw.gfx.window_open = false;
        return true;
    }
    return false;
}

void graphics_cls(void) {
}

void graphics_pset(double x, double y, int color, bool is_preset) {
    (void)x; (void)y; (void)color; (void)is_preset;
}

int graphics_point(double x, double y) {
    (void)x; (void)y;
    return -1;
}

void graphics_line(double x1, double y1, double x2, double y2, int color, int box_mode, uint16_t style) {
    (void)x1; (void)y1; (void)x2; (void)y2;
    (void)color; (void)box_mode; (void)style;
}

void graphics_circle(double cx, double cy, double r, int color,
                     double start_ang, double end_ang, double aspect) {
    (void)cx; (void)cy; (void)r; (void)color;
    (void)start_ang; (void)end_ang; (void)aspect;
}

void graphics_paint(double x, double y, int fill_color, int border_color) {
    (void)x; (void)y; (void)fill_color; (void)border_color;
}

void graphics_draw(const char *cmd) {
    (void)cmd;
}

static void fallback_sleep_ms(uint32_t ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec  = (time_t)(ms / 1000u);
    ts.tv_nsec = (long)((ms % 1000u) * 1000000u);
    nanosleep(&ts, NULL);
#endif
}

static void play_square_tone(double freq_hz, double duration_ms) {
    if (duration_ms <= 0.0) return;
#ifdef _WIN32
    if (freq_hz >= 37.0 && freq_hz < 20000.0) {
        Beep((DWORD)freq_hz, (DWORD)duration_ms);
        return;
    }
#else
    (void)freq_hz;
#endif
    uint32_t rem = (uint32_t)duration_ms;
    while (rem > 0) {
        if (screen_check_break()) break;
        uint32_t step = (rem > 20u) ? 20u : rem;
        fallback_sleep_ms(step);
        rem -= step;
    }
}

void graphics_beep(void) {
#ifdef _WIN32
    Beep(800, 250);
#else
    screen_putchar('\a');
#endif
}

void graphics_sound(double freq_hz, double duration_ticks) {
    double ms = (duration_ticks * 1000.0) / 18.2;
    if (ms <= 0.0) return;
    play_square_tone((freq_hz >= 32767.0) ? 0.0 : freq_hz, ms);
}
#endif

void graphics_play(const char *mml) {
    if (!mml) return;
    static const int note_offsets[7] = { 9, 11, 0, 2, 4, 5, 7 }; /* A B C D E F G */

    size_t i = 0;
    size_t len = strlen(mml);
    while (i < len) {
        if (screen_check_break()) break;
        char c = (char)toupper((unsigned char)mml[i]);
        if (c == ' ' || c == ';') { i++; continue; }
        i++;

        if (c == 'O') {
            int oct = parse_draw_int(mml, &i, g_gw.gfx.play_octave);
            if (oct >= 0 && oct <= 6) g_gw.gfx.play_octave = oct;
        } else if (c == '>') {
            if (g_gw.gfx.play_octave < 6) g_gw.gfx.play_octave++;
        } else if (c == '<') {
            if (g_gw.gfx.play_octave > 0) g_gw.gfx.play_octave--;
        } else if (c == 'L') {
            int nl = parse_draw_int(mml, &i, g_gw.gfx.play_length);
            if (nl >= 1 && nl <= 64) g_gw.gfx.play_length = nl;
        } else if (c == 'T') {
            int tm = parse_draw_int(mml, &i, g_gw.gfx.play_tempo);
            if (tm >= 32 && tm <= 255) g_gw.gfx.play_tempo = tm;
        } else if (c == 'M') {
            if (i < len) {
                char mc = (char)toupper((unsigned char)mml[i++]);
                if (mc == 'N') g_gw.gfx.play_style = 7;
                else if (mc == 'L') g_gw.gfx.play_style = 8;
                else if (mc == 'S') g_gw.gfx.play_style = 6;
            }
        } else if (c == 'P') {
            int pl = parse_draw_int(mml, &i, g_gw.gfx.play_length);
            if (pl < 1) pl = 1;
            double ms = (240000.0 / (double)g_gw.gfx.play_tempo) / (double)pl;
            if (i < len && mml[i] == '.') { ms *= 1.5; i++; }
            play_square_tone(0.0, ms);
        } else if ((c >= 'A' && c <= 'G') || c == 'N') {
            int midi = 0;
            if (c == 'N') {
                int nnum = parse_draw_int(mml, &i, 0);
                if (nnum == 0) {
                    double ms = (240000.0 / (double)g_gw.gfx.play_tempo) / (double)g_gw.gfx.play_length;
                    play_square_tone(0.0, ms);
                    continue;
                }
                midi = nnum + 23;
            } else {
                int semi = note_offsets[c - 'A'];
                if (i < len && (mml[i] == '#' || mml[i] == '+')) { semi++; i++; }
                else if (i < len && mml[i] == '-') { semi--; i++; }
                midi = (g_gw.gfx.play_octave + 1) * 12 + semi;
            }
            int nl = g_gw.gfx.play_length;
            if (i < len && isdigit((unsigned char)mml[i])) {
                nl = parse_draw_int(mml, &i, nl);
                if (nl < 1) nl = 1;
            }
            double full_ms = (240000.0 / (double)g_gw.gfx.play_tempo) / (double)nl;
            while (i < len && mml[i] == '.') { full_ms *= 1.5; i++; }

            double freq = 440.0 * pow(2.0, ((double)midi - 69.0) / 12.0);
            double sound_ms = full_ms * ((double)g_gw.gfx.play_style / 8.0);
            double gap_ms = full_ms - sound_ms;
            play_square_tone(freq, sound_ms);
            if (gap_ms > 1.0) play_square_tone(0.0, gap_ms);
        }
    }
}
