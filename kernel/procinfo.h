#ifndef XV6_PROCINFO_H
#define XV6_PROCINFO_H

enum procstate { UNUSED, USED, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };

// Public fields only. No kernel pointers.
struct procinfo {
  uint64 cpu_ticks, vbytes, maxwait, rescues;
  int pid;
  int tickets;
  enum procstate state;
  char name[16];
};

#endif
