#ifndef TILLER_TEST_WRITER_H
#define TILLER_TEST_WRITER_H

#include <stddef.h>
#include <stdint.h>

/* Byte positions make one-field corruptions independent of reader internals. */
typedef struct {
  unsigned char bytes[4096];
  size_t length, alignment, align_type, key, boolean, text, array, nested;
  size_t info, name, rank, dim, type, offset, other, qdim, qoffset, padding, data;
} Fixture;

void write_number(Fixture *f, size_t at, uint64_t n, unsigned width);
void tiny_model(Fixture *f, unsigned alignment);

#define TEST_VALUES 1048576u
unsigned char *budget_model(unsigned entries, int align_first, size_t *length);

#endif
