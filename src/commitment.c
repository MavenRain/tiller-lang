/* Canonical encoding, independently tagged SHA3-256 domains and salted
 * Merkle openings. All tree shapes are chosen by the verifier. */
#include "proof.h"
#include <stdlib.h>
#include <string.h>

void put64(unsigned char *p, F x) {
  unsigned j;
  for (j = 0; j < 8; j++) p[j] = (unsigned char)(x >> (8*j));
}

F get64(const unsigned char *p) {
  F x = 0;
  unsigned j;
  for (j = 0; j < 8; j++) x |= (F)p[j] << (8*j);
  return x;
}

void absorb_word(Sha3 *h, F x) {
  unsigned char b[8];
  put64(b,x);
  sha3_absorb(h,b,sizeof(b));
}

Hash hash_end(Sha3 *h) {
  Hash d;
  sha3_finish(h,d.b);
  return d;
}

void bind_hash(Hash *state, unsigned domain, const void *p, size_t size) {
  Sha3 h = {0};
  sha3_absorb(&h,"Tiller/FS1",10);
  absorb_word(&h,domain);
  sha3_absorb(&h,state->b,HASH_SIZE);
  absorb_word(&h,size);
  sha3_absorb(&h,p,size);
  /* TPW1 also uses this encoding to derive its secret coin stream. */
  sha3_finish(&h,state->b);
  wipe_bytes(&h,sizeof(h));
}

E challenge(Hash *state) {
  E r;
  do {
    bind_hash(state,1,NULL,0);
    r.c[0] = get64(state->b);
    r.c[1] = get64(state->b+8);
    r.c[2] = get64(state->b+16);
  } while (r.c[0] >= PRIME || r.c[1] >= PRIME || r.c[2] >= PRIME ||
           (!r.c[1] && !r.c[2]));
  return r;
}

unsigned query_index(Hash *state, unsigned pairs) {
  bind_hash(state,2,NULL,0);
  return (unsigned)get64(state->b) & (pairs-1);
}

void wipe_bytes(void *p, size_t n) {
  volatile unsigned char *b = p;
  while (n--) *b++ = 0;
}

/* Secret counter stream. A candidate outside the field is discarded.
 * Salts consume entire blocks, independently of partially used words. */
static Hash block(Coins *coins) {
  Sha3 h = {0};
  Hash out;
  sha3_absorb(&h,"Tiller/coins1",13);
  sha3_absorb(&h,coins->key.b,HASH_SIZE);
  absorb_word(&h,coins->counter++);
  out = hash_end(&h);
  wipe_bytes(&h,sizeof(h));
  return out;
}

F random_field(Coins *coins) {
  F x;
  do {
    if (!coins->left) {
      coins->block = block(coins);
      coins->left = 4;
    }
    x = get64(coins->block.b + 8*(--coins->left));
  } while (x >= PRIME);
  return x;
}

E load_ext(const F *p) { return (E){{p[0],p[1],p[2]}}; }

void store_ext(F *p, E x) {
  p[0] = x.c[0];
  p[1] = x.c[1];
  p[2] = x.c[2];
}

int matrix(Matrix *a, unsigned rows, unsigned width) {
  a->rows = rows;
  a->width = width;
  a->data = calloc((size_t)rows*width,sizeof(F));
  return a->data != NULL;
}

F *row(Matrix *a, unsigned i) { return a->data + (size_t)i*a->width; }

void release_commitment(Commitment *c) {
  if (c->salts) wipe_bytes(c->salts,(size_t)(c->matrix.rows/2)*sizeof(Hash));
  free(c->matrix.data);
  free(c->nodes);
  free(c->salts);
  *c = (Commitment){0};
}

static Hash leaf(unsigned tag, unsigned index, Hash salt, unsigned width,
                 const F *a, const F *b) {
  Sha3 h = {0};
  unsigned i;
  sha3_absorb(&h,"Tiller/leaf1",12);
  absorb_word(&h,tag);
  absorb_word(&h,index);
  absorb_word(&h,width);
  sha3_absorb(&h,salt.b,HASH_SIZE);
  for (i = 0; i < width; i++) absorb_word(&h,a[i]);
  for (i = 0; i < width; i++) absorb_word(&h,b[i]);
  return hash_end(&h);
}

static Hash parent(Hash left, Hash right) {
  Sha3 h = {0};
  sha3_absorb(&h,"Tiller/node1",12);
  sha3_absorb(&h,left.b,HASH_SIZE);
  sha3_absorb(&h,right.b,HASH_SIZE);
  return hash_end(&h);
}

int commit(Commitment *c, Coins *coins, unsigned tag) {
  unsigned i, half;
  if (c->matrix.rows < 2 || (c->matrix.rows & (c->matrix.rows-1))) return 0;
  half = c->matrix.rows/2;
  c->tag = tag;
  c->nodes = calloc((size_t)2*half,sizeof(Hash));
  c->salts = calloc(half,sizeof(Hash));
  if (!c->nodes || !c->salts) return 0;
  for (i = 0; i < half; i++) {
    c->salts[i] = block(coins);
    c->nodes[half+i] = leaf(tag,i,c->salts[i],c->matrix.width,
                           row(&c->matrix,i),row(&c->matrix,i+half));
  }
  while (--i) c->nodes[i] = parent(c->nodes[2*i],c->nodes[2*i+1]);
  return 1;
}

int proof_bytes(Proof *p, const void *data, size_t len) {
  if (len > PROOF_CAP-p->len) return 0;
  memcpy(p->data+p->len,data,len);
  p->len += len;
  return 1;
}

int read_bytes(Reader *r, void *out, size_t size) {
  if (size > r->left) return 0;
  memcpy(out,r->s,size);
  r->s += size;
  r->left -= size;
  return 1;
}

static int write_words(Proof *p, const F *words, unsigned n) {
  unsigned i;
  if (n > (PROOF_CAP-p->len)/8) return 0;
  for (i = 0; i < n; i++, p->len += 8) put64(p->data+p->len,words[i]);
  return 1;
}

static int read_words(Reader *r, F *out, unsigned n) {
  unsigned i;
  if (n > r->left/8) return 0;
  for (i = 0; i < n; i++) {
    out[i] = get64(r->s);
    if (out[i] >= PRIME) return 0;
    r->s += 8;
    r->left -= 8;
  }
  return 1;
}

int send_ext(Proof *p, E x) { return write_words(p,x.c,3); }
int read_ext(Reader *r, E *x) { return read_words(r,x->c,3); }

int open_pair(Proof *p, const Commitment *c, unsigned index) {
  unsigned half = c->matrix.rows/2, i;
  Matrix m = c->matrix;
  if (c->matrix.rows < 2 || index >= half || !c->salts || !c->nodes) return 0;
  if (!proof_bytes(p,c->salts[index].b,HASH_SIZE) ||
      !write_words(p,row(&m,index),m.width) ||
      !write_words(p,row(&m,index+half),m.width)) return 0;
  for (i = index+half; i > 1; i >>= 1)
    if (!proof_bytes(p,c->nodes[i^1].b,HASH_SIZE)) return 0;
  return 1;
}

int authenticate(Reader *r, Hash root, unsigned tag, unsigned rows,
                 unsigned width, unsigned index, F *pair) {
  Hash salt, node, sibling;
  unsigned i;
  if (index >= rows/2 || !read_bytes(r,salt.b,HASH_SIZE) ||
      !read_words(r,pair,2*width)) return 0;
  node = leaf(tag,index,salt,width,pair,pair+width);
  for (i = index+rows/2; i > 1; i >>= 1) {
    if (!read_bytes(r,sibling.b,HASH_SIZE)) return 0;
    node = i & 1 ? parent(sibling,node) : parent(node,sibling);
  }
  return !memcmp(root.b,node.b,HASH_SIZE);
}
