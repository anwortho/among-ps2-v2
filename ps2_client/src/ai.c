#include <math.h>
#include <stdlib.h>
#include "ai.h"

/* Doorway-aligned waypoint graph across the 10-room station (zero heap allocs) */
static const Waypoint g_wps[MAX_WAYPOINTS] = {
    { 512, 195, 0, { 1, 2, 3 }, 3 },       /* 0: Cafeteria South */
    { 305, 135, 0, { 0, 4 }, 2 },          /* 1: West Cafeteria Door */
    { 720, 135, 0, { 0, 11 }, 2 },         /* 2: East Cafeteria Door */
    { 512, 305, 6, { 0, 7, 9, 10 }, 4 },   /* 3: Admin Hall */
    { 130, 135, 1, { 1, 5 }, 2 },          /* 4: Upper Engine */
    { 125, 345, 2, { 4, 6 }, 2 },          /* 5: Reactor */
    { 135, 585, 3, { 5, 8 }, 2 },          /* 6: Lower Engine */
    { 340, 340, 4, { 3, 8 }, 2 },          /* 7: MedBay */
    { 340, 550, 5, { 6, 7, 10 }, 3 },      /* 8: Electrical */
    { 535, 385, 6, { 3, 10 }, 2 },         /* 9: Admin */
    { 565, 605, 7, { 8, 9, 13 }, 3 },      /* 10: Storage */
    { 820, 135, 8, { 2, 12 }, 2 },         /* 11: Weapons */
    { 845, 395, 9, { 11, 13 }, 2 },        /* 12: Navigation */
    { 750, 560, 7, { 10, 12 }, 2 },        /* 13: SE Corridor */
    { 415,  72, 0, { 0, 1 }, 2 },          /* 14: Cafeteria NW */
    { 605,  72, 0, { 0, 2 }, 2 },          /* 15: Cafeteria NE */
    { 415, 200, 0, { 0, 14 }, 2 },         /* 16: Cafeteria SW */
    { 605, 200, 0, { 0, 15 }, 2 }          /* 17: Cafeteria SE */
};

static BotBrain g_brains[MAX_PLAYERS];

static float dsq(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    return dx * dx + dy * dy;
}

void ai_init(void) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        g_brains[i].state = AI_STATE_ROAM;
        g_brains[i].current_wp = 0;
        g_brains[i].target_wp = (uint8_t)(i % 14);
        g_brains[i].state_timer = 1.5f + (i * 0.4f);
        g_brains[i].decision_timer = 0.5f;
    }
}

void ai_update_bot(GameState *gs, uint8_t player_id, float dt) {
    Player *p = &gs->players[player_id];
    if (!p->alive || !p->is_bot || gs->phase != PHASE_PLAYING) return;

    BotBrain *b = &g_brains[player_id];
    b->state_timer -= dt;
    b->decision_timer -= dt;

    /* Crewmate bots react to dead bodies nearby */
    if (p->role == ROLE_CREWMATE) {
        for (int i = 0; i < MAX_BODIES; i++) {
            if (gs->bodies[i].active &&
                dsq(p->x, p->y, gs->bodies[i].x, gs->bodies[i].y) <= REPORT_RANGE * REPORT_RANGE) {
                game_trigger_meeting(gs, p->id, (int8_t)gs->bodies[i].victim_id);
                return;
            }
        }
    }

    /* Crewmate bots head to fix active critical sabotage */
    if (p->role == ROLE_CREWMATE && gs->sabotage_type != SAB_NONE) {
        uint8_t sab_wp = (gs->sabotage_type == SAB_LIGHTS) ? 8 :
                         (gs->sabotage_type == SAB_REACTOR ? 5 : 12);
        b->target_wp = sab_wp;
        b->state = AI_STATE_FIX_SAB;
        if (game_is_sabotage_fix_near(gs, p->x, p->y) && (rand() % 90 == 0)) {
            game_fix_sabotage(gs);
            return;
        }
    }

    float tx = g_wps[b->target_wp].x;
    float ty = g_wps[b->target_wp].y;
    float dx = tx - p->x;
    float dy = ty - p->y;
    float len = sqrtf(dx * dx + dy * dy);

    if (len > 10.0f) {
        float vx = (dx / len) * BOT_SPEED;
        float vy = (dy / len) * BOT_SPEED;
        if (game_can_walk(p->x + vx, p->y)) p->x += vx;
        else p->y += (vy >= 0 ? 1.0f : -1.0f) * BOT_SPEED;
        if (game_can_walk(p->x, p->y + vy)) p->y += vy;
        else p->x += (vx >= 0 ? 1.0f : -1.0f) * BOT_SPEED;
        p->facing = (vx < -0.05f) ? -1.0f : 1.0f;
        p->is_moving = 1;
        p->walk_anim += 0.22f;
    } else {
        p->is_moving = 0;
        b->current_wp = b->target_wp;
        const Waypoint *wp = &g_wps[b->current_wp];
        if (wp->neighbor_count > 0) {
            b->target_wp = wp->neighbors[rand() % wp->neighbor_count];
        }
        /* Crewmate finishes a task periodically */
        if (p->role == ROLE_CREWMATE && (rand() % 4 == 0) && gs->total_tasks_done < gs->total_tasks_goal) {
            gs->total_tasks_done++;
            p->tasks_completed++;
        }
    }

    /* Impostor bot: sabotage or eliminate isolated crewmate */
    if (p->role == ROLE_IMPOSTOR && b->decision_timer <= 0.0f) {
        b->decision_timer = 0.6f;

        if (gs->sabotage_type == SAB_NONE && gs->sabotage_cooldown <= 0.0f && (rand() % 35 == 0)) {
            game_trigger_sabotage(gs, (uint8_t)((rand() % 3) + 1));
        }

        if (p->kill_cooldown <= 0.0f) {
            int crew_near = 0;
            int victim = -1;
            for (uint8_t j = 0; j < gs->player_count; j++) {
                if (j == player_id || !gs->players[j].alive || gs->players[j].role == ROLE_IMPOSTOR) continue;
                float d2 = dsq(p->x, p->y, gs->players[j].x, gs->players[j].y);
                if (d2 <= 105.0f * 105.0f) {
                    crew_near++;
                    if (d2 <= KILL_RANGE * KILL_RANGE) victim = j;
                }
            }
            if (crew_near == 1 && victim >= 0) {
                game_kill_player(gs, player_id, (uint8_t)victim);
                /* Escape via a distant waypoint */
                b->target_wp = (uint8_t)(rand() % 14);
                b->state = AI_STATE_ESCAPE;
            }
        }
    }
}

void ai_bot_vote(GameState *gs, uint8_t player_id) {
    Player *p = &gs->players[player_id];
    if (!p->alive || !p->is_bot) return;

    /* Impostor tries not to vote for self/partner; may deflect onto last seen */
    if (p->role == ROLE_IMPOSTOR) {
        if (p->last_seen_player >= 0 && gs->players[p->last_seen_player].alive &&
            gs->players[p->last_seen_player].role == ROLE_CREWMATE && (rand() % 100 < 55)) {
            game_cast_vote(gs, player_id, p->last_seen_player);
        } else {
            game_cast_vote(gs, player_id, -1);
        }
        return;
    }

    /* Crewmate strongly accuses witnessed killer! */
    if (p->last_seen_killer >= 0 && gs->players[p->last_seen_killer].alive) {
        game_cast_vote(gs, player_id, p->last_seen_killer);
        return;
    }
    if (p->last_seen_player >= 0 && gs->players[p->last_seen_player].alive && (rand() % 100 < 35)) {
        game_cast_vote(gs, player_id, p->last_seen_player);
    } else {
        game_cast_vote(gs, player_id, -1); /* Skip */
    }
}
