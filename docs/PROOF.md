# Proving a checked execution

S10 offers two proofs of the same closed execution. The default TPF1
is the S9 FRI reference. [TPW1](WHIR.md) proves the inner opening and
fold equations with a recursive WHIR argument of fixed size. Both
cover the arithmetic of the checked execution including normalization.
Both use the trusted front end and a public setup that scales with the
program and domain. There is no private prompt or private model input
in this CLI.

## Try it

Run from the repository root after `make check`. Use a fresh destination.
All commands below are offline.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl check --json examples/read.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl prove examples/read.tl build/read.tpf hidden score threshold vote
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl verify examples/read.tl build/read.tpf hidden score threshold vote
```

To supply an independent output claim, save the complete [source run](RUN.md#source-executor)
as a file and add `--claim FILE` immediately after `verify` or
`verify --whir`. These examples use the committed traces for the
slope and endpoint test and the small model.

```text
build/langc prove test/s8/tables.tl build/slopes.tpf pull
build/langc verify --claim test/s8/tables.run.json test/s8/tables.tl build/slopes.tpf pull
build/langc --gguf build/tiny.gguf prove --whir test/s9/model.tl build/model.tpw product score vote
build/langc --gguf build/tiny.gguf verify --whir --claim test/s9/model.run.json test/s9/model.tl build/model.tpw product score vote
```

A proof requires 1 to 64 names observable by `run`. Request order, spelling
and repetitions matter. The claim is exactly the `tiller-run-v1` line
including its final LF. With no claim file the verifier derives this line
from the checked names. Require exit 0, `ok` true and a complete
`tiller-verify-v1` (TPF1) or `tiller-verify-v2` (TPW1) response.
The matching `tiller-prove-v1` or `tiller-prove-v2` response has the
same fields. Each issuer checks its own proof before publishing it by
the [exclusive write procedure](GGUF.md#validation-and-diagnostics).
Proving requires a working OS entropy source. Neither command opens a
store, evaluates an artifact or contacts a model service.

## Public statement

The [CLI](../src/proof_cli.c) constructs these inputs locally. The proof
file supplies no keys, security parameters, row counts or expected outputs.

| Input | Binding |
| --- | --- |
| Entry closure | `program_root` is the canonical [TIR1](GGUF.md#version-1-fields) digest for the same ordered overlay entry. |
| Model | `weights_commitment` is the TWT1 digest of all tensors. `base_sha3_256` additionally pins the entire GGUF including metadata and gaps. With no model the receipt uses null, the transcript uses the empty byte digest and an explicit absence flag, and TWT1 has zero tensors. |
| Program bytes | `source_sha3_256` covers the complete combined source, including names, unused declarations, comments and prelude separators. |
| Stimulus | `input_sha3_256` covers FILE alone, byte for byte. These closed programs have no other runtime arguments. |
| Output | `output_sha3_256` covers the exact run line, including every name, shape, scale, signed numerator, class size and rank. The AIR pins the corresponding wires. |
| Program tables | `table_root` commits the specialized schedule, public constants and terminal pins. |
| Parameters | Version, field modulus, expansion, query count, final coefficient count, live and padded row counts, model flag and output count. |

All statement digests use [SHA3-256](https://csrc.nist.gov/pubs/fips/202/final).
For TPF1 `statement`, hash ASCII `Tiller/TPF1`, the parameters in table order
after the version (eight little-endian u64 words), then the entry, tensor,
whole-file, combined source and stimulus digests as 64 lowercase hex bytes
each. Append the output and table digests as 32 raw bytes each. The
statement is independent of the prover's coins. TPW1 uses
`Tiller/TPW1` and [additional public parameters](WHIR.md#public-work-and-statement).
Choose a format explicitly at issuance and verification. The verifier
does not negotiate or fall back based on untrusted bytes.

The table encoding starts with `TBL1` and the unpadded length. For each
instruction in emission order, write the [kind](../src/circuit.h), then
the two source ports in x,y order. A port encodes its wire number and,
only for wire zero, the public value. Kind numbers 0 through 6 denote
copy, rank, weight, knot, slope, guard and arithmetic. Then write
`m,a,b,c,d,span,wide,u,v,w,step,max`, use count, pin bit and pinned
value or zero. All numbers are little-endian u64. Signed quantities
use the canonical residue. The fixed byte table, derived addresses and
zero padding are implicit in the version and length.

## Trace and trust boundary

The [lowering pass](../src/circuit.c) observes reductions in the same
bounded kernel used by the executor. It emits a row for a fully concrete
arithmetic operation, each decoded lane, and a concrete knot selection.
A specialized pullback uses a primal clipping or comparison row followed
by its contribution, or a slope selection followed by multiplication.
Zero sensitivities and known-zero open reductions can reuse the zero,
constraining a computed selector when needed. The ordinary accumulation
operations get their own rows. The existing live reverse order is unchanged.

A scalar or finite point can carry a one-based wire number. Tensor
construction and projection share the element wires in first-axis-fastest
order. A top-level observable lane with no wire gets a constant read.
When a computed index, rank or comparison selects a finite branch, a
guard checks the chosen rank. A table access checks the chosen knot
interval and reads the specialized cell, either by an earlier wire or
from the public table. For a handler still waiting on a binder, only
the knot choice is fixed at that point. The kernel specializes the
selected handler later. A GGUF read uses a public cell computed by
integer [dequantization](GGUF.md#accepted-file-subset) of the exact
weight and lane at the requested layout. The LogUp relation enforces
the cell read. The bit decoder is part of public table preparation.

The compiler also checks [twisted paths, equivalences, Glue and local
propositions](KERNEL.md#twisted-paths). It evaluates the selected maps
and their dimension substitutions. A chart, witness or path has no AIR
opcode. Concrete operations reached by these reductions follow the
ordinary trace rules. The claim covers the resulting relation with
the compiler's public wiring. It relies on the compiler for the typing
derivation and for selecting those wires.

In [the layout example](RUN.md#changing-a-layout), the six literal
copies are wires 1 through 6. The moved tensor observes wires
`1,4,2,5,3,6`. The recovered tensor observes `1,2,3,4,5,6`. Wire 7
subtracts wire 4 from wire 3. The [independent check](../test/cubical.c)
compares the two strides, reuse of the pins and the subtraction.
Both the [reference receipt](../test/s11/layout.tpf.verify.json) and
the [recursive receipt](../test/s11/layout.tpw.verify.json) bind the
ordered [run line](../examples/layout.run.json) including its LF.

The trusted compiler handles parsing, type checking, finite enumeration,
branch specialization, graph wiring, shape and index derivation, the
gradient transformation and static identities on open terms. It checks
the laws even when only one value is requested. There is no AIR for C
instructions, syntax derivations, the truth of arbitrary paths, GGUF
parsing, or SQLite. The public schedule may reveal branches, repetition
and table choices. Verification rebuilds it and discards intermediate
operands and results before the [reference verifier](../src/protocol.c)
or the [recursive verifier](../src/whir.c) checks the proof.
The algebraic input consists of the public schedule,
the output pins and the statement. An accepted graph replay alone cannot
satisfy this check.

The private proof witness consists of the two operand columns, result,
eight byte limbs, byte multiplicities, lookup fractions and cyclic sum.
The inputs of the present language are public, so a verifier can compute
these intermediates itself. Masking protects the proof transcript. It
cannot make facts deducible from the public inputs secret.

`counts.circuit_rows` reports all emitted rows before padding for a
successful combined source. It includes computations in declarations and
laws and is independent of the requested outputs. An open library with
no concrete work can have zero rows. A refused source has no complete
circuit and reports zero. Count mode retains no row array. Only the proof
commands collect rows, up to 262,144. Exceeding that local limit leaves
`check` and `run` available. The source, arena, depth, fuel, tensor and
GGUF limits have not changed. The canonical entry graph has its own 1 MiB limit
after rendering. If it exceeds that limit the proof commands return
`IO_SIZE`, as does `compile`. Select a smaller dependency closure.

## Arithmetic and lookups

The [base field](../src/field.c) has prime p = 2^64 - 2^32 + 1.
An Fx lane has a signed numerator in [-H, H-1] with H = 2^(bits-1)
and an explicit scale. The largest product magnitude is 2^30. Field
multiplication uses 32-bit limbs, 2^64 = 2^32 - 1 and 2^96 = -1 modulo p.
Challenges and lookup columns use the cubic extension with u^3 = 7.
[Field tests](../test/field.c) check the order of 7 against the prime
factors of p-1, independent shift-and-add arithmetic, convolution and
coset evaluations.

For a row with operands x,y and output z, the public rule requires

```text
D = m*x*y + a*x + b*y + c*z + d
0 <= D <= span                 (ordinary)
0 <= D < 2^32                  (wide)
z = u*x + v*y + w + step*t
0 <= t <= max
```

The first four bytes encode D and its complement to span as two
little-endian u16s, or D as one u32 when wide. The other four encode
t and its complement to max. Each byte goes through a lookup. The
[constraint evaluator](../src/air.c) checks recomposition, both
complements, the affine output and the public pin where present. On
a padding row both operands come from public zero, the rule gives zero
and there are eight zero byte reads. The multiplicity column can still
account for byte values there.

* For rounding a signed N by positive d, a strict interior result has
  |N-dz| at most floor((d-1)/2). At a midpoint use the closed bound d/2
  and require even z by choosing step two from -H. The output range
  always ends at or below H-1. Addition, subtraction and negation use
  d = 1. Multiplication uses d = 2^scale. A negative literal divisor
  negates N first. A zero or computed divisor fails typing.
* Positive saturation requires 2N >= (2H-1)d and fixes z = H-1.
  Negative saturation requires 2N < -(2H+1)d and fixes z = -H.
  H is even, so the lower tie stays active. The nonnegative distance
  from the threshold fits in 32 bits. Inputs are bounded by induction
  from public cells and earlier outputs. All intermediate integer
  differences fit well below p/2, excluding a second lift modulo p.
* For comparisons and maxima a zero difference establishes a tie.
  A strict order has a difference minus one in [0,65534].
  Maximum sends ties left in the pullback.
* A lookup of origin a and positive stride h uses the lower knot.
  At rank i the interval begins at a+i*h and ends before a+(i+1)*h,
  intersected with the layout. The first and last value intervals
  extend to the layout endpoints. A paired slope is zero strictly
  outside the closed knot domain. A single derivative knot covers
  only its exact position. See the [gradient rules](KERNEL.md#local-rules).

The [LogUp](https://eprint.iacr.org/2022/1530) bus balances reciprocal
sums over address and value pairs. With n padded rows, row i (zero based)
writes to address i+1. Each port reads either an earlier address or its
unique public cell at n+1+2i+port. Address zero is the byte table with
value i modulo 256. Public constants include specialized table entries
and decoded weights. The table root commits both ports and the selected
rule. No proof-supplied value chooses a table.

Commit the main trace including all byte multiplicities before deriving
gamma and beta. Require 1, gamma, beta linearly independent over the base.
For key (a,v) use denominator beta + gamma*a + v. Every H-row denominator
is nonzero. Two reciprocal reads share one column s with equation
s*d1*d2 = d1+d2. An output write has numerator equal to the number of
its uses. A byte-table write uses the committed multiplicity. Eight
auxiliary columns contain the paired operand sum, weighted wire write,
four byte pairs, weighted byte write and running sum. The cyclic change
of the last column is reads minus writes minus `mean`, where `mean` is
the sum of `1 / den(n+1+2i+port, value)` over every public-cell port
(wire id 0) across all `n` padded rows `i = 0..n-1` (including padding
rows, whose x and y ports read public zero at `n+1+2i` and `n+1+2i+1`),
divided by `n = |H|`. Summing over H cancels the transitions.
The verifier computes that public constant independently. The byte checks
and wire consistency thus share one randomized logarithmic derivative.

### Column order and composition

In wire order, the main columns are x, y, z, the eight bytes b0 to b7
and the multiplicity. The auxiliary columns are the two-port sum I,
wire write J, four consecutive byte-pair sums P0 to P3, byte write B
and cyclic sum S. Let L, H', t and U be the little-endian words from
successive byte pairs. Let den(a,v) = beta + gamma*a + v, and use
pair(s,l,r) = s*l*r - l - r. Use the public port addresses ax, ay, the
write address az, the number of uses, the byte-table entry j, pin bit
and claim. A row without a pin has claim zero.

Start with zero and for each expression below multiply the accumulator
by alpha and add the expression. Evaluate fixed columns by interpolating
their H values, including the derived addresses of the padding rows.

```text
D - L - 65536*wide*H'
(1-wide)*(span-L-H')
z - u*x - v*y - w - step*t
max - t - U
pin*z - claim
pair(I, den(ax,x), den(ay,y))
J*den(az,z) - uses
pair(Pk, beta+b[2k], beta+b[2k+1])    for k = 0,1,2,3 in order
B*(beta+j) - multiplicity
S(g*X) - S(X) - (I-J+P0+P1+P2+P3-B-mean)
```

## Commitments and low degree

The following protocol describes TPF1. TPW1 shares the trace, masking
and arithmetic of steps 1 through 5. It replaces the inner commitment
hash, groups the folds and proves their verification recursively.

1. Pad to n, the next power of two with minimum 512. H is the order-n
   subgroup. Use the coset 7 times the subgroup of order 16n for
   evaluations. Its generator is 7^((p-1)/(16n)). An H step therefore
   advances 16 positions in the evaluation array.
2. Interpolate each main column, add (X^n-1) times an independent
   random polynomial of degree below n and commit the evaluations.
   Build the lookup columns after the lookup challenges, mask each
   extension coordinate the same way and commit again.
3. After these two roots, combine the thirteen row identities by
   Horner evaluation at a new challenge. Each has degree below 6n,
   including the cubic reciprocal equations and the shifted sum.
   Divide by X^n-1 on the nested 8n coset. Reject coefficients at or
   above 5n. [Split the quotient](../src/polynomial.c) into five blocks
   at powers of X^n. Across each boundary add X^n times a fresh
   degree-below-n mask to the lower block and subtract the same mask
   from the next block. Commit all five and an independent degree-below-2n
   extension polynomial R before sampling the evaluation point.
4. At a challenge z outside the base field, supply the 12 main, 8 auxiliary
   and 5 quotient evaluations and the running sum at g*z, with g the
   generator of H. Interpolate the fixed columns at z in the verifier.
   Require the combined constraint value there to equal the recombined
   quotient times z^n-1. The prover sends no evaluation of R at z.
5. Absorb these claims and sample rho and eta. For each polynomial f,
   evaluation y and point a, form (f(X)-y)/(X-a), including the shifted
   accumulator claim. Sum in the order above with weights rho^1 through
   rho^26. Multiply by 1+eta*X and add R. This
   [DEEP](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.ITCS.2020.5)
   batch has degree below 2n for honest inputs.
6. Run [binary FRI](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.ICALP.2018.14).
   At opposite points x and -x with values a and b the next value at
   x^2 is (a+b)/2 + challenge*(a-b)/(2x). Square the coset each time.
   Commit each intermediate layer before deriving the next folding
   challenge. At degree below eight send all eight coefficients. Bind
   those before drawing 96 uniform pair indices with replacement. Check
   the authenticated initial batch and every subsequent fold through
   evaluation of the final polynomial for each query.

### TPF1 wire format

All field coordinates are canonical little-endian u64 words below p.
An extension element is the coefficient triple in increasing degree.
Roots and salts are raw 32-byte strings. Serialize in the following order.

1. Four ASCII bytes `TPF1`, statement digest, main root, auxiliary root,
   quotient-plus-mask root.
2. The 26 extension evaluations, intermediate FRI roots in fold order,
   and eight final coefficients in increasing degree.
3. For each query, the main, auxiliary and quotient openings, then one
   opening for each intermediate FRI layer. Each has a salt, two full
   rows at indices i and i+length/2 and one sibling per level from leaf
   to root. Their respective widths in base words per row are 12, 24,
   18 and 3. Reduce the pair index modulo the next half-length. The
   enclosing tree and the side of the fold are derived by the verifier.
   Repeated queries still include complete openings. Require exact EOF.

In [commitment.c](../src/commitment.c) a leaf hashes ASCII `Tiller/leaf1`,
tree tag, index and row width as three u64s, then salt and both rows.
Tree tags start at zero in serialization order. A parent hashes
`Tiller/node1`, left hash and right hash. The transcript starts at the
statement. Each binding hashes `Tiller/FS1`, a u64 tag, previous hash,
u64 payload byte count and payload. Use tags 10, 11, 12 for the initial
roots, 4 for the evaluations, 5 for each folded root and 6 for the
coefficients. Draw a challenge with tag 1 and empty payload, using the
first three words. Retry noncanonical coordinates and base-field points,
advancing the state. The additional independence test for beta retries
beta only. A query uses tag 2 with empty payload and the low bits of the
first word. No proof-controlled dimensions enter the parser.

## Randomness, assumptions and limits

The CLI reads a new 32-byte secret from `/dev/urandom` for each proof and
fails on a short read. The counter stream hashes `Tiller/coins1`, the
secret and a little-endian u64 counter starting at zero. Salt blocks
and mask words consume disjoint output. Reject field candidates at least
p. Neither a seed flag nor a test-seed environment variable exists.
Fixed coins are confined to test programs. The [TPW1 key and salt
domains](WHIR.md#coins-costs-and-limits) are separate.

The masking design follows [A note on adding zero-knowledge to STARKs](https://eprint.iacr.org/2024/1037).
At most 192 base points per column are opened directly; because the
recombined quotient also exposes the shifted running sum at `g*u` for
each opened point `u`, `S(X)` is revealed at up to 384 base points plus
the two extension evaluations (`z` and `g*z`). Each column has at least
512 independent mask coefficients. The cancelling quotient
overlaps protect the split, and R blinds the FRI batch. Merkle salts
hide unopened leaves. The [test](../test/proof.c) interpolates masked
columns back to H, checks their degree and checks that changing coins
changes commitments. A simulation proof of zero knowledge
remains open.

DECIDE-4 targets **128-bit conjectured classical security** with 256-bit
digests. The nominal FRI rate is 1/8 with 96 paired queries, no grinding
and an approximately 192-bit extension field. Hash collision resistance,
pseudorandom secret coins, Fiat-Shamir challenges in the random oracle
model, the lookup and polynomial identity arguments and FRI proximity
soundness are assumptions of this reference implementation. Query count
alone gives no end-to-end security theorem. The design uses hash
commitments and a public-coin transcript in the style of the
[BCS transform](https://eprint.iacr.org/2019/834). Applying a quantum
random oracle theorem would require proving its hypotheses for this IOP.
This implementation has no formal reduction, independent cryptographic
audit or certified quantum security level. Use it for experiments.

At the row cap the evaluation coset has 4,194,304 positions. Proving
can need several GiB of RAM. The verifier materializes fixed columns for
n rows. Proof input is capped at 4 MiB. The verifier processes only
closed source observations. [S10](WHIR.md) keeps this public compiler
requirement. Its fixed outer proof adds work to the prover even on the
smallest fixture.

## Measurements and checks

Sizes count the entire serialized proof. The same observations, model,
TIR1 entry, TWT1 manifest, public table and run line are used for both
formats. The statement digests differ by protocol. TPW1 includes all
inner public messages and the outer argument. See the [byte accounting](WHIR.md#complete-byte-accounting)
for the exact breakdown and additional public inputs.

| Source and selection | Rows | Padded n | TPF1 bytes | TPW1 bytes |
| --- | ---: | ---: | ---: | ---: |
| [Model fixture](../test/s9/model.tl), product, score and vote | 12 | 512 | 406,644 | 189,876 |
| [Edge arithmetic](../test/s9/edges.tl), operations | 8 | 512 | 406,644 | 189,876 |
| [Layout](../examples/layout.tl), moved, recovered and score with tiny.gguf | 7 | 512 | 406,644 | 189,876 |
| [Reading](../examples/read.tl), hidden, score, threshold and vote | 8,627 | 16,384 | 706,324 | 189,876 |
| [Forward](../test/s6/forward.tl), all 58 labelled observations | 18,195 | 32,768 | 775,476 | 189,876 |
| [Pairs](../test/s6/pairs.tl), all 64 pairs | 65,672 | 131,072 | 922,996 | 189,876 |
| [Control](../examples/control.tl), direction, both logits, token choices and completion | 16,628 | 32,768 | 775,476 | 189,876 |
| [Greedy prompts](../test/s7/prompts.tl), g0 through g7 | 173,456 | 262,144 | 1,001,364 | 189,876 |
| [Greedy prompts](../test/s7/prompts.tl), g00 through g77 | 173,456 | 262,144 | 1,001,364 | 189,876 |
| [Training](../examples/train.tl), both histories and vote records | 38,683 | 65,536 | 847,700 | 189,876 |
| [Adapter factors](../examples/train.tl), adapterA and adapterB against LoRA replay | 38,683 | 65,536 | 847,700 | 189,876 |

The pre-landing S9 model and edge files were 355,924 bytes each for
n = 256. The landed S9 minimum is 512 to cover the shifted running sum
in the mask budget. The corresponding TPF1 statement changed before
S10. Do not use the old small proofs with the current verifier.
An [all-reachable regression](../test/s10/above.tl) checks 262,145
divisions and successfully replays the selected graph. Both protocols
return `PROOF_LIMIT` for that source.

The ordinary offline gate checks the reading against a saved run claim
and the compiled entry identity. It also exercises signed clipping,
Q8_0 decoding and paired slope boundaries. The
[integer reference](../test/constraints.c) covers all 135 layouts and
65,535 permitted nonzero divisors. It also checks the value and slope
intervals for every 16-bit input to four different tables, including a
singleton and a stride that puts some knots beyond the layout. The
protocol test exercises incorrect wiring, public cells and output pins,
changes to witness and auxiliary columns and changes to each FRI folding
challenge with unchanged paths.
It verifies after erasing intermediate values.

The CLI checks the complete [TPF1](../test/s9/model.verify.json) and
[TPW1](../test/s10/model.verify.json) model receipts against the same
[ordered claim](../test/s9/model.run.json). With the corresponding
statements and fixed test coins, [TPF1](../test/proof.c) and
[TPW1](../test/whir.c) tests flip one bit at every byte
position. Every header mutation runs through the complete verifier.
Each opening reuses the fixed, previously verified transcript prefix
and invokes the production authentication predicate for each changed
byte. One mutation per opening also runs end to end. All 255 possible
substitutions per position would be a larger test. The CLI
checks changed source, GGUF, name order, claim, proof header and final
path bytes as well as lengths, diagnostics and destination reuse. The
caption-only model edit gives the identical run and a different
statement. Repeating a name 64 times is legal. Requesting 65 exceeds the
output limit.
