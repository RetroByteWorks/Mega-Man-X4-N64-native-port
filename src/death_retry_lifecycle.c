#include "death_retry_lifecycle.h"

void death_retry_lifecycle_init(death_retry_lifecycle_t *lifecycle)
{
    if (!lifecycle) {
        return;
    }
    *lifecycle = (death_retry_lifecycle_t){
        .lives = 2,
    };
}

death_retry_action_t death_retry_lifecycle_complete_death(
    death_retry_lifecycle_t *lifecycle)
{
    if (!lifecycle || lifecycle->game_over || lifecycle->completion_consumed) {
        return DEATH_RETRY_NO_ACTION;
    }
    lifecycle->completion_consumed = true;
    lifecycle->lives--;
    return lifecycle->lives < 0
        ? (lifecycle->game_over = true, DEATH_RETRY_GAME_OVER)
        : DEATH_RETRY_RECONSTRUCT;
}

bool death_retry_lifecycle_restart(death_retry_lifecycle_t *lifecycle)
{
    if (!lifecycle || !lifecycle->game_over) {
        return false;
    }
    lifecycle->lives = 2;
    lifecycle->game_over = false;
    lifecycle->completion_consumed = false;
    return true;
}
