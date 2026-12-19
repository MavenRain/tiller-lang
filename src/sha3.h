#ifndef TILLER_SHA3_H
#define TILLER_SHA3_H

#include <stddef.h>

#define DIGEST_SIZE 65 /* SHA3-256, lowercase hex and a trailing NUL */
void sha3_256(const void *data, size_t length, char out[DIGEST_SIZE]);

#endif
