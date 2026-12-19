#include "front.h"
#include <string.h>

Lexer lexer(const char *source, size_t length) {
  Lexer in = {source, length, {0, 1, 1}};
  return in;
}

/* EOF is distinct from every input byte, including NUL. */
static int peek(const Lexer *in) {
  if (in->next.offset == in->length) return -1;
  return (unsigned char)in->source[in->next.offset];
}

static void advance(Lexer *in) {
  int c = peek(in);
  in->next.offset++;
  if (c == '\r' || c == '\n') {
    if (c == '\r' && peek(in) == '\n') in->next.offset++;
    in->next.line++;
    in->next.col = 1;
  } else {
    in->next.col++;
  }
}

Position after_prefix(const char *source, size_t length) {
  Lexer in = lexer(source, length);
  while (peek(&in) >= 0) advance(&in);
  return in.next;
}

static int initial(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static TokenKind word(const char *s, size_t len) {
  static const struct { const char *text; TokenKind kind; } words[] = {
    {"def", TOK_DEF}, {"fun", TOK_FUN}, {"Path", TOK_PATH}, {"refl", TOK_REFL},
    {"PathP", TOK_PATHP}, {"transport", TOK_TRANSPORT}, {"hcomp", TOK_HCOMP},
    {"quot", TOK_QUOT}, {"cell", TOK_CELL}, {"cocell", TOK_COCELL}, {"by", TOK_BY},
    {"monoid", TOK_MONOID}, {"arity", TOK_ARITY}, {"where", TOK_WHERE},
    {"make", TOK_MAKE}, {"multiply", TOK_MULTIPLY}, {"context", TOK_CONTEXT},
    {"fold", TOK_FOLD}, {"pack", TOK_PACK}, {"observe", TOK_OBSERVE},
    {"unfold", TOK_UNFOLD}
  };
  size_t i;
  for (i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
    if (len == strlen(words[i].text) && memcmp(s, words[i].text, len) == 0)
      return words[i].kind;
  }
  return TOK_NAME;
}

static TokenKind read_token(Lexer *in) {
  size_t start = in->next.offset;
  int c = peek(in);
  int next;
  if (c < 0) return TOK_END;
  advance(in);
  next = peek(in);
  if ((c >= '0' && c <= '9') || (c == '-' && next >= '0' && next <= '9')) {
    while (peek(in) >= '0' && peek(in) <= '9') advance(in);
    return c == '-' ? TOK_SIGNED : TOK_NUMBER;
  }
  if (c == '"') {
    while (peek(in) >= ' ' && peek(in) <= '~' && peek(in) != '"') advance(in);
    if (peek(in) != '"') return TOK_BAD;
    advance(in);
    return TOK_STRING;
  }
  if (initial(c)) {
    while (initial(next) || (next >= '0' && next <= '9')) {
      advance(in);
      next = peek(in);
    }
    return word(in->source + start, in->next.offset - start);
  }
  if (c == '-' && next == '-') {
    /* Leave controls for the next token, so a comment cannot hide a NUL. */
    while (next == '\t' || (next >= ' ' && next != 127)) {
      advance(in);
      next = peek(in);
    }
    return TOK_COMMENT;
  }
  if (c == ':' && next == '=') { advance(in); return TOK_ASSIGN; }
  if (c == '=' && next == '>') { advance(in); return TOK_BODY; }
  if (c == '-' && next == '>') { advance(in); return TOK_ARROW; }
  switch (c) {
    case '[': return TOK_LS;
    case ']': return TOK_RS;
    case '(': return TOK_LP;
    case ')': return TOK_RP;
    case '{': return TOK_LBRACE;
    case '}': return TOK_RBRACE;
    case ',': return TOK_COMMA;
    case '=': return TOK_EQ;
    case '&': return TOK_AND;
    case ':': return TOK_COLON;
    default: return TOK_BAD;
  }
}

Token lex(Lexer *in) {
  Token t;
  int c = peek(in);
  while (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
    advance(in);
    c = peek(in);
  }
  t.at.start = in->next;
  t.kind = read_token(in);
  t.at.end = in->next.offset;
  return t;
}
