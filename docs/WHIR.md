# TPW1 recursive execution proofs

S10 adds a second way to prove the [same closed execution](PROOF.md).
The complete binary proof is **189,876 bytes** at every supported row
count. Its verifier needs the compiler, combined public source, entry
boundary, exact model if present, and ordered names. It can reconstruct
the output line or compare it with an exact external claim. There is no
setup ceremony, stored verification key, external tree, smaller proof
receipt to trust, or separate inner proof to fetch. The source, model,
optional claim and software are public inputs outside the proof size.

Use `prove --whir FILE OUT NAME ...` and
`verify --whir [--claim RUN] FILE PROOF NAME ...` with the ordinary
global options. The successful v2 receipts include `format` (TPW1),
`recursion_slots` (2,097,152) and `whir_queries` (96, 72, 58, 48, 42).
The original `queries` field counts 96 inner queries. The [model
receipt](../test/s10/model.verify.json) pins every field. TPF1 remains
the default and keeps its v1 response. Either verifier rejects a proof
from the other format. No command converts an earlier file.

## Public work and statement

Follow the [public statement](PROOF.md#public-statement) and the
[trace rules](PROOF.md#trace-and-trust-boundary). Use ASCII `Tiller/TPW1`
and the same eight integer parameters, then the following additional
little-endian u64 words before the five hex digests and two raw digests.

| Meaning | Words in order |
| --- | --- |
| Recursive slots, block stride, permutation width, S-boxes per permutation, inner fold groups | 2097152, 128, 12, 118, 5 |
| Outer stages, cap width, polynomial samples, final coefficients | 5, 64, 9, 32 |
| Per stage, in increasing stage order | First four numeric columns in the [stage table](#outer-argument) |

The remaining constants and domain tags are fixed by the version.
Use the same field p = 2^64 - 2^32 + 1 and cubic extension u^3 = 7.
All field coordinates must be strictly below p. Integers and coordinates
are eight bytes, low byte first. An extension element has three
coordinates in ascending degree. Hashes of bytes and all transcript
states use SHA3-256. Start the transcript at the statement and use
[FS1](PROOF.md#tpf1-wire-format) for bindings, challenges and indices.
All index draws are independent transcript steps with replacement.

The public compiler checks and specializes the program, builds TIR1
and TWT1, records wiring, table cells and pins, and clears intermediate
operands and results. The verifier still interpolates fixed columns,
computes the public lookup average and checks the AIR identity at z.
This public work scales with the program and domain. The [recursive
argument](../src/recursive.c) covers the inner verifier's remaining
work, namely authenticating each queried row and checking the DEEP
values and every fold through the terminal polynomial.

S11 keeps these protocol parameters and the full public binding.
The [transported matrix](RUN.md#changing-a-layout) has seven active
rows, padded to 512. Its [TPW1 receipt](../test/s11/layout.tpw.verify.json)
has the same TIR1 entry, whole base, TWT1 commitment, source, stimulus,
output and table as the [TPF1 receipt](../test/s11/layout.tpf.verify.json).
The protocol-specific statement differs. Checking the equivalence and
choosing the coordinate wires remain [public compiler work](PROOF.md#trace-and-trust-boundary).

## Inner protocol

Use steps 1 through 5 of [commitments and low degree](PROOF.md#commitments-and-low-degree)
with the following commitments. Keep the 512-row minimum, 16n
evaluation coset, 2n degree bound, main and auxiliary masks, five
quotient pieces, independent R and 26 evaluation claims. Tags 10, 11,
12 and 4 bind the three roots and claims as in TPF1.

The [inner commitment](../src/inner_tree.c) uses [Poseidon2](https://eprint.iacr.org/2023/323)
over Goldilocks, width 12, exponent 7, with four full rounds on each
side of 22 partial rounds. Use the [Plonky3 width-12 constants and
matrix convention](https://docs.rs/p3-goldilocks/latest/src/p3_goldilocks/poseidon2.rs.html).
[poseidon.c](../src/poseidon.c) generates the 118 constants with Grain.
The [known-answer test](../test/poseidon.c) covers the permutation on
the state 0 through 11. An inner root consists of four canonical words.

For an array of m rows and a group of b binary folds let a = 2^b and
l = m/a. Leaf i contains rows i + j*l for j from 0 through a-1.
Concatenate row-major coordinates and add at least four random field
words, filling complete eight-word blocks. The tree numbers the root 1,
its children 2 and 3, and the leaves l through 2l-1.

* Start a leaf with eight zero words followed by (1, tree tag, node,
  number of data words before salt). Add each message block to the
  first eight words and permute the entire state. Keep the first four
  output words of the last permutation.
* A parent permutes the left and right four-word digests followed by
  (2, tree tag, node, same data count), once. Keep the first four words.

Trees 0, 1 and 2 have 16n rows of widths 12, 24 and 18 and use the
same first fold (b = 1). The [inner prover](../src/inner.c) then
commits four folded arrays of width 3, tags 3 through 6. There are
log2(2n/8) binary folds altogether. In each later group take up to
four of the remaining folds, reserving at least one for each group
still to come. The groups for n = 512 are 1, 3, 1, 1, 1. At the cap
they are 1, 4, 4, 4, 3.

Draw one challenge per binary fold. The initial three trees and the
DEEP transcript precede the first challenge. Bind each folded root
with tag 5 before its group. A fold sends opposite values A and B at
x and -x to (A+B)/2 + r*(A-B)/(2x) at x^2. Use the complete leaf
coset for all folds within a group. Bind eight final coefficients
with tag 6 before drawing 96 indices below 8n. Reduce the incoming
index modulo l at each tree. Its integer quotient by l selects the
lane that must match the prior group's folded value. At the last
group compare with evaluation of the eight coefficients.

## Recursive relation

[The native test](../test/inner.c) checks the inner openings directly.
TPW1 instead commits the following private witness to its outer protocol.
Use 2^21 base-field slots in query order, then tree order, then order
from the leaf to its root. Each permutation takes 128 slots.

| Slots within a block | Interpretation |
| --- | --- |
| 0 through 7 | Leaf message including salts, or a sibling in 0 through 3 for a parent |
| 8 through 125 | Inputs to the 118 seventh powers in round and word order, after adding round constants |
| 126 and 127 | Reserved |

The prover zero-fills unused positions. These positions have zero
weight. The verifier derives the layout, orientation and lane indices
from public dimensions and transcript draws. The largest supported
layout uses 14,304 blocks, or 1,830,912 slots including block padding.

Once the initial outer cap is bound, draw extension challenges B, D,
F and A in that order. For block i, replace each seventh power by the
seventh power of the corresponding witness word. Subtract each computed
preimage from the proposed word. For a root also subtract the public
digest from the four computed output words. Weight the 118 differences
in order by B^0 through B^117, and the four root differences, when
present, by B^118 through B^121. Multiply the result by D^i. The first
block has i = 0. Chain outputs into the next absorption or the indicated
side of a parent. These connections use the actual affine outputs of the
preceding block.

For each group, subtract the selected next value or terminal evaluation
from the group's fold. Weight these differences in query and group order
by A*F^j, starting at j = 0 and continuing across queries. Evaluate the
initial DEEP expression directly on the first three sets of opened words.

Every operation between the seventh powers is affine. In particular
the DEEP denominators, coset coordinates and fold challenges are public.
For witness words v the combined equation therefore has the form

```text
C + sum_i (L[i] * v[i] + H[i] * v[i]^7) = 0.
```

The prover expands the two coefficient tables. The verifier derives
the constant and the two tables restricted to the final point from the
same public wiring. It evaluates the linearized permutation on a zero
input and unit vectors to get the coefficients for each kind of
connection. Factoring the Boolean equality basis by slot and block
avoids materializing the full tables at verification. All three
quantities are recomputed, never supplied by the prover.

## Outer argument

TPW1 uses [WHIR, Construction 5.1](https://eprint.iacr.org/2024/1586.pdf)
for the constrained Reed-Solomon code on those slots. The following
choices specify this implementation's coefficient convention, batching
and wire encoding. The first table entry is the coefficient of degree
zero. Boolean bit zero varies fastest and folds first.

| Coefficients | Bits folded | Rate denominator | Queries | Evaluation points | Siblings per opening | Bytes per opening |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 2,097,152 | 4 | 8 | 96 | 16,777,216 | 14 | 608 |
| 131,072 | 3 | 16 | 72 | 2,097,152 | 12 | 608 |
| 16,384 | 3 | 32 | 58 | 524,288 | 10 | 544 |
| 2,048 | 3 | 64 | 48 | 131,072 | 8 | 480 |
| 256 | 3 | 128 | 42 | 32,768 | 6 | 416 |

Use the subgroup of the indicated evaluation size m multiplied by 7,
with generator 7^((p-1)/m). A stage with b bits uses m/2^b leaves.
As for the inner trees, a leaf is a full coset. The first stage has
base-field values and subsequent stages have extension values.
Each [outer tree](../src/whir_tree.c) stops at a cap of 64 hashes,
ordered left to right. Number stages 0 through 4.

1. Bind the first cap and derive B, D, F, A as above. Start the
   sumcheck target at -C. Use the multilinear extensions of L, H and
   v. Evaluate L*v + H*v^7 on these extensions, so the individual
   degree is at most eight.
2. In each [sumcheck round](../src/sumcheck.c) send the nine values at
   0 through 8 of the univariate obtained by summing over the remaining
   Boolean suffix. Bind the message, draw a challenge a, require the
   first two samples to sum to the target and replace it by the
   interpolated value at a. Restrict the next low bit of each table
   by (1-a)*even + a*odd.
3. At each new stage commit to the codeword of the current restricted
   coefficients. Bind its cap, draw an extension point z, send and bind
   the restricted polynomial's value y there. Draw the previous stage's
   query indices, then a fresh gamma. Compute the shifted values from
   authenticated old cosets. To restrict a pair of evaluations f(x),
   f(-x), use their half-sum as even and their difference divided by
   2x as odd. Apply the same (1-a), a combination at x^2. Repeat with
   the challenges of that group. The resulting point is x^(2^b).
4. Append constraints for (z,y) first, then each shifted point and
   answer, weighted by gamma^1, gamma^2 and so on. For each (u,w)
   with weight h, add h*w to the target and h*u^i to the current
   linear weight at coefficient i. Subsequent sumchecks restrict these
   weights too. In the verifier a later bit a contributes a factor
   (1-a)+a*u and replaces u by u^2.
5. After the final stage bind all 32 remaining coefficients. Draw the
   last 42 indices and check their folded answers directly by polynomial
   evaluation. Require the final target to equal the sum over all 32
   terminal positions with the restricted linear and seventh-power
   weights including every shift. Reject any failed check.

## Complete byte accounting

[whir.c](../src/whir.c) writes the following layout. Sizes are exact.
There are no omitted counters, implicit proof attachments, compression
dictionaries, separately downloaded commitments or variable-length
authentication paths.

| Part | Bytes |
| --- | ---: |
| `TPW1`, statement, three source roots, 26 evaluations, four subsequent roots, eight inner coefficients | 1,076 |
| Five caps of 64 SHA3 digests | 10,240 |
| Four out-of-domain replies | 96 |
| Sixteen messages of nine extension elements | 3,456 |
| Thirty-two terminal extension coefficients | 768 |
| Header checksum | 32 |
| Complete openings with salts and siblings | 174,208 |
| **Total** | **189,876** |

After the inner header, interleave the caps, replies and messages by
stage. Bind a cap with tag 40 + stage. On stages 1 through 4 bind the
out-of-domain reply with tag 49 + stage. Bind each sumcheck message as
one array with tag 60 + global round, counting from zero. Bind the
outer terminal array with tag 80. Append SHA3-256 of ASCII `TPW1/header`
and the preceding 15,636 bytes. This redundant corruption check has no
role in the recursive equation.

Then append all openings by stage and query, including repetitions.
Each has a raw 32-byte salt followed by the ordered coset values, then
the indicated sibling digests from leaf to cap. A leaf digest hashes
`TPW1/outer/leaf`, stage, leaf index, salt and encoded values. A parent
hashes `TPW1/outer/node`, stage, left digest and right digest. Compare
against the cap selected by the remaining index bits. Require exact EOF.
The [mutation gate](../test/whir.c) also exercises headers with a new
checksum and algebraic changes with the authenticated paths held fixed.

## Coins, costs and limits

Each real issuance reads 32 fresh bytes from the OS. Derive the
private key with FS1 tag 90, using those bytes as state and the
statement as payload. The mask stream uses `Tiller/coins1` as in TPF1
with the derived key. Inner salt blocks hash `Tiller/TPW1/salt`, key,
tree tag, leaf index and block number starting at zero. Read four
canonical candidates in order, discarding words at least p. Outer
salts hash `TPW1/outer/salt`, key, stage and leaf index. Independent
work on the same stage can therefore use up to four POSIX threads
without sharing a mutable coin counter. Test coins never enter the CLI.

[DECIDE-4](DESIGN.md) remains a 128-bit conjectured classical target
with 256-bit outer digests. Security relies on the [S9 assumptions](PROOF.md#randomness-assumptions-and-limits)
and additionally on Poseidon2 commitments, randomized equation batching,
sumcheck, WHIR proximity and composition of the two transcripts. There
is no proof of an end-to-end security level, quantum reduction or
zero-knowledge theorem. The inner masks and commitment salts do not
establish that the outer messages are simulatable. The source, weights,
stimulus, choices made by specialization and output claim are public.
Do not use this protocol to conceal them.

The fixed size comes with a fixed outer cost even for a few arithmetic
rows. The first codeword alone contains 16,777,216 field elements.
Memory for the inner trace and its evaluation arrays still scales with
n and can reach several GiB. Both formats keep the 262,144 active row,
64 name and 4 MiB proof-input limits. See [measurements](PROOF.md#measurements-and-checks)
for the source examples and the precise size comparison.
