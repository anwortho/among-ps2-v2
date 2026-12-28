#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "ai.h"
#include "net.h"

/* 10 Skeld-inspired rooms inside 1024x768 world space */
static const RoomDef g_rooms[MAX_ROOMS] = {
    { "CAFETERIA",    360,  36, 304, 210, 0xFF5A5D68u },
    { "UPPER ENGINE",  48,  60, 190, 160, 0xFF4F5560u },
    { "REACTOR",       40, 260, 175, 220, 0xFF434857u },
    { "LOWER ENGINE",  48, 520, 190, 175, 0xFF4F5560u },
    { "MEDBAY",       255, 265, 165, 150, 0xFF4E6268u },
    { "ELECTRICAL",   255, 455, 170, 185, 0xFF54514Cu },
    { "ADMIN",        455, 310, 170, 155, 0xFF585348u },
    { "STORAGE",      455, 505, 230, 195, 0xFF554F47u },
    { "WEAPONS",      710,  60, 220, 165, 0xFF4B565Cu },
    { "NAVIGATION",   730, 285, 230, 240, 0xFF45505Eu }
};

/* Outer station walls + interior room dividers with wide doorways */
static const WallRect g_walls[] = {
    /* Outer boundary */
    {   0,   0, 1024,  28 },
    {   0, 740, 1024,  28 },
    {   0,   0,   32, 768 },
    { 992,   0,   32, 768 },

    /* Cafeteria dividers (with W/E/S doorways) */
    { 350,  28,  14,  80 },
    { 350, 170,  14,  84 },
    { 660,  28,  14,  80 },
    { 660, 170,  14,  84 },
    { 350, 242, 115,  14 },
    { 555, 242, 119,  14 },

    /* Central Cafeteria Table */
    { 472, 104,  80,  66 },

    /* West spine (Reactor / Engines) */
    { 218,  28,  14,  95 },
    { 218, 190,  14,  90 },
    { 218, 355,  14,  95 },
    { 218, 515,  14,  80 },
    {  32, 232, 120,  14 },
    {  32, 492, 120,  14 },

    /* MedBay / Electrical dividers */
    { 252, 422,  95,  14 },
    { 420, 256,  14,  95 },
    { 420, 415,  14,  90 },
    { 420, 575,  14,  90 },

    /* Admin / Storage dividers */
    { 450, 468,  90,  14 },
    { 610, 468,  80,  14 },
    { 685, 256,  14, 120 },
    { 685, 445,  14, 145 },

    /* East side (Weapons / Navigation) */
    { 700, 224, 120,  14 },
    { 885, 224, 107,  14 },
    { 700, 526, 200,  14 }
};
static const int g_wall_count = (int)(sizeof(g_walls) / sizeof(g_walls[0]));

static const char *g_color_names[MAX_PLAYERS] = {
    "RED", "BLUE", "GREEN", "CYAN", "ORANGE", "YELLOW", "PURPLE", "WHITE"
};

static const float g_sab_fix_x[4] = { 0, 340, 125, 845 };
static const float g_sab_fix_y[4] = { 0, 550, 370, 405 };

static float dist_sq(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    return dx * dx + dy * dy;
}

const RoomDef *game_get_rooms(int *count) {
    if (count) *count = MAX_ROOMS;
    return g_rooms;
}

const WallRect *game_get_walls(int *count) {
    if (count) *count = g_wall_count;
    return g_walls;
}

uint8_t game_room_from_pos(float x, float y) {
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (x >= g_rooms[i].x && x <= g_rooms[i].x + g_rooms[i].w &&
            y >= g_rooms[i].y && y <= g_rooms[i].y + g_rooms[i].h) {
            return (uint8_t)i;
        }
    }
    return 0;
}

const char *game_room_name(uint8_t room_id) {
    if (room_id < MAX_ROOMS) return g_rooms[room_id].name;
    return "HALLWAY";
}

int game_can_walk(float x, float y) {
    float r = PLAYER_RADIUS;
    if (x - r < 32.0f || x + r > WORLD_WIDTH - 32.0f ||
        y - r < 28.0f || y + r > WORLD_HEIGHT - 28.0f) {
        return 0;
    }
    for (int i = 0; i < g_wall_count; i++) {
        const WallRect *w = &g_walls[i];
        if (x + r > w->x && x - r < w->x + w->w &&
            y + r > w->y && y - r < w->y + w->h) {
            return 0;
        }
    }
    return 1;
}

int game_is_emergency_near(float x, float y) {
    return dist_sq(x, y, 512.0f, 137.0f) <= (EMERGENCY_RANGE + 34.0f) * (EMERGENCY_RANGE + 34.0f);
}

int game_is_sabotage_fix_near(const GameState *gs, float x, float y) {
    if (gs->sabotage_type == SAB_NONE || gs->sabotage_type > 3) return 0;
    return dist_sq(x, y, g_sab_fix_x[gs->sabotage_type], g_sab_fix_y[gs->sabotage_type])
           <= TASK_RANGE * TASK_RANGE;
}

void game_format_server_ip(const GameState *gs, char *out, int out_sz) {
    snprintf(out, out_sz, "%u.%u.%u.%u",
             gs->ip_octets[0], gs->ip_octets[1], gs->ip_octets[2], gs->ip_octets[3]);
}

void game_set_status(GameState *gs, const char *msg, float seconds) {
    if (!msg) return;
    strncpy((char *)gs->status_msg, msg, sizeof(gs->status_msg) - 1);
    gs->status_msg[sizeof(gs->status_msg) - 1] = '\0';
    gs->status_timer = seconds;
}

static void setup_tasks_and_vents(GameState *gs) {
    const TaskNode init_tasks[MAX_TASKS_PER_GAME] = {
        { 125, 130, 0, 1, TASK_FUEL,     "FUEL ENGINE" },
        { 118, 370, 0, 2, TASK_KEYPAD,   "REACTOR CODE" },
        { 130, 600, 0, 3, TASK_FUEL,     "LOWER FUEL" },
        { 335, 340, 0, 4, TASK_DOWNLOAD, "MEDBAY SCAN" },
        { 340, 550, 0, 5, TASK_WIRES,    "FIX WIRING" },
        { 535, 385, 0, 6, TASK_SWIPE,    "SWIPE CARD" },
        { 565, 605, 0, 7, TASK_TRASH,    "EMPTY TRASH" },
        { 845, 405, 0, 9, TASK_DOWNLOAD, "UPLOAD DATA" }
    };
    for (int i = 0; i < MAX_TASKS_PER_GAME; i++) gs->tasks[i] = init_tasks[i];

    gs->vents[0] = (VentNode){  95, 185, 2, 1 };
    gs->vents[1] = (VentNode){  95, 435, 0, 2 };
    gs->vents[2] = (VentNode){  95, 650, 3, 3 };
    gs->vents[3] = (VentNode){ 295, 595, 4, 5 };
    gs->vents[4] = (VentNode){ 375, 295, 5, 4 };
    gs->vents[5] = (VentNode){ 890, 330, 3, 9 };
}

void game_init(GameState *gs, uint8_t num_bots) {
    memset(gs, 0, sizeof(GameState));
    gs->phase = PHASE_MENU;
    gs->net_mode = NET_MODE_OFFLINE;
    gs->bot_count = (num_bots < 3) ? 3 : (num_bots > 7 ? 7 : num_bots);
    gs->impostor_count = 1;
    gs->ip_octets[0] = 192;
    gs->ip_octets[1] = 168;
    gs->ip_octets[2] = 1;
    gs->ip_octets[3] = 100;
    gs->local_player_id = 0;
    gs->winner_role = -1;
    gs->active_task_idx = -1;
    gs->meeting_victim = -1;
    gs->ejected_player = -1;

    uint8_t total = (uint8_t)(1 + gs->bot_count);
    if (total > MAX_PLAYERS) total = MAX_PLAYERS;
    gs->player_count = total;

    for (uint8_t i = 0; i < MAX_PLAYERS; i++) {
        Player *p = &gs->players[i];
        p->id = i;
        p->active = (i < total) ? 1 : 0;
        p->alive = 1;
        p->is_bot = (i == 0) ? 0 : 1;
        p->color_id = i;
        strncpy(p->name, g_color_names[i], sizeof(p->name) - 1);
        p->role = ROLE_CREWMATE;
        p->facing = 1.0f;
        p->x = 415.0f + (i % 4) * 58.0f;
        p->y = (i < 4) ? 72.0f : 202.0f;
        p->vote_target = -2;
        p->last_seen_player = -1;
        p->last_seen_killer = -1;
    }

    setup_tasks_and_vents(gs);
    gs->cam_x = gs->players[0].x - SCREEN_WIDTH * 0.5f;
    gs->cam_y = gs->players[0].y - SCREEN_HEIGHT * 0.5f;
}

void game_start_match(GameState *gs) {
    uint8_t total = (uint8_t)(1 + gs->bot_count);
    if (total > MAX_PLAYERS) total = MAX_PLAYERS;
    gs->player_count = total;

    memset(gs->bodies, 0, sizeof(gs->bodies));
    setup_tasks_and_vents(gs);

    int imp_target = (gs->impostor_count == 2 && total >= 6) ? 2 : 1;
    for (uint8_t i = 0; i < MAX_PLAYERS; i++) {
        Player *p = &gs->players[i];
        p->active = (i < total) ? 1 : 0;
        p->alive = 1;
        p->in_vent = 0;
        p->role = ROLE_CREWMATE;
        p->kill_cooldown = KILL_COOLDOWN_SEC * 0.6f;
        p->tasks_completed = 0;
        p->has_voted = 0;
        p->vote_target = -2;
        p->last_seen_player = -1;
        p->last_seen_killer = -1;
        p->x = 415.0f + (i % 4) * 58.0f;
        p->y = (i < 4) ? 72.0f : 202.0f;
        p->facing = 1.0f;
    }

    int assigned = 0;
    while (assigned < imp_target) {
        int idx = rand() % total;
        if (gs->players[idx].role == ROLE_CREWMATE) {
            gs->players[idx].role = ROLE_IMPOSTOR;
            assigned++;
        }
    }

    gs->total_tasks_done = 0;
    gs->total_tasks_goal = (uint8_t)((total - imp_target) * 3);
    if (gs->total_tasks_goal > 18) gs->total_tasks_goal = 18;
    gs->sabotage_type = SAB_NONE;
    gs->sabotage_timer = 0.0f;
    gs->sabotage_cooldown = 10.0f;
    gs->emergency_cooldown = 10.0f;
    gs->active_task_idx = -1;
    gs->winner_role = -1;
    gs->win_reason = 0;
    gs->show_minimap = 0;
    gs->phase = PHASE_PLAYING;
    gs->sfx_flags |= SFX_CLICK;

    if (gs->players[gs->local_player_id].role == ROLE_IMPOSTOR) {
        game_set_status(gs, "YOU ARE THE IMPOSTOR!", 3.5f);
    } else {
        game_set_status(gs, "CREWMATE: COMPLETE TASKS", 3.5f);
    }
    ai_init();
}

void game_kill_player(GameState *gs, uint8_t killer_id, uint8_t victim_id) {
    if (victim_id >= gs->player_count || killer_id >= gs->player_count) return;
    Player *k = &gs->players[killer_id];
    Player *v = &gs->players[victim_id];
    if (!v->alive) return;

    v->alive = 0;
    k->kill_cooldown = KILL_COOLDOWN_SEC;
    gs->sfx_flags |= SFX_KILL;

    /* Leave a dead body on the floor */
    for (int i = 0; i < MAX_BODIES; i++) {
        if (!gs->bodies[i].active) {
            gs->bodies[i].active = 1;
            gs->bodies[i].victim_id = victim_id;
            gs->bodies[i].color_id = v->color_id;
            gs->bodies[i].room_id = game_room_from_pos(v->x, v->y);
            gs->bodies[i].x = v->x;
            gs->bodies[i].y = v->y;
            break;
        }
    }

    /* Witnesses remember seeing the killer! */
    for (uint8_t j = 0; j < gs->player_count; j++) {
        if (!gs->players[j].is_bot || !gs->players[j].alive || j == killer_id) continue;
        if (dist_sq(gs->players[j].x, gs->players[j].y, v->x, v->y) <= 135.0f * 135.0f) {
            gs->players[j].last_seen_killer = (int8_t)killer_id;
            gs->players[j].last_seen_room = game_room_from_pos(v->x, v->y);
            gs->players[j].last_seen_frame = gs->frame_count;
        }
    }
}

void game_trigger_sabotage(GameState *gs, uint8_t sab_type) {
    if (gs->sabotage_type != SAB_NONE || gs->sabotage_cooldown > 0.0f) return;
    gs->sabotage_type = sab_type;
    gs->sabotage_timer = SABOTAGE_TIMER_SEC;
    gs->sabotage_cooldown = SABOTAGE_COOLDOWN;
    gs->sfx_flags |= SFX_SABOTAGE;
    if (sab_type == SAB_LIGHTS) game_set_status(gs, "SABOTAGE: LIGHTS OUT!", 3.0f);
    else if (sab_type == SAB_REACTOR) game_set_status(gs, "SABOTAGE: REACTOR MELTDOWN!", 3.0f);
    else if (sab_type == SAB_O2) game_set_status(gs, "SABOTAGE: O2 DEPLETION!", 3.0f);
}

void game_fix_sabotage(GameState *gs) {
    if (gs->sabotage_type == SAB_NONE) return;
    gs->sabotage_type = SAB_NONE;
    gs->sabotage_timer = 0.0f;
    gs->sfx_flags |= SFX_TASK_DONE;
    game_set_status(gs, "SABOTAGE REPAIRED!", 2.5f);
}

void game_trigger_meeting(GameState *gs, uint8_t caller_id, int8_t victim_id) {
    gs->phase = PHASE_MEETING;
    gs->meeting_caller = (int8_t)caller_id;
    gs->meeting_victim = victim_id;
    gs->meeting_timer = MEETING_TIMER_SEC;
    gs->meeting_cursor = 0;
    gs->votes_locked = 0;
    gs->active_task_idx = -1;
    gs->show_minimap = 0;
    memset(gs->votes, 0, sizeof(gs->votes));
    gs->skip_votes = 0;
    memset(gs->bodies, 0, sizeof(gs->bodies));

    for (uint8_t i = 0; i < gs->player_count; i++) {
        gs->players[i].in_vent = 0;
        gs->players[i].has_voted = 0;
        gs->players[i].vote_target = -2;
        gs->players[i].x = 415.0f + (i % 4) * 58.0f;
        gs->players[i].y = (i < 4) ? 72.0f : 202.0f;
    }
    gs->sfx_flags |= SFX_REPORT;
}

void game_cast_vote(GameState *gs, uint8_t voter_id, int8_t target_id) {
    if (voter_id >= gs->player_count) return;
    Player *v = &gs->players[voter_id];
    if (!v->alive || v->has_voted) return;
    v->has_voted = 1;
    v->vote_target = target_id;
    if (target_id < 0) gs->skip_votes++;
    else if (target_id < MAX_PLAYERS) gs->votes[target_id]++;
    gs->sfx_flags |= SFX_VOTE;
}

void game_resolve_meeting(GameState *gs) {
    int max_votes = gs->skip_votes;
    int eject_id = -1;
    int tie = 0;

    for (uint8_t i = 0; i < gs->player_count; i++) {
        if (gs->votes[i] > max_votes) {
            max_votes = gs->votes[i];
            eject_id = (int)i;
            tie = 0;
        } else if (gs->votes[i] == max_votes && max_votes > 0) {
            tie = 1;
        }
    }

    if (!tie && eject_id >= 0) {
        gs->ejected_player = (int8_t)eject_id;
        gs->ejected_was_imp = (gs->players[eject_id].role == ROLE_IMPOSTOR) ? 1 : 0;
        gs->players[eject_id].alive = 0;
    } else {
        gs->ejected_player = -1;
        gs->ejected_was_imp = 0;
    }

    gs->eject_timer = EJECT_TIMER_SEC;
    gs->emergency_cooldown = EMERGENCY_COOLDOWN;
    gs->phase = PHASE_EJECTING;
}

void game_check_win(GameState *gs) {
    if (gs->phase != PHASE_PLAYING && gs->phase != PHASE_TASK) return;
    int alive_crew = 0, alive_imp = 0;
    for (uint8_t i = 0; i < gs->player_count; i++) {
        if (!gs->players[i].alive) continue;
        if (gs->players[i].role == ROLE_IMPOSTOR) alive_imp++;
        else alive_crew++;
    }
    if (alive_imp == 0) {
        gs->winner_role = ROLE_CREWMATE;
        gs->win_reason = 2;
        gs->phase = PHASE_GAME_OVER;
    } else if (gs->total_tasks_done >= gs->total_tasks_goal) {
        gs->winner_role = ROLE_CREWMATE;
        gs->win_reason = 1;
        gs->phase = PHASE_GAME_OVER;
    } else if (alive_imp >= alive_crew) {
        gs->winner_role = ROLE_IMPOSTOR;
        gs->win_reason = 3;
        gs->phase = PHASE_GAME_OVER;
    }
}

void game_handle_input(GameState *gs, float move_x, float move_y, uint32_t pressed_btns) {
    /* 1. Main menu with selectable Offline / LAN Ethernet / USB AOA */
    if (gs->phase == PHASE_MENU) {
        if (pressed_btns & BTN_UP)   { gs->menu_cursor = (gs->menu_cursor + 4) % 5; gs->sfx_flags |= SFX_CLICK; }
        if (pressed_btns & BTN_DOWN) { gs->menu_cursor = (gs->menu_cursor + 1) % 5; gs->sfx_flags |= SFX_CLICK; }

        if (pressed_btns & (BTN_LEFT | BTN_RIGHT)) {
            int dir = (pressed_btns & BTN_RIGHT) ? 1 : -1;
            gs->sfx_flags |= SFX_CLICK;
            if (gs->menu_cursor == 0) {
                gs->net_mode = (uint8_t)((gs->net_mode + 3 + dir) % 3);
            } else if (gs->menu_cursor == 1) {
                int v = (int)gs->bot_count + dir;
                if (v < 3) v = 3;
                if (v > 7) v = 7;
                gs->bot_count = (uint8_t)v;
            } else if (gs->menu_cursor == 2) {
                gs->impostor_count = (gs->impostor_count == 1) ? 2 : 1;
            } else if (gs->menu_cursor == 3) {
                gs->ip_cursor = (uint8_t)((gs->ip_cursor + 4 + dir) % 4);
            }
        }
        if ((pressed_btns & BTN_USE) && gs->menu_cursor == 3) {
            gs->ip_octets[gs->ip_cursor] = (uint8_t)((gs->ip_octets[gs->ip_cursor] + 1) & 0xFF);
        }
        if ((pressed_btns & BTN_VENT) && gs->menu_cursor == 3) {
            gs->ip_octets[gs->ip_cursor] = (uint8_t)((gs->ip_octets[gs->ip_cursor] + 255) & 0xFF);
        }
        if (pressed_btns & BTN_START || ((pressed_btns & BTN_USE) && gs->menu_cursor == 4)) {
            if (gs->net_mode == NET_MODE_OFFLINE) {
                net_shutdown();
                game_start_match(gs);
            } else {
                char ip[24];
                game_format_server_ip(gs, ip, sizeof(ip));
                if (net_init(gs->net_mode, ip, DEFAULT_TCP_PORT, DEFAULT_UDP_PORT) == 0) {
                    game_set_status(gs, "CONNECTED TO SERVER!", 3.0f);
                    net_send_event(PKT_JOIN, 0, -1, gs->players[0].color_id);
                    gs->phase = PHASE_LOBBY;
                } else {
                    game_set_status(gs, "CONNECT FAILED - PRESS START FOR BOTS", 3.5f);
                    gs->phase = PHASE_LOBBY;
                }
            }
        }
        return;
    }

    /* 2. Lobby */
    if (gs->phase == PHASE_LOBBY) {
        if (pressed_btns & BTN_START) {
            if (net_is_connected()) net_send_event(PKT_START, gs->local_player_id, -1, 0);
            game_start_match(gs);
        } else if (pressed_btns & BTN_SELECT) {
            net_shutdown();
            gs->phase = PHASE_MENU;
        }
        return;
    }

    /* 3. Game over -> rematch or menu */
    if (gs->phase == PHASE_GAME_OVER) {
        if (pressed_btns & BTN_START) game_start_match(gs);
        if (pressed_btns & BTN_SELECT) gs->phase = PHASE_MENU;
        return;
    }

    /* 4. Interactive Mini-Task overlay */
    if (gs->phase == PHASE_TASK) {
        if (pressed_btns & BTN_VENT) { /* Circle cancels */
            gs->phase = PHASE_PLAYING;
            gs->active_task_idx = -1;
            return;
        }
        if (pressed_btns & BTN_USE) {
            gs->task_progress += 0.34f;
            gs->task_step++;
            gs->sfx_flags |= SFX_CLICK;
            if (gs->task_progress >= 1.0f && gs->active_task_idx >= 0) {
                gs->tasks[gs->active_task_idx].done = 1;
                gs->players[gs->local_player_id].tasks_completed++;
                gs->total_tasks_done++;
                gs->sfx_flags |= SFX_TASK_DONE;
                if (net_is_connected()) {
                    net_send_event(PKT_TASK_DONE, gs->local_player_id, -1, (uint8_t)gs->active_task_idx);
                }
                gs->active_task_idx = -1;
                gs->phase = PHASE_PLAYING;
                game_set_status(gs, "TASK COMPLETE!", 2.0f);
            }
        }
        return;
    }

    /* 5. Meeting & Voting */
    if (gs->phase == PHASE_MEETING) {
        Player *lp = &gs->players[gs->local_player_id];
        if (pressed_btns & BTN_UP)   { gs->meeting_cursor = (int8_t)((gs->meeting_cursor + gs->player_count) % (gs->player_count + 1)); gs->sfx_flags |= SFX_CLICK; }
        if (pressed_btns & BTN_DOWN) { gs->meeting_cursor = (int8_t)((gs->meeting_cursor + 1) % (gs->player_count + 1)); gs->sfx_flags |= SFX_CLICK; }
        if ((pressed_btns & BTN_USE) && lp->alive && !lp->has_voted) {
            int8_t target = (gs->meeting_cursor == gs->player_count) ? -1 : gs->meeting_cursor;
            if (target < 0 || gs->players[target].alive) {
                game_cast_vote(gs, lp->id, target);
                if (net_is_connected()) net_send_event(PKT_VOTE, lp->id, target, 0);
            }
        }
        return;
    }

    if (gs->phase != PHASE_PLAYING) return;

    Player *p = &gs->players[gs->local_player_id];
    if (pressed_btns & BTN_SELECT) {
        gs->show_minimap = !gs->show_minimap;
        gs->sfx_flags |= SFX_CLICK;
    }

    /* Movement (ghosts can walk through walls like real Among Us!) */
    if (!p->in_vent) {
        float mag = sqrtf(move_x * move_x + move_y * move_y);
        if (mag > 0.05f) {
            if (mag > 1.0f) { move_x /= mag; move_y /= mag; }
            float nx = p->x + move_x * PLAYER_SPEED;
            float ny = p->y + move_y * PLAYER_SPEED;
            if (!p->alive) {
                if (nx > 40 && nx < WORLD_WIDTH - 40) p->x = nx;
                if (ny > 40 && ny < WORLD_HEIGHT - 40) p->y = ny;
            } else {
                if (game_can_walk(nx, p->y)) p->x = nx;
                if (game_can_walk(p->x, ny)) p->y = ny;
            }
            if (move_x < -0.1f) p->facing = -1.0f;
            else if (move_x > 0.1f) p->facing = 1.0f;
            p->is_moving = 1;
            p->walk_anim += 0.25f;
        } else {
            p->is_moving = 0;
        }
    }

    /* Cross (X): Fix sabotage OR open interactive mini-task */
    if (pressed_btns & BTN_USE) {
        if (gs->sabotage_type != SAB_NONE && game_is_sabotage_fix_near(gs, p->x, p->y)) {
            game_fix_sabotage(gs);
            if (net_is_connected()) net_send_event(PKT_FIX_SAB, p->id, -1, gs->sabotage_type);
            return;
        }
        if (p->role == ROLE_CREWMATE) {
            for (int i = 0; i < MAX_TASKS_PER_GAME; i++) {
                if (!gs->tasks[i].done &&
                    dist_sq(p->x, p->y, gs->tasks[i].x, gs->tasks[i].y) <= TASK_RANGE * TASK_RANGE) {
                    gs->active_task_idx = (int8_t)i;
                    gs->task_progress = 0.0f;
                    gs->task_step = 0;
                    gs->phase = PHASE_TASK;
                    gs->sfx_flags |= SFX_CLICK;
                    return;
                }
            }
        }
    }

    /* Square: Kill (Impostor only) */
    if ((pressed_btns & BTN_KILL) && p->alive && p->role == ROLE_IMPOSTOR && !p->in_vent && p->kill_cooldown <= 0.0f) {
        for (uint8_t i = 0; i < gs->player_count; i++) {
            if (i == p->id || !gs->players[i].alive || gs->players[i].role == ROLE_IMPOSTOR) continue;
            if (dist_sq(p->x, p->y, gs->players[i].x, gs->players[i].y) <= KILL_RANGE * KILL_RANGE) {
                game_kill_player(gs, p->id, i);
                if (net_is_connected()) net_send_event(PKT_KILL, p->id, (int8_t)i, 0);
                break;
            }
        }
    }

    /* Triangle: Report body OR Cafeteria Emergency Button */
    if ((pressed_btns & BTN_REPORT) && p->alive) {
        for (int i = 0; i < MAX_BODIES; i++) {
            if (gs->bodies[i].active &&
                dist_sq(p->x, p->y, gs->bodies[i].x, gs->bodies[i].y) <= REPORT_RANGE * REPORT_RANGE) {
                int8_t vid = (int8_t)gs->bodies[i].victim_id;
                game_trigger_meeting(gs, p->id, vid);
                if (net_is_connected()) net_send_event(PKT_REPORT, p->id, vid, 0);
                return;
            }
        }
        if (gs->emergency_cooldown <= 0.0f && game_is_emergency_near(p->x, p->y)) {
            game_trigger_meeting(gs, p->id, -1);
            if (net_is_connected()) net_send_event(PKT_REPORT, p->id, -1, 0);
        }
    }

    /* Circle: Vent (Impostor only) */
    if ((pressed_btns & BTN_VENT) && p->alive && p->role == ROLE_IMPOSTOR) {
        for (int i = 0; i < MAX_VENTS; i++) {
            if (dist_sq(p->x, p->y, gs->vents[i].x, gs->vents[i].y) <= VENT_RANGE * VENT_RANGE) {
                int dest = gs->vents[i].linked_vent;
                p->x = gs->vents[dest].x;
                p->y = gs->vents[dest].y;
                p->vent_index = (uint8_t)dest;
                gs->sfx_flags |= SFX_VENT;
                break;
            }
        }
    }

    /* R1: Sabotage (Impostor only) */
    if ((pressed_btns & BTN_R1) && p->role == ROLE_IMPOSTOR) {
        uint8_t st = (uint8_t)((gs->frame_count % 3) + 1);
        game_trigger_sabotage(gs, st);
        if (net_is_connected()) net_send_event(PKT_SABOTAGE, p->id, -1, st);
    }
}

void game_update(GameState *gs, float dt) {
    gs->frame_count++;
    if (gs->status_timer > 0.0f) {
        gs->status_timer -= dt;
        if (gs->status_timer <= 0.0f) gs->status_msg[0] = '\0';
    }

    if (gs->phase == PHASE_PLAYING || gs->phase == PHASE_TASK) {
        if (gs->emergency_cooldown > 0.0f) gs->emergency_cooldown -= dt;
        if (gs->sabotage_cooldown > 0.0f) gs->sabotage_cooldown -= dt;

        if (gs->sabotage_type != SAB_NONE) {
            gs->sabotage_timer -= dt;
            if (gs->sabotage_timer <= 0.0f && (gs->sabotage_type == SAB_REACTOR || gs->sabotage_type == SAB_O2)) {
                gs->winner_role = ROLE_IMPOSTOR;
                gs->win_reason = 4;
                gs->phase = PHASE_GAME_OVER;
                return;
            }
        }

        for (uint8_t i = 0; i < gs->player_count; i++) {
            Player *p = &gs->players[i];
            if (p->kill_cooldown > 0.0f && !p->in_vent) {
                p->kill_cooldown -= dt;
                if (p->kill_cooldown < 0.0f) p->kill_cooldown = 0.0f;
            }
            if (p->is_bot && p->alive) {
                for (uint8_t j = 0; j < gs->player_count; j++) {
                    if (i == j || !gs->players[j].alive) continue;
                    if (dist_sq(p->x, p->y, gs->players[j].x, gs->players[j].y) < 110.0f * 110.0f) {
                        p->last_seen_player = (int8_t)j;
                        p->last_seen_room = game_room_from_pos(p->x, p->y);
                        p->last_seen_frame = gs->frame_count;
                    }
                }
            }
        }
        game_check_win(gs);
    } else if (gs->phase == PHASE_MEETING) {
        gs->meeting_timer -= dt;
        /* Bots cast votes smoothly over the first few seconds */
        if ((gs->frame_count % 45) == 0) {
            for (uint8_t i = 0; i < gs->player_count; i++) {
                if (gs->players[i].is_bot && gs->players[i].alive && !gs->players[i].has_voted) {
                    ai_bot_vote(gs, i);
                    break;
                }
            }
        }
        int all_voted = 1;
        for (uint8_t i = 0; i < gs->player_count; i++) {
            if (gs->players[i].alive && !gs->players[i].has_voted) {
                all_voted = 0;
                break;
            }
        }
        if (all_voted || gs->meeting_timer <= 0.0f) {
            game_resolve_meeting(gs);
        }
    } else if (gs->phase == PHASE_EJECTING) {
        gs->eject_timer -= dt;
        if (gs->eject_timer <= 0.0f) {
            gs->phase = PHASE_PLAYING;
            game_check_win(gs);
        }
    }

    /* Smooth camera follow on local player */
    const Player *lp = &gs->players[gs->local_player_id];
    float target_cx = lp->x - SCREEN_WIDTH * 0.5f;
    float target_cy = lp->y - SCREEN_HEIGHT * 0.5f;
    if (target_cx < 0) target_cx = 0;
    if (target_cy < 0) target_cy = 0;
    if (target_cx > WORLD_WIDTH - SCREEN_WIDTH) target_cx = WORLD_WIDTH - SCREEN_WIDTH;
    if (target_cy > WORLD_HEIGHT - SCREEN_HEIGHT) target_cy = WORLD_HEIGHT - SCREEN_HEIGHT;
    gs->cam_x += (target_cx - gs->cam_x) * 0.18f;
    gs->cam_y += (target_cy - gs->cam_y) * 0.18f;
}
