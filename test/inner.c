/* Read the uncompressed opening witness natively. No recursive weights
 * or WHIR code are used for these checks. */
#include "proof_fixture.h"
#include "../src/inner.h"
#include "../src/recursive.h"

static int permutation(const Poseidon *p, F *state, const F *part) {
  F inputs[BOXES];
  poseidon_permute(p,state,inputs);
  return !memcmp(inputs,part+RATE,sizeof(inputs));
}

static int path(const Poseidon *p, const InnerShape *s, unsigned index,
                const Hash *root, const F *part, F *data) {
  F state[PWIDTH] = {0};
  unsigned node = s->leaves+index, i, j;
  state[8] = 1;
  state[9] = s->tag;
  state[10] = node;
  state[11] = s->arity*s->width;
  for (i = 0; i < s->blocks; i++, part += STRIDE) {
    for (j = 0; j < 8; j++) {
      state[j] = fadd(state[j],part[j]);
      data[i*8+j] = part[j];
    }
    if (!permutation(p,state,part)) return 0;
  }
  while (node > 1) {
    if (node & 1) memcpy(state+4,state,4*sizeof(F));
    memcpy(state+((node & 1) ? 0 : 4),part,4*sizeof(F));
    state[8] = 2;
    state[9] = s->tag;
    state[10] = node >>= 1;
    state[11] = s->arity*s->width;
    if (!permutation(p,state,part)) return 0;
    part += STRIDE;
  }
  for (j = 0; j < 4; j++) if (state[j] != get64(root->b+8*j)) return 0;
  return 1;
}

static int native(const Poseidon *p, const Inner *in, const F *part) {
  unsigned q;
  for (q = 0; q < QUERIES; q++) {
    const Verifier *v = &in->v;
    F leaf[INNER_TREES][64], offset = OFFSET, x;
    unsigned index = in->index[q], tag, i, round = 1;
    E a, b, expected, actual = base(0);
    for (tag = 0; tag < INNER_TREES; tag++) {
      const InnerShape *s = in->tree+tag;
      if (!path(p,s,index%s->leaves,v->roots+tag,part,leaf[tag])) return 0;
      part += STRIDE*(s->height+s->blocks);
    }
    x = fmul(offset,fpow(root_of(EXPANSION*v->n),index));
    a = deep_value(&v->batch,x,leaf[0],leaf[1],leaf[2]);
    b = deep_value(&v->batch,fsub(0,x),leaf[0]+MAIN,leaf[1]+3*AUX,leaf[2]+3*PIECES);
    expected = fold_pair(a,b,v->fold[0],finv(x));
    offset = fmul(offset,offset);
    for (tag = 3; tag < INNER_TREES; tag++) {
      const InnerShape *s = in->tree+tag;
      unsigned count = s->arity;
      E lane[MAX_ARITY];
      for (i = 0; i < count; i++) lane[i] = load_ext(leaf[tag]+3*i);
      if (!eeq(lane[index/s->leaves],expected)) return 0;
      index %= s->leaves;
      x = fmul(offset,fpow(root_of(s->rows),index));
      while (count > 1) {
        F u = x, step = root_of(count);
        count >>= 1;
        for (i = 0; i < count; i++) {
          lane[i] = fold_pair(lane[i],lane[i+count],v->fold[round],finv(u));
          u = fmul(u,step);
        }
        round++;
        x = fmul(x,x);
        offset = fmul(offset,offset);
      }
      expected = lane[0];
    }
    for (i = FINAL; i; i--) actual = eadd(scale(actual,x),v->final[i-1]);
    if (!eeq(actual,expected) || round != v->rounds) return 0;
  }
  return 1;
}

/* Change one input and one S-box preimage separately in every leaf
 * block and at every sibling. Each trial keeps the original root. */
static void altered_paths(const Poseidon *p, const Inner *in, F *tape) {
  unsigned q, t, at = 0, paths = 0;
  for (q = 0; q < QUERIES; q++) {
    for (t = 0; t < INNER_TREES; t++) {
      const InnerShape *s = in->tree+t;
      const Hash *root = in->v.roots+t;
      unsigned index = in->index[q]%s->leaves, block;
      F *part = tape+at, data[64];
      for (block = 0; block < s->blocks+s->height; block++, at += STRIDE) {
        F *word = tape+at;
        F *box = word+RATE+BOXES-1;
        *word = fadd(*word,1);
        need(!path(p,s,index,root,part,data),"altered leaf or sibling");
        *word = fsub(*word,1);
        *box = fadd(*box,1);
        need(!path(p,s,index,root,part,data),"altered preimage");
        *box = fsub(*box,1);
      }
      need(path(p,s,index,root,part,data),"restored path");
      paths++;
    }
  }
  need(at == tape_used(in) && paths == QUERIES*INNER_TREES,"native coverage");
  printf("inner: %u restored paths, %u input and %u preimage mutations refused\n",
         paths,at/STRIDE,at/STRIDE);
}

static void bounds(void) {
  Inner in = {0};
  unsigned n, t;
  for (n = 512; n <= CIRCUIT_LIMIT; n *= 2) {
    unsigned rows = EXPANSION*n;
    inner_shapes(&in,n);
    for (t = 0; t < INNER_TREES; t++) {
      const InnerShape *s = in.tree+t;
      need(s->rows==rows && (1u<<s->height)==s->leaves,"public dimensions");
      need(s->bits && s->bits <= 4 && s->blocks <= 8,"coset size");
      need(s->blocks*8 >= s->width*s->arity+4,"salt space");
      if (t >= 2) rows >>= s->bits;
    }
    need(rows == FINAL*EXPANSION/2 && tape_used(&in) <= TAPE_SIZE,"advice bound");
    printf("inner: n=%u permutations=%u slots=%u\n",n,tape_used(&in)/STRIDE,tape_used(&in));
  }
  inner_shapes(&in,32);
  for (t = 3; t < INNER_TREES; t++) need(in.tree[t].bits <= 4,"small shape no underflow");
}

/* Compare the full public coefficient tables with the verifier's
 * short evaluation. These probes leave all authenticated values fixed. */
static E check_relation(const Poseidon *p, const Inner *in, const F *tape,
                        Mixing mix, RecWeight *w, int check_eval) {
  E result, global, point[TAPE_BITS];
  RecWeight at[REC_END];
  unsigned i, j, n;
  memset(w,0,sizeof(*w)*TAPE_SIZE);
  result = global = rec_expand(p,in,mix,w);
  for (i = 0; i < TAPE_SIZE; i++) {
    if (tape[i]) {
      result = eadd(result,scale(w[i].linear,tape[i]));
      result = eadd(result,scale(w[i].seventh,fpow(tape[i],7)));
    }
  }
  if (!check_eval) return result;
  for (i = 0; i < TAPE_BITS; i++) point[i] = (E){{1000+i,31+i,i*i+2}};
  need(eeq(global,rec_evaluate(p,in,mix,point,at)),"public constant");
  for (n = TAPE_SIZE, i = 0; n > REC_END; n >>= 1, i++) {
    for (j = 0; j < n/2; j++) {
      RecWeight l = w[2*j], r = w[2*j+1];
      w[j].linear = eadd(l.linear,emul(point[i],esub(r.linear,l.linear)));
      w[j].seventh = eadd(l.seventh,emul(point[i],esub(r.seventh,l.seventh)));
    }
  }
  for (j = 0; j < REC_END; j++)
    need(eeq(w[j].linear,at[j].linear) && eeq(w[j].seventh,at[j].seventh),"recursive MLE");
  return result;
}

/* With all other coordinates and the challenges fixed, a change from
 * x to x+1 must disturb the relation in each used slot. Padding has
 * no interpretation and must have zero weight. */
static void coverage(const Inner *in, const F *tape, const RecWeight *w) {
  unsigned q, t, block, j, at = 0, used = 0;
  for (q = 0; q < QUERIES; q++) {
    for (t = 0; t < INNER_TREES; t++) {
      const InnerShape *s = in->tree+t;
      for (block = 0; block < s->blocks+s->height; block++) {
        unsigned inputs = block < s->blocks ? RATE : DIGEST_WORDS;
        for (j = 0; j < STRIDE; j++, at++) {
          int active = j < inputs || (j >= RATE && j < RATE+BOXES);
          if (active) {
            F x = tape[at], delta = fsub(fpow(fadd(x,1),7),fpow(x,7));
            E change = eadd(w[at].linear,scale(w[at].seventh,delta));
            need(!eeq(change,base(0)),"unbound input or S-box");
            used++;
          } else {
            need(eeq(w[at].linear,base(0)) && eeq(w[at].seventh,base(0)),"reserved slot");
          }
        }
      }
    }
  }
  need(at == tape_used(in),"covered opening layout");
  for (; at < TAPE_SIZE; at++)
    need(eeq(w[at].linear,base(0)) && eeq(w[at].seventh,base(0)),"tail padding");
  printf("recursion: %u used slots respond to a unit change, %u padding slots checked\n",
         used,TAPE_SIZE-used);
}

static void algebra(const Poseidon *p, Inner *in, F *tape) {
  RecWeight *w = calloc(TAPE_SIZE,sizeof(*w));
  Hash transcript = {{193}};
  Mixing mix = rec_challenges(&transcript);
  unsigned j;
  need(w != NULL,"constraint allocation");
  need(eeq(check_relation(p,in,tape,mix,w,1),base(0)),"valid recursive relation");
  need(eeq(check_relation(p,in,tape,mix,w,0),base(0)),"unrestricted weights");
  coverage(in,tape,w);
  for (j = 0; j < in->v.rounds+4; j++) {
    E *target = j < in->v.rounds ? &in->v.fold[j] :
                j == in->v.rounds ? in->v.final :
                j == in->v.rounds+1 ? &in->v.batch.constant :
                j == in->v.rounds+2 ? &in->v.batch.next : &in->v.batch.eta;
    E saved = *target;
    *target = eadd(*target,base(1));
    need(!eeq(check_relation(p,in,tape,mix,w,0),base(0)),"changed fold or batch");
    *target = saved;
  }
  free(w);
  puts("recursion: full relation, both weight evaluations, held-path algebra ok");
}

int main(void) {
  Circuit c = {0};
  Proof proof = {0};
  Coins coins = {0};
  Poseidon p;
  Inner in = {0};
  Hash writer = {{79}}, reader = writer;
  F *tape = calloc(TAPE_SIZE,sizeof(*tape));
  Reader msg;
  unsigned i;
  bounds();
  poseidon_init(&p);
  coins.key.b[0] = 123;
  checked_fixture(&c);
  proof.data = malloc(PROOF_CAP);
  need(proof.data && tape,"inner workspace");
  {
    Circuit empty = {0}, oversized = {0};
    Hash check = writer;
    oversized.rows = 524289;
    need(inner_prove(&empty,&p,&coins,&check,&proof,tape)==PROOF_RELATION && !proof.len,
         "reject empty circuit");
    need(inner_prove(&oversized,&p,&coins,&check,&proof,tape)==PROOF_RELATION && !proof.len,
         "reject oversized circuit before finish_fold");
  }
  need(inner_prove(&c,&p,&coins,&writer,&proof,tape)==PROOF_OK,"proving");
  need(proof.len == INNER_BYTES,"envelope length");
  for (i = 0; i < c.rows; i++) {
    Gate *g = &c.gates[i];
    if (g->x.id) g->x.value = 0;
    if (g->y.id) g->y.value = 0;
    g->z = 0;
  }
  msg = (Reader){proof.data,proof.len};
  need(inner_read(&c,&reader,&msg,&in)==PROOF_OK && !msg.left,"public checks");
  need(!memcmp(reader.b,writer.b,HASH_SIZE),"same transcript");
  need(native(&p,&in,tape),"full inner path and fold verification");
  algebra(&p,&in,tape);
  for (i = 0; i < in.v.rounds; i++) {
    E saved = in.v.fold[i];
    in.v.fold[i] = eadd(saved,base(1));
    need(!native(&p,&in,tape),"false fold");
    in.v.fold[i] = saved;
  }
  tape[0] = fadd(tape[0],1);
  need(!native(&p,&in,tape),"false opening");
  tape[0] = fsub(tape[0],1);
  altered_paths(&p,&in,tape);
  need(native(&p,&in,tape),"restored inner proof");
  puts("inner: erased trace, 96 native queries, every fold and opening mutation ok");
  free(proof.data);
  free(tape);
  free(c.gates);
  return 0;
}
