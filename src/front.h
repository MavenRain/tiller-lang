#ifndef TILLER_FRONT_H
#define TILLER_FRONT_H

#include <stddef.h>

#define SOURCE_CAP 1048576u
#define NESTING_CAP 128u

/* Source storage belongs to the caller. Offsets are byte offsets, end exclusive. */
typedef struct {
  size_t offset;
  unsigned line, col;
} Position;

typedef struct {
  Position start;
  size_t end;
} Span;

typedef enum {
  TOK_END, TOK_BAD, TOK_COMMENT, TOK_NAME, TOK_DEF, TOK_FUN, TOK_PATH,
  TOK_REFL, TOK_QUOT, TOK_CELL, TOK_COCELL, TOK_BY, TOK_LP, TOK_RP,
  TOK_LBRACE, TOK_RBRACE, TOK_COMMA, TOK_COLON, TOK_ASSIGN, TOK_BODY, TOK_ARROW,
  TOK_PATHP, TOK_TRANSPORT, TOK_HCOMP, TOK_EQ, TOK_AND
} TokenKind;

typedef struct {
  TokenKind kind;
  Span at;
} Token;

typedef struct {
  const char *source;
  size_t length;
  Position next;
} Lexer;

Lexer lexer(const char *source, size_t length);
Token lex(Lexer *in);
Position after_prefix(const char *source, size_t length);

typedef struct Expr Expr;
typedef struct Field Field;
typedef struct Definition Definition;

struct Field {
  Span at, name;
  Expr *type; /* NULL for a bare field */
  Field *next;
};

typedef struct Face Face;
typedef struct Wall Wall;

struct Face {
  Expr *dim, *end;
  Face *next; /* conjunction */
};

struct Wall {
  Face *face;
  Expr *tube;
  Wall *next; /* union */
};

typedef enum {
  NAME, REFL, GROUP, APPLY, ARROW, LAMBDA, PATH, QUOT,
  PI, PATHP, TRANSPORT, HCOMP
} ExprKind;

struct Expr {
  ExprKind kind;
  Span at;
  union {
    Expr *group;
    struct { Expr *left, *right; } binary;
    struct { Span name; Expr *type, *body; } lambda;
    struct { Expr *type, *from, *to; } path;
    struct { Expr *type, *base; Wall *walls; } comp;
    struct { int dual; Field *fields; Expr *observer; } quot;
  } as;
};

struct Definition {
  Span at, name;
  Expr *type, *value;
  Definition *next;
};

typedef struct {
  const char *code;
  Span name; /* empty until the definition name is known */
  Position at;
  const char *message, *hint;
} Diagnostic;

typedef struct {
  const char *source;
  size_t length, parsed, typed, laws;
  Definition *first;
  struct Page *pages;
  Diagnostic error;
} Program;

/* Always call free_program, even for a partial parse. */
void parse(Program *p, const char *source, size_t length);
void free_program(Program *p);
void check_program(Program *p);

/* On success the caller owns the returned byte buffer. */
char *format(Program *p, size_t *length);

#endif
