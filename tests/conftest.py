"""Pytest fixtures for the FreeRTOS master/slave simulation."""
from __future__ import annotations

import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parent.parent
SIM_BINARY = REPO_ROOT / "build" / "sim"
BUILD_SCRIPT = REPO_ROOT / "scripts" / "build.sh"

LOG_RE = re.compile(
    r"\[tick=\s*(?P<tick>\d+)\]\[(?P<source>\S+)\s*\] (?P<text>.*)"
)


@dataclass(frozen=True)
class LogLine:
    tick: int
    source: str
    text: str


@dataclass(frozen=True)
class SimRun:
    seed: int
    duration_ms: int
    returncode: int
    raw_stdout: str
    lines: tuple[LogLine, ...]

    def lines_from(self, source: str) -> tuple[LogLine, ...]:
        return tuple(l for l in self.lines if l.source == source)

    def first_matching(self, source: str, pattern: str) -> LogLine | None:
        regex = re.compile(pattern)
        for line in self.lines:
            if line.source == source and regex.search(line.text):
                return line
        return None

    def assert_no_match(self, source: str, pattern: str) -> None:
        hit = self.first_matching(source, pattern)
        assert hit is None, (
            f"unexpected {source} log matching {pattern!r}: "
            f"[tick={hit.tick}] {hit.text}"
        )


def _parse_log(stdout: str) -> tuple[LogLine, ...]:
    lines: list[LogLine] = []
    for raw in stdout.splitlines():
        m = LOG_RE.match(raw)
        if not m:
            continue
        lines.append(
            LogLine(
                tick=int(m.group("tick")),
                source=m.group("source"),
                text=m.group("text"),
            )
        )
    return tuple(lines)


@pytest.fixture(scope="session")
def sim_binary() -> Path:
    """Ensure ./build/sim is up to date; return its path."""
    if not BUILD_SCRIPT.exists():
        pytest.fail(f"build script missing: {BUILD_SCRIPT}")
    result = subprocess.run(
        [str(BUILD_SCRIPT)],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        pytest.fail(f"build.sh failed with exit {result.returncode}")
    assert SIM_BINARY.exists(), f"sim binary not produced at {SIM_BINARY}"
    return SIM_BINARY


@pytest.fixture(scope="session")
def run_sim(sim_binary: Path):
    """Return a callable that runs the sim with seed+duration and parses output.

    Runs are cached per (seed, duration_ms) for the whole pytest session so
    multiple tests sharing the same parameters don't pay for repeated subprocess
    invocations.
    """
    cache: dict[tuple[int, int], SimRun] = {}

    def _run(seed: int, duration_ms: int, *, extra_args: list[str] | None = None) -> SimRun:
        cache_key = (seed, duration_ms)
        if extra_args is None and cache_key in cache:
            return cache[cache_key]

        args = [str(sim_binary), "--seed", str(seed), "--duration", str(duration_ms)]
        if extra_args:
            args.extend(extra_args)
        # A generous wall-clock timeout: simulated duration + 5s slack.
        wall_timeout = (duration_ms / 1000.0) + 5.0
        result = subprocess.run(
            args,
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
            timeout=wall_timeout,
        )
        run = SimRun(
            seed=seed,
            duration_ms=duration_ms,
            returncode=result.returncode,
            raw_stdout=result.stdout,
            lines=_parse_log(result.stdout),
        )
        if extra_args is None:
            cache[cache_key] = run
        return run

    return _run
