/* Restrict concurrency to independent chunks of a single prover pass.
 * Small work and unavailable threads take the same path on the caller. */
#include "parallel.h"
#include <pthread.h>
#include <stdint.h>

typedef struct {
  RangeTask task;
  void *context;
  unsigned first, end, slot;
} Part;

static void *execute(void *arg) {
  Part *p = arg;
  p->task(p->context,p->first,p->end,p->slot);
  return NULL;
}

void prove_ranges(unsigned count, RangeTask task, void *context) {
  pthread_t ids[PROVER_THREADS];
  Part part[PROVER_THREADS];
  unsigned i;
  int started[PROVER_THREADS] = {0};
  if (count < 4096) {
    task(context,0,count,0);
    return;
  }
  for (i = 0; i < PROVER_THREADS; i++) {
    unsigned first = (unsigned)((uint64_t)count * i / PROVER_THREADS);
    unsigned end = (unsigned)((uint64_t)count * (i + 1) / PROVER_THREADS);
    part[i] = (Part){task,context,first,end,i};
    if (i+1 < PROVER_THREADS && !pthread_create(ids+i,NULL,execute,part+i))
      started[i] = 1;
    else execute(part+i);
  }
  for (i = 0; i < PROVER_THREADS; i++) if (started[i]) pthread_join(ids[i],NULL);
}
