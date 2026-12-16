#include "basic.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

/* =========================================================================
 * GESTION DE VALORES (GWValue) Y CONVERSIONES DE TIPO
 * ========================================================================= */
static void raise_if_clear(GWErrorCode code) {
    if (g_gw.last_err == GW_ERR_NONE) {
        gw_raise_error(code);
    }
}

GWValue gw_val_int(int32_t v) {
    GWValue out;
    out.type = TYPE_INT;
    out.v.i = v;
    return out;
}

GWValue gw_val_single(float v) {
    GWValue out;
    out.type = TYPE_SINGLE;
    out.v.f = v;
    return out;
}

GWValue gw_val_double(double v) {
    GWValue out;
    out.type = TYPE_DOUBLE;
    out.v.d = v;
    return out;
}

GWValue gw_val_string(const char *s, size_t len) {
    GWValue out;
    out.type = TYPE_STRING;
    if (len > GW_MAX_STR_LEN) {
        len = GW_MAX_STR_LEN;
    }
    out.v.s.data = (char *)malloc(len + 1);
    if (!out.v.s.data) {
        raise_if_clear(GW_ERR_OUT_OF_STRING);
        out.v.s.len = 0;
        return out;
    }
    if (len > 0 && s) {
        memcpy(out.v.s.data, s, len);
    }
    out.v.s.data[len] = '\0';
    out.v.s.len = (uint16_t)len;
    return out;
}

GWValue gw_val_copy(const GWValue *src) {
    if (!src) {
        return gw_val_int(0);
    }
    if (src->type == TYPE_STRING) {
        return gw_val_string(src->v.s.data, src->v.s.len);
    }
    return *src;
}

void gw_val_free(GWValue *val) {
    if (!val) return;
    if (val->type == TYPE_STRING && val->v.s.data) {
        free(val->v.s.data);
        val->v.s.data = NULL;
        val->v.s.len = 0;
    }
}

double gw_val_to_double(const GWValue *val, bool *ok) {
    if (!val || val->type == TYPE_STRING) {
        if (ok) *ok = false;
        raise_if_clear(GW_ERR_TYPE_MISMATCH);
        return 0.0;
    }
    if (ok) *ok = true;
    switch (val->type) {
        case TYPE_INT:    return (double)val->v.i;
        case TYPE_SINGLE: return (double)val->v.f;
        case TYPE_DOUBLE: return val->v.d;
        default:          return 0.0;
    }
}

/* Redondeo clasico estilo CINT de Microsoft BASIC (mitad al par / redondeo simetrico) */
static int32_t gw_round_to_i16(double d, bool *ok) {
    double r = floor(d + 0.5);
    /* Redondeo al par en empates .5 exactos */
    if (fabs((d + 0.5) - r) == 0.0 && fmod(r, 2.0) != 0.0) {
        r -= 1.0;
    }
    if (!isfinite(r) || r < -32768.0 || r > 32767.0) {
        if (ok) *ok = false;
        raise_if_clear(GW_ERR_OVERFLOW);
        return 0;
    }
    if (ok) *ok = true;
    return (int32_t)r;
}

int32_t gw_val_to_int(const GWValue *val, bool *ok) {
    bool num_ok = false;
    double d = gw_val_to_double(val, &num_ok);
    if (!num_ok) {
        if (ok) *ok = false;
        return 0;
    }
    if (val->type == TYPE_INT) {
        if (val->v.i < -32768 || val->v.i > 32767) {
            if (ok) *ok = false;
            raise_if_clear(GW_ERR_OVERFLOW);
            return 0;
        }
        if (ok) *ok = true;
        return val->v.i;
    }
    return gw_round_to_i16(d, ok);
}

bool gw_coerce_value(GWValue *val, GWValType target_type) {
    if (!val) return false;
    if (val->type == target_type) return true;

    if (target_type == TYPE_STRING || val->type == TYPE_STRING) {
        raise_if_clear(GW_ERR_TYPE_MISMATCH);
        return false;
    }

    bool ok = false;
    double d = gw_val_to_double(val, &ok);
    if (!ok) return false;

    switch (target_type) {
        case TYPE_INT: {
            int32_t iv = gw_round_to_i16(d, &ok);
            if (!ok) return false;
            *val = gw_val_int(iv);
            return true;
        }
        case TYPE_SINGLE:
            *val = gw_val_single((float)d);
            return true;
        case TYPE_DOUBLE:
            *val = gw_val_double(d);
            return true;
        default:
            return false;
    }
}

void gw_format_number(const GWValue *val, char *buf, size_t cap, bool leading_space) {
    if (!val || cap == 0) return;

    char tmp[64];
    switch (val->type) {
        case TYPE_INT:
            snprintf(tmp, sizeof(tmp), "%d", val->v.i);
            break;
        case TYPE_SINGLE:
            snprintf(tmp, sizeof(tmp), "%.7G", (double)val->v.f);
            break;
        case TYPE_DOUBLE:
            snprintf(tmp, sizeof(tmp), "%.15G", val->v.d);
            break;
        default:
            buf[0] = '\0';
            return;
    }

    /* Evitar "-0" en coma flotante */
    if (strcmp(tmp, "-0") == 0) {
        strcpy(tmp, "0");
    }

    if (leading_space && tmp[0] != '-') {
        snprintf(buf, cap, " %s", tmp);
    } else {
        snprintf(buf, cap, "%s", tmp);
    }
}

/* =========================================================================
 * TABLA DE SIMBOLOS: VARIABLES Y ARREGLOS MULTIDIMENSIONALES
 * ========================================================================= */
static char type_to_suffix_char(GWValType t) {
    switch (t) {
        case TYPE_INT:    return '%';
        case TYPE_SINGLE: return '!';
        case TYPE_DOUBLE: return '#';
        case TYPE_STRING: return '$';
    }
    return '!';
}

static GWValType resolve_ident_name_and_type(const char *raw_ident, char *out_key, size_t cap) {
    size_t len = strlen(raw_ident);
    if (len == 0) {
        if (cap > 0) out_key[0] = '\0';
        return TYPE_SINGLE;
    }

    char last = raw_ident[len - 1];
    GWValType t;
    char base[GW_MAX_IDENT_LEN + 2];

    if (last == '%' || last == '!' || last == '#' || last == '$') {
        t = lexer_suffix_to_type(last, TYPE_SINGLE);
        snprintf(base, sizeof(base), "%s", raw_ident);
    } else {
        int idx = toupper((unsigned char)raw_ident[0]) - 'A';
        t = (idx >= 0 && idx < 26) ? g_gw.def_types[idx] : TYPE_SINGLE;
        snprintf(base, sizeof(base), "%s%c", raw_ident, type_to_suffix_char(t));
    }

    for (size_t i = 0; base[i]; i++) {
        base[i] = (char)toupper((unsigned char)base[i]);
    }
    snprintf(out_key, cap, "%s", base);
    return t;
}

GWVar *var_find(const char *name) {
    char key[GW_MAX_IDENT_LEN + 2];
    resolve_ident_name_and_type(name, key, sizeof(key));

    for (GWVar *v = g_gw.vars; v != NULL; v = v->next) {
        if (strcmp(v->name, key) == 0) {
            return v;
        }
    }
    return NULL;
}

GWVar *var_get_or_create(const char *name, GWValType type) {
    char key[GW_MAX_IDENT_LEN + 2];
    GWValType resolved = resolve_ident_name_and_type(name, key, sizeof(key));
    (void)type;

    for (GWVar *v = g_gw.vars; v != NULL; v = v->next) {
        if (strcmp(v->name, key) == 0) {
            return v;
        }
    }

    GWVar *nv = (GWVar *)calloc(1, sizeof(GWVar));
    if (!nv) {
        raise_if_clear(GW_ERR_OUT_OF_MEMORY);
        return NULL;
    }
    snprintf(nv->name, sizeof(nv->name), "%s", key);
    nv->type = resolved;
    switch (resolved) {
        case TYPE_INT:    nv->val = gw_val_int(0); break;
        case TYPE_SINGLE: nv->val = gw_val_single(0.0f); break;
        case TYPE_DOUBLE: nv->val = gw_val_double(0.0); break;
        case TYPE_STRING: nv->val = gw_val_string("", 0); break;
    }
    nv->next = g_gw.vars;
    g_gw.vars = nv;
    return nv;
}

GWArray *array_find(const char *name) {
    char key[GW_MAX_IDENT_LEN + 2];
    resolve_ident_name_and_type(name, key, sizeof(key));

    for (GWArray *a = g_gw.arrays; a != NULL; a = a->next) {
        if (strcmp(a->name, key) == 0) {
            return a;
        }
    }
    return NULL;
}

bool array_create(const char *name, GWValType type, int ndims, const int *upper_bounds) {
    if (ndims <= 0 || ndims > GW_MAX_DIMS || !upper_bounds) {
        raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
        return false;
    }

    char key[GW_MAX_IDENT_LEN + 2];
    GWValType resolved = resolve_ident_name_and_type(name, key, sizeof(key));
    (void)type;

    for (GWArray *a = g_gw.arrays; a != NULL; a = a->next) {
        if (strcmp(a->name, key) == 0) {
            raise_if_clear(GW_ERR_DUPLICATE_DIM);
            return false;
        }
    }

    int base = g_gw.option_base;
    size_t total = 1;
    int sizes[GW_MAX_DIMS];

    for (int i = 0; i < ndims; i++) {
        if (upper_bounds[i] < base) {
            raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
            return false;
        }
        int sz = upper_bounds[i] - base + 1;
        if (sz <= 0 || total > (size_t)1000000 / (size_t)sz) {
            raise_if_clear(GW_ERR_OUT_OF_MEMORY);
            return false;
        }
        sizes[i] = sz;
        total *= (size_t)sz;
    }

    GWArray *arr = (GWArray *)calloc(1, sizeof(GWArray));
    if (!arr) {
        raise_if_clear(GW_ERR_OUT_OF_MEMORY);
        return false;
    }
    arr->data = (GWValue *)calloc(total, sizeof(GWValue));
    if (!arr->data) {
        free(arr);
        raise_if_clear(GW_ERR_OUT_OF_MEMORY);
        return false;
    }

    snprintf(arr->name, sizeof(arr->name), "%s", key);
    arr->type = resolved;
    arr->ndims = ndims;
    arr->base = base;
    arr->total_elems = total;
    for (int i = 0; i < ndims; i++) {
        arr->dims[i] = sizes[i];
    }
    for (size_t i = 0; i < total; i++) {
        switch (resolved) {
            case TYPE_INT:    arr->data[i] = gw_val_int(0); break;
            case TYPE_SINGLE: arr->data[i] = gw_val_single(0.0f); break;
            case TYPE_DOUBLE: arr->data[i] = gw_val_double(0.0); break;
            case TYPE_STRING: arr->data[i] = gw_val_string("", 0); break;
        }
    }

    arr->next = g_gw.arrays;
    g_gw.arrays = arr;
    return true;
}

GWValue *array_elem_ptr(GWArray *arr, const int *indices, int ndims) {
    if (!arr || ndims != arr->ndims) {
        raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
        return NULL;
    }

    size_t offset = 0;
    for (int i = 0; i < ndims; i++) {
        int rel = indices[i] - arr->base;
        if (rel < 0 || rel >= arr->dims[i]) {
            raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
            return NULL;
        }
        offset = offset * (size_t)arr->dims[i] + (size_t)rel;
    }

    return &arr->data[offset];
}

/* =========================================================================
 * EVALUADOR DE EXPRESIONES (DESCENTE RECURSIVO CON PRECEDENCIA EXACTA)
 * ========================================================================= */
static bool parse_imp(GWLexer *lx, GWValue *out);

static bool expect_token(GWLexer *lx, GWTokenType t) {
    if (lx->cur.type != t) {
        raise_if_clear(GW_ERR_SYNTAX);
        return false;
    }
    lexer_next(lx);
    return true;
}

static bool eval_arg_num(GWLexer *lx, double *out_d) {
    GWValue v;
    if (!parse_eval_expr(lx, &v)) return false;
    bool ok = false;
    *out_d = gw_val_to_double(&v, &ok);
    gw_val_free(&v);
    return ok;
}

static bool eval_arg_int(GWLexer *lx, int32_t *out_i) {
    GWValue v;
    if (!parse_eval_expr(lx, &v)) return false;
    bool ok = false;
    *out_i = gw_val_to_int(&v, &ok);
    gw_val_free(&v);
    return ok;
}

static bool eval_arg_str(GWLexer *lx, GWValue *out_s) {
    if (!parse_eval_expr(lx, out_s)) return false;
    if (out_s->type != TYPE_STRING) {
        gw_val_free(out_s);
        raise_if_clear(GW_ERR_TYPE_MISMATCH);
        return false;
    }
    return true;
}

/* Generador pseudoaleatorio estilo LCG 24-bit GW-BASIC */
static double gw_rnd_next(double arg) {
    if (arg < 0.0) {
        float f = (float)arg;
        uint32_t bits = 0;
        memcpy(&bits, &f, sizeof(bits));
        g_gw.rng_state = (bits & 0xFFFFFFu) ^ (bits >> 24);
    } else if (arg == 0.0) {
        return g_gw.last_rnd;
    }
    g_gw.rng_state = (g_gw.rng_state * 16598013u + 12820163u) & 0xFFFFFFu;
    g_gw.last_rnd = (double)g_gw.rng_state / 16777216.0;
    return g_gw.last_rnd;
}

static bool eval_user_fn(GWLexer *lx, GWValue *out) {
    lexer_next(lx); /* consumir FN */
    if (lx->cur.type != TOK_IDENT) {
        raise_if_clear(GW_ERR_SYNTAX);
        return false;
    }

    char fn_key[GW_MAX_IDENT_LEN + 2];
    char raw_fn[GW_MAX_STR_LEN + 4];
    snprintf(raw_fn, sizeof(raw_fn), "FN%s", lx->cur.text);
    GWValType rtype = resolve_ident_name_and_type(raw_fn, fn_key, sizeof(fn_key));
    (void)rtype;
    lexer_next(lx);

    GWFnDef *fn = NULL;
    for (GWFnDef *f = g_gw.fns; f != NULL; f = f->next) {
        if (strcmp(f->name, fn_key) == 0) {
            fn = f;
            break;
        }
    }
    if (!fn) {
        raise_if_clear(GW_ERR_UNDEF_USER_FUNC);
        return false;
    }

    GWValue args[8];
    memset(args, 0, sizeof(args));
    int argc = 0;

    if (lx->cur.type == TOK_LPAREN) {
        lexer_next(lx);
        if (lx->cur.type != TOK_RPAREN) {
            while (1) {
                if (argc >= 8) {
                    for (int k = 0; k < argc; k++) gw_val_free(&args[k]);
                    raise_if_clear(GW_ERR_SYNTAX);
                    return false;
                }
                if (!parse_eval_expr(lx, &args[argc])) {
                    for (int k = 0; k < argc; k++) gw_val_free(&args[k]);
                    return false;
                }
                argc++;
                if (lx->cur.type == TOK_COMMA) {
                    lexer_next(lx);
                } else {
                    break;
                }
            }
        }
        if (!expect_token(lx, TOK_RPAREN)) {
            for (int k = 0; k < argc; k++) gw_val_free(&args[k]);
            return false;
        }
    }

    if (argc != fn->param_count) {
        for (int k = 0; k < argc; k++) gw_val_free(&args[k]);
        raise_if_clear(GW_ERR_SYNTAX);
        return false;
    }

    /* Guardar valores anteriores de parametros y asignar los nuevos */
    GWValue saved_vals[8];
    bool    had_var[8];
    memset(saved_vals, 0, sizeof(saved_vals));
    memset(had_var, 0, sizeof(had_var));

    for (int i = 0; i < argc; i++) {
        if (!gw_coerce_value(&args[i], fn->param_types[i])) {
            for (int k = 0; k < argc; k++) gw_val_free(&args[k]);
            for (int k = 0; k < i; k++) gw_val_free(&saved_vals[k]);
            return false;
        }
        GWVar *existing = var_find(fn->params[i]);
        if (existing) {
            had_var[i] = true;
            saved_vals[i] = gw_val_copy(&existing->val);
            gw_val_free(&existing->val);
            existing->val = args[i];
        } else {
            GWVar *nv = var_get_or_create(fn->params[i], fn->param_types[i]);
            if (nv) {
                gw_val_free(&nv->val);
                nv->val = args[i];
            } else {
                gw_val_free(&args[i]);
            }
        }
    }

    GWLexer fn_lx;
    lexer_init(&fn_lx, fn->expr_src);
    bool ok = parse_eval_expr(&fn_lx, out);

    /* Restaurar entorno de variables */
    for (int i = 0; i < argc; i++) {
        GWVar *v = var_find(fn->params[i]);
        if (v && had_var[i]) {
            gw_val_free(&v->val);
            v->val = saved_vals[i];
        } else {
            gw_val_free(&saved_vals[i]);
        }
    }

    if (ok) {
        ok = gw_coerce_value(out, fn->ret_type);
        if (!ok) gw_val_free(out);
    }
    return ok;
}

static bool eval_builtin_func(GWLexer *lx, GWValue *out) {
    GWTokenType t = lx->cur.type;
    lexer_next(lx);

    switch (t) {
        /* Funciones sin argumentos obligatorios */
        case TOK_INKEY_S: {
            char kbuf[4];
            if (g_gw.gfx.window_open) {
                graphics_poll_events();
            }
            int klen = screen_inkey(kbuf, sizeof(kbuf));
            *out = gw_val_string(kbuf, (size_t)klen);
            return g_gw.last_err == GW_ERR_NONE;
        }
        case TOK_TIMER: {
#ifdef _WIN32
            SYSTEMTIME st;
            GetLocalTime(&st);
            double secs = (double)(st.wHour * 3600 + st.wMinute * 60 + st.wSecond)
                          + (double)st.wMilliseconds / 1000.0;
#else
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            struct tm tm_now;
            localtime_r(&ts.tv_sec, &tm_now);
            double secs = (double)(tm_now.tm_hour * 3600 + tm_now.tm_min * 60 + tm_now.tm_sec)
                          + (double)ts.tv_nsec / 1e9;
#endif
            *out = gw_val_single((float)secs);
            return true;
        }
        case TOK_TIME_S: {
            char buf[32];
#ifdef _WIN32
            SYSTEMTIME st;
            GetLocalTime(&st);
            snprintf(buf, sizeof(buf), "%02u:%02u:%02u",
                     (unsigned)(st.wHour % 100u),
                     (unsigned)(st.wMinute % 100u),
                     (unsigned)(st.wSecond % 100u));
#else
            time_t now = time(NULL);
            struct tm tm_now;
            localtime_r(&now, &tm_now);
            snprintf(buf, sizeof(buf), "%02d:%02d:%02d",
                     tm_now.tm_hour % 100, tm_now.tm_min % 100, tm_now.tm_sec % 100);
#endif
            *out = gw_val_string(buf, 8);
            return true;
        }
        case TOK_DATE_S: {
            char buf[64];
#ifdef _WIN32
            SYSTEMTIME st;
            GetLocalTime(&st);
            snprintf(buf, sizeof(buf), "%02u-%02u-%04u",
                     (unsigned)(st.wMonth % 100u),
                     (unsigned)(st.wDay % 100u),
                     (unsigned)(st.wYear % 10000u));
#else
            time_t now = time(NULL);
            struct tm tm_now;
            localtime_r(&now, &tm_now);
            snprintf(buf, sizeof(buf), "%02d-%02d-%04d",
                     tm_now.tm_mon + 1, tm_now.tm_mday, tm_now.tm_year + 1900);
#endif
            *out = gw_val_string(buf, strlen(buf));
            return true;
        }
        case TOK_CSRLIN:
            *out = gw_val_int(screen_get_row());
            return true;
        case TOK_ERR:
            *out = gw_val_int(g_gw.last_err);
            return true;
        case TOK_ERL:
            *out = gw_val_int((int32_t)g_gw.last_erl);
            return true;
        case TOK_RND: {
            double arg = 1.0;
            if (lx->cur.type == TOK_LPAREN) {
                lexer_next(lx);
                if (lx->cur.type != TOK_RPAREN) {
                    if (!eval_arg_num(lx, &arg)) return false;
                }
                if (!expect_token(lx, TOK_RPAREN)) return false;
            }
            *out = gw_val_single((float)gw_rnd_next(arg));
            return true;
        }

        /* Funciones de 1 argumento */
        case TOK_POS: {
            if (!expect_token(lx, TOK_LPAREN)) return false;
            GWValue dummy;
            if (!parse_eval_expr(lx, &dummy)) return false;
            gw_val_free(&dummy);
            if (!expect_token(lx, TOK_RPAREN)) return false;
            *out = gw_val_int(screen_get_col());
            return true;
        }
        case TOK_FRE: {
            if (!expect_token(lx, TOK_LPAREN)) return false;
            GWValue dummy;
            if (!parse_eval_expr(lx, &dummy)) return false;
            gw_val_free(&dummy);
            if (!expect_token(lx, TOK_RPAREN)) return false;
            size_t used = g_gw.line_count * 48;
            int32_t avail = (used < 60000) ? (int32_t)(60300 - used) : 1024;
            *out = gw_val_single((float)avail);
            return true;
        }
        case TOK_PEEK: {
            int32_t addr = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &addr)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            uint32_t eff = ((uint32_t)g_gw.def_seg * 16u + (uint32_t)(uint16_t)addr) & 0xFFFFu;
            *out = gw_val_int((int32_t)g_gw.mem[eff]);
            return true;
        }
        case TOK_EOF_FN: {
            int32_t fnum = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &fnum)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            int res = files_eof(fnum);
            if (res < 0 && g_gw.last_err != GW_ERR_NONE) return false;
            *out = gw_val_int(res ? -1 : 0);
            return true;
        }
        case TOK_ABS: {
            if (!expect_token(lx, TOK_LPAREN)) return false;
            GWValue v;
            if (!parse_eval_expr(lx, &v)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&v); return false; }
            if (v.type == TYPE_STRING) {
                gw_val_free(&v);
                raise_if_clear(GW_ERR_TYPE_MISMATCH);
                return false;
            }
            if (v.type == TYPE_INT) {
                if (v.v.i == -32768) {
                    *out = gw_val_single(32768.0f);
                } else {
                    *out = gw_val_int(v.v.i < 0 ? -v.v.i : v.v.i);
                }
            } else if (v.type == TYPE_SINGLE) {
                *out = gw_val_single(fabsf(v.v.f));
            } else {
                *out = gw_val_double(fabs(v.v.d));
            }
            return true;
        }
        case TOK_SGN: {
            double x = 0.0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_num(lx, &x)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            *out = gw_val_int((x > 0.0) ? 1 : ((x < 0.0) ? -1 : 0));
            return true;
        }
        case TOK_INT:
        case TOK_FIX:
        case TOK_SQR:
        case TOK_SIN:
        case TOK_COS:
        case TOK_TAN:
        case TOK_ATN:
        case TOK_EXP:
        case TOK_LOG:
        case TOK_CINT:
        case TOK_CSNG:
        case TOK_CDBL: {
            if (!expect_token(lx, TOK_LPAREN)) return false;
            GWValue v;
            if (!parse_eval_expr(lx, &v)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&v); return false; }
            bool ok = false;
            double x = gw_val_to_double(&v, &ok);
            GWValType in_type = v.type;
            gw_val_free(&v);
            if (!ok) return false;

            if (t == TOK_INT) {
                double r = floor(x);
                if (in_type == TYPE_INT) *out = gw_val_int((int32_t)r);
                else if (in_type == TYPE_DOUBLE) *out = gw_val_double(r);
                else *out = gw_val_single((float)r);
            } else if (t == TOK_FIX) {
                double r = trunc(x);
                if (in_type == TYPE_INT) *out = gw_val_int((int32_t)r);
                else if (in_type == TYPE_DOUBLE) *out = gw_val_double(r);
                else *out = gw_val_single((float)r);
            } else if (t == TOK_SQR) {
                if (x < 0.0) { raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(sqrt(x)) : gw_val_single((float)sqrt(x));
            } else if (t == TOK_SIN) {
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(sin(x)) : gw_val_single((float)sin(x));
            } else if (t == TOK_COS) {
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(cos(x)) : gw_val_single((float)cos(x));
            } else if (t == TOK_TAN) {
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(tan(x)) : gw_val_single((float)tan(x));
            } else if (t == TOK_ATN) {
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(atan(x)) : gw_val_single((float)atan(x));
            } else if (t == TOK_EXP) {
                double r = exp(x);
                if (!isfinite(r)) { raise_if_clear(GW_ERR_OVERFLOW); return false; }
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(r) : gw_val_single((float)r);
            } else if (t == TOK_LOG) {
                if (x <= 0.0) { raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL); return false; }
                *out = (in_type == TYPE_DOUBLE) ? gw_val_double(log(x)) : gw_val_single((float)log(x));
            } else if (t == TOK_CINT) {
                int32_t iv = gw_round_to_i16(x, &ok);
                if (!ok) return false;
                *out = gw_val_int(iv);
            } else if (t == TOK_CSNG) {
                *out = gw_val_single((float)x);
            } else {
                *out = gw_val_double(x);
            }
            return true;
        }

        /* Funciones de cadenas */
        case TOK_LEN: {
            GWValue s;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_str(lx, &s)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&s); return false; }
            *out = gw_val_int((int32_t)s.v.s.len);
            gw_val_free(&s);
            return true;
        }
        case TOK_ASC: {
            GWValue s;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_str(lx, &s)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&s); return false; }
            if (s.v.s.len == 0) {
                gw_val_free(&s);
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            *out = gw_val_int((int32_t)(unsigned char)s.v.s.data[0]);
            gw_val_free(&s);
            return true;
        }
        case TOK_CHR_S: {
            int32_t code = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &code)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            if (code < 0 || code > 255) {
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            char ch = (char)(uint8_t)code;
            *out = gw_val_string(&ch, 1);
            return true;
        }
        case TOK_STR_S: {
            GWValue v;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!parse_eval_expr(lx, &v)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&v); return false; }
            if (v.type == TYPE_STRING) {
                gw_val_free(&v);
                raise_if_clear(GW_ERR_TYPE_MISMATCH);
                return false;
            }
            char buf[64];
            gw_format_number(&v, buf, sizeof(buf), true);
            *out = gw_val_string(buf, strlen(buf));
            return true;
        }
        case TOK_VAL: {
            GWValue s;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_str(lx, &s)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&s); return false; }

            const char *p = s.v.s.data;
            while (*p == ' ' || *p == '\t') p++;
            double d = 0.0;
            if (p[0] == '&' && (p[1] == 'H' || p[1] == 'h')) {
                unsigned long hv = strtoul(p + 2, NULL, 16);
                d = (double)(int16_t)(uint16_t)hv;
            } else if (p[0] == '&' && (p[1] == 'O' || p[1] == 'o')) {
                unsigned long ov = strtoul(p + 2, NULL, 8);
                d = (double)(int16_t)(uint16_t)ov;
            } else {
                d = strtod(p, NULL);
            }
            gw_val_free(&s);
            *out = gw_val_double(d);
            return true;
        }
        case TOK_UCASE_S: {
            GWValue s;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_str(lx, &s)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&s); return false; }
            for (uint16_t i = 0; i < s.v.s.len; i++) {
                s.v.s.data[i] = (char)toupper((unsigned char)s.v.s.data[i]);
            }
            *out = s;
            return true;
        }
        case TOK_SPACE_S: {
            int32_t n = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &n)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            if (n < 0 || n > 255) {
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            char tmp[256];
            memset(tmp, ' ', (size_t)n);
            *out = gw_val_string(tmp, (size_t)n);
            return true;
        }
        case TOK_STRING_S: {
            int32_t n = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &n)) return false;
            if (!expect_token(lx, TOK_COMMA)) return false;
            GWValue chv;
            if (!parse_eval_expr(lx, &chv)) return false;
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&chv); return false; }

            if (n < 0 || n > 255) {
                gw_val_free(&chv);
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            uint8_t fill = 0;
            if (chv.type == TYPE_STRING) {
                if (chv.v.s.len == 0) {
                    gw_val_free(&chv);
                    raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                    return false;
                }
                fill = (uint8_t)chv.v.s.data[0];
                gw_val_free(&chv);
            } else {
                bool ok = false;
                int32_t code = gw_val_to_int(&chv, &ok);
                if (!ok) return false;
                if (code < 0 || code > 255) {
                    raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                    return false;
                }
                fill = (uint8_t)code;
            }
            char tmp[256];
            memset(tmp, fill, (size_t)n);
            *out = gw_val_string(tmp, (size_t)n);
            return true;
        }
        case TOK_LEFT_S:
        case TOK_RIGHT_S: {
            GWValue s;
            int32_t n = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_str(lx, &s)) return false;
            if (!expect_token(lx, TOK_COMMA)) { gw_val_free(&s); return false; }
            if (!eval_arg_int(lx, &n)) { gw_val_free(&s); return false; }
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&s); return false; }

            if (n < 0 || n > 255) {
                gw_val_free(&s);
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            uint16_t count = ((uint16_t)n > s.v.s.len) ? s.v.s.len : (uint16_t)n;
            if (t == TOK_LEFT_S) {
                *out = gw_val_string(s.v.s.data, count);
            } else {
                *out = gw_val_string(s.v.s.data + (s.v.s.len - count), count);
            }
            gw_val_free(&s);
            return true;
        }
        case TOK_MID_S: {
            GWValue s;
            int32_t start = 0;
            int32_t len_arg = 255;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_str(lx, &s)) return false;
            if (!expect_token(lx, TOK_COMMA)) { gw_val_free(&s); return false; }
            if (!eval_arg_int(lx, &start)) { gw_val_free(&s); return false; }
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!eval_arg_int(lx, &len_arg)) { gw_val_free(&s); return false; }
            }
            if (!expect_token(lx, TOK_RPAREN)) { gw_val_free(&s); return false; }

            if (start < 1 || len_arg < 0 || len_arg > 255) {
                gw_val_free(&s);
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            if (start > s.v.s.len || len_arg == 0) {
                *out = gw_val_string("", 0);
            } else {
                size_t offset = (size_t)(start - 1);
                size_t avail = s.v.s.len - offset;
                size_t take = ((size_t)len_arg < avail) ? (size_t)len_arg : avail;
                *out = gw_val_string(s.v.s.data + offset, take);
            }
            gw_val_free(&s);
            return true;
        }
        case TOK_INSTR: {
            if (!expect_token(lx, TOK_LPAREN)) return false;
            GWValue first;
            if (!parse_eval_expr(lx, &first)) return false;

            int32_t start = 1;
            GWValue haystack, needle;

            if (first.type != TYPE_STRING) {
                bool ok = false;
                start = gw_val_to_int(&first, &ok);
                gw_val_free(&first);
                if (!ok) return false;
                if (start < 1 || start > 255) {
                    raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                    return false;
                }
                if (!expect_token(lx, TOK_COMMA)) return false;
                if (!eval_arg_str(lx, &haystack)) return false;
            } else {
                haystack = first;
            }

            if (!expect_token(lx, TOK_COMMA)) { gw_val_free(&haystack); return false; }
            if (!eval_arg_str(lx, &needle)) { gw_val_free(&haystack); return false; }
            if (!expect_token(lx, TOK_RPAREN)) {
                gw_val_free(&haystack);
                gw_val_free(&needle);
                return false;
            }

            int32_t found = 0;
            if (start <= haystack.v.s.len) {
                if (needle.v.s.len == 0) {
                    found = start;
                } else if (needle.v.s.len <= haystack.v.s.len - (start - 1)) {
                    size_t limit = (size_t)haystack.v.s.len - needle.v.s.len;
                    for (size_t i = (size_t)(start - 1); i <= limit; i++) {
                        if (memcmp(haystack.v.s.data + i, needle.v.s.data, needle.v.s.len) == 0) {
                            found = (int32_t)(i + 1);
                            break;
                        }
                    }
                }
            }
            gw_val_free(&haystack);
            gw_val_free(&needle);
            *out = gw_val_int(found);
            return true;
        }
        case TOK_OCT_S:
        case TOK_HEX_S: {
            double x = 0.0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_num(lx, &x)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            double r = floor(x + 0.5);
            if (r < -32768.0 || r > 65535.0) {
                raise_if_clear(GW_ERR_OVERFLOW);
                return false;
            }
            uint16_t u = (uint16_t)(int16_t)r;
            char buf[32];
            if (t == TOK_HEX_S) {
                snprintf(buf, sizeof(buf), "%X", (unsigned)u);
            } else {
                snprintf(buf, sizeof(buf), "%o", (unsigned)u);
            }
            *out = gw_val_string(buf, strlen(buf));
            return true;
        }
        case TOK_SCREEN: {
            int32_t row = 0, col = 0, cflag = 0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &row)) return false;
            if (!expect_token(lx, TOK_COMMA)) return false;
            if (!eval_arg_int(lx, &col)) return false;
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (!eval_arg_int(lx, &cflag)) return false;
            }
            if (!expect_token(lx, TOK_RPAREN)) return false;
            int res = screen_char_at(row, col, cflag);
            if (res < 0) {
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            *out = gw_val_int(res);
            return true;
        }
        case TOK_POINT: {
            double x = 0.0, y = 0.0;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_num(lx, &x)) return false;
            if (!expect_token(lx, TOK_COMMA)) return false;
            if (!eval_arg_num(lx, &y)) return false;
            if (!expect_token(lx, TOK_RPAREN)) return false;
            *out = gw_val_int(graphics_point(x, y));
            return true;
        }
        case TOK_INPUT_S: {
            int32_t n = 0;
            int32_t fnum = 0;
            bool has_file = false;
            if (!expect_token(lx, TOK_LPAREN)) return false;
            if (!eval_arg_int(lx, &n)) return false;
            if (lx->cur.type == TOK_COMMA) {
                lexer_next(lx);
                if (lx->cur.type == TOK_HASH) lexer_next(lx);
                if (!eval_arg_int(lx, &fnum)) return false;
                has_file = true;
            }
            if (!expect_token(lx, TOK_RPAREN)) return false;
            if (n < 0 || n > 255) {
                raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
                return false;
            }
            char buf[256];
            int got = 0;
            if (has_file) {
                if (fnum < 1 || fnum > GW_MAX_FILES || !g_gw.files[fnum].is_open) {
                    raise_if_clear(GW_ERR_BAD_FILE_NUM);
                    return false;
                }
                while (got < n) {
                    int ch = fgetc(g_gw.files[fnum].fp);
                    if (ch == EOF) {
                        raise_if_clear(GW_ERR_INPUT_PAST_END);
                        return false;
                    }
                    buf[got++] = (char)ch;
                }
            } else {
                while (got < n) {
                    if (screen_check_break()) {
                        break;
                    }
                    char kbuf[4];
                    int klen = screen_inkey(kbuf, sizeof(kbuf));
                    if (klen > 0) {
                        buf[got++] = kbuf[0];
                    }
                }
            }
            *out = gw_val_string(buf, (size_t)got);
            return true;
        }
        default:
            raise_if_clear(GW_ERR_SYNTAX);
            return false;
    }
}

static bool parse_primary(GWLexer *lx, GWValue *out) {
    GWToken tok = lx->cur;

    if (tok.type == TOK_NUMBER) {
        lexer_next(lx);
        switch (tok.num_type) {
            case TYPE_INT:    *out = gw_val_int(tok.int_val); break;
            case TYPE_SINGLE: *out = gw_val_single((float)tok.num_val); break;
            case TYPE_DOUBLE: *out = gw_val_double(tok.num_val); break;
            default:          *out = gw_val_single((float)tok.num_val); break;
        }
        return true;
    }

    if (tok.type == TOK_STRING) {
        lexer_next(lx);
        *out = gw_val_string(tok.text, tok.text_len);
        return true;
    }

    if (tok.type == TOK_LPAREN) {
        lexer_next(lx);
        if (!parse_eval_expr(lx, out)) return false;
        if (!expect_token(lx, TOK_RPAREN)) {
            gw_val_free(out);
            return false;
        }
        return true;
    }

    if (tok.type == TOK_FN) {
        return eval_user_fn(lx, out);
    }

    if (tok.type == TOK_IDENT) {
        char ident[GW_MAX_STR_LEN + 2];
        snprintf(ident, sizeof(ident), "%s", tok.text);
        lexer_next(lx);

        /* Elemento de arreglo A(i, j, ...) */
        if (lx->cur.type == TOK_LPAREN) {
            lexer_next(lx);
            int indices[GW_MAX_DIMS];
            int ndims = 0;
            while (1) {
                if (ndims >= GW_MAX_DIMS) {
                    raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
                    return false;
                }
                int32_t idx = 0;
                if (!eval_arg_int(lx, &idx)) return false;
                indices[ndims++] = idx;
                if (lx->cur.type == TOK_COMMA) {
                    lexer_next(lx);
                } else {
                    break;
                }
            }
            if (!expect_token(lx, TOK_RPAREN)) return false;

            GWArray *arr = array_find(ident);
            if (!arr) {
                /* Auto-dimensionado implicito 0..10 por dimension como GW-BASIC */
                int def_bounds[GW_MAX_DIMS];
                for (int i = 0; i < ndims; i++) def_bounds[i] = 10;
                char key[GW_MAX_IDENT_LEN + 2];
                GWValType vt = resolve_ident_name_and_type(ident, key, sizeof(key));
                if (!array_create(ident, vt, ndims, def_bounds)) return false;
                arr = array_find(ident);
            }
            GWValue *elem = array_elem_ptr(arr, indices, ndims);
            if (!elem) return false;
            *out = gw_val_copy(elem);
            return true;
        }

        /* Variable escalar */
        char key[GW_MAX_IDENT_LEN + 2];
        GWValType vt = resolve_ident_name_and_type(ident, key, sizeof(key));
        GWVar *v = var_get_or_create(ident, vt);
        if (!v) return false;
        *out = gw_val_copy(&v->val);
        return true;
    }

    /* Funciones integradas */
    if (tok.type >= TOK_LEN && tok.type <= TOK_INPUT_S) {
        return eval_builtin_func(lx, out);
    }
    if (tok.type == TOK_SCREEN) {
        return eval_builtin_func(lx, out);
    }

    raise_if_clear(GW_ERR_SYNTAX);
    return false;
}

static bool parse_unary(GWLexer *lx, GWValue *out);

static bool parse_power(GWLexer *lx, GWValue *out) {
    if (!parse_primary(lx, out)) return false;

    while (lx->cur.type == TOK_POW) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_unary(lx, &rhs)) {
            gw_val_free(out);
            return false;
        }
        bool ok1 = false, ok2 = false;
        double a = gw_val_to_double(out, &ok1);
        double b = gw_val_to_double(&rhs, &ok2);
        GWValType rt = (out->type == TYPE_DOUBLE || rhs.type == TYPE_DOUBLE) ? TYPE_DOUBLE : TYPE_SINGLE;
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;

        if (a == 0.0 && b < 0.0) {
            raise_if_clear(GW_ERR_DIV_BY_ZERO);
            return false;
        }
        errno = 0;
        double res = pow(a, b);
        if (!isfinite(res) || errno == EDOM || errno == ERANGE) {
            raise_if_clear(isnan(res) ? GW_ERR_ILLEGAL_FUNC_CALL : GW_ERR_OVERFLOW);
            return false;
        }
        *out = (rt == TYPE_DOUBLE) ? gw_val_double(res) : gw_val_single((float)res);
    }
    return true;
}

static bool parse_unary(GWLexer *lx, GWValue *out) {
    if (lx->cur.type == TOK_MINUS) {
        lexer_next(lx);
        if (!parse_unary(lx, out)) return false;
        if (out->type == TYPE_STRING) {
            gw_val_free(out);
            raise_if_clear(GW_ERR_TYPE_MISMATCH);
            return false;
        }
        if (out->type == TYPE_INT) {
            if (out->v.i == -32768) {
                *out = gw_val_single(32768.0f);
            } else {
                out->v.i = -out->v.i;
            }
        } else if (out->type == TYPE_SINGLE) {
            out->v.f = -out->v.f;
        } else {
            out->v.d = -out->v.d;
        }
        return true;
    }
    if (lx->cur.type == TOK_PLUS) {
        lexer_next(lx);
        if (!parse_unary(lx, out)) return false;
        if (out->type == TYPE_STRING) {
            gw_val_free(out);
            raise_if_clear(GW_ERR_TYPE_MISMATCH);
            return false;
        }
        return true;
    }
    return parse_power(lx, out);
}

static GWValType promote_numeric_type(GWValType a, GWValType b) {
    if (a == TYPE_DOUBLE || b == TYPE_DOUBLE) return TYPE_DOUBLE;
    if (a == TYPE_SINGLE || b == TYPE_SINGLE) return TYPE_SINGLE;
    return TYPE_INT;
}

static bool parse_mul_div(GWLexer *lx, GWValue *out) {
    if (!parse_unary(lx, out)) return false;

    while (lx->cur.type == TOK_MUL || lx->cur.type == TOK_DIV) {
        GWTokenType op = lx->cur.type;
        lexer_next(lx);
        GWValue rhs;
        if (!parse_unary(lx, &rhs)) {
            gw_val_free(out);
            return false;
        }
        bool ok1 = false, ok2 = false;
        double a = gw_val_to_double(out, &ok1);
        double b = gw_val_to_double(&rhs, &ok2);
        GWValType rt = promote_numeric_type(out->type, rhs.type);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;

        if (op == TOK_DIV) {
            if (b == 0.0) {
                raise_if_clear(GW_ERR_DIV_BY_ZERO);
                return false;
            }
            double res = a / b;
            *out = (rt == TYPE_DOUBLE) ? gw_val_double(res) : gw_val_single((float)res);
        } else {
            double res = a * b;
            if (!isfinite(res)) {
                raise_if_clear(GW_ERR_OVERFLOW);
                return false;
            }
            if (rt == TYPE_INT && res >= -32768.0 && res <= 32767.0) {
                *out = gw_val_int((int32_t)res);
            } else if (rt == TYPE_DOUBLE) {
                *out = gw_val_double(res);
            } else {
                *out = gw_val_single((float)res);
            }
        }
    }
    return true;
}

static bool parse_idiv(GWLexer *lx, GWValue *out) {
    if (!parse_mul_div(lx, out)) return false;

    while (lx->cur.type == TOK_IDIV) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_mul_div(lx, &rhs)) {
            gw_val_free(out);
            return false;
        }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;

        if (b == 0) {
            raise_if_clear(GW_ERR_DIV_BY_ZERO);
            return false;
        }
        *out = gw_val_int(a / b);
    }
    return true;
}

static bool parse_mod(GWLexer *lx, GWValue *out) {
    if (!parse_idiv(lx, out)) return false;

    while (lx->cur.type == TOK_MOD) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_idiv(lx, &rhs)) {
            gw_val_free(out);
            return false;
        }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;

        if (b == 0) {
            raise_if_clear(GW_ERR_DIV_BY_ZERO);
            return false;
        }
        *out = gw_val_int(a % b);
    }
    return true;
}

static bool parse_add_sub(GWLexer *lx, GWValue *out) {
    if (!parse_mod(lx, out)) return false;

    while (lx->cur.type == TOK_PLUS || lx->cur.type == TOK_MINUS) {
        GWTokenType op = lx->cur.type;
        lexer_next(lx);
        GWValue rhs;
        if (!parse_mod(lx, &rhs)) {
            gw_val_free(out);
            return false;
        }

        if (op == TOK_PLUS && out->type == TYPE_STRING && rhs.type == TYPE_STRING) {
            size_t total = (size_t)out->v.s.len + (size_t)rhs.v.s.len;
            if (total > GW_MAX_STR_LEN) {
                gw_val_free(out);
                gw_val_free(&rhs);
                raise_if_clear(GW_ERR_STRING_TOO_LONG);
                return false;
            }
            char buf[GW_MAX_STR_LEN + 1];
            memcpy(buf, out->v.s.data, out->v.s.len);
            memcpy(buf + out->v.s.len, rhs.v.s.data, rhs.v.s.len);
            buf[total] = '\0';
            gw_val_free(out);
            gw_val_free(&rhs);
            *out = gw_val_string(buf, total);
            continue;
        }

        if (out->type == TYPE_STRING || rhs.type == TYPE_STRING) {
            gw_val_free(out);
            gw_val_free(&rhs);
            raise_if_clear(GW_ERR_TYPE_MISMATCH);
            return false;
        }

        bool ok1 = false, ok2 = false;
        double a = gw_val_to_double(out, &ok1);
        double b = gw_val_to_double(&rhs, &ok2);
        GWValType rt = promote_numeric_type(out->type, rhs.type);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;

        double res = (op == TOK_PLUS) ? (a + b) : (a - b);
        if (!isfinite(res)) {
            raise_if_clear(GW_ERR_OVERFLOW);
            return false;
        }
        if (rt == TYPE_INT && res >= -32768.0 && res <= 32767.0) {
            *out = gw_val_int((int32_t)res);
        } else if (rt == TYPE_DOUBLE) {
            *out = gw_val_double(res);
        } else {
            *out = gw_val_single((float)res);
        }
    }
    return true;
}

static int compare_strings(const GWValue *a, const GWValue *b) {
    size_t min_len = (a->v.s.len < b->v.s.len) ? a->v.s.len : b->v.s.len;
    int cmp = memcmp(a->v.s.data, b->v.s.data, min_len);
    if (cmp != 0) return (cmp < 0) ? -1 : 1;
    if (a->v.s.len == b->v.s.len) return 0;
    return (a->v.s.len < b->v.s.len) ? -1 : 1;
}

static bool parse_rel(GWLexer *lx, GWValue *out) {
    if (!parse_add_sub(lx, out)) return false;

    while (lx->cur.type == TOK_EQ || lx->cur.type == TOK_NE ||
           lx->cur.type == TOK_LT || lx->cur.type == TOK_GT ||
           lx->cur.type == TOK_LE || lx->cur.type == TOK_GE) {
        GWTokenType op = lx->cur.type;
        lexer_next(lx);
        GWValue rhs;
        if (!parse_add_sub(lx, &rhs)) {
            gw_val_free(out);
            return false;
        }

        int cmp = 0;
        if (out->type == TYPE_STRING && rhs.type == TYPE_STRING) {
            cmp = compare_strings(out, &rhs);
        } else if (out->type != TYPE_STRING && rhs.type != TYPE_STRING) {
            bool ok1 = false, ok2 = false;
            double a = gw_val_to_double(out, &ok1);
            double b = gw_val_to_double(&rhs, &ok2);
            if (!ok1 || !ok2) {
                gw_val_free(out);
                gw_val_free(&rhs);
                return false;
            }
            cmp = (a < b) ? -1 : ((a > b) ? 1 : 0);
        } else {
            gw_val_free(out);
            gw_val_free(&rhs);
            raise_if_clear(GW_ERR_TYPE_MISMATCH);
            return false;
        }

        gw_val_free(out);
        gw_val_free(&rhs);

        bool res = false;
        switch (op) {
            case TOK_EQ: res = (cmp == 0); break;
            case TOK_NE: res = (cmp != 0); break;
            case TOK_LT: res = (cmp < 0); break;
            case TOK_GT: res = (cmp > 0); break;
            case TOK_LE: res = (cmp <= 0); break;
            case TOK_GE: res = (cmp >= 0); break;
            default: break;
        }
        /* GW-BASIC representa Verdadero como -1 y Falso como 0 */
        *out = gw_val_int(res ? -1 : 0);
    }
    return true;
}

static bool parse_not(GWLexer *lx, GWValue *out) {
    if (lx->cur.type == TOK_NOT) {
        lexer_next(lx);
        if (!parse_not(lx, out)) return false;
        bool ok = false;
        int32_t v = gw_val_to_int(out, &ok);
        gw_val_free(out);
        if (!ok) return false;
        int16_t res = (int16_t)(~((int16_t)v));
        *out = gw_val_int((int32_t)res);
        return true;
    }
    return parse_rel(lx, out);
}

static bool parse_and(GWLexer *lx, GWValue *out) {
    if (!parse_not(lx, out)) return false;
    while (lx->cur.type == TOK_AND) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_not(lx, &rhs)) { gw_val_free(out); return false; }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;
        *out = gw_val_int((int32_t)(int16_t)((int16_t)a & (int16_t)b));
    }
    return true;
}

static bool parse_or(GWLexer *lx, GWValue *out) {
    if (!parse_and(lx, out)) return false;
    while (lx->cur.type == TOK_OR) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_and(lx, &rhs)) { gw_val_free(out); return false; }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;
        *out = gw_val_int((int32_t)(int16_t)((int16_t)a | (int16_t)b));
    }
    return true;
}

static bool parse_xor(GWLexer *lx, GWValue *out) {
    if (!parse_or(lx, out)) return false;
    while (lx->cur.type == TOK_XOR) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_or(lx, &rhs)) { gw_val_free(out); return false; }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;
        *out = gw_val_int((int32_t)(int16_t)((int16_t)a ^ (int16_t)b));
    }
    return true;
}

static bool parse_eqv(GWLexer *lx, GWValue *out) {
    if (!parse_xor(lx, out)) return false;
    while (lx->cur.type == TOK_EQV) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_xor(lx, &rhs)) { gw_val_free(out); return false; }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;
        *out = gw_val_int((int32_t)(int16_t)(~((int16_t)a ^ (int16_t)b)));
    }
    return true;
}

static bool parse_imp(GWLexer *lx, GWValue *out) {
    if (!parse_eqv(lx, out)) return false;
    while (lx->cur.type == TOK_IMP) {
        lexer_next(lx);
        GWValue rhs;
        if (!parse_eqv(lx, &rhs)) { gw_val_free(out); return false; }
        bool ok1 = false, ok2 = false;
        int32_t a = gw_val_to_int(out, &ok1);
        int32_t b = gw_val_to_int(&rhs, &ok2);
        gw_val_free(out);
        gw_val_free(&rhs);
        if (!ok1 || !ok2) return false;
        *out = gw_val_int((int32_t)(int16_t)((~((int16_t)a)) | (int16_t)b));
    }
    return true;
}

bool parse_eval_expr(GWLexer *lx, GWValue *out) {
    if (!lx || !out) return false;
    memset(out, 0, sizeof(*out));
    return parse_imp(lx, out);
}

/* =========================================================================
 * ASIGNACION L-VALUE: VARIABLES, ARREGLOS 2D/N-D Y MID$(A$, pos, len) = B$
 * ========================================================================= */
static bool assign_mid_lvalue(GWLexer *lx) {
    lexer_next(lx); /* consumir MID$ */
    if (!expect_token(lx, TOK_LPAREN)) return false;
    if (lx->cur.type != TOK_IDENT) {
        raise_if_clear(GW_ERR_SYNTAX);
        return false;
    }

    char ident[GW_MAX_STR_LEN + 2];
    snprintf(ident, sizeof(ident), "%s", lx->cur.text);
    lexer_next(lx);

    GWValue *target_ptr = NULL;
    if (lx->cur.type == TOK_LPAREN) {
        lexer_next(lx);
        int indices[GW_MAX_DIMS];
        int ndims = 0;
        while (1) {
            if (ndims >= GW_MAX_DIMS) {
                raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
                return false;
            }
            int32_t idx = 0;
            if (!eval_arg_int(lx, &idx)) return false;
            indices[ndims++] = idx;
            if (lx->cur.type == TOK_COMMA) lexer_next(lx);
            else break;
        }
        if (!expect_token(lx, TOK_RPAREN)) return false;

        GWArray *arr = array_find(ident);
        if (!arr) {
            int def_bounds[GW_MAX_DIMS];
            for (int i = 0; i < ndims; i++) def_bounds[i] = 10;
            char key[GW_MAX_IDENT_LEN + 2];
            GWValType vt = resolve_ident_name_and_type(ident, key, sizeof(key));
            if (!array_create(ident, vt, ndims, def_bounds)) return false;
            arr = array_find(ident);
        }
        target_ptr = array_elem_ptr(arr, indices, ndims);
    } else {
        char key[GW_MAX_IDENT_LEN + 2];
        GWValType vt = resolve_ident_name_and_type(ident, key, sizeof(key));
        GWVar *v = var_get_or_create(ident, vt);
        if (v) target_ptr = &v->val;
    }

    if (!target_ptr) return false;
    if (target_ptr->type != TYPE_STRING) {
        raise_if_clear(GW_ERR_TYPE_MISMATCH);
        return false;
    }

    if (!expect_token(lx, TOK_COMMA)) return false;
    int32_t pos = 0;
    if (!eval_arg_int(lx, &pos)) return false;

    int32_t rep_len = 255;
    bool has_len = false;
    if (lx->cur.type == TOK_COMMA) {
        lexer_next(lx);
        if (!eval_arg_int(lx, &rep_len)) return false;
        has_len = true;
    }

    if (!expect_token(lx, TOK_RPAREN)) return false;
    if (!expect_token(lx, TOK_EQ)) return false;

    GWValue repl;
    if (!eval_arg_str(lx, &repl)) return false;

    if (pos < 1 || pos > 255 || rep_len < 0 || rep_len > 255 || pos > target_ptr->v.s.len) {
        gw_val_free(&repl);
        raise_if_clear(GW_ERR_ILLEGAL_FUNC_CALL);
        return false;
    }

    size_t max_avail = (size_t)(target_ptr->v.s.len - (pos - 1));
    size_t copy_n = has_len ? (size_t)rep_len : (size_t)repl.v.s.len;
    if (copy_n > (size_t)repl.v.s.len) copy_n = (size_t)repl.v.s.len;
    if (copy_n > max_avail) copy_n = max_avail;

    if (copy_n > 0) {
        memcpy(target_ptr->v.s.data + (pos - 1), repl.v.s.data, copy_n);
    }
    gw_val_free(&repl);
    return true;
}

bool parse_assign_lvalue(GWLexer *lx) {
    if (!lx) return false;

    if (lx->cur.type == TOK_MID_S) {
        return assign_mid_lvalue(lx);
    }

    if (lx->cur.type != TOK_IDENT) {
        raise_if_clear(GW_ERR_SYNTAX);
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
                raise_if_clear(GW_ERR_SUBSCRIPT_RANGE);
                return false;
            }
            int32_t idx = 0;
            if (!eval_arg_int(lx, &idx)) return false;
            indices[ndims++] = idx;
            if (lx->cur.type == TOK_COMMA) lexer_next(lx);
            else break;
        }
        if (!expect_token(lx, TOK_RPAREN)) return false;

        GWArray *arr = array_find(ident);
        if (!arr) {
            int def_bounds[GW_MAX_DIMS];
            for (int i = 0; i < ndims; i++) def_bounds[i] = 10;
            char key[GW_MAX_IDENT_LEN + 2];
            GWValType vt = resolve_ident_name_and_type(ident, key, sizeof(key));
            if (!array_create(ident, vt, ndims, def_bounds)) return false;
            arr = array_find(ident);
        }
        dest = array_elem_ptr(arr, indices, ndims);
        if (!dest) return false;
        dest_type = arr->type;
    } else {
        char key[GW_MAX_IDENT_LEN + 2];
        GWValType vt = resolve_ident_name_and_type(ident, key, sizeof(key));
        GWVar *v = var_get_or_create(ident, vt);
        if (!v) return false;
        dest = &v->val;
        dest_type = v->type;
    }

    if (!expect_token(lx, TOK_EQ)) return false;

    GWValue rhs;
    if (!parse_eval_expr(lx, &rhs)) return false;

    if (!gw_coerce_value(&rhs, dest_type)) {
        gw_val_free(&rhs);
        return false;
    }

    gw_val_free(dest);
    *dest = rhs;
    return true;
}
