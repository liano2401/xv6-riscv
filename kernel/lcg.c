#include "types.h"
#include "riscv.h"
#include "spinlock.h"
#include "defs.h"

// Global state of the pseudo-random number generator.
// This represents x_n in the LCG formula.
// It is static because only this file should access it directly.
static uint lcg_state = 1;

// Lock used to protect lcg_state.
// Several processes may call lcg_rand() or lcg_srand() at the same time,
// so we must prevent concurrent reads/writes to lcg_state.
static struct spinlock lcg_lock;

// Initializes the lock that protects the PRNG state.
// This function must be called once when the kernel starts.
void
lcginit(void)
{
  initlock(&lcg_lock, "lcg");
}

// Sets the seed of the pseudo-random generator.
// This corresponds to initializing x_0.
void
lcg_srand(uint seed)
{
  acquire(&lcg_lock);

  lcg_state = seed;

  release(&lcg_lock);
}

// Generates the next pseudo-random number using the LCG formula:
// Since uint is 32-bit in xv6, overflow automatically performs modulo 2^32.
uint
lcg_rand(void)
{
  uint x;

  acquire(&lcg_lock);

  lcg_state = 1664525 * lcg_state + 1013904223;
  x = lcg_state;

  release(&lcg_lock);

  return x;
}