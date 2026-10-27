#!/usr/bin/env python3
"""Compare fresh discovery with a memory-assisted game-task handoff."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import tempfile
import subprocess

from pilot_support import (
    DEFAULT_GAME_RUNNER, PROJECT_ROOT, GameSession, require_executables,
    run_client, start_daemon, stop_daemon,
)


PROJECT_KEY = "capitalism-game-root"
TASK_KEY = "chair-price-130"


def chair_sale(details: dict, module_id: int | None = None) -> tuple[dict, dict]:
    module = next(
        (item for item in details["modules"]
         if (module_id is None or item["id"] == module_id)
         and any(offer["product"] == "Chairs" for offer in item["sale_offers"])),
        None,
    )
    if module is None:
        raise RuntimeError("furniture factory has no matching chair sales module")
    offer = next(item for item in module["sale_offers"] if item["product"] == "Chairs")
    return module, offer


def discover(session: GameSession) -> dict:
    factories = session.request("factories")["data"]["factories"]
    factory = next((item for item in factories
                    if item["name"] == "Factory C - Furniture"), None)
    if factory is None:
        raise RuntimeError("could not find the furniture factory")
    details = session.request(f"factory {factory['id']}")["data"]
    module, offer = chair_sale(details)
    return {
        "factory_id": factory["id"], "factory_name": factory["name"],
        "module_id": module["id"], "module_name": module["name"],
        "product": "Chairs", "current_price": offer["unit_price"],
    }


def encode_handoff(initial_hash: str, discovery: dict) -> str:
    fields = {
        "version": 1, "task": TASK_KEY, "initial_hash": initial_hash,
        **discovery, "target_price": 130, "ticks": 500,
    }
    return "; ".join(f"{key}={value}" for key, value in fields.items())


def decode_handoff(content: str) -> dict:
    fields = dict(part.strip().split("=", 1) for part in content.split(";") if "=" in part)
    required = {
        "version", "task", "initial_hash", "factory_id", "factory_name",
        "module_id", "module_name", "product", "current_price", "target_price", "ticks",
    }
    if not required.issubset(fields) or fields["version"] != "1" or fields["task"] != TASK_KEY:
        raise RuntimeError("stored pilot handoff has an unsupported shape")
    for key in ("factory_id", "module_id", "current_price", "target_price", "ticks"):
        fields[key] = int(fields[key])
    return fields


def run_task(runner: Path, memory: dict | None) -> dict:
    with GameSession(runner) as session:
        initial = session.request("status")
        if initial["tick"] != 0:
            raise RuntimeError("task expected a fresh simulation at tick zero")
        if memory and initial["state_hash"] != memory["initial_hash"]:
            raise RuntimeError("handoff describes a different initial scenario")

        if memory:
            if memory["product"] != "Chairs":
                raise RuntimeError("handoff targets a different product")
            details = session.request(f"factory {memory['factory_id']}")["data"]
            if details["name"] != memory["factory_name"]:
                raise RuntimeError("remembered factory no longer matches current state")
            module, offer = chair_sale(details, memory["module_id"])
            if module["name"] != memory["module_name"] or offer["unit_price"] != memory["current_price"]:
                raise RuntimeError("remembered sale module or price is stale")
            discovery_queries = 1
            target_price, ticks = memory["target_price"], memory["ticks"]
        else:
            sale = discover(session)
            module_id = sale["module_id"]
            discovery_queries = 2
            target_price, ticks = 130, 500
            offer_price = sale["current_price"]
            if offer_price != 120:
                raise RuntimeError("pilot expected the default chair price of 120")

        if memory and offer["unit_price"] != 120:
            raise RuntimeError("pilot expected the default chair price of 120")
        if memory:
            module_id = memory["module_id"]
        session.request(f"price {module_id} Chairs {target_price}")
        session.request(f"tick {ticks}")
        final = session.request("status")
        commands = [item for item in session.commands if not item.startswith("/")]
        return {
            "commands": commands, "discovery_queries": discovery_queries,
            "initial_hash": initial["state_hash"], "final_hash": final["state_hash"],
            "tick": final["tick"], "data": final["data"],
        }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-runner", type=Path, default=DEFAULT_GAME_RUNNER)
    parser.add_argument("--daemon", type=Path, default=PROJECT_ROOT / "builddir" / "plainroot-agent-memoryd")
    parser.add_argument("--client", type=Path, default=PROJECT_ROOT / "builddir" / "plainroot-memory")
    args = parser.parse_args()
    require_executables(parser, (args.game_runner, args.daemon, args.client))

    daemon_process = None
    try:
        with tempfile.TemporaryDirectory(prefix="plainroot-memory-pilot-") as root:
            private = Path(root)
            socket_path, database_path, log_path = (
                private / "memory.sock", private / "memory.sqlite3", private / "daemon.log"
            )
            daemon_process = start_daemon(args.daemon, args.client, socket_path, database_path, log_path)
            with GameSession(args.game_runner) as session:
                initial = session.request("status")
                previous = discover(session)
            if previous["current_price"] != 120:
                raise RuntimeError("pilot expected the default chair price of 120")
            marker = initial["state_hash"]
            run_client(
                args.client, socket_path, "put", "--project", PROJECT_KEY,
                "--category", "handoff", "--content", encode_handoff(marker, previous),
                "--source-kind", "agent-inferred",
                "--source-ref", "simulation_runner --jsonl discovery session",
            )

            stop_daemon(daemon_process)
            daemon_process = start_daemon(args.daemon, args.client, socket_path, database_path, log_path)
            search = run_client(args.client, socket_path, "search", "--project", PROJECT_KEY, "--query", marker)
            records = search.get("result", {}).get("memories", [])
            record = next((item for item in records if marker in item.get("content", "")), None)
            if record is None:
                raise RuntimeError("handoff was not retrieved after daemon restart")
            memory = decode_handoff(record["content"])

            baseline = run_task(args.game_runner, memory=None)
            assisted = run_task(args.game_runner, memory=memory)
            if baseline["initial_hash"] != assisted["initial_hash"]:
                raise RuntimeError("comparison runs did not start from identical state")
            if baseline["final_hash"] != assisted["final_hash"] or baseline["data"] != assisted["data"]:
                raise RuntimeError("memory path changed the task outcome")

            company = baseline["data"]["companies"][0]
            print("Task: inspect Factory C chair sales, set price to 130, advance 500 ticks")
            print(f"Initial state hash: {baseline['initial_hash']}")
            print(f"No-memory run: 2 discovery queries, {len(baseline['commands'])} game commands")
            print(f"Memory-assisted run: 1 verification query, {len(assisted['commands'])} game commands")
            print(f"Both runs: tick={baseline['tick']}, net_profit={company['net_profit']}, units_sold={company['units_sold']}, final_state_hash={baseline['final_hash']}")
            print("Result: the handoff saved one discovery query; game outcomes matched exactly.")
            print("Limit: this deterministic scripted comparison does not measure LLM quality.")
    finally:
        stop_daemon(daemon_process)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.TimeoutExpired, json.JSONDecodeError) as error:
        raise SystemExit(f"controlled pilot failed: {error}")
