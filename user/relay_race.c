#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define TEAMS 3
#define RUNNERS_PER_TEAM 5
#define TARGET_SCORE 30

void
print_final_scores(void)
{
  for(int team = 0; team < TEAMS; team++)
    printf("Team %d final score = %d\n", team, race_score(team));
}

void
run_race(int favoritism)
{
  int lock_id;
  int total_runners = TEAMS * RUNNERS_PER_TEAM;

  printf("\n=== Relay race with favoritism %d ===\n", favoritism);

  // Reset the shared kernel scores before each race
  if(race_reset(TEAMS, TARGET_SCORE) < 0){
    printf("race_reset failed\n");
    exit(1);
  }

  // The Israeli lock is the baton
  lock_id = israeli_create(favoritism);
  if(lock_id < 0){
    printf("israeli_create failed\n");
    exit(1);
  }

  // Create the runner processes
  for(int team = 0; team < TEAMS; team++){
    for(int runner = 0; runner < RUNNERS_PER_TEAM; runner++){
      int pid = fork();

      if(pid == 0){
        int score;

        // The gid represents the runner's team
        setgid(team);

        while(race_winner() == -1){

          // Take the baton
          if(israeli_acquire(lock_id) < 0)
            exit(1);

          // The race may have ended while this runner was waiting
          if(race_winner() != -1){
            israeli_release(lock_id);
            break;
          }

          // Critical section: only the baton holder updates the score
          score = race_increment(team);

          printf("Runner %d (Team %d) acquired the baton\n",
                 getpid(), getgid());
          printf("Team %d score = %d\n", getgid(), score);

          // Pass the baton
          if(israeli_release(lock_id) < 0)
            exit(1);

          sleep(1);
        }

        exit(0);
      }

      if(pid < 0){
        printf("fork failed\n");
        exit(1);
      }
    }
  }

  for(int i = 0; i < total_runners; i++)
    wait(0);

  printf("Winner: Team %d\n", race_winner());
  print_final_scores();

  if(israeli_destroy(lock_id) < 0){
    printf("israeli_destroy failed\n");
    exit(1);
  }
}

int
main(void)
{
  // Compare FIFO, partial favoritism, and maximum favoritism
  run_race(0);
  run_race(50);
  run_race(100);

  exit(0);
}