# tiller-lang

tiller is a language in development for Representation Engineering on GGUF models. Its design calls for a total, univalent, cubical kernel, an augmented GGUF target and hash-based zero-knowledge proofs of execution.

**S6 runs a tiny llama and reads its hidden states.** The [Tiller prelude](prelude/llama.tl) implements a one-block forward pass, mean difference, PCA by power iteration and linear probes. Try the [editable example](examples/read.tl) or see [the measured error](docs/RUN.md#error-measurement). The augmented GGUF target, steering and execution proofs remain planned work.

For finite data, start with a [Boolean product](test/s3/boolean.tl), a [bounded history](test/s3/suffix.tl), a [table](test/s3/table.tl) or the [defined twisted interval](test/s3/tw2.tl). See the [kernel guide](docs/KERNEL.md) for the rules and the [plan](docs/PLAN.md) for model and proof tooling.

## Intended uses

| Use tiller when | Use something else when |
|-----------------|-------------------------|
| You want to check a small GGUF forward pass or probe labelled hidden states | You need a production model loader, steering, adapter training or a full tokenizer |
| You need reproducible fixed point outputs that can be checked against an independent reference | You need an execution proof today, random sampling or bit-for-bit agreement with IEEE float results |
| The program must never fail at run time: shapes, tensor names and bounds are checked at compile time | You need unbounded loops or general recursion |
| Agents edit the code: definitions are keyed by hash, a rename is constant time, and `langc check --json` gives fix hints | You need a general-purpose scripting language (use errand-lang) |

## Build and check

```
make check
```

This builds `build/langc` and the tests with TinyCC. `unzip` extracts the [vendored SQLite source](vendor/README.md) during the build. The command-line gate uses POSIX processes.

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
build/langc --db build/demo.db add test/s4/ledger.tl
build/langc --db build/demo.db affected test/s4/same.tl
```

The gate writes two distinct models. Use `tiny.gguf` for [decoder tests](docs/GGUF.md) and `llama.gguf` for [execution](docs/RUN.md). In the example, `hidden` has four lanes, `prediction` has eight and `vote` is positive. Use a fresh database for the last two commands. The dry run checks the update without changing any rows.

The transport file checks eight declarations and discharges six laws. The Boolean example checks thirteen declarations and discharges five laws. The original S1 files illustrate syntax. Checking them reports undefined `Frame` at 2:16 in `laws.tl` and undefined `Toggle` at 2:42 in `syntax.tl`.

## Layout

| Path | Contents |
|------|----------|
| `src/` | CLI, lexer, parser, AST, formatter, type checker, evaluator, source executor and store |
| `prelude/llama.tl` | Fixed point tensor operations, one llama block and readers |
| `docs/RUN.md` | Input pieces, trace format, reading methods and error bounds |
| `test/` | Tiller fixtures, expected outputs and C test drivers |
| `docs/SYNTAX.md` | Grammar, formatting rules and diagnostics |
| `docs/GGUF.md` | Binding, encodings, reader limits and measured errors |
| `docs/STORE.md` | Commands, model snapshots, resolved identities, type reuse and rollback |
| `docs/KERNEL.md` | Judgments, equality, finite faces, Kan operations and limits |
| `docs/USER-ASK.md` | The requirements, verbatim |
| `docs/DESIGN.md` | The design and the open decisions |
| `docs/PLAN.md` | The slices and their gates |
| `AGENTS.md` | Notes for coding agents |

## Licence

MIT OR Apache-2.0, at your option.
