#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/procinfo.h"
#include "user/user.h"

static struct procinfo rows[NPROC];

int
main(void)
{
  static char *states[] = {
    [SLEEPING] = "SLEEPING",
    [RUNNABLE] = "RUNNABLE",
    [RUNNING] = "RUNNING ",
    [ZOMBIE] = "ZOMBIE  ",
  };

  int n = getprocinfo(rows, NPROC);
  if (n < 0) {
    fprintf(2, "ps: getprocinfo failed\n");
    exit(1);
  }

  printf("PID\tNAME             STATE     TICKETS  CPU TICKS\n");
  for (int i = 0; i < n; i++) {
    struct procinfo *p = &rows[i];
    printf("%d\t%s", p->pid, p->name);
    for (int j = strlen(p->name); j < 17; j++)
      printf(" ");
    printf("%s  %d       %lu\n", states[p->state], p->tickets, p->cpu_ticks);
  }
  exit(0);
}
