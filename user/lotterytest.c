#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/procinfo.h"
#include "user/user.h"

#define WORKERS 3
static int tickets[WORKERS] = {10, 30, 60};
static int pid[WORKERS];
static struct procinfo rows[NPROC];

// Check inheritance and record all workers in one process table scan.
static int
sample(uint64 ticks[])
{
  int n = getprocinfo(rows, NPROC);
  for (int i = 0; i < WORKERS; i++) {
    int j;
    for (j = 0; j < n; j++)
      if (rows[j].pid == pid[i])
        break;
    if (j >= n || rows[j].tickets != tickets[i] || rows[j].state == ZOMBIE)
      return -1;
    ticks[i] = rows[j].cpu_ticks;
  }
  return 0;
}

int
main(void)
{
  uint64 start[WORKERS], end[WORKERS], total = 0;
  int created = 0, ok = 0;

  if (settickets(0) != -1 || settickets(-1) != -1 ||
      settickets(MAXTICKETS + 1) != -1 || settickets(MAXTICKETS) != 0)
    goto cleanup;

  printf("Measuring 120 ticks. Use CPUS=1 for proportional shares.\n");
  for (int i = 0; i < WORKERS; i++) {
    if (settickets(tickets[i]) < 0)
      goto cleanup;
    pid[i] = fork();
    if (pid[i] < 0)
      goto cleanup;
    if (pid[i] == 0) {
      // Stay CPU-bound, but stop eventually if the parent is killed.
      uint began = uptime();
      while ((uint)uptime() - began < 600)
        for (volatile int j = 0; j < 100000; j++)
          ;
      exit(0);
    }
    created++;
  }

  if (settickets(10) < 0 || sample(start) < 0 || pause(120) < 0 ||
      sample(end) < 0)
    goto cleanup;
  for (int i = 0; i < WORKERS; i++) {
    end[i] -= start[i];
    total += end[i];
  }
  ok = total > 0;

cleanup:
  for (int i = 0; i < created; i++)
    kill(pid[i]);
  for (int i = 0; i < created; i++)
    wait(0);
  if (!ok) {
    fprintf(2, "lotterytest: setup or measurement failed\n");
    exit(1);
  }

  printf("PID\tTICKETS\tTICKS\tCPU SHARE\n");
  for (int i = 0; i < WORKERS; i++) {
    int share = (1000 * end[i] + total / 2) / total;
    printf("%d\t%d\t%lu\t%d.%d%%\n", pid[i], tickets[i], end[i],
           share / 10, share % 10);
  }
  exit(0);
}
