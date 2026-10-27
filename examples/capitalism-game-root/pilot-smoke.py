#!/usr/bin/env python3
"""Black-box service/game interoperability smoke run; no game files are changed."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time


PROJECT_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GAME_RUNNER = (
    Path.home()
    / "Projects"
    / "Games"
    / "CapitalismGameRoot"
    / "build"
    / "simulation_runner"
)


def run_client(client: Path, socket_path: Path, *arguments: str) -> dict:
    result = subprocess.run(
        [str(client), "--socket", str(socket_path), *arguments],
        check=False,
        capture_output=True,
        text=True,
        timeout=5,
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr.strip() or "memory client failed")
    response = json.loads(result.stdout)
    if not response.get("ok"):
        raise RuntimeError(f"memory request failed: {response}")
    return response


def start_daemon(daemon: Path, client: Path, socket_path: Path,
                 database_path: Path, log_path: Path) -> subprocess.Popen:
    with log_path.open("a", encoding="utf-8") as log:
        process = subprocess.Popen(
            [str(daemon), "--socket", str(socket_path),
             "--database", str(database_path)],
            stdin=subprocess.DEVNULL,
            stdout=log,
            stderr=log,
            start_new_session=True,
        )
    for _ in range(50):
        if process.poll() is not None:
            raise RuntimeError(f"memory daemon exited; see {log_path}")
        try:
            run_client(client, socket_path, "health")
            return process
        except (OSError, RuntimeError, subprocess.TimeoutExpired):
            time.sleep(0.1)
    process.send_signal(signal.SIGTERM)
    process.wait(timeout=5)
    raise RuntimeError("memory daemon did not become ready")


def stop_daemon(process: subprocess.Popen | None) -> None:
    if process is None or process.poll() is not None:
        return
    process.send_signal(signal.SIGTERM)
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=5)
        raise RuntimeError("memory daemon did not stop after SIGTERM")
    if process.returncode != 0:
        raise RuntimeError(f"memory daemon exited with status {process.returncode}")


def run_game_session(runner: Path) -> dict:
    process = subprocess.Popen(
        [str(runner), "--jsonl"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        stdout, stderr = process.communicate("status\n/quit\n", timeout=15)
    except subprocess.TimeoutExpired as error:
        process.kill()
        process.communicate()
        raise RuntimeError("game runner did not complete its JSONL session") from error
    if process.returncode != 0:
        raise RuntimeError(stderr.strip() or "game runner failed")
    for line in stdout.splitlines():
        response = json.loads(line)
        if response.get("command") == "status" and response.get("ok"):
            if response.get("schema_version") != 1:
                raise RuntimeError("game runner returned an unsupported JSONL schema")
            if not isinstance(response.get("state_hash"), str):
                raise RuntimeError("game status omitted its state hash")
            return response
    raise RuntimeError("game runner did not return a successful status response")


def find_memory(responses: dict, marker: str) -> bool:
    memories = responses.get("result", {}).get("memories", [])
    return any(marker in memory.get("content", "") for memory in memories)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-runner", type=Path, default=DEFAULT_GAME_RUNNER)
    parser.add_argument(
        "--daemon", type=Path,
        default=PROJECT_ROOT / "builddir" / "plainroot-agent-memoryd",
    )
    parser.add_argument(
        "--client", type=Path,
        default=PROJECT_ROOT / "builddir" / "plainroot-memory",
    )
    arguments = parser.parse_args()
    for binary in (arguments.game_runner, arguments.daemon, arguments.client):
        if not binary.is_file() or not os.access(binary, os.X_OK):
            parser.error(f"executable not found or not executable: {binary}")

    daemon_process = None
    try:
        with tempfile.TemporaryDirectory(prefix="plainroot-memory-pilot-") as root:
            private_dir = Path(root)
            socket_path = private_dir / "memory.sock"
            database_path = private_dir / "memory.sqlite3"
            log_path = private_dir / "daemon.log"

            first_status = run_game_session(arguments.game_runner)
            first_hash = first_status["state_hash"]
            marker = first_hash[:16]
            content = (
                f"Pilot handoff marker {marker}: the fresh game session reported "
                f"tick {first_status['tick']} with state hash {first_hash}. "
                "Inspect the current status before taking an action."
            )

            daemon_process = start_daemon(
                arguments.daemon, arguments.client, socket_path,
                database_path, log_path,
            )
            run_client(
                arguments.client, socket_path, "put",
                "--project", "capitalism-game-root",
                "--category", "handoff",
                "--content", content,
                "--source-kind", "agent-inferred",
                "--source-ref", "simulation_runner --jsonl status",
            )
            stop_daemon(daemon_process)
            daemon_process = None

            daemon_process = start_daemon(
                arguments.daemon, arguments.client, socket_path,
                database_path, log_path,
            )
            search = run_client(
                arguments.client, socket_path, "search",
                "--project", "capitalism-game-root",
                "--query", marker,
            )
            if not find_memory(search, marker):
                raise RuntimeError("handoff was not searchable after daemon restart")

            second_status = run_game_session(arguments.game_runner)
            if second_status["state_hash"] != first_hash:
                raise RuntimeError("fresh game sessions did not reproduce the same state")

            print("PASS: game JSONL status was read in two fresh runner processes")
            print("PASS: project-scoped handoff survived a memory-daemon restart")
            print("PASS: both game sessions began from the same deterministic state")
            print("NOTE: this checks wiring and persistence, not agent usefulness")
    finally:
        stop_daemon(daemon_process)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.TimeoutExpired, json.JSONDecodeError) as error:
        raise SystemExit(f"pilot smoke failed: {error}")
