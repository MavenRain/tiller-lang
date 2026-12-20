/* Exercise the proof verifier after the closed S9 fixture has reduced.
 * Fixed coins are local to this test executable. */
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

/* Directly evaluate every unmasked identity on H. Then falsify one
 * constraint in each component without touching a hash or a file. */
static void local_air(Circuit *c) {
  Hash state = {{81}};
  Air air;
  Matrix p = {0}, w = {0}, a = {0};
  unsigned i;
  air_challenges(c,&state,&air);
  air.alpha = challenge(&state);
  need(air_program(c,&p) && air_trace(c,&w) && air_lookups(&p,&w,&air,&a),"LogUp balances");
  for (i = 0; i < p.rows; i++) {
    E program[FIXED], main[MAIN], aux[AUX], next;
    unfold_row(program,row(&p,i),FIXED,0);
    unfold_row(main,row(&w,i),MAIN,0);
    unfold_row(aux,row(&a,i),AUX,1);
    next = load_ext(row(&a,(i+1)%p.rows)+3*SUM);
    need(eeq(air_constraints(&air,program,main,aux,next),base(0)),"identity on H");
    if (i == 8) {
      unsigned j;
      for (j = 0; j < MAIN; j++) {
        main[j] = eadd(main[j],base(1));
        need(!eeq(air_constraints(&air,program,main,aux,next),base(0)),"trace mutation");
        main[j] = esub(main[j],base(1));
      }
      for (j = 0; j < AUX; j++) {
        aux[j] = eadd(aux[j],base(1));
        need(!eeq(air_constraints(&air,program,main,aux,next),base(0)),"aux mutation");
        aux[j] = esub(aux[j],base(1));
      }
      program[CLAIM] = eadd(program[CLAIM],base(1));
      need(!eeq(air_constraints(&air,program,main,aux,next),base(0)),"claim mutation");
    }
  }
  free(a.data);
  a = (Matrix){0};
  row(&w,0)[FREQ]++;
  need(!air_lookups(&p,&w,&air,&a) && a.data,"false byte multiplicity");
  free(p.data);
  free(a.data);
  free(w.data);
}

static unsigned long mutations;

static void bad_proof(Circuit *c, Hash statement, Proof proof, size_t pos) {
  proof.data[pos] ^= 1;
  need(verify_execution(c,statement,proof.data,proof.len) == PROOF_INVALID,"altered byte");
  proof.data[pos] ^= 1;
}

/* A path is an independent, mandatory predicate with the same prefix
 * (transcript, query, index and root) for every byte of that opening.
 * Reuse that prefix, then run the production authenticator for each
 * single-byte mutation. Also run the full verifier once per opening. */
static void path_bytes(Reader *in, Verifier *v, Circuit *c, Hash statement, Proof proof,
                       unsigned tag, unsigned len, unsigned width, unsigned index) {
  F values[6*AUX];
  Reader original = *in;
  size_t start = (size_t)(in->s-proof.data), i;
  need(width <= 3*AUX && authenticate(in,v->roots[tag],tag,len,width,index,values),
       "honest opening");
  bad_proof(c,statement,proof,start+HASH_SIZE);
  for (i = start; i < proof.len-in->left; i++) {
    Reader trial = original;
    proof.data[i] ^= 1;
    need(!authenticate(&trial,v->roots[tag],tag,len,width,index,values),"altered opening");
    proof.data[i] ^= 1;
    mutations++;
  }
}

static void every_byte(Circuit *c, Hash statement, Proof proof) {
  Verifier v = {0};
  Reader in = {proof.data,proof.len};
  Hash state = statement;
  unsigned j, n = domain_size(c);
  size_t i;
  need(verify_start(c,&in,&state,&v) == PROOF_OK,"valid header");
  for (i = 0; i < proof.len-in.left; i++) {
    bad_proof(c,statement,proof,i);
    mutations++;
  }
  for (j = 0; j < QUERIES; j++) {
    unsigned len = n*EXPANSION, idx = query_index(&state,len/2), tag = 3;
    path_bytes(&in,&v,c,statement,proof,0,len,MAIN,idx);
    path_bytes(&in,&v,c,statement,proof,1,len,3*AUX,idx);
    path_bytes(&in,&v,c,statement,proof,2,len,3*PIECES,idx);
    for (len /= 2; len > FINAL*EXPANSION/2; len /= 2) {
      idx %= len/2;
      path_bytes(&in,&v,c,statement,proof,tag++,len,3,idx);
    }
  }
  need(!in.left && mutations == proof.len,"mutation coverage");
  printf("proof: every byte refused (%lu positions, one bit per byte)\n",mutations);
}

/* Keep the Merkle openings and the query coins fixed. Every algebraic
 * link of the batch, folds and final polynomial must still be checked. */
static void folds(Circuit *c, Hash statement, Proof proof) {
  Verifier v = {0};
  Reader body = {proof.data,proof.len};
  Hash state = statement;
  unsigned j;
  need(verify_start(c,&body,&state,&v) == PROOF_OK,"open FRI transcript");
  for (j = 0; j < v.rounds+3; j++) {
    Reader test = body;
    Hash coins = state;
    Verifier other = v;
    E *changed = j < v.rounds ? &other.fold[j] :
                 j == v.rounds ? &other.final[0] :
                 j == v.rounds+1 ? &other.batch.next : &other.batch.constant;
    *changed = eadd(*changed,base(1));
    need(!fri_verify(&test,&other,&coins),"changed algebraic link");
  }
}

static void masks(Circuit *c) {
  Matrix h = {0}, d = {0};
  Coins coins = {0};
  F *tmp;
  unsigned i, j;
  need(air_trace(c,&h) && matrix(&d,h.rows*EXPANSION,h.width),"mask matrix");
  need(h.rows >= 512 && 4*QUERIES+2 < h.rows,"hiding margin covers shifted openings");
  tmp = malloc(d.rows*sizeof(F));
  need(tmp && extend_coset(&h,&d,&coins),"masked extension");
  for (j = 0; j < h.width; j++) {
    unsigned nonzero = 0;
    for (i = 0; i < d.rows; i++) tmp[i] = row(&d,i)[j];
    fft(tmp,d.rows,OFFSET,1);
    for (i = 2*h.rows; i < d.rows; i++) need(!tmp[i],"mask degree");
    for (i = 0; i < h.rows; i++) {
      if (tmp[h.rows+i]) nonzero++;
      tmp[i] = fadd(tmp[i],tmp[h.rows+i]);
    }
    need(nonzero > h.rows/2,"polynomial hiding independent of leaf salts");
    fft(tmp,h.rows,1,0);
    for (i = 0; i < h.rows; i++) need(tmp[i] == row(&h,i)[j],"mask vanishes on H");
  }
  free(tmp);
  free(h.data);
  free(d.data);
}

static void bad_encoding(Circuit *c, Hash statement, Proof proof) {
  size_t at = 4+4*HASH_SIZE;
  unsigned char saved[8], ext[24], small_buf[256];
  unsigned i;
  Reader r;
  E e;
  Commitment bad = {0}, cm = {0};
  Coins coins = {0};
  Proof open = {small_buf,0};
  F pair[2];
  memcpy(saved,proof.data+at,8);
  put64(proof.data+at,PRIME);
  need(verify_execution(c,statement,proof.data,proof.len) == PROOF_INVALID,"noncanonical field");
  memcpy(proof.data+at,saved,8);
  need(verify_execution(c,statement,proof.data,0) == PROOF_INVALID,"empty proof");
  for (i = 0; i < 3; i++) {
    unsigned j;
    for (j = 0; j < 3; j++) put64(ext+8*j,PRIME-1);
    r = (Reader){ext,sizeof(ext)};
    need(read_ext(&r,&e) && !r.left &&
         e.c[0] == PRIME-1 && e.c[1] == PRIME-1 && e.c[2] == PRIME-1,"canonical read_ext");
    put64(ext+8*i,PRIME);
    r = (Reader){ext,sizeof(ext)};
    need(!read_ext(&r,&e),"reject PRIME in read_ext");
    put64(ext+8*i,UINT64_MAX);
    r = (Reader){ext,sizeof(ext)};
    need(!read_ext(&r,&e),"reject UINT64_MAX in read_ext");
  }
  bad.matrix.rows = 1;
  need(!commit(&bad,&coins,0),"reject 1-row commit");
  bad.matrix.rows = 3;
  need(!commit(&bad,&coins,0),"reject non-power-of-two commit");
  need(matrix(&cm.matrix,2,1) && commit(&cm,&coins,0),"2-row commitment");
  need(!open_pair(&open,&cm,1),"reject out-of-range open_pair");
  row(&cm.matrix,0)[0] = PRIME;
  free(cm.nodes);
  free(cm.salts);
  cm.nodes = NULL;
  cm.salts = NULL;
  need(commit(&cm,&coins,0),"commit noncanonical leaf");
  open.len = 0;
  need(open_pair(&open,&cm,0),"open noncanonical leaf");
  r = (Reader){open.data,open.len};
  need(!authenticate(&r,cm.nodes[1],0,2,1,0,pair),"authenticate rejects PRIME leaf");
  release_commitment(&cm);
}

/* The CLI gate checks this whole receipt, including TIR1, model,
 * claim and table digests. Use its statement with test-only coins. */
static Hash fixture_statement(void) {
  Hash h;
  char buf[2048], *start;
  const char *field = "\"statement\":\"";
  unsigned i;
  FILE *f = fopen("test/s9/model.verify.json","rb");
  need(f && fgets(buf,sizeof(buf),f) && !fclose(f),"read pinned receipt");
  start = strstr(buf,field);
  need(start != NULL,"find statement");
  start += strlen(field);
  need(strspn(start,"0123456789abcdef") == 2*HASH_SIZE &&
       start[2*HASH_SIZE] == '"',"statement encoding");
  for (i = 0; i < HASH_SIZE; i++) {
    unsigned b;
    need(sscanf(start+2*i,"%2x",&b) == 1,"statement byte");
    h.b[i] = (unsigned char)b;
  }
  return h;
}

int main(int argc, char **argv) {
  Circuit c = {0};
  Hash statement = fixture_statement(), secret = {{2}};
  Proof p, second;
  unsigned i;
  checked_fixture(&c);
  local_air(&c);
  masks(&c);
  need(prove_execution(&c,statement,&secret,&p) == PROOF_OK,"produce proof");
  need(verify_execution(&c,statement,p.data,p.len) == PROOF_OK,"verify proof");
  folds(&c,statement,p);
  bad_encoding(&c,statement,p);
  need(prove_execution(&c,statement,&secret,&second) == PROOF_OK &&
       p.len == second.len && !memcmp(p.data,second.data,p.len),"fixed test coins");
  free(second.data);
  secret.b[0]++;
  need(prove_execution(&c,statement,&secret,&second) == PROOF_OK &&
       second.len == p.len && memcmp(p.data+36,second.data+36,HASH_SIZE) &&
       verify_execution(&c,statement,second.data,second.len) == PROOF_OK,"fresh commitments");
  free(second.data);
  need(verify_execution(&c,secret,p.data,p.len) == PROOF_INVALID,"wrong statement");
  need(verify_execution(&c,statement,p.data,p.len-1) == PROOF_INVALID,"short proof");
  {
    unsigned char *extra = malloc(p.len+1);
    need(extra != NULL,"trailing buffer");
    memcpy(extra,p.data,p.len);
    extra[p.len] = 0;
    need(verify_execution(&c,statement,extra,p.len+1) == PROOF_INVALID,"trailing byte");
    free(extra);
  }
  c.gates[8].output++;
  need(verify_execution(&c,statement,p.data,p.len) == PROOF_INVALID,"changed output");
  need(prove_execution(&c,statement,&secret,&second) == PROOF_RELATION,"false output");
  c.gates[8].output--;
  c.gates[8].x.id++;
  need(verify_execution(&c,statement,p.data,p.len) == PROOF_INVALID,"changed wire");
  need(prove_execution(&c,statement,&secret,&second) == PROOF_RELATION,"wrong wire");
  c.gates[8].x.id--;
  c.gates[0].x.value++;
  need(verify_execution(&c,statement,p.data,p.len) == PROOF_INVALID,"changed ROM");
  c.gates[0].x.value--;
  for (i = 0; i < c.rows; i++) {
    Gate *g = c.gates+i;
    if (g->x.id) g->x.value = 0;
    if (g->y.id) g->y.value = 0;
    g->z = 0;
  }
  need(verify_execution(&c,statement,p.data,p.len) == PROOF_OK,"verify without witness");
  printf("proof: %zu rows, %u padded, %zu bytes, honest proofs and false relations checked\n",
         c.rows,domain_size(&c),p.len);
  fflush(stdout);
  if (argc == 1) every_byte(&c,statement,p);
  else need(argc == 2 && !strcmp(argv[1],"--quick"),"usage");
  free(p.data);
  free(c.gates);
  return 0;
}
