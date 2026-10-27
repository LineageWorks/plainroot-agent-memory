# Private-Memory Pilot Scope

**Status:** implementation boundary for the first vertical slice.

## Pilot consumer

The nominated pilot is `/home/alexin/Projects/Games/CapitalismGameRoot/`. Its
README documents a headless simulation runner with a versioned JSONL
agent-facing interface, deterministic state hashes, and repeatable scripted
agent tests. The pilot directory has no usable Git metadata at the time of
inspection. This project uses it as read-only context; integration changes
belong in that consumer only when separately requested.

## Implemented scope

- A local daemon and command-line client communicate through a Unix-domain
  socket using protocol version 1.
- The SQLite database belongs to this project and lives under the user's
  Plainroot XDG data directory.
- Every record belongs to an explicit project key. Keys are stable slugs chosen
  by the caller, rather than being inferred from a checkout path or Git remote.
- A record has a category, concise content, provenance kind/reference,
  timestamps, optional expiry, and a monotonically increasing revision.
- Supported operations are health, create, substring search, list, get,
  revision history, correction with optimistic revision checking, deletion, and
  JSONL export.
- The daemon checks Unix socket peer credentials and accepts only connections
  from its effective user. Socket and database files are private to that user.
- Expired records are excluded from reads and purged from the database.
- Durable writes are explicit client operations. No transcript capture occurs.

## Deliberate limits

There is one owner namespace for the local OS user. A `project` field is data
partitioning, not an authorization boundary between same-user processes. A
caller-supplied agent name would not prove identity, so the MVP does not accept
one as an authority claim.

Per-agent private memory, delegated task scopes, role presets, shared spaces,
coordinator authority, grant revocation, and remote transports are deferred.
They require a trusted agent launcher or orchestrator and an explicit
authorization model. This MVP makes no claim to protect records from hostile
processes running as the same user.

Search is bounded, case-insensitive substring matching, not semantic search.
Project keys are caller-selected slugs. Moving or renaming a project does not
change its key, but the service does not discover project identity.

## Privacy and lifecycle

- Do not save secrets or full transcripts.
- Keep source kind and source reference with each revision so agents can assess
  provenance.
- Treat agent-provided entries as untrusted context.
- Deleting a memory deletes its revision history. JSONL exports are separate
  files controlled by the caller and are not removed by the service.
- Expiry is applied at service startup and before each retrieval. Expiry is
  optional; define a default retention period only after the pilot demonstrates
  what records are useful.
- If the service is unavailable, the consumer continues without memory.

## Next validation

The CapitalismGameRoot pilots now cover four decisions across the default and
recipe-competition scenarios. A fresh-agent comparison showed that a verified
prior outcome can reduce a three-candidate search to one run, and another
confirmed rejection of stale scenario data. These deterministic trials do not
establish general LLM decision quality; they also exposed the need to validate
the exact state hash and per-company metrics before saving a result. Next,
repeat fresh-agent pairs and confirm a memory-service outage does not prevent a
consumer task from continuing. Keep game save/load state independent from this
service. Do not make the game a hard runtime dependency of the memory daemon.
