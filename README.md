# FreeRTOS Master/Slave State-Machine Simulation

A FreeRTOS-based Linux simulation of two devices — a **master (Device A)** and a
**slave (Device B)** — running as separate FreeRTOS tasks. Device A observes
Device B's state and reacts to it; Device B transitions autonomously and does
not notify A directly. The simulation demonstrates state synchronization,
fault detection, A-initiated reset of B on persistent fault, and recovery.

## How FreeRTOS runs on Linux

FreeRTOS targets microcontrollers, so "simulation" needs explanation. The
kernel maintainers ship a [**POSIX
port**](FreeRTOS-Kernel/portable/ThirdParty/GCC/Posix/port.c) — a
hardware-abstraction layer that lets the real FreeRTOS kernel run as an
ordinary Linux process:

- Each FreeRTOS task is hosted by a pthread.
- The hardware tick is replaced by `SIGALRM` at `configTICK_RATE_HZ` (1000 Hz here).
- Only one task runs at a time. Every non-running pthread sits in `sigwait`
  and is resumed by `SIGUSR1` when the scheduler picks it. This preserves
  FreeRTOS's single-CPU semantics even though the host has many cores.

The kernel sources — [tasks.c](FreeRTOS-Kernel/tasks.c),
[queue.c](FreeRTOS-Kernel/queue.c), [list.c](FreeRTOS-Kernel/list.c) —
compile and run unchanged. Only the port layer differs from an ARM Cortex-M
target. From the application's point of view, `xTaskCreate`, `xQueueSend`,
`vTaskDelay`, mutexes, priorities and blocking IPC all behave exactly as
they would on real hardware.

## Prerequisites

Tested on Ubuntu 24.04 with:

- `gcc` (15.2.0)
- `cmake` ≥ 3.15
- `make`
- `libc6-dev` providing `pthread` and `clock_gettime`

```bash
sudo apt-get install build-essential cmake git
```

## Setup

The FreeRTOS kernel is vendored as a git submodule pinned to upstream tag
**V11.2.0**. Fresh clones must initialize it:

```bash
git clone --recurse-submodules <repo-url>
# or, after a plain clone:
git submodule update --init
```

## Build & run

Convenience wrappers in [scripts/](scripts/) are the easiest path:

```bash
./scripts/build.sh           # configure (first time) + build
./scripts/run.sh             # build if needed, then run; Ctrl-C to stop
./scripts/test.sh            # run the pytest scenario suite
./scripts/clean.sh           # remove build/
```

Or invoke CMake directly:

```bash
cmake -S . -B build
cmake --build build -j
./build/sim
```

### Simulation CLI flags

```
./build/sim [--seed N] [--duration MS]
  --seed N        seed for rand() (default: time(NULL); pin for reproducibility)
  --duration MS   exit cleanly after MS milliseconds (default: run forever)
```

## Architecture

```
   Device B task                 state bus               Device A task
   ┌──────────────┐    write   ┌─────────────────┐  read   ┌──────────────┐
   │ rand-driven  │ ─────────► │ mutex-protected │ ──────► │ poll every   │
   │ transitions  │            │  B_state_t      │         │ 200ms        │
   │              │ ◄───────── │   reset queue   │ ◄────── │ reset on     │
   └──────┬───────┘  receive   └─────────────────┘  send   └──────┬───────┘
          │                                                       │
          │ log msg ───────────► log queue ◄────────── log msg ───┘
          │                          │
          │                          ▼
          │                   ┌──────────────┐
          └─────────────────► │ logger task  │ ──► stdout
                              └──────────────┘
```

### Communication primitives

| Primitive | API used | Purpose |
|---|---|---|
| Mutex | `xSemaphoreCreateMutex` | Guards Device B's current state. A polls, B writes. |
| Queue (length 1) | `xQueueCreate`/`xQueueSend`/`xQueueReceive` | A→B reset commands; B receives non-blocking each loop. |
| Queue (length 32) | `xQueueCreate`/`xQueueSend`/`xQueueReceive` | Log messages drained by the dedicated logger task. |

The state-bus module ([include/state_bus.h](include/state_bus.h),
[src/state_bus.c](src/state_bus.c)) owns the mutex and reset queue and is the
only file that touches them.

### Device A state machine — [src/device_a.c](src/device_a.c)

| A current | B observed | A next | side effect |
|---|---|---|---|
| `IDLE` | `ACTIVE` | `PROCESSING` | — |
| `IDLE` | `FAULT` | `ERROR` | start fault counter |
| `PROCESSING` | `SLEEP` | `IDLE` | — |
| `PROCESSING` | `FAULT` | `ERROR` | start fault counter |
| `ERROR` | `FAULT` | `ERROR` | fault_count++; if ≥ 3 → send reset, go `IDLE` |
| `ERROR` | `SLEEP`/`ACTIVE` | `IDLE` | clear fault counter |

Poll interval is 200 ms. "Persistent FAULT" = 3 consecutive polls observing
`FAULT` (≈ 600 ms).

### Device B state machine — [src/device_b.c](src/device_b.c)

B wakes every 500 ms and applies a probabilistic transition table seeded by
`rand()`:

| B current | Transition (rand() % 100) |
|---|---|
| `SLEEP` | 70% stay, 30% → `ACTIVE` |
| `ACTIVE` | 60% stay, 30% → `SLEEP`, 10% → `FAULT` |
| `FAULT` | always stay — only an A-issued reset clears it |

Before applying the random transition, B drains the reset queue
non-blockingly; if a reset is pending, B forces `SLEEP` and logs the event.

## Sample run (30 seconds)

```
FreeRTOS master/slave simulation starting (Ctrl-C to exit)
[tick=     1][DEV-B] starting in SLEEP
[tick=     1][DEV-A] starting in IDLE
[tick=  1501][DEV-B] SLEEP -> ACTIVE (auto)         ← normal sync begins
[tick=  1601][DEV-A] IDLE -> PROCESSING (B=ACTIVE)
[tick=  3001][DEV-B] ACTIVE -> SLEEP (auto)
[tick=  3201][DEV-A] PROCESSING -> IDLE (B=SLEEP)
[tick=  4001][DEV-B] SLEEP -> ACTIVE (auto)
[tick=  4201][DEV-A] IDLE -> PROCESSING (B=ACTIVE)
[tick=  4501][DEV-B] ACTIVE -> FAULT (auto)          ← fault injected
[tick=  4601][DEV-A] PROCESSING -> ERROR (B=FAULT)   ← A detects fault
[tick=  5001][DEV-A] persistent FAULT (3 polls), issuing reset to Device B
[tick=  5001][DEV-A] ERROR -> IDLE (B=FAULT)
[tick=  5201][DEV-A] IDLE -> ERROR (B=FAULT)         ← B has not yet processed reset
[tick=  5501][DEV-B] FAULT -> SLEEP (reset)          ← B acks reset on next wakeup
[tick=  5601][DEV-A] ERROR -> IDLE (B=SLEEP)         ← system recovered
[tick= 14501][DEV-B] SLEEP -> ACTIVE (auto)          ← normal sync resumes
[tick= 14601][DEV-A] IDLE -> PROCESSING (B=ACTIVE)
... (continues)
```

Notes:

- **Tick values are in milliseconds** (`configTICK_RATE_HZ = 1000`).
- The "200ms lag" between B and A events is the poll period — A samples B's
  state every 200 ms.
- The transient `IDLE → ERROR` re-entry at tick 5201 is correct: A's reset
  command is queued, but B's next wakeup (every 500 ms) hasn't fired yet, so
  B is still in `FAULT`. As soon as B's task wakes (tick 5501), it processes
  the reset and recovers.

## Testing

[tests/](tests/) contains a pytest suite that runs the simulation as a
subprocess with pinned `--seed`/`--duration` flags and asserts on parsed log
output. Run with:

```bash
./scripts/test.sh             # builds the sim if needed, then runs pytest
```

Scenarios covered (one seed per scenario, all reproducible):

| Scenario | Assertions |
|---|---|
| Normal sync (no fault) | Run never produces `FAULT`, `ERROR`, or `reset`; A's IDLE↔PROCESSING follows B's SLEEP↔ACTIVE within one poll period |
| Fault detected | `B: ACTIVE→FAULT` triggers `A: PROCESSING→ERROR` within one poll period |
| Persistent fault + reset | After 3 consecutive `FAULT` polls, A issues reset; B acks via `FAULT→SLEEP (reset)`; A recovers to `IDLE` |
| Polling contract | A's transitions land on 200 ms-aligned ticks — proof that A reacts only at poll boundaries, never via direct notification from B |
| B tick alignment | B's transitions land on 500 ms-aligned ticks |

The suite caches sim runs per `(seed, duration)`, so the full 11-test suite
completes in ~25 seconds even though it exercises 20+ seconds of simulated
time across multiple scenarios.

## File layout

```
.
├── CMakeLists.txt              ← top-level CMake (selects POSIX port, heap_4)
├── FreeRTOS-Kernel/            ← git submodule, pinned at V11.2.0
├── include/
│   ├── FreeRTOSConfig.h        ← kernel configuration for this app
│   ├── state_bus.h
│   ├── logger.h
│   ├── device_a.h
│   └── device_b.h
├── src/
│   ├── main.c                  ← scheduler start, hook implementations
│   ├── state_bus.c             ← mutex + reset queue
│   ├── logger.c                ← queue + drain task
│   ├── device_a.c              ← master state machine
│   └── device_b.c              ← slave state machine
├── scripts/
│   ├── build.sh                ← configure + build
│   ├── run.sh                  ← build + run
│   ├── test.sh                 ← build + run pytest scenarios
│   └── clean.sh                ← remove build/
├── tests/
│   ├── conftest.py             ← pytest fixtures (build, run, parse logs)
│   ├── test_scenarios.py       ← scenario assertions
│   └── README.md
└── README.md
```

## Design choices

- **Polling, not events.** The spec is explicit that B does not notify A
  directly. A mutex-protected state variable + a 200 ms poll loop captures
  that literally and keeps the data-flow trivial to reason about.
- **Dedicated logger task.** Tasks send `LogMsg_t` over a queue; one task
  drains and prints. This prevents interleaved output from concurrent
  `printf`s and exercises a third FreeRTOS queue use case.
- **heap_4.** Single-region first-fit allocator with coalescing. Good
  general-purpose choice for a small fixed task set.
- **`configKERNEL_PROVIDED_STATIC_MEMORY = 1`.** Kernel auto-supplies
  `vApplicationGetIdleTaskMemory` and `vApplicationGetTimerTaskMemory`,
  removing boilerplate from `main.c`.
- **`configCHECK_FOR_STACK_OVERFLOW = 2`.** Kernel watches a sentinel pattern
  at the end of every task stack; `vApplicationStackOverflowHook` in
  `main.c` aborts loudly if it ever fires.

## Possible extensions

- **Windows MSVC build.** The build is parameterized on `FREERTOS_PORT`; a
  `MSVC_MINGW` variant could be added with a small CMake conditional.
- **Software timers** (`configUSE_TIMERS = 0` currently). B's autonomous
  transitions could be driven by an `xTimerCreate` callback instead of a
  task loop — demonstrates another FreeRTOS primitive.
- **Multiple slaves.** A could observe several B-like devices via separate
  state-bus instances.
- **CLI fault injection.** A signal handler or stdin reader could push a
  forced `FAULT` into B for deterministic scenario reproduction.
- **Kernel bump.** Pin the submodule to V11.3.0 (the current upstream
  release) once verified against this code.
