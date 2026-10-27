# CapitalismGameRoot Memory Pilot

**Status:** validation plan; no changes to the game project are included.

## Purpose

Validate that a concise, project-scoped memory helps an agent resume a game
analysis task in a later process. The pilot tests the memory service as an
optional context source. It does not change simulation state persistence,
game rules, or the game's agent protocol.

The consumer is `/home/alexin/Projects/Games/CapitalismGameRoot/`. Its public
agent interface is `simulation_runner --jsonl`: one command per input line and
one versioned JSON response per command. Queries and actions use the same
interface as a human player. The service project must not edit that consumer
without a separate request to do so.

## Scope key and record shape

Use the stable project key `capitalism-game-root` for this consumer, including
when it is opened from another working directory. Do not derive the key from a
checkout path or Git remote.

For the first trial, use only a small number of explicit records:

- `decision`: a user-approved strategy choice and its reason.
- `handoff`: where a multi-session investigation stopped and what observation
  to inspect next.
- `fact`: a verified game rule or CLI behavior, with a source reference.

Store concise prose with provenance. Do not store save files, full JSONL logs,
credentials, or inferred facts as if the user had confirmed them. Memory text is
advisory; an agent must check current observations and use only documented game
commands.

## Controlled workflow

The repository includes two black-box workflows. `pilot-smoke.py` checks the
JSONL and daemon-restart wiring. `controlled-pilot.py` compares a fresh
discovery against a memory-assisted handoff for a deterministic chair-pricing
task. Both use a private temporary database and remove it on exit. Neither
modifies the game directory or writes into the user's normal memory store.

Run either after building the memory project and game runner:

```sh
./scripts/run.sh python3 examples/capitalism-game-root/pilot-smoke.py
./scripts/run.sh python3 examples/capitalism-game-root/controlled-pilot.py
```

Pass `--game-runner PATH` if the game executable is outside its default build
location.

The controlled pilot defaults to 10,000 total simulation ticks and advances
100 ticks per command. It reads `status` after each advancement, producing 100
checkpoints. `--ticks` can lower the total for a shorter run, up to a hard
10,000-tick maximum; `--tick-step` selects the advancement/checkpoint interval.
The total must be divisible by the step. At each checkpoint the scripted policy
holds the chair price at 130. It does not adapt the price, so this cadence
measures handoff and state inspection rather than adaptive strategy quality.

### Recorded 10,000-tick comparison

The controlled run started from state hash `93cf5dc4d2211844`, stored its
handoff in a temporary database, restarted the daemon, then compared two fresh
game processes. Both kept the chair price at 130 and advanced in 100-tick
steps, checking status at each of 100 checkpoints.

| Run | Discovery/verification queries | Game commands | Checkpoints | Net profit | Units sold |
| --- | ---: | ---: | ---: | ---: | ---: |
| No memory | 2 | 204 | 100 | 99373 | 3322 |
| Memory-assisted | 1 | 203 | 100 | 99373 | 3322 |

Both runs ended at tick 10,000 with state hash `afa118fd8efaa206`; every
checkpoint hash and reported result matched. The remembered factory and module
were checked against current observations before changing the price. The
handoff avoided one discovery query. This fixed-price scripted comparison
measures continuity and checkpoint inspection; it does not test adaptive
pricing or establish that an LLM agent makes better decisions with memory.

### Fresh-agent handoff comparison

Two isolated GPT-6 Luna agent contexts then ran the same task. The temporary
handoff was retrieved with `plainroot-memory get` after restarting the daemon;
the no-memory agent received no handoff. GPT-5 Luna was not available in the
delegation environment. The daemon was stopped and the temporary database was
deleted after the comparison.

Both agents started from hash `93cf5dc4d2211844`, set the price to 130, advanced
in 100-tick steps, and checked status after each step. Both reached tick 10,000
with final hash `afa118fd8efaa206`, net profit `99373`, and 3322 units sold.
The memory-assisted agent verified the remembered factory, module, and price
with one `factory 3` query. It reported 203 game commands. The no-memory agent
reported 208, including `/help`, `factories`, `recipes`, and two extra final
verification queries. Its detailed metrics were recorded at six sample
checkpoints, though it checked the expected tick after all 100 advances. The
full scripted comparison above checks all checkpoint hashes and metrics.

This single paired run suggests that the handoff was accurate and reduced
repeated discovery for this task. It is preliminary evidence: the agents used a
fixed price policy, and the command-count difference also reflects extra
exploration by the no-memory agent. It does not establish a general improvement
in agent decision quality.

1. Choose one bounded task with a visible outcome, such as investigating how a
   sale-price change affects chair sales in a fixed scenario.
2. Record the scenario, initial observations, task prompt, policy, action trace,
   final outcome, and `state_hash`. Keep game saves and memory data separate.
3. Run a baseline in a fresh `simulation_runner --jsonl` process without
   retrieving memory. Use a scripted policy or a fixed prompt and record its
   actions and results.
4. Create one concise handoff or decision through an explicit
   `plainroot-memory put --project capitalism-game-root ...` operation. Restart
   the game process; for the persistence check, also restart the memory daemon.
5. Repeat the same task and policy in a fresh game process. Retrieve only
   `capitalism-game-root` records relevant to the task, inspect provenance, and
   let the agent decide whether the memory applies to the current observation.
6. Repeat each condition enough times to separate memory usefulness from
   stochastic agent choices. The deterministic game state and action trace
   allow the simulation result to be compared exactly when the policy is
   scripted; they do not make an LLM policy deterministic.
7. Inspect, correct, and delete the pilot record. Confirm that a memory-service
   outage still allows the game task to continue without memory.

## Measures

Keep service correctness separate from agent usefulness.

Service checks:

- A record remains available after daemon and game-process restarts.
- Search is restricted to `capitalism-game-root` and returns provenance.
- A stale or unrelated record can be rejected without changing the game.
- Correction, deletion, and service-unavailable behavior are understandable.

Usefulness measures:

- Whether the agent resumes at the right investigation step.
- Whether it avoids repeating completed analysis or an already rejected
  strategy.
- Whether the final outcome improves or reaches the same outcome with fewer
  actions, compared with the no-memory baseline.
- Whether retrieved context causes any incorrect action or stale assumption.

Do not treat a matching `state_hash` alone as success: it proves deterministic
simulation state, not that the recalled context helped.

## Acceptance gate

The pilot is useful only if a fresh process can retrieve an applicable,
provenance-bearing memory and use it to resume the bounded task without
introducing stale or incorrect actions. Preserve a no-memory comparison and
record negative results. Do not add automatic transcript ingestion, game-save
integration, agent identities, delegated scopes, or shared spaces as part of
this pilot.

When this plan is accepted for a real consumer integration, changes to the
game project should be made there as a separate, reviewable change.
