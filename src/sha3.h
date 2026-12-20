#ifndef TILLER_SHA3_H
#define TILLER_SHA3_H

#include <stddef.h>
#include <stdint.h>

/* Incremental SHA3-256. Begin with a zeroed state. Finish exactly once. */
typedef struct { uint64_t a[25]; size_t used; } Sha3;
void sha3_absorb(Sha3 *s, const void *data, size_t length);
void sha3_finish(Sha3 *s, unsigned char out[32]);

#define DIGEST_SIZE 65 /* SHA3-256, lowercase hex and a trailing NUL */
void sha3_256(const void *data, size_t length, char out[DIGEST_SIZE]);

#endif
