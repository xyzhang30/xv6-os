// this file implements the read/write functionality of the NULL device 
// represented by dev/null inside the xv6 file system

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

struct {
    struct spinlock lock;
} nulldev;


//
// user write()s to the null device go here.
//
int
nullwrite(struct file *f, int user_src, uint64 src, int n) 
{
  // null device ignores anything that's written to it
  acquire(&nulldev.lock);
  release(&nulldev.lock);

  // indicate that it read however many chars the user wanted it to read 
  return n;
}


//
// user read()s from the null device go here.
//
int
nullread(struct file *f, int user_dst, uint64 dst, int n)
{
    acquire(&nulldev.lock);
    release(&nulldev.lock);
    return 0;
}

void
nullinit(void)
{
  initlock(&nulldev.lock, "nulldev");

  // connect read and write system calls
  // to nullread and nullwrite.
  devsw[NULLDEV].read = nullread;
  devsw[NULLDEV].write = nullwrite;
}
