// Fixed disk format. Sequence numbers continue across boots.
#define HISTORY_SIZE (HISTORY_BLOCKS * 16)
struct event {
  uint64 seq, tick, cpu, vbytes;
  int pid, parent, status, kind;
  char name[16];
};
enum { BOOT, CREATE, EXEC, EXIT };
