"""Exercise exports through the standalone CLI on a disposable service."""
from contextlib import ExitStack, contextmanager
import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time


daemon, client = sys.argv[1:]
project = ("paged-export-fixture", "large-export-fixture")


def cli(address, operation, *arguments):
    return subprocess.run([client, "--socket", str(address), operation, *arguments],
                          capture_output=True, text=True, timeout=12)


def put(address, key, contents):
    result = cli(address, "put", "--project", key, "--content", contents)
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)["result"]["memory"]["id"]


@contextmanager
def daemon_instance(root):
    private = root / "private"
    private.mkdir(mode=0o700, exist_ok=True)
    address = private / "daemon.sock"
    service = subprocess.Popen([daemon, "--socket", str(address),
                                "--database", str(private / "memory.sqlite3")])
    try:
        for _ in range(80):
            if service.poll() is not None:
                raise RuntimeError("disposable daemon stopped while starting")
            if address.is_socket() and cli(address, "health").returncode == 0:
                break
            time.sleep(0.05)
        else:
            raise RuntimeError("disposable daemon did not become ready")
        yield address, service
    finally:
        if service.poll() is None:
            service.terminate()
            service.wait(timeout=5)


@contextmanager
def between_pages(address, proxy_path, change):
    errors = []
    observed = []
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.bind(str(proxy_path))
        listener.listen()
        listener.settimeout(0.2)
        stop = threading.Event()

        def proxy():
            try:
                while not stop.is_set():
                    try:
                        conn, _ = listener.accept()
                    except TimeoutError:
                        continue
                    with conn, conn.makefile("rb") as front:
                        conn.settimeout(10)
                        request = front.readline()
                        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as back:
                            back.settimeout(10)
                            back.connect(str(address))
                            back.sendall(request)
                            with back.makefile("rb") as response:
                                line = response.readline()
                        if not observed:
                            change()
                        observed.append(json.loads(request)["offset"])
                        conn.sendall(line)
            except BaseException as error:
                errors.append(error)

        thread = threading.Thread(target=proxy, daemon=True)
        thread.start()
        try:
            yield observed
        finally:
            stop.set()
            thread.join(timeout=5)
            assert not thread.is_alive()
            if errors:
                raise RuntimeError("export proxy failed") from errors[0]


with tempfile.TemporaryDirectory(prefix="pr-export-") as folder:
    root = Path(folder)
    with ExitStack() as services:
        address, initial_service = services.enter_context(daemon_instance(root))
        ids = [put(address, project[0], f"synthetic record {index}") for index in range(110)]
        prefix = root / "previous.jsonl"
        prefix.write_text("existing fixture\n")

        def remove_first():
            change = cli(address, "delete", "--project", project[0], "--id", str(ids[0]),
                         "--expected-revision", "1")
            assert change.returncode == 0, change.stderr

        with between_pages(address, root / "paged.sock", remove_first) as pages:
            result = cli(root / "paged.sock", "export", "--project", project[0], "--output", str(prefix))
        assert len(pages) > 1, pages
        assert result.returncode != 0 and "changed" in result.stderr, result.stderr
        assert prefix.read_text() == "existing fixture\n"
        assert not list(root.glob("previous.jsonl.tmp.*"))
        print("Concurrent deletion invalidated the export and the previous file was preserved.")

        def correct_last():
            change = cli(address, "correct", "--project", project[0], "--id", str(ids[-1]),
                         "--expected-revision", "1", "--content", "a corrected synthetic record")
            assert change.returncode == 0, change.stderr

        with between_pages(address, root / "correct.sock", correct_last):
            result = cli(root / "correct.sock", "export", "--project", project[0], "--output", str(prefix))
        assert result.returncode != 0 and "changed" in result.stderr, result.stderr
        assert prefix.read_text() == "existing fixture\n"
        print("Concurrent correction invalidated the export without replacing the previous file.")

        def restart():
            initial_service.terminate()
            initial_service.wait(timeout=5)
            restarted_address, _ = services.enter_context(daemon_instance(root))
            assert restarted_address == address

        with between_pages(address, root / "restart.sock", restart):
            result = cli(root / "restart.sock", "export", "--project", project[0], "--output", str(prefix))
        assert result.returncode != 0 and "changed" in result.stderr, result.stderr
        assert prefix.read_text() == "existing fixture\n"
        print("A daemon restart invalidated the in-progress export.")

        def write_unrelated():
            put(address, "unrelated-project", "disposable record in an independent namespace")

        with between_pages(address, root / "unrelated.sock", write_unrelated):
            result = cli(root / "unrelated.sock", "export", "--project", project[0])
        assert result.returncode == 0, result.stderr
        assert {json.loads(line)["id"] for line in result.stdout.splitlines()} == set(ids[1:])
        print("A concurrent write in another namespace leaves the export complete.")

        contents = "\x01" * 8192
        large_ids = [put(address, project[1], contents) for _ in range(101)]
        result = cli(address, "export", "--project", project[1], "--output", str(prefix))
        assert result.returncode == 0, result.stderr
        rows = [json.loads(line) for line in prefix.read_text().splitlines()]
        assert [row["id"] for row in rows] == large_ids
        assert all(row["content"] == contents for row in rows)
        assert prefix.stat().st_mode & 0o777 == 0o600
        print("101 large escaped records exported without loss to a private atomic file.")
