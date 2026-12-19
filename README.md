# tiller-lang

tiller is a language in development for Representation Engineering on GGUF models. Its design calls for a total, univalent, cubical kernel, an augmented GGUF target and hash-based zero-knowledge proofs of execution.

**S1 supports parsing and formatting.** See [the syntax guide](docs/SYNTAX.md) for examples and [the plan](docs/PLAN.md) for the remaining work. Type checking starts in S2.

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
build/langc check --json test/s1/laws.tl
```

The last command reports two parsed definitions, zero typed definitions and zero discharged laws. It exits 1 with `NOT_YET_TYPED`. Empty and comment-only programs pass. Syntax errors include a location and a fix hint.

## Layout

| Path | Contents |
|------|----------|
| `src/` | CLI, lexer, parser, AST and canonical formatter |
| `test/` | Tiller fixtures, expected outputs and C test drivers |
| `docs/SYNTAX.md` | Grammar, formatting rules and diagnostics |
| `docs/USER-ASK.md` | The requirements, verbatim |
| `docs/DESIGN.md` | The design and the open decisions |
| `docs/PLAN.md` | The slices and their gates |
| `AGENTS.md` | Notes for coding agents |

## Licence

MIT OR Apache-2.0, at your option.
