#ifndef TILLER_PROOF_H
#define TILLER_PROOF_H

#include "circuit.h"
#include "field.h"
#include "sha3.h"

/* A disjoint 16n coset, degree strictly below 2n, paired openings.
 * The smallest trace leaves 512 random coefficients per masked column. */
#define EXPANSION 16u
#define QUERIES 96u
#define FINAL 8u
#define MAX_FOLDS 18u
#define PROOF_CAP (4u * 1024u * 1024u)
#define HASH_SIZE 32u
#define OFFSET 7u

typedef struct { unsigned char b[HASH_SIZE]; } Hash;
typedef struct { Hash key; uint64_t counter; unsigned left; Hash block; } Coins;

typedef struct {
  unsigned rows, width; /* number of base elements per row */
  F *data;
} Matrix;

/* Every leaf authenticates the two rows at opposite coset points. */
typedef struct {
  Matrix matrix;
  unsigned tag;
  Hash *nodes, *salts;
} Commitment;

typedef struct {
  const unsigned char *s;
  size_t left;
} Reader;

typedef struct {
  unsigned char *data;
  size_t len;
} Proof;

typedef enum { PROOF_OK, PROOF_MEMORY, PROOF_RELATION, PROOF_INVALID } ProofStatus;
typedef enum { REFERENCE_FRI, RECURSIVE_WHIR } ProofFormat;

void put64(unsigned char *p, F x);
F get64(const unsigned char *p);
void absorb_word(Sha3 *h, F x);
Hash hash_end(Sha3 *h);
void bind_hash(Hash *state, unsigned domain, const void *p, size_t size);
E challenge(Hash *state);
F random_field(Coins *coins);
unsigned query_index(Hash *state, unsigned pairs);
E load_ext(const F *p);
void store_ext(F *p, E x);
int matrix(Matrix *a, unsigned rows, unsigned width);
F *row(Matrix *a, unsigned i);
void release_commitment(Commitment *c);
int commit(Commitment *c, Coins *coins, unsigned tag);
int proof_bytes(Proof *p, const void *data, size_t len);
int read_bytes(Reader *r, void *out, size_t size);
int send_ext(Proof *p, E x);
int read_ext(Reader *r, E *x);
int open_pair(Proof *p, const Commitment *c, unsigned index);
int authenticate(Reader *r, Hash root, unsigned tag, unsigned rows,
                 unsigned width, unsigned index, F *pair);

void wipe_bytes(void *p, size_t n);
unsigned domain_size(const Circuit *c);
ProofStatus prove_execution(const Circuit *c, Hash statement, const Hash *secret, Proof *out);
ProofStatus verify_execution(const Circuit *c, Hash statement, const unsigned char *buf,
                             size_t len);

int proof_command(Kernel *k, Program *p, ProofFormat format, int verify,
                  const char *path, const char *claim,
                  int count, char **names, int *bad_name);
#endif
