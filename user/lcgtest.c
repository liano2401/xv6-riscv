#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  // Set a fixed seed so the output is deterministic.
  // This helps us verify that the generator works correctly.
  lcg_srand(1);

  // Print the first 5 generated numbers.
  for(int i = 0; i < 5; i++){
    printf("%d\n", lcg_rand());
  }

  exit(0);
}