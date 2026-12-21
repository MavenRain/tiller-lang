/* Independent checks of the recursion permutation and its affine form.
 * The vector is for the width-12 Plonky3 Goldilocks parameters. */
#include "../src/poseidon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const F expected[12] = {
  UINT64_C(0xf292ab67c0f14b03), UINT64_C(0x0a32f1b37656544c),
  UINT64_C(0x053c61ab895498de), UINT64_C(0x02ff92e55b196ffb),
  UINT64_C(0x58176e8f6f58cab2), UINT64_C(0xb0aa1206e7aec0f8),
  UINT64_C(0xe90c13f3dce83ca4), UINT64_C(0xf4da15333edf39c2),
  UINT64_C(0x23b701c053c2ca6c), UINT64_C(0xd233d593dcdfbf58),
  UINT64_C(0x4effa5f9516fb52e), UINT64_C(0x0aaf4489f1f40166)
};

static void require(int ok, const char *what) {
  if (!ok) {
    fprintf(stderr,"poseidon: %s\n",what);
    exit(1);
  }
}

static void audit(const Poseidon *p, unsigned seed) {
  F state[12], original[12], actual[12], boxes[BOXES], powers[BOXES], linear[BOXES];
  unsigned i;
  for (i = 0; i < 12; i++)
    state[i] = original[i] = seed ? fpow(i+seed+2,1234567) : i;
  poseidon_permute(p,state,boxes);
  if (!seed) require(!memcmp(state,expected,sizeof(state)),"permutation vector");
  for (i = 0; i < BOXES; i++) powers[i] = fpow(boxes[i],7);
  poseidon_affine(p,original,powers,linear,actual);
  require(!memcmp(linear,boxes,sizeof(linear)),"all preimages");
  require(!memcmp(state,actual,sizeof(state)),"final state");
  for (i = 0; i < BOXES; i++) {
    powers[i] = fadd(powers[i],1);
    poseidon_affine(p,original,powers,linear,actual);
    require(memcmp(linear,boxes,sizeof(linear)) || memcmp(state,actual,sizeof(state)),
            "unused S-box");
    require(!memcmp(linear,boxes,(i+1)*sizeof(F)),"forward dependency");
    powers[i] = fsub(powers[i],1);
  }
}

int main(void) {
  Poseidon p;
  unsigned j;
  poseidon_init(&p);
  require(p.constants[0]==UINT64_C(0x13dcf33aba214f46),"initial constant");
  require(p.constants[70]==UINT64_C(0xc68be7c94882a24d),"last full rounds");
  for (j = 0; j < 32; j++) audit(&p,j);
  puts("poseidon2: Goldilocks width 12, known answer, 32 traces, all 118 substitutions ok");
  return 0;
}
