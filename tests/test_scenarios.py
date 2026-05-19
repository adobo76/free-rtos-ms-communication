"""
End-to-end scenarios for the FreeRTOS master/slave simulation.

The sim is deterministic when given a --seed. Each test pins a specific seed
and asserts behavior. If the transition probabilities in src/device_b.c are
tuned the seeds may need to be re-found (see scripts/find_seeds.sh or just
run the sim manually with several seeds and pick).
"""
from __future__ import annotations


# Seed 12345 produces a 15-second run with no FAULT transitions — pure
# SLEEP↔ACTIVE oscillation and A tracking it via IDLE↔PROCESSING.
NORMAL_SEED = 12345
NORMAL_DURATION_MS = 15_000

# Seed 7 produces a fault + reset + recovery cycle entirely within ~2 seconds:
#   B: ACTIVE → FAULT at tick 1000
#   A: PROCESSING → ERROR
#   A: persistent FAULT (3 polls), issues reset
#   B: FAULT → SLEEP (reset)
#   A: ERROR → IDLE
FAULT_SEED = 7
FAULT_DURATION_MS = 5_000


# --------------------------------------------------------------------------
# Sanity / setup
# --------------------------------------------------------------------------

def test_sim_starts_and_exits_cleanly(run_sim):
    run = run_sim(seed=NORMAL_SEED, duration_ms=2_000)
    assert run.returncode == 0
    assert "simulation starting" in run.raw_stdout
    assert run.first_matching("SYS", "shutdown") is not None


def test_both_devices_initialize(run_sim):
    run = run_sim(seed=NORMAL_SEED, duration_ms=2_000)
    assert run.first_matching("DEV-A", r"starting in IDLE") is not None
    assert run.first_matching("DEV-B", r"starting in SLEEP") is not None


# --------------------------------------------------------------------------
# Normal sync — no fault, A tracks B faithfully
# --------------------------------------------------------------------------

def test_normal_sync_no_fault(run_sim):
    """With a non-fault seed, the run should never enter FAULT or ERROR."""
    run = run_sim(seed=NORMAL_SEED, duration_ms=NORMAL_DURATION_MS)
    run.assert_no_match("DEV-B", r"-> FAULT")
    run.assert_no_match("DEV-A", r"-> ERROR")
    run.assert_no_match("DEV-A", r"reset")


def test_a_follows_b_active(run_sim):
    """A: IDLE → PROCESSING shortly after B: SLEEP → ACTIVE."""
    run = run_sim(seed=NORMAL_SEED, duration_ms=NORMAL_DURATION_MS)
    b_active = run.first_matching("DEV-B", r"SLEEP -> ACTIVE")
    a_processing = run.first_matching("DEV-A", r"IDLE -> PROCESSING")
    assert b_active is not None, "expected B to transition to ACTIVE"
    assert a_processing is not None, "expected A to transition to PROCESSING"
    # A reacts within one poll period (200 ms + tick slack). Allow up to 400ms.
    lag = a_processing.tick - b_active.tick
    assert 0 < lag <= 400, f"A's reaction took {lag} ticks (expected <=400)"


def test_a_returns_to_idle_when_b_sleeps(run_sim):
    """After B returns to SLEEP, A returns to IDLE."""
    run = run_sim(seed=NORMAL_SEED, duration_ms=NORMAL_DURATION_MS)
    assert run.first_matching("DEV-B", r"ACTIVE -> SLEEP") is not None
    assert run.first_matching("DEV-A", r"PROCESSING -> IDLE") is not None


def test_b_transitions_are_5xx_aligned(run_sim):
    """B wakes every 500 ms, so its transitions are at tick % 500 == 0 or 1."""
    run = run_sim(seed=NORMAL_SEED, duration_ms=NORMAL_DURATION_MS)
    b_transitions = [
        l for l in run.lines_from("DEV-B")
        if "->" in l.text and "starting" not in l.text
    ]
    assert b_transitions, "expected at least one B transition"
    for line in b_transitions:
        offset = line.tick % 500
        assert offset <= 2, (
            f"B transition at tick={line.tick} not aligned to 500ms boundary "
            f"(offset={offset}): {line.text}"
        )


# --------------------------------------------------------------------------
# Fault detection + reset + recovery
# --------------------------------------------------------------------------

def test_fault_triggers_a_error(run_sim):
    """When B enters FAULT, A transitions to ERROR shortly after."""
    run = run_sim(seed=FAULT_SEED, duration_ms=FAULT_DURATION_MS)
    b_fault = run.first_matching("DEV-B", r"-> FAULT")
    a_error = run.first_matching("DEV-A", r"-> ERROR")
    assert b_fault is not None, "expected B to enter FAULT with this seed"
    assert a_error is not None, "expected A to enter ERROR after B's FAULT"
    assert a_error.tick > b_fault.tick, "A should react after B's FAULT, not before"
    lag = a_error.tick - b_fault.tick
    assert lag <= 400, f"A took {lag} ticks to react to FAULT (expected <=400)"


def test_persistent_fault_triggers_reset(run_sim):
    """After 3 consecutive FAULT polls, A issues a reset to B."""
    run = run_sim(seed=FAULT_SEED, duration_ms=FAULT_DURATION_MS)
    reset = run.first_matching("DEV-A", r"persistent FAULT.*issuing reset")
    assert reset is not None, "expected A to issue a reset after persistent FAULT"


def test_b_acknowledges_reset(run_sim):
    """B logs a FAULT → SLEEP (reset) transition after A's reset request."""
    run = run_sim(seed=FAULT_SEED, duration_ms=FAULT_DURATION_MS)
    reset_issued = run.first_matching("DEV-A", r"issuing reset")
    reset_acked = run.first_matching("DEV-B", r"FAULT -> SLEEP \(reset\)")
    assert reset_issued is not None
    assert reset_acked is not None, "expected B to ack reset by transitioning FAULT->SLEEP"
    assert reset_acked.tick >= reset_issued.tick, (
        "B's reset ack should follow A's reset request"
    )
    # B wakes every 500ms; ack should arrive within one wakeup period.
    lag = reset_acked.tick - reset_issued.tick
    assert lag <= 600, f"B took {lag} ticks to honor reset (expected <=600)"


def test_a_recovers_to_idle_after_reset(run_sim):
    """Once B is back in SLEEP (post-reset), A returns to IDLE."""
    run = run_sim(seed=FAULT_SEED, duration_ms=FAULT_DURATION_MS)
    reset_acked = run.first_matching("DEV-B", r"FAULT -> SLEEP \(reset\)")
    assert reset_acked is not None
    # Find the A IDLE transition that occurs AFTER B's reset ack.
    recovery = None
    for line in run.lines_from("DEV-A"):
        if (
            line.tick >= reset_acked.tick
            and "-> IDLE" in line.text
            and "B=SLEEP" in line.text
        ):
            recovery = line
            break
    assert recovery is not None, (
        "expected A to log ERROR -> IDLE (B=SLEEP) after B's reset ack; "
        f"saw: {[l.text for l in run.lines_from('DEV-A')]}"
    )


# --------------------------------------------------------------------------
# Comms contract — B never logs anything attributable to a direct notification
# --------------------------------------------------------------------------

def test_a_only_reacts_at_poll_boundaries(run_sim):
    """A's poll period is 200 ms, so A's transition logs land on 200ms-aligned ticks."""
    run = run_sim(seed=NORMAL_SEED, duration_ms=NORMAL_DURATION_MS)
    a_transitions = [
        l for l in run.lines_from("DEV-A")
        if "->" in l.text and "starting" not in l.text and "issuing reset" not in l.text
    ]
    assert a_transitions, "expected at least one A transition"
    for line in a_transitions:
        offset = line.tick % 200
        assert offset <= 2, (
            f"A transition at tick={line.tick} not aligned to 200ms poll "
            f"boundary (offset={offset}): {line.text}"
        )
