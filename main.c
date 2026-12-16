#include "basic.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#ifndef STDIN_FILENO
#define STDIN_FILENO 0
#endif
#else
#include <unistd.h>
#endif

static bool parse_leading_line_number(const char *line, uint16_t *out_num, const char **out_rest) {
    const char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p)) {
        return false;
    }
    unsigned long val = 0;
    while (isdigit((unsigned char)*p)) {
        val = val * 10 + (unsigned long)(*p - '0');
        if (val > GW_MAX_LINE_NUM) {
            return false;
        }
        p++;
    }
    if (*p == ' ') p++;
    *out_num = (uint16_t)val;
    *out_rest = p;
    return true;
}

int main(int argc, char **argv) {
    gw_init_state();
    graphics_init();
    screen_init();

    bool interactive = isatty(STDIN_FILENO);

    if (argc > 1) {
        if (files_load_program(argv[1], false)) {
            gw_run_program(-1);
            if (!interactive) {
                graphics_shutdown();
                screen_shutdown();
                gw_free_state();
                return 0;
            }
        }
    } else if (interactive) {
        screen_puts(GW_VERSION_BANNER "\n");
        screen_puts(GW_COPYRIGHT_LINE "\n");
        screen_puts("60300 Bytes free\n");
    }

    char line_buf[GW_MAX_LINE_LEN + 2];
    bool need_ok = true;

    while (!g_gw.should_exit) {
        if (g_gw.auto_mode) {
            int idx = gw_find_line_index(g_gw.auto_next);
            screen_printf("%u%s", (unsigned)g_gw.auto_next, (idx >= 0) ? "*" : " ");
            int r = screen_readline(line_buf, sizeof(line_buf), false);
            if (r == -2 || r < 0) {
                g_gw.auto_mode = false;
                need_ok = true;
                if (r < 0) break;
                continue;
            }
            const char *trimmed = line_buf;
            while (*trimmed == ' ' || *trimmed == '\t') trimmed++;
            if (*trimmed != '\0') {
                gw_insert_line(g_gw.auto_next, line_buf);
            }
            uint32_t next_val = (uint32_t)g_gw.auto_next + (uint32_t)g_gw.auto_step;
            if (next_val > GW_MAX_LINE_NUM) {
                g_gw.auto_mode = false;
                need_ok = true;
            } else {
                g_gw.auto_next = (uint16_t)next_val;
            }
            continue;
        }

        if (need_ok && interactive) {
            screen_puts("Ok\n");
        }
        need_ok = false;

        int r = screen_readline(line_buf, sizeof(line_buf), true);
        if (r == -1) {
            break; /* EOF en stdin redirigido */
        }
        if (r == -2) {
            need_ok = true;
            continue;
        }

        const char *p = line_buf;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0') {
            continue;
        }

        uint16_t line_num = 0;
        const char *rest = NULL;
        if (parse_leading_line_number(line_buf, &line_num, &rest)) {
            gw_insert_line(line_num, rest);
            need_ok = false;
        } else {
            if (interactive) {
                screen_scroll_to_bottom();
            }
            gw_exec_line_text(line_buf, true);
            need_ok = true;
        }
    }

    graphics_shutdown();
    screen_shutdown();
    gw_free_state();
    return 0;
}
