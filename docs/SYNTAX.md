# Tiller source syntax

The formatter works on a complete parse. The checker also resolves names
and checks definitions in source order. See [the kernel guide](KERNEL.md)
for the judgments and computation rules.

## An example

```tl
def id : (A : Type) -> A -> A := fun (A : Type) => fun (x : A) => x
def beta : (A : Type) -> (x : A) -> Path A (id A x) x := fun (A : Type) => fun (x : A) => refl
```

This checks two definitions and discharges one law. A checked data
example uses a two-state monoid and a unary cell.

```tl
monoid Join := {0 1, 1 1}
def Flag : Type := quot (cell {low => 0, raise arity 1 => 1} where {raise raise = raise}) by Join
def low : Flag := make Flag low
def raise : Flag -> Flag := make Flag raise
def Box : Type := quot (cocell {get : Flag}) by Depth 1
def v : Box := pack Box {get => raise low}
def get : Box -> Flag := observe Box {get}
def back : Flag -> Flag := fold Flag Flag {low => low, raise => raise}
def same : Path Flag (back (get v)) (raise low) := refl
```

The label `raise` takes one recursive argument. The equation identifies
two raises with one. The depth-one cocell `Box` answers a single query.
See the [source](../test/s3/layout.tl) and [expected JSON](../test/s3/layout.expected).

## Tokens

A name starts with an ASCII letter or underscore. The remaining bytes may
also include ASCII digits. Case matters. The reserved words are `def`,
`fun`, `Path`, `PathP`, `refl`, `transport`, `hcomp`, `quot`, `cell`, `cocell`
and `by`, plus `monoid`, `arity`, `where`, `make`, `multiply`, `context`,
`fold`, `pack`, `observe` and `unfold`. A keyword must be a whole name,
so `Pathway` is an ordinary name.
Observer names `Tags`, `Cyclic`, `Sat`, `Last` and `Depth` are reserved.
The checker reserves the names `I`, `i0`, `i1`, `meet`, `join`, `Type` and
`Type` with a decimal suffix. Use `Type` for level zero and `Type1` through
`Type255` for the higher levels. Leading zeroes are invalid.

Space, tab, LF, CRLF and CR separate tokens. Each of `:=`, `=>`, `->` and
`--` must be contiguous. A comment starts at `--` and runs to the end of
the line or file. A comment may contain tabs, printable ASCII and bytes
above 127. NUL and other ASCII controls except the whitespace listed above
are errors even inside a comment. The source limit is 1 MiB.

## Grammar

Quoted text is literal. Brackets mark optional parts and braces mark
repetition. A quoted brace is punctuation in the source.

```text
program     = { definition | monoid } EOF
monoid      = "monoid" name ":=" "{" [ row { "," row } ] "}"
row         = number { number }
number      = digit { digit }
definition  = "def" [ role ] name ":" term ":=" term
role        = "test" | "contract" | "proof"
term        = "fun" "(" name ":" term ")" "=>" term
            | "(" name ":" term ")" "->" term
            | domain [ "->" term ]
domain      = application | "Path" atom atom atom | "PathP" atom atom atom
            | "transport" atom atom | "hcomp" atom system atom | quotient
            | operation | numeric | cubical
application = atom { atom }
atom        = name | number | "refl" | "(" term ")"
system      = "{" [ wall { "," wall } ] "}"
wall        = test { "&" test } "=>" term
test        = atom "=" atom
cubical     = ("Tw" | "left" | "right" | "swap") "[" term "]"
            | ("TwPath" | "TwPathP" | "twist") "[" term "]" atom atom
            | "Equiv" "[" term "," term "]"
            | "equiv" "[" term "," term "]" atom atom atom atom atom
            | ("idEquiv" | "ua" | "pathEquiv") "[" term "]"
            | ("forward" | "inverse" | "section" | "retract" | "coherence") "[" term "]"
            | "Glue" "[" term "]" system
            | "glue" "[" term "]" "{" [ part { "," part } ] "}" atom
            | "unglue" "[" term "]" system atom
            | "isProp" "[" term "]" | "Trunc" "[" term "," term "]"
            | "squash" "[" term "," term "]" atom atom
part        = test { "&" test } "=>" term ":" term
quotient    = "quot" "(" signature ")" "by" application
signature   = ( "cell" | "cocell" ) "{" [ field { "," field } ] "}"
              [ "where" "{" equation { "," equation } "}" ]
field       = name [ "arity" number ] [ ":" term ] [ "=>" row ]
equation    = word "=" word
word        = name [ number ] { name [ number ] }
operation   = "make" atom name | "multiply" atom | "context" atom number number
            | "fold" atom atom clauses | "pack" atom clauses
            | "unfold" atom atom clauses clauses
            | "observe" atom "{" [ name { "," name } ] "}"
clauses     = "{" [ clause { "," clause } ] "}"
clause      = name "=>" term
numeric     = "Fx" "[" number "," number "]"
            | "fx" "[" atom "]" signed
            | ("fxAdd" | "fxSub" | "fxMul" | "fxNeg" | "fxMax") "[" atom "]"
            | ("fxLt" | "fxEq") "[" atom "," atom "]"
            | "fxDiv" "[" atom "]" signed
            | ("fxLookup" | "fxLookupD") "[" atom "]" signed number
            | "grad" "[" atom "]" atom
            | "Axis" "[" number "]" | "coord" "[" number "]" number
            | "Tensor" "[" dimensions "]" (atom | quoted)
            | "tensor" "[" atom "]" "{" [ term { "," term } ] "}"
            | "tensorAt" "[" atom "]" | "weights" quoted
            | "dequant" "[" atom "]" atom
dimensions  = number { "," number }
signed      = [ "-" ] number
quoted      = '"' { printable ASCII other than '"' } '"'
```

* The role is present only before a separate name. The marker words can
  still be identifiers. See [ordinary names](../test/s4/roles.tl).
  A marked declaration must end in an ordinary or twisted path after leading products.
  An unmarked declaration with that result is a law.
  See the [stored obligations](../test/s4/ledger.tl).
* A declaration ends at the next `def`, `monoid` or EOF. Newlines have no grammatical
  role. Types and values use the same term grammar.
* Application groups to the left. `f x y` means `(f x) y`. Arrows group to
  the right and bind more loosely. `F a -> B -> C` means `(F a) -> (B -> C)`.
* A lambda binds one annotated name and its body extends to the right.
  Nest lambdas for several arguments. Write `(fun (x : A) => x) y` to apply one.
* `(x : A) -> B` binds x in B. Parenthesize the whole product to use it
  as a domain, as in `((x : A) -> B x) -> A`.
* `Path A x y` and `PathP F x y` always have three operands. Parenthesize
  a compound operand as in `Path (F i) (p i) (s i)`. Write `refl` for
  reflexivity, `fun (i : I) => t` for a path and `p i` for evaluation.
* `transport F a` follows F from `i0` to `i1`. Composition is written
  `hcomp A {i = i0 & j = i1 => u, k = i1 => v} a`. Each test has a
  dimension on the left and an endpoint on the right. Compound operands
  need parentheses, as in `(meet i j) = i0`. The empty system is `{}`.
* Operators are domains. Write `(make Q step) x` or give the constructor
  a name before applying it. The observer in `quot (cell {tick}) by Sat N`
  includes N. Write `(quot (cell {tick}) by Sat) N` to parse an application
  of the quotient. These S1 syntax examples need concrete descriptions
  to pass checking.
* Numbers supply bounds, indices and numeric parameters. Write 0 or omit
  leading zeroes. A bare numeral in a value position is refused. An observer
  application is checked against one of the forms below.

The parser permits 128 nested groups, binder scopes, arrow codomains,
tubes, cubical arguments, field annotations and clause bodies along a branch. It processes
flat applications, rows, field lists, equations and declarations
iteratively.

## Cubical forms

The heads in `cubical` have special meaning only before `[`. Names such
as `forward` and `swap` remain available. Inside the brackets use full
terms. Outside use atoms, with parentheses around a compound argument.
For example, write `(forward [e]) x` and `transport (ua [e]) x`.

* `Tw [2]` accepts only 2. The ends are `left [i0]` and `right [i0]`.
  Both legs at `i1` give the middle. A `TwPath [A] x y` or `TwPathP [F] x y`
  accepts a lambda over `Tw [2]` or `twist [m] p q` with legs from x and y
  to m. Use `swap [s]` on a point or twisted path. In `transport F a` a
  twisted family runs from the left end through the middle to the right.
  Faces and `hcomp` tubes still use `I`.
* `equiv [A, B] f g s r c` has the two maps, their section and retraction
  paths, and the triangle in [the kernel guide](KERNEL.md#equivalences).
  `idEquiv [A]` supplies all five fields. `ua [e]` builds a universe
  path. `pathEquiv [p]` accepts an ordinary universe path or type line.
* `Glue [B] {i = i0 => e}` uses an equivalence into B on the face.
  Its introduction is `glue [B] {i = i0 => e : x} b`. Repeat the chart
  without x in `unglue [B] {i = i0 => e} v`. All three allow `{}`.
* `Trunc [P, h]` requires `h : isProp [P]`. The local identification
  `squash [P, h] x y` computes the path supplied by h.

See [the typed examples](../test/s11/univalence.tl), [grouping and
comments](../test/s11/group.tl) and [canonical text](../test/s11/group.fmt).

## Finite descriptions

A signature has 1 to 32 distinct labels. Separate items by commas and
omit the trailing comma. A cell has zero to four children, specified
by `arity` (default zero), and an optional finite parameter after `:`.
The optional `=>` list gives its image for each parameter in rank order,
or one image for an unparameterized cell. Supply at least one nullary
cell. The type of `make Q c` takes the parameter first, then one Q per
child and returns Q.

| Cell observer | Required images and bounds | Example |
| --- | --- | --- |
| Earlier `monoid` name | One image per letter. Rows are separated by commas and entries by spaces. Use a square table of order 1 to 32 with unit 0. | [Proper image](../test/s3/image.tl) |
| `Tags` | Omit images. Use consecutive ranks in label and parameter order with addition modulo the number of letters. | [Bool](../test/s3/boolean.tl), [sum](../test/s3/sum.tl) |
| `Cyclic n` | Explicit images in 0 through n-1. Require 1 <= n <= 32. | [Fin](../test/s3/finite.tl), [Z/n](../test/s3/modular.tl) |
| `Sat n` | Explicit images in 0 through n. Addition saturates at n, with 0 <= n <= 31. | [Bounded count](../test/s3/saturating.tl) |
| `Last n` | Omit images. Give a bare empty word and a unary cell with a finite alphabet parameter. All words of length at most n must fit in 32 states. | [Suffix](../test/s3/suffix.tl) |

A cell equation compares words in the labels. Put the zero-based
parameter rank after a parameterized label. A cocell equation identifies
two individual labels with the same query and answer types.
[Parameterized equations](../test/s3/parameter.tl) and
[aliased observations](../test/s3/stream.tl) show both forms.

A cocell uses `by Depth d`, with 1 <= d <= 8. Each test needs a finite
answer type or a query of the form `Index -> Answer`. Omit `arity` and
images. The independent tests, counting all index choices, must fit in
32 queries. Enumerated transcripts must fit in 256 classes. Depth-one
records with compact numeric answers compare by individual tests. See the
[cardinality rule](KERNEL.md#cocells-and-finite-tests).

| Operation | Type or result |
| --- | --- |
| `multiply Q` | Binary multiplication on a closed cell image |
| `context Q u v` | Unary action by a left and right monoid index preserving Q |
| `fold Q B {c => f, ...}` | Q to B, with one checked algebra branch per cell |
| `pack Q {c => a, ...}` | Depth-one Q with all fields supplied |
| `unfold Q S {c => out, ...} {c => next, ...}` | A state of S to a behaviour of Q |
| `observe Q {c, ...}` | A Q and required indices to the final answer type |

The types Q, B and S above are finite quotients. Clauses must cover the
signature exactly once. A test path can repeat a label. Use the
[record](../test/s3/record.tl), [table](../test/s3/table.tl) and
[query tree](../test/s3/query-tree.tl) examples for dependent and
indexed uses.

## Numeric forms

The words in the numeric grammar are contextual. A numeric form starts
with its name followed by `[`, or with `weights` followed by a quoted
token. They still work as [ordinary names and labels](../test/s5/open.tl).
The lexer takes a minus sign and its digits as one token. There is no
escape syntax in a quoted token. The empty token parses but cannot name
a tensor. The checker enforces the number of parameters and literal
restrictions, including rejecting an identifier in the divisor slot.

These forms occupy a domain slot. Parenthesize a form used as an operand
or as the head of an application. For example, see
[arithmetic](../test/s5/arithmetic.tl), [table](../test/s5/table.tl),
[shape](../test/s5/shape.tl) and [binding](../test/s5/floats.tl).

| Form | Judgment |
| --- | --- |
| `Fx [b, s]` | Signed b-bit numerator scaled by 2^-s. Require 2 ≤ b ≤ 16 and 0 ≤ s < b. |
| `fx [F] n` | Literal at fixed point type F. The signed numerator n must fit F. |
| `fxAdd [F]`, `fxSub [F]`, `fxMul [F]`, `fxMax [F]` | F → F → F |
| `fxNeg [F]`, `fxDiv [F] d` | F → F. The divisor d is an unscaled nonzero integer literal from -32768 to 32767. |
| `fxLt [F, B]`, `fxEq [F, B]` | F → F → B. Two distinct nullary cells of B supply false, then true. |
| `fxLookup [T] a h` | T → F → F for a depth-one table T with one indexed F answer. Origin a fits F and stride h is 1 through 32767, both in numerator units. |
| `fxLookupD [T] a h` | T → T → F → F. Supply a value table, a table of slopes at the same knots and the argument. Both tables have exactly type T. |
| `grad [X] f` | For a known f of type X → Y, returns X → Y → X. Both tensors have the same Fx layout. The second argument supplies the output sensitivities. |
| `Axis [n]`, `coord [n] i` | Index type for n positions, 1 through 1024, and a coordinate with 0 ≤ i < n. |
| `Tensor [d1, ..., dk] F` | Tensor of fixed point values with one to four positive dimensions, product at most 1024. |
| `tensor [V] {x, ...}` | Exactly one value of the element type per position of tensor V. The first axis varies fastest. |
| `tensorAt [V]` | V → Axis [d1] → ... → Axis [dk] → F. A wrong axis fails at the offending argument. |
| `Tensor [d1, ..., dk] "Q"` | Stored tensor. Q is F32, F16, BF16 or Q8_0. For Q8_0 the first dimension must be divisible by 32. |
| `weights "NAME"` | Check against an expected encoded tensor type and the bound model. |
| `dequant [F] w` | Infer an encoded tensor type for w and return a tensor of the same shape with element type F. |

Write 0 once. Neither leading zeroes nor negative zero are canonical
numerators. For `F` defined as `Fx [16, 8]`, the literal `fx [F] -384`
denotes -1.5. A table argument between sample points selects the preceding
sample. Arguments beyond the first or last sample select that endpoint.
See the [computation rules](KERNEL.md#numeric-presentations) and
[model reader](GGUF.md) for rounding, limits, and binding details.

Write `(grad [V] cost) point seed`. The checker infers the output tensor
type from the annotated function. Use a one-lane tensor for a scalar loss.
The [polynomial example](../test/s8/analytic.tl) returns four lanes in two
dimensions. The [table example](../test/s8/tables.tl) supplies derivatives
of both signs. See [the supported graph](KERNEL.md#reverse-mode-gradients)
for the treatment of clipping and repeated inputs. The new names remain
[ordinary identifiers](../test/s8/axes.tl) outside bracketed forms.

## Canonical text

`langc fmt FILE` writes source to stdout. `langc fmt --check FILE` compares
bytes and reports `FMT_DIFF` at the first difference. Both leave the file
untouched. The printer removes redundant grouping, keeps necessary
parentheses and uses one space between tokens except immediately inside
delimiters (including brackets) and before a comma. Each definition starts a new line. A comment
stays in token order and ends the line. Trailing spaces and tabs in comments
are trimmed. Empty programs without comments print zero bytes. Other output
ends with one LF. Output that would exceed the input limit is refused before
writing any source.

## Prelude and execution

Up to two consecutive `--prelude LIB`
options follow `--gguf MODEL` when present. For `check`, source `run`,
`compile`, `prove` and `verify`, read each LIB in order, append LF unless it is empty or
already ends in LF, and read FILE into the same buffer. The combined
input, including the separators, is bounded
by 1 MiB. Locations and counts are for that buffer. All names obey
ordinary declaration order and uniqueness. Format each source separately.

`langc [--gguf MODEL] [--prelude LIB] run FILE NAME [NAME ...]` emits
one [tiller-run-v1 line](RUN.md#source-executor). Observations are
requested by name after checking the whole source. Selection does not
change the program or the store.

`compile [--bundle|--control] FILE OUT NAME [NAME ...]` needs a base
model and selects closed observations by the same rules. The compiled
entry point has no free inputs. `run --artifact OUT` accepts neither
preludes nor a second selection. See [the format and refusals](GGUF.md#augmented-gguf).

`compile --lora WEIGHT FILE OUT A B` selects a pair of matrix-valued
definitions. WEIGHT is the full GGUF name of the base matrix. Choose
one output mode per invocation. See [adapter shapes](GGUF.md#lora-adapters).

`prove [--whir] FILE OUT NAME [NAME ...]` writes a fresh proof.
`verify [--whir] [--claim JSON] FILE PROOF NAME [NAME ...]` checks
the same source, model and ordered observations. Both use the same
global options as source `run`. Choose TPF1 by default or add
`--whir` immediately after both verbs for [TPW1](WHIR.md).
There is no format detection or fallback. Give `--claim` the exact
successful run line including its LF. Without that option `verify`
reconstructs the claim. See [receipts and trust](PROOF.md).

## Checks and refusals

`langc [--gguf MODEL] [--prelude LIB] check --json FILE` writes one `tiller-check-v1` line. The `parsed`
count includes complete definitions preceding a syntax error. A file with
only whitespace or comments succeeds. Typing starts after a complete
parse. The `typed` count records the successfully checked prefix and
`laws_discharged` counts its proofs of paths, including quantified proofs.
`tests_passed` counts the checked tests among these proofs. `circuit_rows`
counts [concrete rows](PROOF.md#trace-and-trust-boundary) before padding
across the whole checked source. It is zero on refusal or when no rows
are needed. [Store commands](STORE.md) use a separate JSON response.

Diagnostics use one-based lines and byte columns. A tab counts as one byte
and CRLF as one line break. AST spans use zero-based byte offsets with an
exclusive end. The JSON `def` field is the name when known and `null`
otherwise. File errors without a source position use line and column zero.

| Exit | Code | Meaning |
| --- | --- | --- |
| 0 | | Accepted, formatted or already canonical |
| 1 | `LEX_CHAR` | Unrecognized byte |
| 1 | `PARSE_EXPECT` | Missing or misplaced syntax |
| 1 | `PARSE_DEPTH` | Nesting exceeds 128 |
| 1 | `NAME_UNKNOWN`, `NAME_DUPLICATE`, `NAME_RESERVED` | Unknown name, repeated definition or rebinding a builtin |
| 1 | `CHECK_CYCLE`, `CHECK_FUEL` | Recursive reference or checking limit |
| 1 | `TYPE_LEVEL`, `TYPE_EXPECTED` | Invalid universe level or expected a type |
| 1 | `TYPE_MISMATCH`, `TYPE_APPLY` | Wrong type or invalid application |
| 1 | `TYPE_REFL`, `TYPE_FAMILY` | Missing path goal or invalid interval family |
| 1 | `OBLIGATION_TYPE` | Marked test, contract or proof lacks a path result |
| 1 | `PATH_BOUNDARY`, `PATH_FAMILY` | Wrong path endpoints or nonconstant family for reflexivity |
| 1 | `KAN_TYPE` | Kan, equivalence, Glue or local-proposition operation outside the universes |
| 1 | `FACE_DIM`, `FACE_ENDPOINT` | Invalid dimension expression or endpoint in a face |
| 1 | `COMP_BASE`, `COMP_OVERLAP` | Tube fails to match the base or another tube |
| 1 | `TW_SIZE`, `TW_GOAL`, `TW_SWAP` | Wrong interval size, missing twisted goal or invalid swap |
| 1 | `EQUIV_LEVEL`, `EQUIV_TYPE` | Different endpoint levels or missing equivalence data |
| 1 | `GLUE_TARGET`, `GLUE_OVERLAP` | Chart targets the wrong base or charts disagree on an intersection |
| 1 | `GLUE_BASE`, `GLUE_PART` | Wrong forward image or conflicting local elements |
| 1 | `STATIC_NUMBER`, `FINITE_BOUND` | Numeral in a term or a bound outside the finite fragment |
| 1 | `FINITE_TYPE`, `COCELL_TYPE` | Expected a finite quotient or missing test answer type |
| 1 | `MONOID_TABLE`, `MONOID_LAW` | Invalid table or failure of unit or associativity |
| 1 | `SIGNATURE`, `OBSERVATION` | Invalid labels, arities, observer or generator images |
| 1 | `QUOT_EQUATION`, `QUOT_OPERATION` | Invalid equation or operation on this carrier |
| 1 | `FOLD_RESPECT` | Branches give unresolved or conflicting class results |
| 1 | `COCELL_ANSWER`, `OBSERVE_DEPTH` | Inconsistent answers or transitions, or invalid test length |
| 1 | `FX_SCALE`, `FX_LITERAL`, `FX_TYPE`, `DIV_LITERAL` | Invalid layout, numerator, scalar type or divisor |
| 1 | `FX_TRUTH`, `FX_TABLE`, `FINITE_ENUM` | Invalid comparison result, table parameters or unavailable small enumeration |
| 1 | `GRAD_TYPE`, `GRAD_FUNCTION`, `GRAD_SCALE` | Invalid input tensor, wrong function domain or output, or different Fx layouts |
| 1 | `GRAD_BODY`, `GRAD_INDEX`, `GRAD_TABLE` | Unsupported open computation, variable projection or missing or nonconstant table pair |
| 1 | `LORA_MODEL`, `LORA_TARGET`, `LORA_PAIR`, `LORA_SHAPE` | Invalid base, matrix name, factor count or dimensions |
| 1 | `COORD_RANGE`, `TENSOR_SHAPE`, `TENSOR_SIZE`, `TENSOR_TYPE` | Invalid coordinate, dimensions, entry count or computational tensor |
| 1 | `STORAGE_TYPE`, `WEIGHT_TYPE`, `WEIGHT_NAME`, `MODEL_REQUIRED` | Missing encoding, expected type, usable name or model |
| 1 | `TENSOR_MISSING`, `WEIGHT_SHAPE`, `WEIGHT_ENCODING` | Name, shape or encoding mismatch at the bound tensor name |
| 1 | `GGUF_FORMAT`, `GGUF_NONFINITE`, `UNSUPPORTED_GGML_TYPE` | Invalid model structure, nonfinite tensor data or unsupported encoding |
| 1 | `RUN_COUNT` | Request from one through 64 observations |
| 1 | `RUN_NAME` | A requested name has no top-level binding |
| 1 | `RUN_OUTPUT` | The selected binding does not yield an observable scalar, tensor, axis or finite rank |
| 1 | `PROOF_LIMIT`, `PROOF_OUTPUT` | More than 262,144 rows or no circuit binding for an observable lane |
| 1 | `PROOF_CLAIM` | The supplied run line differs from the checked observations |
| 1 | `PROOF_STATEMENT` | The proof binds a different execution |
| 1 | `PROOF_TRACE`, `PROOF_INVALID` | Unsatisfied prover constraints or invalid proof encoding or verification |
| 2 | `PROOF_RANDOM` | Unable to read fresh prover coins from the operating system |
| 1 | `FMT_DIFF` | Valid source needs formatting |
| 2 | `IO`, `IO_SIZE`, `OOM` | File, size or allocation fault |

Invalid command usage also exits 2. Diagnostics go to stderr. A lexing or
parsing error takes precedence over type errors and `FMT_DIFF`. Neither
formatter mode prints partial source on a syntax error.
