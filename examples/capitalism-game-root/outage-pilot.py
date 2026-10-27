#!/usr/bin/env python3
"""Verify a consumer continues without memory and resumes after restart."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from lifecycle_checks import verify_cli_lifecycle
from pilot_support import (
    DEFAULT_GAME_RUNNER, PROJECT_ROOT, GameSession, optional_search,
    require_executables, run_client, start_daemon, stop_daemon,
)


PROJECT_KEY = "capitalism-game-root"
QUERY = "outage-resilience-pilot"
TICK_STEP = 100


def initial_state(runner: Path) -> dict:
    with GameSession(runner) as session:
        return session.request("status")


def advance_task(runner: Path, expected_hash: str | None) -> dict:
    with GameSession(runner) as session:
        initial = session.request("status")
        if expected_hash is not None and initial["state_hash"] != expected_hash:
            raise RuntimeError("remembered handoff does not match the live scenario")
        advanced = session.request(f"tick {TICK_STEP}")
        if advanced["data"].get("advanced") != TICK_STEP:
            raise RuntimeError("consumer task did not advance by the requested interval")
        final = session.request("status")
        if final["tick"] != TICK_STEP:
            raise RuntimeError("consumer task did not reach its expected checkpoint")
        return {
            "initial_hash": initial["state_hash"],
            "final_hash": final["state_hash"],
            "tick": final["tick"],
        }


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
        with tempfile.TemporaryDirectory(prefix="plainroot-memory-outage-") as root:
            private = Path(root)
            socket_path = private / "memory.sock"
            database_path = private / "memory.sqlite3"
            log_path = private / "daemon.log"
            initial = initial_state(args.game_runner)

            daemon_process = start_daemon(
                args.daemon, args.client, socket_path, database_path, log_path
            )
            run_client(
                args.client, socket_path, "put", "--project", PROJECT_KEY,
                "--category", "handoff",
                "--content", json.dumps({
                    "task": QUERY,
                    "initial_state_hash": initial["state_hash"],
                    "next_action": f"advance {TICK_STEP} ticks",
                }, separators=(",", ":")),
                "--source-kind", "agent-inferred",
                "--source-ref", "temporary outage pilot fixture",
            )
            stop_daemon(daemon_process)
            daemon_process = None

            memories, unavailable_reason = optional_search(
                args.client, socket_path, PROJECT_KEY, QUERY
            )
            if memories is not None:
                raise RuntimeError("memory read unexpectedly succeeded while daemon was stopped")

            fallback = advance_task(args.game_runner, expected_hash=None)
            if fallback["initial_hash"] != initial["state_hash"]:
                raise RuntimeError("fallback task started from a different scenario")
            print("PASS: memory lookup failed closed to no memory while the daemon was stopped")
            print(f"PASS: consumer task continued without memory to tick {fallback['tick']}")
            print(f"Unavailable diagnostic: {unavailable_reason}")

            daemon_process = start_daemon(
                args.daemon, args.client, socket_path, database_path, log_path
            )
            verify_cli_lifecycle(
                args.client, socket_path, PROJECT_KEY,
                "memory-isolation-probe", private / "export.jsonl",
            )
            memories, error = optional_search(
                args.client, socket_path, PROJECT_KEY, QUERY
            )
            if error is not None or memories is None or len(memories) != 1:
                raise RuntimeError(f"memory did not recover after daemon restart: {error}")
            memory = json.loads(memories[0]["content"])
            if memory.get("initial_state_hash") != initial["state_hash"]:
                raise RuntimeError("recovered handoff does not match the saved scenario")

            resumed = advance_task(
                args.game_runner, expected_hash=memory["initial_state_hash"]
            )
            if resumed != fallback:
                raise RuntimeError("memory-assisted recovery changed the consumer task result")
            print("PASS: daemon restart restored the explicitly saved handoff")
            print("PASS: resumed task matched the no-memory fallback state exactly")
            print("PASS: CLI lifecycle covered provenance, correction, history, export, and deletion")
            print("PASS: project searches and exports kept records isolated")
            print("Limit: this is a deterministic service-resilience check, not an agent-quality study")
    finally:
        stop_daemon(daemon_process)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.TimeoutExpired,
            json.JSONDecodeError, KeyError, TypeError) as error:
        raise SystemExit(f"outage pilot failed: {error}")
