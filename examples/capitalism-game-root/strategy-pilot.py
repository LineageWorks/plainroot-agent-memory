#!/usr/bin/env python3
"""Compare fresh strategy discovery with a prior outcome stored as memory."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from pilot_support import (
    DEFAULT_GAME_RUNNER, PROJECT_ROOT, GameSession, require_executables,
    run_client, start_daemon, stop_daemon,
)


PROJECT_KEY = "capitalism-game-root"
TASK_KEY = "chair-recipe-selection"
INITIAL_HASH = "93cf5dc4d2211844"
FACTORY_ID = 3
MANUFACTURING_MODULE_ID = 13
TARGET_RECIPE_ID = 3
TICK_STEP = 100
HORIZONS = (10_000, 100_000)
RECIPES = {
    3: "Assemble chair",
    6: "Economy chair",
    7: "Express chair",
}
HISTORICAL_PROFITS = {
    10_000: {3: 79_393, 6: 64_235, 7: 3_400},
    100_000: {3: 811_393, 6: 659_942, 7: 48_400},
}


def inspect_scenario(session: GameSession) -> dict:
    status = session.request("status")
    if status["tick"] != 0 or status["state_hash"] != INITIAL_HASH:
        raise RuntimeError(
            "historical memory does not apply: default scenario start state changed"
        )

    catalog = session.request("recipes")["data"]["recipes"]
    chair_recipes = {
        recipe["id"]: recipe["name"]
        for recipe in catalog
        if any(output["product"] == "Chairs" for output in recipe["outputs"])
    }
    if any(chair_recipes.get(recipe_id) != name
           for recipe_id, name in RECIPES.items()):
        raise RuntimeError("historical memory does not match the current recipe catalog")

    factory = session.request(f"factory {FACTORY_ID}")["data"]
    if factory["name"] != "Factory C - Furniture":
        raise RuntimeError("historical memory does not match the furniture factory")
    module = next((item for item in factory["modules"]
                   if item["id"] == MANUFACTURING_MODULE_ID), None)
    sales = next((item for item in factory["modules"]
                  if item["type"] == "B2C sales"
                  and any(offer["product"] == "Chairs"
                          for offer in item["sale_offers"])), None)
    if module is None or module["name"] != "Chair production" or sales is None:
        raise RuntimeError("historical memory does not match the furniture production line")
    return {"initial_hash": status["state_hash"], "catalog": chair_recipes,
            "module_id": module["id"]}


def simulate_recipe(runner: Path, recipe_id: int, horizon: int) -> dict:
    with GameSession(runner) as session:
        scenario = inspect_scenario(session)
        if recipe_id not in scenario["catalog"]:
            raise RuntimeError(f"unknown chair recipe {recipe_id}")
        session.request(f"recipe {scenario['module_id']} {recipe_id}")

        checkpoints = []
        for expected_tick in range(TICK_STEP, horizon + 1, TICK_STEP):
            advanced = session.request(f"tick {TICK_STEP}")
            if advanced["data"].get("advanced") != TICK_STEP:
                raise RuntimeError(f"game advanced fewer than {TICK_STEP} ticks")
            status = session.request("status")
            if status["tick"] != expected_tick:
                raise RuntimeError(
                    f"expected checkpoint at tick {expected_tick}, got {status['tick']}"
                )
            company = status["data"]["companies"][0]
            checkpoints.append({
                "tick": status["tick"],
                "state_hash": status["state_hash"],
                "net_profit": company["net_profit"],
                "units_sold": company["units_sold"],
                "chairs_sold": status["data"]["sold_b2c"],
                "beams_sold": status["data"]["sold_b2b"],
            })
        commands = [item for item in session.commands if not item.startswith("/")]
        return {
            "recipe_id": recipe_id,
            "recipe_name": scenario["catalog"][recipe_id],
            "horizon": horizon,
            "initial_hash": scenario["initial_hash"],
            "final_hash": checkpoints[-1]["state_hash"],
            "net_profit": checkpoints[-1]["net_profit"],
            "units_sold": checkpoints[-1]["units_sold"],
            "chairs_sold": checkpoints[-1]["chairs_sold"],
            "beams_sold": checkpoints[-1]["beams_sold"],
            "checkpoints": checkpoints,
            "game_commands": len(commands),
        }


def baseline(runner: Path) -> dict[int, dict[int, dict]]:
    results = {}
    for horizon in HORIZONS:
        options = {
            recipe_id: simulate_recipe(runner, recipe_id, horizon)
            for recipe_id in RECIPES
        }
        winner = max(options.values(), key=lambda item: item["net_profit"])
        results[horizon] = {"options": options, "winner": winner}
    return results


def historical_memory() -> str:
    content = {
        "version": 1,
        "task": TASK_KEY,
        "scenario_initial_hash": INITIAL_HASH,
        "factory": "Factory C - Furniture",
        "module": "Chair production",
        "objective": "maximize net profit at the specified simulation horizon",
        "tick_step": TICK_STEP,
        "recommendation": TARGET_RECIPE_ID,
        "recipe_names": RECIPES,
        "observed_net_profit": HISTORICAL_PROFITS,
        "source_note": "Compare each stored result with current observations before using it.",
    }
    return json.dumps(content, sort_keys=True, separators=(",", ":"))


def read_memory(client: Path, socket_path: Path) -> dict:
    found = run_client(client, socket_path, "search", "--project", PROJECT_KEY,
                       "--query", TASK_KEY)
    records = found.get("result", {}).get("memories", [])
    record = next((item for item in records if item.get("category") == "decision"), None)
    if record is None:
        raise RuntimeError("stored recipe decision was not retrieved after daemon restart")
    memory = json.loads(record["content"])
    if (memory.get("version") != 1 or memory.get("task") != TASK_KEY
            or memory.get("scenario_initial_hash") != INITIAL_HASH
            or memory.get("tick_step") != TICK_STEP
            or memory.get("factory") != "Factory C - Furniture"
            or memory.get("module") != "Chair production"
            or memory.get("objective") !=
                "maximize net profit at the specified simulation horizon"
            or memory.get("recipe_names") != {
                str(recipe_id): name for recipe_id, name in RECIPES.items()
            }
            or memory.get("recommendation") != TARGET_RECIPE_ID):
        raise RuntimeError("stored decision is stale or has an unsupported shape")
    return memory


def memory_assisted(runner: Path, memory: dict) -> dict[int, dict]:
    results = {}
    for horizon in HORIZONS:
        expected = memory["observed_net_profit"].get(str(horizon))
        if expected is None:
            raise RuntimeError(f"stored decision lacks the {horizon}-tick result")
        expected_profit = expected.get(str(TARGET_RECIPE_ID))
        if expected_profit is None:
            raise RuntimeError("stored decision lacks its recommended recipe result")
        result = simulate_recipe(runner, TARGET_RECIPE_ID, horizon)
        if result["net_profit"] != expected_profit:
            raise RuntimeError(
                f"stored result is stale at {horizon} ticks: expected "
                f"{expected_profit}, observed {result['net_profit']}"
            )
        results[horizon] = result
    return results


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-runner", type=Path, default=DEFAULT_GAME_RUNNER)
    parser.add_argument("--daemon", type=Path,
                        default=PROJECT_ROOT / "builddir" / "plainroot-agent-memoryd")
    parser.add_argument("--client", type=Path,
                        default=PROJECT_ROOT / "builddir" / "plainroot-memory")
    args = parser.parse_args()
    require_executables(parser, (args.game_runner, args.daemon, args.client))

    daemon_process = None
    try:
        with tempfile.TemporaryDirectory(prefix="plainroot-memory-strategy-") as root:
            private = Path(root)
            socket_path = private / "memory.sock"
            database_path = private / "memory.sqlite3"
            log_path = private / "daemon.log"
            daemon_process = start_daemon(
                args.daemon, args.client, socket_path, database_path, log_path
            )

            without_memory = baseline(args.game_runner)
            run_client(
                args.client, socket_path, "put", "--project", PROJECT_KEY,
                "--category", "decision", "--content", historical_memory(),
                "--source-kind", "project-file",
                "--source-ref", "CapitalismGameRoot/RECIPE_EXPERIMENT.md",
            )
            stop_daemon(daemon_process)
            daemon_process = start_daemon(
                args.daemon, args.client, socket_path, database_path, log_path
            )
            memory = read_memory(args.client, socket_path)
            with_memory = memory_assisted(args.game_runner, memory)

            total_exploration_commands = sum(
                result["game_commands"]
                for horizon in HORIZONS
                for result in without_memory[horizon]["options"].values()
            )
            total_memory_commands = sum(
                result["game_commands"] for result in with_memory.values()
            )
            total_exploration_ticks = sum(HORIZONS) * len(RECIPES)
            total_memory_ticks = sum(HORIZONS)

            for horizon in HORIZONS:
                best = without_memory[horizon]["winner"]
                remembered = with_memory[horizon]
                if best["recipe_id"] != TARGET_RECIPE_ID:
                    raise RuntimeError(
                        f"current baseline disagrees with memory at {horizon} ticks"
                    )
                if best["checkpoints"] != remembered["checkpoints"]:
                    raise RuntimeError(
                        f"baseline and memory result diverged at {horizon} ticks"
                    )

            print("Task: choose the chair recipe with highest net profit")
            print(f"Checkpoint interval: {TICK_STEP} ticks")
            for horizon in HORIZONS:
                winner = without_memory[horizon]["winner"]
                print(
                    f"{horizon} ticks: both selected recipe {winner['recipe_id']} "
                    f"({winner['recipe_name']}), net_profit={winner['net_profit']}, "
                    f"chairs_sold={winner['chairs_sold']}, "
                    f"beams_sold={winner['beams_sold']}, "
                    f"final_hash={winner['final_hash']}"
                )
            print(
                f"No-memory discovery: {total_exploration_commands} game commands, "
                f"{total_exploration_ticks} simulation ticks across all candidates"
            )
            print(
                f"Memory-assisted verification: {total_memory_commands} game commands, "
                f"{total_memory_ticks} simulation ticks"
            )
            print(
                f"Saved: {total_exploration_commands - total_memory_commands} game "
                f"commands and {total_exploration_ticks - total_memory_ticks} ticks; "
                "every checkpoint of the selected strategy matched."
            )
            print(
                "Limit: scripted exhaustive discovery versus a recorded decision; "
                "this does not measure general LLM decision quality."
            )
    finally:
        stop_daemon(daemon_process)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.TimeoutExpired, json.JSONDecodeError) as error:
        raise SystemExit(f"strategy pilot failed: {error}")
