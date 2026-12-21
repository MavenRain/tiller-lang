# Tiller store

Tiller saves a checked codebase in one SQLite file. The default is
`tiller.db` in the working directory. Use `--db PATH` before a store verb
to select another file. Only `add` creates a database. No daemon is needed.
The [vendored amalgamation](../vendor/README.md) builds under TinyCC.

## Try a checked update

Start in the repository with a fresh database and an unused export directory.

```text
build/langc --db build/demo.db add test/s4/ledger.tl
build/langc --db build/demo.db query callers choice
build/langc --db build/demo.db affected test/s4/same.tl
build/langc --db build/demo.db update test/s4/same.tl
build/langc --db build/demo.db update test/s4/fail.tl
build/langc --db build/demo.db query history choice
build/langc --db build/demo.db rename choice selected
build/langc --db build/demo.db export build/view
build/langc check --json build/view/tiller.tl
```

The first update changes how a flag is computed and preserves its value.
The [fixture](../test/s4/ledger.tl) exercises a test over a two-field
snapshot, a quantified contract, a proof in an actual family and a law
whose type goes through an alias. All four run. The second update would
make the flag nonneutral. It fails with `PATH_BOUNDARY` in `neutral`.
History still contains just the initial identity and the successful update.
The exported file uses `selected` throughout.

A plain `check --json FILE` always checks the file on its own. A fragment
such as [same.tl](../test/s4/same.tl) intentionally has a standalone
`NAME_UNKNOWN` expectation. A store operation also sees saved definitions.

## Commands

| After `langc [--db PATH]` | Effect |
| --- | --- |
| `add FILE` | Resolve and check fresh names in order. Refuse a name collision. |
| `update FILE` | Check replacements and additions together, retaining omitted definitions. |
| `affected FILE` or `query affected FILE` | Perform the same checks using a read-only snapshot. Return proposed identities and counts. |
| `rename OLD NEW` | Require a fresh identifier and change one row of `names`. |
| `export DIR` | Write canonical `tiller.tl` in dependency order and `model.gguf` for live weight bindings. Refuse to overwrite existing paths. |
| `query FORM ARG` | Return the result array for a read-only query. |

A valid invocation emits one `tiller-store-v1` JSON line. Check `ok` and
the exit status. Status 0 means success, 1 a refusal, and 2 a usage, file,
resource or database fault. An invalid command shape prints usage on stderr.
For a refusal, inspect the first element of `diagnostics`. It has `code`,
`def.name`, `def.hash`, `line`, `col`, `message` and `hint`. An unavailable
name or identity is null. A checking failure identifies the proposed
definition. For a stored caller, line and column locate its declaration in
the proposed export. For an input error, they refer to the original file.
A fault without a source location uses zeroes.

### Queries

| Form and argument | Results |
| --- | --- |
| `name NAME` | Current binding with its hash, kind, type hash and rendered signature |
| `hash HASH` | Canonical bytes and current names for a complete lowercase SHA3-256 identity, including an unnamed result for an old version |
| `refs NAME` | Direct live dependencies, one result per binding |
| `refs HASH` | Direct immutable edges for this version, with any current aliases of each target |
| `callers NAME` | Direct live users of the binding |
| `type NAME` | The declared signature with current names and its type hash |
| `dependents NAME` | All transitive live callers, excluding the binding itself |
| `find-by-signature TYPE` | Bindings with the resolved type hash of the given type expression or 64-digit type hash |
| `history NAME` | The binding's revisions in increasing order, across renames |

The two `refs` rows are the same query form. A live name takes precedence
if its spelling also looks like a digest. This also applies to a type
name in `find-by-signature`. Pass the entire type expression
as one argument. Signature matching uses structural identity. Conversion
during type checking can equate additional signatures, for example an
alias and its unfolding.

## Model snapshots

The [reader](GGUF.md) validates a supplied `--gguf FILE` before using
its contents. Place this flag before `--db`. A database with live weight
bindings stores one complete model snapshot, up to 16 MiB. Retain the
database as carefully as the model itself. Standalone `check` never
consults the database. Try this with a fresh store and export directory
after `make check`.

```text
build/langc --gguf build/tiny.gguf --db build/model.db add test/s5/model.tl
build/langc --db build/model.db add test/s5/reopen.tl
build/langc --db build/model.db add test/s5/source-type.tl
build/langc --gguf build/changed.gguf --db build/model.db affected test/s0/empty.tl
build/langc --gguf build/changed.gguf --db build/model.db affected test/s5/update.tl
build/langc --gguf build/changed.gguf --db build/model.db update test/s5/update.tl
build/langc --db build/model.db query history raw
build/langc --db build/model.db export build/model-view
build/langc --gguf build/model-view/model.gguf check --json build/model-view/tiller.tl
```

The second and third commands restore the checked weights without the
original path. The first preview changes just the model. The test
`fixed` still expects numerator 384, so the change fails. The next
preview supplies the revised test for numerator 512. This checks the
new binding and all affected obligations together. The example reports
11 affected, 9 rechecked and 2 relinked, with one test, one contract,
one ordinary law and three proofs. The update commits the same plan.

* The model identity is SHA3-256 of the entire file, including metadata
  and padding. Paths do not enter it. This conservative choice invalidates
  every direct binding when even one byte changes.
* A `weights` occurrence inserts an internal token `!DIGEST` before its
  quoted name in the canonical bytes. The digest is 64 lowercase hex
  digits. A binding in the declared type therefore also changes the
  type hash. A storage encoding alone has no pin. A digest change
  replaces the pins of omitted definitions too, before recomputing hashes
  in dependency order. Ordinary references propagate the change.
* Store commands that load the graph verify the saved bytes against the
  digest and the live pins against the saved identity. A mismatch is
  `STORE_FORMAT`. Reopening rebuilds semantic values from the snapshot.
  A weight operation receives a full body check. Ordinary aliases and
  applications can still relink when their signatures are stable.
  An unchanged input file with the same model has no affected bindings.
* `add` cannot replace an existing model (`MODEL_CHANGED`). Use
  `affected` or `query affected` to preview and `update` to apply. A
  model-only change can use an empty source. The model row, names,
  history, graph, obligations and type cache share one transaction.
  A failed check or SQL write leaves the old model and judgments intact.
  The last live weight disappearing removes the model row. Historical
  canonical bytes and identities remain queryable. The database retains
  only the current model bytes.
* A model-backed export writes `tiller.tl` and `model.gguf` and reports
  `model_hash`. Use the exported model when rechecking or adding the text
  to another store. Internal pins are omitted from text and recomputed
  from the supplied file. Export reserves both paths with exclusive
  creation and finishes writing the model before the source. It removes
  its new files on a reported write error. The pair of files is outside
  SQLite's transaction. An interruption can leave an incomplete export.
  Use a fresh directory and require a successful result before importing.
  Rename still changes just the indexed name row without reading weights.

## Running the llama example

S6 uses the S5 application ID, schema version 2, canonical tokens and
type-cache verdicts. No new table, model column or migration is needed.
The two new [open reductions](KERNEL.md#tables-and-open-evaluation) are
valid equalities at every specialization of the earlier finite
semantics. They preserve S5 judgments. Sharing affects the work needed
to check a term. Nothing about the evaluator's temporary cache is
serialized. A previously checked S5 definition keeps its identity.

An S5 checker may refuse new proofs or exhaust its fuel on the prelude.
Use S6 or newer for a store containing S6 programs. To move back to an earlier
checker, export and check in a fresh store with the intended binary.
The existing version 1 upgrade rule remains in force.

Use a fresh database and unused export path. Store operations resolve
against preceding adds, so omit `--prelude` here.

```text
build/langc --gguf build/llama.gguf --db build/read.db add prelude/llama.tl
build/langc --db build/read.db add test/s6/store.tl
build/langc --gguf build/llama-edit.gguf --db build/read.db affected test/s0/empty.tl
build/langc --gguf build/llama-edit.gguf --db build/read.db affected test/s6/revised.tl
build/langc --gguf build/llama-edit.gguf --db build/read.db update test/s6/revised.tl
build/langc --db build/read.db query history embeddingWeights
build/langc --db build/read.db export build/read-view
build/langc --gguf build/read-view/model.gguf run build/read-view/tiller.tl displayHead
```

The first preview intentionally refuses the old `headMatches` test.
The [joint edit](../test/s6/revised.tl) changes its expected first
numerator from -432 to 3718. The whole-file pin changes all twelve
omitted direct bindings, including `embeddingWeights`, and reaches the
callers of `forward`. The [store example](../test/s6/store.tl) also
mentions a weight inside the type of `sameHead` and takes a path in
a family indexed by the computed output. Both proofs run again. The
old identities remain queryable. Only the new GGUF bytes are current.

## Control and compiled entries

S7 uses the same application ID, schema, canonical tokens and cache
verdicts. The new [zero-offset reductions](KERNEL.md#tables-and-open-evaluation)
preserve old equalities. Use S7 for proofs relying on them. A numeric
comparison memo lasts only as long as its kernel arena.

```text
build/langc --gguf build/llama.gguf --db build/control.db add prelude/llama.tl
build/langc --db build/control.db add prelude/control.tl
build/langc --db build/control.db add test/s7/zero.tl
build/langc --db build/control.db add examples/control.tl
build/langc --db build/control.db add test/s6/store.tl
build/langc --gguf build/llama-edit.gguf --db build/control.db affected test/s6/revised.tl
build/langc --gguf build/llama-edit.gguf --db build/control.db update test/s6/revised.tl
build/langc --db build/control.db export build/control-view
build/langc --gguf build/control-view/model.gguf compile build/control-view/tiller.tl build/control-entry.gguf steered generated
build/langc --gguf build/control-view/model.gguf run --artifact build/control-entry.gguf
```

The [regression](../test/store.c) rejects the model edit alone. The
joint preview checks seven tests and two proofs, reaches both contrast
passes and the reference in the type of `sameHead`, and leaves the
database unchanged. Updating yields the predicted `direction` identity,
two versions of `generated` and one of the model-independent `greedy`.
Renaming `direction` changes one name row. The export includes the one
current model. After the rename the regression compiles the export,
matches both entry hashes against the database and checks that replay
returns the same trace as the exported source.

Compilation uses the same reference resolution and content hashes in
memory. It opens no database and adds no history. The
[entry root](GGUF.md#version-1-fields) covers an ordered graph, so it
can represent several outputs. Even a single output has a separate
definition hash within that graph. Replay verifies the exact pinned
model independently of any store update.

## Gradients and adapters

S8 retains the application ID, schema version 2, canonical token rules
and cache verdicts. The two bracketed forms were outside the earlier
grammar. The unbracketed names retain their old meaning. The resolver
visits the tensor type and function in `grad [X] f`, both tables in a
paired lookup and all references inside types. Previously accepted
declarations keep their identities and judgments. Use S8 or newer for
stores containing these constructs. To move back to an older compiler,
export and recheck the compatible declarations in a fresh store.

Checking a gradient depends on the function body. A declaration that
performs this transformation must be rechecked on a dependency edit.
The existing parametric rule still covers a plain nondependent call to
an already checked derivative with unchanged input types. The temporary
reverse graph is absent from SQLite. Export and artifact replay derive
it afresh. A LoRA file is a derived output. It never replaces the model
row or adds a second snapshot.

Use fresh database and output paths. The first preview below is intended
to fail at `firstProbe`. It replaces only the slopes and leaves the
forward samples intact.

```text
build/langc --gguf build/llama.gguf --db build/train.db add prelude/llama.tl
build/langc --db build/train.db add prelude/train.tl
build/langc --db build/train.db add test/s8/training.tl
build/langc --db build/train.db affected test/s8/wrong-slopes.tl
build/langc --db build/train.db add examples/train.tl
build/langc --db build/train.db add test/s6/store.tl
build/langc --gguf build/llama-edit.gguf --db build/train.db affected test/s6/revised.tl
build/langc --gguf build/llama-edit.gguf --db build/train.db update test/s6/revised.tl
build/langc --db build/train.db query history representationDerivative
build/langc --db build/train.db rename adapterA learnedA
build/langc --db build/train.db export build/train-view
build/langc --gguf build/train-view/model.gguf compile --lora blk.0.attn_output.weight build/train-view/tiller.tl build/learned.gguf learnedA adapterB
build/langc --gguf build/train-view/model.gguf run --artifact build/learned.gguf
```

The [store gate](../test/store.c) checks the database bytes after dry
runs and refusals. The model change alone still fails at `headMatches`.
The joint edit reaches both gradient functions through omitted bindings,
including the unchanged embedding and attention weights, and reaches
`sameHead` through its type. It checks five tests and two proofs.
Each derivative has two revisions. The independent slope table keeps
one. The gate checks the predicted factor identity, a one-row rename,
both exported entry hashes, replay and re-import with one current model.

## Proofs and compatibility

S10 keeps schema version 2, the application ID, canonical bytes and
trusted type judgments. Trace wiring is transient kernel state. Stored
type checks and obligations have the same meaning. The standalone
`circuit_rows` count contributes to neither identities nor cache keys.
There is no proof blob, proof verdict or randomness in the database.
Existing S8 and S9 stores work without migration. Choosing TPF1 or
[TPW1](WHIR.md) affects only the separately issued file and receipt.
Neither the proof format nor its public parameters enter the store.

To [prove a selection](PROOF.md), export the relevant definitions and
use the resulting source with the exact model. Both proof commands
check it afresh without reading the store. A one-row alias rename can
change the exported bytes or requested names even when the content hash
stays constant. Keep the original export to verify an earlier proof.
Use the same protocol at both ends, adding `--whir` immediately after
each proof verb for TPW1. The usual source, row and model limits apply
to the exported program.

## Cubical declarations

S11 keeps application ID `0x544c5234`, schema 2 and the existing
canonical byte rules. There is no database migration or blanket
invalidating of trusted older verdicts. The new forms begin with
an identifier followed by `[` in positions where that combination
previously failed to parse. The same identifiers without brackets
keep their old meaning. Old successful source keeps its tokens.

The judgment extension matters even for older syntax. Tensor eta
observes each coordinate of the existing finite presentation. Moving
products and paths and boxes in a universe can now compute further.
The identity of a checked declaration still hashes resolved source,
never a normal form. Previously checked name/product signatures still
have the same formation rules. General signatures go through evaluation.
The stronger relink verdict remains confined to a name or a spine of
nondependent applications with unchanged resolved interfaces. A plain
alias of an equivalence can qualify. Constructors, projections, path
applications, Glue systems and local proposition checks require ordinary
checking. The store still assumes trusted producers. Use S11 to read
S11 stores, including ones whose laws rely on stronger conversion.
Keep a copy before updating with a newer compiler. Use a checked text
export and re-import for an independent recheck.

```text
build/langc --db build/charts.db add test/s11/cycle.tl
build/langc --db build/charts.db add test/s11/links.tl
build/langc --db build/charts.db query callers local
build/langc --db build/charts.db affected test/s11/change.tl
build/langc --db build/charts.db update test/s11/change.tl
build/langc --db build/charts.db rename cycle ua
build/langc --db build/charts.db export build/charts
build/langc check --json build/charts/tiller.tl
```

In a fresh store, `local` occurs only in the partial element of
`payload`. Both `sourceEnd` and `copied` have three callers. The
preview affects 14 declarations with 13 rechecks, one relink
(`copied`), 14 cache hits, two tests and a proof. Removing the saved
verdict for that alias forces 14 rechecks with the same resulting
identities. An invalid rotation fails at the inverse law of `cycle`.
The [store gate](../test/store.c) also interrupts a history insertion
and compares all database bytes. Renaming changes one row. The
rendered `ua [ua]` has an operator and a separately resolved name.
Its exported graph checks, reimports and replays.

The compatibility check on disposable earlier stores also exercised
model changes in both directions. With only the changed expectation
submitted, all 12 omitted bindings were rechecked, with 38 affected,
37 rechecked, one relinked and 109 cache hits. The exported training
program still checks 224 definitions, eight laws, five tests and
43,058 rows. Its ordered `learnedA adapterB` observations agree with S8.

## What is hashed

An immutable declaration is a byte string in the following format.

1. Lex the parsed declaration and use the formatter's rules for dropping
   redundant groups. Drop comments, trivia and the declaration's own name.
   Keep `def` and any explicit role, or `monoid`. Keep all other syntax,
   including order, finite labels, observer parameters and equations.
2. Resolve occurrences in the original scopes. Replace a binder and
   each use of it with `@` followed by the decimal number of enclosing
   binders at its introduction, starting at zero. An annotation is in
   the enclosing scope. Anonymous arrows introduce no name. Kernel
   builtins keep their spelling. Labels are part of finite structure.
3. Replace every global use with `#` and the target's 64 lowercase hex
   digits. This includes types, named monoids, field annotations, clauses,
   faces, tubes, chart witnesses, local elements, all five equivalence
   fields and proposition certificates. A label with the same spelling is still a label.
   Include the model pin at each weight occurrence as specified above.
4. Join tokens with a single ASCII space, without a trailing space, LF or
   NUL. Hash exactly those bytes using SHA3-256. The output encoding is
   lowercase hexadecimal. A type hash uses just the resolved tokens between
   the declaration colon and assignment, without the surrounding spaces.
   A monoid's interface is its entire table declaration.

For example, the canonical bytes for `Switch` in the example are
`monoid := { 0 1 , 1 0 }`. Its digest is
`75975d014cb6ca4ae78417b79f17188af5644c47c3bf109a8e59312d36568dad`.
Renaming a definition or changing a bound variable leaves this encoding
unchanged. Export chooses a fresh prefix for binder levels so even a
rename to a former local spelling cannot capture a global use.

## Stored rows and transactions

The application ID remains 0x544c5234. S5 creates schema version 2.
Version 1 stores from S4 can be opened directly. Their original canonical
identities remain valid. The first changing add or update creates the
model table and sets version 2 inside the checked transaction. Queries,
rename, no-op updates, previews and failed transactions leave version 1
unchanged. The S4 binary cannot open version 2. Keep a copy before
editing if access with the older compiler is needed.

A store is
a local compiler artifact. Open stores from trusted producers. The hashes
give content identities and do not authenticate a publisher. To check a
text view independently, add it to a fresh database.

| Table | Meaning |
| --- | --- |
| `defs(hash,kind,canon,type_hash)` | Immutable checked content, one row per distinct identity. `canon` is a BLOB. |
| `names(name,hash,meta)` | A unique current name, current definition and permanent integer binding ID |
| `refs(from,to)` | Distinct immutable direct edges between identities, including older versions |
| `links(owner,position,target)` | Live bindings for each occurrence in token order, using binding IDs |
| `typecache(hash,verdict)` | A checked declaration, with a stronger `parametric` verdict for bodies that admit direct relinking |
| `obligations(hash,subject,kind,last)` | Successful test, law, contract or proof for each direct subject hash, or the obligation itself if closed. `last` gives the most recent successful revision. |
| `history(revision,meta,hash)` | Versions of a binding in transaction order. A rename retains the binding and adds no version. |
| `model(id,hash,bytes)` | At most one current model, with ID 1, SHA3-256 identity and the complete GGUF BLOB. |

Two names can have identical content and different future edits. The hash
DAG alone cannot distinguish which one a caller selected. The ordered
links do so without putting names in canonical bytes. Changes to one
binding therefore leave the other binding's callers alone. Rename uses
the unique name index and one SQL update. Its work is independent of
caller count. No graph load is needed for a rename.

`add` and `update` acquire a SQLite write transaction before resolution.
New definitions can refer to earlier declarations and existing bindings.
A replacement can introduce an edge to a later stored binding as long
as the resulting graph is acyclic. An iterative traversal rejects cycles
and orders dependencies before their users. Changes to content or to
the selected binding of a reference start the reverse closure. Recompute
each affected hash in dependency order. A backward pass finds the saved
dependencies needed to check that closure.

The [kernel](KERNEL.md#checked-store-reuse) checks the resulting batch.
Only after all checks pass does the command record definitions, links,
cache verdicts, revisions and obligation results. SQLite commits these
together. The first failure, including a write failure, rolls back the
transaction. A command writes its JSON line after the commit. If that
output fails, the status is 2 but the change stays in the store. Use a
query to see the stored state. A dry run opens the file read-only and
omits the writes.
A no-op edit produces an empty affected set. Old versions remain
addressable by hash. The store verifies the content and type hashes when
loading the live graph and before returning canonical bytes for any version.
A mismatch reports `STORE_FORMAT`.

### Reading update counters

The response includes `dry_run`, `definitions` with proposed identities and
actions, and the following `counts`.

| Field | Meaning |
| --- | --- |
| `affected` | Changed bindings plus their distinct live transitive callers |
| `rechecked` | Affected declarations receiving full body checks, including proposals and obligations |
| `relinked` | Affected bodies evaluated from a checked nondependent application with stable input types, including plain aliases |
| `cache_hits` | Distinct dependencies and relinked bindings whose stored typing judgment supplied a signature or table check in this batch |
| `restored` | Unaffected ancestor declarations evaluated to rebuild the required semantic environment |
| `tests`, `laws`, `contracts`, `proofs` | Affected obligations checked, classified by role |

`affected` equals `rechecked + relinked`. Cache hits can overlap both,
since reuse of a signature is separate from checking a body. The example
reports eight affected bindings, six rechecks, two relinks and nine hits.
The type-changing [edit](../test/s4/type.tl) rechecks both `side` and
`relay` even though the alias converts to the original type.

The source file, materialized checking closure and complete text export
each have a 1 MiB limit. Store scratch allocation is bounded at 192 MiB
and SQLite values at 32 MiB. The kernel's per-definition fuel, depth and
arena bounds still apply. No in-memory C addresses are persisted.

The [C gate](../test/store.c) drives separate CLI processes, reads the
database directly, counts writes with triggers, compares database bytes
after dry runs and failures, and checks export, re-import and re-export.
