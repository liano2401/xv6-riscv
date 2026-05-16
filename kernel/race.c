#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "defs.h"

#define RACE_MAX_TEAMS 8

struct race_state {
  int active;
  int teams;
  int target;
  int winner;
  int scores[RACE_MAX_TEAMS];
};

static struct spinlock race_lock;
static struct race_state race;

// Initialize the shared race state
void
raceinit(void)
{
  initlock(&race_lock, "race");

  race.active = 0;
  race.teams = 0;
  race.target = 0;
  race.winner = -1;

  for(int i = 0; i < RACE_MAX_TEAMS; i++)
    race.scores[i] = 0;
}

// Start a new race
int
race_reset(int teams, int target)
{
  if(teams <= 0 || teams > RACE_MAX_TEAMS || target <= 0)
    return -1;

  acquire(&race_lock);

  race.active = 1;
  race.teams = teams;
  race.target = target;
  race.winner = -1;

  for(int i = 0; i < RACE_MAX_TEAMS; i++)
    race.scores[i] = 0;

  release(&race_lock);
  return 0;
}

// Increase one team's score by 1
// Returns the updated score, or -1 on error
int
race_increment(int team_id)
{
  int score;

  acquire(&race_lock);

  if(!race.active || team_id < 0 || team_id >= race.teams){
    release(&race_lock);
    return -1;
  }

  // Once a winner exists, scores should stop changing
  if(race.winner != -1){
    score = race.scores[team_id];
    release(&race_lock);
    return score;
  }

  race.scores[team_id]++;
  score = race.scores[team_id];

  if(score >= race.target)
    race.winner = team_id;

  release(&race_lock);
  return score;
}

// Return the current score of a team
int
race_score(int team_id)
{
  int score;

  acquire(&race_lock);

  if(!race.active || team_id < 0 || team_id >= race.teams){
    release(&race_lock);
    return -1;
  }

  score = race.scores[team_id];

  release(&race_lock);
  return score;
}

// Return the winner team id, or -1 if there is no winner yet
int
race_winner(void)
{
  int winner;

  acquire(&race_lock);
  winner = race.winner;
  release(&race_lock);

  return winner;
}