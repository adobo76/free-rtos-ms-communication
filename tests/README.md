# Simulation tests (pytest)

End-to-end scenario tests that exercise the FreeRTOS simulation as a
subprocess and assert on its log output.

The simulation is deterministic when invoked with `--seed N --duration MS`,
so each scenario pins a specific seed.

## Running

From the repo root:

```bash
./scripts/test.sh         # builds the sim if needed, then runs pytest
# or
pytest tests/             # if the sim is already built
```

Requires `pytest`:

```bash
pip install pytest
```

## What the tests cover

| Scenario | Seed | Duration | Asserts |
|---|---|---|---|
| Normal sync only | 12345 | 15s | No FAULT, no ERROR; A tracks B's SLEEP↔ACTIVE |
| Fault + reset + recovery | 7 | 5s | B→FAULT, A→ERROR, persistent FAULT, A issues reset, B acks, A→IDLE |
| Polling contract | 12345 | 15s | A's transitions land on 200ms-aligned ticks (B does NOT notify A directly) |
| B tick alignment | 12345 | 15s | B's transitions land on 500ms-aligned ticks |

If transition probabilities in [`src/device_b.c`](../src/device_b.c) are
tuned, the pinned seeds may need to be re-discovered. Run the sim manually
with a few seeds:

```bash
for s in 1 2 3 7 13 100; do
  echo "=== seed=$s ==="
  ./build/sim --seed $s --duration 5000 | grep -E "FAULT|reset|shutdown"
done
```

…and update the constants at the top of `test_scenarios.py`.
