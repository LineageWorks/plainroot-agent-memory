# Plainroot Agent Memory Project Instructions

This repository is the implementation project for the proposal in the sibling
`short-term-mem/` directory. Keep it outside `plainroot-desktop/`; it is an
independent consumer of staged Plainroot libraries.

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
- Use `plainroot-core` through the adjacent desktop workspace's staged prefix;
  do not accidentally resolve a host-installed Plainroot library.

## Source layout and changes

Keep protocol handling, Unix-socket transport, persistence, CLI parsing, and
daemon startup in focused files. Add private headers only where implementation
files share declarations. Add public headers only for a stable consumer
contract.

Preserve unrelated changes in sibling repositories. Do not edit
`plainroot-desktop/` or the game pilot repository as part of this project unless
the user explicitly requests integration work there.

Before a commit, run relevant build/check commands, inspect the staged diff,
and run `git diff --check`. Every meaningful change gets a focused commit with
the human Git author preserved and an `AI-Assisted-By: Codex (GPT-6)` trailer.
