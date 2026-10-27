"""User-facing CLI checks for temporary memory lifecycle pilots."""

from __future__ import annotations

import json
from pathlib import Path
import subprocess

from pilot_support import run_client


def expect_client_error(client: Path, socket_path: Path, code: str,
                        *arguments: str) -> None:
    result = subprocess.run(
        [str(client), "--socket", str(socket_path), *arguments],
        check=False,
        capture_output=True,
        text=True,
        timeout=5,
    )
    if result.returncode == 0 or f'"code": "{code}"' not in result.stderr:
        raise RuntimeError(
            f"expected memory error {code}; got exit={result.returncode}: "
            f"{result.stderr.strip()}"
        )


def verify_cli_lifecycle(client: Path, socket_path: Path,
                         project: str, other_project: str,
                         export_path: Path) -> None:
    token = "lifecycle-namespace-probe"
    created = run_client(
        client, socket_path, "put", "--project", project,
        "--category", "fact", "--content", token,
        "--source-kind", "agent-inferred",
        "--source-ref", "temporary consumer lifecycle pilot",
    )["result"]["memory"]
    other = run_client(
        client, socket_path, "put", "--project", other_project,
        "--category", "fact", "--content", token,
        "--source-kind", "agent-inferred",
        "--source-ref", "temporary consumer lifecycle pilot",
    )["result"]["memory"]

    found = run_client(
        client, socket_path, "search", "--project", project,
        "--query", token,
    )["result"]["memories"]
    isolated = run_client(
        client, socket_path, "search", "--project", other_project,
        "--query", token,
    )["result"]["memories"]
    if [item["id"] for item in found] != [created["id"]]:
        raise RuntimeError("project-scoped search returned another project record")
    if [item["id"] for item in isolated] != [other["id"]]:
        raise RuntimeError("second project could not read its own record")

    read_back = run_client(
        client, socket_path, "get", "--project", project,
        "--id", str(created["id"]),
    )["result"]["memory"]
    if (read_back["source_kind"] != "agent-inferred"
            or read_back["source_ref"] != "temporary consumer lifecycle pilot"):
        raise RuntimeError("memory provenance did not survive retrieval")
    initial_history = run_client(
        client, socket_path, "history", "--project", project,
        "--id", str(created["id"]),
    )["result"]["revisions"]
    if len(initial_history) != 1 or initial_history[0]["revision"] != 1:
        raise RuntimeError("new memory did not expose its initial revision")

    revised_content = token + " corrected"
    corrected = run_client(
        client, socket_path, "correct", "--project", project,
        "--id", str(created["id"]), "--expected-revision", "1",
        "--content", revised_content,
    )["result"]["memory"]
    if corrected["revision"] != 2 or corrected["content"] != revised_content:
        raise RuntimeError("memory correction did not create revision 2")
    revisions = run_client(
        client, socket_path, "history", "--project", project,
        "--id", str(created["id"]),
    )["result"]["revisions"]
    if [item["revision"] for item in revisions] != [1, 2]:
        raise RuntimeError("correction history did not preserve both revisions")
    expect_client_error(
        client, socket_path, "conflict", "correct", "--project", project,
        "--id", str(created["id"]), "--expected-revision", "1",
        "--content", "stale correction",
    )

    export = subprocess.run(
        [str(client), "--socket", str(socket_path), "export", "--project",
         project, "--output", str(export_path)],
        check=False,
        capture_output=True,
        text=True,
        timeout=5,
    )
    if export.returncode != 0:
        raise RuntimeError(f"memory export failed: {export.stderr.strip()}")
    exported = [
        json.loads(line)
        for line in export_path.read_text(encoding="utf-8").splitlines()
    ]
    exported_probe = next(
        (item for item in exported if item["id"] == created["id"]), None
    )
    if exported_probe is None or exported_probe["content"] != revised_content:
        raise RuntimeError("export omitted the corrected project memory")
    if any(item["id"] == other["id"] for item in exported):
        raise RuntimeError("project export included another project record")

    run_client(
        client, socket_path, "delete", "--project", project,
        "--id", str(created["id"]), "--expected-revision", "2",
    )
    expect_client_error(
        client, socket_path, "not_found", "get", "--project", project,
        "--id", str(created["id"]),
    )
    remaining = run_client(
        client, socket_path, "search", "--project", project,
        "--query", token,
    )["result"]["memories"]
    other_remaining = run_client(
        client, socket_path, "search", "--project", other_project,
        "--query", token,
    )["result"]["memories"]
    if remaining or [item["id"] for item in other_remaining] != [other["id"]]:
        raise RuntimeError("delete crossed project boundaries or left the record visible")
