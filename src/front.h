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
  TOK_PATHP, TOK_TRANSPORT, TOK_HCOMP, TOK_EQ, TOK_AND, TOK_NUMBER, TOK_MONOID,
  TOK_ARITY, TOK_WHERE, TOK_MAKE, TOK_MULTIPLY, TOK_CONTEXT, TOK_FOLD,
  TOK_PACK, TOK_OBSERVE, TOK_UNFOLD, TOK_LS, TOK_RS, TOK_SIGNED, TOK_STRING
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

/* Numerals occur in finite descriptions. Keep their source spans until
 * checking can impose the appropriate bound for each position. */
typedef struct Number Number;
typedef struct Row Row;
typedef struct Letter Letter;
typedef struct Relation Relation;
typedef struct Clause Clause;

struct Number { Span at; Number *next; };
struct Row { Number *entries; Row *next; };
struct Letter { Span label, index; Letter *next; };
struct Relation { Letter *left, *right; Relation *next; };
struct Clause { Span label; Expr *body; Clause *next; };

struct Field {
  Span at, name;
  Expr *type; /* NULL for a bare field */
  Span arity; /* empty by default */
  Number *images;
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
  Expr *part; /* Element following an equivalence in a glue introduction. */
  Wall *next; /* union */
};

typedef enum {
  NAME, REFL, GROUP, APPLY, ARROW, LAMBDA, PATH, QUOT,
  PI, PATHP, TRANSPORT, HCOMP, NUMBER, MAKE, MULTIPLY, CONTEXT, FOLD,
  PACK, OBSERVE, UNFOLD, NUMERIC, CUBICAL
} ExprKind;

/* Contextual forms are recognized only before a left bracket. */
typedef enum {
  TW_SORT, TW_LEFT, TW_RIGHT, TW_SWAP, TW_PATH, TW_PATHP, TW_PAIR,
  EQ_TYPE, EQ_MAKE, EQ_ID, EQ_FORWARD, EQ_INVERSE, EQ_SECTION, EQ_RETRACT,
  EQ_COHERENCE, EQ_LINE, EQ_UA, GL_TYPE, GL_INTRO, GL_ELIM,
  IS_PROP, TRUNCATION, SQUASH
} CubicalForm;

/* Bracketed operators remain contextual, so e.g. Fx is still a legal label.
 * Sources, comparison results and tensor entries have ordinary term scopes. */
typedef enum {
  FX_TYPE, FX_LITERAL, FX_ADD, FX_SUB, FX_NEG, FX_MUL, FX_DIV, FX_MAX,
  FX_LT, FX_EQ, FX_LOOKUP, AXIS_TYPE, COORD, TENSOR_TYPE, TENSOR_LITERAL,
  TENSOR_AT, WEIGHTS, DEQUANT, FX_LOOKUP_D, GRAD
} NumericForm;

struct Expr {
  ExprKind kind;
  Span at;
  union {
    Expr *group;
    struct { Expr *left, *right; } binary;
    struct { Span name; Expr *type, *body; } lambda;
    struct { Expr *type, *from, *to; } path;
    struct { Expr *type, *base; Wall *walls; } comp;
    struct {
      int dual;
      Position start;
      Field *fields;
      Relation *relations;
      Expr *observer;
    } quot;
    struct {
      Expr *source, *target;
      Span label, left, right;
      Clause *cases, *steps;
    } data;
    struct {
      NumericForm form;
      Expr *source, *target;
      Number *dims;
      Clause *entries;
      Span literal, step;
    } numeric;
    struct {
      CubicalForm form;
      Expr *first, *second, *args[5];
      Wall *walls;
    } cube;
  } as;
};

/* An ordinary declaration with a path result is a law. The other
 * obligation kinds are explicit and require the same path judgment. */
typedef enum { ORDINARY, TEST, CONTRACT, PROOF } Role;

struct Definition {
  Role role;
  Span at, name;
  int monoid;
  Row *rows; /* monoid declarations have no term or type */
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
  size_t length, parsed, typed, laws, tests, circuit_rows, input_start;
  Definition *first;
  struct Page *pages;
  Diagnostic error;
} Program;

/* Always call free_program, even for a partial parse. */
void parse(Program *p, const char *source, size_t length);
void free_program(Program *p);
void check_program(Program *p);
int weight_name(const char *name, size_t length);

/* On success the caller owns the returned byte buffer. */
char *format(Program *p, size_t *length);

/* Share the formatter's grouping rules with store resolution. Only names
 * in expression position are references. Labels have their own namespace. */
typedef struct Scope Scope;
struct Scope { Span name; unsigned level; const Scope *parent; };
typedef void (*VisitName)(void *, Span, const Scope *, int);
void syntax_marks(const Definition *d, unsigned char *omit, VisitName visit, void *data);

#endif
