#include "../src/sha3.h"
#include <stdio.h>
#include <string.h>

static int vector(const void *input, size_t n, const char *expected) {
  char hex[DIGEST_SIZE];
  sha3_256(input, n, hex);
  if (!strcmp(hex, expected)) return 1;
  fprintf(stderr, "SHA3-256: %zu bytes gave %s\n", n, hex);
  return 0;
}

int main(void) {
  unsigned char message[200];
  memset(message, 0xa3, sizeof(message));
  if (!vector("", 0, "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a") ||
      !vector("abc", 3, "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532") ||
      !vector(message, sizeof(message),
              "79f38adec5c20307a98ef76e8324afbfd46cfd81b22e3973c65fa1bd9de31787"))
    return 1;
  puts("sha3: empty, abc and two-block vectors ok");
  return 0;
}
