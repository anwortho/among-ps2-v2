#ifndef AI_H
#define AI_H

#include "game.h"

typedef enum {
    AI_STATE_ROAM = 0,
    AI_STATE_TO_TASK = 1,
    AI_STATE_DO_TASK = 2,
    AI_STATE_FIX_SAB = 3,
    AI_STATE_HUNT = 4,
    AI_STATE_ESCAPE = 5
} AIState;

typedef struct {
    float x, y;
    uint8_t room_id;
    uint8_t neighbors[4];
    uint8_t neighbor_count;
} Waypoint;

typedef struct {
    AIState state;
    uint8_t current_wp;
    uint8_t target_wp;
    float state_timer;
    float decision_timer;
} BotBrain;

void ai_init(void);
void ai_update_bot(GameState *gs, uint8_t player_id, float dt);
void ai_bot_vote(GameState *gs, uint8_t player_id);

#endif
