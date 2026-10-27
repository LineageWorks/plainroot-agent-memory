set shell := ["bash", "-euo", "pipefail", "-c"]

# Build against plainroot-core in the adjacent desktop staging prefix.
build:
    ./scripts/build.sh

test:
    ./scripts/test.sh

stage: build
    ./scripts/stage.sh

run-daemon:
    ./scripts/run.sh ./builddir/plainroot-agent-memoryd

run-client *args:
    ./scripts/run.sh ./builddir/plainroot-memory {{args}}

pilot-resilience:
    ./scripts/run.sh python3 examples/capitalism-game-root/outage-pilot.py

clean:
    meson compile -C builddir --clean
