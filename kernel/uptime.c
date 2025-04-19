// this file implements the read/write functionality of the UPTIME device 
// represented by dev/uptime inside the xv6 file system

#include <stdarg.h>

#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"
#include "proc.h"
#include "syscall.h"

struct {
  struct spinlock lock;
} uptime;


//
// user write()s to the uptime device go here.
//
int
uptimewrite(struct file *f, int user_src, uint64 src, int n) 
{
  acquire(&uptime.lock);
  release(&uptime.lock);

  // indicate that it read however many chars the user wanted it to read 
  return n;
}


static int
itoa(uint x, char *buf) //converts int to ascii and save it in the buffer
{
  if(x == 0){
    buf[0] = '0';
    return 1;
  }
  char tmp[16];
  int len = 0;
  while(x > 0){
    tmp[len++] = '0' + (x % 10);
    x /= 10;
  }
  // reverse into buf
  for(int j = 0; j < len; j++){
    buf[j] = tmp[len-1-j];
  }
  return len;
}


//
// user read()s from the uptime device go here.
//
int
uptimeread(struct file *f, int user_dst, uint64 dst, int n)
{
  acquire(&uptime.lock);

  if (f->off > 0){
    release(&uptime.lock);
    return 0;
  }

  // reading the clock ticks count
  acquire(&tickslock);
  uint64 t = ticks; //ticks from trap.c -- keeps track of how many ticks it's been in the clock
  release(&tickslock);

  //itoa
  char buf[16];
  int len = itoa(t, buf);
  buf[len++] = '\n';

  // copy buffer content to dst
  int tocopy = len < n ? len : n;
  if(either_copyout(user_dst, dst, buf, tocopy) < 0){
    release(&uptime.lock);
    return -1;
  }

  f->off = 1; 
  release(&uptime.lock);

  return n;
}



void
uptimeinit(void)
{
  initlock(&uptime.lock, "uptime");

  // connect read and write system calls
  // to uptimeread and uptimewrite.
  devsw[UPTIME].read = uptimeread;
  devsw[UPTIME].write = uptimewrite;
}
