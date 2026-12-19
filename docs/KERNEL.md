# The S2 kernel

The kernel checks judgments in the source order of one file. It has no
postulates, general recursion or quotient data. In particular `Prod`,
`Frame` and `pair` in the S1 syntax fixture have no definitions. S2 laws
can use a dependent function or a path as their domain. The data former,
including derived products, belongs to S3.

## Contexts and universes

Write `G |- t : A` when a term checks at a type in context G. A context
contains earlier checked definitions and local variables. Extending it
with `x : A` checks A in the old context and binds x only in the body.
Local variables may shadow other user names. Each global name is unique.
No reference can unfold the definition being checked or a later one.

* `U(0)` is spelled `Type`. Positive levels use `Type1` through `Type255`.
  The judgment is `U(n) : U(n+1)`, with exact levels and no cumulativity.
  The successor of the largest source level can occur internally.
* `I` is the sort of dimensions. It has no universe level. The checker
  distinguishes well-formed types outside the universes from types in a
  universe, called fibrant types here. There is no rule `I : Type`.
* Given `G |- A : U(m)` and `G, x : A |- B : U(n)`, the product
  `(x : A) -> B` has level `max(m,n)`. An arrow is a product with an
  unused binder. A product over I with fibrant codomain has the level of
  that codomain. A product into a type outside the universes, or over
  such a type other than I, is itself outside the universes.
* `fun (x : A) => t` checks against a product when the domains agree
  and t checks at its codomain under x. With no expected type, infer
  the product from the annotation and the inferred body type.
* Given `f : (x : A) -> B` and `a : A`, infer `f a : B[a/x]`.
  Lambda application computes by capture-avoiding substitution.

## Conversion

Checking evaluates open terms in an environment. A lambda or product
stores a semantic closure with a fresh variable and a body evaluated at
that variable. Applying the closure specializes the body, renaming under
binders and reducing any newly exposed application, endpoint or Kan
operation. A neutral is a computation waiting for more information, for
example `f x` for an unknown function f.

Conversion compares these values by normalization by evaluation. It
reads back both sides together. Products use one fresh variable in both
codomains. A lambda and the value being compared are applied at the same
fresh variable (eta). Neutrals compare their heads and arguments. An
open path application retains its boundary for later specialization.
A definition unfolds to its checked value. Comments, names of bound
variables and redundant parentheses never enter conversion.

## Dimensions and finite faces

`i0` and `i1` are the bottom and top of the free bounded distributive
lattice. `meet` and `join` have type `I -> I -> I`. There is no reversal.
Endpoints reduce eagerly. For equality of open expressions the checker
compares the positive disjunctive normal forms of their tests against
`i1`, up to absorption. An unknown dimension application is a rigid atom
during comparison.

A source face tests a lattice expression in dimension variables against
an endpoint. A test on an opaque map such as `(f i) = i1` is outside the
finite splitting fragment. The checker first reduces aliases and beta
redexes. Write compound operands in parentheses. When a previously
checked dimension variable specializes to an open application, its face
assumption also restricts equal occurrences of that application in the tube.

| Test | Split |
| --- | --- |
| `(meet i j) = i1` | both are `i1` |
| `(meet i j) = i0` | either is `i0` |
| `(join i j) = i1` | either is `i1` |
| `(join i j) = i0` | both are `i0` |

A conjunction combines assignments. Opposite assignments to the same
variable make the face empty. An empty assignment describes the whole
cube. A comma between walls takes the union of their faces. Neither end
of a generic i holds everywhere, even in the union of `i = i0` and
`i = i1`. For inclusion, each assignment of the smaller region must imply
some assignment of the larger one. Systems agree when each covers the
other and the corresponding tubes convert on those restrictions.

## Paths

For `F : I -> U(n)`, `x : F i0` and `y : F i1`, the type
`PathP F x y` is in `U(n)`. The family may also be a path in a universe.
`Path A x y` uses the constant family at A. Paths in a type outside the
universes (including `Path I i0 i1`) remain outside the universes.

* A dimension lambda checks at this goal when its body checks at
  `F i` for fresh i and specializes to x and y at the respective ends.
* `refl` needs a path goal, a definitionally constant family and
  convertible endpoints. It evaluates to the constant path. Agreement
  of just the two endpoint types does not show a family is constant.
* `p r` has type `F r`. The equations `p i0 = x` and `p i1 = y` hold
  even when p is neutral. Comparing paths at a generic dimension keeps
  distinct loops with the same endpoints distinct.

## Kan computations

Both operations require a type in a universe. A stuck operation stays
in the semantic value and computes again on substitution.

`transport F a` takes `a : F i0` to `F i1`. A constant family returns a.
For a product with fixed domain it transports pointwise in the codomain.
For paths in a fixed family with moving ends it composes with the two
endpoint lines. For example, given `u v : I -> A` and
`p : Path A (u i0) (v i0)`, the following sides convert.

```tl
transport (fun (i : I) => Path A (u i) (v i)) p
fun (j : I) => hcomp A {j = i0 => u, j = i1 => v} (p j)
```

`hcomp A {face => tube, ...} a` has type A. The base a checks at A.
For every consistent assignment of every face, specialize the context,
A and a. Check the tube at `I -> A` there and check that its value at
`i0` is the restricted base. On each nonempty intersection compare the
whole tubes at a fresh dimension. Even an impossible wall must have a
well-typed tube in the ambient context. Check all walls before reducing.

* An unconditional wall gives its value at `i1`.
* Empty systems and systems stationary at the base return the base.
* At a product, compose pointwise at a fresh argument. At a path,
  compose pointwise in the specified family and add the two constant
  endpoint walls.
* Other partial compositions and transports along opaque families
  (including products with varying domain) can stay neutral. No rule
  guesses a value from the endpoints. S2 does not implement Glue,
  primitive twisted paths, truncation or full univalence.

## Bounds and progress

The checker allows 200,000 units per definition and at most 384 active
checker and evaluator frames. Calls, allocation, substitution, conversion
and face expansion spend fuel. Exhaustion reports `CHECK_FUEL` at the
definition and discards that attempt. The file arena has a separate
allocation limit of 4096 blocks of 512 cells. Allocation failure is an
`OOM` fault. The parser's byte and nesting limits still apply.

A syntax failure prevents typing the file. Otherwise the first failing
definition leaves a checked prefix. Each completed definition counts
once in `typed`. It counts once in `laws_discharged` if its evaluated
declared type ends in a path after stripping leading products. A
path-valued type alias by itself, a path among the arguments or an
unchecked proof contributes no law. See [the fixtures](../test/s2).
