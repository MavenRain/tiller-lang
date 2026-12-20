#ifndef TILLER_TEST_COEFFICIENTS_H
#define TILLER_TEST_COEFFICIENTS_H

/* Fixture specification shared by the storage writer and the independent
 * reference. Each row has one output's contiguous input coefficients.
 * Every signed tick denotes exactly 1/64, including in binary32. */
#include <stdint.h>

enum Matrix {
  EMBEDDING, ATTN_GAIN, QUERY, KEY, VALUE, MIX, FFN_GAIN, GATE, UP, DOWN,
  FINAL_GAIN, HEAD, MATRIX_COUNT
};

typedef struct {
  const char *name;
  unsigned inputs, outputs; /* zero outputs denotes a one-dimensional gain */
  int8_t ticks[32];
} Coefficients;

static const Coefficients coefficients[MATRIX_COUNT] = {
  {"token_embd.weight", 4, 8, {
    -8, 12,-20,-12,    26,-18, 12, 28,   -12,  8,  8,-24,    50, 18,-14, 10,
    38, 26, -6, 16,   -36,-22, 24, -6,   -44,-16, 14,-18,    16,-26,-20, 34
  }},
  {"blk.0.attn_norm.weight", 4, 0, {63, 66, 61, 68}},
  {"blk.0.attn_q.weight", 4, 4, {
    24, -8,  6, 12,     4, 23,-12,  7,   -10,  9, 19, -6,     7,  3,-11, 25
  }},
  {"blk.0.attn_k.weight", 4, 4, {
    18,  5,-11, 10,    -6, 24,  7, -4,     3, -8, 21, 13,     8,-12,  4, 18
  }},
  {"blk.0.attn_v.weight", 4, 4, {
    16,-12,  7,  3,     8, 19, -5,  9,    -7, 13, 14,-11,     9,  6,  4, 17
  }},
  {"blk.0.attn_output.weight", 4, 4, {
    14,  8, -5, 12,   -10, 18,  9,  3,     5, -7, 21, -4,     6, 11,  8, 16
  }},
  {"blk.0.ffn_norm.weight", 4, 0, {65, 60, 68, 62}},
  {"blk.0.ffn_gate.weight", 4, 8, {
    15, -7, 10, -8,     6, 16, 12,  3,     5, -7, 19,-13,    -9,  4, 11, 18,
   -14, 12,  6,  8,    -3, 10,-15,  7,     9, 16, -8, 11,    14, -6,  5, 13
  }},
  {"blk.0.ffn_up.weight", 4, 8, {
    12, 10, -5,  9,    -6, 21, -9,  4,     4,  8, 14, -7,     5,-10,  9, 17,
    13,  8,  4, -9,   -11, 14, 16, -5,    -9, 18,  5,  1,    11,  7, -8, 14
  }},
  {"blk.0.ffn_down.weight", 8, 4, {
    13, -8,  3, 10,    -5,  9,  6, 11,     7, 15, -4,  8,    -6,  9,-10,  4,
    -6,  5, 17, -7,     9, 12,  5, -8,    11, -6,  8, 13,     4,-12,  7,  9
  }},
  {"output_norm.weight", 4, 0, {64, 59, 70, 66}},
  {"output.weight", 4, 8, {
   -11, 24,  5, -4,    16, 19,-21,  7,    13, -8, -4, 25,    23, 15,-13,  8,
    17, 25,-10, -5,   -21,-17, 11,  4,   -16,-15, 23,-12,     6,-19,  8, 16
  }}
};

#endif
