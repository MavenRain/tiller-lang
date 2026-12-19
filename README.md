# tiller-lang

tiller is a language in development for Representation Engineering on GGUF models. Its design calls for a total, univalent, cubical kernel, an augmented GGUF target and hash-based zero-knowledge proofs of execution.

**S3 checks finite data and discharges path laws.** Start with a [Boolean product](test/s3/boolean.tl), a [bounded history](test/s3/suffix.tl), a [table](test/s3/table.tl) or the [defined twisted interval](test/s3/tw2.tl). See the [kernel guide](docs/KERNEL.md) for the rules and the [plan](docs/PLAN.md) for the store, model and proof tooling.

## Intended uses

| Use tiller when | Use something else when |
|-----------------|-------------------------|
| You read or steer the hidden states of a GGUF model (steering vectors, probes, ablation, weight orthogonalisation, LoRRA) | You train a model from the start (use a training framework) |
| Another party must check your result without your machine: each execution can carry a post-quantum zero-knowledge proof | You need sampling with randomness or IEEE float results that match bit for bit |
| The program must never fail at run time: shapes, tensor names and bounds are checked at compile time | You need unbounded loops or general recursion |
| Agents edit the code: definitions are keyed by hash, a rename is constant time, and `langc check --json` gives fix hints | You need a general-purpose scripting language (use errand-lang) |

## Build and check

```
make check
```

This builds `build/langc` and the tests with TinyCC. The command-line gate uses POSIX processes.

```
build/langc --version
build/langc fmt test/s1/syntax.tl
build/langc fmt --check test/s1/laws.tl
build/langc check --json test/s2/transport.tl
build/langc check --json test/s3/boolean.tl
```

The transport file checks eight declarations and discharges six laws. The Boolean example checks thirteen declarations and discharges five laws. The original S1 files illustrate syntax. Checking them reports undefined `Frame` at 2:16 in `laws.tl` and undefined `Toggle` at 2:42 in `syntax.tl`.

## Layout

| Path | Contents |
|------|----------|
| `src/` | CLI, lexer, parser, AST, formatter, type checker and evaluator |
| `test/` | Tiller fixtures, expected outputs and C test drivers |
| `docs/SYNTAX.md` | Grammar, formatting rules and diagnostics |
| `docs/KERNEL.md` | Judgments, equality, finite faces, Kan operations and limits |
| `docs/USER-ASK.md` | The requirements, verbatim |
| `docs/DESIGN.md` | The design and the open decisions |
| `docs/PLAN.md` | The slices and their gates |
| `AGENTS.md` | Notes for coding agents |

## Licence

MIT OR Apache-2.0, at your option.
