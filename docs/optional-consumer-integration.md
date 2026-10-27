# Optional Memory in Consumers

Memory is supporting context. A consumer task must remain usable when the
daemon is stopped, restarting, or unreachable.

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
