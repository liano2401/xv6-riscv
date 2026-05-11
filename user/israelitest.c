#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define NLOCKS 15
#define NPROC 8

#define EXAMPLE_NPROC 15
#define EXAMPLE_GROUPS 4

struct result {
  int idx;   // child creation index
  int pid;   // process id
  int gid;   // process group id
  int err;   // 0 on success, non-zero on error
};

// Read exactly sizeof(struct result) bytes from a pipe.
// This avoids depending on a single read() returning the whole struct.
int
read_result(int fd, struct result *r)
{
  int total = 0;
  int n;
  char *p = (char*)r;

  while(total < sizeof(*r)){
    n = read(fd, p + total, sizeof(*r) - total);
    if(n <= 0)
      return -1;
    total += n;
  }

  return 0;
}

// Print one test result in a simple format.
void
print_result(char *name, int ok)
{
  if(ok)
    printf("[OK] %s\n", name);
  else
    printf("[FAIL] %s\n", name);
}

// Basic error handling tests.
int
test_errors(void)
{
  int ok = 1;
  int id;
  int status;

  // Favoritism must be between 0 and 100.
  if(israeli_create(-1) != -1)
    ok = 0;

  if(israeli_create(101) != -1)
    ok = 0;

  // Invalid lock ids should fail.
  if(israeli_acquire(99) != -1)
    ok = 0;

  if(israeli_release(99) != -1)
    ok = 0;

  if(israeli_destroy(99) != -1)
    ok = 0;

  // Destroying a held lock should fail.
  id = israeli_create(50);
  if(id < 0)
    ok = 0;
  else {
    if(israeli_acquire(id) != 0)
      ok = 0;

    if(israeli_destroy(id) != -1)
      ok = 0;

    if(israeli_release(id) != 0)
      ok = 0;

    if(israeli_destroy(id) != 0)
      ok = 0;
  }

  // A process that does not own the lock must not be able to release it.
  id = israeli_create(50);
  if(id < 0)
    ok = 0;
  else {
    int pid = fork();

    if(pid == 0){
      if(israeli_release(id) == -1)
        exit(0);
      exit(1);
    }

    if(pid < 0)
      ok = 0;

    wait(&status);

    if(status != 0)
      ok = 0;

    if(israeli_destroy(id) != 0)
      ok = 0;
  }

  print_result("error cases", ok);
  return ok;
}

// Test that the kernel supports exactly NLOCKS Israeli locks.
int
test_create_limit(void)
{
  int ids[NLOCKS + 1];
  int ok = 1;

  for(int i = 0; i < NLOCKS + 1; i++)
    ids[i] = israeli_create(50);

  // The first 15 should succeed.
  for(int i = 0; i < NLOCKS; i++){
    if(ids[i] < 0)
      ok = 0;
  }

  // The 16th should fail because the array has 15 slots.
  if(ids[NLOCKS] != -1)
    ok = 0;

  for(int i = 0; i < NLOCKS; i++){
    if(ids[i] >= 0 && israeli_destroy(ids[i]) != 0)
      ok = 0;
  }

  print_result("create limit", ok);
  return ok;
}

// Bonus test based on the exact example from the assignment.
// It creates 15 processes, assigns each one a random gid,
// and lets them compete for one Israeli lock with favoritism 50.
int
test_assignment_example(void)
{
  int lock_id = israeli_create(50);
  int ok = 1;

  if(lock_id < 0){
    print_result("assignment example", 0);
    return 0;
  }

  lcg_srand(getpid());

  for(int i = 0; i < EXAMPLE_NPROC; i++){
    int pid = fork();

    if(pid == 0){
      int gid = lcg_rand() % EXAMPLE_GROUPS;
      setgid(gid);

      if(israeli_acquire(lock_id) < 0)
        exit(1);

      printf("Process %d (gid=%d) acquired the lock\n",
             getpid(), getgid());

      sleep(10);

      if(israeli_release(lock_id) < 0)
        exit(1);

      exit(0);
    }

    if(pid < 0)
      ok = 0;
  }

  for(int i = 0; i < EXAMPLE_NPROC; i++){
    int status;

    wait(&status);
    if(status != 0)
      ok = 0;
  }

  if(israeli_destroy(lock_id) != 0)
    ok = 0;

  print_result("assignment example", ok);
  return ok;
}

// Run an order test with a known queue order.
//
// The parent acquires the lock first, then forks children one by one.
// Since the parent holds the lock, the children must enter the waiting queue.
// After all children are waiting, the parent releases the lock.
// The order in which children acquire the lock is collected through a pipe.
int
run_order_test(int favoritism, int expected_gids[], char *name)
{
  int gids[NPROC] = {2, 1, 0, 3, 2, 1, 0, 3};
  int pfd[2];
  int lock_id;
  int ok = 1;
  struct result r;

  if(pipe(pfd) < 0){
    print_result(name, 0);
    return 0;
  }

  lock_id = israeli_create(favoritism);
  if(lock_id < 0){
    print_result(name, 0);
    return 0;
  }

  // The parent owns the lock first.
  // Its gid matters when favoritism is 100.
  setgid(2);

  if(israeli_acquire(lock_id) < 0){
    print_result(name, 0);
    return 0;
  }

  for(int i = 0; i < NPROC; i++){
    int pid = fork();

    if(pid == 0){
      close(pfd[0]);

      setgid(gids[i]);

      r.idx = i;
      r.pid = getpid();
      r.gid = getgid();
      r.err = 0;

      if(israeli_acquire(lock_id) < 0)
        r.err = 1;

      // This write happens only after the process acquired the lock.
      write(pfd[1], &r, sizeof(r));

      sleep(1);

      if(r.err == 0 && israeli_release(lock_id) < 0)
        exit(1);

      close(pfd[1]);
      exit(r.err);
    }

    if(pid < 0)
      ok = 0;

    // Give each child time to reach israeli_acquire() and enter the queue.
    sleep(3);
  }

  close(pfd[1]);

  // Now all children should be queued behind the parent.
  if(israeli_release(lock_id) < 0)
    ok = 0;

  for(int i = 0; i < NPROC; i++){
    if(read_result(pfd[0], &r) < 0){
      ok = 0;
      break;
    }

    printf("%s: acquire %d -> pid=%d gid=%d original_idx=%d\n",
           name, i, r.pid, r.gid, r.idx);

    if(r.err != 0)
      ok = 0;

    if(r.gid != expected_gids[i])
      ok = 0;
  }

  close(pfd[0]);

  for(int i = 0; i < NPROC; i++)
    wait(0);

  if(israeli_destroy(lock_id) != 0)
    ok = 0;

  print_result(name, ok);
  return ok;
}

int
main(void)
{
  int passed = 1;

  int expected_fifo[NPROC] = {2, 1, 0, 3, 2, 1, 0, 3};
  int expected_favor[NPROC] = {2, 2, 1, 1, 0, 0, 3, 3};

  printf("Israeli lock strong test started\n");

  if(!test_errors())
    passed = 0;

  if(!test_create_limit())
    passed = 0;

  // The example-style test from the assignment PDF.
  if(!test_assignment_example())
    passed = 0;

  // With favoritism 0, the lock should behave like FIFO.
  if(!run_order_test(0, expected_fifo, "favoritism 0 FIFO"))
    passed = 0;

  // With favoritism 100, same-gid waiters should be preferred.
  if(!run_order_test(100, expected_favor, "favoritism 100"))
    passed = 0;

  if(passed)
    printf("ALL ISRAELI LOCK TESTS PASSED\n");
  else
    printf("SOME ISRAELI LOCK TESTS FAILED\n");

  exit(passed ? 0 : 1);
}