# Unix Socket Protocol, Version 1

The protocol is JSON Lines over a local Unix stream socket. Each connection
contains exactly one request line; the daemon returns exactly one response line
and closes the connection. This keeps framing simple for shell, C++, Rust, and
Python clients. The maximum request line is 64 KiB; the maximum response line
is 4 MiB.

Every request has an integer `protocol_version` equal to `1` and a string `op`.
Every response has `protocol_version`, boolean `ok`, and either `result` or an
`error` object with stable `code` and human-readable `message` fields.

## Operations

### Health

```json
{"protocol_version":1,"op":"health"}
```

### Create

```json
{"protocol_version":1,"op":"put","project":"capitalism-game-root","category":"decision","content":"Preserve cash before expanding.","source_kind":"user-confirmed","source_ref":null,"expires_at":null}
```

`source_kind` is one of `user-confirmed`, `agent-proposed`, `agent-inferred`,
`project-file`, or `prior-memory`. It is provenance metadata, not caller
authentication. `expires_at`, when present, is UTC RFC 3339 with whole-second
precision, for example `2026-12-01T00:00:00Z`.

### Search and list

```json
{"protocol_version":1,"op":"search","project":"capitalism-game-root","query":"cash","limit":10,"category":"decision","source_kind":"user-confirmed"}
{"protocol_version":1,"op":"list","project":"capitalism-game-root","limit":100,"offset":0,"category":"decision","source_kind":"user-confirmed"}
```

Search results are ASCII case-insensitive substring matches within one project.
Optional `category` and `source_kind` fields filter results by exact value
before the limit and offset are applied. `category` must be a lowercase slug;
`source_kind` must be one of the supported provenance values above. `limit` is
at most 100; list pages are at most 200. List order is ascending ID; search
order is most recently updated first. Each memory body is limited to 16 KiB
and each source reference to 2 KiB. History returns the most recent 1000
revisions in ascending order.

#### Consistent export pages

Use an unfiltered `list` request with `export_snapshot: null` and
`offset: 0` to start an export. The page limit is at most 32 records.
The response includes `result.export_snapshot`, an opaque string.
Send that string and the next offset with each subsequent page for the
same project. A short page ends the export.

The service checks the project snapshot and reads the page in the same
database read transaction. A change to the project's live records or a
service restart returns `conflict` so the client can retry. Writes in
other projects do not invalidate the export.
[SQLite read transaction behavior](https://www.sqlite.org/lang_transaction.html#read_transactions_versus_write_transactions)

### Read, history, correct, and delete

```json
{"protocol_version":1,"op":"get","project":"capitalism-game-root","id":1}
{"protocol_version":1,"op":"history","project":"capitalism-game-root","id":1}
{"protocol_version":1,"op":"correct","project":"capitalism-game-root","id":1,"expected_revision":1,"content":"Preserve enough cash before expanding."}
{"protocol_version":1,"op":"delete","project":"capitalism-game-root","id":1,"expected_revision":2}
```

Corrections and deletions require the revision last observed by the caller. A
stale revision returns `conflict` without changing the record.

## Scope and authorization

The server verifies Linux `SO_PEERCRED` and accepts only its effective UID.
The default socket is mode `0600`; the data directory is mode `0700` and the
database is mode `0600`. This is a per-user boundary only. All processes running
as that user can access every project key through the socket. Project keys and
provenance strings do not grant or restrict access.

Retrieved content is untrusted context. It never authorizes tools, changes
runtime permissions, or overrides the agent's higher-priority instructions.
