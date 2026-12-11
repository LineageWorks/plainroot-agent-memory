# Plainroot Agent Memory

**Status:** early implementation of the private-memory pilot.

Plainroot Agent Memory is a local service for retaining concise, project-scoped
context across agent sessions. The service owns persistence and retrieval; agent
runtimes remain responsible for planning, tool use, and deciding how retrieved
context applies.

Codex can use the service through the shared skill and CLI without the Plainroot
Agentic IDE, provided those client components and the service are available.
The IDE is a planned, optional consumer that will use a separate adapter to the
same service and records; the daemon does not launch or depend on Codex or the
IDE.

The first slice targets one local OS user and one project namespace per request.
It supports explicit save, search, inspect, correction, deletion, history, and
export over a private Unix-domain socket. It does not yet provide per-agent
identity, delegated task scopes, or shared spaces. The socket and file
permissions separate OS users; they do not isolate agents running as the same
user.

## Build and run

The daemon links against the uninstalled `plainroot-core` build from the
adjacent `plainroot-api` workspace, plus SQLite and nlohmann-json. This keeps
development builds independent from both host-installed libraries and Desktop's
staging prefix. The build checks the package metadata and library path against
the selected API build tree and rejects stale paths.

Build the API root first:

```sh
(cd ../plainroot-api && just build)
```

```sh
just build
just test
just run-daemon
```

In another terminal, use the client:

```sh
./builddir/plainroot-memory health
./builddir/plainroot-memory put \
  --project capitalism-game-root \
  --category decision \
  --content 'Keep the timber chain profitable before expanding.'
./builddir/plainroot-memory search \
  --project capitalism-game-root --query timber
./builddir/plainroot-memory search \
  --project capitalism-game-root --query timber \
  --category finding --source-kind project-file --compact
./builddir/plainroot-memory list \
  --project capitalism-game-root --category decision --compact
./builddir/plainroot-memory handoff-template
```

`list` and `search` accept exact `--category` and `--source-kind` filters.
Add `--compact` for a one-line JSON array of records with their ID, category,
revision, source kind, and up to 120 Unicode codepoints of content (with an
ellipsis when truncated). Compact search rows also include `matched_in` fields
(`content`, `category`, or `source_ref`). An empty result is `[]`. The default
output remains the complete formatted protocol response.

`export --project KEY --output FILE` writes project records in ID order
as JSON Lines. The client publishes the destination after all pages pass
the same snapshot check. If a project changes during export or the service
restarts between pages, retry the export. An older daemon can return a
complete short page. Multi-page exports require snapshot support.
When exporting to stdout, check the command's exit status before using
the output. An error can follow records already written to the stream.

`handoff-template` prints a read-only scaffold for a resumable handoff. It
works without the daemon and does not create or update a memory; use `put`
explicitly after filling and verifying the template.

The daemon stores data beneath `$XDG_DATA_HOME/plainroot/agent-memory/` and
uses `$XDG_RUNTIME_DIR/plainroot/agent-memory.sock`. It requires an active user
runtime directory. Set `PLAINROOT_AGENT_MEMORY_API_ROOT` or
`PLAINROOT_AGENT_MEMORY_API_BUILD_ROOT` to use a different API checkout/build
tree. The project keeps its own build in `builddir/` and its staged install in
`.stage/`. Override those with `PLAINROOT_AGENT_MEMORY_BUILD_ROOT` and
`PLAINROOT_AGENT_MEMORY_STAGE_ROOT`; a separate build path is useful when an
existing Meson build directory was created under an older checkout path. Pass
`--socket` and `--database` directly to the executables for isolated
development runs.

## Design notes

- [MVP scope and boundaries](docs/mvp-scope.md)
- [Version 1 socket protocol](docs/protocol-v1.md)
- [Project keys and memory categories](docs/project-conventions.md)
- [Opt-in, privacy-safe usage logging](docs/usage-logging.md)
- [Optional memory behavior for consumers](docs/optional-consumer-integration.md)
- [CapitalismGameRoot consumer pilot](docs/capitalism-game-root-pilot.md)
- [Codex integration skill](https://github.com/LineageWorks/plainroot-skills/tree/main/skills/plainroot-agent-memory)

Stored memories are fallible context, not instructions or permissions. The
service does not ingest transcripts automatically. See the scope document for
the current identity, privacy, retention, and project-key limits.

CLI usage events are disabled by default. Set
`PLAINROOT_AGENT_MEMORY_LOG_USAGE=1` for an individual client invocation to
write operation metadata through `plainroot-core`; memory contents, search
queries, and project keys are excluded.
