#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

#define NISRAELI_LOCKS 15
#define ISRAELI_MAX_WAITERS 16

struct israeli_lock {
  int active;       // this slot is currently used
  int locked;       // the lock is currently held
  int favoritism;   // probability, in percent, to prefer same gid

  struct proc *owner;  // current lock holder

  // Fixed-size FIFO waiting queue.
  struct proc *queue[ISRAELI_MAX_WAITERS];
  int qsize;
};

static struct spinlock israeli_table_lock;
static struct israeli_lock israeli_locks[NISRAELI_LOCKS];

void
israelilockinit(void)
{
  initlock(&israeli_table_lock, "israeli_locks");

  for(int i = 0; i < NISRAELI_LOCKS; i++){
    israeli_locks[i].active = 0;
    israeli_locks[i].locked = 0;
    israeli_locks[i].favoritism = 0;
    israeli_locks[i].owner = 0;
    israeli_locks[i].qsize = 0;
  }
}

// Return true if lock_id is legal and points to an active lock.
// israeli_table_lock must already be held.
static int
valid_lock_id(int lock_id)
{
  return lock_id >= 0 &&
         lock_id < NISRAELI_LOCKS &&
         israeli_locks[lock_id].active;
}

// Return the index of p in the waiting queue, or -1 if p is not waiting.
static int
find_in_queue(struct israeli_lock *lk, struct proc *p)
{
  for(int i = 0; i < lk->qsize; i++){
    if(lk->queue[i] == p)
      return i;
  }

  return -1;
}

// Remove queue[idx] and shift the rest left.
// This preserves the relative FIFO order of all other waiters.
static void
remove_from_queue(struct israeli_lock *lk, int idx)
{
  for(int i = idx; i < lk->qsize - 1; i++)
    lk->queue[i] = lk->queue[i + 1];

  lk->queue[lk->qsize - 1] = 0;
  lk->qsize--;
}

// Choose the next owner according to the Israeli lock policy.
// First find the earliest waiter with the same gid.
// With probability favoritism%, choose it.
// Otherwise, choose the first waiter in FIFO order.
static int
choose_next_index(struct israeli_lock *lk, int gid)
{
  int same_gid_index = -1;

  for(int i = 0; i < lk->qsize; i++){
    if(lk->queue[i]->gid == gid){
      same_gid_index = i;
      break;
    }
  }

  if(same_gid_index == -1)
    return 0;

  // lcg_rand() % 100 gives a value in [0, 99].
  if((int)(lcg_rand() % 100) < lk->favoritism)
    return same_gid_index;

  return 0;
}

int
israeli_create(int favoritism)
{
  if(favoritism < 0 || favoritism > 100)
    return -1;

  acquire(&israeli_table_lock);

  for(int i = 0; i < NISRAELI_LOCKS; i++){
    if(israeli_locks[i].active == 0){
      israeli_locks[i].active = 1;
      israeli_locks[i].locked = 0;
      israeli_locks[i].favoritism = favoritism;
      israeli_locks[i].owner = 0;
      israeli_locks[i].qsize = 0;

      for(int j = 0; j < ISRAELI_MAX_WAITERS; j++)
        israeli_locks[i].queue[j] = 0;

      release(&israeli_table_lock);
      return i;
    }
  }

  release(&israeli_table_lock);
  return -1;
}

int
israeli_acquire(int lock_id)
{
  struct proc *p = myproc();

  acquire(&israeli_table_lock);

  if(!valid_lock_id(lock_id)){
    release(&israeli_table_lock);
    return -1;
  }

  struct israeli_lock *lk = &israeli_locks[lock_id];

  // A process may acquire immediately only if the lock is free
  // and no other process is already waiting.
  // This prevents new arrivals from bypassing the queue (prevent busy-waiting).
  if(lk->locked == 0 && lk->qsize == 0){
    lk->locked = 1;
    lk->owner = p;

    release(&israeli_table_lock);
    return 0;
  }

  // If the process cannot acquire immediately, put it in the queue.
  // Avoid duplicate insertion in case it wakes up and sleeps again.
  if(find_in_queue(lk, p) == -1){
    if(lk->qsize >= ISRAELI_MAX_WAITERS){
      release(&israeli_table_lock);
      return -1;
    }

    lk->queue[lk->qsize] = p;
    lk->qsize++;
  }

  // Sleep instead of busy-waiting.
  // sleep releases israeli_table_lock while the process sleeps,
  // and reacquires it before returning.
  while(valid_lock_id(lock_id) && lk->owner != p)
    sleep(lk, &israeli_table_lock);

  if(!valid_lock_id(lock_id)){
    release(&israeli_table_lock);
    return -1;
  }

  // At this point, release() already selected this process as owner.
  release(&israeli_table_lock);
  return 0;
}

int
israeli_release(int lock_id)
{
  struct proc *p = myproc();

  acquire(&israeli_table_lock);

  if(!valid_lock_id(lock_id)){
    release(&israeli_table_lock);
    return -1;
  }

  struct israeli_lock *lk = &israeli_locks[lock_id];

  // Only the owner can release the lock.
  if(lk->locked == 0 || lk->owner != p){
    release(&israeli_table_lock);
    return -1;
  }

  // If nobody is waiting, the lock becomes free.
  if(lk->qsize == 0){
    lk->locked = 0;
    lk->owner = 0;

    wakeup(lk);
    release(&israeli_table_lock);
    return 0;
  }

  // Choose one process from the existing queue.
  // Favoritism may change which queued process is chosen,
  // but no process outside the queue can bypass it.
  int next_index = choose_next_index(lk, p->gid);
  struct proc *next_owner = lk->queue[next_index];

  remove_from_queue(lk, next_index);

  // Transfer ownership directly to the chosen process.
  // The lock stays locked, but the owner changes.
  lk->owner = next_owner;
  lk->locked = 1;

  // Wake all sleepers on this lock.
  // Only the chosen owner will pass the condition in israeli_acquire().
  wakeup(lk);

  release(&israeli_table_lock);
  return 0;
}

int
israeli_destroy(int lock_id)
{
  acquire(&israeli_table_lock);

  if(!valid_lock_id(lock_id)){
    release(&israeli_table_lock);
    return -1;
  }

  struct israeli_lock *lk = &israeli_locks[lock_id];

  // Destroy only an unused lock.
  // This avoids leaving processes asleep on an invalid lock.
  if(lk->locked || lk->qsize > 0){
    release(&israeli_table_lock);
    return -1;
  }

  lk->active = 0;
  lk->locked = 0;
  lk->favoritism = 0;
  lk->owner = 0;
  lk->qsize = 0;

  for(int i = 0; i < ISRAELI_MAX_WAITERS; i++)
    lk->queue[i] = 0;

  wakeup(lk);

  release(&israeli_table_lock);
  return 0;
}