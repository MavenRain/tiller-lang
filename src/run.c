/* Source reference executor. Checking has already evaluated the program
 * under the kernel's bounds. Reading the trace needs no new reductions. */
#include "run.h"
#include "finite.h"
#include <stdio.h>
#include <string.h>

static const Binding *lookup_output(const Kernel *k, const Program *p, const char *name) {
  size_t i, length = strlen(name);
  for (i = 0; i < k->slots; i++) {
    const Binding *b;
    for (b = k->globals[i]; b; b = b->next) {
      size_t start = b->name.start.offset;
      if (b->name.end - start == length && !memcmp(p->source + start, name, length))
        return b;
    }
  }
  return NULL;
}

static int observable(const Value *v) {
  const Operation *op;
  unsigned i;
  if (v->kind == SCALAR || v->kind == POINT) return 1;
  if (v->kind != SUSPENDED) return 0;
  op = v->as.suspended.op;
  if (op->kind != NUMERIC || op->form != TENSOR_LITERAL) return 0;
  for (i = 0; i < op->n; i++)
    if (v->as.suspended.args[i]->kind != SCALAR) return 0;
  return 1;
}

static void observation(const Value *v) {
  const Shape *shape = NULL;
  FxFormat layout;
  unsigned i;
  if (v->kind == POINT) {
    const Quotient *q = v->as.point.of;
    printf("\"kind\":\"%s\",\"size\":%u,\"rank\":%u",
           q->numeric ? "axis" : "class", q->size, v->as.point.index);
    return;
  }
  if (v->kind == SCALAR) layout = v->as.scalar.of->numeric->fx;
  else {
    const Numeric *tensor = v->as.suspended.op->q->numeric;
    shape = &tensor->shape;
    layout = tensor->element->numeric->fx;
  }
  printf("\"bits\":%u,\"scale\":%u,\"shape\":[", layout.bits, layout.scale);
  if (shape) for (i = 0; i < shape->rank; i++) printf("%s%u", i ? "," : "", shape->dim[i]);
  fputs("],\"raw\":[", stdout);
  for (i = 0; i < (shape ? shape->count : 1); i++) {
    const Value *x = shape ? v->as.suspended.args[i] : v;
    printf("%s%d", i ? "," : "", fx_raw(x->as.scalar.value));
  }
  putchar(']');
}

int select_values(const Kernel *k, Program *p, int count, char **names, const Value **values) {
  int i;
  if (count < 1 || count > TRACE_LIMIT) {
    p->error.code = "RUN_COUNT";
    p->error.message = "invalid observation count";
    p->error.hint = "request 1 to 64 names";
    return 0;
  }
  for (i = 0; i < count; i++) {
    const Binding *b = lookup_output(k, p, names[i]);
    if (!b) {
      p->error.code = "RUN_NAME";
      p->error.message = "observation name is not defined";
      p->error.hint = "use a top-level definition from the checked program";
      return i + 1;
    }
    values[i] = b->term.value;
    if (!observable(values[i])) {
      p->error = (Diagnostic){"RUN_OUTPUT", b->name, b->name.start,
          "observation is not concrete data",
          "select a scalar, axis, finite rank or decoded tensor"};
      return i + 1;
    }
  }
  return 0;
}

void print_trace(int count, char **names, const Value *const *values) {
  int i;
  fputs("{\"schema\":\"tiller-run-v1\",\"ok\":true,\"trace\":[", stdout);
  for (i = 0; i < count; i++) {
    /* Only verified source identifiers reach this point. */
    printf("%s{\"name\":\"%s\",", i ? "," : "", names[i]);
    observation(values[i]);
    putchar('}');
  }
  puts("],\"diagnostics\":[]}");
}

int write_trace(const Kernel *k, Program *p, int count, char **names) {
  const Value *values[TRACE_LIMIT];
  int at = select_values(k, p, count, names, values);
  if (!p->error.code) print_trace(count, names, values);
  return at;
}
