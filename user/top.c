#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/procinfo.h"
#include "user/user.h"

static struct procinfo samples[2][NPROC];
static int order[NPROC], percent[NPROC];
static char *state[] = {"-", "-", "sleep", "ready", "run", "zombie"};

static int
monitor(int frames)
{
  int side = 0;
  int old = getprocinfo(samples[side], NPROC);
  uint last = uptime();
  if (old < 0)
    return 1;
  for (;;) {
    pause(10);
    struct procinfo *prev = samples[side];
    side ^= 1;
    struct procinfo *rows = samples[side];
    int n = getprocinfo(rows, NPROC);
    if (n < 0)
      return 1;
    uint now = uptime(), elapsed = now - last;
    last = now;
    int ready = 0, running = 0;
    for (int i = 0; i < n; i++) {
      struct procinfo *p = &rows[i];
      ready += p->state == RUNNABLE;
      running += p->state == RUNNING;
      uint64 delta = p->cpu_ticks;
      for (int j = 0; j < old; j++)
        if (prev[j].pid == p->pid) {
          delta -= prev[j].cpu_ticks;
          break;
        }
      percent[i] = elapsed ? delta * 100 / elapsed : 0;
      if (percent[i] > 100)
        percent[i] = 100;
      int j = i;
      while (j && percent[order[j-1]] < percent[i]) {
        order[j] = order[j-1];
        j--;
      }
      order[j] = i;
    }
    if (!frames)
      printf("\033[H\033[2J");
    printf("KERNEL ALCHEMY   %d tasks   %d running   %d ready   tick %u\n",
           n, running, ready, now);
    printf("PID\tCPU%%\tVKiB\tSTATE\tTICKETS\tWAITMAX\tSAVES\tNAME\n");
    for (int j = 0; j < n; j++) {
      int i = order[j];
      struct procinfo *p = &rows[i];
      for (int k = 0; p->name[k]; k++)
        if (p->name[k] < 32 || p->name[k] > 126)
          p->name[k] = '?';
      printf("%d\t%d\t%lu\t%s\t%d\t%lu\t%lu\t%s\n", p->pid, percent[i],
             p->vbytes / 1024, state[p->state], p->tickets, p->maxwait,
             p->rescues, p->name);
    }
    old = n;
    if (frames && --frames == 0)
      return 0;
    if (!frames)
      printf("\nEnter to close   |   history for past events\n");
  }
}

int
main(int argc, char **argv)
{
  if (argc == 2 && atoi(argv[1]) > 0)
    exit(monitor(atoi(argv[1])));
  if (argc != 1) {
    fprintf(2, "usage: top [frames]\n");
    exit(1);
  }
  int child = fork();
  if (child < 0)
    exit(1);
  if (!child)
    exit(monitor(0));
  char line[128];
  gets(line, sizeof line);
  kill(child);
  wait(0);
  exit(0);
}
