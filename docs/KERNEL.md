# The Tiller kernel

The kernel checks declarations in source order without postulates or
general recursion. Pi, paths, dimensions, universes, equivalences,
Glue and local truncation belong to the kernel.
Cell and cocell quotients provide finite data. For example the
[Boolean fixture](../test/s3/boolean.tl) defines its own two-field
product. The original S1 fixture still leaves `Frame` undefined.

## Contexts and universes

Write `G |- t : A` when a term checks at a type in context G. A context
contains earlier checked definitions and local variables. Extending it
with `x : A` checks A in the old context and binds x only in the body.
Local variables may shadow other user names. Each global name is unique.
No reference can unfold the definition being checked or a later one.

* `U(0)` is spelled `Type`. Positive levels use `Type1` through `Type255`.
  The judgment is `U(n) : U(n+1)`, with exact levels and no cumulativity.
  The successor of the largest source level can occur internally.
* `I` and `Tw [2]` are dimension sorts without a universe level. The checker
  distinguishes well-formed types outside the universes from types in a
  universe, called fibrant types here. There is no rule `I : Type`.
* Given `G |- A : U(m)` and `G, x : A |- B : U(n)`, the product
  `(x : A) -> B` has level `max(m,n)`. An arrow is a product with an
  unused binder. A product over either interval with fibrant codomain has the level of
  that codomain. A product into a type outside the universes, or over
  such a type other than the two intervals, is itself outside the universes.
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

## Twisted paths

The primitive `Tw [2]` has two copies of the Dedekind interval. Both
arrows point towards the common middle.

| Point | Left leg | Right leg | Image under `swap` |
| --- | --- | --- | --- |
| L | `left [i0]` | | R |
| M | `left [i1]` | `right [i1]` | M |
| R | | `right [i0]` | L |

For a family F over this span, `TwPathP [F] x y` prescribes x at L
and y at R. `TwPath [A] x y` uses a constant family. A lambda over
`Tw [2]` must satisfy both ends. Alternatively, `twist [m] p q` checks
m at `F M`, p in the restriction of F to the left leg from x to m
and q in the restriction to the right leg from y to m. Application
computes along either leg. A neutral path still knows both endpoints.
`swap [p]` precomposes with the swap of points, including in the
dependent family. Two swaps cancel. There is no operation reversing I.

To compare maps on the span the kernel compares their restrictions at
a fresh dimension on each leg. When applying a pair to a rigid point
blocks reduction, it tests that point on both generic legs. Testing
only L, M and R would lose [a nonconstant interior](../test/s11/bad-leg.tl).
See [the primitive laws](../test/s11/twisted.tl), [neutral
applications](../test/s11/open-tw.tl) and [twisted Kan cases](../test/s11/tw-kan.tl).

A dimension or type computed at an unknown point can itself be needed
as an endpoint, face or function type. Try its value at the middle as
a candidate. Use that candidate only when it agrees on both generic
legs. Substitution retries this check before the enclosing elimination.
This works [after a further argument](../test/s11/tw-spine.tl) and
[under a type alias](../test/s11/tw-constant.tl), while preserving a
[nonconstant interior](../test/s11/tw-interior.tl).

## Equivalences

Given `A, B : U(n)`, `Equiv [A, B] : U(n)` checks half-adjoint data
at the same level. The following projections of `equiv [A, B] f g s r c`
are checked in order. Each field may depend on earlier ones.

| Projection | Required type |
| --- | --- |
| `forward` | `A -> B` |
| `inverse` | `B -> A` |
| `section` | `(x : A) -> Path A (g (f x)) x` |
| `retract` | `(y : B) -> Path B (f (g y)) y` |
| `coherence` | `(x : A) -> Path (Path B (f (g (f x))) (f x)) (r (f x)) (fun (i : I) => f (s x i))` |

`idEquiv [A]` uses identity maps and constant paths. Conversion compares
all five fields, including the actual triangle. An open projection
retains its witness. See [a nonconstant section](../test/s11/fiber.tl)
and [a false identification](../test/s11/bad-erase.tl). The
[triangle box](../test/s11/coherence.tl) holds the first four fields
fixed and varies only coherence. Even then, [two unrelated
triangles](../test/s11/bad-coherence.tl) need not agree.

## Glue and univalence

For `B : U(n)` each wall of `Glue [B] {face => e, ...}` supplies
`e : Equiv [A, B]` in the restricted context. A is determined locally.
The result is in `U(n)`. Check the entire chart on every intersection.
An impossible wall is checked in the ambient context and contributes
no compatibility equations. An empty cover gives B. An unconditional
chart gives its local A.

In `glue [B] {face => e : x, ...} b` check b at B, then x at the
corresponding A. Its forward image must convert to the restricted b.
Check the x values themselves on intersections. Two elements can have
the [same image and still disagree](../test/s11/bad-part.tl). On a
total face the result is x. `unglue [B] {face => e, ...} v` gives
the ambient value, computing the forward map on a total face and
returning b on a glued introduction. A neutral elimination remembers
the whole system for later substitutions. Eta checks the ambient
value and every local restriction.

For e from A to B, `ua [e] : Path U(n) A B` is the ordinary line
`i ↦ Glue [B] {i = i0 => e, i = i1 => idEquiv [B]}`. Transport
computes the forward map. In the reverse direction it computes the
inverse. Even the identity instance has explicit charts in the
interior, so equal ends alone cannot justify `refl` in this family.

`pathEquiv [p]` takes an ordinary universe path or type line. Its maps
are the two directional transports. The dependent fields come from
transporting the identity in `Equiv [p i0, p i]`. A constant line
computes to identity. Decoding `ua [e]` recovers e after comparing
the entire generic fiber with the encoding. The other composite is
connected to p by an actual square of Glue types. At j = 0 the chart
uses the remaining segment `k ↦ p (join i k)`. At j = 1 the two end
charts give the encoding. See [both inverse laws](../test/s11/univalence.tl)
and [a transported layout and reader](../examples/layout.tl).

## Local truncation

`isProp [P]` expands to `(x : P) -> (y : P) -> Path P x y` for a
fibrant P. `Trunc [P, h]` checks the declaration `h : isProp [P]`.
Such a P is already truncated at every level from -1 upwards, so the
judgment reduces to P without a new data representation or a level
parameter. `squash [P, h] x y` computes `h x y`. Proof irrelevance
is a supplied path, local to that proposition. Conversion still
distinguishes arbitrary proofs, values and equivalence witnesses.
See [the laws](../test/s11/local.tl) and [the rejected declaration
for Bool](../test/s11/bad-trunc.tl).

## Kan computations

Both operations require a type in a universe. A stuck operation stays
in the semantic value and computes again on substitution.

`transport F a` takes `a : F i0` to `F i1`. A constant family returns a.
For a product with fixed domain it transports pointwise in the codomain.
For a moving domain, fill the argument from the target back to the
source, then move the result along the codomain instantiated at this
argument line. For a twisted F, transport up the left leg and back down
the right. The internal direction chooses which box lid to fill. Initial
segments use `meet` going forward and `join` going back. Remaining
segments use the other connection. The surface lattice stays Dedekind.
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
* Moving a path uses composition in its actual moving family. Move the
  base and each tube along its remaining segment into the destination
  fiber, then compose there. Twisted paths use one such box per leg,
  prescribing only the outer end. Their two inner ends compute to the
  same middle.
* Fill equivalences in field order. Each later field uses the filled
  lines of its predecessors. Retain a checked box or line on a delayed
  higher projection. Substitution retries the head before the eliminator.
  Conversion can compare identical projections directly, or compute a
  field by filling its prefix. A neutral universe line that may still
  become `ua` retains its higher fields until specialization. See the
  [projection law](../test/s11/project.tl) and [all five fields under
  substitution](../test/s11/derived.tl).
* In a universe, compose by gluing the opposite transport of each
  tube to the base. Remember the generating lines so restriction can
  recognize a newly stationary system. Explicit charts have no such
  rule. See [specialization](../test/s11/specialize.tl).
* For homogeneous composition in Glue, fill on each chart first, then
  compose the ambient box with the forward images of those fillers and
  the unglued tubes. Glue the resulting partial elements to the lid.
* During transport, keep the chart faces independent of the travel
  dimension. If an opaque dimension application prevents deciding this,
  keep the coercion neutral. For a new target face over b start at
  `g b` with `r b` witnessing the forward image. On intersections move
  to the prescribed x by `s x`. The triangle aligns `r (f x)` with the
  image of this section. The remaining segment of the section shortens
  that path to a constant at x. Composing the image witnesses backwards
  corrects the ambient lid on the target faces. A total target only
  needs the element. See [overlapping charts](../test/s11/kan.tl) and
  [composition through two maps](../test/s11/compose.tl).

## Finite data

The only data former is `quot`, including the compact numeric
presentations below. All its parameters,
answers and query domains must normalize to known finite quotients.
The signature may refer to earlier quotients, including aliases.
The type itself inhabits `Type`. An unknown type variable has no
enumeration. Neither a universe nor a function space supplies one.
A cocell query `at : A -> B` uses the arrow to bind an index of type A.

### Cell histories and contexts

A table with n rows presents a monoid on 0 through n-1. Check its
dimensions and every entry before checking that 0 is a two-sided unit
and that all triples associate. A declaration adds a name to the
checking environment. Its table is compile-time information.

Each cell label c has a finite parameter A (or no parameter), an arity r
and an image h(c,a) for every parameter class. Traverse children in order
and append the parent letter. For children of images x1 through xr the
constructor has image

```text
x1 * ... * xr * h(c,a)
```

This is the word homomorphism from postorder histories to M, including
the empty product 0. Equations in the signature assert equality of
words, independently of tree shape. A parameter index denotes a class
in the enumeration of A. Check every equation in all contexts.

In `Tw(M)` an arrow `(u,x,v)` goes from `x` to `u*x*v`. Identity legs
are `(0,0)`. Following it with legs `(a,b)` gives `(a*u,v*b)`. Define
`x ~ y` by equality of the two targets for every `u,v` in M, including
elements outside the image. Equal images give equal targets by
multiplication. The identity context distinguishes any two different
images. Thus ranking by image implements exactly this relation.
Replacing a child by an equivalent child preserves the constructor
image, since the other children and the letter give a left and a right
context.

Start with no classes. First visit the empty tuple of each nullary
label. Later rounds visit tuples of reachable children containing at
least one class discovered in the preceding round. Visit labels in
declaration order, parameters in class order and tuples with the first
child varying fastest. Assign the next rank to each new image. Stop
after a round adds nothing. By induction on height, every finite tree
has a rank and each rank has a witness. Each combination of label,
parameter and children is checked once. The [fold example](../test/s3/frontier.tl)
has 32 parameter values and 32 possible child classes.
The carrier has at most `|M|` elements. It need not contain the unit or
be closed under multiplication.

* `make Q c` takes the parameter, if present, then r children of Q
  and returns Q. It computes by the product above.
* `multiply Q` has type `Q -> Q -> Q` when the product stays in the
  image on every pair. `context Q u v` has type `Q -> Q` when that
  action preserves the image. Both conditions are checked before use.
* `fold Q B {c => f, ...}` has type `Q -> B`. Each branch takes the
  parameter followed by r results in B and returns B. The checker
  replays the enumeration. Apply the branch to the parameter and the
  previously computed child results. Require a concrete B class and
  the same result for every way of reaching a given Q class, including
  in the final round. This finite check proves descent even for
  identifications absent from the written equations. An algebra with
  unresolved outputs is outside this fragment. On a class the fold
  looks up its verified result. On an open constructor it applies the
  branch to the parameter and recursively folded children.

The [proper image](../test/s3/image.tl) reaches 0 and 2 modulo four.
The two legs 1 and 1 preserve it together. Using just one of them
[would leave the carrier](../test/s3/open-image.tl).
[Last 2](../test/s3/suffix.tl) separates prepending from appending.

### Cocells and finite tests

A cocell describes a behaviour. A scalar label contributes one test.
An indexed label contributes one test per index class. Equations between
labels require identical query and answer types and identify the entire
test, including its continuation. The first label in a class supplies
its position. A transcript at depth zero is empty. At depth d+1 each
independent test t gives an answer in its finite quotient B(t) and a
transcript at depth d. Consequently

```text
card(0)   = 1
card(d+1) = product over t of (|B(t)| * card(d))
```

The checker tests this bound before expanding the tree. Rank transcripts
in mixed radix, varying the first test fastest. Within a test, vary the
answer before the continuation. Answer ranks are finite observations.
Two behaviours agree precisely when all answers on all paths up to the
specified depth agree. Continuing past that depth has no effect.

* `pack Q {c => a, ...}` constructs a depth-one record. Each field is
  an answer or a function from its index to an answer. Check the fields
  against the signature and require convertible handlers for aliases.
  A table is a single indexed field. Compare completed tables by their
  finite graphs.
* `unfold Q S {c => out, ...} {c => next, ...}` has type `S -> Q`
  for a finite state type S. The handlers take the state, then any
  query index, and return an answer and a new S respectively. Equal
  labels require equal handlers. Evaluate all states and queries,
  requiring concrete classes even for the final transition. Build
  transcripts from depth zero upwards, using the previous table for
  continuations. There is no unbounded unfolding.
* `observe Q {c1, ..., ck}` takes a Q followed by each required index
  in path order. Its result type is the answer of ck. Require
  1 <= k <= depth. At each nonfinal step read the continuation for
  that query. At the last step return the answer. Projection from an
  open pack or unfold can use its checked handlers directly.

Compare [one step](../test/s3/bisimulation.tl) with
[two steps](../test/s3/bisimulation-limit.tl). The same machines agree
at depth one and disagree at depth two. The [depth-eight example](../test/s3/deep.tl)
checks both ends of a transcript at the 256-class limit.

### Conversion and the twisted interval

Compare finite descriptions structurally, including labels, parameter
and answer types, arities, observation tables, generator images and
identifications of tests. Proven history equations add no extra
distinctions. Equal cardinalities alone never identify two types.

A suspended operation keeps all operands, including handler closures.
Substitution specializes them and retries the computation. Conversion
first compares the operations and their arguments. If necessary it
selects a rigid data operand of known finite type and compares both
sides at every class. This includes a whole neutral application used
as an index. When comparing a pack with a rigid table, the pack gives
its type. Split the [whole table](../test/s3/table-eta.tl) even if it
occurs only under an index binder. The split never enters a binder or
enumerates a function, path or dimension. Every specialization uses the same fuel
and recursion accounting as ordinary conversion. See the
[dependent cyclic law](../test/s3/context-laws.tl) and
[open table lookup](../test/s3/query-equality.tl).

[Tw(2)](../test/s3/tw2.tl) uses the ordered category 0 <= 1. Its objects
are the intervals [0,0], [0,1], [1,1]. Its maps are inclusions, giving
three identities and one arrow from each end to the middle. Composition
is totalized by a zero for noncomposable pairs and a global unit for
the table. Only the zero and the five arrows occur in the quotient.
The guest checks both unit laws and associativity. The independent
[C oracle](../test/finite.c) derives the arrows from interval inclusion
and checks every pair. The [defined canonicity cases](../test/s11/category.tl)
use that file as a prelude. They preceded the [primitive](#twisted-paths)
and remain independent of it. These are executable checks of the
design default in DECIDE-2. K1 remains open as a question about a
general model and a metatheoretic canonicity proof.

## Numeric presentations

S5 uses compact presentations of the same two finite quotients. No
machine float, unbounded integer or unrestricted array type enters a
judgment. See the [source forms](SYNTAX.md#numeric-forms).

* The carrier for `Fx [b, s]` is the cyclic observation of the empty
  word and a successor letter modulo 2^b. The identity context separates
  the residues. Choose the signed representative in
  [-2^(b-1), 2^(b-1)-1]. The layout includes both b and s, even when two
  layouts have equal cardinality. A value denotes its numerator times 2^-s.
* `Axis [d]` is a cyclic observation of order d with representatives
  0 through d-1. Its constructors check bounds. Coordinates of
  different dimensions have distinct types.
* A tensor is the graph of nested depth-one cocells, with one query for
  each coordinate on an axis. For dimensions d0 through dk, the address
  of i0 through ik is i0 + d0*(i1 + d1*(... + d(k-1)*ik)). Positive
  dimensions, the checked product and the coordinate types imply a
  position strictly below the element count. Every literal supplies
  exactly that many Fx answers. Compare the shape and element type
  before comparing the answers in order.
* Encoded tensors observe the validated storage bytes. For Q8_0 a block
  includes its shared scale. Compare shape, encoding and exact bytes.
  Distinct representations such as the two floating zeroes can have the
  same decoded value. [Dequantization](GGUF.md) is a total map into an
  Fx tensor of the same shape.

These presentations inhabit the kernel's finite judgment. Their compact
constructors and eliminators implement the specific observations above.
The S3 monoid tables and transcript ranks keep their original bounds.
A depth-one record with an unranked answer keeps checked handlers and
compares each independent test at every index, including when comparing
a reconstruction with a rigid table. See [table eta](../test/s5/compact-eta.tl)
and its [counterexample](../test/s5/false-eta.tl). The checker never treats
an unavailable enumeration as an empty carrier. It refuses unranked
generator inputs, query indices and unfolding states. A cell fold can
retain a concrete Fx or stored answer for each reachable class. All
representatives still have to agree.

### Scaling and arithmetic

A numerator n is stored as n modulo the Goldilocks prime
p = 2^64 - 2^32 + 1. The scale is static. For field interpretation,
multiply the residue by the inverse of 2^s. A signed lift is unique in
the supported range. The largest magnitude of an unscaled product is
2^30, well below p/2 and within a signed 32-bit host integer.

Let C clamp to the declared numerator range and R round to the nearest
integer with ties to even. On magnitudes, divide to obtain quotient q
and remainder r. Increment q when r exceeds the distance to the next
integer, or when those distances are equal and q is odd. Restore the sign,
then clamp. This handles negative ties and negation of the minimum.

| Operation | Numerator result |
| --- | --- |
| Addition and subtraction | C(x + y) and C(x - y) |
| Negation | C(-x) |
| Multiplication | C(R(x*y / 2^s)) |
| Division by a nonzero integer literal d | C(R(x / d)) |
| Maximum | Greater signed numerator |
| Less than and equality | Rank 1 if true, rank 0 otherwise, in the supplied two-cell quotient |

There are no implicit conversions between layouts. The checker rejects
out-of-range literals before evaluation. A variable, a computed term
or a named constant cannot supply d. The [arithmetic](../test/s5/arithmetic.tl),
[rounding](../test/s5/rounding.tl) and [comparison](../test/s5/compare.tl)
laws use precise record observations. The [C oracle](../test/fx.c)
independently checks the field embedding and rounding against numerical
references at all 135 layouts.

### Tables and open evaluation

For an indexed depth-one cocell T with m possible indices and Fx answers,
`fxLookup [T] a h` selects rank
`min(m - 1, floor(max(0, x - a) / h))` from the signed numerator x.
The strictly positive literal stride makes this total. The result is
the ordinary observation at that index, even for an open table.

Open operations retain their layout, literal parameters and operands.
Application specializes those operands and retries the computation.
Cases on a finite axis still use the shared fuel and depth budgets.
No case split enumerates an unranked scalar, record or tensor. Syntactic
diagonal reductions include x minus itself, strict comparison of x with
itself, self-equality and maximum of equal arguments. S6 adds two
reductions used in the [prelude](../prelude/llama.tl).

* Multiplication by a known zero gives zero at the operand layout, even
  when the other factor is an unknown gain. The exact product is zero,
  which survives both rounding and saturation. See [both orders](../test/s6/zero.tl).
* A strict comparison of two [matching suspended computations](../test/s6/open.tl)
  gives the false class. This uses the same operation comparison as
  conversion, including literal parameters, operand layouts and all
  arguments. [Different coordinates](../test/s6/unequal.tl) still fail.
  Other open laws may remain undecided and fail conversion.

S7 reduces x + 0, 0 + x and x - 0 to x on a known scalar zero.
The layout check precedes evaluation. The other operand is already
in range, so no rounding or clipping can change any specialization.
The [open lane law](../test/s7/open.tl) uses all three forms. Together
with zero multiplication these reductions discharge [zero control](../test/s7/zero.tl)
at both layer choices without enumerating activation vectors.

### Sharing a numeric computation

Open operations can contain many references to a single operand. For
example, each RMS gain uses the same reciprocal square root, and a
Newton step uses its previous estimate three times. During one closure
substitution, the evaluator can reuse the value already computed for the
same numeric node in the same environment. Specialization is a function
of these two inputs.

Each closure application takes a fresh 64-bit serial. Extending the
environment to rename a binder also takes a fresh serial. The counter
belongs to the file kernel, including across definitions. The source
and per-definition fuel caps bound the number of applications well
below 2^64. The memo on a node holds at most the last serial and result.
It never retains a stack address. A face or finite case split has no
serial and never uses this cache. The existing stamp shortcut still
drops substitutions for variables newer than the term.

A hit spends entry fuel and checks depth like every other visit. A miss
also pays for evaluating the arguments and allocating the result. The
memo itself is arena storage. The [sharing laws](../test/s6/shared.tl)
apply the same expression in different scopes with opposite inputs.
This scratch state has no store encoding.

Conversion of shared numeric expressions also revisits pairs of
suspended nodes. After a successful structural comparison, a numeric
node can remember the exact other node in the same arena. The
comparison checks operations, literal parameters, layouts and operands
before recording success. The two immutable expressions keep their
identities until the arena is released. Specialization produces a new
expression when operands change. A hit still enters conversion and
spends fuel. Pending or failed comparisons never count as equality.
The [negative case](../test/s7/distinct.tl) changes the right operand
after a successful comparison with the same left operand.

For conversion between a tensor literal and an opaque tensor at the
same type, project the opaque tensor at every coordinate and compare
the corresponding lanes. This gives eta for open tensor layouts,
including rigid applications. Each comparison spends ordinary fuel.
The [positive case](../test/s11/tensor-eta.tl) exercises first-axis-fastest
multi-axis layout, and the [negative case](../test/s11/tensor-order.tl)
rejects a mismatched repeated coordinate.

## Reverse-mode gradients

For a checked function f from X to Y, `grad [X] f` has type
`X -> Y -> X`. Both X and Y are computational tensors with the same
signed Fx layout. At x and sensitivity s it computes a vector-Jacobian
product, conventionally written J(x)^T s. Use Y itself for s, including
every axis and the scale. For a scalar objective use a one-lane tensor
and, when representable, seed it with the numerator 2^scale. An all-zero
seed gives zero. See the [analytic laws](../test/s8/analytic.tl).

### Accepted computations

The [transformation](../src/grad.c) applies the function to a fresh
tensor variable during checking. It works on the resulting open values.
Beta reduction, projection, closed model reads and other closed
computations have already run. The result must be the input itself or
an explicit tensor of scalar expressions. The leaves are known scalars
or projections of that input at known coordinates. Arithmetic admits
addition, subtraction, multiplication, negation, maximum and division by
an integer literal. A lookup on a varying argument needs two constant
tables. This includes functions written using ordinary helpers, such as
the [training prelude](../prelude/train.tl).

A neutral function or another residual operation outside this list fails
with `GRAD_BODY`. A dynamic gather fails with `GRAD_INDEX`. A plain
`fxLookup` still depending on the input, or a pair whose entries do not
all normalize to scalars, fails with `GRAD_TABLE`. Fully reduced constants
need no derivative rule. A free scalar coefficient must be supplied
before transformation or made a lane of the input. There is no general
higher-order differentiation rule. Shape mistakes at a call, including
a [flattened seed](../test/s8/seed.tl), use ordinary argument typing.

### Local rules

These are prescribed sensitivities of the fixed-point program. The
finite input set has no intrinsic real derivative. Pass through the
rounding step with multiplier one. If the **rounded** forward numerator
would exceed either bound before clamping, suppress the contribution
from that operation. Exact endpoints remain active. Apply this test
before distributing the incoming sensitivity g. Products, divisions,
negations and sums in the reverse pass use the ordinary layout, rounding
and saturation again.

| Forward expression | Contributions to the operands in order |
| --- | --- |
| x + y | g, g |
| x - y | g, -g. Identical operands cancel before negation. |
| -x | -g |
| x times y | g times y, g times x |
| x divided by d | g divided by the same signed nonzero literal d |
| max(x,y) | g to the greater input, zero to the other. The left wins a tie. |
| `fxLookupD` | g times the supplied slope for the argument. The tables are fixed. |

The value table uses the same lower-knot and clamp rules as
`fxLookup`. At an argument between the first and last knots, inclusive,
use that same index in the slope table. Outside this closed interval
the slope is zero, even just above the final sample. For a single knot
only equality selects its slope. Slopes are Fx values per real input
unit. They are supplied by the program. The kernel checks their type
and constancy. The [training reference](../test/reference.c) independently
computes the logistic samples and derivatives.

### Order and sharing

Walk output lanes in first-axis-fastest order. Visit operands left to
right, entering each arithmetic node after its children. Repeated reads
of one input coordinate share a lane. Intern identical computations
with the same static parameters and operands, including both tables.
Visit and comparison caches use exact identity or checked equality.
[Different slopes](../test/s8/distinct.tl) remain distinguishable.

Order only the nodes reachable after reduction. In particular, an
[earlier cancelled occurrence](../test/s8/order.tl) cannot move a later
live use forward. Accumulate seeds in output order, then visit the live
nodes in reverse postorder, emitting the left contribution first. An accumulation is a
saturating Fx sum. The node propagates its total once. This matters for
[ties during division](../test/s8/edges.tl), [self-subtraction](../test/s8/cancel.tl)
and [repeated output coordinates](../test/s8/axes.tl). Unused inputs
receive zero. The returned closure contains ordinary projections, sums
and local sensitivity operations. Each specialization supplies the primal
operands and the incoming sensitivity again. No runtime tape, floating
computation or stored checking verdict is required for replay.

The temporary graph and closures use the file arena. Construction,
comparison, traversal and specialization spend the same bounded fuel as
the rest of the kernel. There is no separate evaluator for training.
See the [independent error checks](RUN.md#training-measurements).

## Bounds and progress

The checker allows 200,000 units per definition and at most 384 active
checker and evaluator frames. Calls, allocation, substitution, conversion
and face expansion spend fuel. Exhaustion reports `CHECK_FUEL` at the
definition and discards that attempt. The file arena has a separate
allocation limit of 4096 blocks of 512 cells. Allocation failure is an
`OOM` fault. The parser's byte and nesting limits still apply.

S3 bounds a monoid and a signature at 32 elements and 32 labels
respectively. Cell arity is at most four. Depth is 1 through 8, with
at most 32 independent queries and 256 transcript classes. Zero is a
valid saturation cap or suffix length. Cyclic order must be positive.
Generated tables must meet the same size limit as explicit ones.
A finite construction can still exhaust the per-declaration fuel.

S5 admits widths 2 through 16 and fractional bits 0 through b-1.
A tensor has 1 through 4 axes and at most 1024 elements. A rankable
axis can support ordinary enumeration as a parameter or state up to
256 classes, subject to the other signature bounds. Each compact
record still has at most 32 independent tests. Its depth is one.
The numeric rules use the same arena, fuel and depth limits. S6 retains
all these limits. Up to two preludes and input are one file for this
purpose. The largest model tensor in the [forward pass](RUN.md) has
32 lanes. The 64 ordered pairs fit in one [checked program](../test/s6/pairs.tl).
The C executor only reads concrete checked values and performs no
additional substitution after checking. The output limit is 64 named
observations.

S7 keeps these bounds for control and generation. A completion has
8 times 8 times 3 = 192 classes, covering two pieces and a length.
[Artifact execution](GGUF.md#augmented-gguf) checks the dependency
closure from source in a fresh kernel with the verified base snapshot.
It accepts no serialized proof verdict. Regenerating and comparing
the full encoding checks the entry hashes, layouts and derived tensors
against these values before returning any observations.

A syntax failure prevents typing the file. Otherwise the first failing
definition leaves a checked prefix. Each completed definition counts
once in `typed`. It counts once in `laws_discharged` if its evaluated
declared type ends in a path after stripping leading products. A monoid
declaration contributes one checked declaration and no law. A path-valued
type alias by itself, a path among the arguments or an unchecked proof
contributes no law. See the [kernel](../test/s2) and [data](../test/s3)
fixtures.

## Execution rows

The checker observes numeric reduction for the S9 and S10 proof formats.
A reduced value can carry a transient wire number. Conversion, substitution, representations
of finite classes and the store ignore this number. A concrete operation
can disappear from the normal form and still have a row. For example,
[the model law](../test/s9/model.tl) decodes eight lanes and computes a
product, a sum, a quotient and a comparison. The checker counts all
twelve rows even though each selected result has reduced to a point.

On a successful standalone check the counter covers the whole input
including libraries and obligations. Only the proof commands retain
the row data. Tensor lanes share their existing wires through projection.
Specialized table choices and finite eliminations constrain the selected
index when it depends on earlier arithmetic. Pullbacks emit rows in the
same live order as ordinary checked reduction. Raw storage values, open
functions, record types and paths cannot be selected as proof outputs.
Project a closed observable first.

See [the trace and AIR](PROOF.md#trace-and-trust-boundary) for the
integer bounds, padding, LogUp connections and public compiler
assumptions. Language proofs still use the ordinary path judgment.
TPF1 and [TPW1](WHIR.md) describe executions. Neither receipt can
introduce a path or bypass an obligation. Both verifiers receive the
same public wiring, constants and output pins after the compiler clears
computed operands and results. TPW1 proves the opening and folding
checks of the inner verifier with a fixed-size WHIR argument. The
public verifier still checks the AIR identity and reconstructs the
schedule. No new kernel rule, type, reduction or canonical byte is
required. The proof row cap leaves ordinary checking and replay intact.

S11 adds no gate kind. Coercions across equivalences run their checked
maps. An observation that only changes order retains the original wires.
Ordinary numeric work still produces rows. The [C oracle](../test/cubical.c)
checks three Tw points and all 720 permutations of the six distinct
entries in the layout example. See [the trust boundary](PROOF.md#trace-and-trust-boundary).

## Checked store reuse

A declaration with an ordinary or twisted path result can carry a test, contract or proof
marker. Apply the same kernel judgment and inspect the evaluated result
under all leading products, including through type aliases. A marked
declaration with any other result fails at its annotation. A successful
test also increments `tests_passed`. All four roles count once in
`laws_discharged` for the standalone checker.

The [store](STORE.md) keys each verdict by checked content and its
interface by the exact resolved type. In particular, changing a value
mentioned in a dependent type changes that type's hash. An accepted
batch interns identical signatures in one semantic arena. On reopening
the store, a cached name or product signature can be reconstructed from
the environment without deriving its universe level again. More general
signatures use ordinary evaluation on the first use. An unchanged monoid
table still goes through bounded decoding. Its saved validation permits
omitting the cubic associativity check.

The checker records a stronger verdict when the entire body consists of
references and applications of nondependent functions. In a reference,
the type is the referenced declaration's type. In a nondependent
application, the previous domain check and the result type depend only
on the two input types. Induction on such a body permits evaluating its
new value directly when its own declared type and every input type
retain their exact hashes. This rule requires an unchanged body template
and cached verdicts. A missing verdict forces checking.

A dependent application can change its result type when its argument
changes value. Paths also depend on their endpoints, and folds require
the new algebra to respect the quotient. These cases need more than
unchanged input signatures. The checker rechecks all affected obligations
and all bodies outside the relinking rule. It evaluates required saved
ancestors, including any finite constructions, to obtain the values used
in conversion. Unrelated declarations stay out of the kernel batch.
