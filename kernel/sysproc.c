#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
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
  argaddr(0, &p);
  return wait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int n;

  argint(0, &n);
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

  argint(0, &n);
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(killed(myproc())){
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

  argint(0, &pid);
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

// Reads the seed argument from userspace and passes it to the kernel PRNG.
uint64
sys_lcg_srand(void)
{
  int seed;

  argint(0, &seed);
  lcg_srand((uint)seed);

  return 0;
}

// Returns the next pseudo-random number to userspace.
uint64
sys_lcg_rand(void)
{
  return lcg_rand();
}

// Changes the group id of the calling process.
// The gid is later used by the Israeli lock to decide whether two
// processes are in the same group.
uint64
sys_setgid(void)
{
  int gid;

  // Read the first argument passed from userspace.
  argint(0, &gid);

  // We update only the calling process's gid.
  myproc()->gid = gid;

  return 0;
}

// Returns the group id of the calling process.
uint64
sys_getgid(void)
{
  return myproc()->gid;
}

// Reads the favoritism coefficient from userspace and asks the kernel
// Israeli lock implementation to create a new lock.
uint64
sys_israeli_create(void)
{
  int favoritism;

  argint(0, &favoritism);
  return israeli_create(favoritism);
}

// Reads the lock id from userspace and tries to acquire that Israeli lock.
// If the lock is busy, the implementation will sleep instead of busy-waiting.
uint64
sys_israeli_acquire(void)
{
  int lock_id;

  argint(0, &lock_id);
  return israeli_acquire(lock_id);
}

// Reads the lock id from userspace and releases the lock.
// The next owner is chosen according to FIFO plus favoritism.
uint64
sys_israeli_release(void)
{
  int lock_id;

  argint(0, &lock_id);
  return israeli_release(lock_id);
}

// Reads the lock id from userspace and destroys the lock if it is safe
// to do so.
uint64
sys_israeli_destroy(void)
{
  int lock_id;

  argint(0, &lock_id);
  return israeli_destroy(lock_id);
}

uint64
sys_race_reset(void)
{
  int teams;
  int target;

  argint(0, &teams);
  argint(1, &target);

  return race_reset(teams, target);
}

uint64
sys_race_increment(void)
{
  int team_id;

  argint(0, &team_id);

  return race_increment(team_id);
}

uint64
sys_race_score(void)
{
  int team_id;

  argint(0, &team_id);

  return race_score(team_id);
}

uint64
sys_race_winner(void)
{
  return race_winner();
}