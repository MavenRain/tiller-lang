# Local HTTP check and verify

The [OpenAPI 3.1.2 contract](../openapi.json) describes an offline
experiment. The fixture reads one HTTP/1.1 request on stdin, writes one
response and exits. It opens no socket. `tiller.invalid` is a reserved
example host. No network, asset, address, facilitator, host, registry
name or price has been approved. Do not send funds or real credentials.

Use the [local CLI](../AGENTS.md) for ordinary work. Keep the [MCP
server](MCP.md) in a trusted directory. Its relative paths and file
creation tools are unsuitable for remote callers. The HTTP process has
its own framing and request schema. It shares only the bounded JSON
reader, hashing code and the public compiler with that workflow.

## Run the fixtures

At the repository root, run `make check` with TinyCC. Allow time for
the proof tests. The gate passes four newly issued proofs to an independent
C client. To repeat a small exchange, use the first command below. The
second command repeats the check suite and writes example responses
and aggregate counts to an existing empty directory you supply.

```text
build/http-client
build/http-client --samples EMPTY_DIRECTORY
```

For a full example, choose two unused proof names. Keep the base and
observation order identical. A fourth argument to the client can name
an empty directory for the public fixture responses.

```text
build/langc --gguf build/tiny.gguf prove test/s9/model.tl build/http-model.tpf product score vote
build/http-client model TPF1 build/http-model.tpf
build/langc --gguf build/tiny.gguf prove --whir examples/layout.tl build/http-layout.tpw moved recovered score
build/http-client layout TPW1 build/http-layout.tpw
```

The test client uses the checked-in sources and claims. It checks the
entire response against the CLI goldens, including fields that differ
by proof version. It uses a disposable local ledger for each invocation.

## One exchange

Start `build/http-mock --mock STATE` for each request. The operator chooses
STATE, a fresh private SQLite filename on first use, then reuses the
same file for retries. Keep it separate from every compiler store. Send
a complete message, then close stdin. For [empty source](../test/s0/empty.tl)
the body below is exactly 42 ASCII bytes. Use CRLF after each header
and the request line, one empty CRLF line, then the body with no extra LF.

```http
POST /v1/check HTTP/1.1
Host: tiller.invalid
Content-Type: application/json
Content-Length: 42

{"model":"none","preludes":[],"source":""}
```

Use exactly one Host, Content-Type and decimal Content-Length. Optional
headers are Connection (close), Accept (application/json or */*) and
PAYMENT-SIGNATURE. Header names are case insensitive. Use printable
ASCII and spaces, with no folding, transfer encoding, pipelining,
duplicate headers, URL parameters or trailing bytes. This deliberately
narrow fixture requires EOF and has no keep-alive support.

| Limit | Bound |
|---|---|
| Request line and headers through the blank line | 16,384 bytes |
| Body | 16 MiB, UTF-8 JSON object, unique decoded keys, no NUL, at most 1,024 values and depth 32 below the root |
| Source | 1 MiB total including separators, up to two ordered preludes |
| Ordered outputs | 1 to 64 ASCII identifiers, repetitions allowed |
| Binary proof | 4 MiB after strict standard padded base64 decoding |
| Claim and compiler output | 4 MiB each |
| Compiler | 60-second worker alarm, original checker fuel, arena, nesting and proof limits |
| Mock state | 1,024 unique orders, no eviction, success receipts under 8,192 bytes |

The body cap is independent of decoded limits. JSON escaping adds
bytes. Compiler arguments also have OS size limits. A worker or file
fault never creates a successful entry. Only a complete HTTP response
with its declared length is usable. The adapter exits 0 for a written
response, including a refusal, and 2 for a usage or output error.

## Public inputs

Send all three fields to `POST /v1/check`. For `POST /v1/verify` include
the five additional fields in the second table. Unknown keys are errors.

| Both calls | Value |
|---|---|
| `model` | `none`, `tiny`, `llama` or `llama-edit`. The operator supplies the three synthetic models below. |
| `preludes` | JSON array of zero, one or two strings of complete Tiller library text in order. Use `[]` for no libraries. |
| `source` | A string holding the exact .tl stimulus text. Preserve comments and final LF. |

| Verify only | Value |
|---|---|
| `format` | `TPF1` or `TPW1`. No auto-detection or fallback. |
| `names` | The ordered names from the source run. |
| `proof` | The complete proof file in standard base64. |
| `claim` | The entire `tiller-run-v1` line as one JSON string. Include its LF. Do not parse and reserialize it. |
| `pins` | The eight fields below from the expected public statement. Supply them independently of the proof being checked. |

All digests are lowercase SHA3-256. `base_sha3_256` is null for `none`.
The model selection for a proof matters even if the program reads no
weights. The server checks the bytes before passing a snapshot to the CLI.

| Selector | Whole-file digest |
|---|---|
| tiny | `cbea3f61c4a8986b0f5d67a27f163294d5b3ea68e24d812007473ebbe1a57a68` |
| llama | `b2bdf4519b640b00b0db21b1394a0aa2c45593029250abf9f1b06b5b5ad34e92` |
| llama-edit | `3fa49eb083fa8a154778df53a33540973ddbb8305af64c27e9fc8e3181034407` |

Use `llama-edit` for the legacy export with that exact model digest.
The compiler receives the matching fixture from the build directory.
It never opens a store for an HTTP request.

| Pin | What the compiler binds |
|---|---|
| `program_root` | TIR1 entry closure for the selection, including output order |
| `weights_commitment` | TWT1 tensor commitment, including the empty tensor set for no model |
| `base_sha3_256` | Exact GGUF file, including metadata and padding |
| `source_sha3_256` | Combined source, inserting LF after a nonempty prelude missing its final LF |
| `input_sha3_256` | Stimulus alone |
| `output_sha3_256` | Exact run line, including ordered names, shapes, scales, lanes, ranks and LF |
| `table_root` | Specialized public schedule, constants and terminal pins |
| `statement` | Protocol-specific binding including parameters, model flag, row and output counts and the seven digests above |

See the [reference statement](PROOF.md#public-statement), [recursive
parameters](WHIR.md#public-work-and-statement), and example
[TPF1](../test/s9/model.verify.json) and [TPW1](../test/s10/model.verify.json)
receipts. Copy the eight named fields into `pins`. Other receipt fields
are returned by the compiler. No caller chooses a filename, database,
program to execute, compiler flag, payment destination or payer.

## x402 v2 fixture

The fixture follows the [x402 v2 envelope](https://github.com/x402-foundation/x402/blob/main/specs/x402-specification-v2.md),
[HTTP transport](https://github.com/x402-foundation/x402/blob/main/specs/transports-v2/http.md)
and [payment identifier](https://github.com/x402-foundation/x402/blob/main/specs/extensions/payment_identifier.md).
It implements a synthetic `exact` method. It performs no signature
verification, blockchain operation, account lookup or facilitator call.
Anyone can produce the dummy payload. It provides no access control.

Decode each header before validating its JSON against the operation's
`contentSchema`. A validator may treat this keyword as an annotation.
Check and verify have distinct resource URLs and successful amounts.
The server also checks the request digest and the two identifiers.

1. With no payment header, a valid request returns 402. Decode
   `PAYMENT-REQUIRED` as standard base64 then UTF-8 JSON. Check
   `x402Version` 2, `resource.url` for this POST and the sole `accepts`
   entry. The amount is a decimal string in atomic units.
2. Keep the body bytes identical. Send a second request with
   `PAYMENT-SIGNATURE` containing standard base64 of a JSON object.
   Include `x402Version` 2, the quoted `resource`, `accepted` equal to
   `accepts[0]` and `extensions` copied from the quote with an `id`
   added to `payment-identifier.info`. The only `payload` member is
   `ticket`. Use two distinct synthetic values for id and ticket, each
   16 to 128 ASCII letters, digits, underscores or hyphens. Never sign.
3. Decode `PAYMENT-RESPONSE` on 200. It gives simulated success,
   network, amount and a `mock:` transaction label. The operator can
   substitute `--mock-decline` to reject authorization or `--mock-fail`
   to refuse settlement after a successful computation. The latter
   returns 402 with both the quote and a failed settlement header
   whose `errorReason` is `unexpected_settle_error`.
4. After an interruption use the same ledger, body, identifier and
   ticket. A changed body, including a whitespace change, needs a new
   quote. Do not issue a new ticket to recover a lost reply.

| Operation | Exact test amount | Decimals | Illustrative USD equivalent only |
|---|---:|---:|---:|
| check | 1 | 2 | $0.01 |
| verify | 20 | 2 | $0.20 |

The two examples illustrate the proposed $0.01 to $0.20 range. The
fixture uses `tiller:offline`, `XXX`, `payTo` set to `UNCONFIGURED`,
`maxTimeoutSeconds` 60 and `extra.mock` true. Units have no monetary
value. The timeout field illustrates the envelope. There is no live
authorization clock, exchange rate or price decision. The
`extra.requestSha3` binding hashes a newline-separated sequence with no
trailing LF. The fields are compiler version, POST followed by a space
and the resource URL, exact, network, asset, payTo, atomic amount and
the lowercase SHA3-256 of the unmodified body. Echo it with the offer.
Use the [client](../test/http.c) for a complete executable example.

## Responses and recovery

| HTTP | Meaning |
|---|---|
| 200 | A new or cached successful CLI JSON line and a simulated settlement result |
| 400, 404, 405, 413, 415 | Invalid framing, arguments or identifier, wrong route or method, size or media type error |
| 402 | Quote, invalid payment, declined test authorization or failed test settlement |
| 409 | Inconsistent request binding or reuse of either key with different inputs |
| 422 | CLI refusal including diagnostic information, or `PIN_MISMATCH` |
| 500 | Compiler resource, output or worker fault |
| 503 | Ledger unavailable, at capacity or in uncertain state. Resolve locally using the same state and keys. |

Check `ok` and the schema. Adapter errors use `tiller-http-v1` with a
code. Compiler errors keep their original structured line. A successful
check is exactly `tiller-check-v1` for these inputs. A successful verify
gives `tiller-verify-v1` or `tiller-verify-v2` after the selected verifier
accepts the exact claim and all expected pins match. It relies on the
trusted compiler for typing, public wiring, specialization and model
decoding. It does not establish provenance, private inputs, general model
quality, a payment, or a TLA1 adapter application. Changing source text
can invalidate a proof even if the compiled overlay is identical.
Both proof protocols are experimental. DECIDE-4 is a conjectured 128-bit
classical target with 256-bit outer digests. No security, privacy or
production guarantee is implied.

The operator must trust the binary, its build directory, operating system
and private ledger. The adapter snapshots inputs in anonymous files and
uses fixed compiler arguments with `/dev/fd`. It suppresses worker stderr.
A failed write can follow a committed mock settlement. The first SQLite
transaction reserves hashes of the identifier, ticket and request, or
returns an existing cached receipt immediately. For a new or unfinished
order, the adapter commits the reservation and runs the compiler outside
the writer lock, then opens a second writer transaction to recheck the
reservation and either return a concurrently committed receipt or commit
the new receipt and increment simulated settlement. Only the first 200
commits a receipt and increments simulated settlement. An interruption
before commit leaves a retryable reservation. After commit the same
request returns the same receipt. Losing or replacing STATE loses this
guarantee. The finite [guest example](../examples/retry.tl) models these
three decisions and the single debit on one transcript. It does not
prove the C implementation or database correct.

This local exercise has no TLS, live authentication, network timeouts,
rate control, public isolation or real settlement reconciliation. Do not
connect the binary to a public socket or proxy. See [measurement and
approval boundaries](MILESTONES.md) and [discovery](DISCOVERY.md).
