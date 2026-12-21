# Source tokens for the five agent tasks

On the [five examples](../SKILL.md), **Tiller used 776 task tokens,
NumPy 545 and Rust 654**. With all shared source counted once the totals
were 8,171, 1,782 and 4,140. These are measurements of specific programs.
They say little about the length of an agent conversation or the cost of
a model inference.

## What each program had to do

The input was the same local `build/llama.gguf` made by `make check`
(SHA-256 `d1de13048030776a6009c8355740fbfaa4210a1a5005b97854ba079a7afb5e31`).
The comparison uses the [Tiller programs](../examples/skill/), an
[importable NumPy library](tokens/numpy_repe/) and a
[Rust implementation](tokens/rust/). All read tensors from that GGUF.
They use the same vocabulary order, two positions, post-FFN state,
fixed-point scale 11, saturating 16-bit lanes, round-to-even arithmetic,
pairwise sums and first-axis-fastest output. Floating point is confined
to decoding F32 storage. Each task includes a check of the designated
observation. The [NumPy tests](tokens/numpy_repe/test_traces.py) compare
every output to the corresponding run receipt. The
[Rust tests](tokens/rust/check.rs) reconstruct the complete JSON lines.

| Task | Calculation | Outputs in order |
|---|---|---|
| g1 | Subtract the blue and ink mean from the red and gold mean | `direction` |
| g2 | Fit the threshold at the four-state centroid, classify gray with g1 | `hidden score threshold vote` |
| g3 | Add half of red minus blue to blue, read greedy pieces | `shifted original changed` |
| g4 | Remove the projection of red on (1, -1, 1, 1)/2, measure the remaining tick | `residual remaining` |
| g5 | Apply that projection removal to each output-space column of the attention mix, then measure all components | `clean leakage` |

## Counts

A **task** column counts just the named source file. A **standalone**
column adds the full model prelude and any other required source.
For g2 it includes g1. For g3, g4 and g5 it includes the control prelude.
Each standalone row starts empty. The last row shows a reader who
loads each file once across all five tasks.

| | Tiller task | NumPy task | Rust task | Tiller standalone | NumPy standalone | Rust standalone |
|---|---:|---:|---:|---:|---:|---:|
| g1 | 135 | 111 | 159 | 5,479 | 1,253 | 3,444 |
| g2 | 136 | 99 | 139 | 5,615 | 1,352 | 3,583 |
| g3 | 192 | 114 | 138 | 7,587 | 1,351 | 3,624 |
| g4 | 181 | 110 | 120 | 7,576 | 1,347 | 3,606 |
| g5 | 132 | 111 | 98 | 7,527 | 1,348 | 3,584 |
| Sum of rows | 776 | 545 | 654 | 33,784 | 6,651 | 17,841 |
| Distinct files | 776 | 545 | 654 | 8,171 | 1,782 | 4,140 |

| Shared source | Model tokens | Control tokens | Counted bytes for all distinct files, including tasks |
|---|---:|---:|---:|
| Tiller `prelude/llama.tl`, `prelude/control.tl` | 5,344 | 2,051 | 24,254 |
| Python `base.py`, `control.py` | 1,142 | 95 | 5,270 |
| Rust `reader.rs` + `base.rs`, `control.rs` | 1,270 + 2,015 | 201 | 13,402 |

The Tiller preludes are the real checked libraries, including definitions
unused by these five programs. The comparison modules implement just
the needed subset. Python uses installed NumPy and `gguf.GGUFReader`.
Rust includes a small reader limited to the F32 fixture. The Tiller
compiler includes a GGUF reader. No compiler, interpreter, installed
package or standard library source is charged. Tiller checks paths
during elaboration. The Python and Rust assertions execute on the
fixture. The Rust tests also cover all 65,536 signed raw values and
the halfway points above them during F32 decoding.
Matching observations do not establish general equivalence,
type safety or the same proof guarantees.

## Measurement and reproduction

The [per-file data](tokens/counts.tsv) gives the original bytes,
counted bytes and tokens in measurement order. Read UTF-8 with LF
endings, retaining the last LF, comments, whitespace, imports and task
assertions. Skip only the 53-byte local edit-guard comment on the first
line of each Python module, as recorded in [the counter](tokens/count.c).
Tokenize each file **separately**, once, with the
[`encode_ordinary` method](https://github.com/openai/tiktoken/blob/main/tiktoken/core.py)
of [tiktoken 0.13.0](https://pypi.org/project/tiktoken/0.13.0/),
`o200k_base`. There are no wrapper tokens or separators. The
[encoding data](https://github.com/openai/tiktoken/blob/main/tiktoken_ext/openai_public.py)
had SHA-256 `446a9538cb6c348e3516120d7c08b09f57c36495e2acfffe59a5bf8b0cfb1a2d`.
The counter checks decoding back to the original counted text. Two runs
with a populated cache gave identical rows. Add the
individual counts using the dependencies above. Counting a concatenation
can merge tokens across boundaries.

The harnesses, JSON goldens, diagnostic files, model bytes, generated
artifacts, command lines and documentation are outside these source counts.
No alternative formatting or minification was tried. A different formatter,
library boundary, tokenizer or input family can change the result.

For the optional reproductions, start at the repository root after the
ordinary offline gate. The local comparison used CPython 3.14,
NumPy 2.4.2, gguf 0.17.1, PyYAML 6.0.5, tqdm 4.70.2 and
rustc 1.96.0-nightly (cf7da0b72), edition 2021. These dependencies
are separate from the compiler build.

```text
python3.14 -B -m unittest -v docs.tokens.numpy_repe.test_traces
rustc --edition=2021 -Dwarnings --test docs/tokens/rust/check.rs -o build/compare-rust
build/compare-rust
```

Build `docs/tokens/count.c` with TinyCC, `-std=c99 -Wall -Werror`,
the Python include and library directories and `-lpython3.14`.
Give the resulting executable a cache directory followed by the paths
in the first column of the TSV, omitting its header. For example, a
single-file check is `build/count build/encoding examples/skill/g1.tl`.
The embedded Python must see the pinned tiktoken package. A cold cache
can require a download of the public encoding data. The counter sends
no program or model bytes. Neither comparison nor tokenizer runs in
`make check`.
