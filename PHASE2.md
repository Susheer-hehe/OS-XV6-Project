# Phase 2 | Tracing, process monitoring, lifecycle logging and lottery scheduling

All twelve activities completed. See [Step 12](#step-12--final-testing-and-review), the [Word report](Kernel-Alchemy.docx) and [QEMU transcripts](QEMU-results.zip).

## Step 7 — Basic tracing (historical)

## Demonstration

Run `make qemu` from the repository root. At the xv6 prompt try these commands.

```sh
trace echo
trace wc README
trace missing
echo normal
```

Three-CPU QEMU results included the following lines from separate runs. PIDs can vary.

```
3: syscall trace -> 0
3: syscall exec -> 1
```

For wc, open returned 3 and read returned 512 four times, then 393 and 0 (end of file). The final close returned 0. Console output can mix with write logs because xv6 printf writes individual characters. Use the Step 8 read filter for a cleaner demonstration.

A missing command returned -1 from exec and printed a readable error. Plain echo printed normal without logs. Running trace alone printed usage. A temporary C test in a separate image checked trace(-1) and trace(2) return -1, trace(1) enables logging, an invalid update leaves it enabled, and trace(0) disables logging. Only the first of two getpid calls logged PID 6. The test reported checks passed. The temporary test and image were removed. See Step 12 for regression results.

## Walk through the files

| File | Change and reason |
|---|---|
| [user/trace.c](user/trace.c) | Check for a command, enable tracing and pass the command and its arguments to exec. Disable logging before reporting an exec failure. |
| [Makefile](Makefile) | Include _trace in the filesystem so the shell can run it. |
| [user/user.h](user/user.h) | Declare int trace(int) for C programs. |
| [user/usys.pl](user/usys.pl) | Generate the assembly stub that loads a7 and executes ecall. |
| [kernel/syscall.h](kernel/syscall.h) | Assign the next free number, 23. |
| [kernel/sysproc.c](kernel/sysproc.c) | sys_trace reads argument zero with argint, accepts only 0 or 1 and updates the caller's flag. |
| [kernel/proc.h](kernel/proc.h) | Store tracing in each process. Only the running process accesses its own flag after allocation. |
| [kernel/proc.c](kernel/proc.c) | Reset the flag in allocproc under the process lock so reused slots start quiet. |
| [kernel/syscall.c](kernel/syscall.c) | Register the handler, map numbers to names and print the PID, name and signed result after dispatch. Keep the names table in sync when adding calls. |

## Viva questions

**Why does tracing survive exec?** Exec replaces the program inside the same process. The flag remains in struct proc. Fork allocates a new slot with tracing disabled at this stage.

**Why print after dispatch?** The return value is available in the saved a0. Enabling tracing logs itself because the flag is already set. Disabling it is silent. Exit never returns to the dispatcher.

**Why did exec return 1 for echo?** This xv6 kernel places the argument count in a0 for the new program. The command name counts as one argument.

**Why doesn't logging cause infinite recursion?** Kernel printk writes from inside the kernel without invoking a user write system call.

## Step 8 — Selective tracing and inheritance

Run `make qemu`, then use `trace [mask] command [args ...]`. The optional decimal mask selects calls by number from [kernel/syscall.h](kernel/syscall.h). A mask is a set of switches stored in one integer. Bit zero is unused. For read (number 5), 1 shifted left 5 places gives 32. For open (15), it gives 32768. Combine different bits with OR, so 32768 | 32 gives 32800.

| File | Change and reason |
|---|---|
| [kernel/proc.h](kernel/proc.h) | Replace the on/off flag with an unsigned trace_mask so one process can select several calls. |
| [kernel/proc.c](kernel/proc.c) | Clear the mask on allocation. In kfork, copy the current parent's mask while holding the new child's lock before making it runnable. Each process owns its copy. |
| [kernel/sysproc.c](kernel/sysproc.c) | sys_trace rejects negative integers and stores the mask. Zero disables tracing. Unused bits have no effect. |
| [kernel/syscall.c](kernel/syscall.c) | After dispatch, print only when trace_mask & (1U << num) is nonzero. The current interface supports syscall numbers 1–30. |
| [user/trace.c](user/trace.c) | Parse the optional decimal mask with overflow checks, then pass the program and its arguments to exec. With no mask, use 2147483647 to select all current calls. |

### Verified on three CPUs

| Command | Observed result |
|---|---|
| `trace 32 wc README` | Only read calls appeared. Four returned 512, then 393 and 0. wc printed 48 336 2441 README. |
| `trace 32800 wc README` | open returned 3, followed by the same six read calls. |
| `trace 0 echo quiet` | Printed quiet with no logs. |
| `trace echo` | Logged trace and exec as in Step 7. |
| `trace 2147483648 echo`, `trace -1 echo`, `trace 32x echo`, `trace 32` | Each printed usage. |

### Demonstrate inheritance

Run `trace 128 sh` to trace exec (number 7). In the new shell run `echo child` and `echo again`. In our run the shell logged exec under PID 11 and its children logged exec under PIDs 12 and 13. Press Ctrl-D at the empty nested prompt. Run `echo outside` in the original shell. It printed outside with no trace. Actual PIDs vary.

**Why does this prove inheritance?** Each echo has a different PID and never calls trace itself. Its shell forked it with a copy of the mask. Exec preserved that copy.

**Does trace(1) still enable all calls?** No. It now selects unused bit zero. Use trace(0x7fffffff) in C or omit the mask in the shell to trace all current calls.

**Why can write logs still look messy?** Console output and trace logs share a terminal. Selecting only read avoids logging each character printed by wc.

## Step 9 — Process monitoring

Boot with `make qemu`. Run `ps`, then `trace 16777216 ps`. The mask is 1 shifted left by 24. A return value of 3 means three records were copied. To observe a short-lived zombie, run `zombie &` followed immediately by `ps` within about half a second.

### Implementation and file record

| Files | Change and reason |
|---|---|
| kernel/procinfo.h, kernel/proc.h | Share the state enum and a public record with PID, name, state, tickets and CPU ticks. The private process structure gains two lock-protected counters. |
| kernel/proc.c | Start each process with 10 tickets and zero ticks. Scan slots under individual locks, skip unused and initializing slots, zero each record including padding, copy public fields, release the lock and use copyout. |
| kernel/exec.c | Lock the name update so ps cannot read a partially changed name. |
| kernel/trap.c | Each core charges its running process one tick per timer interrupt, including kernel time. Global uptime still advances on CPU 0 only. |
| kernel/syscall.h, kernel/syscall.c | Register syscall 24 and its tracing name. |
| kernel/sysproc.c, kernel/defs.h | Fetch the user address and capacity and declare the helper that checks the range and collects records. |
| user/user.h, user/usys.pl | Declare the interface and generate its assembly stub. |
| user/ps.c, Makefile | Allocate a static array outside the small user stack, print rows and include ps in the filesystem. |

`getprocinfo(struct procinfo *rows, int capacity)` accepts 1 to NPROC records (64 here). It returns the number copied, stopping at capacity. On -1 discard the buffer because earlier rows may have been copied before a failure.

### Tests and viva

The kernel and normal image built. The normal image was locked at launch, so QEMU tests used a separate temporary image with the same kernel and user binaries. One and three CPUs both showed ps and traced getprocinfo returning 3 with only init, sh and ps present. Three CPUs also showed a ZOMBIE child. A temporary C test verified null, out-of-range and read-only addresses, capacities -1, 0, 65 and 1, and a busy process with 11 ticks. The temporary files were removed.

**Why copyout?** It translates user addresses and checks write permission. Returning the kernel process structure directly would expose private information.

**Are all rows simultaneous?** Each row is consistent while locked. Other processes can change state between rows. Releasing the lock before copyout keeps user memory handling outside the critical section.

**Why can ps show zero ticks?** A short command may finish between timer interrupts. Ticks approximate CPU use and are not elapsed time.

**Did tickets affect CPU share in Step 9?** They were initially informational. Step 11 uses them for scheduling.

## Step 10 — Process lifecycle logging

Boot with `make qemu`. At an empty xv6 prompt press Ctrl-L once. After the ON message, type `echo hello` even if the prompt was not redrawn. Try `kill` without arguments for an error and `zombie` for a nested fork. Press Ctrl-L again to switch logging off. This is a system-wide console shortcut like Ctrl-P. It starts disabled at boot and affects future events only.

### Files and behavior

- [kernel/console.c](kernel/console.c) handles Ctrl-L in consoleintr without passing it to the shell.
- [kernel/defs.h](kernel/defs.h) declares toggleproclog so the console can call it.
- [kernel/proc.c](kernel/proc.c) toggles one atomic flag shared across CPUs. kfork logs a successful fork before the child can run. kexit reads the current parent PID under wait_lock and the parent's lock, then logs the exit after marking the process ZOMBIE and releasing wait_lock. The exiting process's lock still protects its record until the scheduler takes over.

### Verified on three CPUs using a temporary test image

Plain echo was quiet before enabling logging and after disabling it. With logging enabled the console showed the following.

```text
[CREATE] PID=4 PPID=2 NAME=sh
hello
[EXIT] PID=4 PPID=2 NAME=echo STATUS=0
```

The kill usage error returned status 1. The zombie program (PID 6) created PID 7 with PPID 6, and both exited with status 0. After logging was disabled, `trace 16777216 ps` still reported three records. A separate run of usertests reparent passed with logging off.

**Why does sh become echo?** The shell forks a copy of itself. The child uses exec to load echo while keeping the same PID.

**Can PPID change?** Yes. When a parent exits, init adopts its children. The exit record shows the parent at exit time.

**Does EXIT mean the slot is free?** No. The parent still needs to collect the status through wait. The log covers successful forks and exits, excluding the initial creation of PID 1.

**Why leave this off normally?** Printing every event can slow programs with many forks and mix with ordinary terminal output.

## Step 11 — Lottery scheduling

Exit any old QEMU session with Ctrl-A then X. In WSL run `make CPUS=1 qemu`. At the xv6 prompt run `lotterytest` and wait for the table. Repeat for a second sample. Try `trace 33554432 lotterytest` to see syscall 25 (1 shifted left 25 bits). Three -1 results at the beginning are intentional validation checks. Use `ps` after the test to verify worker cleanup.

### How to explain the algorithm

The scheduler scans runnable processes. Each new candidate can replace the current winner with probability equal to its tickets divided by all tickets seen so far. This is weighted reservoir sampling. It implements a lottery in one pass without locking the entire process table.

For weights 10, 30 and 60, the first candidate starts as winner. The second replaces it with probability 30/40. The third replaces either with probability 60/100. The first survives with probability (10/40) × (40/100) = 10%. The second survives with probability (30/40) × (40/100) = 30%. These probabilities assume the same runnable set throughout the draw.

### Changes and reasons

| Files | Modification |
|---|---|
| kernel/proc.c | kfork reads the parent's tickets under lock before allocating the child and copies the count into the new slot. scheduler uses one private pseudorandom seed per CPU and the draw helper scales xorshift32 output to the running total. Recheck PID and RUNNABLE under the winner's lock before switching. A stale selection causes a fresh draw. |
| kernel/param.h | MAXTICKETS is 1,000,000 per process. Even 64 such weights fit in an unsigned 32-bit total. |
| kernel/sysproc.c | sys_settickets validates the signed integer and changes only the caller's tickets under its lock. Returns 0 on success or -1 on invalid input. |
| kernel/syscall.h, kernel/syscall.c | Register syscall 25 and its tracing name. |
| user/user.h, user/usys.pl | Expose settickets(int) and generate its assembly stub. |
| user/lotterytest.c, Makefile | Include the test in xv6. Check invalid counts and the maximum. Set each weight before fork, verify inheritance through getprocinfo, and measure tick differences across a shared interval. Kill and reap workers before printing. |

### Actual QEMU results

The normal disk was locked, so the test used temporary images. The full program list also built into a temporary image. Shares are each worker's tick difference divided by all three workers' combined tick differences.

| CPUs and run | 10 tickets | 30 tickets | 60 tickets |
|---|---:|---:|---:|
| 1, first | 8 (6.3%) | 42 (33.1%) | 77 (60.6%) |
| 1, second | 20 (15.5%) | 42 (32.6%) | 67 (51.9%) |
| 1, combined | 28 (10.9%) | 84 (32.8%) | 144 (56.3%) |
| 3, compatibility | 119 (33.2%) | 119 (33.2%) | 120 (33.5%) |

The test rejected 0, -1 and 1,000,001 and accepted 1,000,000. Both snapshots checked inherited weights. After the workers exited, ps showed only init, sh and ps. Tracing getprocinfo on three CPUs returned 3. The targeted usertests reparent test also passed on three CPUs.

### Viva questions

**Why do results vary?** Each draw is probabilistic. A positive ticket count offers a chance each round without a guaranteed maximum waiting time. These short runs demonstrate the trend, not a statistical guarantee.

**Why more than 120 worker ticks?** The parent sleeps for at least 120 global ticks. It must win CPU time again to take the ending snapshot.

**Why equal shares on three CPUs?** All three workers can run simultaneously. Each process can use only one CPU at a time. Demonstrate proportional competition on one CPU.

**Can a sleeping process win?** Only RUNNABLE candidates participate. The scheduler also checks the winning slot again so another CPU cannot run the same process concurrently.

## Step 12 — Final testing and review

Tested on 18 December 2026 with the final kernel, 128 MiB RAM, QEMU 10.2.1 and fresh copies of a complete filesystem built from the Makefile program list. The main fs.img was left alone. Different guests used separate writable images. The direct API checks used a small extra C test in its own image. All temporary tests ran inside the project.

### How to repeat the demonstration

1. Close the previous guest with Ctrl-A then X. In WSL run `make CPUS=1 qemu` in the project root.
2. In xv6 run `trace 32 wc README`, then `trace 32800 wc README`. The second command adds open calls. Run `trace 128 sh`, then `echo child`. Press Ctrl-D at the empty nested prompt and run `echo normal`. Only the nested shell and its child should report exec.
3. Press Ctrl-L. Run `echo hello`, `kill` without arguments, then `zombie`. Press Ctrl-L again and run `echo normal`. Only the middle three commands should produce lifecycle events.
4. Run `trace 16777216 ps`, `trace 33554432 lotterytest`, then `ps`. The three intentional invalid ticket counts should return -1. The worker PIDs should disappear by the last ps.
5. With logging off, run `usertests` without -q for the full stock suite. Wait for the final result. Deliberately invalid memory accesses and filesystem exhaustion can print diagnostics in a successful run. Use a disposable image for tests that fill the disk. Exit QEMU, repeat with `make CPUS=3 qemu` and compare results.

### Custom tests

| Check | Observed on 1 and 3 CPUs |
|---|---|
| Filtering and inheritance | Only read calls appeared for mask 32. Mask 32800 added open. A nested shell and child both traced exec. The outer shell stayed quiet. |
| Invalid inputs | Negative, overflowing and malformed numeric masks and a missing command produced usage. Direct trace(-1) and trace(-2) failed. An invalid update preserved the previous mask. |
| Process records | Traced ps returned three rows on an idle guest. A capacity of 1 returned one row. Zero, negative and excessive capacities failed. Null, out-of-range, read-only and too-short buffers failed. |
| Lifecycle | Ctrl-L switched logs on and off. Echo exited with 0. Kill without arguments exited with 1. Zombie produced two creation and two exit records. |
| Ticket bounds | Accepted 1 and 1,000,000. Rejected 0, -1 and 1,000,001. Failed changes preserved the old weight. Workers inherited weights and were reaped. |

### Proportional allocation

These final samples are separate from Step 11. Each row contains worker tick differences. The parent can resume later than 120 ticks, so the row totals vary.

| Configuration | 10 tickets | 30 tickets | 60 tickets |
|---|---:|---:|---:|
| 1 CPU, run 1 | 23 | 33 | 66 |
| 1 CPU, run 2 | 14 | 32 | 85 |
| 1 CPU, run 3 | 11 | 40 | 70 |
| 1 CPU, run 4 | 13 | 38 | 69 |
| 1 CPU, pooled | 61 | 143 | 290 |
| Share of 494 ticks | 12.3% | 28.9% | 58.7% |
| 3 CPUs | 120 | 120 | 120 |

Expected counts for the pooled single-CPU experiment were 49.4, 148.2 and 296.4. The Pearson statistic, sum of (observed − expected)² / expected, is 3.04. Under an ideal independent-draw model with two degrees of freedom this corresponds to p ≈ 0.22. The deviation is plausible for that model. CPU ticks are sampled runtime and may be correlated, so this is a descriptive check, not proof of fairness. Three CPUs can run the three workers concurrently.

### Code review and limits

- The lottery holds one candidate lock at a time and checks the winning PID and state again. Ticket totals fit in 32 bits with the current limits. Per-CPU random state avoids sharing writable generator state.
- Process monitoring copies initialized rows after dropping the process lock. The parent relationship is read under wait_lock in exit. Timer accounting releases the process lock before taking tickslock.
- All 25 syscall indices have names. The signed trace mask can select calls up to number 30. Revisit the width before assigning higher numbers. A selective mask avoids mixing individual write logs with command output.
- Logging is optional and system-wide. Leave it off for timing experiments. Individual process rows are consistent but the full list is not frozen. Ticket allocation has no per-user quota and long waits remain possible.

### Regression evidence

On 20 December 2026, uninterrupted runs on one and three CPUs each passed all 75 enabled tests and the final aggregate free-page check. Both printed `ALL TESTS PASSED`. These runs used disposable images with write caching and a 30-minute overall limit. Earlier attempts hit a 180-second inactivity limit during badwrite. The archive retains both sets of logs.

| QEMU configuration | Quick tests | Slow tests | Total |
|---|---:|---:|---:|
| 1 CPU | 69/69 | 6/6 | 75/75 |
| 3 CPUs | 69/69 | 6/6 | 75/75 |

The [evidence archive](QEMU-results.zip) contains separate usertests, feature and direct API console logs for each configuration. The stock usertests suite does not cover the new system calls, so the custom results are listed separately above. Step 12 added documentation and test evidence without changing the kernel or user programs.
