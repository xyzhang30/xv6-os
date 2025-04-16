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

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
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


uint64 
sys_clone(void)
{
  // get the arguments 
  void (*start_routine)(void*, void*);
  void *arg1;
  void *arg2;
  void *stack;

  if (argaddr(0, (uint64 *)&start_routine) < 0 || 
      argaddr(1, (uint64 *)&arg1) < 0 || 
      argaddr(2, (uint64 *)&arg2) < 0 || 
      argaddr(3, (uint64 *)&stack) < 0) {
    return -1;
  } 

  // printf("STACK WHEN CREATING: %p\n", stack);
  return clone(start_routine, arg1, arg2, stack);
}

uint64
sys_join(void)
{
  void *stack;

  if (argaddr(0, (uint64 *)&stack) < 0){
    return -1;
  } 

  int i = join(stack);
  // printf("STACK WHEN JOINING: %p\n", stack);
  // return join(stack);
  return i;
  // return 0;
}