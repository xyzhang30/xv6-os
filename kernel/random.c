// this file implements the read/write functionality of the RANDOM device 
// represented by dev/random inside the xv6 file system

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
} random;


//
// user write()s to the random device go here.
//
int
randomwrite(struct file *f, int user_src, uint64 src, int n) 
{
  acquire(&random.lock);
  release(&random.lock);

  // indicate that it read however many chars the user wanted it to read 
  return n;
}

static uint xorshift_state = 20040112;

char
xorshiftgenerator(void) {
    uint x = xorshift_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return (char)(xorshift_state = x);
}

//
// user read()s from the random device go here.
//
int
randomread(struct file *f, int user_dst, uint64 dst, int n)
{
    acquire(&random.lock);

    for (int i = 0; i < n/sizeof(char); i ++){
        char randchar = xorshiftgenerator();
        if (either_copyout(user_dst, dst + i, &randchar, sizeof(char)) < 0){
            break;
        }
    }

    release(&random.lock);
    return n;
}

void
randominit(void)
{
  initlock(&random.lock, "random");

  // connect read and write system calls
  // to randomread and randomwrite.
  devsw[RANDOM].read = randomread;
  devsw[RANDOM].write = randomwrite;
}
