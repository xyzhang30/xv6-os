#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "proc.h"
#include "defs.h"

struct cpu cpus[NCPU];

struct proc proc[NPROC];

struct proc *initproc;

int nextpid = 1;
struct spinlock pid_lock;
struct spinlock pgtablewalk_lock;

extern void forkret(void);
static void wakeup1(struct proc *chan);

extern char trampoline[]; // trampoline.S

void
procinit(void)
{
  struct proc *p;
  
  initlock(&pid_lock, "nextpid");
  initlock(&pgtablewalk_lock, "trap_va");
  for(p = proc; p < &proc[NPROC]; p++) {
      initlock(&p->lock, "proc");

      // Allocate a page for the process's kernel stack.
      // Map it high in memory, followed by an invalid
      // guard page.
      char *pa = kalloc();
      if(pa == 0)
        panic("kalloc");
      uint64 va = KSTACK((int) (p - proc));
      kvmmap(va, (uint64)pa, PGSIZE, PTE_R | PTE_W);
      p->kstack = va;
  }
  kvminithart();
}

// Must be called with interrupts disabled,
// to prevent race with process being moved
// to a different CPU.
int
cpuid()
{
  int id = r_tp();
  return id;
}

// Return this CPU's cpu struct.
// Interrupts must be disabled.
struct cpu*
mycpu(void) {
  int id = cpuid();
  struct cpu *c = &cpus[id];
  return c;
}

// Return the current struct proc *, or zero if none.
struct proc*
myproc(void) {
  push_off();
  struct cpu *c = mycpu();
  struct proc *p = c->proc;
  pop_off();
  return p;
}

int
allocpid() {
  int pid;
  
  acquire(&pid_lock);
  pid = nextpid;
  nextpid = nextpid + 1;
  release(&pid_lock);

  return pid;
}

// Look in the process table for an UNUSED proc.
// If found, initialize state required to run in the kernel,
// and return with p->lock held.
// If there are no free procs, return 0.
struct proc*
allocproc(void)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->state == UNUSED) {
      goto found;
    } else {
      release(&p->lock);
    }
  }
  return 0;

found:
  p->pid = allocpid();

  // Allocate a trapframe page.
  if((p->trapframe = (struct trapframe *)kalloc()) == 0){
    release(&p->lock);
    return 0;
  }

  // An empty user page table.
  p->pagetable = proc_pagetable(p);
  p->trap_va = TRAPFRAME;
  // Set up new context to start executing at forkret,
  // which returns to user space.
  memset(&p->context, 0, sizeof(p->context));
  p->context.ra = (uint64)forkret;
  p->context.sp = p->kstack + PGSIZE;
  p->is_thread = 0;
  return p;
}

// free a proc structure and the data hanging from it,
// including user pages.
// p->lock must be held.
void
freeproc(struct proc *p)
{
  // if(p->trapframe)
  //   kfree((void*)p->trapframe);
  // p->trapframe = 0;

  // if(p->is_thread){
  //   uvmunmap(p->pagetable, p->trap_va, PGSIZE, 1);
  // }

  if(p->is_thread) {
    uvmunmap(p->pagetable, p->trap_va, PGSIZE, 1);
  } else {
    if(p->trapframe) {
      kfree((void*)p->trapframe);
      p->trapframe = 0;
    }
  }


  if(!p->is_thread && p->pagetable){ // only free the page table if p is a process 
    proc_freepagetable(p->pagetable, p->sz);
  }
  p->pagetable = 0;
  p->sz = 0;
  p->pid = 0;
  p->parent = 0;
  p->main_parent = 0;
  p->name[0] = 0;
  p->chan = 0;
  p->killed = 0;
  p->xstate = 0;
  p->state = UNUSED;
}

// ________________ORIGINAL FREEPROC_______________
// static void
// freeproc(struct proc *p)
// {
//   if(p->trapframe)
//     kfree((void*)p->trapframe);
//   p->trapframe = 0;
//   if(p->pagetable)
//     proc_freepagetable(p->pagetable, p->sz);
//   p->pagetable = 0;
//   p->sz = 0;
//   p->pid = 0;
//   p->parent = 0;
//   p->name[0] = 0;
//   p->chan = 0;
//   p->killed = 0;
//   p->xstate = 0;
//   p->state = UNUSED;
// }
// ________________ORIGINAL FREEPROC_______________


// Create a page table for a given process,
// with no user pages, but with trampoline pages.
pagetable_t
proc_pagetable(struct proc *p)
{
  pagetable_t pagetable;

  // An empty page table.
  pagetable = uvmcreate();

  // map the trampoline code (for system call return)
  // at the highest user virtual address.
  // only the supervisor uses it, on the way
  // to/from user space, so not PTE_U.
  mappages(pagetable, TRAMPOLINE, PGSIZE,
           (uint64)trampoline, PTE_R | PTE_X);

  // map the trapframe just below TRAMPOLINE, for trampoline.S.
  mappages(pagetable, TRAPFRAME, PGSIZE,
           (uint64)(p->trapframe), PTE_R | PTE_W);

  return pagetable;
}

// Free a process's page table, and free the
// physical memory it refers to.
void
proc_freepagetable(pagetable_t pagetable, uint64 sz)
{
  uvmunmap(pagetable, TRAMPOLINE, PGSIZE, 0);
  uvmunmap(pagetable, TRAPFRAME, PGSIZE, 0);
  if(sz > 0)
    uvmfree(pagetable, sz);
}

// a user program that calls exec("/init")
// od -t xC initcode
uchar initcode[] = {
  0x17, 0x05, 0x00, 0x00, 0x13, 0x05, 0x45, 0x02,
  0x97, 0x05, 0x00, 0x00, 0x93, 0x85, 0x35, 0x02,
  0x93, 0x08, 0x70, 0x00, 0x73, 0x00, 0x00, 0x00,
  0x93, 0x08, 0x20, 0x00, 0x73, 0x00, 0x00, 0x00,
  0xef, 0xf0, 0x9f, 0xff, 0x2f, 0x69, 0x6e, 0x69,
  0x74, 0x00, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00
};

// Set up first user process.
void
userinit(void)
{
  struct proc *p;

  p = allocproc();
  initproc = p;
  
  // allocate one user page and copy init's instructions
  // and data into it.
  uvminit(p->pagetable, initcode, sizeof(initcode));
  p->sz = PGSIZE;

  // prepare for the very first "return" from kernel to user.
  p->trapframe->epc = 0;      // user program counter
  p->trapframe->sp = PGSIZE;  // user stack pointer

  safestrcpy(p->name, "initcode", sizeof(p->name));
  p->cwd = namei("/");

  p->state = RUNNABLE;

  release(&p->lock);
}

// Grow or shrink user memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint sz;
  struct proc *p = myproc();
  struct proc *main_proc;

  if(p->is_thread)
    main_proc = p->main_parent;
  else
    main_proc = p;
  
  sz = main_proc->sz;
  
  if(n > 0){
    if((sz = uvmalloc(p->pagetable, sz, sz + n)) == 0) {
      return -1;
    }
  } else if(n < 0){
    sz = uvmdealloc(p->pagetable, sz, sz + n);
  }
  main_proc->sz = sz;

  for(struct proc *np = proc; np < &proc[NPROC]; np++){
    if(np->is_thread && np->main_parent == main_proc) {
      np->sz = sz;
    }
  }

  p->sz = sz;

  return 0;
}

// _____ ORIGINAL GROWPROC _________
// int
// growproc(int n)
// {
//   uint sz;
//   struct proc *p = myproc();
  
//   sz = p->sz;

//   if(n > 0){
//     if((sz = uvmalloc(p->pagetable, sz, sz + n)) == 0) {
//       return -1;
//     }
//   } else if(n < 0){
//     sz = uvmdealloc(p->pagetable, sz, sz + n);
//   }
//   p->sz = sz;
//   return 0;
// }
// _____ ORIGINAL GROWPROC _________


// Create a new process, copying the parent.
// Sets up child kernel stack to return as if from fork() system call.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *p = myproc();
  printf("parent proc: %d\n", p->pid);

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy user memory from parent to child.
  if(uvmcopy(p->pagetable, np->pagetable, p->sz) < 0){
    freeproc(np);
    release(&np->lock);
    return -1;
  }
  np->sz = p->sz;

  np->parent = p;
  np->main_parent = np;

  // copy saved user registers.
  *(np->trapframe) = *(p->trapframe);

  // Cause fork to return 0 in the child.
  np->trapframe->a0 = 0;

  // increment reference counts on open file descriptors.
  for(i = 0; i < NOFILE; i++)
    if(p->ofile[i])
      np->ofile[i] = filedup(p->ofile[i]);
  np->cwd = idup(p->cwd);

  safestrcpy(np->name, p->name, sizeof(p->name));

  pid = np->pid;

  np->state = RUNNABLE;

  release(&np->lock);

  return pid;
}

// Pass p's abandoned children to init.
// Caller must hold p->lock.
void
reparent(struct proc *p)
{
  struct proc *pp;

  for(pp = proc; pp < &proc[NPROC]; pp++){
    // this code uses pp->parent without holding pp->lock.
    // acquiring the lock first could cause a deadlock
    // if pp or a child of pp were also in exit()
    // and about to try to lock p.
    if(pp->parent == p){
      // pp->parent can't change between the check and the acquire()
      // because only the parent changes it, and we're the parent.
      acquire(&pp->lock);
      pp->parent = initproc;
      // we should wake up init here, but that would require
      // initproc->lock, which would be a deadlock, since we hold
      // the lock on one of init's children (pp). this is why
      // exit() always wakes init (before acquiring any locks).
      release(&pp->lock);
    }
  }
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait().
void
exit(int status)
{
  struct proc *p = myproc();
  printf("EXIT: pid=%d name=%s is_thread=%d\n", p->pid, p->name, p->is_thread);

  if(p == initproc)
    panic("init exiting");

  if (!p->is_thread){ //only close all open files when a process is exiting (not for threads)
    // Close all open files.
    for(int fd = 0; fd < NOFILE; fd++){
      if(p->ofile[fd]){
        struct file *f = p->ofile[fd];
        fileclose(f);
        p->ofile[fd] = 0;
      }
    }
  }

  // if (!p->is_thread) {
  //   struct proc *np;
  //   // Mark all child threads as killed and wake them up.
  //   acquire(&p->lock);
  //   for (np = proc; np < &proc[NPROC]; np++) {
  //     if (np->is_thread && np->main_parent == p) {
  //       acquire(&np->lock);
  //       np->killed = 1;
  //       if (np->state == SLEEPING) {
  //         np->state = RUNNABLE;
  //       }
  //       release(&np->lock);
  //     }
  //   }
  //   release(&p->lock);
  
  //   // Now wait until all child threads have exited.
  //   acquire(&p->lock);
  //   for (;;) {
  //     int alive = 0;
  //     // For each child thread, check its state.
  //     for (np = proc; np < &proc[NPROC]; np++) {
  //       if (np->is_thread && np->main_parent == p) {
  //         acquire(&np->lock);
  //         if (np->state != ZOMBIE) {
  //           alive++;  // Count threads still active.
  //         } else {
  //           // If the thread has exited, clean it up.
  //           freeproc(np);
  //         }
  //         release(&np->lock);
  //       }
  //     }
  //     if (alive == 0)  // No active child threads remain.
  //       break;
      
  //     // Sleep on the parent's channel until a child wakes us up.
  //     sleep(p, &p->lock);
  //   }
  //   release(&p->lock);
  // }
  if (!p->is_thread) {
    // mark all child threads as killed and wake them up to exit
    struct proc *np;
    acquire(&p->lock);
    for (np = proc; np < &proc[NPROC]; np++) {
      if (np->is_thread && np->main_parent == p) {
        acquire(&np->lock);
        np->killed = 1; 
        if (np->state == SLEEPING) {  
          np->state = RUNNABLE;
        }
        release(&np->lock);
      }
    }
    release(&p->lock);
  
    // wait for all child threads to exit.
    acquire(&p->lock);
    for (;;) {
      int alive = 0;
      for (np = proc; np < &proc[NPROC]; np++) {
        if (np->is_thread && np->main_parent == p) {
          acquire(&np->lock);
          if (np->state != ZOMBIE) {
            alive++; // count number of alive child threads
          } else {  
            freeproc(np);
          }
          release(&np->lock);
        }
      }
      if (alive == 0) // if the looping through all procs didn't find a child
        break; // break from waiting
      sleep(p, &p->lock); // sleep until some child exits
    }
    release(&p->lock);
  }

  if (!p->is_thread && p->cwd) {
    begin_op();
    iput(p->cwd);
    end_op();
    p->cwd = 0;
  }
  // we might re-parent a child to init. we can't be precise about
  // waking up init, since we can't acquire its lock once we've
  // acquired any other proc lock. so wake up init whether that's
  // necessary or not. init may miss this wakeup, but that seems
  // harmless.
  acquire(&initproc->lock);
  wakeup1(initproc);
  release(&initproc->lock);

  // grab a copy of p->parent, to ensure that we unlock the same
  // parent we locked. in case our parent gives us away to init while
  // we're waiting for the parent lock. we may then race with an
  // exiting parent, but the result will be a harmless spurious wakeup
  // to a dead or wrong process; proc structs are never re-allocated
  // as anything else.
  acquire(&p->lock);
  struct proc *original_parent = p->main_parent;
  if (p->pid == p->main_parent->pid){
    original_parent = p->parent;
  }
  release(&p->lock);
  
  // we need the parent's lock in order to wake it up from wait().
  // the parent-then-child rule says we have to lock it first.
  acquire(&original_parent->lock);

  acquire(&p->lock);

  // Give any children to init.
  if (!p->is_thread){
    reparent(p);
  }

  printf("original parent to be woken up by %d: %d\n", p->pid, original_parent->pid);
  // Parent might be sleeping in wait().
  wakeup1(original_parent);

  p->xstate = status;
  p->state = ZOMBIE;

  release(&original_parent->lock);
  // printf("exited\n");

  printf("calling scheduler\n");
  // Jump into the scheduler, never to return.
  sched();
  panic("zombie exit");
}


// _____________ORIGINAL EXIT_______________
// void
// exit(int status)
// {
//   struct proc *p = myproc();

//   if(p == initproc)
//     panic("init exiting");

//   // Close all open files.
//   for(int fd = 0; fd < NOFILE; fd++){
//     if(p->ofile[fd]){
//       struct file *f = p->ofile[fd];
//       fileclose(f);
//       p->ofile[fd] = 0;
//     }
//   }

//   begin_op();
//   iput(p->cwd);
//   end_op();
//   p->cwd = 0;

//   // we might re-parent a child to init. we can't be precise about
//   // waking up init, since we can't acquire its lock once we've
//   // acquired any other proc lock. so wake up init whether that's
//   // necessary or not. init may miss this wakeup, but that seems
//   // harmless.
//   acquire(&initproc->lock);
//   wakeup1(initproc);
//   release(&initproc->lock);

//   // grab a copy of p->parent, to ensure that we unlock the same
//   // parent we locked. in case our parent gives us away to init while
//   // we're waiting for the parent lock. we may then race with an
//   // exiting parent, but the result will be a harmless spurious wakeup
//   // to a dead or wrong process; proc structs are never re-allocated
//   // as anything else.
//   acquire(&p->lock);
//   struct proc *original_parent = p->parent;
//   release(&p->lock);
  
//   // we need the parent's lock in order to wake it up from wait().
//   // the parent-then-child rule says we have to lock it first.
//   acquire(&original_parent->lock);

//   acquire(&p->lock);

//   // Give any children to init.
//   reparent(p);

//   // Parent might be sleeping in wait().
//   wakeup1(original_parent);

//   p->xstate = status;
//   p->state = ZOMBIE;

//   release(&original_parent->lock);

//   // Jump into the scheduler, never to return.
//   sched();
//   panic("zombie exit");
// }
// _____________ORIGINAL EXIT_______________


// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
int
wait(uint64 addr)
{
  struct proc *np;
  int havekids, pid;
  struct proc *p = myproc();

  // hold p->lock for the whole time to avoid lost
  // wakeups from a child's exit().
  acquire(&p->lock); 

  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(np = proc; np < &proc[NPROC]; np++){
      // this code uses np->parent without holding np->lock.
      // acquiring the lock first would cause a deadlock,
      // since np might be an ancestor, and we already hold p->lock.
      if(np->is_thread == 0 && np->parent == p){  //only wait on child procs not threads
        // np->parent can't change between the check and the acquire()
        // because only the parent changes it, and we're the parent.
        acquire(&np->lock);
        havekids = 1;
        if(np->state == ZOMBIE){
          // Found one.
          pid = np->pid;
          if(addr != 0 && copyout(p->pagetable, addr, (char *)&np->xstate,
                                  sizeof(np->xstate)) < 0) {
            release(&np->lock);
            release(&p->lock);
            return -1;
          }
          freeproc(np);
          release(&np->lock);
          release(&p->lock);
          return pid;
        }
        release(&np->lock);
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || p->killed){
      release(&p->lock);
      return -1;
    }
    
    // Wait for a child to exit.
    sleep(p, &p->lock);  //DOC: wait-sleep
  }
}

// Per-CPU process scheduler.
// Each CPU calls scheduler() after setting itself up.
// Scheduler never returns.  It loops, doing:
//  - choose a process to run.
//  - swtch to start running that process.
//  - eventually that process transfers control
//    via swtch back to the scheduler.
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();
  
  c->proc = 0;
  for(;;){
    // Avoid deadlock by giving devices a chance to interrupt.
    intr_on();

    // Run the for loop with interrupts off to avoid
    // a race between an interrupt and WFI, which would
    // cause a lost wakeup.
    intr_off();

    int found = 0;
    for(p = proc; p < &proc[NPROC]; p++) {
      acquire(&p->lock);
      if(p->state == RUNNABLE) {
        // Switch to chosen process.  It is the process's job
        // to release its lock and then reacquire it
        // before jumping back to us.
        p->state = RUNNING;
        c->proc = p;
        swtch(&c->scheduler, &p->context);

        // Keeping track of scheduler invocations for the monitor thread
        c->times++;

        // Process is done running for now.
        // It should have changed its p->state before coming back.
        c->proc = 0;

        found = 1;
      }

      // ensure that release() doesn't enable interrupts.
      // again to avoid a race between interrupt and WFI.
      c->intena = 0;

      release(&p->lock);
    }
    if(found == 0){
      asm volatile("wfi");
    }
  }
}

// Switch to scheduler.  Must hold only p->lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->noff, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
  int intena;
  struct proc *p = myproc();

  if(!holding(&p->lock))
    panic("sched p->lock");
  if(mycpu()->noff != 1)
    panic("sched locks");
  if(p->state == RUNNING)
    panic("sched running");
  if(intr_get())
    panic("sched interruptible");

  intena = mycpu()->intena;
  swtch(&p->context, &mycpu()->scheduler);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  struct proc *p = myproc();
  acquire(&p->lock);
  p->state = RUNNABLE;
  sched();
  release(&p->lock);
}

// A fork child's very first scheduling by scheduler()
// will swtch to forkret.
void
forkret(void)
{
  static int first = 1;

  // Still holding p->lock from scheduler.
  release(&myproc()->lock);

  if (first) {
    // File system initialization must be run in the context of a
    // regular process (e.g., because it calls sleep), and thus cannot
    // be run from main().
    first = 0;
    fsinit(ROOTDEV);
  }

  usertrapret();
}

// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  struct proc *p = myproc();
  
  // Must acquire p->lock in order to
  // change p->state and then call sched.
  // Once we hold p->lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup locks p->lock),
  // so it's okay to release lk.
  if(lk != &p->lock){  //DOC: sleeplock0
    acquire(&p->lock);  //DOC: sleeplock1
    release(lk);
  }

  // Go to sleep.
  p->chan = chan;
  p->state = SLEEPING;

  sched();

  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  if(lk != &p->lock){
    release(&p->lock);
    acquire(lk);
  }
}

// Wake up all processes sleeping on chan.
// Must be called without any p->lock.
void
wakeup(void *chan)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->state == SLEEPING && p->chan == chan) {
      p->state = RUNNABLE;
    }
    release(&p->lock);
  }
}

// Wake up p if it is sleeping in wait(); used by exit().
// Caller must hold p->lock.
static void
wakeup1(struct proc *p)
{
  if(!holding(&p->lock))
    panic("wakeup1");
  if(p->chan == p && p->state == SLEEPING) {
    p->state = RUNNABLE;
  }
}

// Kill the process with the given pid.
// The victim won't exit until it tries to return
// to user space (see usertrap() in trap.c).
int
kill(int pid)
{
  struct proc *p;

  for(p = proc; p < &proc[NPROC]; p++){
    acquire(&p->lock);
    if(p->pid == pid){
      p->killed = 1;
      if(p->state == SLEEPING){
        // Wake process from sleep().
        p->state = RUNNABLE;
      }
      release(&p->lock);
      return 0;
    }
    release(&p->lock);
  }
  return -1;
}

// Copy to either a user address, or kernel address,
// depending on usr_dst.
// Returns 0 on success, -1 on error.
int
either_copyout(int user_dst, uint64 dst, void *src, uint64 len)
{
  struct proc *p = myproc();
  if(user_dst){
    return copyout(p->pagetable, dst, src, len);
  } else {
    memmove((char *)dst, src, len);
    return 0;
  }
}

// Copy from either a user address, or kernel address,
// depending on usr_src.
// Returns 0 on success, -1 on error.
int
either_copyin(void *dst, int user_src, uint64 src, uint64 len)
{
  struct proc *p = myproc();
  if(user_src){
    return copyin(p->pagetable, dst, src, len);
  } else {
    memmove(dst, (char*)src, len);
    return 0;
  }
}

// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  struct proc *p;
  char *state;

  printf("\n");
  for(p = proc; p < &proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
    printf("%d %s %s", p->pid, state, p->name);
    printf("\n");
  }
}

void monitor_thread(void) {
  volatile struct cpu *mcpus = cpus;
  uint64 prev_times[NCPU];

  for (int c = 0; c < NCPU; c++) {
    mcpus[c].times = 0;
    prev_times[c] = 0;
  }

  printf("Monitor thread running on CPU %d\n", cpuid());

  for (;;) {
    // Wait for a bit before checking the CPU status again
    for (volatile int j = 0; j < 100000000; j++);

    for (int c = 0; c < (NCPU - 1); c++) {
      // We only want to check cases in which the CPU is not idle
      if (mcpus[c].proc != 0) {
        uint64 times = mcpus[c].times;

        // If the scheduler hasn't been invoked for this CPU core since last check,
        // then it appears to be in a deadlock state
        if (times == prev_times[c]){
          printf("[Monitor] CPU %d -> No progress for a while on this core!\n", c);
          panic("[Monitor] Detected deadlock on CPU!");
        } else {
          prev_times[c] = times;
        }
      }
    }

  }
}


uint64 
clone(void* start_routine, void* arg1, void* arg2, void* stack)
{

  // printf("INSIDE CLONE\n");
  // create a new thread and TCB (thread control block) (struct proc)
  struct proc *tcb;
  struct proc *p = myproc();

  if((tcb = allocproc()) == 0){ // allocate the new tcb
    return -1;
  }
  printf("CLONE: parent = %d, new thread = %d\n", p->pid, tcb->pid);

  
  uint64 candidate_va = 0;

  acquire(&pgtablewalk_lock);
  // look for free page in the page table + map it
  for (candidate_va = TRAPFRAME - PGSIZE; candidate_va >= 0x1000; candidate_va -= PGSIZE) {
    if (kwalkaddr(p->pagetable, candidate_va) == 0) {
      break;
    }
  }
  
  if(candidate_va < 0x1000) {
    release(&pgtablewalk_lock);
    kfree(tcb->trapframe);
    freeproc(tcb);
    return -1;  // No available VA
  }
  
  if (mappages(p->pagetable, candidate_va, PGSIZE, (uint64)tcb->trapframe, PTE_R | PTE_W) < 0) {
    release(&pgtablewalk_lock);
    kfree(tcb->trapframe);
    freeproc(tcb);
    return -1;
  }

  tcb->trap_va = candidate_va;

  release(&pgtablewalk_lock);

  tcb->pagetable = p->pagetable; // threads share the same pagetable
  tcb->sz = p->sz;
  tcb->parent = p; // new proc's parent is current myproc
  tcb->main_parent = p->main_parent;
  tcb->is_thread = 1;

  // set epc, arg (a0, a1), and stack pointer from arguments
  tcb->trapframe->epc = (uint64)start_routine;
  tcb->trapframe->a0 = (uint64)arg1;
  tcb->trapframe->a1 = (uint64)arg2;
  tcb->stack_old = (uint64)stack;
  tcb->trapframe->sp = ((uint64)stack + (4096-1));
  tcb->trapframe->ra = (uint64)exit;
  
  tcb->state = RUNNABLE;
  
  release(&tcb->lock);

  // printf("\nafter clone pid: %d\n", tcb->pid);
  return tcb->pid;
}


uint64
join(void **stack)
{
  // printf("JOIN called\n");
  struct proc *np;
  int havekids, pid;

  struct proc *p = myproc();
  // printf("JOIN called on pid = %d \n", p->pid);
  // hold p->lock for the whole time to avoid lost
  // wakeups from a child's exit().
  acquire(&p->lock);

  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;

    for(np = proc; np < &proc[NPROC]; np++){
      // this code uses np->parent without holding np->lock.
      // acquiring the lock first would cause a deadlock,
      // since np might be an ancestor, and we already hold p->lock.
      if(np->is_thread == 1 && np->parent == p){ // threads that have p as parent
        // printf("found child\n");
        // np->parent can't change between the check and the acquire()
        // because only the parent changes it, and we're the parent.
        acquire(&np->lock);
        havekids = 1;
        if(np->state == ZOMBIE){
          // Found one.
          pid = np->pid;
          // *stack = (void *)np->trapframe->sp;
          // *stack = (void*)np->stack_base;
          // printf("new stack: %p\n", stack);
          if(copyout(p->pagetable, (uint64) stack, (char *)&(np->stack_old),
                                  sizeof(np->stack_old)) < 0) {
            release(&np->lock);
            release(&p->lock);
            // printf("STACK_OLD: %p\n", np->stack_old);
            // printf("JOIN returned -1 in copyout\n");
            return -1;
          }
          freeproc(np);
          release(&np->lock);
          release(&p->lock);
          // printf("STACK WHEN JOINING: %p\n", np->stack_old);
          return pid;
        }
        release(&np->lock);
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || p->killed){
      release(&p->lock);
      printf("JOIN returned -1 in no kids\n");
      return -1;
    }
    
    // Wait for a child to exit.
    sleep(p, &p->lock);  //DOC: wait-sleep

  }
}