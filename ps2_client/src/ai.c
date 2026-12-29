#include <math.h>
#include <stdlib.h>
#include "ai.h"

/*
 * Doorway-aligned waypoint graph matching the 14-room 1280x800 Skeld layout.
 * Every waypoint sits in open walkable floor (zero walls or central table overlap).
 */
static const Waypoint g_wps[MAX_WAYPOINTS] = {
    {  960, 112,  0, { 1, 2, 3 }, 3 },       /*  0: Cafeteria North */
    {  650, 218,  0, { 0, 4, 15 }, 3 },      /*  1: Cafeteria West Door */
    { 1255, 218,  0, { 0, 11, 14 }, 3 },     /*  2: Cafeteria East Door */
    {  960, 445,  7, { 0, 9, 10, 14 }, 4 },  /*  3: Cafeteria South / Admin Hall */
    {  225, 218, 12, { 1, 5, 15 }, 3 },      /*  4: Upper Engine */
    {  165, 555, 11, { 4, 6, 15 }, 3 },      /*  5: Reactor */
    {  225, 900,  9, { 5, 8, 16 }, 3 },      /*  6: Lower Engine */
    {  545, 465, 13, { 3, 15, 8 }, 3 },      /*  7: MedBay */
    {  525, 810,  8, { 6, 7, 16 }, 3 },      /*  8: Electrical */
    { 1090, 585,  7, { 3, 10, 14 }, 3 },     /*  9: Admin */
    {  840, 915,  6, { 3, 9, 16, 17 }, 4 },  /* 10: Storage */
    { 1450, 218,  1, { 2, 12, 14 }, 3 },     /* 11: Weapons */
    { 1720, 548,  3, { 11, 13, 14 }, 3 },    /* 12: Navigation */
    { 1470, 915,  4, { 10, 12, 17 }, 3 },    /* 13: Shields */
    { 1395, 510,  2, { 2, 9, 11, 12 }, 4 },  /* 14: O2 / East Hallway */
    {  410, 515, 10, { 1, 4, 5, 7 }, 4 },    /* 15: Security / West Hallway */
    {  680, 960,  6, { 6, 8, 10 }, 3 },      /* 16: South Storage Corridor */
    { 1150, 990,  5, { 10, 13 }, 2 }         /* 17: Comms / SE Corridor */
};

static BotBrain g_brains[MAX_PLAYERS];
static float g_last_x[MAX_PLAYERS];
static float g_last_y[MAX_PLAYERS];
static float g_stuck_t[MAX_PLAYERS];

static float dsq(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    return dx * dx + dy * dy;
}

void ai_init(void) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        g_brains[i].state = AI_STATE_ROAM;
        g_brains[i].current_wp = 0;
        g_brains[i].target_wp = (uint8_t)((i % 14) + 1);
        g_brains[i].state_timer = 1.0f + (i * 0.35f);
        g_brains[i].decision_timer = 0.4f;
        g_last_x[i] = 0.0f;
        g_last_y[i] = 0.0f;
        g_stuck_t[i] = 0.0f;
    }
}

void ai_update_bot(GameState *gs, uint8_t player_id, float dt) {
    Player *p = &gs->players[player_id];
    if (!p->alive || !p->is_bot || gs->phase != PHASE_PLAYING) return;

    BotBrain *b = &g_brains[player_id];
    b->state_timer -= dt;
    b->decision_timer -= dt;

    /* Crewmate bots report nearby bodies */
    if (p->role == ROLE_CREWMATE) {
        for (int i = 0; i < MAX_BODIES; i++) {
            if (gs->bodies[i].active &&
                dsq(p->x, p->y, gs->bodies[i].x, gs->bodies[i].y) <= REPORT_RANGE * REPORT_RANGE) {
                game_trigger_meeting(gs, p->id, (int8_t)gs->bodies[i].victim_id);
                return;
            }
        }
    }

    /* Crewmate bots head to fix active sabotage */
    if (p->role == ROLE_CREWMATE && gs->sabotage_type != SAB_NONE) {
        uint8_t sab_wp = (gs->sabotage_type == SAB_LIGHTS) ? 8 :
                         (gs->sabotage_type == SAB_REACTOR ? 5 : 14);
        b->target_wp = sab_wp;
        b->state = AI_STATE_FIX_SAB;
        if (game_is_sabotage_fix_near(gs, p->x, p->y) && (rand() % 65 == 0)) {
            game_fix_sabotage(gs);
            return;
        }
    }

    /* Impostor bots actively chase nearby crewmates and kill reliably */
    float tx = g_wps[b->target_wp].x;
    float ty = g_wps[b->target_wp].y;

    if (p->role == ROLE_IMPOSTOR && p->kill_cooldown <= 0.0f) {
        int best_v = -1;
        float best_d2 = 340.0f * 340.0f;
        int crew_near = 0;
        for (uint8_t j = 0; j < gs->player_count; j++) {
            if (j == player_id || !gs->players[j].alive || gs->players[j].role == ROLE_IMPOSTOR) continue;
            float d2 = dsq(p->x, p->y, gs->players[j].x, gs->players[j].y);
            if (d2 <= 115.0f * 115.0f) crew_near++;
            if (d2 < best_d2) { best_d2 = d2; best_v = j; }
        }
        if (best_v >= 0) {
            tx = gs->players[best_v].x;
            ty = gs->players[best_v].y;
            if (best_d2 <= KILL_RANGE * KILL_RANGE && crew_near <= 3) {
                game_kill_player(gs, player_id, (uint8_t)best_v);
                b->target_wp = (uint8_t)(rand() % MAX_WAYPOINTS);
                b->state = AI_STATE_ESCAPE;
                return;
            }
        }
    }

    /* Impostor occasional sabotage */
    if (p->role == ROLE_IMPOSTOR && b->decision_timer <= 0.0f) {
        b->decision_timer = 0.7f;
        if (gs->sabotage_type == SAB_NONE && gs->sabotage_cooldown <= 0.0f && (rand() % 28 == 0)) {
            game_trigger_sabotage(gs, (uint8_t)((rand() % 3) + 1));
        }
    }

    /* Move toward target with sliding collision */
    float dx = tx - p->x;
    float dy = ty - p->y;
    float len = sqrtf(dx * dx + dy * dy);

    if (len > 14.0f) {
        float vx = (dx / len) * BOT_SPEED;
        float vy = (dy / len) * BOT_SPEED;
        int moved = 0;
        if (game_can_walk(p->x + vx, p->y)) { p->x += vx; moved = 1; }
        if (game_can_walk(p->x, p->y + vy)) { p->y += vy; moved = 1; }
        if (!moved) {
            /* Side-step around corner wall */
            float side = (dy >= 0) ? 1.0f : -1.0f;
            if (game_can_walk(p->x, p->y + side * BOT_SPEED)) p->y += side * BOT_SPEED;
            else if (game_can_walk(p->x - vx, p->y)) p->x -= vx;
        }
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
        if (p->role == ROLE_CREWMATE && (rand() % 4 == 0) && gs->total_tasks_done < gs->total_tasks_goal) {
            gs->total_tasks_done++;
            p->tasks_completed++;
        }
    }

    /* Anti-stuck detector: if bot barely moved for 0.6s, switch waypoint & nudge toward open center */
    if (dsq(p->x, p->y, g_last_x[player_id], g_last_y[player_id]) < 2.5f) {
        g_stuck_t[player_id] += dt;
        if (g_stuck_t[player_id] > 0.42f) {
            g_stuck_t[player_id] = 0.0f;
            b->target_wp = (uint8_t)(rand() % MAX_WAYPOINTS);
            /* Snap smoothly toward nearest walkable waypoint center */
            float bd = 1e9f; int bi = 0;
            for (int w = 0; w < MAX_WAYPOINTS; w++) {
                float dd = dsq(p->x, p->y, g_wps[w].x, g_wps[w].y);
                if (dd < bd) { bd = dd; bi = w; }
            }
            b->current_wp = (uint8_t)bi;
            b->target_wp = g_wps[bi].neighbors[rand() % g_wps[bi].neighbor_count];
            p->x += (g_wps[bi].x - p->x) * 0.25f;
            p->y += (g_wps[bi].y - p->y) * 0.25f;
        }
    } else {
        g_stuck_t[player_id] = 0.0f;
    }
    g_last_x[player_id] = p->x;
    g_last_y[player_id] = p->y;
}

void ai_bot_vote(GameState *gs, uint8_t player_id) {
    Player *p = &gs->players[player_id];
    if (!p->alive || !p->is_bot) return;

    /* 1. Witnessed killer -> ALWAYS vote them out */
    if (p->role == ROLE_CREWMATE && p->last_seen_killer >= 0 && gs->players[p->last_seen_killer].alive) {
        game_cast_vote(gs, player_id, p->last_seen_killer);
        return;
    }

    /* 2. Build consensus suspect so meetings actually eject instead of tying every round */
    int suspect = -1;
    if (gs->meeting_victim >= 0) {
        /* Prefer the most frequently seen living player across bots */
        int seen_counts[MAX_PLAYERS] = {0};
        int best_c = 0;
        for (uint8_t i = 0; i < gs->player_count; i++) {
            int8_t s = gs->players[i].last_seen_player;
            if (s >= 0 && s < gs->player_count && gs->players[s].alive && s != player_id) {
                seen_counts[s]++;
                if (seen_counts[s] > best_c) {
                    best_c = seen_counts[s];
                    suspect = s;
                }
            }
        }
        /* Fallback to a deterministic non-self living player on reported body */
        if (suspect < 0) {
            int start = (int)(gs->meeting_victim + 1) % gs->player_count;
            for (int k = 0; k < gs->player_count; k++) {
                int c = (start + k) % gs->player_count;
                if (c != player_id && gs->players[c].alive) { suspect = c; break; }
            }
        }
    }

    if (p->role == ROLE_IMPOSTOR) {
        /* Impostor deflects onto a crewmate suspect when possible */
        if (suspect >= 0 && gs->players[suspect].role == ROLE_CREWMATE) {
            game_cast_vote(gs, player_id, (int8_t)suspect);
        } else {
            game_cast_vote(gs, player_id, -1);
        }
        return;
    }

    /* Crewmates vote consensus suspect 70% of the time after a body, else skip */
    if (suspect >= 0 && (rand() % 100 < 70)) {
        game_cast_vote(gs, player_id, (int8_t)suspect);
    } else {
        game_cast_vote(gs, player_id, -1);
    }
}
