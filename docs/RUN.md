# Running a tiny llama and reading its hidden state

Run these commands from the repository root after `make check`. They use
the 2,752-byte [llama fixture](GGUF.md#tiny-llama-model). No model
download, database or model service is needed.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl check --json examples/read.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run examples/read.tl prompt hidden prediction
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run examples/read.tl direction threshold score vote
```

The [example](../examples/read.tl) captures the state for the prompt
`begin gray`. Its law checks that applying the output head to that capture
gives the full forward result. The example also reads the state with a
linear probe. The score is 2076/2048, above the threshold of 661/2048, so
the vote has rank 1. Change the piece in `prompt` and run it again.

## Source executor

```text
langc [--gguf MODEL] [--prelude LIB] [--prelude LIB] run FILE NAME [NAME ...]
```

The [executor](../src/run.c) reads the checked values of 1 to 64 named
declarations, in request order. The input is Tiller source. A prelude is
ordinary Tiller source placed before the file, with a separating LF if
needed. Together they have the [same limits](KERNEL.md#bounds-and-progress)
as one program. Counts and diagnostic lines refer to this combined
source. The formatter still takes each file separately. The store accepts
the prelude and the example in two ordinary [adds](STORE.md#running-the-llama-example).

The kernel evaluates the whole program, including every law. No path is
trusted just because the caller did not request it. The executor checks
all named observations before writing any of them. It prints one JSON
line with schema `tiller-run-v1`, an `ok` flag, a `trace` array and
`diagnostics`. Each sample includes its name.

| Observation | Fields |
| --- | --- |
| Fixed point scalar | `bits`, `scale`, empty `shape` and one signed numerator in `raw` |
| Fixed point tensor | Same fields, one to four dimensions and first-axis-fastest numerators |
| Coordinate or enumerated finite value | `kind` of `axis` or `class`, carrier `size` and zero-based `rank` |

Interpret each numerator as `raw / 2^scale`. A model error, a failed
proof or an invalid observation produces an empty trace. For a missing or
unsupported name the diagnostic includes its one-based `observation`
position in the request. Use a projection
to select a record field or `dequant` to select a stored weight's numeric
values. See [diagnostics](SYNTAX.md#checks-and-refusals). A write fault
can interrupt output. Require exit 0 and a complete line.

Up to two preludes can precede a source file. The second can use the
first. S7 can also [compile selected observations](GGUF.md#augmented-gguf).
Artifact replay checks their closed dependency graph again and reads
the resulting values through this same executor. The graph omits
unreachable definitions, including unrelated tests. Check the original
source to validate every law.

## Changing a layout

The [matrix example](../examples/layout.tl) checks and runs without
a model. The checker reports 22 definitions, six laws, one test and
seven rows. Use fresh output paths for compilation and proof issuance.

```text
build/langc check --json examples/layout.tl
build/langc run examples/layout.tl moved recovered score
build/langc --gguf build/tiny.gguf compile examples/layout.tl build/layout.gguf moved recovered score
build/langc --gguf build/tiny.gguf run --artifact build/layout.gguf
```

Both shapes have six `Fx [16, 8]` lanes. A matrix entry at column c,
row r moves from offset `c + 3*r` to `r + 2*c`. Transport moves the
matrix forward. Transport of a reader takes a column-layout argument
back to the reader's original domain. The score is `514 - (-1027)`
in units of 1/256.

| Name | Shape | Raw numerators in [the run line](../examples/layout.run.json) |
| --- | --- | --- |
| `moved` | `[2,3]` | `257, -1027, -385, 1538, 514, 7` |
| `recovered` | `[3,2]` | `257, -385, 514, -1027, 1538, 7` |
| `score` | `[]` | `1541` |

The equivalence `layout` itself is a kernel witness. Asking `run` for
it returns `RUN_OUTPUT`. For a permutation whose inverse has a different
action, run `build/langc run test/s11/cycle.tl next previous peak`.

```text
build/langc --gguf build/tiny.gguf prove examples/layout.tl build/layout.tpf moved recovered score
build/langc --gguf build/tiny.gguf verify --claim examples/layout.run.json examples/layout.tl build/layout.tpf moved recovered score
build/langc --gguf build/tiny.gguf prove --whir examples/layout.tl build/layout.tpw moved recovered score
build/langc --gguf build/tiny.gguf verify --whir --claim examples/layout.run.json examples/layout.tl build/layout.tpw moved recovered score
```

The overlay requires a base. Supplying that same file to both proof
commands binds its complete bytes and manifest even though this matrix
uses no weight. Both protocols pad seven rows to 512.

## Proving observations

Use `prove` with the same preludes, model and names as a source run.
Place a fresh proof path between the source and the names. For example,

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl prove examples/read.tl build/read.tpf hidden score threshold vote
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl verify examples/read.tl build/read.tpf hidden score threshold vote
```

The reading has 8,627 rows before padding. Its default TPF1 file is
706,324 bytes. Select [recursive WHIR](WHIR.md) explicitly to produce
and verify a 189,876-byte TPW1 file for the same observations.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl prove --whir examples/read.tl build/read.tpw hidden score threshold vote
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl verify --whir examples/read.tl build/read.tpw hidden score threshold vote
```

To compare with a saved run, put `--claim PATH` immediately after
`verify` or `verify --whir`. Repeating a proof changes its bytes because the prover uses
fresh secret coins. Compare the statement, output digest and verification
result. See [the protocol and size table](PROOF.md) for the measured
cost, the trusted compiler and the limits on privacy and soundness.
The verifier checks the exact public source and derives the schedule
again. Changing even an unused declaration changes the statement.

## The forward pass

The [prelude](../prelude/llama.tl) uses `Fx [16, 11]` for all computational
lanes. Each primitive rounds ties to even and saturates as specified by
the [kernel](KERNEL.md#scaling-and-arithmetic). Dot products sum adjacent
pairs, combine the pairs, then combine the two halves for width eight.
Changing that order can change saturated results.

1. Map a whole vocabulary piece to its token coordinate. Read a column
   of the embedding matrix. The fixture takes one or two pieces directly.
2. Apply RMSNorm with epsilon 1/2048 and learned gains. Compute query, key
   and value projections. At position zero, rotation is identity and the
   sole attention weight is one. At position one rotate successive pairs
   of query and key lanes by 1 and 0.01 radians, respectively. Use the
   fixed sine and cosine numerators (1723, 1107) and (20, 2048).
3. Divide each query-key dot by the literal 2, the square root of the
   head width. Subtract the greater score before the exponential. Mix
   values by the resulting two weights. Project and add the residual.
4. Normalize, compute SiLU(gate) times up lane by lane, project down and
   add the second residual. `initial` and `capture` expose this state
   for the first and second positions. `logits` applies final RMSNorm and
   the separate output head. `forward` composes `capture` and `logits`.

The exponential uses 17 knots from -4 to 0 in quarters, with a local
cubic using the remainder above the lower knot. The input clamps first.
The reciprocal of a softmax sum in [1, 2] starts at 1/2 and takes four
steps `y * (2 - x*y)`. Each mass rounds independently. SiLU multiplies
its input by the second mass of softmax applied to zero and the input.

Inverse square root clamps the argument from below at 1/64. Two 32-entry
tables give midpoint seeds on [0, 1/2) and [1/2, 16), with respective
strides 1/64 and 1/2 and origin zero. Four steps compute
`y * (1.5 - ((x*y)*y)/2)`. Every division in the guest uses a nonzero
literal. All these functions are finite Tiller code.

## Reading the labelled set

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run test/s6/forward.tl redMass redHidden redLogits alternateLogits
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run test/s6/forward.tl delta stepOne axis scores pcScores accuracy pcAccuracy
```

The [fixture](../test/s6/forward.tl) uses `begin` followed by each of
`red`, `gold`, `blue`, `ink` in that order. It also checks `gray red`
to distinguish the effect of a previous token. Read the four labelled
states after the block, before final normalization.

* Mean difference subtracts the mean of the last two states from the
  mean of the first two. The numerator vector is [3169, 1610, -1264, 1246].
* PCA centers all four states on their population mean and starts with
  the positive basis vector of greatest variance. The lowest index wins
  ties. For each of five iterations, average `d * dot(d, v)` over centered
  states d. This applies the population covariance to v. Return zero
  for squared length below 1/64, otherwise scale by the inverse square
  root. Flip the final vector only for a negative projection on the
  initial basis. The result is [1639, 820, -649, 644]. A constant cloud
  returns zero. This bounded estimate can miss a dominant direction
  orthogonal to the seed. It gives no general convergence guarantee.
* For either direction, the threshold is its dot with the population
  mean. Predict positive exactly when the score exceeds the threshold.
  Ties are negative. Both probes classify all four training examples
  correctly. This is an in-sample check. See [logistic training](#training-a-probe-and-an-adapter).

See the [edge laws](../test/s6/limits.tl) and
[table laws](../test/s6/tables.tl) for repeated samples, tied variances,
zero activations and open probe thresholds.

### Means at the limits of the layout

To take the mean of four values without saturating the sum, split each
value into a midpoint and a remainder. A four-entry table supplies one
quarter of the midpoint, choosing from -3, -1, 1 and 3. The midpoints
are therefore -12, -4, 4 and 12. Each remainder lies in [-4, 4), so
their sum fits in the layout. Divide that sum by four and add the four
midpoint shares. Their sum is an even number of numerator ticks, so this
preserves round-to-nearest ties-to-even. For two samples, repeat each
twice. The [range laws](../test/s6/range.tl) check a constant cloud at
the signed limits, small contrasts between large samples, and ties
across the table boundaries. The C reference sums directly in binary64
and rounds the mean once.

## Error measurement

The [recorded trace](../test/s6/forward.run.json) contains 58 observations.
The [all-pairs trace](../test/s6/pairs.run.json) records the second-position
logits for all 64 ordered pairs, including the special tokens. Row
`p13` uses token 1 followed by token 3. The [CLI gate](../test/gate.c)
requires exact bytes for both traces, including all shapes, layouts,
numerators, token ranks and labels.

The [C99 oracle](../test/reference.c) shares only the
[coefficient specification](../test/coefficients.h) with the writer. It
does its own indexing and arithmetic, with no Tiller headers or library
calls. One run rounds each primitive back onto the fixed grid using
binary64 and independently computes the knot values. It must reproduce
both files exactly. A second run uses binary64 with direct exponentials,
square roots, rotations and division, retaining the same five PCA steps
and seed policy. The metric is maximum absolute difference per scalar
lane after dividing the integer numerator by 2048. The gate also clips
each comparison value to [-16, 32767/2048] and measures again.

| Observation group | Lanes | Measured maximum | Gate requires less than |
| --- | ---: | ---: | ---: |
| Embeddings, attention and context | 44 | 0.000944549254 | 0.001 |
| Residuals, MLP, hidden and final normalized states | 60 | 0.001490480373 | 0.002 |
| Six logit vectors | 48 | 0.002354538255 | 0.003 |
| Means and difference | 16 | 0.000708567059 | 0.001 |
| Variances, seed, first and final powers | 16 | 0.000615418314 | 0.001 |
| Probe scores, thresholds and accuracies | 12 | 0.001640539664 | 0.002 |
| All two-token final logits | 512 | 0.003199929947 | 0.004 |

The six input ranks and eight probe decisions agree exactly. Neither
forward set had any saturated arithmetic, clamped table arguments or
out-of-range comparison values. The maxima after clipping are identical.
The [stress case](../test/s6/stress.tl) exercises three saturations in
a dot product whose real value is 32. The raw result is 32767, with an
error of 16.00048828125 before clipping and zero after clipping. Scores
-16 and 0 force one exponential clamp and give mass numerators [37, 2011].

### Separate llama.cpp comparison

The [optional C client](../test/libcheck.c) used llama.cpp 1.1.0 and
ggml 1.1.1, one CPU thread, F32 key and value caches, and no flash
attention. It clears the cache for each prompt and passes explicit
positions 0 and 1. The six logit vectors had maximum absolute error
0.002354547381. All 512 second-position logits had maximum absolute
error 0.003199994564. Both comparisons had zero clipped reference
values. Only the logits were compared with llama.cpp. The bounds apply
to this model, these inputs and the stated implementations.

With matching headers and libraries installed, set the make variables
`LLAMA_CFLAGS` and `LLAMA_LIBS` for their include and library paths.
The optional target defaults to linking `-lllama -lggml`.

```text
make build/libcheck
build/libcheck build/llama.gguf test/s6/forward.run.json
build/libcheck build/llama.gguf test/s6/pairs.run.json --pairs
```

The normal gate only uses TinyCC and the local fixtures. To inspect the
independent calculation, use `build/reference --fixtures` for numerators
and seeds, `--record` for the labelled trace or `--pairs` for all pairs.
None of these commands rewrites a golden file.

## Activation control

The second [prelude](../prelude/control.tl) takes the same weights,
vocabulary and shapes. It adds no tokenizer or model parameters.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl run examples/control.tl direction baseline steered beforeToken afterToken nextPiece following outputLength
```

In the [example](../examples/control.tl), `contrast` takes two forward
passes and subtracts the final `begin blue` residual from the final
`begin red` residual. The signed numerators are [3190, 1566, -1559,
899] at scale 11. Adding half this vector at `outputLayer` changes
the greedy prediction for `begin blue` from ink (6) to end (2).

* `inject h v amount` adds the scaled direction to the activation.
  `positiveOnly h r v amount` applies it only when the fixed-point
  dot product of r and h is strictly positive. Zero and negative scores
  leave h unchanged.
* `steer` targets the last token at exactly one of two sites.
  `inputLayer` changes its embedding before attention. The first
  token of a pair keeps its original embedding. `outputLayer` adds
  after the FFN residual and before the output normalization.
  `controlled` reads the resulting logits. The one-token forms are
  `steerOne` and `controlledOne`. [Zero strength](../test/s7/zero.tl)
  recovers the S6 logits for either site, any direction and any tokens.
* For a supplied unit direction r, `project h r` computes r times
  the dot product, and `ablate h r` subtracts the projection.
  `orthogonalise` and `orthogonalDown` apply this subtraction to the
  output vector at each input index of a [4, 4] or [8, 4] matrix.
  The first axis is contiguous. These functions return new tensors.
  They leave the model bytes alone.

There is no implicit normalization or division by the vector length.
A zero direction gives zero projection and preserves activations and
weights. A non-unit direction scales the removed component by its
squared norm in real arithmetic. Rounding and saturation can leave a
residual even for an exact unit vector. [One non-axis example](../test/s7/unit.tl)
has a remaining dot product of magnitude 1/2048.

## Greedy generation

`greedy` chooses the largest signed logit. In a tie the earlier piece
wins, in order unknown, begin, end, red, gold, blue, ink and gray.
`generateOne q` starts with the S6 one-position result. `generate p q`
starts with the two-position result. Both take whole pieces. The
second step recomputes on the last prompt piece and the first emitted
piece at positions 0 and 1. There is no longer context or cache.
The example's `generated` uses the original model. To inspect a single
controlled choice use `greedy` on the controlled logits.

A `Completion` carries two slots and a length from 0 through 2.
Read them with `firstGenerated`, `secondGenerated` and `generatedLength`.
An end at the prompt tail stops immediately. An earlier end in a
two-piece prompt has no such effect. Include a newly emitted end in
the length and stop at that end or after two pieces. Pad unused
slots with end. This is a finite calculation and can evaluate a masked
candidate even after a stop. The [tests](../test/s7/greedy.tl) include
ties, stops and padding.

## Control measurements

The [C99 reference](../test/reference.c) checks every signed numerator
and rank independently on the fixed grid, then compares numerical
outputs with binary64. These measurements cover the supplied fixtures.

| Case | Numerical lanes | Maximum absolute error | After clamping the reference | Saturated operations |
| --- | ---: | ---: | ---: | ---: |
| Two-token contrast, sites and logits | 36 | 0.00192642238653 | 0.00192642238653 | 0 |
| One-token logits at both sites | 16 | 0.000982600075732 | 0.000982600075732 | 0 |
| Unit projection, ablation and both matrices | 57 | 0.00048828125 | 0.00048828125 | 0 |
| Signs, projection and deliberate extremes | 28 | 0.5 | 0.000244140625 | 2 |

Two extreme reference lanes are outside the layout. No exponential
or normalization lookup clamps in these cases. The reference also
checks the five ranks from the example and the complete generation
result for each of eight single pieces and 64 ordered pairs. A
completion's rank is first + 8 times second + 64 times length.

The optional CPU comparison above gives the same errors on the
[bundled model](GGUF.md#augmented-gguf). With a split ggml build include
`-lggml-base` in `LLAMA_LIBS`. For the example vector,
`build/libcheck --control build/vector.gguf` verifies metadata and
each stored F32 through ggml. The one-block fixture has no active
llama.cpp vector slot. Tiller performs the interventions measured here.

## Training a probe and an adapter

Use the S6 llama library followed by [train.tl](../prelude/train.tl).
The [example](../examples/train.tl) performs four explicit steps for each
objective on the frozen `begin red`, `begin gold`, `begin blue` and
`begin ink` pairs, in that order. Every arithmetic result uses
`Fx [16, 11]`. Divide the signed numerators below by 2048.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/train.tl check --json examples/train.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/train.tl run examples/train.tl probeLosses probeWeights probabilities predictions
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/train.tl run examples/train.tl targetShift representationLosses adapterA adapterB redUpdate adaptedRed adaptedLogits adaptedProbabilities adaptedPredictions
```

| Objective | Initial | Step 1 | Step 2 | Step 3 | Step 4 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Logistic cross entropy | 1420 | 1166 | 996 | 860 | 767 |
| Half mean squared representation distance | 117 | 64 | 34 | 17 | 8 |

**Logistic probe.** Start the four weights at zero with no bias. Use
the hidden states after the block. For label y in {+1,-1} and score
w dot h, form z = -y times the score. Average softplus(z) over the four
examples. The 32 knots are spaced by 1/16 from -26/16 through 5/16.
`fxLookupD` reads log(1 + exp(z)) and supplies the sigmoid as its local
slope at the same lower knot. The [lookup rule](KERNEL.md#local-rules)
clamps the value and gives zero slope beyond the endpoints. This is a
specified approximation to logistic training. Use `build/reference --knots` to print the C99 sample numerators. Each step subtracts half
the gradient of the one-lane loss seeded with one. Final weights are
[1303, 670, -525, 512].

**LoRRA.** Adapt `blk.0.attn_output.weight`. Let c denote the attention
context, r the frozen residual after the attention projection and
before the FFN, and d one quarter of the positive mean residual minus
one quarter of the negative mean residual. Compute the mean difference
first, then scale it. Here d is [784, 397, -308, 306]. The positive
targets are r + d and the negative targets are r. The changed
representation is r + B times (A dot c). Minimize the sum of the four
squared Euclidean distances to the targets divided by eight. This loss
uses neither classification scores nor probe parameters.

Pack A and B into one eight-lane input for a simultaneous gradient.
Start A at [1/2, 1/2, -1/2, 1/2] in real units and B at zero so the first
forward pass is unchanged. Subtract the gradient with step size one.
The final [4,1] and [1,4] factors have numerators [1102, 1098, -1080,
1120] and [754, 383, -296, 293]. For red the change is [584, 297,
-229, 227]. Resume with `finish` at the modified residual before reading
the new hidden state and logits. See [adapter output](GGUF.md#lora-adapters).

| Last piece | Label | Probability before adaptation | Probability after adaptation | Both predictions |
| --- | --- | ---: | ---: | --- |
| red | positive | 1475 | 1584 | positive |
| gold | positive | 1445 | 1559 | positive |
| blue | negative | 724 | 736 | negative |
| ink | negative | 687 | 671 | negative |

Both probability columns use the trained probe and the second mass of
`softmax2 zero score`. A positive vote requires score strictly above zero.
The `Votes` record has rank 3 of 16 in both cases, with red in the low
bit. These are four in-sample decisions with no claim about held-out data.

### Training measurements

The [independent C99 gradient check](../test/gradient.c) contracts the
analytic Jacobian of a two-input polynomial with a non-unit matrix seed.
For a [second objective](../test/s8/finite.tl), xy + x²/2 - y/3, it checks
the rounded loss, the adjoints and all four perturbed losses at scale 8.
The maximum gradient discrepancy is 0.00234985351562 against the analytic
derivative and 0.00311279296875 against central differences on the grid
with step 1/8. The bounds are 0.003 and 0.005 respectively.

The [independent reference](../test/reference.c) uses explicit gradients
of the two training objectives. The grid calculation must match the
[16 recorded observations](../examples/train.run.json) exactly, including
all 62 numerical lanes and both class ranks. It also trains in binary64
with direct log, exp and sigmoid evaluations. No arithmetic saturated,
no lookup clamped and no comparison value fell outside the layout.

| Group | Maximum absolute error | Gate bound |
| --- | ---: | ---: |
| Probe loss | 0.0133192529969 | 0.035 |
| Representation loss | 0.000243235341528 | 0.002 |
| Probabilities | 0.00311792571625 | 0.01 |
| Remaining numerical observations | 0.00923037184879 | 0.03 |

`build/reference --training` prints the grid trace. Separately, applying
the recovered F32 factors to the red context in binary64 gives maximum
error 0.000176098197699 against the rounded update, below 0.001. Every
stored factor lane is exact. The [adapter tests](../test/artifact.c)
also reproduce the update on the fixed grid and compare the ordinary
and embedding layouts at rank two.
