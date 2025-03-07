// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

static int refcount[(PHYSTOP - KERNBASE) >> PGSHIFT]; // reference count array
// struct spinlock reflock;

struct run
{
  struct run *next;
};

struct
{
  struct spinlock lock;
  struct run *freelist;
  uint64 nfree;
} kmem;

int 
getRefCount(void *pa)
{
  return refcount[(PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT];
}

void 
incrementRefCount(void *pa)
{
  acquire(&kmem.lock);
  // acquire(&reflock);
  refcount[(PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT] += 1;
  // release(&reflock);
  release(&kmem.lock);
}

void 
decrementRefCount(void *pa)
{
  // if (refcount[(PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT] <= 0){
  //   return;
  // }
  //int index = (PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT;
  //printf("Before decrement: refcount[%d] = %d\n", index, refcount[index]);
  acquire(&kmem.lock);
  // acquire(&reflock);
  refcount[(PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT] -= 1;
  // acquire(&reflock);
  release(&kmem.lock);
  //printf("After decrement: refcount[%d] = %d\n", index, refcount[index]);
}

void kinit()
{
  initlock(&kmem.lock, "kmem");
  freerange(end, (void *)PHYSTOP);
}

void freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char *)PGROUNDUP((uint64)pa_start);
  for (; p + PGSIZE <= (char *)pa_end; p += PGSIZE){
    incrementRefCount(p);
    kfree(p);
  }
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void kfree(void *pa)
{
  int index = (PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT;

  decrementRefCount((void *)pa);
  if (refcount[index] > 0){
    // if (refcount[index] > 0){
      return;
    // }
  }

  // only do kfree if reference count of the pa = 0
  // if (refcount[index] < 0){
  //   // printf("kfree: refcount[%d] = %d\n", (PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT, refcount[(PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT]);
  //   return;
  // }
  // if (refcount[(PGROUNDDOWN((uint64)pa) - KERNBASE) >> PGSHIFT] != 0){
  //   panic("kfree: page reference count is negative");
  // }

  struct run *r;

  if (((uint64)pa % PGSIZE) != 0 || (char *)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run *)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  kmem.nfree++;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r){
    kmem.freelist = r->next;
    kmem.nfree--;
    // if (refcount[(PGROUNDDOWN((uint64)r) - KERNBASE) >> PGSHIFT] != 0){
    //   panic("kalloc: invalid reference count");
    // }
    refcount[(PGROUNDDOWN((uint64)r) - KERNBASE) >> PGSHIFT] = 1;
  }
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}

uint64
sys_nfree(void)
{
  return kmem.nfree;
}
