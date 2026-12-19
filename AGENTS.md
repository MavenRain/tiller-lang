# AGENTS.md

Notes for coding agents that work in this repository.

## What tiller is

A total, univalent, cubical language for Representation Engineering on GGUF models. The only data type former is a finite observational quotient of a cell monad or of its dual. Programs compile to augmented GGUF files. Each execution can carry a hash-based zero-knowledge proof. See `docs/DESIGN.md`.

## Status

S2 checks the kernel in `docs/KERNEL.md` and formats the grammar in `docs/SYNTAX.md`. Use `test/s2/transport.tl` for a checked example. The S1 syntax fixtures intentionally use undefined names and future quotient syntax. See `docs/PLAN.md` for the remaining slices.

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
- Each slice ends with `make check` green.
- Put Tiller examples and expected JSON side by side. Register each case in `test/gate.c` with the canonical file or a syntax refusal. Keep the AST checks in `test/ast.c`.

## Funding

Sponsor through the GitHub Sponsors button of this repository.
