set shell := ["bash", "-euo", "pipefail", "-c"]

build_root := env_var_or_default("PLAINROOT_AGENT_MEMORY_BUILD_ROOT", "builddir")

# Build against plainroot-core in the adjacent API uninstalled build tree.
build:
    ./scripts/build.sh

test:
    ./scripts/test.sh

stage: build
    ./scripts/stage.sh

run-daemon:
    ./scripts/run.sh {{quote(build_root / "plainroot-agent-memoryd")}}

run-client *args:
    ./scripts/run.sh {{quote(build_root / "plainroot-memory")}} {{args}}

pilot-resilience:
    ./scripts/run.sh python3 examples/capitalism-game-root/outage-pilot.py

clean:
    ./scripts/clean.sh
