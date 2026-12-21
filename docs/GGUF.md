# Binding GGUF weights

`make check` builds a [C99 fixture writer](../test/writer.c) with TinyCC.
It generates small local files under `build/`. These checks need no model
download or running model service. See the [one-block llama fixture](#tiny-llama-model)
for the forward pass.

```text
build/langc --gguf build/tiny.gguf check --json test/s5/floats.tl
build/langc --gguf build/tiny.gguf check --json test/s5/blocks.tl
build/langc --gguf build/tiny.gguf check --json test/s5/shape-mismatch.tl
build/langc --gguf build/unknown.gguf check --json test/s5/unknown-type.tl
```

The [first file](../test/s5/floats.tl) checks 16 declarations and two
laws. The [second](../test/s5/blocks.tl) checks every lane of two Q8_0
blocks in one tensor law. The third binding reverses the axes and fails
with `WEIGHT_SHAPE` even though the product is unchanged. The fourth
refuses an unknown type ID with `UNSUPPORTED_GGML_TYPE`.

## Source contract

Declare a stored tensor as `Tensor [d0, ..., dk] "Q"` with the dimensions in
GGUF order. The first axis varies fastest. Check `weights "NAME"` against
that expected type. The name must match exactly, including case. S5 source
names are 1 to 64 ASCII letters, digits, underscores, dots, hyphens or
slashes. A missing name, different shape and different supported encoding
report separate diagnostics at the name. An omitted model is an error at
`weights` unless a [store](STORE.md#model-snapshots) supplies the bytes.

Use `dequant [F] w` with an explicit fixed point type F and an encoded
tensor w of inferable type. The result has identical axes and element
type F. A stored value has no floating arithmetic operations. A source
tensor may contain at most 1024 elements. The storage parser can validate
larger descriptors within its byte budget.

## Accepted file subset

S5 implements a bounded little-endian subset of the
[GGUF v3 specification](https://github.com/ggml-org/ggml/blob/master/docs/gguf.md).
The checks operate on a single byte snapshot.

* The file cap is 16 MiB. Require magic `GGUF`, version 3, at most 4096
  metadata entries and at most 4096 tensors. Decode multibyte numbers
  explicitly. All length checks precede slicing or conversion to a host
  index.
* Metadata supports tags 0 through 12, including UTF-8 strings, checked
  booleans and homogeneous arrays nested up to eight levels. The reader
  allows 1,048,576 values in total. Each top-level value, including
  `general.alignment`, costs one. Count each array and every element
  recursively. Keys are unique, at most 65,535 bytes, with nonempty
  dot-separated segments of lowercase ASCII
  letters, digits and underscores. Metadata is validated structurally.
  S5 does not interpret tokenizer or architecture fields.
* The default alignment is 32 bytes. A `general.alignment` override must
  be a UINT32 power of two from 8 through 4096. This subset also meets
  [llama.cpp's power-of-two check](https://github.com/ggml-org/llama.cpp/blob/master/ggml/src/gguf.cpp).
  When tensors are present, require zero padding through the aligned data start.
* Tensor names must be unique, nonempty UTF-8 without NUL and at most 64
  bytes. Require one to four positive dimensions. Check products by
  division before multiplying. Offsets are aligned byte distances from
  the data start. Sort by offset to check every extent for overlap and
  available bytes, then sort by name for lookup.
* Validate **all** descriptors and payloads before checking a declaration.
  An unsupported descriptor, including an unused one, fails binding.
  Infinity and NaN in tensor values or quantization scales are refusals.
  Positive and negative zero and finite subnormals are valid.

| Encoding | ggml ID | Storage | Exact value before conversion |
| --- | --- | --- | --- |
| F32 | 0 | 4 bytes | binary32, 8 exponent and 23 fraction bits |
| F16 | 1 | 2 bytes | binary16, 5 exponent and 10 fraction bits |
| BF16 | 30 | 2 bytes | bfloat16, 8 exponent and 7 fraction bits |
| Q8_0 | 8 | 34 bytes per 32 values | binary16 scale times each signed 8-bit lane |

The [ggml type IDs](https://github.com/ggml-org/llama.cpp/blob/master/ggml/include/ggml.h),
[block layout](https://github.com/ggml-org/llama.cpp/blob/master/ggml/src/ggml-common.h)
and [reference dequantization](https://github.com/ggml-org/llama.cpp/blob/master/ggml/src/ggml-quants.c)
specify the wire interpretation. A Q8_0 row has a positive multiple of
32 elements. A block never spans two rows.

The decoder reconstructs a signed integer coefficient times a power of
two. For Q8_0 it multiplies the coefficient by the lane before rounding.
Apply the target scale, round once to nearest with ties to even, then
saturate to the signed range. Very large or tiny exponents are handled
before a shift. See [numeric rules](KERNEL.md#numeric-presentations).

## Measured decoder error

The [independent C oracle](../test/gguf.c) uses a host float for binary32,
expands BF16 into a binary32 bit pattern, and uses a separate arithmetic
binary16 reference. For `Fx [16, 8]` the representable interval is
[-128, 127.99609375]. The last column compares against the float
reference clipped to that interval. The preceding column includes
the full effect of saturation. The fixture deliberately includes
extreme finite values.

| Tensor | Lanes | Saturated | Max absolute error | Max error after clipping reference |
| --- | ---: | ---: | ---: | ---: |
| blk.0.f32 | 8 | 1 | 3.40282347e+38 | 0.001953125 |
| blk.0.f16 | 6 | 2 | 65376.0039 | 0.0009765625 |
| blk.0.bf16 | 6 | 1 | 3.38953139e+38 | 0.001953125 |
| blk.0.q8 | 64 | 0 | 0.001953125 | 0.001953125 |

The gate also sweeps every finite binary16 and BF16 encoding at three
layouts, samples each finite binary32 exponent with both signs and checks
all signed quant codes at seven scales. Its 393,032 comparisons include
the fixture table above. Structural checks include all truncated prefixes
and single-field corruptions. For measurements after running a complete
block, see [forward and reading error](RUN.md#error-measurement).

## Tiny llama model

S6 keeps `build/tiny.gguf` for the mixed-format decoder tests. It has no
transformer block. The same [writer](../test/writer.c) also creates
`build/llama.gguf` from [signed coefficients](../test/coefficients.h)
in units of 1/64. The 12 tensors are F32, with all 236 coefficients
exactly representable in `Fx [16, 11]`. The file has 32-byte alignment.
These are synthetic weights for the [source executor](RUN.md).

| Tensor names | Shape in GGUF order |
| --- | --- |
| `token_embd.weight`, `output.weight` | [4, 8] |
| `blk.0.attn_norm.weight`, `blk.0.ffn_norm.weight`, `output_norm.weight` | [4] |
| `blk.0.attn_q.weight`, `blk.0.attn_k.weight`, `blk.0.attn_v.weight`, `blk.0.attn_output.weight` | [4, 4] |
| `blk.0.ffn_gate.weight`, `blk.0.ffn_up.weight` | [4, 8] |
| `blk.0.ffn_down.weight` | [8, 4] |

The metadata specifies llama, context 2, width 4, one block, one
attention head and one KV head, FFN width 8, RMS epsilon 1/2048, four
rotary dimensions and base 10000. The tokenizer metadata gives IDs 0
through 7 to `<unk>`, `<s>`, `</s>`, `red`, `gold`, `blue`, `ink` and
`gray`. The prelude maps these whole pieces to coordinates explicitly.
It assumes these architecture parameters. The generic reader validates
metadata structure, tensor names, encodings and shapes. It does not
infer a matching program or tokenize arbitrary text.

The [store test](../test/store.c) pins these entire files by SHA3-256.
The edit changes only the first output weight, from -11/64 to +1.

| File under build | Bytes | SHA3-256 |
| --- | ---: | --- |
| `tiny.gguf` | 836 | `cbea3f61c4a8986b0f5d67a27f163294d5b3ea68e24d812007473ebbe1a57a68` |
| `llama.gguf` | 2752 | `b2bdf4519b640b00b0db21b1394a0aa2c45593029250abf9f1b06b5b5ad34e92` |
| `llama-edit.gguf` | 2752 | `3fa49eb083fa8a154778df53a33540973ddbb8305af64c27e9fc8e3181034407` |

## Errors and progress

Standalone `check` parses the source before loading a supplied model.
On a model format error the parsed count is available, the typed count is zero,
and the diagnostic has no definition or source coordinates. Invalid
structure, a nonfinite payload or an unsupported type returns status 1.
A missing file, oversized file or allocation failure returns status 2.
Name, shape and encoding refusals during checking retain the successfully
checked prefix. Formatting requires only the source file.

## Model binding in execution proofs

For the same ordered source entry and model, [TPF1](PROOF.md) and
[TPW1](WHIR.md) use the overlay's TIR1 program digest and TWT1 weights
commitment. Both require the exact whole-file SHA3-256, including
padding and metadata.
Repacking a tensor without changing its decoded numbers can therefore
invalidate a proof. With no weights in the program, supplying a model
still binds the file. The verifier runs the bounded model loader and
prepares public cells for the referenced lanes with the ordinary integer
decoder. The arithmetic proof checks reads against those cells. It relies
on the loader and decoder for the cells' values.

A proof is a separate file. S10 leaves GGUF metadata, layout and graph
encodings unchanged. A LoRA compilation still uses TLA1 to bind the
target and factor orientation. Proving the two source observations uses
TIR1 and attests their computed values. Check the emitted adapter and
its target separately with artifact replay. Supply the complete replay
line as `verify --whir --claim PATH` on the source and the same two
ordered names to check that TPW1 binds exactly those observations.
Keep the original base GGUF for both operations. The proof row limit
does not apply to artifact execution.

## Augmented GGUF

Run from the repository root with fresh output paths. The three modes
below package the same entry when given the same ordered selection.
[LoRA adapters](#lora-adapters) additionally bind a destination matrix.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile examples/control.tl build/overlay.gguf direction
build/langc --gguf build/llama.gguf run --artifact build/overlay.gguf
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile --bundle examples/control.tl build/bundle.gguf direction
build/langc run --artifact build/bundle.gguf
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/control.tl compile --control examples/control.tl build/vector.gguf direction
build/langc --gguf build/llama.gguf run --artifact build/vector.gguf
```

The [writer](../src/artifact.c) checks all source and takes 1 to 64
observations in request order. The default overlay contains just
metadata and zero padding to 32 bytes. It needs the exact base at replay.
A bundle appends eight fields after the base metadata and adjusts the
metadata count and zero padding. Descriptor order, offsets, gaps and
tensor bytes are retained. Removing the suffix and restoring the count
and original alignment recovers the pinned file. A bundle takes no
external base. A control vector is a separate overlay with derived
tensors. A base containing any `tiller.` key is refused.

### Version 1 fields

Each digest is SHA3-256 written as 64 lowercase ASCII hex digits.
All encoded integers are little endian. These keys appear in order.

| Key | GGUF type | Value |
| --- | --- | --- |
| `tiller.version` | UINT32 | 1 |
| `tiller.mode` | STRING | `overlay`, `bundle`, `controlvector` or `adapter` |
| `tiller.base.sha3_256` | STRING | Digest of the entire original GGUF |
| `tiller.program.root` | STRING | Digest of the IR payload |
| `tiller.program.ir` | ARRAY of UINT8 | Ordered entry graph |
| `tiller.weights.commitment` | STRING | Digest of the tensor manifest |
| `tiller.entry.inputs` | ARRAY of STRING | Empty for closed S7 entries |
| `tiller.entry.outputs` | ARRAY of STRING | One description per observation |

For overlay, bundle and control, the IR starts with ASCII `TIR1`,
a u32 output count, then one u32
zero-based graph index and 64-byte [definition hash](STORE.md#what-is-hashed)
per output. The rest is executable Tiller source, one compact declaration
per LF-terminated line. Walk roots in request order and dependencies in
source occurrence order, including references in types. Emit in postorder,
merge equal hashes, number definitions `g0`, `g1`, ... and rewrite bound
variables by level with prefix `v`. Weight identities include the base
pin. Unused declarations and display names are outside the entry root.

A description gives the display name, a space, layout, a space and the
64-byte type hash. Layouts include `Fx[16,11]`, `Tensor[4] Fx[16,11]`,
`Axis[8]` and `Class[8]`. Within brackets decimal components are
comma-separated with no spaces. Shapes use the stored axis order.

The manifest starts with ASCII `TWT1` and a u32 count of **all** base
tensors. In bytewise name order append the u64 name length, name bytes,
u32 ggml ID, u32 rank, each dimension as u64, u64 payload byte length
and 64-byte digest of the raw payload. A metadata-only edit can preserve
this commitment while changing the whole-file pin. Derived directions
are checked by regeneration. Digests establish content identity and
provide no evidence about who produced a file.

### Validation and diagnostics

Before creating the destination exclusively, the writer parses the
encoded bytes, resolves the base, rechecks the graph in a fresh kernel,
regenerates the entire file and compares the selected results with the
source run. Replay repeats the file and graph checks and returns all
observations as [tiller-run-v1](RUN.md#source-executor). It takes no
source or prelude. A failed check yields an empty trace. The
[round-trip tests](../test/artifact.c) also reopen each written file.

S11 preserves the wire formats. The [layout example](RUN.md#changing-a-layout)
is a TIR1 entry with three ordinary outputs. Its reachable source includes
the coordinate maps, inverse laws and coherence field. The graph also
retains references that occur only in a chart face, witness or partial
element. Replay rechecks those dependencies in a fresh kernel. The
[chart overlay test](../test/artifact.c) changes a coordinate while
keeping the syntax valid, recomputes the outer digest and checks for
`ARTIFACT_GRAPH` at replay. The loader also refuses corrupted twisted
and Glue syntax. Pure reindexing changes the observation order without
adding tensor payloads to the overlay. The whole base and TWT1 manifest
are still checked. TLA1 additionally binds an adapter target, whereas
both execution proof protocols use the TIR1 entry.

Use a writable directory on a filesystem that supports POSIX hard links.
The compiler writes a private temporary file beside the requested path,
sets permissions from the caller's umask, calls `fsync`, closes the file
and creates the final name with `link`. An existing name is
never replaced. An interruption can leave a scratch file named
`.tiller-XXXXXX` (or `_tiller-XXXXXX` for dot-prefixed destinations)
with a random suffix. Until the link succeeds, the requested path stays
free for a retry. This covers process interruption. There is no guarantee
of durability across power loss.

A successful `tiller-compile-v1` line includes `ok`, `mode`,
`program_root`, `weights_commitment`, `base_sha3_256`, `outputs`
(count), `bytes` and `diagnostics`. Failure reports `ok` false and a
diagnostic. All [file limits](#accepted-file-subset) apply to the
finished image, including one metadata element per IR byte. Both the
source and rendered graph must fit the [kernel limits](KERNEL.md#bounds-and-progress).

| Diagnostic | Cause |
| --- | --- |
| `MODEL_REQUIRED` | Missing base for compilation or overlay replay |
| `ARTIFACT_BASE` | Conflicting, reserved or mismatched base |
| `ARTIFACT_GRAPH` | Entry source or selection failed rechecking |
| `ARTIFACT_FORMAT` | Invalid fields, commitments or noncanonical encoding |
| `CONTROL_MODEL`, `CONTROL_SHAPE` | Missing llama dimensions, too many vectors or wrong layout |
| `IO`, `IO_SIZE` | Includes an existing destination or an oversized image |

Ordinary source, observation and GGUF errors retain their own codes.

## llama.cpp conventions

The convention check used llama.cpp v1.1.0 at
`171527522610996f5f0acf12334e185156ca8f44`.
The [generator](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/tools/cvector-generator/cvector-generator.cpp#L357-L374)
writes STRING `general.architecture` = `controlvector`, STRING
`controlvector.model_hint` from the model architecture (here `llama`)
and INT32 `controlvector.layer_count` equal to the number of vectors.
The [mean](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/tools/cvector-generator/mean.hpp#L18)
and [PCA](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/tools/cvector-generator/pca.hpp#L305)
paths name tensors `direction.1`, `direction.2` and so on.
S7 writes one rank-one F32 tensor per output, in selection order, with
32-byte alignment. Each signed Fx value is exactly representable in
binary32. The base must declare UINT32 `llama.embedding_length` equal
to the vector width and UINT32 `llama.block_count` at least the count.

The [loader](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/common/common.cpp#L2003-L2090)
visits every tensor and accepts one-based indices through block count N.
It expects consistent widths. A vector file contains no base tensors.
The [generator](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/tools/cvector-generator/cvector-generator.cpp#L192-L215)
collects N-1 directions. The [runtime](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/src/llama-adapter.cpp#L65-L76)
leaves slot zero empty and uses slots 1 through N-1, after the
[FFN residual](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/src/models/llama.cpp#L204-L210).
For N = 1, `direction.1` meets the loader convention and **there is no
active external slot**. See the [separate measurements](RUN.md#control-measurements).

## LoRA adapters

Use the trained pair from [the example](../examples/train.tl). The
arguments after `--lora` are the target matrix name, source file,
fresh destination, A binding and B binding, in that order.

```text
build/langc --gguf build/llama.gguf --prelude prelude/llama.tl --prelude prelude/train.tl compile --lora blk.0.attn_output.weight examples/train.tl build/trained.gguf adapterA adapterB
build/langc --gguf build/llama.gguf run --artifact build/trained.gguf
```

This is a separate GGUF v3 adapter containing one pair, with 32-byte
alignment. It leaves the model untouched. Replay checks the original
base and returns the two Fx tensors. To observe the changed activations
and logits, run [the training example](RUN.md#training-a-probe-and-an-adapter).
The gate uses the Tiller reader and a C99 reference and needs no external
inference service.

The [pinned loader](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/src/llama-adapter.cpp)
looks up the full base name after removing `.lora_a` or `.lora_b`.
Both factors must be present. S8 accepts a two-dimensional weight on
a llama base. The [default ggml buffer](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/ggml/include/ggml.h)
has 64 bytes, including the terminator. The [GGUF reader](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/ggml/src/gguf.cpp)
rejects names that fill it. Limit the base name to 56 allowed bytes
and exclude either factor suffix anywhere in it. The adapter appends
the suffix after `.weight` when the base name ends in `.weight`.

| [Metadata key](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/src/llama-arch.cpp) | GGUF type | Value |
| --- | --- | --- |
| `general.type` | STRING | `adapter` |
| `general.architecture` | STRING | `llama`, matching the base |
| `adapter.type` | STRING | `lora` |
| `adapter.lora.alpha` | FLOAT32 | Rank r |

The [scale rule](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/src/llama-adapter.h)
multiplies the external strength by alpha divided by the first dimension
of B for nonzero alpha. S8 therefore emits unit gain at strength one.
Both tensors use exact F32 storage of their Fx lanes, A first, B at
the next aligned offset. For a base with dimensions [m,n], the
[application sites](https://github.com/ggml-org/llama.cpp/blob/171527522610996f5f0acf12334e185156ca8f44/src/llama-graph.cpp)
determine the orientation. The first axis varies fastest.

| Target | A | B | Added component |
| --- | --- | --- | --- |
| Ordinary projection | [m,r] | [r,n] | For output j, sum B[k,j] times the dot of A[:,k] with the input |
| Name ending in `token_embd.weight` | [r,n] | [r,m] | For token j and lane i, sum B[k,i] times A[k,j] |

In both cases enforce equal inner rank, including the embedding branch.
The training example uses [4,1] and [1,4]. The [orientation laws](../test/s8/adapter.tl)
also exercise an ordinary [4,8] matrix and its embedding counterpart
at rank two.

The eight Tiller fields have the [version 1 layout](#version-1-fields).
The adapter IR starts with `TLA1` and two output records in the usual
format. After the records and before the source, insert a u64 byte
count and the exact target bytes. This commits the destination matrix
in the program root. The other modes still use `TIR1` unchanged.
Regeneration verifies the complete adapter including descriptors, alpha,
alignment, payloads and both derived names.

`LORA_MODEL` indicates an unsupported architecture. `LORA_TARGET`
indicates an invalid, absent or non-matrix target. `LORA_PAIR` requires
two selected outputs, and `LORA_SHAPE` identifies non-matrix factors
or incompatible dimensions. The ordinary observation errors apply first.
The [artifact tests](../test/artifact.c) reopen the trained result and
three rank-two results, compare every embedding row, apply the learned
update independently, and exercise incorrect bases and altered files.

With the [optional CPU client](RUN.md#separate-llamacpp-comparison)
built against llama.cpp 1.1.0 and ggml 1.1.1, run
`build/libcheck --adapter build/trained.gguf` on the example above.
The ggml reader checks the three string fields, F32 alpha of one, both
tensor names and dimensions and all eight coefficients. This file check
starts no inference.
