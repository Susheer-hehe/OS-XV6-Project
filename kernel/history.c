#include "types.h"
#include "param.h"
#include "riscv.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "proc.h"
#include "defs.h"
#include "history.h"

_Static_assert(sizeof(struct event) * 16 == BSIZE, "history layout");
static struct event events[HISTORY_SIZE];
static struct spinlock guard;
static struct sleeplock writer;
static uint64 head;
static uint dirty[HISTORY_BLOCKS];
static int pending_blocks;

// Caller owns the process or holds its lock. No I/O on lifecycle paths.
void
recordevent(struct proc *p, int kind, int parent, int status)
{
  acquire(&guard);
  uint i = head % HISTORY_SIZE;
  struct event *e = &events[i];
  memset(e, 0, sizeof *e);
  e->seq = ++head;
  e->tick = r_time() / 1000000;
  e->kind = kind;
  if (p) {
    e->pid = p->pid;
    e->parent = parent;
    e->status = status;
    e->cpu = p->cpu_ticks;
    e->vbytes = p->vbytes;
    safestrcpy(e->name, p->name, sizeof e->name);
  }
  if (!dirty[i / 16]) {
    dirty[i / 16] = 1;
    pending_blocks++;
  }
  release(&guard);
}

void
historyinit(void)
{
  initlock(&guard, "history");
  initsleeplock(&writer, "history disk");
  for (int b = 0; b < HISTORY_BLOCKS; b++) {
    struct buf *buf = bread(ROOTDEV, FSSIZE + b);
    memmove(&events[b * 16], buf->data, BSIZE);
    brelse(buf);
  }
  for (int i = 0; i < HISTORY_SIZE; i++) {
    struct event *e = &events[i];
    e->name[15] = 0;
    if (e->seq && (e->seq - 1) % HISTORY_SIZE == i &&
        e->kind >= BOOT && e->kind <= EXIT) {
      if (e->seq > head)
        head = e->seq;
    } else
      e->seq = 0;
  }
  recordevent(0, BOOT, 0, 0);
}

void
flushhistory(void)
{
  acquiresleep(&writer);
  for (int b = 0; b < HISTORY_BLOCKS; b++) {
    acquire(&guard);
    if (!pending_blocks) {
      release(&guard);
      break;
    }
    int pending = dirty[b];
    release(&guard);
    if (!pending)
      continue;
    struct buf *buf = bread(ROOTDEV, FSSIZE + b);
    acquire(&guard);
    memmove(buf->data, &events[b * 16], BSIZE);
    dirty[b] = 0;
    pending_blocks--;
    release(&guard);
    bwrite(buf);
    brelse(buf);
  }
  releasesleep(&writer);
}

// Null buffer requests a flush. Sequence zero reads the latest record.
uint64
sys_history(void)
{
  uint64 addr, seq;
  argaddr(0, &addr);
  argaddr(1, &seq);
  if (!addr) {
    flushhistory();
    return 0;
  }
  acquire(&guard);
  if (!seq)
    seq = head;
  struct event row = events[(seq - 1) % HISTORY_SIZE];
  release(&guard);
  if (row.seq != seq)
    return -1;
  struct proc *p = myproc();
  return copyout(p->pagetable, p->sz, addr, (char *)&row, sizeof row);
}
