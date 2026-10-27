# Project Keys and Memory Categories

Use project keys and categories consistently so searches remain useful across
sessions and consumers. These are client conventions; the service validates
slug syntax but does not enforce a shared taxonomy.

## Project keys

A project key identifies a logical product or consumer workflow. It is required
on every record operation and partitions results, but it is not an access
control boundary between processes running as the same OS user. Choosing a key
is an agent-side organization decision; it does not make the target application
a memory client or add a runtime dependency.

Use a stable lowercase ASCII kebab-case slug of up to 80 bytes, preferably the
product or project name, for example `plainroot-desktop`,
`plainroot-agent-memory`, or `capitalism-game-root`. Do not derive it from a
checkout path, Git remote, branch, agent name, or task title. Moving a checkout
or renaming a repository does not require changing the key; preserve existing
keys unless an explicit migration is planned.

Use one key across sessions and branches for the same project. Use
`plainroot-desktop` for agent work on the desktop workspace, including its
editor source. This does not integrate Agent Memory into `plainroot-editor`:
the editor remains a text editor and does not call or depend on the memory
service. Give a separate consumer its own key when it has an independent
project lifecycle and body of decisions, as with `capitalism-game-root`. Do not
create a new key for each feature or task.

## Common categories

Categories are lowercase slugs with a maximum of 64 bytes. The service does not
restrict them to this list. Prefer these names and meanings for new records:

| Category | Use it for |
| --- | --- |
| `decision` | A durable choice, its reason, and when to reconsider it. |
| `finding` | A verified conclusion from source inspection, experiments, or debugging, with a source reference. |
| `fact` | A directly observed rule, value, or result that should remain distinguishable from an interpretation. |
| `procedure` | Repeatable steps and their expected result. |
| `preference` | A reusable choice explicitly confirmed by the user. |
| `incident` | Symptoms, reproduction, evidence, confirmed cause or uncertainty, and resolution. |
| `roundmap` | The current state and exact next action for an active multi-step effort. |
| `handoff` | A point-in-time restart note with branch, worktree state, checks, gaps, and next action. |

Use `finding` for new evidence-backed conclusions; keep `fact` for direct
observations that are useful as inputs to later reasoning. Use `roundmap` for a
maintained workstream state and `handoff` for a deliberate session boundary.
Avoid `note` when one of these categories fits. Existing records need not be
rewritten just to adopt these conventions.

`--category` filters are exact. A project that already uses another category
can keep it, but new records should use one consistent term for the same kind
of information. `source-kind` is separate provenance metadata; use the
service's supported values (`user-confirmed`, `agent-proposed`,
`agent-inferred`, `project-file`, or `prior-memory`) to describe where a record
came from.

## Record shape

Keep each record independently searchable and concise. Put current claims and
the next action in the content; use `source-ref` for paths, symbols, commits, or
other primary evidence rather than copying files or logs. Use an expiry for
temporary operational handoffs when one is appropriate. Retrieved records are
fallible context and must be checked against current project state.
