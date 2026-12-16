#include "basic.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#define unlink _unlink
#else
#include <dirent.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static const GWMsTokenDef s_ms_tokens[] = {
#define X_TOK(pfx, code, kw) { (uint8_t)(pfx), (uint8_t)(code), (kw) },
    GW_MS_TOKEN_LIST(X_TOK)
#undef X_TOK
};
static const size_t s_ms_tokens_count = sizeof(s_ms_tokens) / sizeof(s_ms_tokens[0]);

/* =========================================================================
 * CONVERSION MICROSOFT BINARY FORMAT (MBF) <-> IEEE-754
 * ========================================================================= */
static double mbf32_to_double(const uint8_t b[4]) {
    /* MBF 32-bit little-endian: [mant_lo, mant_mid, sign|mant_hi(7), exp_bias_128] */
    uint8_t exp_mbf = b[3];
    if (exp_mbf == 0) return 0.0;
    int sign = (b[2] & 0x80) ? -1 : 1;
    uint32_t mant = 0x800000u | ((uint32_t)(b[2] & 0x7F) << 16) |
                    ((uint32_t)b[1] << 8) | (uint32_t)b[0];
    int exp2 = (int)exp_mbf - 128 - 24;
    return sign * ldexp((double)mant, exp2);
}

static double mbf64_to_double(const uint8_t b[8]) {
    uint8_t exp_mbf = b[7];
    if (exp_mbf == 0) return 0.0;
    int sign = (b[6] & 0x80) ? -1 : 1;
    uint64_t mant = ((uint64_t)1 << 55) |
                    ((uint64_t)(b[6] & 0x7F) << 48) |
                    ((uint64_t)b[5] << 40) | ((uint64_t)b[4] << 32) |
                    ((uint64_t)b[3] << 24) | ((uint64_t)b[2] << 16) |
                    ((uint64_t)b[1] << 8)  | (uint64_t)b[0];
    int exp2 = (int)exp_mbf - 128 - 56;
    return sign * ldexp((double)mant, exp2);
}

static void double_to_mbf32(double d, uint8_t b[4]) {
    if (d == 0.0 || !isfinite(d)) {
        memset(b, 0, 4);
        return;
    }
    int sign = (d < 0.0) ? 0x80 : 0x00;
    double ad = fabs(d);
    int exp2 = 0;
    double norm = frexp(ad, &exp2); /* [0.5, 1.0) */
    int exp_mbf = exp2 + 128;
    if (exp_mbf <= 0) { memset(b, 0, 4); return; }
    if (exp_mbf > 255) exp_mbf = 255;
    uint32_t mant = (uint32_t)(norm * (double)(1u << 24) + 0.5);
    if (mant >= (1u << 24)) {
        mant >>= 1;
        if (exp_mbf < 255) exp_mbf++;
    }
    b[0] = (uint8_t)(mant & 0xFFu);
    b[1] = (uint8_t)((mant >> 8) & 0xFFu);
    b[2] = (uint8_t)(((mant >> 16) & 0x7Fu) | sign);
    b[3] = (uint8_t)exp_mbf;
}

static void double_to_mbf64(double d, uint8_t b[8]) {
    if (d == 0.0 || !isfinite(d)) {
        memset(b, 0, 8);
        return;
    }
    int sign = (d < 0.0) ? 0x80 : 0x00;
    double ad = fabs(d);
    int exp2 = 0;
    double norm = frexp(ad, &exp2);
    int exp_mbf = exp2 + 128;
    if (exp_mbf <= 0) { memset(b, 0, 8); return; }
    if (exp_mbf > 255) exp_mbf = 255;
    uint64_t mant = (uint64_t)(norm * (double)((uint64_t)1 << 56));
    b[0] = (uint8_t)(mant & 0xFFu);
    b[1] = (uint8_t)((mant >> 8) & 0xFFu);
    b[2] = (uint8_t)((mant >> 16) & 0xFFu);
    b[3] = (uint8_t)((mant >> 24) & 0xFFu);
    b[4] = (uint8_t)((mant >> 32) & 0xFFu);
    b[5] = (uint8_t)((mant >> 40) & 0xFFu);
    b[6] = (uint8_t)(((mant >> 48) & 0x7Fu) | sign);
    b[7] = (uint8_t)exp_mbf;
}

/* =========================================================================
 * DECODIFICADOR Y CODIFICADOR BINARIO TOKENIZADO GW-BASIC (0xFF)
 * ========================================================================= */
static const char *lookup_ms_keyword(uint8_t prefix, uint8_t code) {
    for (size_t i = 0; i < s_ms_tokens_count; i++) {
        if (s_ms_tokens[i].prefix == prefix && s_ms_tokens[i].code == code) {
            return s_ms_tokens[i].keyword;
        }
    }
    return NULL;
}

static bool match_ms_keyword_at(const char *src, size_t len, size_t pos,
                                uint8_t *out_pfx, uint8_t *out_code, size_t *out_kw_len) {
    size_t best_len = 0;
    uint8_t best_pfx = 0, best_code = 0;

    for (size_t i = 0; i < s_ms_tokens_count; i++) {
        const char *kw = s_ms_tokens[i].keyword;
        size_t kl = strlen(kw);
        if (kl <= best_len || pos + kl > len) continue;
        if (isalpha((unsigned char)kw[0]) && pos > 0 &&
            (isalpha((unsigned char)src[pos - 1]) || src[pos - 1] == '.')) {
            continue;
        }

        bool match = true;
        for (size_t j = 0; j < kl; j++) {
            if (toupper((unsigned char)src[pos + j]) != kw[j]) {
                match = false;
                break;
            }
        }
        if (!match) continue;

        /* Evitar partir identificadores: si el keyword termina en letra/digito,
           el siguiente caracter no debe ser alfanumerico (salvo FN, TAB(, SPC() */
        if (isalpha((unsigned char)kw[kl - 1]) &&
            strcmp(kw, "FN") != 0 &&
            pos + kl < len &&
            (isalnum((unsigned char)src[pos + kl]) || src[pos + kl] == '$' ||
             src[pos + kl] == '%' || src[pos + kl] == '!' || src[pos + kl] == '#')) {
            continue;
        }

        best_len = kl;
        best_pfx = s_ms_tokens[i].prefix;
        best_code = s_ms_tokens[i].code;
    }

    if (best_len > 0) {
        *out_pfx = best_pfx;
        *out_code = best_code;
        *out_kw_len = best_len;
        return true;
    }
    return false;
}

static size_t tokenize_line_ms(const char *src, size_t len, uint8_t *out, size_t cap) {
    size_t i = 0;
    size_t o = 0;
    bool in_quote = false;
    bool in_rem = false;
    bool expect_line_ref = false;

    while (i < len && o + 12 < cap) {
        char c = src[i];

        if (in_rem) {
            out[o++] = (uint8_t)c;
            i++;
            continue;
        }

        if (in_quote) {
            out[o++] = (uint8_t)c;
            if (c == '"') in_quote = false;
            i++;
            continue;
        }

        if (c == '"') {
            in_quote = true;
            expect_line_ref = false;
            out[o++] = '"';
            i++;
            continue;
        }

        if (c == '\'') {
            out[o++] = 0x3A;
            out[o++] = 0x8F;
            out[o++] = 0xD9;
            in_rem = true;
            i++;
            continue;
        }

        if (c == '&' && i + 1 < len) {
            char nc = (char)toupper((unsigned char)src[i + 1]);
            if (nc == 'H' || nc == 'O' || (nc >= '0' && nc <= '7')) {
                bool is_hex = (nc == 'H');
                size_t p = i + ((nc == 'H' || nc == 'O') ? 2 : 1);
                unsigned long val = strtoul(src + p, NULL, is_hex ? 16 : 8);
                while (p < len && (is_hex ? isxdigit((unsigned char)src[p]) : (src[p] >= '0' && src[p] <= '7'))) {
                    p++;
                }
                out[o++] = is_hex ? 0x0C : 0x0B;
                out[o++] = (uint8_t)(val & 0xFFu);
                out[o++] = (uint8_t)((val >> 8) & 0xFFu);
                i = p;
                expect_line_ref = false;
                continue;
            }
        }

        if (isdigit((unsigned char)c) || (c == '.' && i + 1 < len && isdigit((unsigned char)src[i + 1]))) {
            size_t p = i;
            bool has_dot = false, has_exp = false, is_dbl = false;
            int digits = 0;
            while (p < len) {
                char nc = src[p];
                if (isdigit((unsigned char)nc)) { digits++; p++; }
                else if (nc == '.' && !has_dot && !has_exp) { has_dot = true; p++; }
                else if ((nc == 'E' || nc == 'e' || nc == 'D' || nc == 'd') && !has_exp) {
                    size_t ep = p + 1;
                    if (ep < len && (src[ep] == '+' || src[ep] == '-')) ep++;
                    if (ep < len && isdigit((unsigned char)src[ep])) {
                        has_exp = true;
                        if (nc == 'D' || nc == 'd') is_dbl = true;
                        p = ep;
                    } else {
                        break;
                    }
                } else {
                    break;
                }
            }
            char sfx = '\0';
            if (p < len && (src[p] == '%' || src[p] == '!' || src[p] == '#')) {
                sfx = src[p++];
            }

            char nbuf[64];
            size_t nl = p - i;
            if (nl >= sizeof(nbuf)) nl = sizeof(nbuf) - 1;
            memcpy(nbuf, src + i, nl);
            nbuf[nl] = '\0';
            double dv = strtod(nbuf, NULL);

            if (expect_line_ref && !has_dot && !has_exp && dv >= 0.0 && dv <= 65529.0) {
                uint16_t ln = (uint16_t)dv;
                out[o++] = 0x0E;
                out[o++] = (uint8_t)(ln & 0xFFu);
                out[o++] = (uint8_t)((ln >> 8) & 0xFFu);
            } else if (!has_dot && !has_exp && sfx == '\0' && dv >= 0.0 && dv <= 9.0) {
                out[o++] = (uint8_t)(0x11 + (int)dv);
            } else if (!has_dot && !has_exp && sfx == '\0' && dv >= 10.0 && dv <= 255.0) {
                out[o++] = 0x0F;
                out[o++] = (uint8_t)(int)dv;
            } else if (!has_dot && !has_exp && (sfx == '\0' || sfx == '%') &&
                       dv >= -32768.0 && dv <= 32767.0) {
                int16_t iv = (int16_t)dv;
                out[o++] = 0x1C;
                out[o++] = (uint8_t)((uint16_t)iv & 0xFFu);
                out[o++] = (uint8_t)(((uint16_t)iv >> 8) & 0xFFu);
            } else if (sfx == '#' || is_dbl || (!has_exp && digits > 7)) {
                out[o++] = 0x1F;
                double_to_mbf64(dv, out + o);
                o += 8;
            } else {
                out[o++] = 0x1D;
                double_to_mbf32(dv, out + o);
                o += 4;
            }
            i = p;
            continue;
        }

        uint8_t pfx = 0, code = 0;
        size_t kw_len = 0;
        if (match_ms_keyword_at(src, len, i, &pfx, &code, &kw_len)) {
            if (pfx == 0x00 && code == 0xA1) {
                /* ELSE en formato MS va precedido por 0x3A (:) */
                out[o++] = 0x3A;
            }
            if (pfx != 0x00) {
                out[o++] = pfx;
            }
            out[o++] = code;
            if (pfx == 0x00 && code == 0x8F) {
                in_rem = true;
            }
            expect_line_ref = (pfx == 0x00 &&
                (code == 0x89 || code == 0x8D || code == 0xCD || code == 0xA1 ||
                 code == 0x8C || code == 0xA8 || code == 0x8A || code == 0x93 || code == 0xA9));
            i += kw_len;
            continue;
        }

        if (c == ':' || c == '\n') expect_line_ref = false;
        out[o++] = isalpha((unsigned char)c) ? (uint8_t)toupper((unsigned char)c) : (uint8_t)c;
        i++;
    }
    return o;
}

static void append_str(char *dst, size_t *pos, size_t cap, const char *s) {
    while (*s && *pos + 1 < cap) {
        dst[(*pos)++] = *s++;
    }
    dst[*pos] = '\0';
}

static void detokenize_line_ms(const uint8_t *buf, size_t len, char *out, size_t cap) {
    size_t i = 0;
    size_t o = 0;
    bool in_quote = false;
    bool in_rem = false;
    out[0] = '\0';

    while (i < len && o + 2 < cap) {
        uint8_t b = buf[i];

        if (in_rem) {
            out[o++] = (char)b;
            i++;
            continue;
        }
        if (in_quote) {
            out[o++] = (char)b;
            if (b == '"') in_quote = false;
            i++;
            continue;
        }
        if (b == '"') {
            in_quote = true;
            out[o++] = '"';
            i++;
            continue;
        }

        /* Secuencias especiales :REM' y :ELSE */
        if (b == 0x3A && i + 2 < len && buf[i + 1] == 0x8F && buf[i + 2] == 0xD9) {
            out[o++] = '\'';
            in_rem = true;
            i += 3;
            continue;
        }
        if (b == 0x3A && i + 1 < len && buf[i + 1] == 0xA1) {
            append_str(out, &o, cap, "ELSE");
            i += 2;
            continue;
        }

        if (b == 0x0B && i + 2 < len) {
            uint16_t v = (uint16_t)buf[i + 1] | ((uint16_t)buf[i + 2] << 8);
            char tmp[16];
            snprintf(tmp, sizeof(tmp), "&O%o", (unsigned)v);
            append_str(out, &o, cap, tmp);
            i += 3;
            continue;
        }
        if (b == 0x0C && i + 2 < len) {
            uint16_t v = (uint16_t)buf[i + 1] | ((uint16_t)buf[i + 2] << 8);
            char tmp[16];
            snprintf(tmp, sizeof(tmp), "&H%X", (unsigned)v);
            append_str(out, &o, cap, tmp);
            i += 3;
            continue;
        }
        if ((b == 0x0D || b == 0x0E) && i + 2 < len) {
            uint16_t v = (uint16_t)buf[i + 1] | ((uint16_t)buf[i + 2] << 8);
            char tmp[16];
            snprintf(tmp, sizeof(tmp), "%u", (unsigned)v);
            append_str(out, &o, cap, tmp);
            i += 3;
            continue;
        }
        if (b == 0x0F && i + 1 < len) {
            char tmp[16];
            snprintf(tmp, sizeof(tmp), "%u", (unsigned)buf[i + 1]);
            append_str(out, &o, cap, tmp);
            i += 2;
            continue;
        }
        if (b >= 0x11 && b <= 0x1A) {
            out[o++] = (char)('0' + (b - 0x11));
            i++;
            continue;
        }
        if (b == 0x1C && i + 2 < len) {
            int16_t iv = (int16_t)((uint16_t)buf[i + 1] | ((uint16_t)buf[i + 2] << 8));
            char tmp[16];
            snprintf(tmp, sizeof(tmp), "%d", (int)iv);
            append_str(out, &o, cap, tmp);
            i += 3;
            continue;
        }
        if (b == 0x1D && i + 4 < len) {
            double dv = mbf32_to_double(buf + i + 1);
            char tmp[32];
            snprintf(tmp, sizeof(tmp), "%.7G", dv);
            append_str(out, &o, cap, tmp);
            i += 5;
            continue;
        }
        if (b == 0x1F && i + 8 < len) {
            double dv = mbf64_to_double(buf + i + 1);
            char tmp[48];
            snprintf(tmp, sizeof(tmp), "%.15G", dv);
            append_str(out, &o, cap, tmp);
            i += 9;
            continue;
        }

        if ((b == 0xFD || b == 0xFE || b == 0xFF) && i + 1 < len) {
            const char *kw = lookup_ms_keyword(b, buf[i + 1]);
            if (kw) {
                append_str(out, &o, cap, kw);
                i += 2;
                continue;
            }
        }
        if (b >= 0x81) {
            const char *kw = lookup_ms_keyword(0x00, b);
            if (kw) {
                append_str(out, &o, cap, kw);
                if (b == 0x8F) in_rem = true;
                i++;
                continue;
            }
        }

        out[o++] = (char)b;
        i++;
    }
    out[o] = '\0';
}

/* =========================================================================
 * LOAD / SAVE / MERGE (.BAS ASCII Y BINARIO 0xFF)
 * ========================================================================= */
static FILE *open_bas_resolve(const char *filename, char *resolved_out, size_t cap) {
    FILE *fp = fopen(filename, "rb");
    if (fp) {
        snprintf(resolved_out, cap, "%s", filename);
        return fp;
    }
    if (!strchr(filename, '.')) {
        snprintf(resolved_out, cap, "%.*s.BAS", (int)(cap - 5), filename);
        fp = fopen(resolved_out, "rb");
        if (fp) return fp;

        snprintf(resolved_out, cap, "%.*s.bas", (int)(cap - 5), filename);
        fp = fopen(resolved_out, "rb");
        if (fp) return fp;
    }
    return NULL;
}

bool files_load_program(const char *filename, bool merge_mode) {
    if (!filename || filename[0] == '\0') {
        gw_raise_error(GW_ERR_BAD_FILE_NAME);
        return false;
    }

    char resolved[256];
    FILE *fp = open_bas_resolve(filename, resolved, sizeof(resolved));
    if (!fp) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }

    int first = fgetc(fp);
    if (first == EOF) {
        fclose(fp);
        if (!merge_mode) gw_new_program();
        return true;
    }

    if (first == GW_BIN_MAGIC_UNPROT || first == GW_BIN_MAGIC_PROT) {
        if (merge_mode) {
            fclose(fp);
            gw_raise_error(GW_ERR_BAD_FILE_MODE);
            return false;
        }
        gw_new_program();
        while (1) {
            uint8_t hdr[4];
            if (fread(hdr, 1, 2, fp) != 2) break;
            uint16_t next_ptr = (uint16_t)hdr[0] | ((uint16_t)hdr[1] << 8);
            if (next_ptr == 0) break;
            if (fread(hdr + 2, 1, 2, fp) != 2) break;
            uint16_t line_num = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);

            uint8_t raw[1024];
            size_t rlen = 0;
            int ch;
            bool in_q = false;
            bool in_rem = false;
            while ((ch = fgetc(fp)) != EOF && ch != 0) {
                uint8_t b = (uint8_t)ch;
                if (rlen + 1 < sizeof(raw)) {
                    raw[rlen++] = b;
                }
                if (in_rem) continue;
                if (in_q) {
                    if (b == '"') in_q = false;
                    continue;
                }
                if (b == '"') {
                    in_q = true;
                } else if (b == 0x8F) {
                    in_rem = true;
                } else {
                    int extra = 0;
                    if (b == 0x0B || b == 0x0C || b == 0x0D || b == 0x0E || b == 0x1C) extra = 2;
                    else if (b == 0x0F || b == 0xFD || b == 0xFE || b == 0xFF) extra = 1;
                    else if (b == 0x1D) extra = 4;
                    else if (b == 0x1F) extra = 8;
                    for (int k = 0; k < extra; k++) {
                        int nb = fgetc(fp);
                        if (nb == EOF) { ch = EOF; break; }
                        if (rlen + 1 < sizeof(raw)) {
                            raw[rlen++] = (uint8_t)nb;
                        }
                    }
                    if (ch == EOF) break;
                }
            }
            char text[1024];
            detokenize_line_ms(raw, rlen, text, sizeof(text));
            gw_insert_line(line_num, text);
            if (ch == EOF) break;
        }
        fclose(fp);
        snprintf(g_gw.current_file, sizeof(g_gw.current_file), "%s", resolved);
        return true;
    }

    /* Archivo ASCII plano */
    ungetc(first, fp);
    if (!merge_mode) {
        gw_new_program();
    }

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) {
            line[--l] = '\0';
        }
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0') continue;

        if (isdigit((unsigned char)*p)) {
            char *ep = NULL;
            unsigned long ln = strtoul(p, &ep, 10);
            if (ln <= GW_MAX_LINE_NUM && ep) {
                if (*ep == ' ') ep++;
                gw_insert_line((uint16_t)ln, ep);
            }
        }
    }
    fclose(fp);
    snprintf(g_gw.current_file, sizeof(g_gw.current_file), "%s", resolved);
    return true;
}

bool files_save_program(const char *filename, bool ascii_mode) {
    if (!filename || filename[0] == '\0') {
        gw_raise_error(GW_ERR_BAD_FILE_NAME);
        return false;
    }

    char out_name[256];
    if (!strchr(filename, '.')) {
        snprintf(out_name, sizeof(out_name), "%.*s.BAS", (int)(sizeof(out_name) - 5), filename);
    } else {
        snprintf(out_name, sizeof(out_name), "%s", filename);
    }

    FILE *fp = fopen(out_name, ascii_mode ? "w" : "wb");
    if (!fp) {
        gw_raise_error(GW_ERR_BAD_FILE_NAME);
        return false;
    }

    if (ascii_mode) {
        for (size_t i = 0; i < g_gw.line_count; i++) {
            fprintf(fp, "%u %s\n", (unsigned)g_gw.lines[i].line_num, g_gw.lines[i].text);
        }
    } else {
        fputc(GW_BIN_MAGIC_UNPROT, fp);
        uint16_t base_addr = 0x1000;
        for (size_t i = 0; i < g_gw.line_count; i++) {
            uint8_t tok[1024];
            size_t tlen = tokenize_line_ms(g_gw.lines[i].text, g_gw.lines[i].len, tok, sizeof(tok));
            uint16_t next_addr = (uint16_t)(base_addr + 5 + tlen);
            base_addr = next_addr;

            uint8_t hdr[4];
            hdr[0] = (uint8_t)(next_addr & 0xFFu);
            hdr[1] = (uint8_t)((next_addr >> 8) & 0xFFu);
            hdr[2] = (uint8_t)(g_gw.lines[i].line_num & 0xFFu);
            hdr[3] = (uint8_t)((g_gw.lines[i].line_num >> 8) & 0xFFu);
            fwrite(hdr, 1, 4, fp);
            if (tlen > 0) fwrite(tok, 1, tlen, fp);
            fputc(0x00, fp);
        }
        fputc(0x00, fp);
        fputc(0x00, fp);
    }

    fclose(fp);
    snprintf(g_gw.current_file, sizeof(g_gw.current_file), "%s", out_name);
    return true;
}

/* =========================================================================
 * COMANDOS FILES / KILL / NAME
 * ========================================================================= */
#ifdef _WIN32
static bool win_glob_match(const char *pat, const char *str) {
    const char *star = NULL;
    const char *ss = str;
    while (*str) {
        char p = (char)toupper((unsigned char)*pat);
        char s = (char)toupper((unsigned char)*str);
        if (p == '?' || (p != '\0' && p == s)) {
            pat++;
            str++;
        } else if (p == '*') {
            star = pat++;
            ss = str;
        } else if (star) {
            pat = star + 1;
            str = ++ss;
        } else {
            return false;
        }
    }
    while (*pat == '*') pat++;
    return *pat == '\0';
}
#endif

bool files_list_dir(const char *pattern) {
    const char *pat = (pattern && pattern[0] != '\0') ? pattern : "*";
#ifdef _WIN32
    char cwd[512];
    if (GetCurrentDirectoryA((DWORD)sizeof(cwd), cwd) > 0) {
        screen_printf("%s\n", cwd);
    }

    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA("*", &fd);
    if (hFind == INVALID_HANDLE_VALUE) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }

    int col = 0;
    int count = 0;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) {
            continue;
        }
        if (!win_glob_match(pat, fd.cFileName)) {
            continue;
        }
        bool is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        char entry[32];
        if (is_dir) {
            snprintf(entry, sizeof(entry), "%-13.13s<DIR>", fd.cFileName);
        } else {
            snprintf(entry, sizeof(entry), "%-18.18s", fd.cFileName);
        }
        screen_printf("%-19s", entry);
        col++;
        count++;
        if (col == 4) {
            screen_newline();
            col = 0;
        }
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);

    if (col > 0) screen_newline();
    if (count == 0) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }
    return true;
#else
    DIR *dir = opendir(".");
    if (!dir) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }

    char cwd[512];
    if (getcwd(cwd, sizeof(cwd))) {
        screen_printf("%s\n", cwd);
    }

    char pat_up[256];
    size_t pi = 0;
    for (; pat[pi] && pi + 1 < sizeof(pat_up); pi++) {
        pat_up[pi] = (char)toupper((unsigned char)pat[pi]);
    }
    pat_up[pi] = '\0';

    int col = 0;
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        char name_up[256];
        size_t ni = 0;
        for (; ent->d_name[ni] && ni + 1 < sizeof(name_up); ni++) {
            name_up[ni] = (char)toupper((unsigned char)ent->d_name[ni]);
        }
        name_up[ni] = '\0';
        if (fnmatch(pat_up, name_up, 0) != 0) {
            continue;
        }
        struct stat st;
        bool is_dir = false;
        if (stat(ent->d_name, &st) == 0 && S_ISDIR(st.st_mode)) {
            is_dir = true;
        }
        char entry[32];
        if (is_dir) {
            snprintf(entry, sizeof(entry), "%-13.13s<DIR>", ent->d_name);
        } else {
            snprintf(entry, sizeof(entry), "%-18.18s", ent->d_name);
        }
        screen_printf("%-19s", entry);
        col++;
        count++;
        if (col == 4) {
            screen_newline();
            col = 0;
        }
    }
    closedir(dir);

    if (col > 0) screen_newline();
    if (count == 0) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }
    return true;
#endif
}

bool files_kill(const char *filename) {
    if (!filename || filename[0] == '\0') {
        gw_raise_error(GW_ERR_BAD_FILE_NAME);
        return false;
    }
    if (unlink(filename) != 0) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }
    return true;
}

bool files_rename(const char *old_name, const char *new_name) {
    if (!old_name || !new_name || old_name[0] == '\0' || new_name[0] == '\0') {
        gw_raise_error(GW_ERR_BAD_FILE_NAME);
        return false;
    }
#ifdef _WIN32
    if (GetFileAttributesA(new_name) != INVALID_FILE_ATTRIBUTES) {
        gw_raise_error(GW_ERR_FILE_EXISTS);
        return false;
    }
#else
    struct stat st;
    if (stat(new_name, &st) == 0) {
        gw_raise_error(GW_ERR_FILE_EXISTS);
        return false;
    }
#endif
    if (rename(old_name, new_name) != 0) {
        gw_raise_error(GW_ERR_FILE_NOT_FOUND);
        return false;
    }
    return true;
}

/* =========================================================================
 * I/O SECUENCIAL (#1..#15): OPEN / CLOSE / PRINT# / INPUT# / LINE INPUT# / EOF
 * ========================================================================= */
bool files_open(int file_num, GWFileMode mode, const char *filename) {
    if (file_num < 1 || file_num > GW_MAX_FILES || !filename || filename[0] == '\0') {
        gw_raise_error(GW_ERR_BAD_FILE_NUM);
        return false;
    }
    if (g_gw.files[file_num].is_open) {
        gw_raise_error(GW_ERR_FILE_ALREADY_OPEN);
        return false;
    }

    const char *fmode = "r";
    if (mode == FMODE_OUTPUT) fmode = "w";
    else if (mode == FMODE_APPEND) fmode = "a";

    FILE *fp = fopen(filename, fmode);
    if (!fp) {
        gw_raise_error(mode == FMODE_INPUT ? GW_ERR_FILE_NOT_FOUND : GW_ERR_BAD_FILE_NAME);
        return false;
    }

    g_gw.files[file_num].is_open = true;
    g_gw.files[file_num].mode = mode;
    g_gw.files[file_num].fp = fp;
    snprintf(g_gw.files[file_num].filename, sizeof(g_gw.files[file_num].filename), "%s", filename);
    return true;
}

bool files_close(int file_num) {
    if (file_num < 1 || file_num > GW_MAX_FILES) {
        gw_raise_error(GW_ERR_BAD_FILE_NUM);
        return false;
    }
    if (g_gw.files[file_num].is_open) {
        if (g_gw.files[file_num].fp) {
            fclose(g_gw.files[file_num].fp);
        }
        g_gw.files[file_num].fp = NULL;
        g_gw.files[file_num].is_open = false;
        g_gw.files[file_num].mode = FMODE_NONE;
        g_gw.files[file_num].filename[0] = '\0';
    }
    return true;
}

void files_close_all(void) {
    for (int i = 1; i <= GW_MAX_FILES; i++) {
        files_close(i);
    }
}

bool files_print(int file_num, const char *text) {
    if (file_num < 1 || file_num > GW_MAX_FILES || !g_gw.files[file_num].is_open) {
        gw_raise_error(GW_ERR_BAD_FILE_NUM);
        return false;
    }
    if (g_gw.files[file_num].mode == FMODE_INPUT) {
        gw_raise_error(GW_ERR_BAD_FILE_MODE);
        return false;
    }
    fputs(text, g_gw.files[file_num].fp);
    fflush(g_gw.files[file_num].fp);
    return true;
}

bool files_input_line(int file_num, char *buf, size_t cap) {
    if (file_num < 1 || file_num > GW_MAX_FILES || !g_gw.files[file_num].is_open) {
        gw_raise_error(GW_ERR_BAD_FILE_NUM);
        return false;
    }
    if (g_gw.files[file_num].mode != FMODE_INPUT) {
        gw_raise_error(GW_ERR_BAD_FILE_MODE);
        return false;
    }
    if (!fgets(buf, (int)cap, g_gw.files[file_num].fp)) {
        gw_raise_error(GW_ERR_INPUT_PAST_END);
        return false;
    }
    size_t l = strlen(buf);
    while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) {
        buf[--l] = '\0';
    }
    return true;
}

bool files_input_token(int file_num, char *buf, size_t cap, bool is_string) {
    if (file_num < 1 || file_num > GW_MAX_FILES || !g_gw.files[file_num].is_open) {
        gw_raise_error(GW_ERR_BAD_FILE_NUM);
        return false;
    }
    if (g_gw.files[file_num].mode != FMODE_INPUT) {
        gw_raise_error(GW_ERR_BAD_FILE_MODE);
        return false;
    }

    FILE *fp = g_gw.files[file_num].fp;
    int c;
    do {
        c = fgetc(fp);
    } while (c == ' ' || c == '\t' || c == '\r' || c == '\n');

    if (c == EOF) {
        gw_raise_error(GW_ERR_INPUT_PAST_END);
        return false;
    }

    size_t o = 0;
    if (c == '"') {
        while ((c = fgetc(fp)) != EOF && c != '"') {
            if (o + 1 < cap) buf[o++] = (char)c;
        }
        while ((c = fgetc(fp)) != EOF && (c == ' ' || c == '\t')) {}
        if (c == '\r') {
            int nextc = fgetc(fp);
            if (nextc != '\n' && nextc != EOF) ungetc(nextc, fp);
        } else if (c != EOF && c != ',' && c != '\n') {
            ungetc(c, fp);
        }
    } else {
        while (c != EOF && c != ',' && c != '\n' && c != '\r') {
            if (!is_string && (c == ' ' || c == '\t')) break;
            if (o + 1 < cap) buf[o++] = (char)c;
            c = fgetc(fp);
        }
        if (c == ' ' || c == '\t') {
            while ((c = fgetc(fp)) != EOF && (c == ' ' || c == '\t')) {}
            if (c == '\r') {
                int nextc = fgetc(fp);
                if (nextc != '\n' && nextc != EOF) ungetc(nextc, fp);
            } else if (c != EOF && c != ',' && c != '\n') {
                ungetc(c, fp);
            }
        } else if (c == '\r') {
            int nextc = fgetc(fp);
            if (nextc != '\n' && nextc != EOF) ungetc(nextc, fp);
        }
        while (o > 0 && (buf[o - 1] == ' ' || buf[o - 1] == '\t')) o--;
    }
    buf[o] = '\0';
    return true;
}

int files_eof(int file_num) {
    if (file_num < 1 || file_num > GW_MAX_FILES || !g_gw.files[file_num].is_open) {
        gw_raise_error(GW_ERR_BAD_FILE_NUM);
        return -1;
    }
    FILE *fp = g_gw.files[file_num].fp;
    int c = fgetc(fp);
    if (c == EOF) return 1;
    ungetc(c, fp);
    return 0;
}
