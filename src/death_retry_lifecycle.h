#ifndef MMX4_DEATH_RETRY_LIFECYCLE_H
#define MMX4_DEATH_RETRY_LIFECYCLE_H

#include <stdbool.h>

typedef enum {
    DEATH_RETRY_NO_ACTION = 0,
    DEATH_RETRY_RECONSTRUCT,
    DEATH_RETRY_GAME_OVER,
} death_retry_action_t;

typedef struct {
    int lives;
    bool game_over;
    bool completion_consumed;
} death_retry_lifecycle_t;

void death_retry_lifecycle_init(death_retry_lifecycle_t *lifecycle);
death_retry_action_t death_retry_lifecycle_complete_death(
    death_retry_lifecycle_t *lifecycle);
bool death_retry_lifecycle_restart(death_retry_lifecycle_t *lifecycle);

#endif
