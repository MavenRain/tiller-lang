# Tiller source syntax

S1 reads, parses and formats a complete file. A successful parse says how the
tokens group. The checker starts resolving and typing definitions in S2.

## An example

```tl
-- A data signature, a dual signature and an observation law
def Parity : Type := quot (cell {even, odd}) by Toggle
def View : Type := quot (cocell {past : Parity, future : Parity}) by Depth One
def identity : View -> View := fun (v : View) => v
def stable : Path View (identity sample) sample := refl
```

Here `View` is the domain of the path. The two endpoints are the application
`identity sample` and the name `sample`. The names in this example are syntax
only. In particular S1 supplies no built-in monoid or value for `sample`.

## Tokens

A name starts with an ASCII letter or underscore. The remaining bytes may
also include ASCII digits. Case matters. The reserved words are `def`,
`fun`, `Path`, `refl`, `quot`, `cell`, `cocell` and `by`. A keyword must be
a whole name, so `Pathway` is an ordinary name.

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
            | domain [ "->" term ]
domain      = application | "Path" atom atom atom | quotient
application = atom { atom }
atom        = name | "refl" | "(" term ")"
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
* `Path A x y` always has three operands. Parenthesize a compound operand,
  as in `Path (Frame v) (read x) (read y)`. Reflexivity is spelled `refl`.
* Both signatures admit empty, bare and annotated fields. Keep fields in
  source order, without a trailing comma. The observer includes its
  arguments. In `quot (cell {tick}) by Sat N`, the observer is `Sat N`.
  Use `(quot (cell {tick}) by Sat) N` to apply the quotient instead.

The parser permits 128 nested groups, lambda scopes, arrow codomains and
field annotations along a branch. Flat applications, field lists and
sequences of definitions are iterative. The design sketches in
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
only whitespace or comments succeeds. For a syntactically valid nonempty
program, the diagnostic points to the first `def`. All counters other than
`parsed` remain zero in S1, including `typed` and `laws_discharged`.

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
| 1 | `NOT_YET_TYPED` | Parsed definitions await S2 |
| 1 | `FMT_DIFF` | Valid source needs formatting |
| 2 | `IO`, `IO_SIZE`, `OOM` | File, size or allocation fault |

Invalid command usage also exits 2. Diagnostics go to stderr. A lexing or
parsing error takes precedence over `NOT_YET_TYPED` and `FMT_DIFF`. Neither
formatter mode prints partial source on a syntax error.
