#!/usr/bin/env python3
"""Paired recall experiment using only an isolated Memory service and local inference."""

import argparse
import hashlib
import json
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time
from urllib.request import ProxyHandler, Request, build_opener


PROJECT = "plainroot-ide-pilot"
MODES = ("repo", "handoff", "memory")
SEEDS = (117, 229, 431)
MAX_TURNS = 4
DEADLINE_SECONDS = 90
MODEL = "plainroot-memory-pilot"


def emit(row):
    print(json.dumps(row, sort_keys=True), flush=True)


def memory_command(client, socket, operation, *arguments):
    command = [client, "--socket", socket, operation, *arguments]
    return subprocess.run(command, capture_output=True, text=True, timeout=5, check=False)


def seed_memory(client, socket, tasks):
    for task in tasks:
        result = memory_command(client, socket, "put", "--project", PROJECT, "--category", "handoff",
                                "--source-kind", "project-file", "--source-ref", task["source"],
                                "--content", task["handoff"])
        result.check_returncode()


def memory_hint(client, socket, task):
    result = memory_command(client, socket, "search", "--project", PROJECT, "--query", task["query"],
                            "--limit", "1", "--compact")
    if result.returncode != 0:
        return None, "unavailable"
    rows = json.loads(result.stdout)
    if not rows:
        return None, "miss"
    result = memory_command(client, socket, "get", "--project", PROJECT, "--id", str(rows[0]["id"]))
    if result.returncode != 0:
        return None, "unavailable"
    record = json.loads(result.stdout)["result"]["memory"]
    return (record["content"], record["source_ref"]), "found"


def field_schema(name, properties):
    return {"type": "object", "properties": {name: properties}, "required": [name],
            "additionalProperties": False}


def trial(args, socket, tasks, task, mode, seed):
    started = time.monotonic()
    lookup = "unused"
    hint = None
    if mode == "handoff":
        hint = (task["handoff"], task["source"])
    elif mode in ("memory", "unavailable"):
        hint, lookup = memory_hint(args.client, socket, task)
    lookup_ms = round((time.monotonic() - started) * 1000, 2)
    question = f"Question: {task['question']}"
    if hint:
        question += f"\nHandoff to verify: {hint[0]}\nSuggested source: {hint[1]}"
    paths = sorted(tasks["files"])
    files_read = []
    input_tokens = output_tokens = corrections = load_ns = 0
    answer = evidence = ""

    def infer(prompt, schema):
        nonlocal input_tokens, output_tokens, load_ns
        payload = {
            "model": MODEL, "messages": [{"role": "user", "content": prompt}],
            "stream": False, "format": schema, "keep_alive": 0,
            "options": {"seed": seed, "temperature": 0.15, "num_predict": 36, "num_ctx": 1024,
                        "num_thread": 4, "num_gpu": 0},
        }
        request = Request(f"http://127.0.0.1:{args.port}/api/chat", json.dumps(payload).encode(),
                          {"Content-Type": "application/json"})
        remaining = DEADLINE_SECONDS - (time.monotonic() - started)
        if remaining <= 0:
            return {}
        try:
            with args.http.open(request, timeout=remaining) as reply:
                response = json.load(reply)
        except TimeoutError:
            return {}
        input_tokens += response["prompt_eval_count"]
        output_tokens += response["eval_count"]
        load_ns += response["load_duration"]
        try:
            value = json.loads(response["message"]["content"])
        except json.JSONDecodeError:
            return {}
        return value if isinstance(value, dict) else {}

    for _ in range(MAX_TURNS // 2):
        choices = {index: path for index, path in enumerate(paths, 1) if path not in files_read}
        listing = "\n".join(f"{index}: {path}" for index, path in choices.items())
        select = f"{question}\nSelect the one current source file to open.\n{listing}"
        selected = infer(select, field_schema("file", {"type": "integer", "enum": list(choices)})).get("file")
        if type(selected) is not int or selected not in choices:
            corrections += 1
            continue
        source = choices[selected]
        files_read.append(source)
        verify = (f"Question: {task['question']}\nRead {source}\n{tasks['files'][source]}\n"
                  "In answer, give the short exact value from this file. If this file is insufficient or "
                  "superseded, return insufficient as the value.")
        value = infer(verify, field_schema("answer", {"type": "string"})).get("answer")
        if isinstance(value, str) and value.strip() and value.strip().casefold() != "insufficient":
            answer, evidence = value.strip(), source
            break
        corrections += 1

    row = {
        "task": task["key"], "mode": mode, "seed": seed, "answer": answer,
        "evidence": evidence, "reads": files_read, "lookup": lookup, "lookup_ms": lookup_ms,
        "elapsed_ms": round((time.monotonic() - started) * 1000, 2), "load_ms": round(load_ns / 1e6, 2),
        "uncached_input_tokens": input_tokens, "cached_input_tokens": 0, "output_tokens": output_tokens,
        "corrections": corrections,
    }
    row["correct"] = answer == task["answer"] and evidence == task["source"]
    emit(row)
    return row


def summarize(rows):
    modes = {mode: [row for row in rows if row["mode"] == mode] for mode in MODES}
    scores = {mode: sum(row["correct"] for row in cases) for mode, cases in modes.items()}
    fields = ("uncached_input_tokens", "cached_input_tokens", "output_tokens", "elapsed_ms",
              "load_ms", "lookup_ms", "corrections")
    measurements = {mode: {field: median(row[field] for row in cases) for field in fields}
                    for mode, cases in modes.items()}
    comparable = {(row["task"], row["seed"]): row for row in modes["handoff"]}
    paired = [(row, comparable[(row["task"], row["seed"])]) for row in modes["memory"]]
    wins = {}
    for field in ("uncached_input_tokens", "elapsed_ms"):
        gains = [(file[field] - recall[field]) / file[field] for recall, file in paired if file[field]]
        wins[field] = {"median_gain": round(median(gains), 4),
                      "wins": sum(gain > 0 for gain in gains)}
    no_regression = all(not file["correct"] or recall["correct"] for recall, file in paired)
    policy = scores["memory"] >= 8 and no_regression and all(
        row["lookup"] == "found" for row in modes["memory"])
    adopt = policy and any(value["median_gain"] >= 0.15 and value["wins"] >= 6 for value in wins.values())
    fallback = [row for row in rows if row["mode"] == "unavailable"]
    emit({"summary": measurements, "correct": scores, "paired_memory_vs_handoff": wins,
          "missing_service_correct": sum(row["correct"] for row in fallback),
          "memory_lookup_misses": sum(row["lookup"] != "found" for row in modes["memory"]),
          "adopt_ide_adapter": adopt})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, required=True)
    parser.add_argument("--daemon", type=Path, required=True)
    parser.add_argument("--port", type=int, default=11434)
    parser.add_argument("--preflight", action="store_true", help="verify recall and fallback without inference")
    args = parser.parse_args()
    args.client = args.client.resolve(strict=True)
    args.daemon = args.daemon.resolve(strict=True)
    args.http = build_opener(ProxyHandler({}))
    raw_fixture = Path(__file__).with_name("ide-recall-tasks.json").read_bytes()
    fixture = json.loads(raw_fixture)
    tasks = fixture["tasks"]
    emit({"model": MODEL, "fixture_sha256": hashlib.sha256(raw_fixture).hexdigest(),
          "cache_policy": "unload after each request", "seeds": SEEDS})
    rows = []
    with tempfile.TemporaryDirectory(prefix="pr-memory-") as scratch:
        socket = Path(scratch) / "memory.sock"
        for task in tasks:
            if memory_hint(args.client, socket, task) != (None, "unavailable"):
                raise RuntimeError("missing service must yield a distinct read failure")
            if not args.preflight:
                rows.append(trial(args, socket, fixture, task, "unavailable", SEEDS[0]))
        with subprocess.Popen([args.daemon, "--socket", socket, "--database", Path(scratch) / "test.db"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as daemon:
            try:
                for attempt in range(100):
                    if daemon.poll() is not None:
                        raise RuntimeError("disposable memory daemon exited")
                    if memory_command(args.client, socket, "health").returncode == 0:
                        break
                    time.sleep(0.02)
                else:
                    raise RuntimeError("disposable memory daemon never became ready")
                seed_memory(args.client, socket, tasks)
                for task in tasks:
                    if memory_hint(args.client, socket, task) != ((task["handoff"], task["source"]), "found"):
                        raise RuntimeError("memory and handoff contain different evidence")
                if args.preflight:
                    emit({"preflight": "paired fixture, optional service, and bounded recall verified"})
                    return
                for repetition, seed in enumerate(SEEDS):
                    for index, task in enumerate(tasks):
                        start = (repetition + index) % len(MODES)
                        for mode in MODES[start:] + MODES[:start]:
                            rows.append(trial(args, socket, fixture, task, mode, seed))
            finally:
                daemon.terminate()
    summarize(rows)


if __name__ == "__main__":
    main()
