# tiller-lang

tiller is a total, univalent, cubical language for Representation Engineering on GGUF models. The compiler refuses each program that could fail at run time. A program compiles to an augmented GGUF file, and a hash-based zero-knowledge proof can prove each execution.

Status: **S0 seed.** `langc` is a stub that TinyCC builds. It accepts only an empty program. The design is in [docs/DESIGN.md](docs/DESIGN.md) and the slice plan is in [docs/PLAN.md](docs/PLAN.md).

## When to use tiller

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

This builds `build/langc` with `tcc` and runs the S0 tests.

```
build/langc --version
build/langc check --json FILE
```

## Layout

| Path | Contents |
|------|----------|
| `src/main.c` | `langc` (S0 stub) |
| `test/s0/` | S0 tests and expected outputs |
| `docs/USER-ASK.md` | The requirements, verbatim |
| `docs/DESIGN.md` | The design and the open decisions |
| `docs/PLAN.md` | The slices and their gates |
| `AGENTS.md` | Notes for coding agents |

## Licence

MIT OR Apache-2.0, at your option.
