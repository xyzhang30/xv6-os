// this file implements the read/write functionality of the ZERO device 
// represented by dev/zero inside the xv6 file system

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
} zero;


//
// user write()s to the zero device go here.
//
int
zerowrite(struct file *f, int user_src, uint64 src, int n) 
{
  // zero device also ignores anything that's written to it (same as null device)
  acquire(&zero.lock);
  release(&zero.lock);

  // indicate that it read however many chars the user wanted it to read 
  return n;
}


//
// user read()s from the null device go here.
//
int
zeroread(struct file *f, int user_dst, uint64 dst, int n)
{
    // user_dst is a flag --> 1 when dst is a user space addr, 0 when dst is a kernel space addr
    // dst is the addr to read from
    // n is the length to read
    
    acquire(&zero.lock);

    int nul = 0;
    for (int i = 0; i < n; i ++){
        if (either_copyout(user_dst, dst + i, &nul, 1) < 0){
            break;
        }
    }

    release(&zero.lock);
    return n;
}


void
zeroinit(void)
{
  initlock(&zero.lock, "zero");

  // connect read and write system calls
  // to zeroread and zerowrite.
  devsw[ZERO].read = zeroread;
  devsw[ZERO].write = zerowrite;
}
