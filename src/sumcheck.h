#ifndef TILLER_SUMCHECK_H
#define TILLER_SUMCHECK_H

#include "whir.h"

E whir_polynomial(const E *values, unsigned n, E x);
E whir_total(const E *values, const RecWeight *weights, unsigned n);
void sumcheck_message(const E *v, const RecWeight *w, unsigned n, E *samples);
E sumcheck_value(const E *samples, E x);
void sumcheck_reduce(E *v, RecWeight *w, unsigned n, E point);
E whir_fold(unsigned tag, unsigned index, E *lanes, const E *point, F *shift);
void whir_constraint(RecWeight *w, unsigned n, E z, E factor,
                     const E *restriction, unsigned bits);

#endif
