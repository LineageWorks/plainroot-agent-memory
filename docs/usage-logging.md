# Opt-in usage logging

`plainroot-memory` can emit one structured usage event for each CLI operation
through the shared `plainroot-core` logging API. This is intended for local
workflow diagnostics while the memory client and skill are being evaluated.
It is disabled by default.

Enable it for a single command:

```sh
PLAINROOT_AGENT_MEMORY_LOG_USAGE=1 plainroot-memory search \
  --project plainroot-desktop --query "large-document editor"
```

The event is written by the client process at the core logger's configured
destination (currently synchronous stderr). It contains:

- allowlisted operation (`health`, `put`, `search`, `list`, `get`, `history`,
  `correct`, `delete`, or `export`)
- `success` or `error` outcome
- elapsed time in milliseconds
- returned, affected, or exported record count when applicable

The event does not include project keys, record IDs, query strings, record
contents, source references, command arguments, prompts, transcripts, or error
messages. Unknown operation names are logged as `unknown`. The client logs an
error outcome if argument validation, transport, or the service request fails.

These events describe CLI operations only. They do not prove that an agent
activated the skill, read a returned record, or applied that context to a task.
They are local diagnostics, not telemetry or a central collector; review logs
before sharing them. The daemon's existing lifecycle messages remain separate.

For troubleshooting, enable the variable only on the command being inspected
and check that command's stderr or the local log destination configured by the
caller. Do not export it globally unless all memory CLI operations in that
shell should be logged.
