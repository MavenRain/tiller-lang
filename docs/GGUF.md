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
