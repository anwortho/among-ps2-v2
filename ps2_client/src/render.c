#include <stdio.h>
#include <string.h>
#include <math.h>
#include <gsKit.h>
#include <dmaKit.h>
#include "render.h"
#include "net.h"

/*
 * Procedural 2D gsKit renderer for Among PS2 v2 (no copyrighted art assets).
 * Map layout inspired by The Skeld (Among Us is a trademark of Innersloth LLC).
 */

#define C(r,g,b,a) GS_SETREG_RGBAQ((r),(g),(b),(a),0x00)
#define COL_ARGB(v) GS_SETREG_RGBAQ(((v)>>16)&0xFF, ((v)>>8)&0xFF, (v)&0xFF, 0x80, 0x00)

static GSGLOBAL *g_gs = NULL;
static int g_prim_count = 0;

static const uint64_t g_suit_colors[MAX_PLAYERS] = {
    C(205, 36, 36, 128),
    C(32, 82, 210, 128),
    C(36, 160, 62, 128),
    C(56, 210, 215, 128),
    C(235, 130, 30, 128),
    C(240, 220, 48, 128),
    C(130, 56, 185, 128),
    C(225, 228, 232, 128)
};

static const uint8_t g_font3x5[43][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,2,2},{7,5,7,5,7},{7,5,7,1,7},
    {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7},
    {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{7,5,5,5,7},
    {7,5,7,4,4},{7,5,5,7,3},{7,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},
    {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},
    {7,1,2,4,7},{0,0,0,0,0},{0,0,7,0,0},{0,2,0,2,0},{0,0,0,0,2},
    {1,2,2,4,0},{0,1,2,4,0},{2,2,2,0,2}
};

static int glyph_index(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'Z') return 10 + (ch - 'A');
    if (ch >= 'a' && ch <= 'z') return 10 + (ch - 'a');
    if (ch == ' ') return 36;
    if (ch == '-') return 37;
    if (ch == ':') return 38;
    if (ch == '.') return 39;
    if (ch == '(' || ch == ')') return 40;
    if (ch == '/') return 41;
    if (ch == '!') return 42;
    return 36;
}

static void flush_if_full(void) {
    if (g_prim_count >= 160) {
        gsKit_queue_exec(g_gs);
        g_prim_count = 0;
    }
}

static void draw_rect(float x, float y, float w, float h, uint64_t col) {
    if (w <= 0 || h <= 0) return;
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT || x + w <= 0 || y + h <= 0) return;
    int x1 = (int)x, y1 = (int)y, x2 = (int)(x + w), y2 = (int)(y + h);
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > SCREEN_WIDTH) x2 = SCREEN_WIDTH;
    if (y2 > SCREEN_HEIGHT) y2 = SCREEN_HEIGHT;
    flush_if_full();
    gsKit_prim_sprite(g_gs, (float)x1, (float)y1, (float)x2, (float)y2, 1, col);
    g_prim_count++;
}

static void draw_border(float x, float y, float w, float h, float t, uint64_t col) {
    draw_rect(x, y, w, t, col);
    draw_rect(x, y + h - t, w, t, col);
    draw_rect(x, y, t, h, col);
    draw_rect(x + w - t, y, t, h, col);
}

static void draw_text(float x, float y, float scale, uint64_t col, const char *s) {
    if (!s) return;
    float cx = x;
    while (*s) {
        int gi = glyph_index(*s++);
        for (int r = 0; r < 5; r++) {
            uint8_t bits = g_font3x5[gi][r];
            int c = 0;
            while (c < 3) {
                if (bits & (1 << (2 - c))) {
                    int start = c;
                    while (c < 3 && (bits & (1 << (2 - c)))) c++;
                    draw_rect(cx + start * scale, y + r * scale,
                              (float)(c - start) * scale, scale, col);
                } else {
                    c++;
                }
            }
        }
        cx += 4.0f * scale;
    }
}

static void draw_astronaut(float sx, float sy, const Player *p) {
    uint64_t body = g_suit_colors[p->color_id % MAX_PLAYERS];
    uint64_t dark = C(20, 22, 28, 128);
    uint64_t visor = C(130, 218, 245, 128);
    if (!p->alive) {
        body = C(185, 210, 230, 128);
        visor = C(225, 245, 255, 128);
    }
    float bob = p->is_moving ? sinf(p->walk_anim) * 2.0f : 0.0f;
    float leg_l = p->is_moving ? sinf(p->walk_anim) * 3.0f : 0.0f;
    float leg_r = -leg_l;

    draw_rect(sx - 11, sy + 11, 22, 5, C(16, 18, 24, 128));
    if (p->facing >= 0) draw_rect(sx - 14, sy - 6 + bob, 6, 14, body);
    else                draw_rect(sx + 8,  sy - 6 + bob, 6, 14, body);
    draw_rect(sx - 9, sy - 13 + bob, 18, 22, body);
    draw_rect(sx - 7, sy - 16 + bob, 14, 4, body);
    draw_rect(sx - 8, sy + 8 + leg_l, 6, 7, body);
    draw_rect(sx + 2, sy + 8 + leg_r, 6, 7, body);
    if (p->facing >= 0) draw_rect(sx - 1, sy - 10 + bob, 11, 7, visor);
    else                draw_rect(sx - 10, sy - 10 + bob, 11, 7, visor);
    draw_border(sx - 9, sy - 13 + bob, 18, 22, 1.0f, dark);
    draw_text(sx - (float)strlen(p->name) * 4.0f, sy - 27 + bob, 2.0f,
              p->role == ROLE_IMPOSTOR ? C(255, 90, 90, 128) : C(240, 240, 245, 128),
              p->name);
}

static void draw_dead_body(float sx, float sy, uint8_t color_id) {
    uint64_t body = g_suit_colors[color_id % MAX_PLAYERS];
    draw_rect(sx - 13, sy - 4, 20, 12, body);
    draw_rect(sx + 5, sy - 1, 8, 5, C(235, 235, 240, 128));
    draw_border(sx - 16, sy - 8, 32, 20, 2.0f, C(240, 50, 50, 128));
}

int render_init(void) {
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    g_gs = gsKit_init_global();
    g_gs->Mode = GS_MODE_NTSC;
    g_gs->Interlace = GS_INTERLACED;
    g_gs->Field = GS_FIELD;
    g_gs->Width = SCREEN_WIDTH;
    g_gs->Height = SCREEN_HEIGHT;
    g_gs->PSM = GS_PSM_CT32;
    g_gs->PSMZ = GS_PSMZ_16S;
    g_gs->DoubleBuffering = GS_SETTING_ON;
    g_gs->ZBuffering = GS_SETTING_OFF;
    g_gs->PrimAlphaEnable = GS_SETTING_OFF;
    g_gs->Dithering = GS_SETTING_OFF;

    gsKit_init_screen(g_gs);
    gsKit_vram_clear(g_gs);
    gsKit_mode_switch(g_gs, GS_ONESHOT);
    return 0;
}

static void render_menu(const GameState *gs) {
    gsKit_clear(g_gs, C(10, 14, 26, 128));
    for (int i = 0; i < 24; i++) {
        float sx = (float)((i * 97 + gs->frame_count / 3) % SCREEN_WIDTH);
        float sy = (float)((i * 53) % SCREEN_HEIGHT);
        draw_rect(sx, sy, 2, 2, C(210, 225, 255, 128));
    }

    draw_text(160, 40, 4.0f, C(235, 55, 55, 128), "AMONG PS2");
    draw_text(122, 78, 2.0f, C(180, 200, 230, 128), "SKELD LAYOUT - NO MUSIC");

    draw_rect(96, 112, 448, 262, C(20, 28, 46, 128));
    draw_border(96, 112, 448, 262, 2.0f, C(70, 130, 210, 128));

    const char *mode_txt = net_mode_label(gs->net_mode);
    char bots_txt[32], imp_txt[32], ip_txt[40];
    snprintf(bots_txt, sizeof(bots_txt), "AI BOTS: %u", gs->bot_count);
    snprintf(imp_txt, sizeof(imp_txt), "IMPOSTORS: %u", gs->impostor_count);
    snprintf(ip_txt, sizeof(ip_txt), "SERVER IP: %u.%u.%u.%u",
             gs->ip_octets[0], gs->ip_octets[1], gs->ip_octets[2], gs->ip_octets[3]);

    const char *labels[5] = {
        mode_txt, bots_txt, imp_txt, ip_txt, "START GAME (PRESS START)"
    };
    for (int i = 0; i < 5; i++) {
        uint64_t col = (gs->menu_cursor == i) ? C(255, 230, 90, 128) : C(220, 230, 242, 128);
        if (gs->menu_cursor == i) {
            draw_rect(114, 140 + i * 42 - 6, 412, 28, C(45, 76, 130, 128));
        }
        draw_text(128, 140 + i * 42, 2.0f, col, labels[i]);
    }

    draw_text(112, 390, 2.0f, C(165, 185, 210, 128), "DPAD:MOVE  X/O:IP  START:PLAY");
    draw_text(98, 418, 1.5f, C(120, 135, 158, 128), "AMONG US IS TRADEMARK OF INNERSLOTH LLC");
    if (gs->status_msg[0]) {
        draw_text(120, 430, 1.8f, C(255, 130, 100, 128), (const char *)gs->status_msg);
    }
}

static void render_world(const GameState *gs) {
    int rcount = 0, wcount = 0;
    const RoomDef *rooms = game_get_rooms(&rcount);
    const WallRect *walls = game_get_walls(&wcount);

    gsKit_clear(g_gs, C(12, 14, 22, 128));

    for (int i = 0; i < rcount; i++) {
        float x = rooms[i].x - gs->cam_x;
        float y = rooms[i].y - gs->cam_y;
        draw_rect(x, y, rooms[i].w, rooms[i].h, COL_ARGB(rooms[i].floor_col));
        draw_text(x + 10, y + 10, 2.0f, C(210, 220, 235, 128), rooms[i].name);
    }
    for (int i = 0; i < wcount; i++) {
        float x = walls[i].x - gs->cam_x;
        float y = walls[i].y - gs->cam_y;
        draw_rect(x, y, walls[i].w, walls[i].h, C(28, 32, 46, 128));
        draw_border(x, y, walls[i].w, walls[i].h, 2.0f, C(96, 108, 138, 128));
    }

    /* Cafeteria emergency table button */
    draw_rect(630 - gs->cam_x, 150 - gs->cam_y, 20, 20, C(220, 42, 42, 128));
    draw_border(628 - gs->cam_x, 148 - gs->cam_y, 24, 24, 2.0f, C(240, 240, 245, 128));

    for (int i = 0; i < MAX_VENTS; i++) {
        float vx = gs->vents[i].x - gs->cam_x;
        float vy = gs->vents[i].y - gs->cam_y;
        draw_rect(vx - 14, vy - 10, 28, 20, C(65, 72, 84, 128));
        draw_rect(vx - 10, vy - 6, 20, 3, C(22, 26, 34, 128));
        draw_rect(vx - 10, vy - 1, 20, 3, C(22, 26, 34, 128));
        draw_rect(vx - 10, vy + 4, 20, 3, C(22, 26, 34, 128));
    }

    for (int i = 0; i < MAX_TASKS_PER_GAME; i++) {
        if (gs->tasks[i].done) continue;
        float tx = gs->tasks[i].x - gs->cam_x;
        float ty = gs->tasks[i].y - gs->cam_y;
        draw_rect(tx - 12, ty - 12, 24, 24, C(240, 205, 50, 128));
        draw_border(tx - 13, ty - 13, 26, 26, 2.0f, C(255, 245, 140, 128));
    }

    for (int i = 0; i < MAX_BODIES; i++) {
        if (!gs->bodies[i].active) continue;
        draw_dead_body(gs->bodies[i].x - gs->cam_x, gs->bodies[i].y - gs->cam_y, gs->bodies[i].color_id);
    }

    for (uint8_t i = 0; i < gs->player_count; i++) {
        const Player *p = &gs->players[i];
        if (!p->active || p->in_vent) continue;
        if (!p->alive && gs->players[gs->local_player_id].alive) continue;
        draw_astronaut(p->x - gs->cam_x, p->y - gs->cam_y, p);
    }

    if (gs->sabotage_type == SAB_LIGHTS && gs->players[gs->local_player_id].role == ROLE_CREWMATE) {
        draw_rect(0, 0, SCREEN_WIDTH, 110, C(4, 4, 8, 128));
        draw_rect(0, 338, SCREEN_WIDTH, 110, C(4, 4, 8, 128));
        draw_rect(0, 110, 150, 228, C(4, 4, 8, 128));
        draw_rect(490, 110, 150, 228, C(4, 4, 8, 128));
    }

    draw_rect(14, 12, 230, 22, C(16, 20, 30, 128));
    draw_border(14, 12, 230, 22, 2.0f, C(180, 195, 210, 128));
    float pct = (gs->total_tasks_goal > 0) ? (float)gs->total_tasks_done / (float)gs->total_tasks_goal : 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    draw_rect(17, 15, 224.0f * pct, 16, C(52, 205, 86, 128));
    draw_text(22, 18, 2.0f, C(250, 250, 255, 128), "TASKS");

    const Player *lp = &gs->players[gs->local_player_id];
    draw_text(440, 14, 2.0f,
              lp->role == ROLE_IMPOSTOR ? C(255, 80, 80, 128) : C(110, 225, 255, 128),
              lp->role == ROLE_IMPOSTOR ? "IMPOSTOR" : "CREWMATE");
    draw_text(420, 34, 2.0f, C(210, 220, 235, 128), game_room_name(game_room_from_pos(lp->x, lp->y)));

    if (gs->sabotage_type != SAB_NONE) {
        char stxt[48];
        snprintf(stxt, sizeof(stxt), "SABOTAGE %dS", (int)gs->sabotage_timer);
        draw_rect(220, 42, 200, 24, C(195, 24, 24, 128));
        draw_text(242, 49, 2.0f, C(255, 240, 190, 128), stxt);
    }

    draw_rect(10, 412, 620, 28, C(12, 16, 26, 128));
    if (lp->role == ROLE_IMPOSTOR) {
        char kbuf[48];
        snprintf(kbuf, sizeof(kbuf), "SQ:KILL(%d) O:VENT R1:SAB TRI:REP",
                 (int)ceilf(lp->kill_cooldown));
        draw_text(22, 421, 2.0f, C(255, 185, 185, 128), kbuf);
    } else {
        draw_text(22, 421, 2.0f, C(200, 235, 255, 128), "X:TASK  TRI:REPORT  SEL:MAP");
    }

    if (gs->status_msg[0]) {
        draw_rect(150, 72, 340, 26, C(16, 16, 24, 128));
        draw_text(164, 80, 2.0f, C(255, 240, 120, 128), (const char *)gs->status_msg);
    }

    if (gs->show_minimap) {
        float mx = 120, my = 84, mw = 400, mh = 260;
        draw_rect(mx, my, mw, mh, C(12, 20, 34, 128));
        draw_border(mx, my, mw, mh, 2.0f, C(90, 180, 240, 128));
        float sx = mw / (float)WORLD_WIDTH;
        float sy = mh / (float)WORLD_HEIGHT;
        for (int i = 0; i < rcount; i++) {
            draw_rect(mx + rooms[i].x * sx, my + rooms[i].y * sy,
                      rooms[i].w * sx, rooms[i].h * sy, C(60, 82, 112, 128));
        }
        for (int i = 0; i < MAX_TASKS_PER_GAME; i++) {
            if (!gs->tasks[i].done) {
                draw_rect(mx + gs->tasks[i].x * sx - 2, my + gs->tasks[i].y * sy - 2, 5, 5, C(255, 225, 45, 128));
            }
        }
        draw_rect(mx + lp->x * sx - 3, my + lp->y * sy - 3, 7, 7, C(255, 65, 65, 128));
        draw_text(mx + 12, my + 8, 2.0f, C(220, 240, 255, 128), "THE SKELD MAP");
    }
}

static void render_task_overlay(const GameState *gs) {
    render_world(gs);
    draw_rect(140, 120, 360, 200, C(20, 28, 42, 128));
    draw_border(140, 120, 360, 200, 3.0f, C(240, 210, 60, 128));
    const char *lbl = (gs->active_task_idx >= 0) ? gs->tasks[gs->active_task_idx].label : "TASK";
    draw_text(195, 148, 2.5f, C(255, 240, 150, 128), lbl);
    draw_rect(175, 206, 290, 30, C(10, 12, 18, 128));
    draw_rect(179, 210, 282.0f * gs->task_progress, 22, C(55, 215, 90, 128));
    draw_text(182, 260, 2.0f, C(220, 230, 240, 128), "PRESS X   O: CANCEL");
}

static void render_meeting(const GameState *gs) {
    gsKit_clear(g_gs, C(24, 30, 44, 128));
    draw_rect(54, 28, 532, 392, C(205, 215, 228, 128));
    draw_border(54, 28, 532, 392, 4.0f, C(52, 66, 86, 128));

    char hdr[48];
    snprintf(hdr, sizeof(hdr), "VOTE (%dS)", (int)ceilf(gs->meeting_timer));
    draw_text(220, 46, 3.0f, C(30, 38, 52, 128), hdr);

    for (uint8_t i = 0; i < gs->player_count; i++) {
        const Player *p = &gs->players[i];
        float ry = 88 + i * 32;
        uint64_t bg = (gs->meeting_cursor == i) ? C(255, 230, 120, 128) : C(235, 240, 246, 128);
        if (!p->alive) bg = C(145, 150, 158, 128);
        draw_rect(82, ry, 476, 26, bg);
        draw_rect(90, ry + 5, 16, 16, g_suit_colors[p->color_id % MAX_PLAYERS]);
        draw_text(118, ry + 8, 2.0f, C(25, 30, 40, 128), p->name);
        if (!p->alive) draw_text(300, ry + 8, 2.0f, C(150, 30, 30, 128), "DEAD");
        else if (p->has_voted) draw_text(300, ry + 8, 2.0f, C(30, 125, 50, 128), "VOTED");
    }

    float sy = 88 + gs->player_count * 32 + 6;
    uint64_t sbg = (gs->meeting_cursor == gs->player_count) ? C(255, 230, 120, 128) : C(180, 192, 205, 128);
    draw_rect(82, sy, 476, 28, sbg);
    draw_text(260, sy + 9, 2.0f, C(25, 30, 40, 128), "SKIP VOTE");
    draw_text(136, 396, 2.0f, C(40, 48, 60, 128), "UP/DOWN: SELECT   X: VOTE");
}

static void render_eject(const GameState *gs) {
    gsKit_clear(g_gs, C(6, 8, 16, 128));
    char msg[64];
    if (gs->ejected_player < 0) {
        snprintf(msg, sizeof(msg), "SKIPPED / TIE");
    } else {
        const Player *ep = &gs->players[gs->ejected_player];
        snprintf(msg, sizeof(msg), "%s WAS %sIMPOSTOR",
                 ep->name, gs->ejected_was_imp ? "" : "NOT ");
    }
    draw_text(160, 210, 2.5f, C(240, 245, 255, 128), msg);
}

static void render_game_over(const GameState *gs) {
    gsKit_clear(g_gs, gs->winner_role == ROLE_CREWMATE ? C(16, 52, 92, 128) : C(82, 14, 18, 128));
    draw_text(180, 160, 4.0f, C(255, 245, 200, 128),
              gs->winner_role == ROLE_CREWMATE ? "VICTORY" : "DEFEAT");
    draw_text(165, 220, 2.5f, C(230, 235, 245, 128),
              gs->winner_role == ROLE_CREWMATE ? "CREWMATES WIN!" : "IMPOSTORS WIN!");
    draw_text(155, 290, 2.0f, C(200, 215, 230, 128), "START: RETRY   SELECT: MENU");
}

void render_frame(const GameState *gs) {
    if (!g_gs) return;
    g_prim_count = 0;
    switch (gs->phase) {
        case PHASE_MENU:
        case PHASE_LOBBY:     render_menu(gs); break;
        case PHASE_PLAYING:   render_world(gs); break;
        case PHASE_TASK:      render_task_overlay(gs); break;
        case PHASE_MEETING:   render_meeting(gs); break;
        case PHASE_EJECTING:  render_eject(gs); break;
        case PHASE_GAME_OVER: render_game_over(gs); break;
    }
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
    gsKit_vsync_wait();
}

void render_shutdown(void) {
    if (g_gs) {
        gsKit_deinit_global(g_gs);
        g_gs = NULL;
    }
}
EOF
