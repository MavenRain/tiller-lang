# tiller-lang

tiller is a language in development for Representation Engineering on GGUF models. Its design calls for a total, univalent, cubical kernel, an augmented GGUF target and hash-based zero-knowledge proofs of execution.

**S13 adds an [offline HTTP experiment](docs/HTTP.md) for check and verify.**
Try the x402 exchange locally with a synthetic ledger and the real compiler.
No listener, account or funds are needed. See the [publication drafts](docs/DISCOVERY.md).

S12 adds [five graded examples](SKILL.md) and a [local MCP server](docs/MCP.md).
Compute a direction, read a probe, add an activation, ablate a direction
and orthogonalise a matrix on the synthetic GGUF. See the
[source token comparison](docs/TOKENS.md) with NumPy and Rust.

S11 transports a matrix and a program between equivalent layouts.
Try [the example](examples/layout.tl) without a model. It checks a pair
of inverse coordinate changes and transports the reader through the
resulting universe path. See [Glue and univalence](docs/KERNEL.md#glue-and-univalence)
and the [primitive twisted interval](docs/KERNEL.md#twisted-paths).

Start with the [reading example](examples/read.tl) for the forward pass,
mean difference, PCA and linear probes. Then [change the activation](examples/control.tl),
[decode up to two pieces](docs/RUN.md#greedy-generation) or
[compile an overlay, bundle or control vector](docs/GGUF.md#augmented-gguf).
Use [reverse-mode gradients](docs/KERNEL.md#reverse-mode-gradients) to
[train on four labelled inputs](examples/train.tl) and
[write a LoRA adapter](docs/GGUF.md#lora-adapters).
[Prove and verify](docs/PROOF.md) the resulting observations with the
original FRI reference or [recursive WHIR](docs/WHIR.md). Both verifiers
need the source and any model used in the claim. This
experimental system still needs a formal analysis and independent audit.

For finite data, start with a [Boolean product](test/s3/boolean.tl), a [bounded history](test/s3/suffix.tl), a [table](test/s3/table.tl) or the [defined twisted interval](test/s3/tw2.tl). See the [kernel guide](docs/KERNEL.md) for the rules and the [plan](docs/PLAN.md) for model and proof tooling.

## Intended uses

| Use tiller when | Use something else when |
|-----------------|-------------------------|
| You want to check a small GGUF forward pass, train a probe or adapt a representation | You need a production model loader, large-scale training or a full tokenizer |
| You need reproducible fixed point outputs that can be checked against an independent reference | You need private prompts, random sampling or bit-for-bit agreement with IEEE float results |
| You want the checker to validate shapes, tensor names and bounds before execution | You need unbounded loops, general recursion or a scripting language |
| You want agents to inspect typed changes in a local store with `query` and `affected` | You need a shared database for untrusted clients |
| You want local stdio tools for checks, formatting, store queries, compilation and experimental execution proofs | You need a hosted inference service, remote execution or an audited proof system |

## Build and check

```
make check
```

This builds `build/langc` and the tests with TinyCC. `unzip` extracts the [vendored SQLite source](vendor/README.md) during the build. The command-line gate uses POSIX processes and the prover uses POSIX threads. Allow time for the offline proof and mutation tests.

```
build/langc --version
build/langc fmt test/s1/syntax.tl
build/langc fmt --check test/s1/laws.tl
build/langc check --json test/s2/transport.tl
build/langc check --json test/s3/boolean.tl
build/langc check --json test/s5/table.tl
build/langc --gguf build/tiny.gguf check --json test/s5/blocks.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl check --json examples/read.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run examples/read.tl prompt hidden prediction score vote
build/langc --gguf build/tiny.gguf prove test/s9/model.tl build/model.tpf product score vote
build/langc --gguf build/tiny.gguf verify test/s9/model.tl build/model.tpf product score vote
build/langc --gguf build/tiny.gguf prove --whir test/s9/model.tl build/model.tpw product score vote
build/langc --gguf build/tiny.gguf verify --whir --claim test/s9/model.run.json test/s9/model.tl build/model.tpw product score vote
build/langc --db build/demo.db add test/s4/ledger.tl
build/langc --db build/demo.db affected test/s4/same.tl
```

Use `tiny.gguf` for [decoder tests](docs/GGUF.md) and `llama.gguf` for
[execution](docs/RUN.md). The gate also writes `llama-edit.gguf` for store
tests. In the reading example, `hidden` has four lanes, `prediction` has
eight and `vote` is positive. Proving requires a fresh path and OS entropy.
The [12-row fixture](docs/PROOF.md#measurements-and-checks) produces
406,644 bytes in the default TPF1 format and 189,876 bytes in TPW1.
Verify it with the same format, model, file and ordered names.
Use a fresh database for the last two commands. The dry run checks
the update without changing any rows.

The transport file checks eight declarations and discharges six laws. The Boolean example checks thirteen declarations and discharges five laws. The original S1 files illustrate syntax. Checking them reports undefined `Frame` at 2:16 in `laws.tl` and undefined `Toggle` at 2:42 in `syntax.tl`.

## Connect an agent

Run `build/langc mcp` at the repository root, or
`build/langc --db build/demo.db mcp` to query the example store.
See [the protocol guide](docs/MCP.md) for initialization, discovery,
cancellation and all 15 tools. Only `compile` and `prove` write files.
Use the CLI for source runs, artifact replay and store changes.
Start with [g1](examples/skill/g1.tl) to check the model setup.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl check --json examples/skill/g1.tl
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl run examples/skill/g1.tl direction
```

Expect four signed numerators at scale 11, `[3169,1610,-1264,1246]`.
The [skill](SKILL.md) lists the remaining observations and fresh file
paths for all five grades.

## Try a change of layout

```text
build/langc check --json examples/layout.tl
build/langc run examples/layout.tl moved recovered score
```

The first axis varies fastest. Moving from shape `[3, 2]` to `[2, 3]`
places the first entry of each row side by side. The inverse recovers
all six original entries. The transported reader returns 1541/256.
The [execution guide](docs/RUN.md#changing-a-layout) shows the
ordered outputs and proof commands. The [defined category](test/s3/tw2.tl)
and [the primitive](test/s11/twisted.tl) have separate tests.

## Try steering

Use a fresh output path. The example applies half the difference between
the red and blue hidden states. It changes the next piece after
`begin blue` from `ink` to `end` on this fixture.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile examples/control.tl build/steer.gguf direction beforeToken afterToken
build/langc --gguf build/llama.gguf run --artifact build/steer.gguf
```

The overlay contains a closed graph and pins the exact base file. Use
`compile --bundle` to carry the model in the output and omit `--gguf`
when replaying it. See [compatibility and error measurements](docs/RUN.md#control-measurements).

## Try training

The probe learns to separate red and gold from blue and ink. A separate
representation loss trains two factors for the attention output matrix.
Use a new output path for the adapter.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/train.tl run examples/train.tl probeLosses predictions representationLosses adaptedPredictions
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/train.tl compile --lora blk.0.attn_output.weight examples/train.tl build/trained.gguf adapterA adapterB
build/langc --gguf build/llama.gguf run --artifact build/trained.gguf
```

The two loss numerators fall from 1420 to 767 and from 117 to 8 at
scale 11. Both prediction records have rank 3. Replay returns the
learned factors. See [training and error measurements](docs/RUN.md#training-a-probe-and-an-adapter).

## Layout

| Path | Contents |
|------|----------|
| `src/` | CLI, lexer, parser, AST, formatter, type checker, evaluator, GGUF compiler, executor, proof system and store |
| `prelude/llama.tl` | Fixed point tensor operations, one llama block and readers |
| `prelude/control.tl` | Activation control, projection, ablation, weight orthogonalisation and greedy generation |
| `prelude/train.tl` | Logistic probe, representation targets and bounded LoRRA steps |
| `examples/layout.tl` | A checked coordinate equivalence and transported reader |
| `docs/RUN.md` | Traces, reading methods, steering, greedy generation and error measurements |
| `docs/PROOF.md` | Execution proofs, statement bindings, parameters, measured sizes and limitations |
| `docs/WHIR.md` | TPW1 recursive verification, commitments and complete wire format |
| `test/` | Tiller fixtures, expected outputs and C test drivers |
| `docs/SYNTAX.md` | Grammar, formatting rules and diagnostics |
| `docs/GGUF.md` | Binding, encodings, overlays, bundles, control vectors and LoRA adapters |
| `docs/STORE.md` | Commands, model snapshots, resolved identities, type reuse and rollback |
| `docs/KERNEL.md` | Judgments, equality, finite faces, Kan operations and limits |
| `docs/USER-ASK.md` | The requirements, verbatim |
| `docs/DESIGN.md` | The design and the open decisions |
| `docs/PLAN.md` | The slices and their gates |
| [SKILL.md](SKILL.md) | Five worked examples with checks, observations, compilation and replay |
| [docs/MCP.md](docs/MCP.md) | Local stdio tools, arguments, results and limits |
| [docs/HTTP.md](docs/HTTP.md) | Offline HTTP fixtures, [OpenAPI](openapi.json), proof bindings and retry rules |
| [docs/DISCOVERY.md](docs/DISCOVERY.md) | Discovery files, distribution and human sponsorship |
| [docs/TOKENS.md](docs/TOKENS.md) | Measured task and prelude costs with one tokenizer |
| [AGENTS.md](AGENTS.md) | Notes for coding agents |

## Support

Use the repository Sponsor button to support the maintainer's compiler
work, testing and documentation. Local use is free. Agent payments are
unavailable. The [two milestone drafts](docs/MILESTONES.md) have no
campaign, voting or escrow attached.

## Licence

MIT OR Apache-2.0, at your option.
