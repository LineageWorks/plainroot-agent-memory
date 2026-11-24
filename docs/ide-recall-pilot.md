# IDE recall pilot protocol

The comparison tests whether a bounded Memory lookup improves continuation
enough to justify an optional IDE adapter. It uses a synthetic repository
snapshot and the same local model for every run. The three task types are a
resumed callback race, an accepted design decision, and stale release guidance.
Each task has an authoritative file and one exact answer. Setup uses a private
temporary Memory database and socket.

Each arm receives the same task, instructions, file list, and read access.
The repository arm starts with the file list. The handoff arm receives that
task's checked-in note and source reference. The Memory arm receives an
identical note and source reference after one compact, project-scoped search
and a read of the selected record. Matching the note contents isolates the
effect of getting the context through Memory. The model must read the
authoritative file before submitting an answer.

Use three matched seed repetitions, rotating the three arms by task and
repetition. Start a fresh chat each time. Allow four model actions and 90
seconds per run. A model action either selects a numbered source file from
the full list or reads its contents and returns a short answer. One retry
can inspect another file after insufficient evidence. The first calibration
discarded an open-text tool envelope after the model repeatedly failed to
select files. The task corpus, matching, scoring, and adoption thresholds
are the same across all arms. Include all lookup and verification time in the wall time,
and report model load time separately. Unload the local runner after each
request to disable cross-request prefix reuse. Record uncached input,
cached input, output, corrections, read paths, retrieval misses, and answer
correctness. A correct result has both the exact answer and the authoritative
file. Run the unavailable-service fallback once for each task using the
first seed. Those runs are outside the adoption comparison.

Adopt an optional IDE adapter only if Memory answers at least eight of nine
tasks correctly, loses no correct handoff result in the paired comparisons,
and returns the expected bounded note for every case. It must also reduce
median uncached input tokens or elapsed time by at least 15 percent against
the matched handoff, with a reduction in at least six of nine pairs.
Otherwise keep the CLI and checked-in handoffs as the available workflows.

## Run the pilot

From the Agent Memory checkout, build the daemon and client against the
staged Plainroot SDK. The preflight exercises the actual CLI and socket.

```sh
./scripts/run.sh python3 examples/ide-recall-pilot.py --preflight \
  --client builddir/plainroot-memory --daemon builddir/plainroot-agent-memoryd
```

The full run uses the Qwen2.5-Coder 1.5B Q4_K_M model in Ollama with the
local name `plainroot-memory-pilot`. The GGUF SHA-256 is
`29d8c98fa6b098e200069bfb88b9508dc3e85586d20cba59f8dda9a808165104`.
Create that local model with `ollama create plainroot-memory-pilot -f Modelfile`
using the following template and the absolute GGUF path.

```text
FROM /path/to/model.gguf
TEMPLATE """{{ range .Messages }}<|im_start|>{{ .Role }}
{{ .Content }}<|im_end|>
{{ end }}<|im_start|>assistant
"""
PARAMETER stop "<|im_end|>"
```

Start the server on loopback in an isolated network namespace and run the
pilot in that same namespace. The pilot records one JSON row per trial and
one summary row.

```sh
./scripts/run.sh python3 examples/ide-recall-pilot.py \
  --client builddir/plainroot-memory --daemon builddir/plainroot-agent-memoryd
```

This protocol measures the local model and fixture. Hosted Codex inference,
prompt caching, and real user-task behavior are outside this run.
[Ollama model](https://ollama.com/library/qwen2.5-coder:1.5b)

## Results

The 2026-11-24 run completed all 27 paired trials and all three missing-service
trials. It used the fixture and protocol at Agent Memory `17eabc0`, four CPU
threads on an Intel Core i7-10510U, and the pinned GGUF above. The
`/api/version` response was `0.0.0`. The Ollama executable SHA-256 was
`570e42591c11b78d64606ba9d1dc055bf5f3a1cada5428014bfecf8869793f69`.
[Trial rows and summary](ide-recall-pilot-results.jsonl)

| Arm | Correct | Median uncached input | Median output | Median elapsed | Median corrections |
| --- | ---: | ---: | ---: | ---: | ---: |
| Repository discovery | 3/9 | 488 tokens | 33 tokens | 19.89 s | 1 |
| Checked-in handoff | 6/9 | 314 tokens | 18 tokens | 23.13 s | 0 |
| Bounded Memory recall | 6/9 | 314 tokens | 18 tokens | 22.21 s | 0 |

Each request set `keep_alive: 0`. The harness records zero cached input
for that configuration and uses the engine's returned prompt and output
counts. Memory found all nine notes with a median lookup time of 4.98 ms.
Eight of nine Memory and handoff pairs
matched on the answer, evidence, file reads, and both token counts. The
other Memory trial timed out on the stale-guidance task, while its handoff
counterpart reported the obsolete value. All arms failed the stale-guidance
task. The missing-service runs matched the corresponding repository runs
on answers, evidence, file reads, and token counts, including the same
two incorrect cases.

Memory had a zero percent median paired input reduction and a 4.74 percent
median paired elapsed-time reduction. The local trial missed both the
accuracy and efficiency thresholds for adoption. Keep Agent Memory
available as a standalone handoff tool and leave the IDE adapter deferred.
