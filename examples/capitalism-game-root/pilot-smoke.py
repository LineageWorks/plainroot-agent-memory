#!/usr/bin/env python3
"""Check game JSONL and memory persistence without changing game files."""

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
            with GameSession(args.game_runner) as session:
                first = session.request("status")
            marker = first["state_hash"][:16]
            daemon_process = start_daemon(args.daemon, args.client, socket_path, database_path, log_path)
            run_client(
                args.client, socket_path, "put", "--project", "capitalism-game-root",
                "--category", "handoff",
                "--content", f"Pilot handoff {marker}: tick={first['tick']} hash={first['state_hash']}",
                "--source-kind", "agent-inferred", "--source-ref", "simulation_runner status",
            )
            stop_daemon(daemon_process)
            daemon_process = start_daemon(args.daemon, args.client, socket_path, database_path, log_path)
            search = run_client(args.client, socket_path, "search", "--project", "capitalism-game-root", "--query", marker)
            if not any(marker in item.get("content", "") for item in search.get("result", {}).get("memories", [])):
                raise RuntimeError("handoff was not searchable after daemon restart")
            with GameSession(args.game_runner) as session:
                second = session.request("status")
            if second["state_hash"] != first["state_hash"]:
                raise RuntimeError("fresh game processes did not reproduce the same initial state")
            print("PASS: game JSONL status read in two fresh processes")
            print("PASS: project handoff survived memory-daemon restart")
            print("PASS: game processes began from the same deterministic state")
    finally:
        stop_daemon(daemon_process)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.TimeoutExpired, json.JSONDecodeError) as error:
        raise SystemExit(f"pilot smoke failed: {error}")
