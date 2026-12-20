/* FIPS 202 SHA3-256. Lane order is x + 5*y. Absorb and squeeze bytes
 * explicitly so the representation never depends on host endianness. */
#include "sha3.h"
#include <stdint.h>

#define RATE 136u

static uint64_t rotate(uint64_t lane, unsigned count) {
  return count ? (lane << count) | (lane >> (64 - count)) : lane;
}

static void permute(uint64_t *a) {
  static const uint64_t rc[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL,
    0x8000000080008000ULL, 0x000000000000808bULL, 0x0000000080000001ULL,
    0x8000000080008081ULL, 0x8000000000008009ULL, 0x000000000000008aULL,
    0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL,
    0x8000000000008003ULL, 0x8000000000008002ULL, 0x8000000000000080ULL,
    0x000000000000800aULL, 0x800000008000000aULL, 0x8000000080008081ULL,
    0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL
  };
  static const unsigned rho[25] = {
     0,  1, 62, 28, 27, 36, 44,  6, 55, 20,  3, 10, 43,
    25, 39, 41, 45, 15, 21,  8, 18,  2, 61, 56, 14
  };
  unsigned i, x, y;
  uint64_t b[25], c[5];
  for (i = 0; i < 24; i++) {
    for (x = 0; x < 5; x++)
      c[x] = a[x] ^ a[x+5] ^ a[x+10] ^ a[x+15] ^ a[x+20];
    for (x = 0; x < 5; x++) {
      uint64_t d = c[(x+4)%5] ^ rotate(c[(x+1)%5], 1);
      for (y = 0; y < 5; y++)
        b[y + 5*((2*x + 3*y)%5)] = rotate(a[x+5*y] ^ d, rho[x+5*y]);
    }
    for (y = 0; y < 25; y += 5)
      for (x = 0; x < 5; x++)
        a[x+y] = b[x+y] ^ (~b[(x+1)%5+y] & b[(x+2)%5+y]);
    a[0] ^= rc[i];
  }
}

void sha3_absorb(Sha3 *s, const void *data, size_t length) {
  const unsigned char *input = data;
  size_t i, j = s->used;
  for (i = 0; i < length; i++) {
    s->a[j/8] ^= (uint64_t)input[i] << (8*(j%8));
    if (++j == RATE) {
      permute(s->a);
      j = 0;
    }
  }
  s->used = j;
}

void sha3_finish(Sha3 *s, unsigned char out[32]) {
  size_t i, j = s->used;
  s->a[j/8] ^= (uint64_t)0x06 << (8*(j%8));
  s->a[RATE/8-1] ^= UINT64_C(0x8000000000000000);
  permute(s->a);
  for (i = 0; i < 32; i++) out[i] = (unsigned char)(s->a[i/8] >> (8*(i%8)));
}

void sha3_256(const void *data, size_t length, char out[DIGEST_SIZE]) {
  static const char hex[] = "0123456789abcdef";
  unsigned char bytes[32];
  Sha3 s = {0};
  size_t i;
  sha3_absorb(&s,data,length);
  sha3_finish(&s,bytes);
  for (i = 0; i < 32; i++) {
    out[2*i] = hex[bytes[i] >> 4];
    out[2*i+1] = hex[bytes[i] & 15];
  }
  out[64] = 0;
}
