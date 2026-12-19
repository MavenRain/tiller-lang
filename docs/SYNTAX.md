# Tiller source syntax

The formatter works on a complete parse. The checker also resolves names
and checks definitions in source order. See [the kernel guide](KERNEL.md)
for the judgments and computation rules.

## An example

```tl
def id : (A : Type) -> A -> A := fun (A : Type) => fun (x : A) => x
def beta : (A : Type) -> (x : A) -> Path A (id A x) x := fun (A : Type) => fun (x : A) => refl
```

This checks two definitions and discharges one law. The following
preview of S3 data signatures is a formatting example.

```tl
-- A data signature, a dual signature and an observation law
def Parity : Type := quot (cell {even, odd}) by Toggle
def View : Type := quot (cocell {past : Parity, future : Parity}) by Depth One
def identity : View -> View := fun (v : View) => v
def stable : Path View (identity sample) sample := refl
```

Here `View` is the domain of the path. The two endpoints are the application
`identity sample` and the name `sample`. The names in this example are syntax
only. S2 refuses the quotient before checking the remaining definitions.

## Tokens

A name starts with an ASCII letter or underscore. The remaining bytes may
also include ASCII digits. Case matters. The reserved words are `def`,
`fun`, `Path`, `PathP`, `refl`, `transport`, `hcomp`, `quot`, `cell`, `cocell`
and `by`. A keyword must be a whole name, so `Pathway` is an ordinary name.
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
program     = { definition } EOF
definition  = "def" name ":" term ":=" term
term        = "fun" "(" name ":" term ")" "=>" term
            | "(" name ":" term ")" "->" term
            | domain [ "->" term ]
domain      = application | "Path" atom atom atom | "PathP" atom atom atom
            | "transport" atom atom | "hcomp" atom system atom | quotient
application = atom { atom }
atom        = name | "refl" | "(" term ")"
system      = "{" [ wall { "," wall } ] "}"
wall        = test { "&" test } "=>" term
test        = atom "=" atom
quotient    = "quot" "(" signature ")" "by" application
signature   = ( "cell" | "cocell" ) "{" [ field { "," field } ] "}"
field       = name [ ":" term ]
```

* A definition ends at the next `def` or EOF. Newlines have no grammatical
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
* Both signatures admit empty, bare and annotated fields. Keep fields in
  source order, without a trailing comma. The observer includes its
  arguments. In `quot (cell {tick}) by Sat N`, the observer is `Sat N`.
  Use `(quot (cell {tick}) by Sat) N` to apply the quotient instead.

The parser permits 128 nested groups, binder scopes, arrow codomains,
tubes and field annotations along a branch. Flat applications, wall lists,
field lists and sequences of definitions are iterative. The design sketches in
[DESIGN.md](DESIGN.md) also discuss later features such as literals.

## Canonical text

`langc fmt FILE` writes source to stdout. `langc fmt --check FILE` compares
bytes and reports `FMT_DIFF` at the first difference. Both leave the file
untouched. The printer removes redundant grouping, keeps necessary
parentheses and uses one space between tokens except immediately inside
delimiters and before a comma. Each definition starts a new line. A comment
stays in token order and ends the line. Trailing spaces and tabs in comments
are trimmed. Empty programs without comments print zero bytes. Other output
ends with one LF. Output that would exceed the input limit is refused before
writing any source.

## Checks and refusals

`langc check --json FILE` writes one `tiller-check-v1` line. The `parsed`
count includes complete definitions preceding a syntax error. A file with
only whitespace or comments succeeds. Typing starts after a complete
parse. The `typed` count records the successfully checked prefix and
`laws_discharged` counts its proofs of paths, including quantified proofs.
`tests_passed` and `circuit_rows` remain zero in S2.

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
| 1 | `PATH_BOUNDARY`, `PATH_FAMILY` | Wrong path endpoints or nonconstant family for reflexivity |
| 1 | `KAN_TYPE` | Kan operation outside the universes |
| 1 | `FACE_DIM`, `FACE_ENDPOINT` | Invalid dimension expression or endpoint in a face |
| 1 | `COMP_BASE`, `COMP_OVERLAP` | Tube fails to match the base or another tube |
| 1 | `QUOT_PENDING` | Quotient checking starts in S3 |
| 1 | `FMT_DIFF` | Valid source needs formatting |
| 2 | `IO`, `IO_SIZE`, `OOM` | File, size or allocation fault |

Invalid command usage also exits 2. Diagnostics go to stderr. A lexing or
parsing error takes precedence over type errors and `FMT_DIFF`. Neither
formatter mode prints partial source on a syntax error.
