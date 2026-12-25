# OS-XV6-Project

**Kernel Alchemy** extends MIT's xv6-riscv teaching operating system. Phase 2 adds system call tracing, process monitoring and lottery scheduling. Phase 3 adapts the scheduler to reduce long waits and adds live monitoring and persistent process history.

[Phase 2 implementation notes](PHASE2.md) · [Phase 3 implementation notes](PHASE3.md)

## Run the project

Use Ubuntu or WSL with GNU Make, a RISC-V GCC toolchain, QEMU and Python 3. From the repository root, start with one CPU to make scheduling results easier to interpret.

```bash
make CPUS=1 qemu
```

At the xv6 shell, run these commands one at a time. The final two start competing workers in the background and show three samples of CPU usage.

```sh
trace 32800 wc README
ps
lotterytest &
top 3
```

Run `history 50` to inspect recent events. Run `sync` before exiting QEMU with **Ctrl+A** followed by **X**. For a multicore run, use `make CPUS=3 qemu` from Ubuntu or WSL.

## New system calls

| Number | Call | Phase | Purpose |
|---|---|---|---|
| 23 | `trace(mask)` | P2 | Select which system calls the kernel logs for the caller |
| 24 | `getprocinfo()` | P2 | Copy process records into a user-provided buffer |
| 25 | `settickets(n)` | P2 | Set the caller's base scheduling weight |
| 26 | `history()` | P3 | Retrieve recorded process events |

## Phase 2 — Tracing and lottery scheduling

### Selective tracing and inheritance

The first version of `trace` switched tracing on or off. The extended version uses a bitmask to choose individual calls. After a selected call returns, the kernel prints the PID, system call name and return value.

Each bit corresponds to a system call number. For example, `read` is call 5, so its mask is `1 << 5` or 32. Combining it with the mask for `open` gives `32 | 32768` or 32800.

| xv6 command | What to look for |
|---|---|
| `trace echo hello` | All supported calls are selected when the mask is omitted |
| `trace 32 wc README` | Only reads are logged |
| `trace 32800 wc README` | Both opens and reads are logged |
| `trace 0 echo quiet` | Tracing is disabled |
| `trace 128 sh` | The nested shell and its children log calls to `exec` |

To demonstrate inheritance, run `echo child` inside the traced shell. The child has a different PID because `fork()` creates a new process. It inherits a copy of the trace mask, which survives `exec()`. Press **Ctrl+D** at the empty nested prompt and run `echo outside`. The original shell remains untraced.

### Process monitoring and lifecycle logging

- **Process snapshot.** `ps` uses `getprocinfo()` to show PID, name, state, tickets and accumulated CPU ticks. The kernel locks each process while reading its fields, then copies the record to user space without exposing kernel pointers. Processes can change between rows.
- **Lifecycle logging.** Press **Ctrl+L** to toggle system-wide console logs for process creation and termination. These include parent and child identifiers and exit status. Try `echo hello`, `kill` without arguments and `zombie` to compare successful exits, errors and child creation. Press **Ctrl+L** again before timing experiments.

### Lottery scheduling and ticket management

Phase 2 replaced Round Robin with a weighted lottery. The scheduler sums the tickets of runnable processes, draws a pseudo-random winning ticket and selects the process whose ticket range contains it. It rechecks the winner under lock before dispatch so two CPUs cannot run the same process simultaneously.

Each process starts with 10 tickets unless it inherits its parent's allocation through `fork()`. The `settickets()` call accepts 1 to 1,000,000 tickets and returns 0 on success or -1 for invalid input.

With three continuously runnable workers on one CPU, the basic lottery gives each worker a chance equal to its share of the total tickets.

| Worker | Tickets | Expected share under the basic lottery |
|---|---:|---:|
| A | 10 | 10% |
| B | 30 | 30% |
| C | 60 | 60% |

Run `lotterytest` to check ticket limits and inheritance, measure CPU ticks over a shared interval and print each worker's CPU share. The test cleans up its workers afterward. Results vary across draws, and Phase 3 adjusts weights for processes that have waited longer.

## Phase 3 — Adaptive scheduling and live monitoring

### Waiting bonuses and starvation prevention

The scheduler counts how many scheduling decisions a runnable process has missed. Its effective weight increases while its base ticket count stays unchanged.

| Missed turns | Scheduling rule | Example with 10 base tickets |
|---|---|---|
| 0–7 | Base weight | 10 tickets |
| 8–15 | Double weight | 20 tickets |
| 16–23 | Triple weight | 30 tickets |
| 24–31 | Quadruple weight | 40 tickets |
| 32 or more | Oldest overdue process runs first | Priority selection |

Running resets the waiting bonus. If several processes are overdue, some can wait longer than 32 turns. This policy trades exact ticket proportions for more regular progress under heavy competition.

A 64-bit ready bitmap lets the scheduler skip inactive process slots. Each CPU maintains its own pseudo-random generator state and rechecks the winning entry under lock.

### Live process monitoring

Run `top` for a live view sorted by CPU usage. It refreshes about once a second. Press **Enter** to close it or use `top 3` for three samples.

Alongside PID, name, state and base tickets, the display includes these measurements.

| Field | Meaning |
|---|---|
| `CPU%` | Estimated share of one CPU based on timer ticks between samples |
| `VKiB` | Virtual address space in KiB, including lazy allocations |
| `WAITMAX` | Largest number of scheduling decisions the process waited before running |
| `SAVES` | Number of times starvation prevention selected the process |

### Persistent process history

Run `history 50` to review recent boots, forks, program changes and exits. Records include process identifiers, program names, CPU ticks, virtual size and exit status where applicable.

- **Inside xv6**, a background worker batches records into 256 KiB reserved after the filesystem. The newest 4,096 events survive restarts using the same disk image. Rebuilding the image clears guest history.
- **On the host**, `make qemu` runs `archive.py` to append events to `process-history.jsonl` across sessions and image rebuilds. The file contains program names and grows until archived or removed.
- **Before shutdown**, run `sync` to flush pending records. Abrupt termination or bursts that overwrite the event buffer between polls can lose records. **Ctrl+L** controls console output only.

## Source guide

| Files | Responsibility |
|---|---|
| [syscall.h](kernel/syscall.h), [syscall.c](kernel/syscall.c), [sysproc.c](kernel/sysproc.c) | System call numbers, dispatch, trace output and process handlers |
| [user.h](user/user.h), [usys.pl](user/usys.pl) | User-facing declarations and generated system call stubs |
| [proc.h](kernel/proc.h), [proc.c](kernel/proc.c), [param.h](kernel/param.h) | Process fields, inheritance, lifecycle events, ticket limits and scheduling |
| [procinfo.h](kernel/procinfo.h), [trap.c](kernel/trap.c) | Public process records and timer accounting |
| [console.c](kernel/console.c), [defs.h](kernel/defs.h), [exec.c](kernel/exec.c) | Logging shortcut, kernel declarations and program changes |
| [history.c](kernel/history.c), [history.h](kernel/history.h) | Event storage, retrieval and persistence |
| [trace](user/trace.c), [ps](user/ps.c), [lotterytest](user/lotterytest.c) | Phase 2 commands and scheduler checks |
| [top](user/top.c), [history](user/history.c) | Live monitoring and historical records |
| [Makefile](Makefile), [archive.py](archive.py), [test-phase3.py](test-phase3.py) | Build integration, host archiving and automated checks |

## Testing and evidence

**Phase 2.** The [recorded QEMU runs](PHASE2.md) covered tracing, inheritance, process snapshots, lifecycle logging, ticket validation and CPU distribution. On both one and three CPUs, all 75 enabled regression tests and the final free-page check passed.

**Phase 3.** The [recorded checks](PHASE3.md) include compilation of 52 C files, kernel linking, 100,000 simulated scheduling decisions each with 2, 3 and 64 tasks, and 9,000 simulated storage and archive events. In a two-task simulation with 1 versus 1,000,000 tickets, the smaller task ran 3,030 times and waited at most 32 turns.

Phase 3 QEMU boot, multicore behavior and elapsed-time speedup remain unverified in the recorded results. To run the one- and three-CPU smoke tests on temporary images, install Python's `pexpect` package and run the following from Ubuntu or WSL.

```bash
python3 test-phase3.py
```

Run `usertests` inside xv6 for the standard regression suite. Use the custom commands above to check the added features separately.
