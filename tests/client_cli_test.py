#!/usr/bin/env python3

import json
import os
import pathlib
import subprocess
import sys
import tempfile
import time


daemon, client = sys.argv[1:3]


template_env = os.environ.copy()
template_env.pop("XDG_RUNTIME_DIR", None)
template = subprocess.run(
    [client, "handoff-template"],
    check=False,
    capture_output=True,
    text=True,
    env=template_env,
)
if template.returncode != 0 or "Next action (one exact step" not in template.stdout:
    raise RuntimeError("handoff-template should work without a daemon or runtime directory")


def run_client(socket_path, *arguments):
    return subprocess.run(
        [client, "--socket", str(socket_path), *arguments],
        check=False,
        capture_output=True,
        text=True,
    )


with tempfile.TemporaryDirectory(prefix="plainroot-memory-cli-test-") as temp:
    root = pathlib.Path(temp)
    runtime = root / "runtime"
    data = root / "data"
    runtime.mkdir()
    data.mkdir()
    socket_path = runtime / "memory.sock"

    service = subprocess.Popen(
        [daemon, "--socket", str(socket_path), "--database", str(data / "memory.sqlite3")],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        for _ in range(100):
            if service.poll() is not None:
                raise RuntimeError("temporary memory daemon exited early")
            health = run_client(socket_path, "health")
            if health.returncode == 0:
                break
            time.sleep(0.025)
        else:
            raise RuntimeError("temporary memory daemon did not become ready")

        created = run_client(
            socket_path,
            "put",
            "--project",
            "plainroot-desktop",
            "--category",
            "finding",
            "--source-kind",
            "project-file",
            "--source-ref",
            "docs/memory-editor.md",
            "--content",
            "Memory handoff follows the editor source.",
        )
        if created.returncode != 0:
            raise RuntimeError(f"could not create test memory: {created.stderr}")

        second = run_client(
            socket_path,
            "put",
            "--project",
            "plainroot-desktop",
            "--category",
            "finding",
            "--source-kind",
            "agent-inferred",
            "--content",
            "Memory behavior must be verified.",
        )
        if second.returncode != 0:
            raise RuntimeError(f"could not create second test memory: {second.stderr}")

        search = run_client(
            socket_path,
            "search",
            "--project",
            "plainroot-desktop",
            "--query",
            "memory",
            "--category",
            "finding",
            "--source-kind",
            "project-file",
            "--compact",
        )
        if search.returncode != 0:
            raise RuntimeError(f"filtered compact search failed: {search.stderr}")
        matches = json.loads(search.stdout)
        if len(matches) != 1:
            raise RuntimeError("search filters did not restrict results")
        record = matches[0]
        if record["category"] != "finding" or record["source_kind"] != "project-file":
            raise RuntimeError("compact search omitted requested record metadata")
        if record["matched_in"] != ["content", "source_ref"]:
            raise RuntimeError("compact search did not explain its match fields")

        listing = run_client(
            socket_path,
            "list",
            "--project",
            "plainroot-desktop",
            "--category",
            "finding",
            "--source-kind",
            "project-file",
            "--compact",
        )
        if listing.returncode != 0 or len(json.loads(listing.stdout)) != 1:
            raise RuntimeError("filtered compact list returned an unexpected result")

        empty = run_client(
            socket_path,
            "search",
            "--project",
            "plainroot-desktop",
            "--query",
            "no-such-record",
            "--compact",
        )
        if empty.returncode != 0 or json.loads(empty.stdout) != []:
            raise RuntimeError("empty compact search must return a successful []")

        full = run_client(
            socket_path,
            "search",
            "--project",
            "plainroot-desktop",
            "--query",
            "memory",
            "--source-kind",
            "project-file",
        )
        if full.returncode != 0:
            raise RuntimeError(f"default full search failed: {full.stderr}")
        if "content" not in json.loads(full.stdout)["result"]["memories"][0]:
            raise RuntimeError("default full search output changed unexpectedly")
    finally:
        service.terminate()
        try:
            service.wait(timeout=5)
        except subprocess.TimeoutExpired:
            service.kill()
            service.wait()

print("memory CLI compact filters: ok")
