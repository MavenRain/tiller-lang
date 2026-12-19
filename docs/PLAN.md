# tiller-lang plan (S0, 2026-12-19)

Source: `USER-ASK.md` (verbatim) and `DESIGN.md`. Each slice ends with a green gate, an oo review, a signed commit and a push. Rules for every slice and every hand-off prompt:

- Bash calls only `errgrep` or `langc run` / `langc check` of an errand-lang script; no `;`, `&&`, `||`, pipe, `$( )` or env prefix; two or more commands go in one errand-lang script.
- Proof-driven: write the laws first (`def lawNAME : Path T LHS RHS := refl`), see the checker refuse, then implement until it passes. Bundle laws on precise compound types; keep `Path` outermost; never weaken a law.
- Path and PathP: no primitive obsession; use the most precise domain type; for PathP give the exact type family.
- Tests are in the guest language (tiller) as soon as S1 can parse them; until then the gate is the Makefile.
- No outward step (public visibility, registry listing, deploy, payment configuration, campaign) without a USER go.

## Slices

| Slice | Scope | Gate (all exit 0) |
|-------|-------|-------------------|
| S0 | Seed: USER-ASK, DESIGN, PLAN, README (when-to-use table), AGENTS.md, licences; `src/main.c` stub `langc` built by `tcc`: `langc --version`; `langc check --json FILE` gives `tiller-check-v1` with zero counts for an empty file and refuses any other file with `NOT_YET`; private repo, push, sponsor button | `make check` (tcc build, 3 expected-output tests) |
| S1 | Lexer, parser, canonical printer: `fmt`, `fmt --check`; `check --json` counts `parsed`; diagnostics with line, col, hint | `make check`; fmt idempotence on all test files |
| S2 | Kernel core: universes, Pi, NbE, definitional equality, Dedekind interval, Path and PathP, transport and hcomp on the finite fragment; laws counted in `laws_discharged`; fuel cap | law suite in tiller; refusal suite (each refusal code has a test) |
| S3 | The former: cell and cocell signatures, finite monoids, Tw(M) contexts, `quot`, finiteness check, fold and observe eliminators; Bool, Fin, Z/n, Sat N, Last L, sums, records, tables | law suite for each derived type; finiteness refusals |
| S4 | Store: vendored SQLite, SHA3-256 hashes, `add`, `query` (8 forms + `affected`), `rename`, `export`; `update` as one transaction with type-cache reuse and the affected-set run | rename is one row (test counts rows); rollback test; cache-hit counts |
| S5 | Numeric base: `Fx`, tables, tensors; GGUF v3 reader; `dequant` F32, F16, BF16, Q8_0; compile-time `weights` binding; tiny synthetic GGUF writer for tests | bind refusals (missing name, wrong shape, unknown ggml type); dequant laws |
| S6 | Prelude: llama forward pass on the tiny model; reference executor; RepE reading (mean difference, PCA by power iteration, probes) | outputs equal recorded fixtures; error bound recorded |
| S7 | RepE control (activation addition, contrast vector, piecewise, ablation, weight orthogonalisation); greedy generation; augmented GGUF writer (control-vector layout, `tiller.*` keys); reader conformance | round trip of each written GGUF through the reader; llama.cpp conventions checked against its source |
| S8 | `grad`; LoRRA; LoRA-adapter GGUF output; logistic probe | gradient laws on small cases; adapter round trip |
| S9 | Arithmetisation (trace, AIR, LogUp), `circuit_rows` in `check --json`; FRI prover and verifier with zero knowledge; `prove`, `verify` on the tiny model | verify accepts honest proofs; mutation tests (each changed byte is refused) |
| S10 | Smaller proofs: WHIR commitment, recursive compression; size table per example | proof sizes recorded; verify gates as S9 |
| S11 | Glue and univalence in full; Tw(2) primitive; layout-equivalence transport example | canonicity tests on Tw(2); univalence laws |
| S12 | Agent surface: SKILL.md (g1 to g5 graded), AGENTS.md, `langc mcp`, `docs/TOKENS.md` | MCP tool suite; each SKILL example checks and runs |
| S13 | Publication: FUNDING.yml, funding.json, llms.txt, ai-donate.json, OpenAPI, x402 endpoint with the 402 price, MCP registry entry, AgentFund milestones, measurement | readback hashes; each outward row needs a USER go |

## Open decisions

See `DESIGN.md` section 11 (NAME, DECIDE-1 to DECIDE-6). The defaults apply until the USER answers. S11 depends on DECIDE-2; S5 depends on DECIDE-3; S9 depends on DECIDE-4; S13 depends on DECIDE-5 and DECIDE-6.
