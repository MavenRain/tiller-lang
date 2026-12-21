# Tiller MCP over stdio

Start `build/langc mcp` in a trusted workspace after `make check`.
To query a particular [store](STORE.md), start
`build/langc --db build/demo.db mcp` instead. Prepare that database
with `build/langc --db build/demo.db add test/s4/ledger.tl` at a
fresh path. The default is `tiller.db`. Checking, formatting, compiling
and proof operations are independent of the store. There is no network
listener or model service.

## Manual installation

Use a trusted checkout of [tiller-lang](https://github.com/MavenRain/tiller-lang).
With TinyCC and `unzip` available, run `make check` at the repository root.
Keep that root as the client's working directory. Set the executable to
`build/langc`, the argument list to `["mcp"]` and the transport to stdio.
For a specific store put `--db` and its path before `mcp`. The
[registry draft](../server.json) describes this manual build and uses
a placeholder namespace. There is no registry package or hosted transport.
Keep this process private. The [HTTP experiment](HTTP.md) is separate.

## Connect

The [stdio client test](../test/mcp.c) exercises two protocol revisions.
Use [2026-07-28](https://modelcontextprotocol.io/specification/2026-07-28/basic/lifecycle)
for stateless requests. Write one UTF-8 JSON-RPC 2.0 object per line,
including the last LF. Read one reply per request and match it by ID.
Keep reading stderr separately for diagnostics. Put the protocol version
and client capabilities in `params._meta` on **every** modern request.
Client info is optional. The server advertises tools only.

These three lines discover the server, list the tools and check
[grade 2](../examples/skill/g2.tl). Send them in order. Discovery is
optional. A call can be the first request.

```jsonl
{"jsonrpc":"2.0","id":1,"method":"server/discover","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}}
{"jsonrpc":"2.0","id":2,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}},"name":"check_json","arguments":{"file":"examples/skill/g2.tl","gguf":"build/llama.gguf","preludes":["prelude/llama.tl","examples/skill/g1.tl"]}}}
```

The first two results have `ttlMs: 0` and `cacheScope: "private"`.
The complete list has 15 tools and no next cursor. The third has
`resultType: "complete"` and `isError: false`. In
`result.structuredContent.counts` look for 157 typed definitions,
2 laws, 2 tests and 7,423 circuit rows. Each modern success envelope
identifies the server under `result._meta`. See the
[base messages and metadata](https://modelcontextprotocol.io/specification/2026-07-28/basic)
and [discovery schema](https://modelcontextprotocol.io/specification/2026-07-28/schema#discoverresult).

For [2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle),
use a fresh process. Send the first line below, read the reply and
confirm `result.protocolVersion` is `2025-11-25`. Only then send
`notifications/initialized`, which has no ID and no reply. Subsequent
legacy requests omit the modern metadata. Legacy `ping` returns an
empty object. An unsupported handshake version gets the server's
supported legacy version. Stop if the client cannot use it.

```jsonl
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"tiller-example","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"fmt","arguments":{"file":"examples/skill/g1.tl"}}}
```

## Choose a tool

Use `tools/call` with `params.name` and an `arguments` object.
`tools/list` gives [JSON Schema 2020-12](https://modelcontextprotocol.io/specification/2026-07-28/basic#json-schema-usage)
for the arguments. The table uses brackets for optional fields.
Additional arguments are rejected.

| Name | Arguments | Operation |
|---|---|---|
| `check` | `file [gguf] [preludes]` | Plain check |
| `check_json` | `file [gguf] [preludes]` | Check with counters, diagnostics and hints |
| `fmt` | `file` | Return canonical text for one file |
| `name`, `type`, `callers`, `dependents`, `history` | `arg` | Query a live name |
| `hash` | `arg` | Query a complete lowercase SHA3-256 identity |
| `refs` | `arg` | Direct edges from a live name or immutable hash |
| `find-by-signature` | `arg` | Query one type expression or type hash |
| `affected` | `file [gguf]` | Check a proposed update on a read-only snapshot |
| `compile` | `file gguf names out [preludes] [mode] [target]` | Write an augmented GGUF |
| `prove` | `file names out [gguf] [preludes] [whir]` | Write an execution proof |
| `verify` | `file names proof [gguf] [preludes] [whir] [claim]` | Check a proof and optional exact run line |

- `preludes` is an ordered array of zero to two library paths. Locations
  and the 1 MiB limit include the stimulus and both libraries. `names`
  is an ordered array of 1 to 64 nonempty names. Repeats matter.
- `mode` defaults to `overlay`. Also available are `bundle`, `control`
  and `lora`. Only `lora` needs and accepts a `target` matrix name
  and requires exactly two names, A then B. See [formats](GGUF.md).
- Use a fresh relative `out` for both writing tools. Select
  [TPF1](PROOF.md) by default or set the boolean `whir` to true for
  [TPW1](WHIR.md) in both calls. Supply the same source bytes, model
  and name order. `proof` and `claim` are paths. The latter must
  contain the exact `run` output including LF. A proof can require
  several GiB of memory. The active-row bound is 262,144.
- Use the public CLI for `run`, `run --artifact`, `fmt --check`
  and store mutations. The server takes no arbitrary command line.
  The operator chooses the store at launch.

## Results and failures

Follow the [tool result rules](https://modelcontextprotocol.io/specification/2026-07-28/server/tools).
An invalid request has `error` instead of `result`. Examples include
a parse error (-32700), an invalid envelope (-32600), an unknown method
(-32601), or an unknown tool, wrong argument container or missing
required metadata (-32602). Unsupported modern versions return -32022
with `data.requested` and `data.supported`. Use the legacy handshake
for the earlier revision.

For a recognized tool, inspect `result.isError` before using the data.
Machine results carry the CLI JSON line in `content[0].text` and its
object in `structuredContent`. Plain `check` and `fmt` return text
plus `{ok, status, text}`. Status 1 denotes a refusal, 2 a fault.
A tool argument error returns `MCP_ARGUMENT`. Worker failures report
`MCP_START`, `MCP_INTERRUPTED`, `MCP_ENCODING` or `MCP_OUTPUT` in
`structuredContent.diagnostics`. Check the relevant file and use a
fresh destination if an earlier operation already completed.

## Bounds and shutdown

Use a stable directory containing trusted inputs and disposable output
paths. Files named by calls must be relative regular files, with no
absolute prefix, leading `--`, empty component, `..` or symlink.
The local path bound is 4,096 UTF-8 bytes, subject to OS limits.
The checks assume directory entries stay put during the call. Use OS
isolation if other writers can change them. Only use trusted
[schema 2 stores](STORE.md#proofs-and-compatibility).

A request allows 65,536 bytes before LF, 1,024 JSON values including
the root and at most 32 levels below it. Object keys must be unique.
NUL is disallowed. Use a distinct integer or string ID up to 256 UTF-8
bytes per pending request. No batch arrays. Oversized lines are drained
through LF. One worker runs at a time, with at most 16 pending calls
including the running one. More calls receive `MCP_BUSY`.
The CLI output limit is 4 MiB before JSON escaping.

Follow the [stdio shutdown and cancellation rules](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio).
To cancel request 42 send the following line while it is pending.

```json
{"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":42}}
```

The server drops queued work or stops the active worker and sends no
further reply for the cancelled ID. Cancellation cannot undo a file
already published. A forced kill during writing can leave a scratch
file. A short write through the regular error path cleans it up.
Close stdin after the final LF for normal shutdown. Complete calls
drain first, so cancel long proofs before closing. An unterminated
final line is discarded with exit 2. SIGINT, SIGHUP or SIGTERM
stops the server and any active worker, even when the reply pipe is
full. Discard an incomplete reply after forced shutdown. Check for a
completed file before retrying a writing tool.
