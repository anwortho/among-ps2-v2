#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "config.h"

typedef enum {
    ROLE_CREWMATE = 0,
    ROLE_IMPOSTOR = 1
} PlayerRole;

typedef enum {
    PHASE_MENU     = 0,
    PHASE_LOBBY    = 1,
    PHASE_PLAYING  = 2,
    PHASE_TASK     = 3,
    PHASE_MEETING  = 4,
    PHASE_EJECTING = 5,
    PHASE_GAME_OVER = 6
} GamePhase;

typedef enum {
    SAB_NONE    = 0,
    SAB_LIGHTS  = 1,
    SAB_REACTOR = 2,
    SAB_O2      = 3
} SabotageType;

typedef enum {
    TASK_WIRES    = 0,
    TASK_DOWNLOAD = 1,
    TASK_SWIPE    = 2,
    TASK_KEYPAD   = 3,
    TASK_FUEL     = 4,
    TASK_TRASH    = 5
} TaskType;

typedef enum {
    BTN_USE      = (1 << 0),  /* Cross (X) */
    BTN_KILL     = (1 << 1),  /* Square */
    BTN_REPORT   = (1 << 2),  /* Triangle */
    BTN_VENT     = (1 << 3),  /* Circle */
    BTN_START    = (1 << 4),  /* Start */
    BTN_SELECT   = (1 << 5),  /* Select (Map toggle) */
    BTN_UP       = (1 << 6),
    BTN_DOWN     = (1 << 7),
    BTN_LEFT     = (1 << 8),
    BTN_RIGHT    = (1 << 9),
    BTN_R1       = (1 << 10), /* Sabotage */
    BTN_L1       = (1 << 11)  /* Cycle sabotage / back */
} ActionButtons;

typedef struct {
    float x, y, w, h;
} WallRect;

typedef struct {
    const char *name;
    float x, y, w, h;
    uint32_t floor_col;
} RoomDef;

typedef struct {
    float x, y;
    uint8_t done;
    uint8_t room_id;
    uint8_t type; /* TaskType */
    const char *label;
} TaskNode;

typedef struct {
    float x, y;
    int linked_vent;
    uint8_t room_id;
} VentNode;

typedef struct {
    uint8_t active;
    uint8_t victim_id;
    uint8_t color_id;
    uint8_t room_id;
    float x, y;
} DeadBody;

typedef struct {
    uint8_t id;
    uint8_t active;
    uint8_t alive;
    uint8_t is_bot;
    uint8_t color_id;
    char name[12];
    PlayerRole role;
    float x, y;
    float facing; /* -1 left, +1 right */
    float walk_anim;
    uint8_t is_moving;
    float kill_cooldown;
    uint8_t in_vent;
    uint8_t vent_index;
    uint8_t has_voted;
    int8_t vote_target; /* -2 not voted, -1 skip, 0..MAX_PLAYERS-1 player */
    uint8_t tasks_completed;
    /* Short-term witness memory for AI bots */
    int8_t last_seen_player;
    int8_t last_seen_killer;
    uint8_t last_seen_room;
    uint32_t last_seen_frame;
} Player;


typedef struct {
    uint8_t active;
    uint8_t type;    /* 1=KILL 2=REPORT 3=VENT 4=TASK 5=SAB 6=FIX */
    uint8_t actor;
    uint8_t room_id;
} EventLogEntry;

typedef struct {
    /* Menu & settings */
    uint8_t net_mode;          /* NET_MODE_OFFLINE / LAN_ETH / USB_AOA */
    uint8_t menu_cursor;       /* 0..5 */
    uint8_t bot_count;         /* 3..7 */
    uint8_t impostor_count;    /* 1..2 */
    uint8_t ip_octets[4];      /* editable with D-Pad */
    uint8_t ip_cursor;         /* 0..3 */
    uint8_t show_minimap;
    /* Offline debug/dev menu (disabled in online modes) */
    uint8_t debug_menu_open;
    uint8_t debug_cursor;
    uint8_t debug_show_bots;
    uint8_t debug_noclip;
    EventLogEntry event_log[MAX_EVENT_LOG];
    uint8_t event_log_head;
    uint8_t status_msg[48];
    float status_timer;

    /* Core match state */
    GamePhase phase;
    uint8_t local_player_id;
    uint8_t player_count;
    uint32_t frame_count;
    int8_t winner_role;        /* -1 none, 0 crew, 1 impostor */
    uint8_t win_reason;        /* 0 none, 1 tasks, 2 eject, 3 parity, 4 sabotage */

    /* World & entities */
    Player players[MAX_PLAYERS];
    TaskNode tasks[MAX_TASKS_PER_GAME];
    VentNode vents[MAX_VENTS];
    DeadBody bodies[MAX_BODIES];
    uint8_t total_tasks_done;
    uint8_t total_tasks_goal;

    /* Sabotage */
    uint8_t sabotage_type;     /* SabotageType */
    float sabotage_timer;
    float sabotage_cooldown;
    float emergency_cooldown;
    uint8_t emergency_used;

    /* Mini-task interaction state */
    int8_t active_task_idx;
    float task_progress;       /* 0..1 */
    uint8_t task_step;

    /* Meeting & Voting */
    uint8_t votes[MAX_PLAYERS];
    uint8_t skip_votes;
    int8_t meeting_cursor;     /* 0..player_count (player_count = SKIP) */
    int8_t meeting_caller;
    int8_t meeting_victim;     /* -1 emergency, >=0 reported body */
    float meeting_timer;
    float eject_timer;
    int8_t ejected_player;     /* -1 skipped/tie */
    uint8_t ejected_was_imp;
    uint8_t votes_locked;

    /* Camera */
    float cam_x, cam_y;

    /* Audio event flags (SFX only — no music!) */
    uint32_t sfx_flags;
} GameState;

/* SFX event bit flags (no music) */
#define SFX_CLICK      (1u << 0)
#define SFX_STEP       (1u << 1)
#define SFX_TASK_DONE  (1u << 2)
#define SFX_KILL       (1u << 3)
#define SFX_REPORT     (1u << 4)
#define SFX_VENT       (1u << 5)
#define SFX_SABOTAGE   (1u << 6)
#define SFX_VOTE       (1u << 7)

void game_init(GameState *gs, uint8_t num_bots);
void game_start_match(GameState *gs);
void game_format_server_ip(const GameState *gs, char *out, int out_sz);
void game_set_status(GameState *gs, const char *msg, float seconds);
void game_log_event(GameState *gs, uint8_t type, uint8_t actor, uint8_t room_id);
void game_handle_input(GameState *gs, float move_x, float move_y, uint32_t pressed_btns);
void game_update(GameState *gs, float dt);
void game_check_win(GameState *gs);
void game_trigger_meeting(GameState *gs, uint8_t caller_id, int8_t victim_id);
void game_cast_vote(GameState *gs, uint8_t voter_id, int8_t target_id);
void game_resolve_meeting(GameState *gs);
void game_trigger_sabotage(GameState *gs, uint8_t sab_type);
void game_fix_sabotage(GameState *gs);
void game_kill_player(GameState *gs, uint8_t killer_id, uint8_t victim_id);
uint8_t game_room_from_pos(float x, float y);
const char *game_room_name(uint8_t room_id);
const RoomDef *game_get_rooms(int *count);
const WallRect *game_get_walls(int *count);
int game_can_walk(float x, float y);
int game_is_sabotage_fix_near(const GameState *gs, float x, float y);
int game_is_emergency_near(float x, float y);

#endif
