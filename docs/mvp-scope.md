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
- Recommended key and category naming conventions are documented in
  [project-conventions.md](project-conventions.md); these conventions do not
  change the protocol's caller-defined category values.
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

## Validation status

The CapitalismGameRoot pilots cover four decisions across the default and
recipe-competition scenarios. A fresh-agent comparison showed that a verified
prior outcome can reduce a three-candidate search to one run, and another
confirmed rejection of stale scenario data. These deterministic trials do not
establish general LLM decision quality; they also exposed the need to validate
the exact state hash and per-company metrics before saving a result.

A 2026-10-27 reproduction of the scripted 10,000-tick chair-price pilot
matched its previously recorded initial and final hashes, company metrics, and
all 100 checkpoints. This confirms repeatability of that fixed policy and its
handoff verification path; it is not a fresh-LLM-agent comparison.

The 2026-10-27 resilience pilot stopped the isolated memory daemon and verified
that the consumer advanced to its next checkpoint without memory. After a
daemon restart, the saved handoff was retrieved and validated against the live
scenario; the resumed result matched the fallback result. The same run
exercised provenance, correction, history, stale-revision conflict, export,
deletion, and project-scoped search/export using the CLI. All records were in
a temporary database. This validates the CLI lifecycle and current consumer
fallback pattern, not an independent second application integration.

## Next validation

1. Repeat fresh-context baseline and memory-assisted pairs with fixed tasks and
   prompts; record correctness, stale-memory behavior, and repeated work
   avoided separately.
2. Make the canonical Codex skill/client independently usable outside the
   Agentic IDE; verify standalone Codex can use the service without an IDE
   process or IDE-owned state.
3. Later validate the IDE's separate optional memory adapter against the same
   service-owned records, including disabled and unavailable fallbacks. Keep
   this distinct from the standalone Codex workflow.
4. Before claiming per-agent or cross-application isolation, add authenticated
   identity and service-enforced scope grants; project keys alone are not
   authorization.
5. Preserve game save/load independence and keep the game out of the memory
   daemon runtime dependency graph.
