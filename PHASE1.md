# Kernel Alchemy | Phase 1 viva guide

This guide records the stock MIT xv6-riscv baseline at `fa2ddcb` on branch `riscv`. The six activities below were completed before kernel changes. See [Phase 2](PHASE2.md) for the current implementation and verification results.

## 1–2. Environment, build and boot

The existing clone was used. Run these commands from the project root in WSL.

```sh
git status --short --branch
git log -1 --oneline
git --version
make --version
riscv64-linux-gnu-gcc --version
qemu-system-riscv64 --version
gdb-multiarch --version
make -j4 kernel/kernel fs.img
make qemu
```

Verified Git 2.53.0, Make 4.4.1, RISC-V GCC 15.2.0, QEMU 10.2.1 and GDB Multiarch 17.1. The build succeeded. The single-CPU debug boot reached `init: starting sh` and the shell prompt. Normal `make qemu` defaults to three CPUs. Press Ctrl-A then X to quit QEMU before starting another session.

**Why cross-compile?** GCC builds RISC-V instructions on the development machine. QEMU emulates the RISC-V hardware that executes them. The kernel image contains the OS and fs.img holds files including user programs.

## 3. Follow getpid through the source

Use [the reparent test](user/usertests.c#L1007) as a real caller. It saves its PID before forking.

1. [user/user.h](user/user.h#L23) declares `int getpid(void)`. At build time [user/usys.pl](user/usys.pl#L41) generates the stub in user/usys.S.
2. At runtime the stub loads [SYS_getpid](kernel/syscall.h#L12) into a7 and executes `ecall`. The CPU enters supervisor mode. [uservec](kernel/trampoline.S#L21) saves registers and enters the kernel's C trap handler.
3. [usertrap](kernel/trap.c#L54) recognizes cause 8, advances the saved PC by four bytes to skip the ecall on return, and calls syscall().
4. [syscall](kernel/syscall.c#L142) checks the saved a7 and dispatches through syscalls[11]. [sys_getpid](kernel/sysproc.c#L20) returns `myproc()->pid`. The dispatcher saves the result in the trapframe's a0.
5. prepare_return() sets up the return. [userret](kernel/trampoline.S#L100) restores registers and executes sret. The stub's ret returns to the C caller.

**Why are 8, 11 and 4 different?** In our debug run, 8 identified a user ecall, 11 selected getpid and 4 was the caller's PID. The PID can change across runs.

## 4. Explain a process

Open [kernel/proc.h](kernel/proc.h) beside [kernel/proc.c](kernel/proc.c#L11). A process is a running program or one waiting to run, together with its execution state and resources. The kernel keeps 64 slots in proc[NPROC], configured in [param.h](kernel/param.h#L1). An array index and a PID serve different purposes. Slots can be reused after cleanup.

| Fields | What to point out |
|---|---|
| pid, state, chan, killed, xstate | Identity, scheduling state, sleep event, kill request and exit status. The process lock protects these fields. |
| parent | Parent process pointer protected by wait_lock. |
| name, ofile, cwd | Program name, open files and current directory. |
| sz, pagetable, kstack | User memory size, address mappings and kernel stack. |
| trapframe | User registers saved on a trap, including a7 and a0. |
| context | Kernel registers saved by swtch so kernel execution can resume. |

Follow these functions in kernel/proc.c.

| State | How it happens |
|---|---|
| UNUSED | Free slot, initially set by procinit or reclaimed by freeproc. |
| USED | allocproc reserves the slot and assigns a PID. |
| RUNNABLE | userinit or kfork makes a process ready. yield and wakeup also return it here. |
| RUNNING | scheduler selects a ready process and switches to it. |
| SLEEPING | sleep waits for an event. wakeup makes matching sleepers runnable. |
| ZOMBIE | kexit leaves exit information for the parent. kwait collects it and calls freeproc. |

**Live demo** — At the idle xv6 prompt press Ctrl-P. [consoleintr](kernel/console.c#L153) calls [procdump](kernel/proc.c#L677). We saw `1 sleep init` and `2 sleep sh`. Init waits for children and the idle shell waits for input. This stock debug dump skips locking to avoid getting stuck during debugging. A future ps command needs synchronized reads.

**Why keep zombies?** A parent can collect the child's PID and exit status even if the child finishes first.

**Does exec create a process?** Fork creates a child with its own PID. Exec replaces the current program while preserving its PID.

## 5. Reproduce the GDB demonstration

Use two WSL terminals in the project root. One CPU makes cpus[0] unambiguous. The verified run used QEMU's temporary disk snapshot mode. The Makefile equivalent below uses the same localhost port and pauses the guest with -S.

**Terminal A** — Start QEMU.

```sh
make CPUS=1 QEMUGDB='-snapshot -gdb tcp:127.0.0.1:12543' qemu-gdb
```

**Terminal B** — Load the kernel symbols.

```sh
gdb-multiarch -nx kernel/kernel
```

Enter these at the GDB prompt. Each tbreak stops once. Each continue resumes execution.

```gdb
target remote 127.0.0.1:12543
tbreak _entry
continue
tbreak main
continue
tbreak scheduler
continue
p proc[0].state
p proc[0].pid
tbreak forkret
continue
p proc[0].state
tbreak sys_getpid
continue
```

**Switch to Terminal A now.** Wait for the shell prompt, press Ctrl-P, then run the following command inside xv6.

```sh
usertests reparent
```

**Return to Terminal B** when sys_getpid stops.

```gdb
bt 3
p cpus[0].proc->name
p cpus[0].proc->pid
p cpus[0].proc->trapframe->a7
finish
p $a0
detach
quit
```

Wait for the test output in Terminal A. Exit QEMU with Ctrl-A then X.

| Debug observation | Verified result |
|---|---|
| First kernel breakpoint | _entry at 0x80000000, then main |
| scheduler entry | proc[0] was RUNNABLE, PID 1 |
| forkret entry | proc[0] was RUNNING |
| Backtrace, newest frame first | sys_getpid → syscall → usertrap |
| Caller and saved a7 | usertests, PID 4, a7 = 11 |
| After finish | Return value 4, CPU register a0 = 4 |
| After detach | reparent reported OK |

**Why use the saved a7?** Kernel C code can reuse CPU registers. The trapframe preserves the user's original request. Immediately after finish, a0 contains the handler's return value before the dispatcher stores it.

## 6. Explain boot from reset to shell

1. QEMU starts at its reset code. The kernel begins at [\_entry](kernel/entry.S#L7), address 0x80000000. Each hardware thread (hart) gets its own stack and calls start().
2. [start](kernel/start.c#L15) runs in machine mode, sets main as the return address, configures supervisor privileges, trap delegation, physical memory access and timer support, then executes mret.
3. [main](kernel/main.c#L13) runs in supervisor mode. CPU 0 initializes the console, allocator, paging, process table, traps, interrupt controller, caches, file structures and disk driver. Other CPUs wait for shared initialization before completing their local setup.
4. [userinit](kernel/proc.c#L219) creates PID 1 and marks it RUNNABLE. The stock scheduler scans for runnable processes, marks a selected process RUNNING and uses swtch to enter its saved context.
5. [forkret](kernel/proc.c#L513) runs on the new process's kernel stack. On the first invocation it initializes the filesystem, calls kexec("/init", ...) and returns through the trampoline to user mode.
6. [user/init.c](user/init.c#L27) opens the console, sets up standard descriptors, forks and runs sh in the child. Init waits, reaps children and restarts the shell if it exits.

**Why initialize the filesystem in forkret?** Filesystem operations can sleep. At that point xv6 has a current process that can sleep and resume.

**What was tested?** One stock debug boot, process inspection, a live getpid call and the reparent test. The Phase 2 guide records the later custom features and regression tests.
