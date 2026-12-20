#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  int mask = 0x7fffffff; // Without a mask, trace all current calls.
  int cmd = 1;

  if (argc > 1 && argv[1][0] >= '0' && argv[1][0] <= '9') {
    mask = 0;
    for (char *s = argv[1]; *s; s++) {
      int digit = *s - '0';
      if (digit < 0 || digit > 9 || mask > (0x7fffffff - digit) / 10)
        goto usage;
      mask = mask * 10 + digit;
    }
    cmd = 2;
  }
  if (argc <= cmd || argv[cmd][0] == '-')
    goto usage;

  if (trace(mask) < 0) {
    fprintf(2, "trace: cannot enable tracing\n");
    exit(1);
  }
  exec(argv[cmd], &argv[cmd]);
  trace(0); // Keep the error message readable if exec fails.
  fprintf(2, "trace: exec %s failed\n", argv[cmd]);
  exit(1);

usage:
  fprintf(2, "usage: trace [mask] command [args ...]\n");
  exit(1);
}
