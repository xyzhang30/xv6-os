// Sleeping locks

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "sleeplock.h"

void
initsleeplock(struct sleeplock *lk, char *name)
{
  initlock(&lk->lk, "sleep lock");
  lk->name = name;  //optional
  lk->locked = 0;
  lk->pid = 0;  //which process currently holds the lock
}

void
acquiresleep(struct sleeplock *lk)
{
  acquire(&lk->lk);  //acquire guardlock
  while (lk->locked) {
    sleep(lk, &lk->lk); 
  }
  lk->locked = 1;
  lk->pid = myproc()->pid;
  release(&lk->lk);  //release guardlock
}

void
releasesleep(struct sleeplock *lk)
{
  acquire(&lk->lk); //acquire guardlock
  lk->locked = 0;
  lk->pid = 0;
  wakeup(lk); //wake up any thread currently waiting
  release(&lk->lk); //release guardlock
}

int
holdingsleep(struct sleeplock *lk)
{
  int r;
  
  acquire(&lk->lk);
  r = lk->locked && (lk->pid == myproc()->pid);
  release(&lk->lk);
  return r;
}



