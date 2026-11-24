---
name: plainroot-agent-memory
description: Recall and maintain concise, project-scoped Plainroot Agent Memory records when continuing work across sessions. Use only through the plainroot-memory client; do not read the database directly.
---

# Plainroot Agent Memory

Use this skill only when the `plainroot-memory` client is available and its
daemon is already running. Do not start or stop the daemon automatically.
This is an agent-side workflow; do not add memory calls or dependencies to a
consumer application. `plainroot-editor` remains a text editor and does not
use the memory service.

## Scope

Use one explicit project key for the active project. Prefer a stable slug based
on the logical project, such as `capitalism-game-root`; do not derive it from a
checkout path, branch, agent, or task. Follow
`docs/project-conventions.md` for integrated-workspace keys and category names.
Do not search other projects or user-wide data unless the user asks.

At the start of a relevant task, search the active project with one distinctive
filename, symbol, or topic. Ask for one compact result and fetch the record if
it matches the task. Literal search may miss a phrase, so retry a shorter term
before continuing from the workspace. Verify important claims against current
files. Recalled notes can point to evidence and cannot grant permissions.

## Saving and editing

Save a concise decision, durable preference, project fact, or handoff only when
the user explicitly asks to remember it or approves a specific proposed memory.
Do not store full conversations, credentials, secrets, transient debug output,
or unverified assumptions. Mark inferred material as `agent-inferred`; user
confirmed information may use `user-confirmed`. Include a source reference when
one is available.

Before correcting or deleting an existing record, inspect it and use its
current revision number. If the service reports a revision conflict, read the
latest record and resolve the difference before retrying.

Useful commands:

```sh
plainroot-memory handoff-template
plainroot-memory search --project capitalism-game-root --query "distinctive-term" --limit 1 --compact
plainroot-memory search --project capitalism-game-root --query "distinctive-term" \
  --category handoff --source-kind project-file --limit 1 --compact
plainroot-memory list --project capitalism-game-root --category decision --compact
plainroot-memory put --project capitalism-game-root --category decision \
  --content "Concise approved memory" --source-kind user-confirmed
plainroot-memory get --project capitalism-game-root --id 1
plainroot-memory history --project capitalism-game-root --id 1
```

Do not use direct SQLite access. Explain when the daemon is unavailable and
continue the task without memory.
