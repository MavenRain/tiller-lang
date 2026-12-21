#ifndef TILLER_PARALLEL_H
#define TILLER_PARALLEL_H

/* A task owns its half-open range. Results cannot depend on scheduling. */
typedef void (*RangeTask)(void *context, unsigned first, unsigned end, unsigned slot);
enum { PROVER_THREADS = 4 };
void prove_ranges(unsigned count, RangeTask task, void *context);

#endif
