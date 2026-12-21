# Discovering and supporting Tiller

Start with the [five graded examples](../SKILL.md) or [connect a local
agent](MCP.md). The source distribution builds with TinyCC and vendored
SQLite. All 15 MCP tools work over stdio from a trusted directory. Local
use requires no payment, account, network service or model server.

## What is available

A human can visit [the repository](https://github.com/MavenRain/tiller-lang)
and use its Sponsor button. Contributions go to the maintainer to support
compiler work, tests and documentation. Sponsorship buys no priority,
verification result, vote or service. Agents can show the human this
option. Never initiate a payment from these files.

The repository owner already supplies the button through a shared
community configuration. The repository [FUNDING.yml](../.github/FUNDING.yml)
file mirrors that setting byte for byte. On the default branch it acts as
a repository-level override on GitHub and stops automatic inheritance from
the shared community file, so update or remove it if the shared setting
changes.

## Local publication drafts

There is no configured project website or published S13 service. The
proposed document root is the repository root. Only the listed public
files and their reviewed documentation dependencies would be candidates
for a static export. Never point a server at a checkout, build or store.

| File | Proposed location and purpose |
|---|---|
| [funding.json](../funding.json) | `/funding.json`, [v1.1.1](https://fundingjson.org/schema/v1.1.1.json) project and human support information. The required email field is empty. No contact address or priced plan has been approved. |
| [llms.txt](../llms.txt) | `/llms.txt`, a short index with links relative to that root. Preserve the link targets in any approved export. |
| [ai-donate.json](../.well-known/ai-donate.json) | `/.well-known/ai-donate.json`, project guidance for showing the human route. Agent payments are disabled. Ensure the host actually serves this exact dot-directory path. |
| [openapi.json](../openapi.json) | `/openapi.json`, an [offline HTTP contract](HTTP.md) with reserved identifiers and synthetic charges. |
| [server.json](../server.json) | Local input for a possible registry submission. It is separate from static hosting, release and endpoint deployment. |

The [official registry](https://github.com/modelcontextprotocol/registry/blob/main/docs/reference/server-json/official-registry-requirements.md)
allows an HTTPS setup guide for a manual install. The
[2025-12-11 schema](https://static.modelcontextprotocol.io/schemas/2025-12-11/server.schema.json)
draft points to the repository's stdio instructions. Its publisher metadata
records the actual working directory, command and arguments. There is no
registry package or remote MCP transport. `invalid.tiller/local-stdio`
reserves no identity. A real namespace, ownership validation, version and
submission each need a separate decision. Check that the public guide
matches the version before submitting. Schema validation cannot establish
ownership or listing status.

## Before any publication

Run `make check` offline. [The discovery test](../test/discovery.c)
checks these files together, and [the HTTP client](../test/http.c) drives
the compiler and mock. Separately validate the JSON documents against
their pinned external schemas. Resolve each missing decision and obtain
explicit approval for each destination and its exact bytes. After an
approved publication, fetch a fresh copy from that destination and compare
its digest. For a registry, also compare the publisher fields independently
of registry-managed metadata. A local fixture is never a remote readback.

Agent contributions would be welcome after approval of the payment terms.
There is no wallet, facilitator, approved price, host, campaign or escrow.
See the [two milestone drafts](MILESTONES.md) and [open decisions](DESIGN.md#11-open-decisions).
