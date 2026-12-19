# AGENTS.md

Notes for coding agents that work in this repository.

## What tiller is

A total, univalent, cubical language for Representation Engineering on GGUF models. The only data type former is a finite observational quotient of a cell monad or of its dual. Programs compile to augmented GGUF files. Each execution can carry a hash-based zero-knowledge proof. See `docs/DESIGN.md`.

## Status

S3 checks the finite quotients in [the kernel guide](docs/KERNEL.md) and formats [the source grammar](docs/SYNTAX.md). Try `test/s3/boolean.tl` for a product, `test/s3/image.tl` for a nonsurjective observation and `test/s3/stream.tl` for finite tests. The S1 syntax files still use undefined names. The [plan](docs/PLAN.md) covers the store and remaining model and proof work.

## Commands

| Command | Result |
|---------|--------|
| `make check` | Builds `build/langc` with `tcc` and runs the tests |
| `build/langc --version` | Prints the version |
| `build/langc fmt FILE` | Writes canonical syntax to stdout |
| `build/langc fmt --check FILE` | Exits 1 with `FMT_DIFF` if valid source needs formatting |
| `build/langc check --json FILE` | One `tiller-check-v1` JSON line: `ok`, `counts` (`parsed`, `typed`, `laws_discharged`, `tests_passed`, `circuit_rows`), `diagnostics` (`code`, `def`, `line`, `col`, `message`, `hint`) |

Exit codes are 0 for success, 1 for a refusal and 2 for a file, resource or usage fault. Typing starts after parsing the file. Only checked definitions contribute to `typed`, and only their proofs with a path result contribute to `laws_discharged`.

## Rules for changes

- C sources are C99 and must build with `tcc -Wall -Werror`.
- Write the laws first, see the checker refuse them, then write the implementation.
- In a `Path` or `PathP`, use the most precise domain type, not a raw primitive.
- Use the actual family for `PathP`. Combine related observations with the same inputs and assumptions in one outer path over a precise compound type. Keep independent proofs separate.
- The sole data former is `quot`. Define new data with cells or cocells. Check every generated monoid, reachable class, eliminator and bound. Keep the kernel's depth and fuel accounting on open terms and on specialization.
- Each slice ends with `make check` green. Preserve the independent face and finite oracles in `test/face.c` and `test/finite.c`.
- Put Tiller examples and expected JSON side by side. Register each case in `test/gate.c` with the canonical file or a syntax refusal. Keep the AST checks in `test/ast.c`.

## Funding

Sponsor through the GitHub Sponsors button of this repository.
