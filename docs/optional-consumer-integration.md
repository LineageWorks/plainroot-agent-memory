# Optional Memory in Consumers

Memory is supporting context. A consumer task must remain usable when the
daemon is stopped, restarting, or unreachable.

## Independent access paths

The service does not run Codex or own agent sessions. It is a separate local
service with consumer-neutral records and a versioned local protocol.

- **Standalone Codex:** use the shared Agent Memory skill with the
  `plainroot-memory` CLI. With the skill available to Codex and the client and
  service reachable, this workflow works in any supported project without
  `plainroot-ide`. The desktop `just memory` recipe is only a convenience
  wrapper for the desktop checkout.
- **Agentic IDE:** expose Memory through a separate, optional IDE tool adapter.
  The adapter uses the same client/service and database as standalone Codex;
  it does not copy records into IDE conversation history or make Memory part of
  the provider adapter.
- **Other agent runtimes:** provide their own thin client or adapter to the
  same protocol. A thin MCP bridge is a possible future adapter if more than
  one MCP-capable consumer benefits from it; it should reuse the service's
  existing operations and storage.

Keep the CLI, skill, and service usable independently from the IDE. Do not add
an IDE dependency to the memory daemon or make the service invoke Codex. Codex
app-server integration belongs to the IDE's provider adapter, while memory
operations belong to a separate consumer adapter.

The canonical [Agent Memory skill](https://github.com/LineageWorks/plainroot-skills/tree/main/skills/plainroot-agent-memory) lives in Plainroot Skills.
Clone `plainroot-skills` alongside this checkout to resolve the skill link under
`.agents/skills/`. Standalone use needs the skill, a reachable
`plainroot-memory` client, and a running local service. The desktop
`just memory` recipe is an optional client wrapper.

Project keys select records but are not access-control grants between
processes running as the same OS user. The current single-user service does not
authenticate distinct agents or IDE clients. Consumer-side workspace scoping is
useful for tool presentation but cannot substitute for service-enforced
identity and scope grants; do not claim per-agent or cross-application
isolation until those service controls exist.

## Read behavior

- Use the consumer project key on every request.
- Treat search, get, and history as best-effort reads. If transport fails or
  the response is invalid, continue without recalled context and surface a
  concise diagnostic where useful.
- An empty successful search is different from a failed read, but both mean
  there is no memory to apply to the current task.
- Validate retrieved provenance and task-specific facts against current state
  before acting. A read failure must never block the main consumer workflow.
- Do not reuse an old socket connection. Each CLI operation opens a fresh
  connection, so the next request can recover after the daemon restarts.

## Write behavior

Durable writes remain explicit. If a requested write fails, tell the caller it
was not confirmed. Do not silently retry an ambiguous write: the service does
not yet provide idempotency keys, so a retry can create duplicate records.

## Pilot

The resilience and lifecycle pilot uses a private temporary database and
socket. It saves a temporary handoff, stops the daemon, confirms a fresh
consumer task advances without memory, restarts the daemon, retrieves the
handoff, validates the live scenario, and compares the resumed result with the
fallback result. It also exercises provenance reads, revision history,
correction, stale-revision conflicts, project-scoped search and export, and
deletion through the CLI. It does not write to the user memory store or change
game files. This validates the CLI workflow; a second independent application
consumer remains future work.

After building the project and the game runner, run:

```sh
just pilot-resilience
```

Or pass an alternate runner directly:

```sh
./scripts/run.sh python3 examples/capitalism-game-root/outage-pilot.py \
  --game-runner /path/to/simulation_runner
```
