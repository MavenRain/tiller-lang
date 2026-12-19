# AGENTS.md

Notes for coding agents that work in this repository.

## What tiller is

A total, univalent, cubical language for Representation Engineering on GGUF models. The only data type former is a finite observational quotient of a cell monad or of its dual. Programs compile to augmented GGUF files. Each execution can carry a hash-based zero-knowledge proof. See `docs/DESIGN.md`.

## Status

S4 stores checked Tiller definitions in a [portable SQLite database](docs/STORE.md). See [the kernel guide](docs/KERNEL.md), [source grammar](docs/SYNTAX.md) and [plan](docs/PLAN.md). Try [the store fixture](test/s4/ledger.tl) for a test, contract, dependent proof and ordinary law, or [the Boolean product](test/s3/boolean.tl) for finite data. The S1 syntax files still use undefined names. GGUF binding and execution remain ahead.

## Commands

| Command | Result |
|---------|--------|
| `make check` | Builds `build/langc` with `tcc` and runs the tests |
| `build/langc --version` | Prints the version |
| `build/langc fmt FILE` | Writes canonical syntax to stdout |
| `build/langc fmt --check FILE` | Exits 1 with `FMT_DIFF` if valid source needs formatting |
| `build/langc check --json FILE` | One `tiller-check-v1` JSON line: `ok`, `counts` (`parsed`, `typed`, `laws_discharged`, `tests_passed`, `circuit_rows`), `diagnostics` (`code`, `def`, `line`, `col`, `message`, `hint`) |
| `build/langc [--db PATH] add FILE` | Resolve against the store and insert checked definitions |
| `build/langc [--db PATH] affected FILE` | Check an update read-only and inspect its closure, proposed hashes and counters |
| `build/langc [--db PATH] update FILE` | Commit all changes together after affected obligations pass |
| `build/langc [--db PATH] query FORM ARG` | Look up names, hashes, references, callers, types, dependents, signatures or history |
| `build/langc [--db PATH] rename OLD NEW` | Change one name row |
| `build/langc [--db PATH] export DIR` | Write a fresh `tiller.tl` text view |

The default file is `tiller.db`. Use a fresh database for experiments. Store commands return one `tiller-store-v1` line. Standalone checks never load it. Build with TinyCC and `unzip` for the [vendored source](vendor/README.md).

Exit codes are 0 for success, 1 for a refusal and 2 for a file, resource or usage fault. Typing starts after parsing the file. Only checked definitions contribute to `typed`, and only their proofs with a path result contribute to `laws_discharged`.

## Rules for changes

- C sources are C99 and must build with `tcc -Wall -Werror`.
- Write the laws first, see the checker refuse them, then write the implementation.
- In a `Path` or `PathP`, use the most precise domain type, not a raw primitive.
- Use the actual family for `PathP`. Combine related observations with the same inputs and assumptions in one outer path over a precise compound type. Keep independent proofs separate.
- The sole data former is `quot`. Define new data with cells or cocells. Check every generated monoid, reachable class, eliminator and bound. Keep the kernel's depth and fuel accounting on open terms and on specialization.
- Each slice ends with `make check` green. Preserve the independent face and finite oracles in `test/face.c` and `test/finite.c`.
- Put Tiller examples and expected JSON side by side. Register each case in `test/gate.c` with the canonical file or a syntax refusal. Keep the AST checks in `test/ast.c`.
- Keep store regressions in `test/store.c`. Drive the CLI and reopen the database to check actual rows. Preserve alias identity, one-row rename, type-cache fallback, dry-run and rollback checks. Changes to canonical bytes or trusted judgments require a store compatibility decision.

## Funding

Sponsor through the GitHub Sponsors button of this repository.
