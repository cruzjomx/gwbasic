#include "basic.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#define mkdir(p, m) _mkdir(p)
#define rmdir _rmdir
#else
#include <unistd.h>
#endif

GWState g_gw;

/* =========================================================================
 * MENSAJES DE ERROR ESTANDAR GW-BASIC 3.23
 * ========================================================================= */
const char *gw_error_message(GWErrorCode code) {
    switch (code) {
        case GW_ERR_NONE:                return "";
        case GW_ERR_NEXT_WITHOUT_FOR:    return "NEXT without FOR";
        case GW_ERR_SYNTAX:              return "Syntax error";
        case GW_ERR_RETURN_WITHOUT_GOSUB:return "RETURN without GOSUB";
        case GW_ERR_OUT_OF_DATA:         return "Out of DATA";
        case GW_ERR_ILLEGAL_FUNC_CALL:   return "Illegal function call";
        case GW_ERR_OVERFLOW:            return "Overflow";
        case GW_ERR_OUT_OF_MEMORY:       return "Out of memory";
        case GW_ERR_UNDEF_LINE:          return "Undefined line number";
        case GW_ERR_SUBSCRIPT_RANGE:     return "Subscript out of range";
        case GW_ERR_DUPLICATE_DIM:       return "Duplicate Definition";
        case GW_ERR_DIV_BY_ZERO:         return "Division by zero";
        case GW_ERR_ILLEGAL_DIRECT:      return "Illegal direct";
        case GW_ERR_TYPE_MISMATCH:       return "Type mismatch";
        case GW_ERR_OUT_OF_STRING:       return "Out of string space";
        case GW_ERR_STRING_TOO_LONG:     return "String too long";
        case GW_ERR_FORMULA_TOO_COMPLEX: return "Formula too complex";
        case GW_ERR_CANT_CONTINUE:       return "Can't continue";
        case GW_ERR_UNDEF_USER_FUNC:     return "Undefined user function";
        case GW_ERR_NO_RESUME:           return "No RESUME";
        case GW_ERR_RESUME_WITHOUT_ERR:  return "RESUME without error";
        case GW_ERR_MISSING_OPERAND:     return "Missing operand";
        case GW_ERR_LINE_BUFFER_OVF:     return "Line buffer overflow";
        case GW_ERR_FOR_WITHOUT_NEXT:    return "FOR without NEXT";
        case GW_ERR_WEND_WITHOUT_WHILE:  return "WEND without WHILE";
        case GW_ERR_WHILE_WITHOUT_WEND:  return "WHILE without WEND";
        case GW_ERR_BAD_FILE_NAME:       return "Bad file name or number";
        case GW_ERR_FILE_NOT_FOUND:      return "File not found";
        case GW_ERR_BAD_FILE_MODE:       return "Bad file mode";
        case GW_ERR_FILE_ALREADY_OPEN:   return "File already open";
        case GW_ERR_FILE_EXISTS:         return "File already exists";
        case GW_ERR_INPUT_PAST_END:      return "Input past end";
        case GW_ERR_BAD_RECORD_NUM:      return "Bad record number";
        default:                         return "Internal error";
    }
}

void gw_raise_error(GWErrorCode code) {
    if (code == GW_ERR_NONE) return;
    g_gw.last_err = (int)code;
    g_gw.last_erl = g_gw.running ? g_gw.cur_line_num : 0;

    if (g_gw.running && g_gw.on_error_line >= 0 && !g_gw.in_error_handler) {
        int idx = gw_find_line_index((uint16_t)g_gw.on_error_line);
        if (idx >= 0) {
            g_gw.in_error_handler = true;
            g_gw.err_line_idx = g_gw.cur_line_idx;
            g_gw.err_stmt_pos = g_gw.cur_stmt_pos;
            g_gw.jump_pending = true;
            g_gw.jump_line_idx = (size_t)idx;
            g_gw.jump_stmt_pos = 0;
            return;
        }
    }

    if (g_gw.running && !g_gw.direct_mode) {
        screen_printf("\n%s in %u\n", gw_error_message(code), (unsigned)g_gw.cur_line_num);
        g_gw.running = false;
        g_gw.stopped = false;
    } else {
        screen_printf("\n%s\n", gw_error_message(code));
    }
}

/* =========================================================================
 * INICIALIZACION, LIMPIEZA Y ALMACEN DE LINEAS EN MEMORIA
 * ========================================================================= */
static void reset_def_types(void) {
    for (int i = 0; i < 26; i++) {
        g_gw.def_types[i] = TYPE_SINGLE;
    }
    g_gw.option_base = 0;
}

void gw_init_state(void) {
    memset(&g_gw, 0, sizeof(g_gw));
    reset_def_types();
    g_gw.on_error_line = -1;
    g_gw.auto_step = 10;
    g_gw.rng_state = 0x123456u;
    g_gw.last_rnd = 0.0;
    g_gw.gfx.mode = 0;
    g_gw.gfx.draw_scale = 4;
    g_gw.gfx.play_tempo = 120;
    g_gw.gfx.play_octave = 4;
    g_gw.gfx.play_length = 4;
    g_gw.gfx.play_style = 7;
}

void gw_clear_vars(bool close_files) {
    GWVar *v = g_gw.vars;
    while (v) {
        GWVar *nxt = v->next;
        gw_val_free(&v->val);
        free(v);
        v = nxt;
    }
    g_gw.vars = NULL;

    GWArray *a = g_gw.arrays;
    while (a) {
        GWArray *nxt = a->next;
        if (a->data) {
            for (size_t i = 0; i < a->total_elems; i++) {
                gw_val_free(&a->data[i]);
            }
            free(a->data);
        }
        free(a);
        a = nxt;
    }
    g_gw.arrays = NULL;

    GWFnDef *f = g_gw.fns;
    while (f) {
        GWFnDef *nxt = f->next;
        free(f->expr_src);
        free(f);
        f = nxt;
    }
    g_gw.fns = NULL;

    g_gw.for_sp = 0;
    g_gw.gosub_sp = 0;
    g_gw.while_sp = 0;
    g_gw.data_line_idx = 0;
    g_gw.data_pos = 0;
    g_gw.data_initialized = false;
    g_gw.stopped = false;
    g_gw.on_error_line = -1;
    g_gw.in_error_handler = false;

    if (close_files) {
        files_close_all();
    }
}

void gw_new_program(void) {
    gw_clear_vars(true);
    for (size_t i = 0; i < g_gw.line_count; i++) {
        free(g_gw.lines[i].text);
    }
    free(g_gw.lines);
    g_gw.lines = NULL;
    g_gw.line_count = 0;
    g_gw.line_cap = 0;
    g_gw.current_file[0] = '\0';
    reset_def_types();
}

void gw_free_state(void) {
    gw_new_program();
}

int gw_find_line_index(uint16_t line_num) {
    size_t lo = 0;
    size_t hi = g_gw.line_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (g_gw.lines[mid].line_num == line_num) {
            return (int)mid;
        }
        if (g_gw.lines[mid].line_num < line_num) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return -1;
}

bool gw_delete_line_range(int32_t start_line, int32_t end_line) {
    if (start_line < 0) start_line = 0;
    if (end_line > GW_MAX_LINE_NUM) end_line = GW_MAX_LINE_NUM;
    if (start_line > end_line) return false;

    size_t dst = 0;
    bool deleted_any = false;
    for (size_t i = 0; i < g_gw.line_count; i++) {
        uint16_t ln = g_gw.lines[i].line_num;
        if ((int32_t)ln >= start_line && (int32_t)ln <= end_line) {
            free(g_gw.lines[i].text);
            deleted_any = true;
        } else {
            g_gw.lines[dst++] = g_gw.lines[i];
        }
    }
    g_gw.line_count = dst;
    g_gw.stopped = false;
    return deleted_any;
}

bool gw_insert_line(uint16_t line_num, const char *text) {
    if (line_num > GW_MAX_LINE_NUM) {
        return false;
    }
    const char *p = text ? text : "";
    while (*p == ' ' || *p == '\t') p++;

    if (*p == '\0') {
        gw_delete_line_range(line_num, line_num);
        return true;
    }

    size_t tlen = strlen(p);
    char *copy = (char *)malloc(tlen + 1);
    if (!copy) {
        gw_raise_error(GW_ERR_OUT_OF_MEMORY);
        return false;
    }
    memcpy(copy, p, tlen + 1);

    int existing = gw_find_line_index(line_num);
    if (existing >= 0) {
        free(g_gw.lines[existing].text);
        g_gw.lines[existing].text = copy;
        g_gw.lines[existing].len = tlen;
        g_gw.stopped = false;
        return true;
    }

    if (g_gw.line_count >= g_gw.line_cap) {
        size_t new_cap = (g_gw.line_cap == 0) ? 64 : (g_gw.line_cap * 2);
        GWProgramLine *nl = (GWProgramLine *)realloc(g_gw.lines, new_cap * sizeof(GWProgramLine));
        if (!nl) {
            free(copy);
            gw_raise_error(GW_ERR_OUT_OF_MEMORY);
            return false;
        }
        g_gw.lines = nl;
        g_gw.line_cap = new_cap;
    }

    size_t pos = 0;
    while (pos < g_gw.line_count && g_gw.lines[pos].line_num < line_num) {
        pos++;
    }
    if (pos < g_gw.line_count) {
        memmove(&g_gw.lines[pos + 1], &g_gw.lines[pos],
                (g_gw.line_count - pos) * sizeof(GWProgramLine));
    }
    g_gw.lines[pos].line_num = line_num;
    g_gw.lines[pos].text = copy;
    g_gw.lines[pos].len = tlen;
    g_gw.line_count++;
    g_gw.stopped = false;
    return true;
}

/* =========================================================================
 * HELPERS DE PARSEO DE SENTENCIAS Y ESCRITURA CON FORMATO
 * ========================================================================= */
static bool expect_tok(GWLexer *lx, GWTokenType t) {
    if (lx->cur.type != t) {
        if (g_gw.last_err == GW_ERR_NONE) gw_raise_error(GW_ERR_SYNTAX);
        return false;
    }
    lexer_next(lx);
    return true;
}

static bool eval_num(GWLexer *lx, double *out) {
    GWValue v;
    if (!parse_eval_expr(lx, &v)) return false;
    bool ok = false;
    *out = gw_val_to_double(&v, &ok);
    gw_val_free(&v);
    return ok;
}

static bool eval_int(GWLexer *lx, int32_t *out) {
    GWValue v;
    if (!parse_eval_expr(lx, &v)) return false;
    bool ok = false;
    *out = gw_val_to_int(&v, &ok);
    gw_val_free(&v);
    return ok;
}

static bool eval_str(GWLexer *lx, GWValue *out) {
    if (!parse_eval_expr(lx, out)) return false;
    if (out->type != TYPE_STRING) {
        gw_val_free(out);
        if (g_gw.last_err == GW_ERR_NONE) gw_raise_error(GW_ERR_TYPE_MISMATCH);
        return false;
    }
    return true;
}

static bool is_stmt_end(GWTokenType t) {
    return t == TOK_EOF || t == TOK_EOL || t == TOK_COLON || t == TOK_ELSE || t == TOK_APOSTROPHE;
}

static void skip_to_end_of_line(GWLexer *lx) {
    lx->pos = lx->len;
    lx->cur.type = TOK_EOF;
}

/* Salta sobre una rama THEN cuando la condicion IF es falsa, respetando IF anidados */
static bool skip_to_matching_else(GWLexer *lx) {
    int depth = 0;
    while (lx->cur.type != TOK_EOF && lx->cur.type != TOK_EOL) {
        if (lx->cur.type == TOK_REM || lx->cur.type == TOK_APOSTROPHE) {
            return false;
        }
        if (lx->cur.type == TOK_IF) {
            depth++;
        } else if (lx->cur.type == TOK_ELSE) {
            if (depth == 0) {
                lexer_next(lx);
                return true;
            }
            depth--;
        }
        lexer_next(lx);
    }
    return false;
}

static void out_text_str(int fnum, const char *s) {
    if (fnum > 0) {
        files_print(fnum, s);
    } else {
        screen_puts(s);
    }
}

static void format_using_item(const char *fmt, size_t *fmt_idx, size_t fmt_len,
                              const GWValue *val, char *out, size_t cap) {
    size_t i = *fmt_idx;
    size_t o = 0;

    while (i < fmt_len && o + 1 < cap) {
        char c = fmt[i];
        if (c == '_') {
            i++;
            if (i < fmt_len) out[o++] = fmt[i++];
            continue;
        }
        if (c == '!' && val->type == TYPE_STRING) {
            out[o++] = (val->v.s.len > 0) ? val->v.s.data[0] : ' ';
            i++;
            break;
        }
        if (c == '&' && val->type == TYPE_STRING) {
            size_t copy = val->v.s.len;
            if (o + copy >= cap) copy = cap - o - 1;
            memcpy(out + o, val->v.s.data, copy);
            o += copy;
            i++;
            break;
        }
        if (c == '\\' && val->type == TYPE_STRING) {
            size_t j = i + 1;
            while (j < fmt_len && fmt[j] != '\\') j++;
            size_t width = (j < fmt_len) ? (j - i + 1) : 2;
            for (size_t k = 0; k < width && o + 1 < cap; k++) {
                out[o++] = (k < val->v.s.len) ? val->v.s.data[k] : ' ';
            }
            i = (j < fmt_len) ? (j + 1) : fmt_len;
            break;
        }
        if (c == '#' || c == '+' || c == '$' || c == '*' || c == '.') {
            if (val->type == TYPE_STRING) {
                if (g_gw.last_err == GW_ERR_NONE) gw_raise_error(GW_ERR_TYPE_MISMATCH);
                out[o] = '\0';
                *fmt_idx = fmt_len;
                return;
            }
            bool ok = false;
            double d = gw_val_to_double(val, &ok);
            if (!ok) {
                out[o] = '\0';
                *fmt_idx = fmt_len;
                return;
            }

            int int_digits = 0;
            int dec_digits = 0;
            bool has_dot = false;
            bool has_comma = false;
            bool lead_dollar = false;
            bool lead_plus = (c == '+');
            size_t j = i;
            if (fmt[j] == '+') j++;
            while (j < fmt_len && fmt[j] == '$') { lead_dollar = true; int_digits++; j++; }
            while (j < fmt_len && fmt[j] == '*') { int_digits++; j++; }
            while (j < fmt_len) {
                char fc = fmt[j];
                if (fc == '#') {
                    if (has_dot) dec_digits++; else int_digits++;
                    j++;
                } else if (fc == ',' && !has_dot) {
                    has_comma = true;
                    int_digits++;
                    j++;
                } else if (fc == '.' && !has_dot) {
                    has_dot = true;
                    j++;
                } else {
                    break;
                }
            }
            bool trail_minus = (j < fmt_len && fmt[j] == '-');
            if (trail_minus) j++;
            bool trail_plus = (!lead_plus && j < fmt_len && fmt[j] == '+');
            if (trail_plus) j++;

            char num_buf[128];
            double abs_d = fabs(d);
            if (has_dot) {
                snprintf(num_buf, sizeof(num_buf), "%.*f", dec_digits, abs_d);
            } else {
                snprintf(num_buf, sizeof(num_buf), "%.0f", abs_d);
            }

            char with_commas[128];
            if (has_comma) {
                char *dot = strchr(num_buf, '.');
                size_t int_len = dot ? (size_t)(dot - num_buf) : strlen(num_buf);
                size_t wc = 0;
                for (size_t p = 0; p < int_len && wc + 2 < sizeof(with_commas); p++) {
                    if (p > 0 && ((int_len - p) % 3) == 0) {
                        with_commas[wc++] = ',';
                    }
                    with_commas[wc++] = num_buf[p];
                }
                if (dot && wc + strlen(dot) < sizeof(with_commas)) {
                    strcpy(with_commas + wc, dot);
                } else {
                    with_commas[wc] = '\0';
                }
            } else {
                snprintf(with_commas, sizeof(with_commas), "%s", num_buf);
            }

            char prefix[8] = "";
            if (lead_dollar) strcat(prefix, "$");
            if (lead_plus) strcat(prefix, (d < 0.0) ? "-" : "+");
            else if (!trail_minus && !trail_plus && d < 0.0) strcat(prefix, "-");

            char combined[140];
            snprintf(combined, sizeof(combined), "%s%s", prefix, with_commas);
            if (trail_minus) strcat(combined, (d < 0.0) ? "-" : " ");
            else if (trail_plus) strcat(combined, (d < 0.0) ? "-" : "+");

            int total_w = int_digits + (has_dot ? (1 + dec_digits) : 0) + (lead_plus ? 1 : 0) +
                          ((trail_minus || trail_plus) ? 1 : 0);
            int clen = (int)strlen(combined);
            if (clen > total_w && total_w > 0) {
                if (o + 1 < cap) out[o++] = '%';
            } else {
                for (int sp = 0; sp < total_w - clen && o + 1 < cap; sp++) {
                    out[o++] = ' ';
                }
            }
            for (int k = 0; k < clen && o + 1 < cap; k++) {
                out[o++] = combined[k];
            }
            i = j;
            break;
        }
        out[o++] = fmt[i++];
    }
    out[o] = '\0';
    *fmt_idx = i;
}

static bool exec_print_stmt(GWLexer *lx, int fnum, bool is_write) {
    if (lx->cur.type == TOK_USING && !is_write) {
        lexer_next(lx);
        GWValue fmtv;
        if (!eval_str(lx, &fmtv)) return false;
        if (!expect_tok(lx, TOK_SEMI)) {
            gw_val_free(&fmtv);
            return false;
        }

        size_t fmt_idx = 0;
        bool trailing_semi = false;
        while (!is_stmt_end(lx->cur.type)) {
            GWValue v;
            if (!parse_eval_expr(lx, &v)) {
                gw_val_free(&fmtv);
                return false;
            }
            if (fmt_idx >= fmtv.v.s.len) fmt_idx = 0;
            char out[512];
            format_using_item(fmtv.v.s.data, &fmt_idx, fmtv.v.s.len, &v, out, sizeof(out));
            gw_val_free(&v);
            if (g_gw.last_err != GW_ERR_NONE) {
                gw_val_free(&fmtv);
                return false;
            }
            out_text_str(fnum, out);

            if (lx->cur.type == TOK_SEMI || lx->cur.type == TOK_COMMA) {
                trailing_semi = true;
                lexer_next(lx);
                if (is_stmt_end(lx->cur.type)) break;
            } else {
                trailing_semi = false;
                break;
            }
        }
        while (fmt_idx < fmtv.v.s.len) {
            char c = fmtv.v.s.data[fmt_idx];
            if (c == '#' || c == '!' || c == '&' || c == '\\') break;
            char ch_s[2] = { c, '\0' };
            out_text_str(fnum, ch_s);
            fmt_idx++;
        }
        gw_val_free(&fmtv);
        if (!trailing_semi) out_text_str(fnum, "\n");
        return true;
    }

    bool trailing_sep = false;
    bool first_item = true;
    while (!is_stmt_end(lx->cur.type)) {
        trailing_sep = false;
        if (lx->cur.type == TOK_SEMI) {
            trailing_sep = true;
            lexer_next(lx);
            continue;
        }
        if (lx->cur.type == TOK_COMMA) {
            trailing_sep = true;
            if (is_write) {
                out_text_str(fnum, ",");
            } else if (fnum == 0) {
                int col = screen_get_col();
                int next_zone = ((col - 1) / 14 + 1) * 14 + 1;
                if (next_zone > 57) {
                    screen_newline();
                } else {
                    while (screen_get_col() < next_zone) screen_putchar(' ');
                }
            } else {
                out_text_str(fnum, "\t");
            }
            lexer_next(lx);
            continue;
        }

        if ((lx->cur.type == TOK_TAB || lx->cur.type == TOK_SPC) && !is_write) {
            GWTokenType ft = lx->cur.type;
            lexer_next(lx);
            if (!expect_tok(lx, TOK_LPAREN)) return false;
            int32_t n = 0;
            if (!eval_int(lx, &n)) return false;
            if (!expect_tok(lx, TOK_RPAREN)) return false;
            if (ft == TOK_TAB) {
                if (n < 1) n = 1;
                if (n > SCR_COLS) n = ((n - 1) % SCR_COLS) + 1;
                if (fnum == 0) {
                    if (screen_get_col() > n) screen_newline();
                    while (screen_get_col() < n) screen_putchar(' ');
                }
            } else {
                if (n < 0) n = 0;
                for (int i = 0; i < n; i++) out_text_str(fnum, " ");
            }
            first_item = false;
            continue;
        }

        if (is_write && !first_item) {
            out_text_str(fnum, ",");
        }
        first_item = false;

        GWValue v;
        if (!parse_eval_expr(lx, &v)) return false;
        if (v.type == TYPE_STRING) {
            if (is_write) {
                out_text_str(fnum, "\"");
                out_text_str(fnum, v.v.s.data);
                out_text_str(fnum, "\"");
            } else {
                out_text_str(fnum, v.v.s.data);
            }
        } else {
            char nbuf[64];
            gw_format_number(&v, nbuf, sizeof(nbuf), !is_write);
            out_text_str(fnum, nbuf);
            if (!is_write) out_text_str(fnum, " ");
        }
        gw_val_free(&v);

        if (lx->cur.type == TOK_SEMI) {
            trailing_sep = true;
            lexer_next(lx);
        } else if (lx->cur.type == TOK_COMMA) {
            trailing_sep = true;
            if (is_write) {
                out_text_str(fnum, ",");
            } else if (fnum == 0) {
                int col = screen_get_col();
                int next_zone = ((col - 1) / 14 + 1) * 14 + 1;
                if (next_zone > 57) {
                    screen_newline();
                } else {
                    while (screen_get_col() < next_zone) screen_putchar(' ');
                }
            } else {
                out_text_str(fnum, "\t");
            }
            lexer_next(lx);
        }
    }

    if (!trailing_sep || is_write) {
        out_text_str(fnum, "\n");
    }
    return true;
}

/* =========================================================================
 * DATA / READ / RESTORE CON PUNTERO PERSISTENTE
 * ========================================================================= */
static bool assign_value_to_lvalue_target(GWLexer *lx, GWValue *rhs) {
    if (lx->cur.type != TOK_IDENT) {
        if (g_gw.last_err == GW_ERR_NONE) gw_raise_error(GW_ERR_SYNTAX);
        return false;
    }
    char ident[GW_MAX_STR_LEN + 2];
    snprintf(ident, sizeof(ident), "%s", lx->cur.text);
    lexer_next(lx);

    GWValue *dest = NULL;
    GWValType dest_type = TYPE_SINGLE;

    if (lx->cur.type == TOK_LPAREN) {
        lexer_next(lx);
        int indices[GW_MAX_DIMS];
        int ndims = 0;
        while (1) {
            if (ndims >= GW_MAX_DIMS) {
                if (g_gw.last_err == GW_ERR_NONE) gw_raise_error(GW_ERR_SUBSCRIPT_RANGE);
                return false;
            }
            int32_t idx = 0;
            if (!eval_int(lx, &idx)) return false;
            indices[ndims++] = idx;
            if (lx->cur.type == TOK_COMMA) lexer_next(lx);
            else break;
        }
        if (!expect_tok(lx, TOK_RPAREN)) return false;

        GWArray *arr = array_find(ident);
        if (!arr) {
            int def_bounds[GW_MAX_DIMS];
            for (int i = 0; i < ndims; i++) def_bounds[i] = 10;
            if (!array_create(ident, TYPE_SINGLE, ndims, def_bounds)) return false;
            arr = array_find(ident);
        }
        dest = array_elem_ptr(arr, indices, ndims);
        if (!dest) return false;
        dest_type = arr->type;
    } else {
        GWVar *v = var_get_or_create(ident, TYPE_SINGLE);
        if (!v) return false;
        dest = &v->val;
        dest_type = v->type;
    }

    GWValue copy = gw_val_copy(rhs);
    if (!gw_coerce_value(&copy, dest_type)) {
        gw_val_free(&copy);
        return false;
    }
    gw_val_free(dest);
    *dest = copy;
    return true;
}

static bool advance_to_next_data_stmt(void) {
    while (g_gw.data_line_idx < g_gw.line_count) {
        const char *txt = g_gw.lines[g_gw.data_line_idx].text;
        size_t len = g_gw.lines[g_gw.data_line_idx].len;
        size_t p = g_gw.data_pos;

        while (p < len) {
            while (p < len && (txt[p] == ' ' || txt[p] == '\t' || txt[p] == ':')) p++;
            if (p >= len) break;
            if (txt[p] == '\'') break;

            /* Verificar palabra DATA al inicio de sentencia */
            if (p + 4 <= len &&
                toupper((unsigned char)txt[p]) == 'D' &&
                toupper((unsigned char)txt[p + 1]) == 'A' &&
                toupper((unsigned char)txt[p + 2]) == 'T' &&
                toupper((unsigned char)txt[p + 3]) == 'A' &&
                (p + 4 == len || !isalnum((unsigned char)txt[p + 4]))) {
                g_gw.data_pos = p + 4;
                g_gw.data_initialized = true;
                return true;
            }
            /* Verificar REM */
            if (p + 3 <= len &&
                toupper((unsigned char)txt[p]) == 'R' &&
                toupper((unsigned char)txt[p + 1]) == 'E' &&
                toupper((unsigned char)txt[p + 2]) == 'M' &&
                (p + 3 == len || !isalnum((unsigned char)txt[p + 3]))) {
                break;
            }

            /* Avanzar hasta el siguiente ':' fuera de comillas */
            bool in_q = false;
            while (p < len) {
                if (txt[p] == '"') in_q = !in_q;
                else if (!in_q && txt[p] == ':') { p++; break; }
                p++;
            }
        }
        g_gw.data_line_idx++;
        g_gw.data_pos = 0;
    }
    return false;
}

static bool read_next_data_item(char *out, size_t cap, bool *was_quoted) {
    *was_quoted = false;
    while (1) {
        if (!g_gw.data_initialized) {
            if (!advance_to_next_data_stmt()) return false;
        }
        if (g_gw.data_line_idx >= g_gw.line_count) return false;

        const char *txt = g_gw.lines[g_gw.data_line_idx].text;
        size_t len = g_gw.lines[g_gw.data_line_idx].len;
        size_t p = g_gw.data_pos;

        while (p < len && (txt[p] == ' ' || txt[p] == '\t')) p++;
        if (p >= len || txt[p] == ':') {
            if (p < len && txt[p] == ':') p++;
            g_gw.data_pos = p;
            g_gw.data_initialized = false;
            continue;
        }

        size_t o = 0;
        if (txt[p] == '"') {
            *was_quoted = true;
            p++;
            while (p < len && txt[p] != '"') {
                if (o + 1 < cap) out[o++] = txt[p];
                p++;
            }
            if (p < len && txt[p] == '"') p++;
            while (p < len && (txt[p] == ' ' || txt[p] == '\t')) p++;
        } else {
            while (p < len && txt[p] != ',' && txt[p] != ':') {
                if (o + 1 < cap) out[o++] = txt[p];
                p++;
            }
            while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\t')) o--;
        }
        out[o] = '\0';

        if (p < len && txt[p] == ',') {
            g_gw.data_pos = p + 1;
        } else {
            g_gw.data_pos = p;
        }
        return true;
    }
}

static bool exec_read_stmt(GWLexer *lx) {
    while (1) {
        char item[GW_MAX_STR_LEN + 1];
        bool quoted = false;
        if (!read_next_data_item(item, sizeof(item), &quoted)) {
            gw_raise_error(GW_ERR_OUT_OF_DATA);
            return false;
        }

        /* Inspeccionar el tipo del destino antes de parsear */
        GWLexer peek_lx = *lx;
        if (peek_lx.cur.type != TOK_IDENT) {
            gw_raise_error(GW_ERR_SYNTAX);
            return false;
        }
        char ident[GW_MAX_STR_LEN + 2];
        snprintf(ident, sizeof(ident), "%s", peek_lx.cur.text);
        size_t ilen = strlen(ident);
        GWValType expected_t;
        if (ilen > 0 && (ident[ilen - 1] == '%' || ident[ilen - 1] == '!' ||
                         ident[ilen - 1] == '#' || ident[ilen - 1] == '$')) {
            expected_t = lexer_suffix_to_type(ident[ilen - 1], TYPE_SINGLE);
        } else {
            int idx = toupper((unsigned char)ident[0]) - 'A';
            expected_t = (idx >= 0 && idx < 26) ? g_gw.def_types[idx] : TYPE_SINGLE;
        }

        GWValue val;
        if (expected_t == TYPE_STRING) {
            val = gw_val_string(item, strlen(item));
        } else {
            if (quoted) {
                gw_raise_error(GW_ERR_SYNTAX);
                return false;
            }
            char *endp = NULL;
            double d = 0.0;
            if (item[0] == '\0') {
                d = 0.0;
            } else if (item[0] == '&' && (item[1] == 'H' || item[1] == 'h')) {
                d = (double)(int16_t)(uint16_t)strtoul(item + 2, &endp, 16);
            } else {
                d = strtod(item, &endp);
                while (endp && (*endp == ' ' || *endp == '\t')) endp++;
                if (!endp || *endp != '\0') {
                    gw_raise_error(GW_ERR_SYNTAX);
                    return false;
                }
            }
            val = gw_val_double(d);
        }

        bool ok = assign_value_to_lvalue_target(lx, &val);
        gw_val_free(&val);
        if (!ok) return false;

        if (lx->cur.type == TOK_COMMA) {
            lexer_next(lx);
        } else {
            break;
        }
    }
    return true;
}

/* =========================================================================
 * INPUT Y LINE INPUT (CONSOLA Y ARCHIVOS)
 * ========================================================================= */
static bool exec_input_stmt(GWLexer *lx) {
    if (lx->cur.type == TOK_HASH) {
        lexer_next(lx);
        int32_t fnum = 0;
        if (!eval_int(lx, &fnum)) return false;
        if (!expect_tok(lx, TOK_COMMA)) return false;

        while (1) {
            if (lx->cur.type != TOK_IDENT) {
                gw_raise_error(GW_ERR_SYNTAX);
                return false;
            }
            size_t ilen = strlen(lx->cur.text);
            GWValType vt;
            if (ilen > 0 && (lx->cur.text[ilen - 1] == '%' || lx->cur.text[ilen - 1] == '!' ||
                             lx->cur.text[ilen - 1] == '#' || lx->cur.text[ilen - 1] == '$')) {
                vt = lexer_suffix_to_type(lx->cur.text[ilen - 1], TYPE_SINGLE);
            } else {
                int idx = toupper((unsigned char)lx->cur.text[0]) - 'A';
                vt = (idx >= 0 && idx < 26) ? g_gw.def_types[idx] : TYPE_SINGLE;
            }

            char tokbuf[GW_MAX_STR_LEN + 1];
            if (!files_input_token(fnum, tokbuf, sizeof(tokbuf), vt == TYPE_STRING)) {
                return false;
            }
            GWValue val = (vt == TYPE_STRING) ?
                          gw_val_string(tokbuf, strlen(tokbuf)) :
                          gw_val_double(strtod(tokbuf, NULL));
            bool ok = assign_value_to_lvalue_target(lx, &val);
            gw_val_free(&val);
            if (!ok) return false;

            if (lx->cur.type == TOK_COMMA) lexer_next(lx);
            else break;
        }
        return true;
    }

    bool suppress_crlf = false;
    bool show_qmark = true;
    char prompt[GW_MAX_STR_LEN + 1] = "";

    if (lx->cur.type == TOK_SEMI) {
        suppress_crlf = true;
        lexer_next(lx);
    }
    if (lx->cur.type == TOK_STRING) {
        snprintf(prompt, sizeof(prompt), "%s", lx->cur.text);
        lexer_next(lx);
        if (lx->cur.type == TOK_SEMI) {
            show_qmark = true;
            lexer_next(lx);
        } else if (lx->cur.type == TOK_COMMA) {
            show_qmark = false;
            lexer_next(lx);
        } else {
            gw_raise_error(GW_ERR_SYNTAX);
            return false;
        }
    }
    (void)suppress_crlf;

    /* Guardar posicion inicial del lexer para repetir en "?Redo from start" */
    GWLexer vars_start = *lx;
    while (1) {
        *lx = vars_start;
        screen_puts(prompt);
        if (show_qmark) screen_puts("? ");

        char inbuf[512];
        int r = screen_readline(inbuf, sizeof(inbuf), false);
        if (r == -2) {
            g_gw.break_requested = 1;
            return false;
        }
        if (r < 0) return false;

        const char *p = inbuf;
        bool redo = false;
        while (1) {
            while (*p == ' ' || *p == '\t') p++;
            char field[GW_MAX_STR_LEN + 1];
            size_t fo = 0;
            bool quoted = false;
            if (*p == '"') {
                quoted = true;
                p++;
                while (*p && *p != '"') {
                    if (fo + 1 < sizeof(field)) field[fo++] = *p;
                    p++;
                }
                if (*p == '"') p++;
                while (*p == ' ' || *p == '\t') p++;
            } else {
                while (*p && *p != ',') {
                    if (fo + 1 < sizeof(field)) field[fo++] = *p;
                    p++;
                }
                while (fo > 0 && (field[fo - 1] == ' ' || field[fo - 1] == '\t')) fo--;
            }
            field[fo] = '\0';

            if (lx->cur.type != TOK_IDENT) {
                gw_raise_error(GW_ERR_SYNTAX);
                return false;
            }
            size_t ilen = strlen(lx->cur.text);
            GWValType vt;
            if (ilen > 0 && (lx->cur.text[ilen - 1] == '%' || lx->cur.text[ilen - 1] == '!' ||
                             lx->cur.text[ilen - 1] == '#' || lx->cur.text[ilen - 1] == '$')) {
                vt = lexer_suffix_to_type(lx->cur.text[ilen - 1], TYPE_SINGLE);
            } else {
                int idx = toupper((unsigned char)lx->cur.text[0]) - 'A';
                vt = (idx >= 0 && idx < 26) ? g_gw.def_types[idx] : TYPE_SINGLE;
            }

            GWValue val;
            if (vt == TYPE_STRING) {
                val = gw_val_string(field, strlen(field));
            } else {
                if (quoted) { redo = true; break; }
                if (field[0] == '\0') {
                    val = gw_val_double(0.0);
                } else {
                    char *endp = NULL;
                    double d = strtod(field, &endp);
                    if (!endp || *endp != '\0') { redo = true; break; }
                    val = gw_val_double(d);
                }
            }

            bool ok = assign_value_to_lvalue_target(lx, &val);
            gw_val_free(&val);
            if (!ok) return false;

            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (*p != ',') { redo = true; break; }
                p++;
            } else {
                if (*p != '\0') redo = true;
                break;
            }
        }

        if (!redo) return true;
        screen_puts("?Redo from start\n");
    }
}

static bool exec_line_input_stmt(GWLexer *lx) {
    if (lx->cur.type == TOK_HASH) {
        lexer_next(lx);
        int32_t fnum = 0;
        if (!eval_int(lx, &fnum)) return false;
        if (!expect_tok(lx, TOK_COMMA)) return false;
        char inbuf[GW_MAX_STR_LEN + 1];
        if (!files_input_line(fnum, inbuf, sizeof(inbuf))) return false;
        GWValue v = gw_val_string(inbuf, strlen(inbuf));
        bool ok = assign_value_to_lvalue_target(lx, &v);
        gw_val_free(&v);
        return ok;
    }

    if (lx->cur.type == TOK_SEMI) lexer_next(lx);
    if (lx->cur.type == TOK_STRING) {
        screen_puts(lx->cur.text);
        lexer_next(lx);
        if (lx->cur.type != TOK_SEMI && lx->cur.type != TOK_COMMA) {
            gw_raise_error(GW_ERR_SYNTAX);
            return false;
        }
        lexer_next(lx);
    }

    char inbuf[GW_MAX_STR_LEN + 1];
    int r = screen_readline(inbuf, sizeof(inbuf), false);
    if (r == -2) {
        g_gw.break_requested = 1;
        return false;
    }
    if (r < 0) return false;

    GWValue v = gw_val_string(inbuf, strlen(inbuf));
    bool ok = assign_value_to_lvalue_target(lx, &v);
    gw_val_free(&v);
    return ok;
}

/* =========================================================================
 * ESCANEO ADELANTADO FOR->NEXT Y WHILE->WEND
 * ========================================================================= */
static bool skip_for_body_to_next(size_t start_line_idx, size_t start_pos) {
    int depth = 1;
    size_t li = start_line_idx;
    size_t pos = start_pos;

    while (li < g_gw.line_count) {
        GWLexer lx;
        lexer_init(&lx, g_gw.lines[li].text + pos);
        while (lx.cur.type != TOK_EOF && lx.cur.type != TOK_EOL) {
            if (lx.cur.type == TOK_REM || lx.cur.type == TOK_APOSTROPHE) break;
            if (lx.cur.type == TOK_FOR) {
                depth++;
                lexer_next(&lx);
            } else if (lx.cur.type == TOK_NEXT) {
                depth--;
                lexer_next(&lx);
                while (lx.cur.type == TOK_IDENT || lx.cur.type == TOK_COMMA) {
                    if (lx.cur.type == TOK_IDENT && depth > 0) {
                        /* Multi-NEXT: NEXT J, I */
                    }
                    lexer_next(&lx);
                }
                if (depth <= 0) {
                    g_gw.jump_pending = true;
                    g_gw.jump_line_idx = li;
                    g_gw.jump_stmt_pos = pos + lx.cur.pos;
                    return true;
                }
            } else {
                lexer_next(&lx);
            }
        }
        li++;
        pos = 0;
    }
    gw_raise_error(GW_ERR_FOR_WITHOUT_NEXT);
    return false;
}

static bool skip_while_body_to_wend(size_t start_line_idx, size_t start_pos) {
    int depth = 1;
    size_t li = start_line_idx;
    size_t pos = start_pos;

    while (li < g_gw.line_count) {
        GWLexer lx;
        lexer_init(&lx, g_gw.lines[li].text + pos);
        while (lx.cur.type != TOK_EOF && lx.cur.type != TOK_EOL) {
            if (lx.cur.type == TOK_REM || lx.cur.type == TOK_APOSTROPHE) break;
            if (lx.cur.type == TOK_WHILE) {
                depth++;
                lexer_next(&lx);
            } else if (lx.cur.type == TOK_WEND) {
                depth--;
                lexer_next(&lx);
                if (depth <= 0) {
                    g_gw.jump_pending = true;
                    g_gw.jump_line_idx = li;
                    g_gw.jump_stmt_pos = pos + lx.cur.pos;
                    return true;
                }
            } else {
                lexer_next(&lx);
            }
        }
        li++;
        pos = 0;
    }
    gw_raise_error(GW_ERR_WHILE_WITHOUT_WEND);
    return false;
}

/* =========================================================================
 * COMANDOS DE EDICION, LISTADO, RENUMBER Y HELP
 * ========================================================================= */
static void exec_list_cmd(GWLexer *lx) {
    int32_t start_l = 0;
    int32_t end_l = GW_MAX_LINE_NUM;

    if (lx->cur.type == TOK_NUMBER) {
        start_l = lx->cur.int_val;
        end_l = start_l;
        lexer_next(lx);
        if (lx->cur.type == TOK_MINUS) {
            lexer_next(lx);
            if (lx->cur.type == TOK_NUMBER) {
                end_l = lx->cur.int_val;
                lexer_next(lx);
            } else {
                end_l = GW_MAX_LINE_NUM;
            }
        }
    } else if (lx->cur.type == TOK_MINUS) {
        lexer_next(lx);
        if (lx->cur.type == TOK_NUMBER) {
            end_l = lx->cur.int_val;
            lexer_next(lx);
        }
    }

    for (size_t i = 0; i < g_gw.line_count; i++) {
        if (screen_check_break()) {
            screen_clear_break();
            screen_puts("Break\n");
            break;
        }
        uint16_t ln = g_gw.lines[i].line_num;
        if ((int32_t)ln >= start_l && (int32_t)ln <= end_l) {
            screen_printf("%u %s\n", (unsigned)ln, g_gw.lines[i].text);
        }
    }
}

/* Reescribe referencias GOTO/GOSUB/THEN/ELSE/RESTORE/RESUME tras RENUM */
static char *renum_rewrite_line(const char *src, const uint16_t *old_nums,
                                const uint16_t *new_nums, size_t count) {
    char out[GW_MAX_LINE_LEN * 2 + 16];
    size_t o = 0;
    size_t len = strlen(src);
    size_t i = 0;

    while (i < len && o + 16 < sizeof(out)) {
        if (src[i] == '"') {
            out[o++] = src[i++];
            while (i < len && src[i] != '"' && o + 2 < sizeof(out)) {
                out[o++] = src[i++];
            }
            if (i < len && o + 2 < sizeof(out)) out[o++] = src[i++];
            continue;
        }
        if (src[i] == '\'') {
            while (i < len && o + 2 < sizeof(out)) out[o++] = src[i++];
            break;
        }

        if (isalpha((unsigned char)src[i])) {
            size_t start = i;
            char kw[32];
            size_t kl = 0;
            while (i < len && isalpha((unsigned char)src[i])) {
                if (kl + 1 < sizeof(kw)) kw[kl++] = (char)toupper((unsigned char)src[i]);
                i++;
            }
            kw[kl] = '\0';
            for (size_t k = start; k < i && o + 2 < sizeof(out); k++) out[o++] = src[k];

            if (strcmp(kw, "REM") == 0) {
                while (i < len && o + 2 < sizeof(out)) out[o++] = src[i++];
                break;
            }
            if (strcmp(kw, "GOTO") == 0 || strcmp(kw, "GOSUB") == 0 ||
                strcmp(kw, "THEN") == 0 || strcmp(kw, "ELSE") == 0 ||
                strcmp(kw, "RESTORE") == 0 || strcmp(kw, "RESUME") == 0) {
                while (i < len) {
                    while (i < len && (src[i] == ' ' || src[i] == '\t') && o + 2 < sizeof(out)) {
                        out[o++] = src[i++];
                    }
                    if (i < len && isdigit((unsigned char)src[i])) {
                        char *ep = NULL;
                        long old_ln = strtol(src + i, &ep, 10);
                        long mapped = old_ln;
                        for (size_t m = 0; m < count; m++) {
                            if (old_nums[m] == (uint16_t)old_ln) {
                                mapped = new_nums[m];
                                break;
                            }
                        }
                        int written = snprintf(out + o, sizeof(out) - o, "%ld", mapped);
                        if (written > 0) o += (size_t)written;
                        i = (size_t)(ep - src);
                        while (i < len && (src[i] == ' ' || src[i] == '\t') && o + 2 < sizeof(out)) {
                            out[o++] = src[i++];
                        }
                        if (i < len && src[i] == ',') {
                            out[o++] = src[i++];
                            continue;
                        }
                    }
                    break;
                }
            }
            continue;
        }

        out[o++] = src[i++];
    }
    out[o] = '\0';

    char *res = (char *)malloc(o + 1);
    if (res) memcpy(res, out, o + 1);
    return res;
}

static bool exec_renum_cmd(GWLexer *lx) {
    int32_t new_num = 10;
    int32_t old_num = 0;
    int32_t step = 10;

    if (!is_stmt_end(lx->cur.type)) {
        if (lx->cur.type != TOK_COMMA) {
            if (!eval_int(lx, &new_num)) return false;
        }
        if (lx->cur.type == TOK_COMMA) {
            lexer_next(lx);
            if (lx->cur.type != TOK_COMMA && !is_stmt_end(lx->cur.type)) {
                if (!eval_int(lx, &old_num)) return false;
            }
        }
        if (lx->cur.type == TOK_COMMA) {
            lexer_next(lx);
            if (!is_stmt_end(lx->cur.type)) {
                if (!eval_int(lx, &step)) return false;
            }
        }
    }

    if (step <= 0 || new_num < 0 || new_num > GW_MAX_LINE_NUM) {
        gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL);
        return false;
    }
    if (g_gw.line_count == 0) return true;

    size_t start_idx = 0;
    while (start_idx < g_gw.line_count && (int32_t)g_gw.lines[start_idx].line_num < old_num) {
        start_idx++;
    }
    if (start_idx >= g_gw.line_count) return true;
    if (start_idx > 0 && new_num <= (int32_t)g_gw.lines[start_idx - 1].line_num) {
        gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL);
        return false;
    }

    size_t n = g_gw.line_count;
    uint16_t *old_nums = (uint16_t *)malloc(n * sizeof(uint16_t));
    uint16_t *new_nums = (uint16_t *)malloc(n * sizeof(uint16_t));
    if (!old_nums || !new_nums) {
        free(old_nums);
        free(new_nums);
        gw_raise_error(GW_ERR_OUT_OF_MEMORY);
        return false;
    }

    int32_t cur = new_num;
    for (size_t i = 0; i < n; i++) {
        old_nums[i] = g_gw.lines[i].line_num;
        if (i < start_idx) {
            new_nums[i] = old_nums[i];
        } else {
            if (cur > GW_MAX_LINE_NUM) {
                free(old_nums);
                free(new_nums);
                gw_raise_error(GW_ERR_OVERFLOW);
                return false;
            }
            new_nums[i] = (uint16_t)cur;
            cur += step;
        }
    }

    for (size_t i = 0; i < n; i++) {
        g_gw.lines[i].line_num = new_nums[i];
        char *rewritten = renum_rewrite_line(g_gw.lines[i].text, old_nums, new_nums, n);
        if (rewritten) {
            free(g_gw.lines[i].text);
            g_gw.lines[i].text = rewritten;
            g_gw.lines[i].len = strlen(rewritten);
        }
    }

    free(old_nums);
    free(new_nums);
    return true;
}

void gw_cmd_help(const char *topic) {
    char up[32] = "";
    if (topic) {
        size_t j = 0;
        for (size_t i = 0; topic[i] && j + 1 < sizeof(up); i++) {
            up[j++] = (char)toupper((unsigned char)topic[i]);
        }
        up[j] = '\0';
    }

    if (up[0] == '\0') {
        screen_puts("GW-BASIC 3.23 - Quick Help (use HELP \"COMMAND\" for details):\n");
        screen_puts("  Editing : LIST, NEW, RUN, DELETE, AUTO, RENUM, EDIT, TRON, TROFF\n");
        screen_puts("  Control : IF..THEN..ELSE, GOTO, GOSUB..RETURN, ON..GOTO, FOR..NEXT, WHILE..WEND\n");
        screen_puts("  Data    : DIM, DATA, READ, RESTORE, SWAP, DEF FN, PEEK, POKE, DEFINT/STR\n");
        screen_puts("  Strings : LEN, LEFT$, RIGHT$, MID$ (func & L-Value), INSTR, CHR$, ASC, UCASE$\n");
        screen_puts("  Screen  : CLS, LOCATE, COLOR, KEY, SCREEN, INKEY$, PRINT [USING], INPUT\n");
        screen_puts("  Files   : LOAD, SAVE [,A], MERGE, FILES, KILL, NAME, OPEN/CLOSE/PRINT#/INPUT#\n");
        screen_puts("  Graphics: SCREEN 1/2, PSET, PRESET, LINE [B|BF], CIRCLE, PAINT, DRAW, SOUND, PLAY\n");
        return;
    }

    if (strcmp(up, "PRINT") == 0 || strcmp(up, "?") == 0) {
        screen_puts("PRINT [expr][;|,][...]  |  PRINT USING \"fmt\"; expr\n");
        screen_puts("  Example: 10 PRINT \"Hello\"; A%; : PRINT USING \"###.##\"; 12.5\n");
    } else if (strcmp(up, "MID$") == 0) {
        screen_puts("MID$(str$, pos [, len])  /  MID$(str$, pos [, len]) = repl$\n");
        screen_puts("  Example: 10 A$=\"HOME\": MID$(A$,1,1)=\"D\": PRINT A$  -> DOME\n");
    } else if (strcmp(up, "FOR") == 0 || strcmp(up, "NEXT") == 0) {
        screen_puts("FOR var = start TO end [STEP step] ... NEXT [var]\n");
        screen_puts("  Example: 10 FOR I=1 TO 10 STEP 2: PRINT I;: NEXT I\n");
    } else if (strcmp(up, "DIM") == 0) {
        screen_puts("DIM name(dim1 [, dim2, ...]) [, ...]\n");
        screen_puts("  Example: 10 OPTION BASE 1: DIM C(5,5): C(2,3)=42\n");
    } else if (strcmp(up, "DATA") == 0 || strcmp(up, "READ") == 0 || strcmp(up, "RESTORE") == 0) {
        screen_puts("DATA c1, c2... / READ var1, var2... / RESTORE [line]\n");
        screen_puts("  Example: 10 READ A$: PRINT A$: RESTORE 100: DATA \"HELLO\"\n");
    } else if (strcmp(up, "INKEY$") == 0) {
        screen_puts("INKEY$ -> Returns pressed key without waiting for Enter (\"\" if none).\n");
        screen_puts("  Example: 10 K$=INKEY$: IF K$=\"\" THEN 10 ELSE PRINT ASC(K$)\n");
    } else if (strcmp(up, "LOCATE") == 0 || strcmp(up, "COLOR") == 0) {
        screen_puts("LOCATE [row] [,[col] [,cursor]]  /  COLOR [fg] [,[bg]]\n");
        screen_puts("  Example: 10 COLOR 14,1: LOCATE 12,30: PRINT \"CENTERED\"\n");
    } else if (strcmp(up, "OPEN") == 0 || strcmp(up, "CLOSE") == 0) {
        screen_puts("OPEN \"O\"|\"I\"|\"A\", #n, \"file\" ... PRINT #n / INPUT #n / CLOSE #n\n");
        screen_puts("  Example: 10 OPEN \"O\",#1,\"DAT.TXT\": PRINT #1,\"OK\": CLOSE #1\n");
    } else if (strcmp(up, "SCREEN") == 0 || strcmp(up, "LINE") == 0 || strcmp(up, "CIRCLE") == 0) {
        screen_puts("SCREEN 0|1|2  |  PSET(x,y),c  |  LINE(x1,y1)-(x2,y2),c[,B|BF]\n");
        screen_puts("CIRCLE(x,y),r[,c[,start,end,aspect]]  |  PAINT(x,y),fill,border\n");
    } else if (strcmp(up, "DRAW") == 0 || strcmp(up, "PLAY") == 0 || strcmp(up, "SOUND") == 0) {
        screen_puts("DRAW \"U10 R10 D10 L10\"  |  SOUND freq, ticks  |  PLAY \"O4 C D E\"\n");
    } else {
        screen_printf("Command '%s': run HELP with no arguments to see the full list.\n", up);
    }
}

/* =========================================================================
 * EJECUTOR PRINCIPAL DE UNA SENTENCIA INDIVIDUAL
 * ========================================================================= */
static bool exec_single_statement(GWLexer *lx, bool is_direct, bool *stop_line) {
    *stop_line = false;
    if (is_stmt_end(lx->cur.type)) return true;

    GWTokenType t = lx->cur.type;
    switch (t) {
        case TOK_REM:
        case TOK_APOSTROPHE:
        case TOK_DATA:
            skip_to_end_of_line(lx);
            *stop_line = true;
            return true;

        case TOK_LET:
            lexer_next(lx);
            return parse_assign_lvalue(lx);

        case TOK_IDENT:
        case TOK_MID_S:
            return parse_assign_lvalue(lx);

        case TOK_TIME_S:
        case TOK_DATE_S: {
            lexer_next(lx);
            if (!expect_tok(lx, TOK_EQ)) return false;
            GWValue s;
            if (!eval_str(lx, &s)) return false;
            gw_val_free(&s);
            return true;
        }

        case TOK_PRINT:
        case TOK_QUESTION:
            lexer_next(lx);
            if (lx->cur.type == TOK_HASH) {
                lexer_next(lx);
                int32_t fnum = 0;
                if (!eval_int(lx, &fnum)) return false;
                if (!expect_tok(lx, TOK_COMMA)) return false;
                return exec_print_stmt(lx, fnum, false);
            }
            return exec_print_stmt(lx, 0, false);

        case TOK_WRITE:
            lexer_next(lx);
            if (lx->cur.type == TOK_HASH) {
                lexer_next(lx);
                int32_t fnum = 0;
                if (!eval_int(lx, &fnum)) return false;
                if (!expect_tok(lx, TOK_COMMA)) return false;
                return exec_print_stmt(lx, fnum, true);
            }
            return exec_print_stmt(lx, 0, true);

        case TOK_INPUT:
            lexer_next(lx);
            return exec_input_stmt(lx);

        case TOK_LINE: {
            lexer_next(lx);
            if (lx->cur.type == TOK_INPUT) {
                lexer_next(lx);
                return exec_line_input_stmt(lx);
            }
            /* LINE [[STEP](x1,y1)] - [STEP](x2,y2) [, [color] [, B|BF [, style]]] */
            double x1 = g_gw.gfx.last_x;
            double y1 = g_gw.gfx.last_y;
            if (lx->cur.type != TOK_MINUS) {
                bool step1 = false;
                if (lx->cur.type == TOK_STEP) { step1 = true; lexer_next(lx); }
                if (!expect_tok(lx, TOK_LPAREN)) return false;
                if (!eval_num(lx, &x1)) return false;
                if (!expect_tok(lx, TOK_COMMA)) return false;
                if (!eval_num(lx, &y1)) return false;
                if (!expect_tok(lx, TOK_RPAREN)) return false;
                if (step1) { x1 += g_gw.gfx.last_x; y1 += g_gw.gfx.last_y; }
            }
            if (!expect_tok(lx, TOK_MINUS)) return false;
            bool step2 = false;
            if (lx->cur.type == TOK_STEP) { step2 = true; lexer_next(lx); }
            if (!expect_tok(lx, TOK_LPAREN)) return false;
            double x2 = 0.0, y2 = 0.0;
            if (!eval_num(lx, &x2)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_num(lx, &y2)) return false;
            if (!expect_tok(lx, TOK_RPAREN)) return false;
            if (step2) { x2 += x1; y2 += y1; }

            int color = g_gw.gfx.fg_color;
            int box_mode = 0;
            uint16_t style = 0xFFFFu;
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (lx->cur.type != TOK_COMMA && !is_stmt_end(lx->cur.type)) {
                    int32_t c = 0;
                    if (!eval_int(lx, &c)) return false;
                    color = c;
                }
                if (lx->cur.type == TOK_COMMA) {
                    lexer_next(lx);
                    if (lx->cur.type == TOK_IDENT) {
                        if (strcmp(lx->cur.text, "B") == 0) box_mode = 1;
                        else if (strcmp(lx->cur.text, "BF") == 0) box_mode = 2;
                        else { gw_raise_error(GW_ERR_SYNTAX); return false; }
                        lexer_next(lx);
                    }
                    if (lx->cur.type == TOK_COMMA) {
                        lexer_next(lx);
                        int32_t st = 0;
                        if (!eval_int(lx, &st)) return false;
                        style = (uint16_t)st;
                    }
                }
            }
            graphics_line(x1, y1, x2, y2, color, box_mode, style);
            return true;
        }

        case TOK_IF: {
            lexer_next(lx);
            double cond = 0.0;
            if (!eval_num(lx, &cond)) return false;
            if (lx->cur.type == TOK_THEN) {
                lexer_next(lx);
            } else if (lx->cur.type != TOK_GOTO) {
                gw_raise_error(GW_ERR_SYNTAX);
                return false;
            }

            if (cond != 0.0) {
                if (lx->cur.type == TOK_NUMBER) {
                    int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
                    if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
                    g_gw.jump_pending = true;
                    g_gw.jump_line_idx = (size_t)idx;
                    g_gw.jump_stmt_pos = 0;
                    *stop_line = true;
                    return true;
                }
                /* Ejecutar cuerpo THEN hasta ELSE o fin de linea */
                while (!is_stmt_end(lx->cur.type) && !g_gw.jump_pending &&
                       (g_gw.last_err == GW_ERR_NONE || g_gw.in_error_handler)) {
                    bool sub_stop = false;
                    if (!exec_single_statement(lx, is_direct, &sub_stop)) return false;
                    if (sub_stop || g_gw.jump_pending || (!is_direct && !g_gw.running)) {
                        *stop_line = true;
                        return true;
                    }
                    if (lx->cur.type == TOK_COLON) lexer_next(lx);
                    else if (lx->cur.type == TOK_ELSE) break;
                    else break;
                }
                skip_to_end_of_line(lx);
                *stop_line = true;
                return true;
            } else {
                if (skip_to_matching_else(lx)) {
                    if (lx->cur.type == TOK_NUMBER) {
                        int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
                        if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
                        g_gw.jump_pending = true;
                        g_gw.jump_line_idx = (size_t)idx;
                        g_gw.jump_stmt_pos = 0;
                        *stop_line = true;
                        return true;
                    }
                    while (!is_stmt_end(lx->cur.type) && !g_gw.jump_pending &&
                           (g_gw.last_err == GW_ERR_NONE || g_gw.in_error_handler)) {
                        bool sub_stop = false;
                        if (!exec_single_statement(lx, is_direct, &sub_stop)) return false;
                        if (sub_stop || g_gw.jump_pending || (!is_direct && !g_gw.running)) {
                            *stop_line = true;
                            return true;
                        }
                        if (lx->cur.type == TOK_COLON) lexer_next(lx);
                        else break;
                    }
                }
                skip_to_end_of_line(lx);
                *stop_line = true;
                return true;
            }
        }

        case TOK_ELSE:
            skip_to_end_of_line(lx);
            *stop_line = true;
            return true;

        case TOK_GOTO: {
            lexer_next(lx);
            if (lx->cur.type != TOK_NUMBER) { gw_raise_error(GW_ERR_SYNTAX); return false; }
            int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
            if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
            lexer_next(lx);
            if (is_direct) {
                gw_run_program(g_gw.lines[idx].line_num);
            } else {
                g_gw.jump_pending = true;
                g_gw.jump_line_idx = (size_t)idx;
                g_gw.jump_stmt_pos = 0;
            }
            *stop_line = true;
            return true;
        }

        case TOK_GOSUB: {
            lexer_next(lx);
            if (lx->cur.type != TOK_NUMBER) { gw_raise_error(GW_ERR_SYNTAX); return false; }
            int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
            if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
            lexer_next(lx);
            if (g_gw.gosub_sp >= GW_MAX_GOSUB_DEPTH) {
                gw_raise_error(GW_ERR_OUT_OF_MEMORY);
                return false;
            }
            if (lx->cur.type == TOK_COLON) lexer_next(lx);
            g_gw.gosub_stack[g_gw.gosub_sp].ret_line_idx = g_gw.cur_line_idx;
            g_gw.gosub_stack[g_gw.gosub_sp].ret_stmt_pos = g_gw.cur_stmt_pos + lx->cur.pos;
            g_gw.gosub_sp++;
            g_gw.jump_pending = true;
            g_gw.jump_line_idx = (size_t)idx;
            g_gw.jump_stmt_pos = 0;
            *stop_line = true;
            return true;
        }

        case TOK_RETURN: {
            lexer_next(lx);
            if (g_gw.gosub_sp <= 0) {
                gw_raise_error(GW_ERR_RETURN_WITHOUT_GOSUB);
                return false;
            }
            g_gw.gosub_sp--;
            while (g_gw.for_sp > 0 && g_gw.for_stack[g_gw.for_sp - 1].gosub_sp > g_gw.gosub_sp) {
                g_gw.for_sp--;
            }
            while (g_gw.while_sp > 0 && g_gw.while_stack[g_gw.while_sp - 1].gosub_sp > g_gw.gosub_sp) {
                g_gw.while_sp--;
            }
            if (lx->cur.type == TOK_NUMBER) {
                int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
                if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
                g_gw.jump_pending = true;
                g_gw.jump_line_idx = (size_t)idx;
                g_gw.jump_stmt_pos = 0;
            } else {
                g_gw.jump_pending = true;
                g_gw.jump_line_idx = g_gw.gosub_stack[g_gw.gosub_sp].ret_line_idx;
                g_gw.jump_stmt_pos = g_gw.gosub_stack[g_gw.gosub_sp].ret_stmt_pos;
            }
            *stop_line = true;
            return true;
        }

        case TOK_ON: {
            lexer_next(lx);
            if (lx->cur.type == TOK_ERROR) {
                lexer_next(lx);
                if (!expect_tok(lx, TOK_GOTO)) return false;
                if (lx->cur.type != TOK_NUMBER) { gw_raise_error(GW_ERR_SYNTAX); return false; }
                int32_t ln = lx->cur.int_val;
                lexer_next(lx);
                if (ln == 0) {
                    g_gw.on_error_line = -1;
                } else {
                    if (gw_find_line_index((uint16_t)ln) < 0) {
                        gw_raise_error(GW_ERR_UNDEF_LINE);
                        return false;
                    }
                    g_gw.on_error_line = ln;
                }
                return true;
            }

            int32_t sel = 0;
            if (!eval_int(lx, &sel)) return false;
            if (sel < 0 || sel > 255) {
                gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            bool is_gosub = false;
            if (lx->cur.type == TOK_GOTO) lexer_next(lx);
            else if (lx->cur.type == TOK_GOSUB) { is_gosub = true; lexer_next(lx); }
            else { gw_raise_error(GW_ERR_SYNTAX); return false; }

            uint16_t targets[64];
            int tcount = 0;
            while (lx->cur.type == TOK_NUMBER && tcount < 64) {
                targets[tcount++] = (uint16_t)lx->cur.int_val;
                lexer_next(lx);
                if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                else break;
            }

            if (sel >= 1 && sel <= tcount) {
                int idx = gw_find_line_index(targets[sel - 1]);
                if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
                if (is_gosub) {
                    if (g_gw.gosub_sp >= GW_MAX_GOSUB_DEPTH) {
                        gw_raise_error(GW_ERR_OUT_OF_MEMORY);
                        return false;
                    }
                    if (lx->cur.type == TOK_COLON) lexer_next(lx);
                    g_gw.gosub_stack[g_gw.gosub_sp].ret_line_idx = g_gw.cur_line_idx;
                    g_gw.gosub_stack[g_gw.gosub_sp].ret_stmt_pos = g_gw.cur_stmt_pos + lx->cur.pos;
                    g_gw.gosub_sp++;
                }
                g_gw.jump_pending = true;
                g_gw.jump_line_idx = (size_t)idx;
                g_gw.jump_stmt_pos = 0;
                *stop_line = true;
            }
            return true;
        }

        case TOK_FOR: {
            lexer_next(lx);
            if (lx->cur.type != TOK_IDENT) { gw_raise_error(GW_ERR_SYNTAX); return false; }
            char var_name[GW_MAX_STR_LEN + 2];
            snprintf(var_name, sizeof(var_name), "%s", lx->cur.text);
            lexer_next(lx);
            if (!expect_tok(lx, TOK_EQ)) return false;

            double start_v = 0.0, limit_v = 0.0, step_v = 1.0;
            if (!eval_num(lx, &start_v)) return false;
            if (!expect_tok(lx, TOK_TO)) return false;
            if (!eval_num(lx, &limit_v)) return false;
            if (lx->cur.type == TOK_STEP) {
                lexer_next(lx);
                if (!eval_num(lx, &step_v)) return false;
            }

            GWVar *v = var_get_or_create(var_name, TYPE_SINGLE);
            if (!v || v->type == TYPE_STRING) {
                if (g_gw.last_err == GW_ERR_NONE) gw_raise_error(GW_ERR_TYPE_MISMATCH);
                return false;
            }
            GWValue sv = gw_val_double(start_v);
            if (!gw_coerce_value(&sv, v->type)) return false;
            gw_val_free(&v->val);
            v->val = sv;

            /* Reemplazar marco FOR previo de la misma variable dentro del mismo GOSUB */
            for (int f = g_gw.for_sp - 1; f >= 0; f--) {
                if (g_gw.for_stack[f].gosub_sp < g_gw.gosub_sp) break;
                if (strcmp(g_gw.for_stack[f].var_name, v->name) == 0) {
                    g_gw.for_sp = f;
                    break;
                }
            }

            size_t body_pos = g_gw.cur_stmt_pos + lx->cur.pos;
            if (lx->cur.type == TOK_COLON) {
                GWLexer peek_lx = *lx;
                lexer_next(&peek_lx);
                body_pos = g_gw.cur_stmt_pos + peek_lx.cur.pos;
            }

            if ((step_v >= 0.0 && start_v > limit_v) || (step_v < 0.0 && start_v < limit_v)) {
                if (!is_direct) {
                    skip_for_body_to_next(g_gw.cur_line_idx, body_pos);
                    *stop_line = true;
                } else {
                    int d = 1;
                    while (lx->cur.type != TOK_EOF && lx->cur.type != TOK_EOL) {
                        if (lx->cur.type == TOK_REM || lx->cur.type == TOK_APOSTROPHE) break;
                        if (lx->cur.type == TOK_FOR) {
                            d++;
                            lexer_next(lx);
                        } else if (lx->cur.type == TOK_NEXT) {
                            d--;
                            lexer_next(lx);
                            while (lx->cur.type == TOK_IDENT || lx->cur.type == TOK_COMMA) {
                                lexer_next(lx);
                            }
                            if (d <= 0) break;
                        } else {
                            lexer_next(lx);
                        }
                    }
                    if (d > 0) {
                        gw_raise_error(GW_ERR_FOR_WITHOUT_NEXT);
                        return false;
                    }
                }
                return true;
            }

            if (g_gw.for_sp >= GW_MAX_FOR_DEPTH) {
                gw_raise_error(GW_ERR_OUT_OF_MEMORY);
                return false;
            }
            GWForFrame *fr = &g_gw.for_stack[g_gw.for_sp++];
            snprintf(fr->var_name, sizeof(fr->var_name), "%s", v->name);
            fr->var_type = v->type;
            fr->limit = limit_v;
            fr->step = step_v;
            fr->loop_line_idx = g_gw.cur_line_idx;
            fr->loop_stmt_pos = body_pos;
            fr->gosub_sp = g_gw.gosub_sp;
            return true;
        }

        case TOK_NEXT: {
            lexer_next(lx);
            while (1) {
                if (g_gw.for_sp <= 0) {
                    gw_raise_error(GW_ERR_NEXT_WITHOUT_FOR);
                    return false;
                }
                if (lx->cur.type == TOK_IDENT) {
                    char target[GW_MAX_STR_LEN + 2];
                    snprintf(target, sizeof(target), "%s", lx->cur.text);
                    GWVar *tv = var_get_or_create(target, TYPE_SINGLE);
                    lexer_next(lx);
                    int found = -1;
                    for (int f = g_gw.for_sp - 1; f >= 0; f--) {
                        if (tv && strcmp(g_gw.for_stack[f].var_name, tv->name) == 0) {
                            found = f;
                            break;
                        }
                    }
                    if (found < 0) {
                        gw_raise_error(GW_ERR_NEXT_WITHOUT_FOR);
                        return false;
                    }
                    g_gw.for_sp = found + 1;
                }

                GWForFrame *fr = &g_gw.for_stack[g_gw.for_sp - 1];
                GWVar *v = var_find(fr->var_name);
                if (!v) {
                    gw_raise_error(GW_ERR_NEXT_WITHOUT_FOR);
                    return false;
                }
                bool ok = false;
                double cur_v = gw_val_to_double(&v->val, &ok);
                if (!ok) return false;
                cur_v += fr->step;
                GWValue nv = gw_val_double(cur_v);
                if (!gw_coerce_value(&nv, v->type)) return false;
                v->val = nv;

                bool done = (fr->step >= 0.0) ? (cur_v > fr->limit + 1e-12) : (cur_v < fr->limit - 1e-12);
                if (!done) {
                    g_gw.jump_pending = true;
                    g_gw.jump_line_idx = fr->loop_line_idx;
                    g_gw.jump_stmt_pos = fr->loop_stmt_pos;
                    *stop_line = true;
                    return true;
                }
                g_gw.for_sp--;
                if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                else break;
            }
            return true;
        }

        case TOK_WHILE: {
            size_t while_pos = g_gw.cur_stmt_pos + lx->cur.pos;
            lexer_next(lx);
            double cond = 0.0;
            if (!eval_num(lx, &cond)) return false;

            bool already_top = (g_gw.while_sp > 0 &&
                                g_gw.while_stack[g_gw.while_sp - 1].gosub_sp == g_gw.gosub_sp &&
                                g_gw.while_stack[g_gw.while_sp - 1].while_line_idx == g_gw.cur_line_idx &&
                                g_gw.while_stack[g_gw.while_sp - 1].while_stmt_pos == while_pos);

            if (cond != 0.0) {
                if (!already_top) {
                    if (g_gw.while_sp >= GW_MAX_WHILE_DEPTH) {
                        gw_raise_error(GW_ERR_OUT_OF_MEMORY);
                        return false;
                    }
                    g_gw.while_stack[g_gw.while_sp].while_line_idx = g_gw.cur_line_idx;
                    g_gw.while_stack[g_gw.while_sp].while_stmt_pos = while_pos;
                    g_gw.while_stack[g_gw.while_sp].gosub_sp = g_gw.gosub_sp;
                    g_gw.while_sp++;
                }
                return true;
            }

            if (already_top) g_gw.while_sp--;
            if (!is_direct) {
                size_t after_pos = g_gw.cur_stmt_pos + lx->cur.pos;
                skip_while_body_to_wend(g_gw.cur_line_idx, after_pos);
                *stop_line = true;
            } else {
                int d = 1;
                while (lx->cur.type != TOK_EOF && lx->cur.type != TOK_EOL) {
                    if (lx->cur.type == TOK_REM || lx->cur.type == TOK_APOSTROPHE) break;
                    if (lx->cur.type == TOK_WHILE) {
                        d++;
                        lexer_next(lx);
                    } else if (lx->cur.type == TOK_WEND) {
                        d--;
                        lexer_next(lx);
                        if (d <= 0) break;
                    } else {
                        lexer_next(lx);
                    }
                }
                if (d > 0) {
                    gw_raise_error(GW_ERR_WHILE_WITHOUT_WEND);
                    return false;
                }
            }
            return true;
        }

        case TOK_WEND:
            lexer_next(lx);
            if (g_gw.while_sp <= 0) {
                gw_raise_error(GW_ERR_WEND_WITHOUT_WHILE);
                return false;
            }
            g_gw.jump_pending = true;
            g_gw.jump_line_idx = g_gw.while_stack[g_gw.while_sp - 1].while_line_idx;
            g_gw.jump_stmt_pos = g_gw.while_stack[g_gw.while_sp - 1].while_stmt_pos;
            *stop_line = true;
            return true;

        case TOK_END:
            lexer_next(lx);
            g_gw.running = false;
            g_gw.stopped = false;
            *stop_line = true;
            return true;

        case TOK_STOP:
            lexer_next(lx);
            if (lx->cur.type == TOK_COLON) lexer_next(lx);
            g_gw.running = false;
            g_gw.stopped = true;
            g_gw.cont_line_idx = g_gw.cur_line_idx;
            g_gw.cont_stmt_pos = g_gw.cur_stmt_pos + lx->cur.pos;
            if (!is_direct) {
                screen_printf("\nBreak in %u\n", (unsigned)g_gw.cur_line_num);
            }
            *stop_line = true;
            return true;

        case TOK_CONT:
            lexer_next(lx);
            gw_continue_program();
            *stop_line = true;
            return true;

        case TOK_DIM: {
            lexer_next(lx);
            while (1) {
                if (lx->cur.type != TOK_IDENT) { gw_raise_error(GW_ERR_SYNTAX); return false; }
                char ident[GW_MAX_STR_LEN + 2];
                snprintf(ident, sizeof(ident), "%s", lx->cur.text);
                lexer_next(lx);
                if (!expect_tok(lx, TOK_LPAREN)) return false;

                int bounds[GW_MAX_DIMS];
                int ndims = 0;
                while (1) {
                    if (ndims >= GW_MAX_DIMS) {
                        gw_raise_error(GW_ERR_SUBSCRIPT_RANGE);
                        return false;
                    }
                    int32_t b = 0;
                    if (!eval_int(lx, &b)) return false;
                    bounds[ndims++] = b;
                    if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                    else break;
                }
                if (!expect_tok(lx, TOK_RPAREN)) return false;
                if (!array_create(ident, TYPE_SINGLE, ndims, bounds)) return false;
                if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                else break;
            }
            return true;
        }

        case TOK_ERASE: {
            lexer_next(lx);
            while (lx->cur.type == TOK_IDENT) {
                GWArray *target = array_find(lx->cur.text);
                lexer_next(lx);
                if (target) {
                    GWArray **pp = &g_gw.arrays;
                    while (*pp && *pp != target) pp = &(*pp)->next;
                    if (*pp == target) {
                        *pp = target->next;
                        for (size_t i = 0; i < target->total_elems; i++) {
                            gw_val_free(&target->data[i]);
                        }
                        free(target->data);
                        free(target);
                    }
                }
                if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                else break;
            }
            return true;
        }

        case TOK_OPTION: {
            lexer_next(lx);
            if (!expect_tok(lx, TOK_BASE)) return false;
            int32_t b = 0;
            if (!eval_int(lx, &b)) return false;
            if (b != 0 && b != 1) { gw_raise_error(GW_ERR_SYNTAX); return false; }
            g_gw.option_base = b;
            return true;
        }

        case TOK_DEFINT:
        case TOK_DEFSNG:
        case TOK_DEFDBL:
        case TOK_DEFSTR: {
            GWValType dt = TYPE_SINGLE;
            if (t == TOK_DEFINT) dt = TYPE_INT;
            else if (t == TOK_DEFDBL) dt = TYPE_DOUBLE;
            else if (t == TOK_DEFSTR) dt = TYPE_STRING;
            lexer_next(lx);
            while (lx->cur.type == TOK_IDENT) {
                char c1 = (char)toupper((unsigned char)lx->cur.text[0]);
                char c2 = c1;
                lexer_next(lx);
                if (lx->cur.type == TOK_MINUS) {
                    lexer_next(lx);
                    if (lx->cur.type != TOK_IDENT) { gw_raise_error(GW_ERR_SYNTAX); return false; }
                    c2 = (char)toupper((unsigned char)lx->cur.text[0]);
                    lexer_next(lx);
                }
                for (int ch = c1; ch <= c2; ch++) {
                    if (ch >= 'A' && ch <= 'Z') g_gw.def_types[ch - 'A'] = dt;
                }
                if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                else break;
            }
            return true;
        }

        case TOK_DEF: {
            lexer_next(lx);
            if (lx->cur.type == TOK_IDENT && strcmp(lx->cur.text, "SEG") == 0) {
                lexer_next(lx);
                if (lx->cur.type == TOK_EQ) {
                    lexer_next(lx);
                    double seg = 0.0;
                    if (!eval_num(lx, &seg)) return false;
                    g_gw.def_seg = (uint16_t)(int32_t)seg;
                } else {
                    g_gw.def_seg = 0;
                }
                return true;
            }
            if (!expect_tok(lx, TOK_FN)) return false;
            if (lx->cur.type != TOK_IDENT) { gw_raise_error(GW_ERR_SYNTAX); return false; }

            GWFnDef *fn = (GWFnDef *)calloc(1, sizeof(GWFnDef));
            if (!fn) { gw_raise_error(GW_ERR_OUT_OF_MEMORY); return false; }

            char raw_name[GW_MAX_STR_LEN + 4];
            snprintf(raw_name, sizeof(raw_name), "FN%s", lx->cur.text);
            size_t rnl = strlen(raw_name);
            char last_c = raw_name[rnl - 1];
            if (last_c == '%' || last_c == '!' || last_c == '#' || last_c == '$') {
                fn->ret_type = lexer_suffix_to_type(last_c, TYPE_SINGLE);
                snprintf(fn->name, sizeof(fn->name), "%.*s", GW_MAX_IDENT_LEN + 1, raw_name);
            } else {
                int idx = toupper((unsigned char)raw_name[0]) - 'A';
                fn->ret_type = (idx >= 0 && idx < 26) ? g_gw.def_types[idx] : TYPE_SINGLE;
                char sfx = (fn->ret_type == TYPE_INT) ? '%' :
                           ((fn->ret_type == TYPE_DOUBLE) ? '#' :
                           ((fn->ret_type == TYPE_STRING) ? '$' : '!'));
                snprintf(fn->name, sizeof(fn->name), "%.*s%c", GW_MAX_IDENT_LEN, raw_name, sfx);
            }
            lexer_next(lx);

            if (lx->cur.type == TOK_LPAREN) {
                lexer_next(lx);
                if (lx->cur.type != TOK_RPAREN) {
                    while (lx->cur.type == TOK_IDENT && fn->param_count < 8) {
                        char pbuf[GW_MAX_STR_LEN + 2];
                        snprintf(pbuf, sizeof(pbuf), "%s", lx->cur.text);
                        size_t pl = strlen(pbuf);
                        char pc = pbuf[pl - 1];
                        GWValType pt;
                        if (pc == '%' || pc == '!' || pc == '#' || pc == '$') {
                            pt = lexer_suffix_to_type(pc, TYPE_SINGLE);
                        } else {
                            int idx = toupper((unsigned char)pbuf[0]) - 'A';
                            pt = (idx >= 0 && idx < 26) ? g_gw.def_types[idx] : TYPE_SINGLE;
                        }
                        snprintf(fn->params[fn->param_count],
                                 sizeof(fn->params[0]), "%.*s", GW_MAX_IDENT_LEN + 1, pbuf);
                        fn->param_types[fn->param_count] = pt;
                        fn->param_count++;
                        lexer_next(lx);
                        if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                        else break;
                    }
                }
                if (!expect_tok(lx, TOK_RPAREN)) { free(fn); return false; }
            }
            if (!expect_tok(lx, TOK_EQ)) { free(fn); return false; }

            const char *expr_start = lx->src + lx->cur.pos;
            size_t expr_len = 0;
            bool in_q = false;
            while (expr_start[expr_len] != '\0' && expr_start[expr_len] != '\r' && expr_start[expr_len] != '\n') {
                if (expr_start[expr_len] == '"') in_q = !in_q;
                else if (!in_q && (expr_start[expr_len] == ':' || expr_start[expr_len] == '\'')) break;
                expr_len++;
            }
            fn->expr_src = (char *)malloc(expr_len + 1);
            if (!fn->expr_src) { free(fn); gw_raise_error(GW_ERR_OUT_OF_MEMORY); return false; }
            memcpy(fn->expr_src, expr_start, expr_len);
            fn->expr_src[expr_len] = '\0';

            /* Reemplazar si ya existia */
            for (GWFnDef *f = g_gw.fns; f != NULL; f = f->next) {
                if (strcmp(f->name, fn->name) == 0) {
                    free(f->expr_src);
                    f->expr_src = fn->expr_src;
                    f->param_count = fn->param_count;
                    memcpy(f->params, fn->params, sizeof(f->params));
                    memcpy(f->param_types, fn->param_types, sizeof(f->param_types));
                    free(fn);
                    goto advance_fn_lexer;
                }
            }
            fn->next = g_gw.fns;
            g_gw.fns = fn;

        advance_fn_lexer:
            lx->pos = (size_t)((expr_start + expr_len) - lx->src);
            lexer_next(lx);
            return true;
        }

        case TOK_READ:
            lexer_next(lx);
            return exec_read_stmt(lx);

        case TOK_RESTORE:
            lexer_next(lx);
            if (lx->cur.type == TOK_NUMBER) {
                int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
                if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
                g_gw.data_line_idx = (size_t)idx;
                lexer_next(lx);
            } else {
                g_gw.data_line_idx = 0;
            }
            g_gw.data_pos = 0;
            g_gw.data_initialized = false;
            return true;

        case TOK_SWAP: {
            lexer_next(lx);
            /* Resolver dos L-values */
            GWValue *p1 = NULL, *p2 = NULL;
            for (int k = 0; k < 2; k++) {
                if (lx->cur.type != TOK_IDENT) { gw_raise_error(GW_ERR_SYNTAX); return false; }
                char id[GW_MAX_STR_LEN + 2];
                snprintf(id, sizeof(id), "%s", lx->cur.text);
                lexer_next(lx);
                GWValue *ptr = NULL;
                if (lx->cur.type == TOK_LPAREN) {
                    lexer_next(lx);
                    int idxv[GW_MAX_DIMS];
                    int nd = 0;
                    while (nd < GW_MAX_DIMS) {
                        if (!eval_int(lx, &idxv[nd++])) return false;
                        if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                        else break;
                    }
                    if (!expect_tok(lx, TOK_RPAREN)) return false;
                    GWArray *a = array_find(id);
                    if (!a) {
                        int db[GW_MAX_DIMS];
                        for (int j = 0; j < nd; j++) db[j] = 10;
                        if (!array_create(id, TYPE_SINGLE, nd, db)) return false;
                        a = array_find(id);
                    }
                    ptr = array_elem_ptr(a, idxv, nd);
                } else {
                    GWVar *v = var_get_or_create(id, TYPE_SINGLE);
                    if (v) ptr = &v->val;
                }
                if (!ptr) return false;
                if (k == 0) {
                    p1 = ptr;
                    if (!expect_tok(lx, TOK_COMMA)) return false;
                } else {
                    p2 = ptr;
                }
            }
            if (p1->type != p2->type) {
                gw_raise_error(GW_ERR_TYPE_MISMATCH);
                return false;
            }
            GWValue tmp = *p1;
            *p1 = *p2;
            *p2 = tmp;
            return true;
        }

        case TOK_POKE: {
            lexer_next(lx);
            double addr = 0.0;
            int32_t val = 0;
            if (!eval_num(lx, &addr)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_int(lx, &val)) return false;
            if (val < 0 || val > 255) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
            uint32_t eff = ((uint32_t)g_gw.def_seg * 16u + (uint32_t)(uint16_t)(int32_t)addr) & 0xFFFFu;
            g_gw.mem[eff] = (uint8_t)val;
            return true;
        }

        case TOK_RANDOMIZE: {
            lexer_next(lx);
            if (is_stmt_end(lx->cur.type)) {
                screen_puts("Random number seed (-32768 to 32767)? ");
                char sb[64];
                if (screen_readline(sb, sizeof(sb), false) >= 0) {
                    int32_t seed = (int32_t)strtol(sb, NULL, 10);
                    g_gw.rng_state = (uint32_t)(seed * 2654435761u) & 0xFFFFFFu;
                }
            } else {
                double sd = 0.0;
                if (!eval_num(lx, &sd)) return false;
                g_gw.rng_state = ((uint32_t)(sd * 65536.0)) & 0xFFFFFFu;
                if (g_gw.rng_state == 0) g_gw.rng_state = 0x5A5A5Au;
            }
            return true;
        }

        case TOK_CLS: {
            lexer_next(lx);
            int32_t mode = -1;
            if (!is_stmt_end(lx->cur.type)) {
                if (!eval_int(lx, &mode)) return false;
                if (mode < 0 || mode > 2) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
            }
            if (mode == -1) {
                if (g_gw.gfx.mode != 0) graphics_cls();
                else screen_cls(0);
            } else if (mode == 0) {
                if (g_gw.gfx.mode != 0) graphics_cls();
                screen_cls(0);
            } else if (mode == 1) {
                if (g_gw.gfx.mode != 0) graphics_cls();
            } else {
                screen_cls(0);
            }
            return true;
        }

        case TOK_LOCATE: {
            lexer_next(lx);
            int32_t row = -1, col = -1, cvis = -1;
            int max_r = (SCR_ROWS > SCR_DEFAULT_ROWS) ? SCR_ROWS : SCR_DEFAULT_ROWS;
            int max_c = (SCR_COLS > SCR_DEFAULT_COLS) ? SCR_COLS : SCR_DEFAULT_COLS;
            if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                if (!eval_int(lx, &row)) return false;
                if (row < 1 || row > max_r) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    if (!eval_int(lx, &col)) return false;
                    if (col < 1 || col > max_c) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
                }
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    if (!eval_int(lx, &cvis)) return false;
                }
            }
            /* Consumir parametros extra opcionales start/stop scanlines de cursor */
            while (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    int32_t dummy = 0;
                    if (!eval_int(lx, &dummy)) return false;
                }
            }
            screen_locate(row, col, cvis);
            return true;
        }

        case TOK_COLOR: {
            lexer_next(lx);
            int32_t p1 = -1, p2 = -1, p3 = -1;
            if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                if (!eval_int(lx, &p1)) return false;
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    if (!eval_int(lx, &p2)) return false;
                }
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    if (!eval_int(lx, &p3)) return false;
                }
            }
            if (g_gw.gfx.mode == 1) {
                if (p1 >= 0) g_gw.gfx.bg_color = p1 & 0x0F;
                if (p2 >= 0) g_gw.gfx.palette = p2 & 1;
            } else {
                screen_color(p1, p2, p3);
            }
            return true;
        }

        case TOK_KEY: {
            lexer_next(lx);
            if (lx->cur.type == TOK_ON) { lexer_next(lx); screen_key_on(); return true; }
            if (lx->cur.type == TOK_OFF) { lexer_next(lx); screen_key_off(); return true; }
            if (lx->cur.type == TOK_LIST) { lexer_next(lx); screen_key_list(); return true; }
            int32_t kn = 0;
            if (!eval_int(lx, &kn)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            GWValue sv;
            if (!eval_str(lx, &sv)) return false;
            if (kn < 1 || kn > GW_NUM_FKEYS) {
                gw_val_free(&sv);
                gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            screen_key_set(kn, sv.v.s.data);
            gw_val_free(&sv);
            return true;
        }

        case TOK_WIDTH: {
            lexer_next(lx);
            int32_t w = 80;
            if (!eval_int(lx, &w)) return false;
            if (w != 40 && w != 80) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
            return true;
        }

        case TOK_SCREEN: {
            lexer_next(lx);
            int32_t mode = 0, csw = 0, ap = 0, vp = 0;
            if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                if (!eval_int(lx, &mode)) return false;
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    if (!eval_int(lx, &csw)) return false;
                }
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type) && lx->cur.type != TOK_COMMA) {
                    if (!eval_int(lx, &ap)) return false;
                }
            }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!is_stmt_end(lx->cur.type)) {
                    if (!eval_int(lx, &vp)) return false;
                }
            }
            if (!graphics_set_screen(mode, csw, ap, vp)) {
                gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            return true;
        }

        case TOK_PSET:
        case TOK_PRESET: {
            bool is_preset = (t == TOK_PRESET);
            lexer_next(lx);
            bool rel = false;
            if (lx->cur.type == TOK_STEP) { rel = true; lexer_next(lx); }
            if (!expect_tok(lx, TOK_LPAREN)) return false;
            double x = 0.0, y = 0.0;
            if (!eval_num(lx, &x)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_num(lx, &y)) return false;
            if (!expect_tok(lx, TOK_RPAREN)) return false;
            if (rel) { x += g_gw.gfx.last_x; y += g_gw.gfx.last_y; }
            int32_t col = is_preset ? 0 : g_gw.gfx.fg_color;
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!eval_int(lx, &col)) return false;
            }
            graphics_pset(x, y, col, is_preset);
            return true;
        }

        case TOK_CIRCLE: {
            lexer_next(lx);
            bool rel = false;
            if (lx->cur.type == TOK_STEP) { rel = true; lexer_next(lx); }
            if (!expect_tok(lx, TOK_LPAREN)) return false;
            double cx = 0.0, cy = 0.0, r = 0.0;
            if (!eval_num(lx, &cx)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_num(lx, &cy)) return false;
            if (!expect_tok(lx, TOK_RPAREN)) return false;
            if (rel) { cx += g_gw.gfx.last_x; cy += g_gw.gfx.last_y; }
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_num(lx, &r)) return false;

            int32_t col = g_gw.gfx.fg_color;
            double sa = 0.0, ea = 6.283185307179586;
            double asp = (g_gw.gfx.mode == 2) ? (5.0 / 12.0) : (5.0 / 6.0);
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (lx->cur.type != TOK_COMMA && !is_stmt_end(lx->cur.type)) {
                    if (!eval_int(lx, &col)) return false;
                }
                if (lx->cur.type == TOK_COMMA) {
                    lexer_next(lx);
                    if (lx->cur.type != TOK_COMMA && !is_stmt_end(lx->cur.type)) {
                        if (!eval_num(lx, &sa)) return false;
                    }
                    if (lx->cur.type == TOK_COMMA) {
                        lexer_next(lx);
                        if (lx->cur.type != TOK_COMMA && !is_stmt_end(lx->cur.type)) {
                            if (!eval_num(lx, &ea)) return false;
                        }
                        if (lx->cur.type == TOK_COMMA) {
                            lexer_next(lx);
                            if (!is_stmt_end(lx->cur.type)) {
                                if (!eval_num(lx, &asp)) return false;
                            }
                        }
                    }
                }
            }
            graphics_circle(cx, cy, r, col, sa, ea, asp);
            return true;
        }

        case TOK_PAINT: {
            lexer_next(lx);
            bool rel = false;
            if (lx->cur.type == TOK_STEP) { rel = true; lexer_next(lx); }
            if (!expect_tok(lx, TOK_LPAREN)) return false;
            double x = 0.0, y = 0.0;
            if (!eval_num(lx, &x)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_num(lx, &y)) return false;
            if (!expect_tok(lx, TOK_RPAREN)) return false;
            if (rel) { x += g_gw.gfx.last_x; y += g_gw.gfx.last_y; }
            int32_t fill_c = g_gw.gfx.fg_color, border_c = -1;
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (lx->cur.type != TOK_COMMA && !is_stmt_end(lx->cur.type)) {
                    if (!eval_int(lx, &fill_c)) return false;
                }
                if (lx->cur.type == TOK_COMMA) {
                    lexer_next(lx);
                    if (!is_stmt_end(lx->cur.type)) {
                        if (!eval_int(lx, &border_c)) return false;
                    }
                }
            }
            graphics_paint(x, y, fill_c, border_c);
            return true;
        }

        case TOK_DRAW: {
            lexer_next(lx);
            GWValue sv;
            if (!eval_str(lx, &sv)) return false;
            graphics_draw(sv.v.s.data);
            gw_val_free(&sv);
            return true;
        }

        case TOK_BEEP:
            lexer_next(lx);
            graphics_beep();
            return true;

        case TOK_SOUND: {
            lexer_next(lx);
            double fq = 0.0, dur = 0.0;
            if (!eval_num(lx, &fq)) return false;
            if (!expect_tok(lx, TOK_COMMA)) return false;
            if (!eval_num(lx, &dur)) return false;
            graphics_sound(fq, dur);
            return true;
        }

        case TOK_PLAY: {
            lexer_next(lx);
            GWValue sv;
            if (!eval_str(lx, &sv)) return false;
            graphics_play(sv.v.s.data);
            gw_val_free(&sv);
            return true;
        }

        case TOK_TRON:  lexer_next(lx); g_gw.tron = true; return true;
        case TOK_TROFF: lexer_next(lx); g_gw.tron = false; return true;

        case TOK_LIST:
            lexer_next(lx);
            exec_list_cmd(lx);
            return true;

        case TOK_NEW:
            lexer_next(lx);
            gw_new_program();
            *stop_line = true;
            return true;

        case TOK_CLEAR:
            lexer_next(lx);
            gw_clear_vars(false);
            while (!is_stmt_end(lx->cur.type)) lexer_next(lx);
            return true;

        case TOK_RUN: {
            lexer_next(lx);
            int32_t start_ln = -1;
            if (lx->cur.type == TOK_STRING) {
                char fname[256];
                snprintf(fname, sizeof(fname), "%s", lx->cur.text);
                lexer_next(lx);
                if (!files_load_program(fname, false)) return false;
                gw_run_program(-1);
                *stop_line = true;
                return true;
            }
            if (lx->cur.type == TOK_NUMBER) {
                start_ln = lx->cur.int_val;
                lexer_next(lx);
            }
            gw_run_program(start_ln);
            *stop_line = true;
            return true;
        }

        case TOK_DELETE: {
            lexer_next(lx);
            int32_t s = 0, e = GW_MAX_LINE_NUM;
            if (lx->cur.type == TOK_NUMBER) {
                s = lx->cur.int_val;
                e = s;
                lexer_next(lx);
                if (lx->cur.type == TOK_MINUS) {
                    lexer_next(lx);
                    e = (lx->cur.type == TOK_NUMBER) ? lx->cur.int_val : GW_MAX_LINE_NUM;
                    if (lx->cur.type == TOK_NUMBER) lexer_next(lx);
                }
            } else if (lx->cur.type == TOK_MINUS) {
                lexer_next(lx);
                if (lx->cur.type == TOK_NUMBER) {
                    e = lx->cur.int_val;
                    lexer_next(lx);
                }
            } else {
                gw_raise_error(GW_ERR_SYNTAX);
                return false;
            }
            if (!gw_delete_line_range(s, e)) {
                gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            return true;
        }

        case TOK_AUTO: {
            lexer_next(lx);
            uint16_t start = 10, step = 10;
            if (!is_stmt_end(lx->cur.type)) {
                if (lx->cur.type != TOK_COMMA) {
                    int32_t v = 10;
                    if (!eval_int(lx, &v)) return false;
                    if (v < 0 || v > GW_MAX_LINE_NUM) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
                    start = (uint16_t)v;
                }
                if (lx->cur.type == TOK_COMMA) {
                    lexer_next(lx);
                    int32_t st = 10;
                    if (!eval_int(lx, &st)) return false;
                    if (st <= 0 || st > GW_MAX_LINE_NUM) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
                    step = (uint16_t)st;
                }
            }
            g_gw.auto_mode = true;
            g_gw.auto_next = start;
            g_gw.auto_step = step;
            return true;
        }

        case TOK_RENUM:
            lexer_next(lx);
            return exec_renum_cmd(lx);

        case TOK_EDIT: {
            lexer_next(lx);
            if (lx->cur.type != TOK_NUMBER) { gw_raise_error(GW_ERR_SYNTAX); return false; }
            int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
            lexer_next(lx);
            if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
            screen_printf("%u %s\n", (unsigned)g_gw.lines[idx].line_num, g_gw.lines[idx].text);
            return true;
        }

        case TOK_ERROR: {
            lexer_next(lx);
            int32_t code = 0;
            if (!eval_int(lx, &code)) return false;
            if (code < 1 || code > 255) { gw_raise_error(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
            gw_raise_error((GWErrorCode)code);
            return false;
        }

        case TOK_RESUME: {
            lexer_next(lx);
            if (!g_gw.in_error_handler) {
                gw_raise_error(GW_ERR_RESUME_WITHOUT_ERR);
                return false;
            }
            g_gw.in_error_handler = false;
            g_gw.last_err = GW_ERR_NONE;
            if (lx->cur.type == TOK_NEXT) {
                lexer_next(lx);
                /* Avanzar al siguiente statement o linea tras la linea del error */
                const char *txt = g_gw.lines[g_gw.err_line_idx].text;
                size_t p = g_gw.err_stmt_pos;
                bool in_q = false;
                while (txt[p] && (in_q || txt[p] != ':')) {
                    if (txt[p] == '"') in_q = !in_q;
                    p++;
                }
                if (txt[p] == ':') {
                    g_gw.jump_pending = true;
                    g_gw.jump_line_idx = g_gw.err_line_idx;
                    g_gw.jump_stmt_pos = p + 1;
                } else {
                    g_gw.jump_pending = true;
                    g_gw.jump_line_idx = g_gw.err_line_idx + 1;
                    g_gw.jump_stmt_pos = 0;
                }
            } else if (lx->cur.type == TOK_NUMBER) {
                int idx = gw_find_line_index((uint16_t)lx->cur.int_val);
                if (idx < 0) { gw_raise_error(GW_ERR_UNDEF_LINE); return false; }
                g_gw.jump_pending = true;
                g_gw.jump_line_idx = (size_t)idx;
                g_gw.jump_stmt_pos = 0;
            } else {
                if (lx->cur.type == TOK_IDENT && strcmp(lx->cur.text, "0") == 0) lexer_next(lx);
                g_gw.jump_pending = true;
                g_gw.jump_line_idx = g_gw.err_line_idx;
                g_gw.jump_stmt_pos = g_gw.err_stmt_pos;
            }
            *stop_line = true;
            return true;
        }

        case TOK_HELP: {
            lexer_next(lx);
            if (lx->cur.type == TOK_STRING) {
                gw_cmd_help(lx->cur.text);
                lexer_next(lx);
            } else if (!is_stmt_end(lx->cur.type)) {
                gw_cmd_help(lx->cur.text);
                lexer_next(lx);
            } else {
                gw_cmd_help(NULL);
            }
            return true;
        }

        case TOK_LOAD:
        case TOK_MERGE: {
            bool is_merge = (t == TOK_MERGE);
            lexer_next(lx);
            GWValue fn;
            if (!eval_str(lx, &fn)) return false;
            bool run_after = false;
            if (!is_merge && lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (lx->cur.type == TOK_IDENT && strcmp(lx->cur.text, "R") == 0) {
                    run_after = true;
                    lexer_next(lx);
                }
            }
            bool ok = files_load_program(fn.v.s.data, is_merge);
            gw_val_free(&fn);
            if (!ok) return false;
            if (run_after) {
                gw_run_program(-1);
                *stop_line = true;
            }
            return true;
        }

        case TOK_SAVE: {
            lexer_next(lx);
            GWValue fn;
            if (!eval_str(lx, &fn)) return false;
            bool ascii = false;
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (lx->cur.type == TOK_IDENT && strcmp(lx->cur.text, "A") == 0) {
                    ascii = true;
                    lexer_next(lx);
                } else {
                    gw_val_free(&fn);
                    gw_raise_error(GW_ERR_SYNTAX);
                    return false;
                }
            }
            bool ok = files_save_program(fn.v.s.data, ascii);
            gw_val_free(&fn);
            return ok;
        }

        case TOK_FILES: {
            lexer_next(lx);
            if (!is_stmt_end(lx->cur.type)) {
                GWValue pat;
                if (!eval_str(lx, &pat)) return false;
                bool ok = files_list_dir(pat.v.s.data);
                gw_val_free(&pat);
                return ok;
            }
            return files_list_dir(NULL);
        }

        case TOK_KILL: {
            lexer_next(lx);
            GWValue fn;
            if (!eval_str(lx, &fn)) return false;
            bool ok = files_kill(fn.v.s.data);
            gw_val_free(&fn);
            return ok;
        }

        case TOK_NAME: {
            lexer_next(lx);
            GWValue old_fn, new_fn;
            if (!eval_str(lx, &old_fn)) return false;
            if (!expect_tok(lx, TOK_AS)) { gw_val_free(&old_fn); return false; }
            if (!eval_str(lx, &new_fn)) { gw_val_free(&old_fn); return false; }
            bool ok = files_rename(old_fn.v.s.data, new_fn.v.s.data);
            gw_val_free(&old_fn);
            gw_val_free(&new_fn);
            return ok;
        }

        case TOK_OPEN: {
            lexer_next(lx);
            GWValue first;
            if (!eval_str(lx, &first)) return false;
            if (lx->cur.type == TOK_COMMA) {
                /* Sintaxis clasica: OPEN "O"|"I"|"A", [#]n, "archivo" */
                lexer_next(lx);
                if (lx->cur.type == TOK_HASH) lexer_next(lx);
                int32_t fnum = 0;
                if (!eval_int(lx, &fnum)) { gw_val_free(&first); return false; }
                if (!expect_tok(lx, TOK_COMMA)) { gw_val_free(&first); return false; }
                GWValue fname;
                if (!eval_str(lx, &fname)) { gw_val_free(&first); return false; }

                char mch = (first.v.s.len > 0) ? (char)toupper((unsigned char)first.v.s.data[0]) : '\0';
                gw_val_free(&first);
                GWFileMode fm = FMODE_NONE;
                if (mch == 'I') fm = FMODE_INPUT;
                else if (mch == 'O') fm = FMODE_OUTPUT;
                else if (mch == 'A') fm = FMODE_APPEND;
                else {
                    gw_val_free(&fname);
                    gw_raise_error(GW_ERR_BAD_FILE_MODE);
                    return false;
                }
                bool ok = files_open(fnum, fm, fname.v.s.data);
                gw_val_free(&fname);
                return ok;
            } else if (lx->cur.type == TOK_FOR) {
                /* Sintaxis alternativa: OPEN "archivo" FOR INPUT|OUTPUT|APPEND AS [#]n */
                lexer_next(lx);
                GWFileMode fm = FMODE_NONE;
                if (lx->cur.type == TOK_INPUT) { fm = FMODE_INPUT; lexer_next(lx); }
                else if (lx->cur.type == TOK_OUTPUT) { fm = FMODE_OUTPUT; lexer_next(lx); }
                else if (lx->cur.type == TOK_APPEND) { fm = FMODE_APPEND; lexer_next(lx); }
                else { gw_val_free(&first); gw_raise_error(GW_ERR_SYNTAX); return false; }

                if (!expect_tok(lx, TOK_AS)) { gw_val_free(&first); return false; }
                if (lx->cur.type == TOK_HASH) lexer_next(lx);
                int32_t fnum = 0;
                if (!eval_int(lx, &fnum)) { gw_val_free(&first); return false; }
                bool ok = files_open(fnum, fm, first.v.s.data);
                gw_val_free(&first);
                return ok;
            }
            gw_val_free(&first);
            gw_raise_error(GW_ERR_SYNTAX);
            return false;
        }

        case TOK_CLOSE: {
            lexer_next(lx);
            if (is_stmt_end(lx->cur.type)) {
                files_close_all();
                return true;
            }
            while (!is_stmt_end(lx->cur.type)) {
                if (lx->cur.type == TOK_HASH) lexer_next(lx);
                int32_t fnum = 0;
                if (!eval_int(lx, &fnum)) return false;
                if (!files_close(fnum)) return false;
                if (lx->cur.type == TOK_COMMA) lexer_next(lx);
                else break;
            }
            return true;
        }

        case TOK_CHDIR:
        case TOK_MKDIR:
        case TOK_RMDIR: {
            lexer_next(lx);
            GWValue path;
            if (!eval_str(lx, &path)) return false;
            int rc = 0;
            if (t == TOK_CHDIR) rc = chdir(path.v.s.data);
            else if (t == TOK_MKDIR) rc = mkdir(path.v.s.data, 0755);
            else rc = rmdir(path.v.s.data);
            gw_val_free(&path);
            if (rc != 0) { gw_raise_error(GW_ERR_FILE_NOT_FOUND); return false; }
            return true;
        }

        case TOK_SYSTEM:
            lexer_next(lx);
            g_gw.running = false;
            g_gw.should_exit = true;
            *stop_line = true;
            return true;

        default:
            gw_raise_error(GW_ERR_SYNTAX);
            return false;
    }
}

/* =========================================================================
 * BUCLE DE EJECUCION DE LINEAS Y PROGRAMA
 * ========================================================================= */
void gw_exec_line_text(const char *text, bool is_direct) {
    if (!text) return;
    g_gw.direct_mode = is_direct;
    g_gw.last_err = GW_ERR_NONE;
    g_gw.jump_pending = false;
    if (is_direct) {
        g_gw.cur_line_idx = SIZE_MAX;
        g_gw.cur_stmt_pos = 0;
        g_gw.cur_line_num = 0;
    }

    size_t pos = 0;
    size_t tlen = strlen(text);
    while (pos < tlen && !g_gw.should_exit) {
        if (screen_check_break()) {
            break;
        }
        GWLexer lx;
        lexer_init(&lx, text + pos);
        if (lx.cur.type == TOK_EOF || lx.cur.type == TOK_EOL) break;
        if (lx.cur.type == TOK_COLON) {
            pos += lx.cur.pos + 1;
            continue;
        }
        size_t stmt_start = pos + lx.cur.pos;
        g_gw.cur_stmt_pos = stmt_start;

        GWLexer stmt_lx;
        lexer_init(&stmt_lx, text + stmt_start);
        bool stop_line = false;
        if (!exec_single_statement(&stmt_lx, is_direct, &stop_line)) {
            break;
        }
        if (g_gw.should_exit) break;
        if (g_gw.jump_pending) {
            if (is_direct && g_gw.jump_line_idx == SIZE_MAX) {
                pos = g_gw.jump_stmt_pos;
                g_gw.jump_pending = false;
                continue;
            }
            break;
        }
        if (stop_line) break;

        size_t next_abs = stmt_start + stmt_lx.cur.pos;
        if (stmt_lx.cur.type == TOK_COLON) {
            pos = next_abs + 1;
        } else if (is_stmt_end(stmt_lx.cur.type)) {
            break;
        } else {
            gw_raise_error(GW_ERR_SYNTAX);
            break;
        }
    }
}

static void run_execution_loop(void) {
    g_gw.running = true;
    g_gw.stopped = false;
    g_gw.direct_mode = false;
    screen_clear_break();

    while (g_gw.running && !g_gw.should_exit && g_gw.cur_line_idx < g_gw.line_count) {
        if (screen_check_break()) {
            screen_clear_break();
            g_gw.running = false;
            g_gw.stopped = true;
            g_gw.cont_line_idx = g_gw.cur_line_idx;
            g_gw.cont_stmt_pos = g_gw.cur_stmt_pos;
            screen_printf("\nBreak in %u\n", (unsigned)g_gw.lines[g_gw.cur_line_idx].line_num);
            break;
        }

        if (g_gw.gfx.window_open) {
            graphics_poll_events();
        }

        GWProgramLine *ln = &g_gw.lines[g_gw.cur_line_idx];
        g_gw.cur_line_num = ln->line_num;

        if (g_gw.tron && g_gw.cur_stmt_pos == 0) {
            screen_printf("[%u]", (unsigned)ln->line_num);
        }

        const char *slice = (g_gw.cur_stmt_pos <= ln->len) ? (ln->text + g_gw.cur_stmt_pos) : "";
        GWLexer lx;
        lexer_init(&lx, slice);
        g_gw.jump_pending = false;

        while (g_gw.running && !g_gw.should_exit && lx.cur.type != TOK_EOF && lx.cur.type != TOK_EOL) {
            if (screen_check_break()) {
                screen_clear_break();
                g_gw.running = false;
                g_gw.stopped = true;
                g_gw.cont_line_idx = g_gw.cur_line_idx;
                g_gw.cont_stmt_pos = g_gw.cur_stmt_pos + lx.cur.pos;
                screen_printf("\nBreak in %u\n", (unsigned)ln->line_num);
                break;
            }
            if (lx.cur.type == TOK_COLON) {
                lexer_next(&lx);
                continue;
            }
            size_t stmt_start = g_gw.cur_stmt_pos + lx.cur.pos;
            g_gw.cur_stmt_pos = stmt_start;

            /* Re-ajustar base de lx.cur.pos relativo a slice */
            GWLexer stmt_lx;
            lexer_init(&stmt_lx, ln->text + stmt_start);
            bool stop_line = false;
            if (!exec_single_statement(&stmt_lx, false, &stop_line)) {
                if (g_gw.jump_pending) break;
                g_gw.running = false;
                break;
            }
            if (!g_gw.running || g_gw.should_exit || g_gw.jump_pending || stop_line) {
                break;
            }
            size_t next_abs = stmt_start + stmt_lx.cur.pos;
            if (stmt_lx.cur.type == TOK_COLON) {
                next_abs = stmt_start + stmt_lx.cur.pos + 1;
            } else if (!is_stmt_end(stmt_lx.cur.type)) {
                gw_raise_error(GW_ERR_SYNTAX);
                if (!g_gw.jump_pending) g_gw.running = false;
                break;
            }
            if (next_abs > ln->len) break;
            g_gw.cur_stmt_pos = next_abs;
            lexer_init(&lx, ln->text + next_abs);
        }

        if (!g_gw.running || g_gw.should_exit) {
            break;
        }
        if (g_gw.jump_pending) {
            g_gw.cur_line_idx = g_gw.jump_line_idx;
            g_gw.cur_stmt_pos = g_gw.jump_stmt_pos;
            g_gw.jump_pending = false;
        } else {
            g_gw.cur_line_idx++;
            g_gw.cur_stmt_pos = 0;
        }
    }

    g_gw.running = false;
    g_gw.direct_mode = true;
}

void gw_run_program(int32_t start_line) {
    gw_clear_vars(true);
    g_gw.last_err = GW_ERR_NONE;

    if (g_gw.line_count == 0) return;

    size_t start_idx = 0;
    if (start_line >= 0) {
        int idx = gw_find_line_index((uint16_t)start_line);
        if (idx < 0) {
            gw_raise_error(GW_ERR_UNDEF_LINE);
            return;
        }
        start_idx = (size_t)idx;
    }

    g_gw.cur_line_idx = start_idx;
    g_gw.cur_stmt_pos = 0;
    run_execution_loop();
}

void gw_continue_program(void) {
    if (!g_gw.stopped || g_gw.cont_line_idx >= g_gw.line_count) {
        gw_raise_error(GW_ERR_CANT_CONTINUE);
        return;
    }
    g_gw.cur_line_idx = g_gw.cont_line_idx;
    g_gw.cur_stmt_pos = g_gw.cont_stmt_pos;
    run_execution_loop();
}
