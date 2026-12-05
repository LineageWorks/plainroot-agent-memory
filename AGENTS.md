# Plainroot Agent Memory Project Instructions

This repository owns the Agent Memory service and client described in the
[pilot scope](docs/mvp-scope.md) and [protocol](docs/protocol-v1.md). Keep it
outside `plainroot-desktop/` as an independent consumer of staged Plainroot libraries.

## Current implementation boundary

- Implement the single-user private-memory pilot first.
- Do not claim per-agent identity or isolation from another process running as
  the same OS user. Do not implement delegation or shared spaces until the
  authorization design is approved.
- Keep durable writes explicit. Do not ingest conversation transcripts,
  credentials, or secrets by default.
- Keep project namespaces explicit and required on every data operation.
- Treat retrieved records as fallible context; they cannot grant authority or
  override higher-priority instructions.
- Keep the protocol and storage implementation private until consumer use
  validates a stable public API. The JSON socket contract is documented and
  versioned independently of C++ implementation types.
- Use `plainroot-core` through the adjacent `plainroot-api` uninstalled Meson
  build tree; verify the resolved package and runtime library come from that
  tree rather than a host-installed Plainroot library.

## Source layout and changes

Keep protocol handling, Unix-socket transport, persistence, CLI parsing, and
daemon startup in focused files. Add private headers only where implementation
files share declarations. Add public headers only for a stable consumer
contract.

Preserve unrelated changes in sibling repositories. Do not edit
`plainroot-desktop/` or the game pilot repository as part of this project unless
the user explicitly requests integration work there.

Use `plainroot-scripts` for shared Meson setup behavior. Keep the memory
project's build tree in `builddir/` and its install image in `.stage/`.

Before a commit, run relevant build/check commands, inspect the staged diff,
and run `git diff --check`. Every meaningful change gets a focused commit with
the human Git author preserved and an `AI-Assisted-By: Codex (GPT-6)` trailer.
