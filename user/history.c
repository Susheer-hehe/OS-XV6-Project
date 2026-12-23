#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/history.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  if (argc == 2 && !strcmp(argv[1], "-w")) {
    for (;;) {
      history(0, 0);
      pause(10);
    }
  }
  int n = argc == 1 ? 20 : atoi(argv[1]);
  if (argc > 2 || n < 1 || n > HISTORY_SIZE) {
    fprintf(2, "usage: history [1..4096]\n");
    exit(1);
  }
  struct event e;
  history(0, 0);
  if (history(&e, 0) < 0)
    exit(1);
  uint64 end = e.seq;
  char *labels[] = {"BOOT", "FORK", "EXEC", "EXIT"};
  printf("SEQ\tTICK\tEVENT\tPID\tPPID\tCPU\tVKiB\tNAME / STATUS\n");
  for (uint64 seq = end > n ? end - n + 1 : 1; seq <= end; seq++) {
    if (history(&e, seq) < 0) {
      printf("%lu\t[unavailable]\n", seq);
      continue;
    }
    for (int j = 0; e.name[j]; j++)
      if (e.name[j] < 32 || e.name[j] > 126)
        e.name[j] = '?';
    printf("%lu\t%lu\t%s\t%d\t%d\t%lu\t%lu\t%s", e.seq, e.tick,
           labels[e.kind], e.pid, e.parent, e.cpu, e.vbytes / 1024, e.name);
    if (e.kind == EXIT)
      printf(" (%d)", e.status);
    printf("\n");
  }
  exit(0);
}
