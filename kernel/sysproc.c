#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64
sys_exit(void)
{
  int n;
  if(argint(0, &n) < 0)
    return -1;
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  if(argaddr(0, &p) < 0)
    return -1;
  return wait(p);
}

uint64
sys_sbrk(void)
{
  int addr;
  int n;

  struct proc *p = myproc();

  if(argint(0, &n) < 0) //loads the first argument into n
    return -1;  // if argint failed
  
  addr = p->sz;  // sz is pointing to the curr heap end, i.e.: curr process size
  
  if (n > 0){
    // if ((addr + n) < MAXVA){
      // p->sz = addr + n;   // only increment process size, not actually allocating memory
    // }
    p->sz = addr + n;   // only increment process size, not actually allocating memory
  }
  if (n < 0){
    // if (growproc(n) < 0){
    //   return -1;
    // }
    uvmdealloc(p->pagetable, addr, addr + n);  //deallocate memory if argument is negative
    p->sz = addr + n;
  }
  
  return addr;  // return the start of the new allocated region (i.e.: end of old region)
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}
