"""Shared process helpers for the CapitalismGameRoot pilot examples."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import time


PROJECT_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GAME_RUNNER = (
    Path.home() / "Projects" / "Games" / "CapitalismGameRoot"
    / "build" / "simulation_runner"
)


def require_executables(parser: argparse.ArgumentParser, binaries: tuple[Path, ...]) -> None:
    for binary in binaries:
        if not binary.is_file() or not os.access(binary, os.X_OK):
            parser.error(f"executable not found or not executable: {binary}")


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


def optional_search(client: Path, socket_path: Path, project: str,
                    query: str) -> tuple[list[dict] | None, str | None]:
    """Return no memories when an optional service read cannot complete."""
    try:
        response = run_client(
            client, socket_path, "search", "--project", project,
            "--query", query,
        )
    except (OSError, RuntimeError, subprocess.TimeoutExpired,
            json.JSONDecodeError) as error:
        return None, str(error)

    memories = response.get("result", {}).get("memories")
    if not isinstance(memories, list):
        return None, "memory service returned an invalid search result"
    return memories, None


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
            details = log_path.read_text(encoding="utf-8").strip()
            suffix = f": {details}" if details else ""
            raise RuntimeError(f"memory daemon exited{suffix}")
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


class GameSession:
    def __init__(self, runner: Path):
        self.process = subprocess.Popen(
            [str(runner), "--jsonl"], stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            text=True, bufsize=1,
        )
        self.commands: list[str] = []

    def request(self, command: str) -> dict:
        if self.process.poll() is not None:
            raise RuntimeError("game runner exited during the session")
        assert self.process.stdin is not None and self.process.stdout is not None
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()
        ready, _, _ = select.select([self.process.stdout], [], [], 10)
        if not ready:
            raise RuntimeError(f"game runner timed out on command: {command}")
        line = self.process.stdout.readline()
        if not line:
            raise RuntimeError(f"game runner closed output on command: {command}")
        response = json.loads(line)
        self.commands.append(command)
        if not response.get("ok") or response.get("schema_version") != 1:
            raise RuntimeError(f"game command failed ({command}): {response}")
        return response

    def close(self) -> None:
        if self.process.poll() is None:
            try:
                self.request("/quit")
            except (OSError, RuntimeError, json.JSONDecodeError):
                self.process.kill()
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=5)
            raise RuntimeError("game runner did not stop")

    def __enter__(self) -> "GameSession":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()
