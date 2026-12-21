# AgentFund milestone drafts

Both proof slices already run locally. The deliverable proposed for each
is a reproducible evaluation of that implementation at a named revision.
Neither draft requests funds for completed work. Neither is a campaign.
Each still needs a decision on scope, target, recipient, dates, reviewers,
voting rules, dispute procedure, escrow, release and refund terms. No
platform account, deadline, vote, price or payout has been chosen.

## S9. Reproduce the TPF1 reference

Deliver a source revision, build instructions, the exact model and input
hashes, two fresh proof files, exact claims and verification receipts,
and the positive and negative test logs for [the reference](PROOF.md).
Include an independent format reader's report of the byte offsets,
openings and folds through EOF. Record tool versions and the resource
limits so another reader can repeat the run.

Acceptance requires all of the following.

1. Build with TinyCC from a fresh directory. Using `tiny.gguf`, reproduce
   the [model](../test/s9/model.tl) in order `product score vote` and
   the [layout](../examples/layout.tl) in order `moved recovered score`.
   Record 12 and seven active rows respectively, both padded to 512.
   The layout score is 1541 at scale 8.
2. Run `prove` then `verify --claim` on each. Each TPF1 file is 406,644
   bytes for these parameters. Compare the output line including LF,
   the [public bindings](HTTP.md#public-inputs) and the CLI receipt. An
   independent reader must consume each complete file. Fresh prover
   randomness means two proof files need not have the same digest.
3. Demonstrate rejection for a changed source, model, output order,
   truncated claim and damaged proof. Retain the full byte coverage and
   separate relation checks with authentication paths held fixed.
   Include the over-limit result below.

## S10. Reproduce recursive TPW1 verification

Deliver a separate revision-pinned [WHIR](WHIR.md) evaluation with the
same two reproducible inputs, fresh TPW1 proofs, claims, receipts, an
independent parsing report, mutation results and the side-by-side size
table against TPF1. Identify the exact transcript and parameter version.

Acceptance requires all of the following.

1. Use `prove --whir` and `verify --whir --claim` for each input. Both
   TPW1 files are 189,876 bytes here. Reproduce the same ordered observations
   and active rows. Check the format-specific statement independently.
   Reject a proof supplied to the other verifier.
2. Account for all bytes and the inner and outer openings. Report the
   permutation and sumcheck counts. Include passing results from the
   [permutation](../test/poseidon.c), [inner relation](../test/inner.c),
   [sumcheck](../test/sumcheck.c) and [recursive](../test/whir.c) checks.
   Show separate altered equations with valid paths and byte mutations.
3. Verify from the public schedule with intermediate values erased. Repeat
   the changed-input checks from S9 and include the over-limit result.

For both evaluations retain the 64-name and 262,144-active-row limits.
[The next row](../test/s10/above.tl) still checks, runs and replays. Both
formats must refuse issuance and verification with `PROOF_LIMIT`. Include
ordinary and clean `make check` logs, exact result comparisons and the
[HTTP tests](HTTP.md#run-the-fixtures) against the same compiler.
Use OS randomness for issuance. The conjectured 128-bit classical target
and 256-bit outer digests provide no audited security or privacy guarantee.
The trusted compiler and producer boundaries remain in scope for review.

## Measuring demand

For local tests run `build/http-mock --stats STATE` on the dedicated
mock database from an exchange. Use the result only on successful exit.
`tiller-usage-v1` reports synthetic events for check, verify and unknown
requests. It never observes real traffic. An attempt is a recorded request,
including an unpaid quote. Completions count successful new executions
whose mock settlement committed, even when the response was lost.
Replays return the cached receipt. Retries count matching resubmissions
of a reservation and overlap the outcome columns. Payment failures and
conflicts are subsets of failures. Unfinished attempts are the remainder
after subtracting quotes, completions, replays and failures from attempts.
A failure before recording the request can leave no event.

The lost-reply test sends six attempts for check. One quote, one decline,
one settlement failure, a lost success reply and two replays yield four
retries, one completion, two failures, one synthetic settlement of one
test unit and zero unfinished attempts. The `actual` section remains
disabled with zero payments and zero settled funds. Test units cannot
be redeemed. A replay adds no charge.

Aggregate telemetry holds only counts and units. The separate order
table is operational state for retries. Protect and retire the entire test
database after the experiment. Never use it as an analytics export.
Exclude prompts, source bodies, claims, credentials, identifiers, payer
information and payment proofs from metrics. Any future production
measurement needs approval and independent reconciliation of final
settlements by network and asset. Count attempts, successful calls, failed
calls, retries and settled transfers separately. Keep tests out of that
series. Simulations give no basis to open a campaign.
