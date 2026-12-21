---
name: tiller-lang
description: Check, run and compile finite Representation Engineering experiments on GGUF models with Tiller. Use for steering vectors, linear probes, activation edits, directional ablation, weight orthogonalisation or local execution proofs.
---

# Tiller on a small GGUF

Work at the repository root. Run `make check` once to build
`build/langc`, generate the synthetic one-block `build/llama.gguf`
and run the offline tests. This can take several minutes. Run one gate
per build directory at a time. Use the model and prelude order shown
below. The whole examples live in [examples/skill](examples/skill/).

For every grade, check the source first. Look for exit 0 and `ok: true`.
On a refusal, inspect `diagnostics` and fix the indicated definition.
Locations include the preludes. Use `build/langc fmt --check FILE` on
each file separately. `fmt FILE` prints canonical text to stdout.

The second command returns an ordered `tiller-run-v1` trace. Compare
it with the adjacent `.run.json`. A lane with raw value *n* here means
*n*/2048. The first axis varies fastest. A class has a zero-based
rank. The final two commands are optional. They write a **fresh**
file and replay it with the same base. Choose a new output name if it
already exists. Checks and source runs need no output paths.

## g1. Compute a mean-difference steering vector

[Capture four states](examples/skill/g1.tl) after the feed-forward
residual. All prompts start with `begin`. Subtract the mean of
`blue` and `ink` from the mean of `red` and `gold`.
Expect `direction` to be `[3169,1610,-1264,1246]`.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl check --json examples/skill/g1.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run examples/skill/g1.tl direction
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl compile --control examples/skill/g1.tl build/g1.gguf direction
build/langc --gguf build/llama.gguf run --artifact build/g1.gguf
```

This writes a [control vector](docs/GGUF.md#augmented-gguf).
The one-block model has no active external llama.cpp control slot.
Use Tiller replay to check the vector.

## g2. Read a linear probe

[Classify gray](examples/skill/g2.tl) using g1 as the second prelude.
The threshold is the score at the centroid of the four states.
Expect `hidden` to be `[967,-1073,-1032,1294]`. The score 2076
exceeds the threshold 661, so `vote` has rank 1 of 2.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude examples/skill/g1.tl check --json examples/skill/g2.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude examples/skill/g1.tl run examples/skill/g2.tl hidden score threshold vote
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude examples/skill/g1.tl compile examples/skill/g2.tl build/g2.gguf hidden score threshold vote
build/langc --gguf build/llama.gguf run --artifact build/g2.gguf
```

## g3. Add an activation

[Move the blue state](examples/skill/g3.tl) halfway toward red and
apply the output head again. The control prelude now follows the model
prelude. Expect `shifted` to be `[523,-151,-12,251]`, with a change
from `ink` (rank 6) to `end` (rank 2).

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl check --json examples/skill/g3.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl run examples/skill/g3.tl shifted original changed
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile examples/skill/g3.tl build/g3.gguf shifted original changed
build/langc --gguf build/llama.gguf run --artifact build/g3.gguf
```

## g4. Ablate a direction

[Remove the projection](examples/skill/g4.tl) of the red state along
the unit vector (1, -1, 1, 1)/2. Expect `residual` to be
`[1770,980,-1139,352]`. Round-to-even leaves one tick in
`remaining`. An [exact-zero assertion](test/s12/exact-zero.tl)
fails the path boundary check.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl check --json examples/skill/g4.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl run examples/skill/g4.tl residual remaining
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile examples/skill/g4.tl build/g4.gguf residual remaining
build/langc --gguf build/llama.gguf run --artifact build/g4.gguf
```

## g5. Orthogonalise a weight matrix

[Edit the output axis](examples/skill/g5.tl) of
`blk.0.attn_output.weight` with the g4 direction. Read all 16
entries of `clean` in the [golden trace](examples/skill/g5.run.json).
Multiplying the transpose by the direction gives four zeros in
`leakage`.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl check --json examples/skill/g5.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl run examples/skill/g5.tl clean leakage
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile examples/skill/g5.tl build/g5.gguf clean leakage
build/langc --gguf build/llama.gguf run --artifact build/g5.gguf
```

Grades 2 through 5 write overlays. They preserve the original GGUF
and carry the graph for the named outputs. The g5 overlay lets you
inspect the new matrix. It leaves the base model's weights unchanged.

## Choose the next operation

- [Read or train](docs/RUN.md) with the full examples. For training,
  the second prelude is `prelude/train.tl`.
- [Prove](docs/PROOF.md) with `prove FILE OUT NAME ...`, then
  `verify --claim RUN FILE PROOF NAME ...` after the same global options.
  Put `--whir` just after both verbs for [TPW1](docs/WHIR.md).
  Preserve the exact source, model, name order and run line including LF.
  Both protocols are experimental.
- [Preview a store update](docs/STORE.md) with `affected`. To use
  the [local tools](docs/MCP.md), start `build/langc mcp` from a
  trusted project directory. Source execution is a CLI operation.
- Try the [offline HTTP fixtures](docs/HTTP.md) for check and proof
  verification. No payment is required. The [support guide](docs/DISCOVERY.md)
  describes the existing human sponsorship option.
- See [measured source counts](docs/TOKENS.md) and
  [repository conventions](AGENTS.md) before extending the examples.
