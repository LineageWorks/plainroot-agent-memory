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

The repository includes three black-box workflows. `pilot-smoke.py` checks the
JSONL and daemon-restart wiring. `controlled-pilot.py` compares a fresh
discovery against a memory-assisted handoff for a deterministic chair-pricing
task. `strategy-pilot.py` tests a saved recipe decision against fresh exhaustive
discovery at two simulation horizons. They use a private temporary database
and remove it on exit. None modifies the game directory or writes into the
user's normal memory store.

Run any workflow after building the memory project and game runner:

```sh
./scripts/run.sh python3 examples/capitalism-game-root/pilot-smoke.py
./scripts/run.sh python3 examples/capitalism-game-root/controlled-pilot.py
./scripts/run.sh python3 examples/capitalism-game-root/strategy-pilot.py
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

### Prior-outcome strategy comparison

`strategy-pilot.py` compares exhaustive no-memory recipe discovery with a
retrieved decision based on the recipe experiment in
`CapitalismGameRoot/RECIPE_EXPERIMENT.md`. The decision is written to a private
temporary memory database, the daemon is restarted, and the record is retrieved
before the memory-assisted run. Both paths use fresh game processes and check
the initial state hash and current recipe catalog. Simulation advances in
100-tick increments. The memory path verifies the selected outcome against the
stored evidence at both horizons.

| Horizon | Selected recipe | Net profit | Chairs sold | Beams sold | Final state hash |
| ---: | --- | ---: | ---: | ---: | --- |
| 10,000 ticks | Assemble chair (recipe 3) | 79,393 | 1,998 | 1,324 | `c2b82b4536c64627` |
| 100,000 ticks | Assemble chair (recipe 3) | 811,393 | 19,998 | 13,324 | `32aca4547929ef57` |

At both horizons, exhaustive discovery tried all three chair recipes and chose
recipe 3. The memory path tried only the recorded winner after checking the
scenario, recipe catalog, factory, and module. Every 100-tick checkpoint for
the selected recipe matched between paths. Across both horizons, no-memory
discovery used 6,624 game commands and 330,000 simulation ticks; memory-assisted
verification used 2,208 commands and 110,000 ticks. The memory path therefore
avoided two candidate runs per horizon in this scripted task.

This comparison tests retrieval and verification of prior outcome evidence,
including its persistence across a daemon restart. It compares a scripted
exhaustive policy with a scripted remembered choice; it does not measure LLM
decision quality, transfer to a changed scenario, or whether another task would
benefit from the same decision. The memory entry and all game processes were
temporary; the normal memory store and game saves were not used.

### Competition-pricing fresh-agent comparison

Two fresh GPT-6 Luna agents compared price choices in the game's separate
`recipe-competition` scenario. GPT-5 Luna was unavailable in the delegation
environment. The task was to maximize Standard Furniture's net profit after
10,000 ticks by setting its chair price to 100, 120, or 140. Each run started
from a fresh process at hash `bf41f0b0e2941279`; the agents advanced in 100-tick
steps and queried status after every step.

| Price | Standard Furniture net profit | Company units sold | Final state hash |
| ---: | ---: | ---: | --- |
| 100 | 83,160 | 3,998 | `3ff009f6920aadac` |
| 120 | 140,108 | 3,444 | `694dfd6023e91384` |
| 140 | 25,583 | 442 | `12f42fbef775b906` |

The no-memory agent ran all three candidates. The memory-assisted agent
rejected a deliberately stale record because its scenario hash did not match,
then accepted a record whose scenario, company, outlet, horizon, and candidate
prices matched its live observations. It ran only price 120 and reproduced the
stored profit, company units sold, and final hash. Both agents selected 120;
the saved decision reduced the search from three candidate runs to one.

The first memory fixture was itself inaccurate: it recorded the hash after the
price change as the initial hash and used market-wide chair sales in place of
the company's units sold. The first fresh memory agent rejected it and fell
back to exhaustive discovery. We corrected the temporary record from the
independent baseline results, restarted the daemon, and repeated the memory run
in a new agent context. The fixture and all records were removed after the
pilot. This is useful evidence that scenario and metric checks caught bad
memory, but the corrected memory run and baseline are one agent pair, not a
multi-task quality study.

### Early-victory fresh-agent comparison

A separate early-victory task used the default three-factory scenario, distinct
from the competition scenario above. The task was to set Factory A's wholesale
beam price to 700, 800, or 900 and reach the $1,000,000 net-profit victory
threshold in the fewest ticks, with a 10,000-tick limit. Before either agent
started, we stored the measured outcomes as a project-scoped decision, restarted
the temporary daemon, and retrieved the record. The two fresh GPT-6 Luna
agents then received the same task; the baseline received no memory.

| Beam price | Outcome | Terminal tick | Net profit | Company units sold | Final state hash |
| ---: | --- | ---: | ---: | ---: | --- |
| 700 | In progress at limit | 10,000 | 965,773 | 3,321 | `4e00179aed67186b` |
| 800 | Won | 9,110 | 1,000,005 | 3,025 | `8ee65309354560e7` |
| 900 | Won | 8,402 | 1,000,033 | 2,752 | `835ebb5df24add5b` |

Both fresh runs started at tick 0/hash `93cf5dc4d2211844`; Factory A's module 7
was the B2B `Wholesale beams` outlet, initially priced at 30. The no-memory
agent tested all three choices. The memory agent verified the recorded start
state and outcome policy, tested only price 900, and reached the same tick,
profit, unit count, and final hash. It advanced in 100-tick requests and checked
status after each; the victory condition stopped advancement at tick 8,402.

The baseline used 563 game commands across its three runs; the memory run used
171 commands, including the final partial advance. This is one deterministic
task pair in the default scenario. Along with the competition task, the pilot
now covers two scenario configurations and four distinct decisions, but does
not establish general agent-quality gains.

### Scripted controlled-pilot reproduction

On 2026-10-27, `controlled-pilot.py` was rerun with its default 10,000-tick
horizon and 100-tick checkpoints. The no-memory and memory-assisted runs again
started at `93cf5dc4d2211844` and ended at `afa118fd8efaa206`, with net profit
`99373`, 3322 units sold, and matching results at all 100 checkpoints. The
baseline used 204 game commands and two discovery queries; the memory run used
203 commands and one verification query.

This reproduction uses fresh game processes and a temporary memory database,
but the policy is scripted. It checks repeatability of the pilot and memory
handoff path; it is not an additional fresh-LLM-agent pair and does not add
evidence about general decision quality.

### Service outage and CLI lifecycle pilot

The resilience workflow is implemented by `outage-pilot.py` and run with
`just pilot-resilience`. It uses a private temporary database and socket. On
2026-10-27 it stopped the daemon after saving a temporary handoff, observed the
expected failed lookup, and advanced a fresh game process to tick 100 without
memory. After restarting the daemon, it retrieved the handoff, checked the
initial state hash, and reproduced the same checkpoint and final hash.

The same run used the CLI to verify provenance on retrieval, revision history,
correction, stale-revision rejection, export limited to one project, and
deletion. A second project could retrieve its own matching probe without the
first project seeing it. The run used only temporary records. This validates
the service and CLI fallback path; it does not yet validate a second independent
application integration or agent decision quality.

### Remaining validation

1. Repeat a decision task with multiple fresh-agent pairs and fixed prompts to
   see whether the savings recur and whether correctness remains stable.
2. Exercise the lifecycle and fallback contract in a second independent
   consumer application. The CLI pilot above does not establish that broader
   integration contract.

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
