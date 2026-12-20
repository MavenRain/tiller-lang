#ifndef TILLER_RUN_H
#define TILLER_RUN_H

#include "kernel.h"

#define TRACE_LIMIT 64

/* Read closed, checked observations while the arena and model are live.
 * A refusal sets p->error before any part of the trace is written.
 * Return the one-based index of a bad name, zero if none. */
int write_trace(const Kernel *k, Program *p, int count, char **names);

#endif
