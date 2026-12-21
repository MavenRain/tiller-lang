/* Bounded JSON-RPC request reader. No untrusted string is used as JSON
 * syntax. Integer IDs are read without a host cast. */
#include "mcp_json.h"
#include <string.h>

typedef struct {
  char *s, *end;
  Json *free, *limit;
  int error;
} Reader;

int mcp_utf8(const char *s, size_t length) {
  const unsigned char *p = (const unsigned char *)s, *end = p + length;
  while (p < end) {
    unsigned a = *p++, more, min = 0x80, max = 0xbf;
    if (a < 0x80) continue;
    if (a < 0xc2 || a > 0xf4) return 0;
    more = a < 0xe0 ? 1 : a < 0xf0 ? 2 : 3;
    if (a == 0xe0) min = 0xa0;
    if (a == 0xed) max = 0x9f;
    if (a == 0xf0) min = 0x90;
    if (a == 0xf4) max = 0x8f;
    if ((size_t)(end-p) < more || *p < min || *p > max) return 0;
    p++;
    while (--more) {
      if ((*p & 0xc0) != 0x80) return 0;
      p++;
    }
  }
  return 1;
}

void quoted(const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  putchar('"');
  for (; *p && !ferror(stdout); p++) {
    if (*p == '"' || *p == '\\') putchar('\\');
    if (*p < 32) printf("\\u%04x", (unsigned)*p);
    else putchar(*p);
  }
  putchar('"');
}

static int take(Reader *r, char c) {
  if (r->s == r->end || *r->s != c) return 0;
  r->s++;
  return 1;
}

static void space(Reader *r) {
  while (r->s != r->end && (*r->s == ' ' || *r->s == '\t' ||
         *r->s == '\r' || *r->s == '\n')) r->s++;
}

static int hex4(Reader *r, unsigned *n) {
  unsigned i;
  if (r->end-r->s < 4) return 0;
  *n = 0;
  for (i = 0; i < 4; i++) {
    unsigned char c = *r->s++;
    *n *= 16;
    if (c >= '0' && c <= '9') *n += c-'0';
    else if (c >= 'a' && c <= 'f') *n += c-'a'+10;
    else if (c >= 'A' && c <= 'F') *n += c-'A'+10;
    else return 0;
  }
  return 1;
}

/* A Unicode escape (or surrogate pair) always shrinks when written in UTF-8. */
static char *unicode(Reader *r, char *out) {
  unsigned x, low;
  if (!hex4(r, &x)) return NULL;
  if (x >= 0xd800 && x <= 0xdbff) {
    if (!take(r, '\\') || !take(r, 'u') || !hex4(r, &low) ||
        low < 0xdc00 || low > 0xdfff) return NULL;
    x = 0x10000 + (x-0xd800)*1024 + low-0xdc00;
  } else if (x >= 0xdc00 && x <= 0xdfff) return NULL;
  if (!x) {
    r->error = -32600;  /* Never truncate a key, ID, path or argument at NUL. */
    return NULL;
  }
  if (x < 128) *out++ = (char)x;
  else {
    if (x < 2048) *out++ = (char)(0xc0 | (x >> 6));
    else {
      if (x < 65536) *out++ = (char)(0xe0 | (x >> 12));
      else {
        *out++ = (char)(0xf0 | (x >> 18));
        *out++ = (char)(0x80 | ((x >> 12) & 63));
      }
      *out++ = (char)(0x80 | ((x >> 6) & 63));
    }
    *out++ = (char)(0x80 | (x & 63));
  }
  return out;
}

static char *string(Reader *r) {
  char *start, *out;
  if (!take(r, '"')) return NULL;
  start = out = r->s;
  while (r->s < r->end) {
    unsigned char c = *r->s++;
    if (c < 32) return NULL;
    if (c == '"') {
      *out = 0;
      return start;
    }
    if (c != '\\') *out++ = (char)c;
    else {
      const char *escapes = "\"\\/bfnrt", *at;
      if (r->s == r->end) return NULL;
      if (take(r, 'u')) {
        out = unicode(r, out);
        if (!out) return NULL;
      } else {
        at = strchr(escapes, *r->s++);
        if (!at) return NULL;
        *out++ = "\"\\/\b\f\n\r\t"[at-escapes];
      }
    }
  }
  return NULL;
}

static int digits(Reader *r) {
  char *start = r->s;
  while (r->s < r->end && *r->s >= '0' && *r->s <= '9') r->s++;
  return start != r->s;
}

static int number(Reader *r, Json *v) {
  v->kind = J_INTEGER;
  v->text = r->s;
  take(r, '-');
  if (!take(r, '0') && !digits(r)) return 0;
  if (take(r, '.')) {
    v->kind = J_NUMBER;
    if (!digits(r)) return 0;
  }
  if (take(r, 'e') || take(r, 'E')) {
    v->kind = J_NUMBER;
    if (!take(r, '+')) take(r, '-');
    if (!digits(r)) return 0;
  }
  v->length = (size_t)(r->s-v->text);
  return 1;
}

static int literal(Reader *r, Json *v, JKind kind, const char *word) {
  size_t n = strlen(word);
  if ((size_t)(r->end-r->s) < n || memcmp(r->s, word, n)) return 0;
  r->s += n;
  v->kind = kind;
  return 1;
}

static int value(Reader *r, const char *key, int depth) {
  Json *v;
  if (r->free == r->limit || depth > 32) {
    r->error = -32600;
    return 0;
  }
  space(r);
  if (r->s == r->end) return 0;
  v = r->free++;
  *v = (Json){0};
  v->key = key;
  switch (*r->s) {
    case '{':
    case '[': {
      int object = *r->s++ == '{';
      char close = object ? '}' : ']';
      v->kind = object ? J_OBJECT : J_ARRAY;
      space(r);
      if (!take(r, close)) {
        do {
          const char *name = NULL;
          space(r);
          if (object) {
            Json *p;
            name = string(r);
            if (!name) return 0;
            for (p = v+1; p < r->free; p = p->next) {
              if (!strcmp(p->key, name)) {
                r->error = -32600;
                return 0;
              }
            }
            space(r);
            if (!take(r, ':')) return 0;
          }
          if (!value(r, name, depth+1)) return 0;
          space(r);
        } while (take(r, ','));
        if (!take(r, close)) return 0;
      }
      break;
    }
    case '"':
      v->kind = J_STRING;
      v->text = string(r);
      if (!v->text) return 0;
      v->length = strlen(v->text);
      break;
    case 't': if (!literal(r, v, J_TRUE, "true")) return 0; break;
    case 'f': if (!literal(r, v, J_FALSE, "false")) return 0; break;
    case 'n': if (!literal(r, v, J_NULL, "null")) return 0; break;
    default: if (!number(r, v)) return 0; break;
  }
  v->next = r->free;
  return 1;
}

int mcp_parse(char *bytes, size_t length, Json values[MCP_VALUES]) {
  Reader r = {bytes, bytes+length, values, values+MCP_VALUES, -32700};
  if (memchr(bytes, 0, length) || !mcp_utf8(bytes, length) || !value(&r, NULL, 0))
    return r.error;
  space(&r);
  return r.s == r.end ? 0 : -32700;
}

Json *member(Json *object, const char *key) {
  Json *v;
  if (!object || object->kind != J_OBJECT) return NULL;
  for (v = object+1; v < object->next; v = v->next)
    if (!strcmp(v->key, key)) return v;
  return NULL;
}

char *string_of(Json *value) {
  return value && value->kind == J_STRING ? value->text : NULL;
}
