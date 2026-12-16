#ifndef GW_BASIC_H
#define GW_BASIC_H

#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* =========================================================================
 * CONSTANTES DEL SISTEMA GW-BASIC 3.23
 * ========================================================================= */
#ifdef _WIN32
#define GW_VERSION_BANNER  "GW-BASIC 3.23 (Windows/Win32 Clone)"
#elif defined(__APPLE__)
#define GW_VERSION_BANNER  "GW-BASIC 3.23 (macOS/POSIX Clone)"
#else
#define GW_VERSION_BANNER  "GW-BASIC 3.23 (Linux/POSIX Clone)"
#endif
#define GW_COPYRIGHT_LINE  "(C) Copyright 2026 JCV | C99 Clean-Room Implementation"
#define GW_MAX_LINE_NUM    65529
#define GW_MAX_LINE_LEN    255
#define GW_MAX_STR_LEN     255
#define GW_MAX_IDENT_LEN   40
#define GW_MAX_DIMS        8
#define GW_MAX_FOR_DEPTH   64
#define GW_MAX_GOSUB_DEPTH 256
#define GW_MAX_WHILE_DEPTH 64
#define GW_MAX_FILES       15
#define GW_MEM_SIZE        65536
#define GW_NUM_FKEYS       10
#define GW_FKEY_MAX_LEN    15

#define SCR_DEFAULT_COLS   80
#define SCR_DEFAULT_ROWS   25
#define SCR_MAX_COLS       256
#define SCR_MAX_ROWS       128
#define SCR_COLS           (g_gw.screen.cols > 0 ? g_gw.screen.cols : SCR_DEFAULT_COLS)
#define SCR_ROWS           (g_gw.screen.rows > 0 ? g_gw.screen.rows : SCR_DEFAULT_ROWS)
#define SCR_TEXT_ROWS      (SCR_ROWS - 1)
#define SCR_HIST_ROWS      4096

/* Cabeceras de archivos binarios MS GW-BASIC */
#define GW_BIN_MAGIC_UNPROT 0xFF
#define GW_BIN_MAGIC_PROT   0xFE

/* =========================================================================
 * TABLA AUTENTICA DE TOKENS BINARIOS MICROSOFT GW-BASIC 3.23 (0x81 - 0xFF)
 * Formato: X(prefix, code, keyword)
 *   prefix = 0x00 -> token de 1 byte
 *   prefix = 0xFD -> token extendido 2 bytes (0xFD, code)
 *   prefix = 0xFE -> token extendido 2 bytes (0xFE, code)
 *   prefix = 0xFF -> funcion 2 bytes (0xFF, code)
 * ========================================================================= */
#define GW_MS_TOKEN_LIST(X) \
    X(0x00, 0x81, "END") \
    X(0x00, 0x82, "FOR") \
    X(0x00, 0x83, "NEXT") \
    X(0x00, 0x84, "DATA") \
    X(0x00, 0x85, "INPUT") \
    X(0x00, 0x86, "DIM") \
    X(0x00, 0x87, "READ") \
    X(0x00, 0x88, "LET") \
    X(0x00, 0x89, "GOTO") \
    X(0x00, 0x8A, "RUN") \
    X(0x00, 0x8B, "IF") \
    X(0x00, 0x8C, "RESTORE") \
    X(0x00, 0x8D, "GOSUB") \
    X(0x00, 0x8E, "RETURN") \
    X(0x00, 0x8F, "REM") \
    X(0x00, 0x90, "STOP") \
    X(0x00, 0x91, "PRINT") \
    X(0x00, 0x92, "CLEAR") \
    X(0x00, 0x93, "LIST") \
    X(0x00, 0x94, "NEW") \
    X(0x00, 0x95, "ON") \
    X(0x00, 0x96, "WAIT") \
    X(0x00, 0x97, "DEF") \
    X(0x00, 0x98, "POKE") \
    X(0x00, 0x99, "CONT") \
    X(0x00, 0x9C, "OUT") \
    X(0x00, 0x9D, "LPRINT") \
    X(0x00, 0x9E, "LLIST") \
    X(0x00, 0xA0, "WIDTH") \
    X(0x00, 0xA1, "ELSE") \
    X(0x00, 0xA2, "TRON") \
    X(0x00, 0xA3, "TROFF") \
    X(0x00, 0xA4, "SWAP") \
    X(0x00, 0xA5, "ERASE") \
    X(0x00, 0xA6, "EDIT") \
    X(0x00, 0xA7, "ERROR") \
    X(0x00, 0xA8, "RESUME") \
    X(0x00, 0xA9, "DELETE") \
    X(0x00, 0xAA, "AUTO") \
    X(0x00, 0xAB, "RENUM") \
    X(0x00, 0xAC, "DEFSTR") \
    X(0x00, 0xAD, "DEFINT") \
    X(0x00, 0xAE, "DEFSNG") \
    X(0x00, 0xAF, "DEFDBL") \
    X(0x00, 0xB0, "LINE") \
    X(0x00, 0xB1, "WHILE") \
    X(0x00, 0xB2, "WEND") \
    X(0x00, 0xB3, "CALL") \
    X(0x00, 0xB7, "WRITE") \
    X(0x00, 0xB8, "OPTION") \
    X(0x00, 0xB9, "RANDOMIZE") \
    X(0x00, 0xBA, "OPEN") \
    X(0x00, 0xBB, "CLOSE") \
    X(0x00, 0xBC, "LOAD") \
    X(0x00, 0xBD, "MERGE") \
    X(0x00, 0xBE, "SAVE") \
    X(0x00, 0xBF, "COLOR") \
    X(0x00, 0xC0, "CLS") \
    X(0x00, 0xC1, "MOTOR") \
    X(0x00, 0xC2, "BSAVE") \
    X(0x00, 0xC3, "BLOAD") \
    X(0x00, 0xC4, "SOUND") \
    X(0x00, 0xC5, "BEEP") \
    X(0x00, 0xC6, "PSET") \
    X(0x00, 0xC7, "PRESET") \
    X(0x00, 0xC8, "SCREEN") \
    X(0x00, 0xC9, "KEY") \
    X(0x00, 0xCA, "LOCATE") \
    X(0x00, 0xCC, "TO") \
    X(0x00, 0xCD, "THEN") \
    X(0x00, 0xCE, "TAB(") \
    X(0x00, 0xCF, "STEP") \
    X(0x00, 0xD0, "USR") \
    X(0x00, 0xD1, "FN") \
    X(0x00, 0xD2, "SPC(") \
    X(0x00, 0xD3, "NOT") \
    X(0x00, 0xD4, "ERL") \
    X(0x00, 0xD5, "ERR") \
    X(0x00, 0xD6, "STRING$") \
    X(0x00, 0xD7, "USING") \
    X(0x00, 0xD8, "INSTR") \
    X(0x00, 0xD9, "'") \
    X(0x00, 0xDA, "VARPTR") \
    X(0x00, 0xDB, "CSRLIN") \
    X(0x00, 0xDC, "POINT") \
    X(0x00, 0xDD, "OFF") \
    X(0x00, 0xDE, "INKEY$") \
    X(0x00, 0xE6, ">") \
    X(0x00, 0xE7, "=") \
    X(0x00, 0xE8, "<") \
    X(0x00, 0xE9, "+") \
    X(0x00, 0xEA, "-") \
    X(0x00, 0xEB, "*") \
    X(0x00, 0xEC, "/") \
    X(0x00, 0xED, "^") \
    X(0x00, 0xEE, "AND") \
    X(0x00, 0xEF, "OR") \
    X(0x00, 0xF0, "XOR") \
    X(0x00, 0xF1, "EQV") \
    X(0x00, 0xF2, "IMP") \
    X(0x00, 0xF3, "MOD") \
    X(0x00, 0xF4, "\\") \
    /* Prefijo 0xFD */ \
    X(0xFD, 0x81, "CVI") \
    X(0xFD, 0x82, "CVS") \
    X(0xFD, 0x83, "CVD") \
    X(0xFD, 0x84, "MKI$") \
    X(0xFD, 0x85, "MKS$") \
    X(0xFD, 0x86, "MKD$") \
    X(0xFD, 0x8B, "EXTERR") \
    /* Prefijo 0xFE */ \
    X(0xFE, 0x81, "FILES") \
    X(0xFE, 0x82, "FIELD") \
    X(0xFE, 0x83, "SYSTEM") \
    X(0xFE, 0x84, "NAME") \
    X(0xFE, 0x85, "LSET") \
    X(0xFE, 0x86, "RSET") \
    X(0xFE, 0x87, "KILL") \
    X(0xFE, 0x88, "PUT") \
    X(0xFE, 0x89, "GET") \
    X(0xFE, 0x8A, "RESET") \
    X(0xFE, 0x8B, "COMMON") \
    X(0xFE, 0x8C, "CHAIN") \
    X(0xFE, 0x8D, "DATE$") \
    X(0xFE, 0x8E, "TIME$") \
    X(0xFE, 0x8F, "PAINT") \
    X(0xFE, 0x90, "COM") \
    X(0xFE, 0x91, "CIRCLE") \
    X(0xFE, 0x92, "DRAW") \
    X(0xFE, 0x93, "PLAY") \
    X(0xFE, 0x94, "TIMER") \
    X(0xFE, 0x95, "ERDEV") \
    X(0xFE, 0x96, "IOCTL") \
    X(0xFE, 0x97, "CHDIR") \
    X(0xFE, 0x98, "MKDIR") \
    X(0xFE, 0x99, "RMDIR") \
    X(0xFE, 0x9A, "SHELL") \
    X(0xFE, 0x9B, "ENVIRON") \
    X(0xFE, 0x9C, "VIEW") \
    X(0xFE, 0x9D, "WINDOW") \
    X(0xFE, 0x9E, "PMAP") \
    X(0xFE, 0x9F, "PALETTE") \
    X(0xFE, 0xA0, "LCOPY") \
    X(0xFE, 0xA1, "PCOPY") \
    X(0xFE, 0xA4, "LOCK") \
    X(0xFE, 0xA5, "UNLOCK") \
    /* Prefijo 0xFF (funciones) */ \
    X(0xFF, 0x81, "LEFT$") \
    X(0xFF, 0x82, "RIGHT$") \
    X(0xFF, 0x83, "MID$") \
    X(0xFF, 0x84, "SGN") \
    X(0xFF, 0x85, "INT") \
    X(0xFF, 0x86, "ABS") \
    X(0xFF, 0x87, "SQR") \
    X(0xFF, 0x88, "RND") \
    X(0xFF, 0x89, "SIN") \
    X(0xFF, 0x8A, "LOG") \
    X(0xFF, 0x8B, "EXP") \
    X(0xFF, 0x8C, "COS") \
    X(0xFF, 0x8D, "TAN") \
    X(0xFF, 0x8E, "ATN") \
    X(0xFF, 0x8F, "FRE") \
    X(0xFF, 0x90, "INP") \
    X(0xFF, 0x91, "POS") \
    X(0xFF, 0x92, "LEN") \
    X(0xFF, 0x93, "STR$") \
    X(0xFF, 0x94, "VAL") \
    X(0xFF, 0x95, "ASC") \
    X(0xFF, 0x96, "CHR$") \
    X(0xFF, 0x97, "PEEK") \
    X(0xFF, 0x98, "SPACE$") \
    X(0xFF, 0x99, "OCT$") \
    X(0xFF, 0x9A, "HEX$") \
    X(0xFF, 0x9B, "LPOS") \
    X(0xFF, 0x9C, "CINT") \
    X(0xFF, 0x9D, "CSNG") \
    X(0xFF, 0x9E, "CDBL") \
    X(0xFF, 0x9F, "FIX") \
    X(0xFF, 0xA0, "PEN") \
    X(0xFF, 0xA1, "STICK") \
    X(0xFF, 0xA2, "STRIG") \
    X(0xFF, 0xA3, "EOF") \
    X(0xFF, 0xA4, "LOC") \
    X(0xFF, 0xA5, "LOF") \
    X(0xFF, 0xA6, "INPUT$") \
    X(0xFF, 0xA7, "ERDEV$") \
    X(0xFF, 0xA8, "ENVIRON$") \
    X(0xFF, 0xA9, "IOCTL$") \
    X(0xFF, 0xAA, "VARPTR$")

typedef struct {
    uint8_t     prefix;   /* 0x00, 0xFD, 0xFE, 0xFF */
    uint8_t     code;     /* 0x81 - 0xFF */
    const char *keyword;  /* Palabra reservada en mayusculas */
} GWMsTokenDef;

/* =========================================================================
 * TOKENS INTERNOS DEL LEXER Y PARSER
 * ========================================================================= */
typedef enum {
    TOK_EOF = 0,
    TOK_EOL,
    TOK_COLON,        /* : */
    TOK_SEMI,         /* ; */
    TOK_COMMA,        /* , */
    TOK_LPAREN,       /* ( */
    TOK_RPAREN,       /* ) */
    TOK_HASH,         /* # */
    TOK_QUESTION,     /* ? (alias PRINT) */
    TOK_APOSTROPHE,   /* ' (alias REM) */

    /* Literales e identificadores */
    TOK_NUMBER,
    TOK_STRING,
    TOK_IDENT,

    /* Operadores aritmeticos, relacionales y logicos */
    TOK_PLUS,         /* + */
    TOK_MINUS,        /* - */
    TOK_MUL,          /* * */
    TOK_DIV,          /* / */
    TOK_IDIV,         /* \ */
    TOK_MOD,          /* MOD */
    TOK_POW,          /* ^ */
    TOK_EQ,           /* = */
    TOK_NE,           /* <> o >< */
    TOK_LT,           /* < */
    TOK_GT,           /* > */
    TOK_LE,           /* <= o =< */
    TOK_GE,           /* >= o => */
    TOK_NOT,          /* NOT */
    TOK_AND,          /* AND */
    TOK_OR,           /* OR */
    TOK_XOR,          /* XOR */
    TOK_EQV,          /* EQV */
    TOK_IMP,          /* IMP */

    /* Palabras clave de sentencias */
    TOK_END,
    TOK_FOR,
    TOK_TO,
    TOK_STEP,
    TOK_NEXT,
    TOK_DATA,
    TOK_INPUT,
    TOK_LINE,
    TOK_DIM,
    TOK_READ,
    TOK_LET,
    TOK_GOTO,
    TOK_RUN,
    TOK_IF,
    TOK_THEN,
    TOK_ELSE,
    TOK_RESTORE,
    TOK_GOSUB,
    TOK_RETURN,
    TOK_REM,
    TOK_STOP,
    TOK_PRINT,
    TOK_USING,
    TOK_CLEAR,
    TOK_LIST,
    TOK_NEW,
    TOK_ON,
    TOK_DEF,
    TOK_FN,
    TOK_POKE,
    TOK_CONT,
    TOK_WIDTH,
    TOK_TRON,
    TOK_TROFF,
    TOK_SWAP,
    TOK_ERASE,
    TOK_EDIT,
    TOK_ERROR,
    TOK_RESUME,
    TOK_DELETE,
    TOK_AUTO,
    TOK_RENUM,
    TOK_DEFSTR,
    TOK_DEFINT,
    TOK_DEFSNG,
    TOK_DEFDBL,
    TOK_WHILE,
    TOK_WEND,
    TOK_WRITE,
    TOK_OPTION,
    TOK_BASE,
    TOK_RANDOMIZE,
    TOK_OPEN,
    TOK_CLOSE,
    TOK_AS,
    TOK_OUTPUT,
    TOK_APPEND,
    TOK_LOAD,
    TOK_MERGE,
    TOK_SAVE,
    TOK_FILES,
    TOK_KILL,
    TOK_NAME,
    TOK_SYSTEM,
    TOK_COLOR,
    TOK_CLS,
    TOK_SOUND,
    TOK_BEEP,
    TOK_PSET,
    TOK_PRESET,
    TOK_CIRCLE,
    TOK_PAINT,
    TOK_DRAW,
    TOK_PLAY,
    TOK_SCREEN,
    TOK_KEY,
    TOK_OFF,
    TOK_LOCATE,
    TOK_HELP,
    TOK_CHDIR,
    TOK_MKDIR,
    TOK_RMDIR,

    /* Funciones integradas y variables especiales */
    TOK_TAB,
    TOK_SPC,
    TOK_LEN,
    TOK_LEFT_S,
    TOK_RIGHT_S,
    TOK_MID_S,
    TOK_INSTR,
    TOK_CHR_S,
    TOK_ASC,
    TOK_STR_S,
    TOK_VAL,
    TOK_STRING_S,
    TOK_SPACE_S,
    TOK_UCASE_S,
    TOK_OCT_S,
    TOK_HEX_S,
    TOK_ABS,
    TOK_INT,
    TOK_FIX,
    TOK_SGN,
    TOK_SQR,
    TOK_SIN,
    TOK_COS,
    TOK_TAN,
    TOK_ATN,
    TOK_EXP,
    TOK_LOG,
    TOK_RND,
    TOK_CINT,
    TOK_CSNG,
    TOK_CDBL,
    TOK_TIMER,
    TOK_TIME_S,
    TOK_DATE_S,
    TOK_FRE,
    TOK_PEEK,
    TOK_INKEY_S,
    TOK_EOF_FN,
    TOK_CSRLIN,
    TOK_POS,
    TOK_POINT,
    TOK_ERR,
    TOK_ERL,
    TOK_INPUT_S
} GWTokenType;

/* =========================================================================
 * TIPOS DE DATOS Y VALORES
 * ========================================================================= */
typedef enum {
    TYPE_INT = 0,    /* % : entero con signo de 16 bits (-32768..32767) */
    TYPE_SINGLE,     /* ! : coma flotante precision simple */
    TYPE_DOUBLE,     /* # : coma flotante precision doble */
    TYPE_STRING      /* $ : cadena de hasta 255 bytes */
} GWValType;

typedef struct {
    GWValType type;
    union {
        int32_t i;   /* Almacenado en 32 bits, validado rango 16 bits para % */
        float   f;
        double  d;
        struct {
            char    *data;
            uint16_t len;
        } s;
    } v;
} GWValue;

typedef struct {
    GWTokenType type;
    GWValType   num_type;
    double      num_val;
    int32_t     int_val;
    char        text[GW_MAX_STR_LEN + 1];
    uint16_t    text_len;
    size_t      pos;
} GWToken;

typedef struct {
    const char *src;
    size_t      len;
    size_t      pos;
    GWToken     cur;
} GWLexer;

/* =========================================================================
 * VARIABLES, ARREGLOS Y DEF FN
 * ========================================================================= */
typedef struct GWVar {
    char          name[GW_MAX_IDENT_LEN + 2]; /* Incluye sufijo de tipo */
    GWValType     type;
    GWValue       val;
    struct GWVar *next;
} GWVar;

typedef struct GWArray {
    char            name[GW_MAX_IDENT_LEN + 2];
    GWValType       type;
    int             ndims;
    int             dims[GW_MAX_DIMS]; /* Tamanio por dimension (base..upper) */
    int             base;              /* 0 o 1 segun OPTION BASE */
    size_t          total_elems;
    GWValue        *data;
    struct GWArray *next;
} GWArray;

typedef struct GWFnDef {
    char            name[GW_MAX_IDENT_LEN + 2]; /* Ej: "FNA" o "FNFOO$" */
    GWValType       ret_type;
    int             param_count;
    char            params[8][GW_MAX_IDENT_LEN + 2];
    GWValType       param_types[8];
    char           *expr_src;
    struct GWFnDef *next;
} GWFnDef;

/* =========================================================================
 * LINEAS DEL PROGRAMA Y PILAS DE CONTROL DE FLUJO
 * ========================================================================= */
typedef struct {
    uint16_t line_num;
    char    *text;
    size_t   len;
} GWProgramLine;

typedef struct {
    char     var_name[GW_MAX_IDENT_LEN + 2];
    GWValType var_type;
    double   limit;
    double   step;
    size_t   loop_line_idx;
    size_t   loop_stmt_pos;
    int      gosub_sp;
} GWForFrame;

typedef struct {
    size_t ret_line_idx;
    size_t ret_stmt_pos;
} GWGosubFrame;

typedef struct {
    size_t while_line_idx;
    size_t while_stmt_pos;
    int    gosub_sp;
} GWWhileFrame;

/* =========================================================================
 * ARCHIVOS SECUENCIALES (#1..#15)
 * ========================================================================= */
typedef enum {
    FMODE_NONE = 0,
    FMODE_INPUT,
    FMODE_OUTPUT,
    FMODE_APPEND
} GWFileMode;

typedef struct {
    bool       is_open;
    GWFileMode mode;
    FILE      *fp;
    char       filename[256];
} GWFileHandle;

/* =========================================================================
 * PANTALLA Y TECLADO (CONSOLA 80x25 POSIX)
 * ========================================================================= */
typedef struct {
    uint8_t ch;
    uint8_t fg;
    uint8_t bg;
} GWCell;

typedef struct {
    GWCell cells[SCR_MAX_COLS];
    bool   wrapped;
} GWScreenRow;

typedef struct {
    bool        initialized;
    bool        key_bar_visible;
    bool        cursor_visible;
    bool        insert_mode;
    uint8_t     fg_color;   /* 0..31 (0..15 normal, 16..31 parpadeo) */
    uint8_t     bg_color;   /* 0..7 */
    uint8_t     border_color;
    int         cols;       /* Ancho dinamico actual (default 80) */
    int         rows;       /* Alto dinamico actual (default 25) */
    int         cur_row;    /* 1..rows */
    int         cur_col;    /* 1..cols */
    int         max_text_row; /* rows-1 si barra activa, rows si KEY OFF */
    GWCell      cells[SCR_MAX_ROWS][SCR_MAX_COLS];
    GWScreenRow hist[SCR_HIST_ROWS];
    int         hist_count;
    int         view_top;
    int         bot_abs_row;
    int         bot_col;
    char        fkeys[GW_NUM_FKEYS][GW_FKEY_MAX_LEN + 1];
    char        inkey_queue[64];
    int         inkey_head;
    int         inkey_tail;
} GWScreenState;

/* =========================================================================
 * GRAFICOS Y SONIDO (SDL2)
 * ========================================================================= */
typedef struct {
    int     mode;       /* 0=Texto, 1=CGA 320x200x4, 2=CGA 640x200x2 */
    int     width;
    int     height;
    int     fg_color;
    int     bg_color;
    int     palette;    /* Paleta CGA 0 o 1 */
    double  last_x;
    double  last_y;
    int     draw_scale; /* Escala de DRAW (default 4 -> factor 1) */
    int     draw_angle; /* 0..3 (0, 90, 180, 270) */
    int     draw_color;
    int     play_tempo;   /* BPM (default 120) */
    int     play_octave;  /* 0..6 (default 4) */
    int     play_length;  /* 1..64 (default 4) */
    int     play_style;   /* 7/8 normal, 8/8 legato, 3/4 staccato */
    bool    window_open;
} GWGraphicsState;

/* =========================================================================
 * CODIGOS DE ERROR ESTANDAR GW-BASIC 3.23
 * ========================================================================= */
typedef enum {
    GW_ERR_NONE               = 0,
    GW_ERR_NEXT_WITHOUT_FOR   = 1,
    GW_ERR_SYNTAX             = 2,
    GW_ERR_RETURN_WITHOUT_GOSUB = 3,
    GW_ERR_OUT_OF_DATA        = 4,
    GW_ERR_ILLEGAL_FUNC_CALL  = 5,
    GW_ERR_OVERFLOW           = 6,
    GW_ERR_OUT_OF_MEMORY      = 7,
    GW_ERR_UNDEF_LINE         = 8,
    GW_ERR_SUBSCRIPT_RANGE    = 9,
    GW_ERR_DUPLICATE_DIM      = 10,
    GW_ERR_DIV_BY_ZERO        = 11,
    GW_ERR_ILLEGAL_DIRECT     = 12,
    GW_ERR_TYPE_MISMATCH      = 13,
    GW_ERR_OUT_OF_STRING      = 14,
    GW_ERR_STRING_TOO_LONG    = 15,
    GW_ERR_FORMULA_TOO_COMPLEX = 16,
    GW_ERR_CANT_CONTINUE      = 17,
    GW_ERR_UNDEF_USER_FUNC    = 18,
    GW_ERR_NO_RESUME          = 19,
    GW_ERR_RESUME_WITHOUT_ERR = 20,
    GW_ERR_MISSING_OPERAND    = 22,
    GW_ERR_LINE_BUFFER_OVF    = 23,
    GW_ERR_FOR_WITHOUT_NEXT   = 26,
    GW_ERR_WEND_WITHOUT_WHILE = 29,
    GW_ERR_WHILE_WITHOUT_WEND = 30,
    GW_ERR_BAD_FILE_NAME      = 52,
    GW_ERR_FILE_NOT_FOUND     = 53,
    GW_ERR_BAD_FILE_MODE      = 54,
    GW_ERR_FILE_ALREADY_OPEN  = 55,
    GW_ERR_INPUT_PAST_END     = 62,
    GW_ERR_BAD_RECORD_NUM     = 63,
    GW_ERR_BAD_FILE_NUM       = 52,
    GW_ERR_FILE_EXISTS        = 58
} GWErrorCode;

/* =========================================================================
 * ESTADO GLOBAL DEL INTERPRETE GW-BASIC
 * ========================================================================= */
typedef struct {
    /* Programa en memoria (ordenado por line_num ascendente) */
    GWProgramLine *lines;
    size_t         line_count;
    size_t         line_cap;

    /* Tipos por defecto DEFINT/DEFSNG/DEFDBL/DEFSTR (A..Z) */
    GWValType      def_types[26];
    int            option_base; /* 0 o 1 */

    /* Tabla de simbolos */
    GWVar         *vars;
    GWArray       *arrays;
    GWFnDef       *fns;

    /* Pilas de ejecucion */
    GWForFrame     for_stack[GW_MAX_FOR_DEPTH];
    int            for_sp;
    GWGosubFrame   gosub_stack[GW_MAX_GOSUB_DEPTH];
    int            gosub_sp;
    GWWhileFrame   while_stack[GW_MAX_WHILE_DEPTH];
    int            while_sp;

    /* Puntero de ejecucion */
    bool           running;
    bool           stopped;       /* STOP o Ctrl+C (permite CONT) */
    bool           direct_mode;
    bool           tron;          /* Trace ON/OFF */
    bool           should_exit;   /* SYSTEM */
    size_t         cur_line_idx;
    size_t         cur_stmt_pos;
    size_t         cont_line_idx;
    size_t         cont_stmt_pos;
    uint16_t       cur_line_num;

    /* Jump pendiente (GOTO/GOSUB/IF THEN line) */
    bool           jump_pending;
    size_t         jump_line_idx;
    size_t         jump_stmt_pos;

    /* Puntero persistente DATA / READ / RESTORE */
    size_t         data_line_idx;
    size_t         data_pos;
    bool           data_initialized;

    /* Manejo de errores ON ERROR GOTO */
    int            last_err;
    uint16_t       last_erl;
    int32_t        on_error_line; /* -1 si desactivado */
    bool           in_error_handler;
    size_t         err_line_idx;
    size_t         err_stmt_pos;

    /* Modo AUTO */
    bool           auto_mode;
    uint16_t       auto_next;
    uint16_t       auto_step;

    /* Memoria simulada 64KB para PEEK/POKE */
    uint8_t        mem[GW_MEM_SIZE];
    uint16_t       def_seg;

    /* Archivos secuenciales (#1..#15) */
    GWFileHandle   files[GW_MAX_FILES + 1];
    char           current_file[256];

    /* Estado RNG y reloj */
    uint32_t       rng_state;
    double         last_rnd;

    /* Subsistema de pantalla y graficos */
    GWScreenState  screen;
    GWGraphicsState gfx;

    /* Bandera atomica de interrupcion Ctrl+C */
    volatile sig_atomic_t break_requested;
} GWState;

/* Instancia global del interprete */
extern GWState g_gw;

/* =========================================================================
 * PROTOTIPOS POR MODULO
 * ========================================================================= */

/* --- screen.c (Fase 1) --- */
void  screen_init(void);
void  screen_shutdown(void);
void  screen_install_signal_handlers(void);
bool  screen_check_break(void);
void  screen_clear_break(void);
void  screen_cls(int mode);
void  screen_locate(int row, int col, int cursor_vis);
void  screen_color(int fg, int bg, int border);
void  screen_putchar(char c);
void  screen_puts(const char *s);
void  screen_printf(const char *fmt, ...);
void  screen_newline(void);
void  screen_key_on(void);
void  screen_key_off(void);
void  screen_key_set(int key_num, const char *str);
void  screen_key_list(void);
void  screen_draw_keybar(void);
void  screen_push_inkey(const char *seq, int len);
int   screen_inkey(char *out_buf, size_t max_len);
int   screen_readline(char *buf, size_t max_len, bool allow_fullscreen_edit);
int   screen_get_row(void);
int   screen_get_col(void);
int   screen_char_at(int row, int col, int color_flag);
void  screen_scroll_to_bottom(void);
void  screen_check_resize(void);

/* --- lexer.c (Fase 2) --- */
void  lexer_init(GWLexer *lx, const char *src);
void  lexer_next(GWLexer *lx);
GWToken lexer_peek(GWLexer *lx);
const char *lexer_token_name(GWTokenType t);
GWValType lexer_suffix_to_type(char c, GWValType fallback);

/* --- parser.c (Fase 2) --- */
GWValue gw_val_int(int32_t v);
GWValue gw_val_single(float v);
GWValue gw_val_double(double v);
GWValue gw_val_string(const char *s, size_t len);
GWValue gw_val_copy(const GWValue *src);
void    gw_val_free(GWValue *val);
double  gw_val_to_double(const GWValue *val, bool *ok);
int32_t gw_val_to_int(const GWValue *val, bool *ok);
bool    gw_coerce_value(GWValue *val, GWValType target_type);
void    gw_format_number(const GWValue *val, char *buf, size_t cap, bool leading_space);

GWVar   *var_get_or_create(const char *name, GWValType type);
GWVar   *var_find(const char *name);
GWArray *array_find(const char *name);
bool     array_create(const char *name, GWValType type, int ndims, const int *upper_bounds);
GWValue *array_elem_ptr(GWArray *arr, const int *indices, int ndims);

bool parse_eval_expr(GWLexer *lx, GWValue *out);
bool parse_assign_lvalue(GWLexer *lx);

/* --- exec.c (Fase 3) --- */
void gw_init_state(void);
void gw_free_state(void);
void gw_raise_error(GWErrorCode code);
const char *gw_error_message(GWErrorCode code);
int  gw_find_line_index(uint16_t line_num);
bool gw_insert_line(uint16_t line_num, const char *text);
bool gw_delete_line_range(int32_t start_line, int32_t end_line);
void gw_clear_vars(bool close_files);
void gw_new_program(void);
void gw_exec_line_text(const char *text, bool is_direct);
void gw_run_program(int32_t start_line);
void gw_continue_program(void);
void gw_cmd_help(const char *topic);

/* --- files.c (Fase 4) --- */
bool files_load_program(const char *filename, bool merge_mode);
bool files_save_program(const char *filename, bool ascii_mode);
bool files_list_dir(const char *pattern);
bool files_kill(const char *filename);
bool files_rename(const char *old_name, const char *new_name);
bool files_open(int file_num, GWFileMode mode, const char *filename);
bool files_close(int file_num);
void files_close_all(void);
bool files_print(int file_num, const char *text);
bool files_input_line(int file_num, char *buf, size_t cap);
bool files_input_token(int file_num, char *buf, size_t cap, bool is_string);
int  files_eof(int file_num);

/* --- graphics.c (Fase 4) --- */
void graphics_init(void);
void graphics_shutdown(void);
void graphics_poll_events(void);
bool graphics_set_screen(int mode, int colorswitch, int apage, int vpage);
void graphics_cls(void);
void graphics_pset(double x, double y, int color, bool is_preset);
void graphics_line(double x1, double y1, double x2, double y2, int color, int box_mode, uint16_t style);
void graphics_circle(double cx, double cy, double r, int color, double start_ang, double end_ang, double aspect);
void graphics_paint(double x, double y, int fill_color, int border_color);
int  graphics_point(double x, double y);
void graphics_draw(const char *cmd);
void graphics_beep(void);
void graphics_sound(double freq_hz, double duration_ticks);
void graphics_play(const char *mml);

#endif /* GW_BASIC_H */
