# Phase 3 - Live monitoring and fair scheduling

In Linux or WSL, use the Phase 1 tools plus Python 3. Run `make CPUS=1 qemu`
from this project directory with a freshly built image. Try `lotterytest &`
and then `top` to watch competing workers.

| Command | Result |
| --- | --- |
| `top` | Refreshes about once per second, busiest tasks first. Press Enter to close. |
| `top 3` | Prints three samples and exits. |
| `history 50` | Shows recent boots, forks, program changes and exits with CPU ticks, virtual size and exit status. |
| `sync` | Flushes pending history. Run before leaving QEMU with Ctrl-A then X. |

**Monitoring.** CPU% estimates one core's usage from timer ticks.
VKiB measures virtual address space, including lazy allocations.
WAITMAX counts the most scheduling decisions a task waited before running.
SAVES counts selections through starvation prevention.

**Scheduling.** A 64-bit ready list lets CPUs skip inactive process slots.
Lottery weights double after eight missed turns, triple after sixteen and
quadruple after twenty-four. After 32, the oldest overdue task goes first.
Running resets the bonus. Multiple overdue tasks can wait longer than 32
turns. The CPU rechecks the winning queue entry under lock before dispatch.
This trades exact ticket proportions for progress under extreme imbalance.

**Retention.** A background worker batches writes to 256 KiB reserved after
the filesystem. The newest 4,096 events survive restarts on the same image.
Normal `make qemu` also appends events to `process-history.jsonl` on the
host across sessions and rebuilds. This file contains program names and grows
until archived or removed. Rebuilding the image clears guest history. Sudden
termination or bursts exceeding the ring between polls can lose records.
Ctrl-L still controls console output only.

**Checks.** All 52 kernel and user C files compiled for RISC-V and the kernel
linked. Isolated tests covered 100,000 selections each with 2, 3 and 64 tasks,
plus 9,000 events through simulated storage and the host archive.
With two continuously ready tasks at 1 versus 1,000,000 tickets, the smaller
one ran 3,030 times and waited at most 32 turns. This is a simulation.
QEMU boot, multicore behavior and elapsed-time speedup remain unverified.
Run `python3 test-phase3.py` with pexpect installed for one- and three-CPU
smoke tests on temporary images. Run `usertests` inside xv6 for regressions.
