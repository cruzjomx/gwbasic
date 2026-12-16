#include "basic.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    GWTokenType type;
} GWKeywordEntry;

static const GWKeywordEntry s_keywords[] = {
    { "ABS",       TOK_ABS },
    { "AND",       TOK_AND },
    { "APPEND",    TOK_APPEND },
    { "AS",        TOK_AS },
    { "ASC",       TOK_ASC },
    { "ATN",       TOK_ATN },
    { "AUTO",      TOK_AUTO },
    { "BASE",      TOK_BASE },
    { "BEEP",      TOK_BEEP },
    { "CDBL",      TOK_CDBL },
    { "CHDIR",     TOK_CHDIR },
    { "CHR$",      TOK_CHR_S },
    { "CINT",      TOK_CINT },
    { "CIRCLE",    TOK_CIRCLE },
    { "CLEAR",     TOK_CLEAR },
    { "CLOSE",     TOK_CLOSE },
    { "CLS",       TOK_CLS },
    { "COLOR",     TOK_COLOR },
    { "CONT",      TOK_CONT },
    { "COS",       TOK_COS },
    { "CSNG",      TOK_CSNG },
    { "CSRLIN",    TOK_CSRLIN },
    { "DATA",      TOK_DATA },
    { "DATE$",     TOK_DATE_S },
    { "DEF",       TOK_DEF },
    { "DEFDBL",    TOK_DEFDBL },
    { "DEFINT",    TOK_DEFINT },
    { "DEFSNG",    TOK_DEFSNG },
    { "DEFSTR",    TOK_DEFSTR },
    { "DELETE",    TOK_DELETE },
    { "DIM",       TOK_DIM },
    { "DRAW",      TOK_DRAW },
    { "EDIT",      TOK_EDIT },
    { "ELSE",      TOK_ELSE },
    { "END",       TOK_END },
    { "EOF",       TOK_EOF_FN },
    { "EQV",       TOK_EQV },
    { "ERASE",     TOK_ERASE },
    { "ERL",       TOK_ERL },
    { "ERR",       TOK_ERR },
    { "ERROR",     TOK_ERROR },
    { "EXP",       TOK_EXP },
    { "FILES",     TOK_FILES },
    { "FIX",       TOK_FIX },
    { "FN",        TOK_FN },
    { "FOR",       TOK_FOR },
    { "FRE",       TOK_FRE },
    { "GOSUB",     TOK_GOSUB },
    { "GOTO",      TOK_GOTO },
    { "HELP",      TOK_HELP },
    { "HEX$",      TOK_HEX_S },
    { "IF",        TOK_IF },
    { "IMP",       TOK_IMP },
    { "INKEY$",    TOK_INKEY_S },
    { "INPUT",     TOK_INPUT },
    { "INPUT$",    TOK_INPUT_S },
    { "INSTR",     TOK_INSTR },
    { "INT",       TOK_INT },
    { "KEY",       TOK_KEY },
    { "KILL",      TOK_KILL },
    { "LEFT$",     TOK_LEFT_S },
    { "LEN",       TOK_LEN },
    { "LET",       TOK_LET },
    { "LINE",      TOK_LINE },
    { "LIST",      TOK_LIST },
    { "LOAD",      TOK_LOAD },
    { "LOCATE",    TOK_LOCATE },
    { "LOG",       TOK_LOG },
    { "MERGE",     TOK_MERGE },
    { "MID$",      TOK_MID_S },
    { "MKDIR",     TOK_MKDIR },
    { "MOD",       TOK_MOD },
    { "NAME",      TOK_NAME },
    { "NEW",       TOK_NEW },
    { "NEXT",      TOK_NEXT },
    { "NOT",       TOK_NOT },
    { "OCT$",      TOK_OCT_S },
    { "OFF",       TOK_OFF },
    { "ON",        TOK_ON },
    { "OPEN",      TOK_OPEN },
    { "OPTION",    TOK_OPTION },
    { "OR",        TOK_OR },
    { "OUTPUT",    TOK_OUTPUT },
    { "PAINT",     TOK_PAINT },
    { "PEEK",      TOK_PEEK },
    { "PLAY",      TOK_PLAY },
    { "POINT",     TOK_POINT },
    { "POKE",      TOK_POKE },
    { "POS",       TOK_POS },
    { "PRESET",    TOK_PRESET },
    { "PRINT",     TOK_PRINT },
    { "PSET",      TOK_PSET },
    { "RANDOMIZE", TOK_RANDOMIZE },
    { "READ",      TOK_READ },
    { "REM",       TOK_REM },
    { "RENUM",     TOK_RENUM },
    { "RESTORE",   TOK_RESTORE },
    { "RESUME",    TOK_RESUME },
    { "RETURN",    TOK_RETURN },
    { "RIGHT$",    TOK_RIGHT_S },
    { "RMDIR",     TOK_RMDIR },
    { "RND",       TOK_RND },
    { "RUN",       TOK_RUN },
    { "SAVE",      TOK_SAVE },
    { "SCREEN",    TOK_SCREEN },
    { "SGN",       TOK_SGN },
    { "SIN",       TOK_SIN },
    { "SOUND",     TOK_SOUND },
    { "SPACE$",    TOK_SPACE_S },
    { "SQR",       TOK_SQR },
    { "STEP",      TOK_STEP },
    { "STOP",      TOK_STOP },
    { "STR$",      TOK_STR_S },
    { "STRING$",   TOK_STRING_S },
    { "SWAP",      TOK_SWAP },
    { "SYSTEM",    TOK_SYSTEM },
    { "TAN",       TOK_TAN },
    { "THEN",      TOK_THEN },
    { "TIME$",     TOK_TIME_S },
    { "TIMER",     TOK_TIMER },
    { "TO",        TOK_TO },
    { "TROFF",     TOK_TROFF },
    { "TRON",      TOK_TRON },
    { "UCASE$",    TOK_UCASE_S },
    { "USING",     TOK_USING },
    { "VAL",       TOK_VAL },
    { "WEND",      TOK_WEND },
    { "WHILE",     TOK_WHILE },
    { "WIDTH",     TOK_WIDTH },
    { "WRITE",     TOK_WRITE },
    { "XOR",       TOK_XOR }
};

static GWTokenType lookup_keyword(const char *upper_word) {
    size_t lo = 0;
    size_t hi = sizeof(s_keywords) / sizeof(s_keywords[0]);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(upper_word, s_keywords[mid].name);
        if (cmp == 0) {
            return s_keywords[mid].type;
        }
        if (cmp < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return TOK_IDENT;
}

GWValType lexer_suffix_to_type(char c, GWValType fallback) {
    switch (c) {
        case '%': return TYPE_INT;
        case '!': return TYPE_SINGLE;
        case '#': return TYPE_DOUBLE;
        case '$': return TYPE_STRING;
        default:  return fallback;
    }
}

static bool is_type_suffix(char c) {
    return c == '%' || c == '!' || c == '#' || c == '$';
}

static bool is_ident_char(char c) {
    unsigned char uc = (unsigned char)c;
    return isalnum(uc) || c == '.';
}

static void skip_ws(GWLexer *lx) {
    while (lx->pos < lx->len) {
        char c = lx->src[lx->pos];
        if (c == ' ' || c == '\t') {
            lx->pos++;
        } else {
            break;
        }
    }
}

static void scan_string(GWLexer *lx, GWToken *tok) {
    lx->pos++; /* saltar comilla inicial */
    size_t out = 0;
    while (lx->pos < lx->len && lx->src[lx->pos] != '\r' && lx->src[lx->pos] != '\n') {
        char c = lx->src[lx->pos++];
        if (c == '"') {
            break;
        }
        if (out < GW_MAX_STR_LEN) {
            tok->text[out++] = c;
        }
    }
    tok->text[out] = '\0';
    tok->text_len = (uint16_t)out;
    tok->type = TOK_STRING;
}

static void scan_hex_or_oct(GWLexer *lx, GWToken *tok) {
    lx->pos++; /* saltar '&' */
    bool is_hex = false;
    if (lx->pos < lx->len && (lx->src[lx->pos] == 'H' || lx->src[lx->pos] == 'h')) {
        is_hex = true;
        lx->pos++;
    } else if (lx->pos < lx->len && (lx->src[lx->pos] == 'O' || lx->src[lx->pos] == 'o')) {
        lx->pos++;
    }

    uint32_t val = 0;
    int digits = 0;
    while (lx->pos < lx->len) {
        char c = lx->src[lx->pos];
        if (is_hex && isxdigit((unsigned char)c)) {
            int d = isdigit((unsigned char)c) ? (c - '0') : (toupper((unsigned char)c) - 'A' + 10);
            val = (val << 4) | (uint32_t)d;
            lx->pos++;
            digits++;
        } else if (!is_hex && c >= '0' && c <= '7') {
            val = (val << 3) | (uint32_t)(c - '0');
            lx->pos++;
            digits++;
        } else {
            break;
        }
    }

    if (digits == 0) {
        tok->type = TOK_NUMBER;
        tok->num_type = TYPE_INT;
        tok->int_val = 0;
        tok->num_val = 0.0;
        return;
    }

    /* En GW-BASIC &H8000..&HFFFF se interpretan como entero de 16 bits con signo */
    if (val <= 0xFFFFu) {
        int16_t s16 = (int16_t)(uint16_t)val;
        tok->type = TOK_NUMBER;
        tok->num_type = TYPE_INT;
        tok->int_val = (int32_t)s16;
        tok->num_val = (double)s16;
    } else {
        tok->type = TOK_NUMBER;
        tok->num_type = TYPE_SINGLE;
        tok->int_val = (int32_t)val;
        tok->num_val = (double)val;
    }
}

static bool has_valid_exponent(const char *s, size_t pos, size_t len) {
    if (pos >= len) return false;
    char e = s[pos];
    if (e != 'E' && e != 'e' && e != 'D' && e != 'd') {
        return false;
    }
    size_t p = pos + 1;
    if (p < len && (s[p] == '+' || s[p] == '-')) {
        p++;
    }
    return (p < len && isdigit((unsigned char)s[p]));
}

static void scan_number(GWLexer *lx, GWToken *tok) {
    char buf[128];
    size_t out = 0;
    bool has_dot = false;
    bool has_exp = false;
    bool is_double_exp = false;
    int sig_digits = 0;

    while (lx->pos < lx->len && out < sizeof(buf) - 1) {
        char c = lx->src[lx->pos];
        if (isdigit((unsigned char)c)) {
            buf[out++] = c;
            sig_digits++;
            lx->pos++;
        } else if (c == '.' && !has_dot && !has_exp) {
            has_dot = true;
            buf[out++] = c;
            lx->pos++;
        } else if (!has_exp && has_valid_exponent(lx->src, lx->pos, lx->len)) {
            has_exp = true;
            if (lx->src[lx->pos] == 'D' || lx->src[lx->pos] == 'd') {
                is_double_exp = true;
            }
            buf[out++] = 'e';
            lx->pos++;
            if (lx->pos < lx->len && (lx->src[lx->pos] == '+' || lx->src[lx->pos] == '-')) {
                if (out < sizeof(buf) - 1) {
                    buf[out++] = lx->src[lx->pos++];
                }
            }
        } else {
            break;
        }
    }
    buf[out] = '\0';

    char suffix = '\0';
    if (lx->pos < lx->len) {
        char nc = lx->src[lx->pos];
        if (nc == '%' || nc == '!' || nc == '#') {
            suffix = nc;
            lx->pos++;
        }
    }

    double val = strtod(buf, NULL);
    tok->type = TOK_NUMBER;
    tok->num_val = val;

    if (suffix == '%') {
        tok->num_type = TYPE_INT;
        tok->int_val = (int32_t)val;
    } else if (suffix == '!') {
        tok->num_type = TYPE_SINGLE;
        tok->num_val = (double)(float)val;
        tok->int_val = (int32_t)val;
    } else if (suffix == '#' || is_double_exp || (!has_exp && sig_digits > 7)) {
        tok->num_type = TYPE_DOUBLE;
        tok->int_val = (int32_t)val;
    } else if (!has_dot && !has_exp && val >= -32768.0 && val <= 32767.0) {
        tok->num_type = TYPE_INT;
        tok->int_val = (int32_t)val;
    } else {
        tok->num_type = TYPE_SINGLE;
        tok->num_val = (double)(float)val;
        tok->int_val = (int32_t)val;
    }
}

static void scan_word(GWLexer *lx, GWToken *tok) {
    /* Caso especial GW-BASIC: FN seguido inmediatamente de letra (ej. FNA) */
    if (lx->pos + 2 < lx->len &&
        toupper((unsigned char)lx->src[lx->pos]) == 'F' &&
        toupper((unsigned char)lx->src[lx->pos + 1]) == 'N' &&
        isalpha((unsigned char)lx->src[lx->pos + 2])) {
        lx->pos += 2;
        tok->type = TOK_FN;
        strcpy(tok->text, "FN");
        tok->text_len = 2;
        return;
    }

    char raw[GW_MAX_IDENT_LEN + 8];
    size_t raw_len = 0;
    size_t save_pos = lx->pos;

    while (lx->pos < lx->len && is_ident_char(lx->src[lx->pos])) {
        char up = (char)toupper((unsigned char)lx->src[lx->pos]);
        if (raw_len < GW_MAX_IDENT_LEN) {
            raw[raw_len++] = up;
        }
        lx->pos++;
    }
    raw[raw_len] = '\0';

    /* Caso especial TAB( y SPC( */
    if (strcmp(raw, "TAB") == 0 || strcmp(raw, "SPC") == 0) {
        size_t p = lx->pos;
        while (p < lx->len && (lx->src[p] == ' ' || lx->src[p] == '\t')) {
            p++;
        }
        if (p < lx->len && lx->src[p] == '(') {
            tok->type = (raw[0] == 'T') ? TOK_TAB : TOK_SPC;
            strcpy(tok->text, raw);
            tok->text_len = (uint16_t)raw_len;
            return;
        }
    }

    /* Caso especial GO TO y GO SUB con espacio */
    if (strcmp(raw, "GO") == 0) {
        size_t p = lx->pos;
        while (p < lx->len && (lx->src[p] == ' ' || lx->src[p] == '\t')) {
            p++;
        }
        if (p + 2 <= lx->len &&
            toupper((unsigned char)lx->src[p]) == 'T' &&
            toupper((unsigned char)lx->src[p + 1]) == 'O' &&
            (p + 2 >= lx->len || !is_ident_char(lx->src[p + 2]))) {
            lx->pos = p + 2;
            tok->type = TOK_GOTO;
            strcpy(tok->text, "GOTO");
            tok->text_len = 4;
            return;
        }
        if (p + 3 <= lx->len &&
            toupper((unsigned char)lx->src[p]) == 'S' &&
            toupper((unsigned char)lx->src[p + 1]) == 'U' &&
            toupper((unsigned char)lx->src[p + 2]) == 'B' &&
            (p + 3 >= lx->len || !is_ident_char(lx->src[p + 3]))) {
            lx->pos = p + 3;
            tok->type = TOK_GOSUB;
            strcpy(tok->text, "GOSUB");
            tok->text_len = 5;
            return;
        }
    }

    /* Verificar palabra reservada con sufijo '$' (ej. LEFT$, MID$, INPUT$) */
    if (lx->pos < lx->len && lx->src[lx->pos] == '$') {
        char with_dollar[sizeof(raw) + 2];
        snprintf(with_dollar, sizeof(with_dollar), "%s$", raw);
        GWTokenType kw_dollar = lookup_keyword(with_dollar);
        if (kw_dollar != TOK_IDENT) {
            lx->pos++;
            tok->type = kw_dollar;
            snprintf(tok->text, sizeof(tok->text), "%s", with_dollar);
            tok->text_len = (uint16_t)strlen(tok->text);
            return;
        }
    }

    /* Verificar palabra reservada sin sufijo */
    GWTokenType kw = lookup_keyword(raw);
    if (kw != TOK_IDENT) {
        tok->type = kw;
        snprintf(tok->text, sizeof(tok->text), "%s", raw);
        tok->text_len = (uint16_t)strlen(tok->text);
        return;
    }

    /* Identificador de usuario: consumir sufijo de tipo opcional %, !, #, $ */
    (void)save_pos;
    if (lx->pos < lx->len && is_type_suffix(lx->src[lx->pos])) {
        if (raw_len < GW_MAX_IDENT_LEN + 1) {
            raw[raw_len++] = lx->src[lx->pos];
            raw[raw_len] = '\0';
        }
        lx->pos++;
    }

    tok->type = TOK_IDENT;
    snprintf(tok->text, sizeof(tok->text), "%s", raw);
    tok->text_len = (uint16_t)strlen(tok->text);
}

void lexer_init(GWLexer *lx, const char *src) {
    memset(lx, 0, sizeof(*lx));
    lx->src = src ? src : "";
    lx->len = strlen(lx->src);
    lx->pos = 0;
    lexer_next(lx);
}

void lexer_next(GWLexer *lx) {
    GWToken tok;
    memset(&tok, 0, sizeof(tok));

    skip_ws(lx);
    tok.pos = lx->pos;

    if (lx->pos >= lx->len) {
        tok.type = TOK_EOF;
        lx->cur = tok;
        return;
    }

    char c = lx->src[lx->pos];

    if (c == '\r' || c == '\n') {
        lx->pos++;
        tok.type = TOK_EOL;
        lx->cur = tok;
        return;
    }

    if (c == '"') {
        scan_string(lx, &tok);
        lx->cur = tok;
        return;
    }

    if (c == '&') {
        scan_hex_or_oct(lx, &tok);
        lx->cur = tok;
        return;
    }

    if (isdigit((unsigned char)c) ||
        (c == '.' && lx->pos + 1 < lx->len && isdigit((unsigned char)lx->src[lx->pos + 1]))) {
        scan_number(lx, &tok);
        lx->cur = tok;
        return;
    }

    if (isalpha((unsigned char)c)) {
        scan_word(lx, &tok);
        lx->cur = tok;
        return;
    }

    /* Operadores y delimitadores de 1 o 2 caracteres */
    lx->pos++;
    switch (c) {
        case ':': tok.type = TOK_COLON; break;
        case ';': tok.type = TOK_SEMI; break;
        case ',': tok.type = TOK_COMMA; break;
        case '(': tok.type = TOK_LPAREN; break;
        case ')': tok.type = TOK_RPAREN; break;
        case '#': tok.type = TOK_HASH; break;
        case '?': tok.type = TOK_QUESTION; break;
        case '\'': tok.type = TOK_APOSTROPHE; break;
        case '+': tok.type = TOK_PLUS; break;
        case '-': tok.type = TOK_MINUS; break;
        case '*': tok.type = TOK_MUL; break;
        case '/': tok.type = TOK_DIV; break;
        case '\\': tok.type = TOK_IDIV; break;
        case '^': tok.type = TOK_POW; break;
        case '=':
            if (lx->pos < lx->len && lx->src[lx->pos] == '<') {
                lx->pos++;
                tok.type = TOK_LE;
            } else if (lx->pos < lx->len && lx->src[lx->pos] == '>') {
                lx->pos++;
                tok.type = TOK_GE;
            } else {
                tok.type = TOK_EQ;
            }
            break;
        case '<':
            if (lx->pos < lx->len && lx->src[lx->pos] == '>') {
                lx->pos++;
                tok.type = TOK_NE;
            } else if (lx->pos < lx->len && lx->src[lx->pos] == '=') {
                lx->pos++;
                tok.type = TOK_LE;
            } else {
                tok.type = TOK_LT;
            }
            break;
        case '>':
            if (lx->pos < lx->len && lx->src[lx->pos] == '=') {
                lx->pos++;
                tok.type = TOK_GE;
            } else if (lx->pos < lx->len && lx->src[lx->pos] == '<') {
                lx->pos++;
                tok.type = TOK_NE;
            } else {
                tok.type = TOK_GT;
            }
            break;
        default:
            tok.type = TOK_EOF;
            tok.text[0] = c;
            tok.text[1] = '\0';
            tok.text_len = 1;
            break;
    }

    lx->cur = tok;
}

GWToken lexer_peek(GWLexer *lx) {
    size_t  save_pos = lx->pos;
    GWToken save_cur = lx->cur;
    lexer_next(lx);
    GWToken next_tok = lx->cur;
    lx->pos = save_pos;
    lx->cur = save_cur;
    return next_tok;
}

const char *lexer_token_name(GWTokenType t) {
    switch (t) {
        case TOK_EOF:        return "EOF";
        case TOK_EOL:        return "EOL";
        case TOK_COLON:      return ":";
        case TOK_SEMI:       return ";";
        case TOK_COMMA:      return ",";
        case TOK_LPAREN:     return "(";
        case TOK_RPAREN:     return ")";
        case TOK_HASH:       return "#";
        case TOK_QUESTION:   return "?";
        case TOK_APOSTROPHE: return "'";
        case TOK_NUMBER:     return "NUMBER";
        case TOK_STRING:     return "STRING";
        case TOK_IDENT:      return "IDENT";
        case TOK_PLUS:       return "+";
        case TOK_MINUS:      return "-";
        case TOK_MUL:        return "*";
        case TOK_DIV:        return "/";
        case TOK_IDIV:       return "\\";
        case TOK_MOD:        return "MOD";
        case TOK_POW:        return "^";
        case TOK_EQ:         return "=";
        case TOK_NE:         return "<>";
        case TOK_LT:         return "<";
        case TOK_GT:         return ">";
        case TOK_LE:         return "<=";
        case TOK_GE:         return ">=";
        case TOK_NOT:        return "NOT";
        case TOK_AND:        return "AND";
        case TOK_OR:         return "OR";
        case TOK_XOR:        return "XOR";
        case TOK_EQV:        return "EQV";
        case TOK_IMP:        return "IMP";
        default:             return "KEYWORD";
    }
}
