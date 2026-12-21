#ifndef TILLER_PROOF_FIXTURE_H
#define TILLER_PROOF_FIXTURE_H

#include "../src/fri.h"
#include "../src/run.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void need(int ok, const char *what) {
  if (!ok) {
    fprintf(stderr,"proof: %s\n",what);
    exit(1);
  }
}

static void checked_fixture(Circuit *c) {
  Model model = {0};
  Program p = {0};
  Kernel k = {0};
  char text[8192];
  const Value *values[3];
  char *names[] = {"product","score","vote"};
  unsigned i;
  size_t n;
  FILE *f = fopen("test/s9/model.tl","rb");
  need(f != NULL,"open model source");
  n = fread(text,1,sizeof(text),f);
  need(n < sizeof(text) && !ferror(f) && !fclose(f),"fixture size");
  need(gguf_load(&model,TEST_BUILD "/tiny.gguf") == MODEL_OK,"load model");
  c->record = 1;
  k.model = &model;
  k.circuit = c;
  parse(&p,text,n);
  check_definitions(&k,&p);
  need(!p.error.code && p.laws == 1 && p.tests == 1 && c->rows == 12,"model law and rows");
  need(!select_values(&k,&p,3,names,values) && !p.error.code,"select model values");
  for (i = 0; i < 3; i++) {
    Signal s = circuit_signal(values[i]);
    need(s.value == (i == 0 ? -864 : i == 1 ? 240 : 1),"expected value");
    need(circuit_pin(c,s),"output wire");
  }
  need(c->gates[0].kind == G_WEIGHT && c->gates[8].x.id == 2 &&
       c->gates[8].y.id == 3 && c->gates[8].z == -864,"dequant and multiply wires");
  free_kernel(&k);
  free_program(&p);
  gguf_free(&model);
}

#endif
