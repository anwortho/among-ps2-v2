#include <stdio.h>
#include <string.h>
#include <math.h>
#include <gsKit.h>
#include <dmaKit.h>
#include "render.h"
#include "net.h"

/*
 * Upgraded 100% original procedural 2D gsKit renderer for Among PS2 v2.
 * No copyrighted assets or official sprites/logos are included.
 * Among Us & The Skeld are trademarks of Innersloth LLC.
 */

#define C(r,g,b,a) GS_SETREG_RGBAQ((r),(g),(b),(a),0x00)
#define COL_ARGB(v) GS_SETREG_RGBAQ(((v)>>16)&0xFF, ((v)>>8)&0xFF, (v)&0xFF, 0x80, 0x00)

static GSGLOBAL *g_gs = NULL;
static int g_prim_count = 0;

/* Bright body + shaded underbelly pairs for crisp 3D comic-style bean astronauts */
static const uint64_t g_suit_hi[MAX_PLAYERS] = {
    C(215, 34, 34, 128),  /* Red */
    C(24, 68, 212, 128),  /* Blue */
    C(22, 148, 52, 128),  /* Green */
    C(56, 224, 222, 128), /* Cyan */
    C(242, 128, 18, 128), /* Orange */
    C(245, 232, 72, 128), /* Yellow */
    C(120, 48, 192, 128), /* Purple */
    C(220, 226, 238, 128) /* White */
};

static const uint64_t g_suit_lo[MAX_PLAYERS] = {
    C(130, 14, 28, 128),
    C(12, 34, 130, 128),
    C(10, 82, 34, 128),
    C(26, 138, 148, 128),
    C(168, 72, 12, 128),
    C(186, 152, 28, 128),
    C(66, 22, 118, 128),
    C(138, 152, 178, 128)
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
    if (x + w < -4.0f || x > SCREEN_WIDTH + 4.0f || y + h < -4.0f || y > SCREEN_HEIGHT + 4.0f) return;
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

static void draw_text_shadow(float x, float y, float scale, uint64_t col, const char *s) {
    draw_text(x + scale * 0.6f, y + scale * 0.6f, scale, C(6, 8, 12, 128), s);
    draw_text(x, y, scale, col, s);
}

/* Smooth rounded comic-style bean astronaut */
static void draw_astronaut(float sx, float sy, const Player *p, int viewer_is_impostor) {
    uint8_t cid = p->color_id % MAX_PLAYERS;
    uint64_t hi = g_suit_hi[cid];
    uint64_t lo = g_suit_lo[cid];
    uint64_t ink = C(14, 16, 22, 128);
    uint64_t visor_dark = C(62, 130, 158, 128);
    uint64_t visor_hi = C(152, 224, 248, 128);
    uint64_t visor_shine = C(240, 250, 255, 128);

    if (!p->alive) {
        hi = C(180, 210, 232, 128);
        lo = C(110, 145, 175, 128);
    }

    float bob = p->is_moving ? sinf(p->walk_anim) * 2.0f : 0.0f;
    float leg_l = p->is_moving ? sinf(p->walk_anim) * 3.5f : 0.0f;
    float leg_r = -leg_l;

    /* Walk dust puff */
    if (p->is_moving && ((int)(p->walk_anim * 2.0f) & 1)) {
        draw_rect(sx - p->facing * 12.0f, sy + 12.0f, 5, 4, C(165, 175, 192, 128));
    }
    /* Ground shadow */
    draw_rect(sx - 12, sy + 13, 24, 5, C(18, 22, 30, 128));

    /* Rounded backpack behind torso */
    float bx = (p->facing >= 0) ? (sx - 17) : (sx + 9);
    draw_rect(bx - 1, sy - 9 + bob, 10, 18, ink);
    draw_rect(bx,     sy - 8 + bob, 8, 16, lo);
    draw_rect(bx,     sy - 8 + bob, 8, 8,  hi);

    /* Dark ink outer silhouette (bean shape) */
    draw_rect(sx - 11, sy - 14 + bob, 22, 25, ink);
    draw_rect(sx - 9,  sy - 18 + bob, 18, 6,  ink);

    /* Shaded base torso */
    draw_rect(sx - 9, sy - 13 + bob, 18, 22, lo);
    draw_rect(sx - 7, sy - 16 + bob, 14, 5,  hi);
    /* Bright upper highlight */
    draw_rect(sx - 9, sy - 13 + bob, 18, 14, hi);

    /* Animated legs with dark ink outline */
    draw_rect(sx - 9, sy + 9 + leg_l, 8, 8, ink);
    draw_rect(sx - 8, sy + 9 + leg_l, 6, 6, lo);
    draw_rect(sx + 1, sy + 9 + leg_r, 8, 8, ink);
    draw_rect(sx + 2, sy + 9 + leg_r, 6, 6, lo);

    /* Glossy visor with specular highlight */
    float vx = (p->facing >= 0) ? (sx - 2) : (sx - 12);
    draw_rect(vx - 1, sy - 12 + bob, 15, 10, ink);
    draw_rect(vx,     sy - 11 + bob, 13, 8,  visor_dark);
    draw_rect(vx,     sy - 11 + bob, 13, 5,  visor_hi);
    draw_rect(vx + 2, sy - 10 + bob, 6,  2,  visor_shine);

    /* Crisp shadowed name plate */
    float nw = (float)strlen(p->name) * 8.0f;
    draw_text_shadow(sx - nw * 0.5f, sy - 30 + bob, 2.0f,
                     (viewer_is_impostor && p->role == ROLE_IMPOSTOR) ? C(255, 84, 84, 128) : C(242, 246, 255, 128),
                     p->name);
}

static void draw_dead_body(float sx, float sy, uint8_t color_id) {
    uint8_t cid = color_id % MAX_PLAYERS;
    draw_rect(sx - 15, sy - 6, 24, 16, C(14, 16, 22, 128));
    draw_rect(sx - 14, sy - 5, 22, 14, g_suit_lo[cid]);
    draw_rect(sx - 14, sy - 5, 22, 8,  g_suit_hi[cid]);
    /* Bone sticking out */
    draw_rect(sx + 6, sy - 2, 10, 6, C(238, 240, 245, 128));
    draw_rect(sx + 13, sy - 4, 4, 4, C(238, 240, 245, 128));
    draw_rect(sx + 13, sy + 2, 4, 4, C(238, 240, 245, 128));
}

static void draw_room_props(const GameState *gs) {
    float cx = gs->cam_x, cy = gs->cam_y;
    int pulse = (int)(sinf((float)gs->frame_count * 0.1f) * 20.0f);

    /* Cafeteria table (matches wall 895,182,130,100) + Emergency button */
    draw_rect(895 - cx, 182 - cy, 130, 100, C(104, 114, 134, 128));
    draw_border(895 - cx, 182 - cy, 130, 100, 3.0f, C(36, 42, 54, 128));
    draw_rect(942 - cx, 214 - cy, 36, 36, C(208, 216, 232, 128));
    draw_rect(948 - cx, 220 - cy, 24, 24, C(232, 42, 42, 128));

    /* Reactor glowing blue core (room 60,405,210,315) */
    draw_rect(120 - cx, 495 - cy, 84, 120, C(26, 48, 86, 128));
    draw_rect(136 - cx, 512 - cy, 52, 86, C(60, 175 + pulse, 245, 128));

    /* MedBay scanner pad (room 472,360,210,218) */
    draw_rect(534 - cx, 430 - cy, 72, 72, C(32, 68, 56, 128));
    draw_rect(546 - cx, 442 - cy, 48, 48, C(68, 210 + (pulse / 2), 140, 128));

    /* Admin swipe table (room 975,488,248,218) */
    draw_rect(1038 - cx, 558 - cy, 105, 56, C(88, 96, 108, 128));
    draw_rect(1058 - cx, 572 - cy, 64, 28, C(45, 138, 118, 128));

    /* Navigation cockpit windshield looking at stars (room 1605,390,248,330) */
    draw_rect(1802 - cx, 442 - cy, 34, 225, C(12, 16, 28, 128));
    draw_border(1802 - cx, 442 - cy, 34, 225, 2.0f, C(100, 150, 210, 128));
    draw_rect(1816 - cx, 476 - cy, 4, 4, C(240, 245, 255, 128));
    draw_rect(1822 - cx, 558 - cy, 4, 4, C(240, 245, 255, 128));
    draw_rect(1812 - cx, 618 - cy, 4, 4, C(240, 245, 255, 128));

    /* Electrical cables & panel (room 412,682,232,262) */
    draw_rect(476 - cx, 770 - cy, 48, 68, C(46, 52, 62, 128));
    draw_rect(486 - cx, 782 - cy, 28, 8, C(230, 60, 50, 128));
    draw_rect(486 - cx, 800 - cy, 28, 8, C(60, 135, 235, 128));
    draw_rect(486 - cx, 818 - cy, 28, 8, C(240, 215, 55, 128));

    /* Security monitors (room 315,428,172,195) */
    draw_rect(352 - cx, 468 - cy, 66, 30, C(34, 42, 54, 128));
    draw_rect(360 - cx, 474 - cy, 22, 18, C(70, 185, 160, 128));
    draw_rect(388 - cx, 474 - cy, 22, 18, C(70, 185, 160, 128));

    /* Storage crates (room 690,750,300,352) */
    draw_rect(760 - cx, 880 - cy, 52, 46, C(118, 92, 62, 128));
    draw_border(760 - cx, 880 - cy, 52, 46, 2.0f, C(58, 44, 28, 128));
    draw_rect(860 - cx, 980 - cy, 56, 48, C(96, 108, 120, 128));
    draw_border(860 - cx, 980 - cy, 56, 48, 2.0f, C(46, 52, 62, 128));

    /* Weapons console (room 1305,90,300,240) */
    draw_rect(1418 - cx, 168 - cy, 60, 40, C(42, 68, 72, 128));
    draw_rect(1428 - cx, 176 - cy, 40, 24, C(82, 220, 140, 128));

    /* Shields glow tiles (room 1328,795,292,262) */
    draw_rect(1430 - cx, 920 - cy, 70, 46, C(54, 72, 86, 128));
    draw_rect(1442 - cx, 932 - cy, 46, 22, C(238, 214, 110, 128));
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
    gsKit_clear(g_gs, C(6, 8, 16, 128));
    for (int i = 0; i < 28; i++) {
        float sx = (float)((i * 89 + gs->frame_count / 2) % SCREEN_WIDTH);
        float sy = (float)((i * 53) % SCREEN_HEIGHT);
        float sz = (i % 5 == 0) ? 3.0f : 2.0f;
        draw_rect(sx, sy, sz, sz, C(215, 228, 255, 128));
    }

    draw_text_shadow(150, 34, 4.0f, C(235, 52, 52, 128), "AMONG PS2");
    draw_text_shadow(118, 74, 2.0f, C(155, 205, 240, 128), "SKELD V3.3  -  SFX ONLY");
    /* Animated floating astronauts in background */
    for (int f = 0; f < 4; f++) {
        float fx = (float)(((int)(gs->frame_count / (f + 2)) + f * 170) % 660) - 20.0f;
        float fy = 120.0f + f * 72.0f;
        draw_rect(fx, fy, 16, 20, g_suit_hi[(f * 2) % MAX_PLAYERS]);
        draw_rect(fx + 8, fy + 4, 8, 6, C(155, 226, 248, 128));
    }

    draw_rect(90, 108, 460, 266, C(16, 24, 40, 128));
    draw_border(90, 108, 460, 266, 3.0f, C(78, 145, 225, 128));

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
        uint64_t col = (gs->menu_cursor == i) ? C(255, 232, 88, 128) : C(222, 232, 245, 128);
        if (gs->menu_cursor == i) {
            draw_rect(108, 136 + i * 44 - 6, 424, 30, C(42, 74, 132, 128));
            draw_border(108, 136 + i * 44 - 6, 424, 30, 2.0f, C(255, 232, 88, 128));
        }
        draw_text(124, 136 + i * 44, 2.0f, col, labels[i]);
    }

    draw_text(112, 390, 2.0f, C(165, 185, 210, 128), "DPAD:MOVE  X/O:IP  START:PLAY");
    draw_text(88, 418, 1.5f, C(120, 135, 158, 128), "AMONG US IS TRADEMARK OF INNERSLOTH LLC");
    if (gs->status_msg[0]) {
        draw_text(120, 430, 1.8f, C(255, 130, 100, 128), (const char *)gs->status_msg);
    }
}

static void draw_action_button(float x, float y, const char *label, uint64_t col, int cd) {
    draw_rect(x, y, 66, 36, C(22, 26, 36, 128));
    draw_border(x, y, 66, 36, 2.0f, col);
    draw_text(x + 8, y + 12, 2.0f, col, label);
    if (cd > 0) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", cd);
        draw_text_shadow(x + 24, y - 16, 2.0f, C(255, 235, 120, 128), buf);
    }
}

static void render_world(const GameState *gs) {
    int rcount = 0, wcount = 0;
    const RoomDef *rooms = game_get_rooms(&rcount);
    const WallRect *walls = game_get_walls(&wcount);

    /* Deep space outside the ship */
    gsKit_clear(g_gs, C(6, 8, 16, 128));
    for (int i = 0; i < 18; i++) {
        float sx = (float)((i * 113 + gs->frame_count / 4) % SCREEN_WIDTH);
        float sy = (float)((i * 67) % SCREEN_HEIGHT);
        draw_rect(sx, sy, 2, 2, C(195, 212, 245, 128));
    }

    /* Connecting steel corridors linking all 14 rooms (The Skeld layout) */
    {
        static const struct { float x, y, w, h; } halls[] = {
            {  345, 162, 398, 102 }, /* Upper Engine <-> Cafeteria */
            { 1178, 162, 135, 102 }, /* Cafeteria <-> Weapons */
            {  892, 382, 135, 375 }, /* Cafeteria <-> Admin/Storage */
            {  138, 352, 132, 435 }, /* Upper Engine <-> Reactor <-> Lower Engine */
            {  338, 428, 142,  98 }, /* West Hallway <-> MedBay/Security */
            {  345, 840,  82,  98 }, /* Lower Engine <-> Electrical */
            {  345, 938, 352,  98 }, /* Lower Engine/Electrical <-> Storage */
            {  638, 540,  75, 232 }, /* MedBay <-> Storage/Electrical */
            {  840, 540, 142,  98 }, /* Central Hall <-> Admin */
            {  982, 878,  68, 105 }, /* Storage <-> Comms */
            {  982, 840, 352,  98 }, /* Storage <-> Shields */
            { 1215, 495,  82,  98 }, /* Admin <-> O2 */
            { 1492, 465, 120, 102 }, /* O2 <-> Navigation */
            { 1380, 322, 105,  98 }, /* Weapons <-> O2 */
            { 1492, 608, 105, 195 }, /* O2/Navigation <-> Shields */
            { 1620, 712,  98, 158 }  /* Navigation <-> Shields */
        };
        int hcount = (int)(sizeof(halls) / sizeof(halls[0]));
        for (int i = 0; i < hcount; i++) {
            float hx = halls[i].x - gs->cam_x;
            float hy = halls[i].y - gs->cam_y;
            draw_rect(hx, hy, halls[i].w, halls[i].h, C(58, 64, 76, 128));
            draw_border(hx, hy, halls[i].w, halls[i].h, 2.0f, C(32, 37, 48, 128));
        }
    }

    /* Room floors with clean panel trim */
    for (int i = 0; i < rcount; i++) {
        float x = rooms[i].x - gs->cam_x;
        float y = rooms[i].y - gs->cam_y;
        draw_rect(x, y, rooms[i].w, rooms[i].h, COL_ARGB(rooms[i].floor_col));
        draw_border(x, y, rooms[i].w, rooms[i].h, 2.0f, C(34, 40, 52, 128));
        draw_text_shadow(x + 12, y + 10, 2.0f, C(222, 230, 244, 128), rooms[i].name);
    }

    draw_room_props(gs);

    /* Hull walls with beveled metallic top edge */
    for (int i = 0; i < wcount; i++) {
        float x = walls[i].x - gs->cam_x;
        float y = walls[i].y - gs->cam_y;
        draw_rect(x, y, walls[i].w, walls[i].h, C(28, 34, 48, 128));
        draw_rect(x, y, walls[i].w, 6, C(110, 128, 165, 128));
        draw_border(x, y, walls[i].w, walls[i].h, 1.0f, C(16, 20, 28, 128));
    }

    /* Vents */
    for (int i = 0; i < MAX_VENTS; i++) {
        float vx = gs->vents[i].x - gs->cam_x;
        float vy = gs->vents[i].y - gs->cam_y;
        draw_rect(vx - 15, vy - 11, 30, 22, C(88, 96, 112, 128));
        draw_border(vx - 15, vy - 11, 30, 22, 2.0f, C(26, 30, 38, 128));
        draw_rect(vx - 10, vy - 6, 20, 3, C(20, 24, 32, 128));
        draw_rect(vx - 10, vy - 1, 20, 3, C(20, 24, 32, 128));
        draw_rect(vx - 10, vy + 4, 20, 3, C(20, 24, 32, 128));
    }

    /* Task glowing stations */
    for (int i = 0; i < MAX_TASKS_PER_GAME; i++) {
        if (gs->tasks[i].done) continue;
        float tx = gs->tasks[i].x - gs->cam_x;
        float ty = gs->tasks[i].y - gs->cam_y;
        draw_rect(tx - 13, ty - 13, 26, 26, C(245, 208, 48, 128));
        draw_border(tx - 14, ty - 14, 28, 28, 2.0f, C(255, 248, 165, 128));
    }

    /* Dead bodies */
    for (int i = 0; i < MAX_BODIES; i++) {
        if (!gs->bodies[i].active) continue;
        draw_dead_body(gs->bodies[i].x - gs->cam_x, gs->bodies[i].y - gs->cam_y, gs->bodies[i].color_id);
    }

    /* Astronauts */
    for (uint8_t i = 0; i < gs->player_count; i++) {
        const Player *p = &gs->players[i];
        if (!p->active || p->in_vent) continue;
        if (!p->alive && gs->players[gs->local_player_id].alive) continue;
        draw_astronaut(p->x - gs->cam_x, p->y - gs->cam_y, p, gs->players[gs->local_player_id].role == ROLE_IMPOSTOR);
    }

    /* Lights-out darkness border for Crewmates */
    if (gs->sabotage_type == SAB_LIGHTS && gs->players[gs->local_player_id].role == ROLE_CREWMATE) {
        draw_rect(0, 0, SCREEN_WIDTH, 110, C(4, 4, 8, 128));
        draw_rect(0, 338, SCREEN_WIDTH, 110, C(4, 4, 8, 128));
        draw_rect(0, 110, 150, 228, C(4, 4, 8, 128));
        draw_rect(490, 110, 150, 228, C(4, 4, 8, 128));
    }

    /* Sleek top-left green Total Tasks bar */
    draw_rect(12, 10, 244, 26, C(22, 26, 36, 128));
    draw_border(12, 10, 244, 26, 2.0f, C(200, 212, 228, 128));
    float pct = (gs->total_tasks_goal > 0) ? (float)gs->total_tasks_done / (float)gs->total_tasks_goal : 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    draw_rect(16, 14, 236.0f * pct, 18, C(62, 218, 92, 128));
    draw_text_shadow(22, 18, 2.0f, C(250, 252, 255, 128), "TOTAL TASKS");

    /* Role & Room label */
    const Player *lp = &gs->players[gs->local_player_id];
    draw_text_shadow(442, 12, 2.0f,
                     lp->role == ROLE_IMPOSTOR ? C(255, 76, 76, 128) : C(110, 232, 255, 128),
                     lp->role == ROLE_IMPOSTOR ? "IMPOSTOR" : "CREWMATE");
    draw_text_shadow(412, 34, 2.0f, C(220, 230, 244, 128), game_room_name(game_room_from_pos(lp->x, lp->y)));

    if (gs->sabotage_type != SAB_NONE) {
        char stxt[48];
        snprintf(stxt, sizeof(stxt), "SABOTAGE %dS", (int)gs->sabotage_timer);
        draw_rect(210, 44, 220, 26, C(205, 24, 24, 128));
        draw_text_shadow(232, 51, 2.0f, C(255, 244, 195, 128), stxt);
    }

    /* Bottom-left KILL icon badge + availability (Impostor) or USE prompt (Crew) */
    if (lp->role == ROLE_IMPOSTOR && lp->alive) {
        int has_target = 0;
        for (uint8_t i = 0; i < gs->player_count; i++) {
            if (i == lp->id || !gs->players[i].alive || gs->players[i].role == ROLE_IMPOSTOR) continue;
            float dx = gs->players[i].x - lp->x;
            float dy = gs->players[i].y - lp->y;
            if (dx * dx + dy * dy <= KILL_RANGE * KILL_RANGE) { has_target = 1; break; }
        }
        int cd = (int)ceilf(lp->kill_cooldown);
        uint64_t bcol = (cd > 0) ? C(165, 130, 55, 128) : (has_target ? C(245, 48, 48, 128) : C(95, 102, 118, 128));
        draw_rect(14, 366, 98, 68, C(16, 20, 30, 128));
        draw_border(14, 366, 98, 68, 3.0f, bcol);
        /* Crossed blade / target icon (original procedural graphic) */
        draw_rect(38, 376, 8, 22, bcol);
        draw_rect(30, 384, 24, 6, bcol);
        draw_rect(54, 380, 18, 4, C(235, 240, 248, 128));
        draw_rect(60, 374, 6, 16, C(235, 240, 248, 128));
        if (cd > 0) {
            char cbuf[16];
            snprintf(cbuf, sizeof(cbuf), "SQ: %dS", cd);
            draw_text_shadow(24, 408, 2.0f, C(255, 225, 110, 128), cbuf);
        } else if (has_target) {
            draw_text_shadow(20, 408, 2.0f, C(255, 85, 85, 128), "SQ: KILL!");
        } else {
            draw_text(22, 408, 2.0f, C(165, 175, 190, 128), "SQ: WAIT");
        }
    }

    /* Classic Among Us-style bottom-right action buttons */
    draw_action_button(562, 396, "USE:X",  C(110, 230, 255, 128), 0);
    draw_action_button(488, 396, "REP:T",  C(255, 185, 65, 128),  0);
    if (lp->role == ROLE_IMPOSTOR) {
        draw_action_button(414, 396, "KILL:S", C(255, 70, 70, 128), (int)ceilf(lp->kill_cooldown));
        draw_action_button(340, 396, "VENT:O", C(195, 205, 225, 128), 0);
        draw_action_button(266, 396, "SAB:R1", C(235, 110, 60, 128), (int)ceilf(gs->sabotage_cooldown));
    }

    if (gs->status_msg[0]) {
        draw_rect(150, 72, 340, 26, C(16, 18, 28, 128));
        draw_border(150, 72, 340, 26, 2.0f, C(245, 215, 75, 128));
        draw_text(164, 80, 2.0f, C(255, 242, 130, 128), (const char *)gs->status_msg);
    }

    if (gs->show_minimap) {
        float mx = 110, my = 80, mw = 420, mh = 270;
        draw_rect(mx, my, mw, mh, C(12, 22, 38, 128));
        draw_border(mx, my, mw, mh, 3.0f, C(96, 192, 248, 128));
        float sx = mw / (float)WORLD_WIDTH;
        float sy = mh / (float)WORLD_HEIGHT;
        for (int i = 0; i < rcount; i++) {
            draw_rect(mx + rooms[i].x * sx, my + rooms[i].y * sy,
                      rooms[i].w * sx, rooms[i].h * sy, C(68, 92, 126, 128));
            draw_border(mx + rooms[i].x * sx, my + rooms[i].y * sy,
                        rooms[i].w * sx, rooms[i].h * sy, 1.0f, C(140, 175, 215, 128));
        }
        for (int i = 0; i < MAX_TASKS_PER_GAME; i++) {
            if (!gs->tasks[i].done) {
                draw_rect(mx + gs->tasks[i].x * sx - 3, my + gs->tasks[i].y * sy - 3, 6, 6, C(255, 225, 45, 128));
            }
        }
        if (gs->sabotage_type != SAB_NONE && ((gs->frame_count / 12) & 1)) {
            float sbx = (gs->sabotage_type == SAB_LIGHTS) ? 518.0f : (gs->sabotage_type == SAB_REACTOR ? 162.0f : 1395.0f);
            float sby = (gs->sabotage_type == SAB_LIGHTS) ? 810.0f : (gs->sabotage_type == SAB_REACTOR ? 555.0f : 510.0f);
            draw_rect(mx + sbx * sx - 6, my + sby * sy - 6, 12, 12, C(255, 40, 40, 128));
        }
        if (gs->net_mode == NET_MODE_OFFLINE && gs->debug_show_bots) {
            for (uint8_t i = 0; i < gs->player_count; i++) {
                if (i == gs->local_player_id || !gs->players[i].alive) continue;
                draw_rect(mx + gs->players[i].x * sx - 3, my + gs->players[i].y * sy - 3, 6, 6, g_suit_hi[gs->players[i].color_id % MAX_PLAYERS]);
            }
        }
        draw_rect(mx + lp->x * sx - 4, my + lp->y * sy - 4, 8, 8, C(80, 235, 255, 128));
        draw_text_shadow(mx + 12, my + 8, 2.0f, C(228, 244, 255, 128), "THE SKELD MAP");
    }

    if (gs->net_mode == NET_MODE_OFFLINE && gs->debug_menu_open) {
        float dx = 20, dy = 88, dw = 236, dh = 204;
        draw_rect(dx, dy, dw, dh, C(16, 22, 34, 128));
        draw_border(dx, dy, dw, dh, 2.0f, C(100, 200, 255, 128));
        draw_text_shadow(dx + 14, dy + 10, 2.0f, C(130, 220, 255, 128), "DEV MENU (OFFLINE)");
        const char *opts[6] = {
            gs->debug_show_bots ? "BOTS ON MAP: ON" : "BOTS ON MAP: OFF",
            gs->debug_noclip    ? "NO CLIP: ON"     : "NO CLIP: OFF",
            "CALL MEETING",
            "COMPLETE 1 TASK",
            "SWAP ROLE (IMP/CRW)",
            "CLOSE (L1/O)"
        };
        for (int i = 0; i < 6; i++) {
            float oy = dy + 38 + i * 26;
            uint64_t oc = (gs->debug_cursor == i) ? C(255, 225, 85, 128) : C(218, 228, 242, 128);
            if (gs->debug_cursor == i) draw_rect(dx + 8, oy - 3, dw - 16, 21, C(44, 62, 92, 128));
            draw_text(dx + 14, oy, 2.0f, oc, opts[i]);
        }
    }
}

static void render_task_overlay(const GameState *gs) {
    render_world(gs);
    draw_rect(136, 118, 368, 206, C(22, 30, 46, 128));
    draw_border(136, 118, 368, 206, 3.0f, C(245, 212, 58, 128));
    const char *lbl = (gs->active_task_idx >= 0) ? gs->tasks[gs->active_task_idx].label : "TASK";
    draw_text_shadow(175, 148, 2.4f, C(255, 242, 148, 128), lbl);
    draw_rect(170, 206, 300, 32, C(10, 12, 18, 128));
    draw_rect(174, 210, 292.0f * gs->task_progress, 24, C(60, 220, 95, 128));
    const char *hint = "PRESS X   O: CANCEL";
    if (gs->active_task_idx >= 0) {
        uint8_t tt = gs->tasks[gs->active_task_idx].type;
        if (tt == TASK_DOWNLOAD) hint = "WAIT SCAN...  O: CANCEL";
        else if (tt == TASK_KEYPAD) hint = "UP/RT/DN/LT OR X  O: EXIT";
        else if (tt == TASK_SWIPE) hint = "L1/R1 OR X TO SWIPE";
        else if (tt == TASK_TRASH) hint = "PRESS DOWN OR X";
    }
    draw_text(162, 264, 2.0f, C(224, 232, 244, 128), hint);
}

static void render_meeting(const GameState *gs) {
    gsKit_clear(g_gs, C(24, 30, 44, 128));
    draw_rect(50, 24, 540, 400, C(204, 216, 232, 128));
    draw_border(50, 24, 540, 400, 4.0f, C(52, 66, 86, 128));

    char hdr[48];
    snprintf(hdr, sizeof(hdr), "WHO IS THE IMPOSTOR? (%dS)", (int)ceilf(gs->meeting_timer));
    draw_text(122, 42, 2.4f, C(30, 38, 52, 128), hdr);

    for (uint8_t i = 0; i < gs->player_count; i++) {
        const Player *p = &gs->players[i];
        float ry = 84 + i * 33;
        uint64_t bg = (gs->meeting_cursor == i) ? C(255, 230, 120, 128) : C(238, 242, 248, 128);
        if (!p->alive) bg = C(145, 150, 158, 128);
        draw_rect(76, ry, 300, 27, bg);
        draw_border(76, ry, 300, 27, 1.0f, C(96, 110, 128, 128));
        /* Mini avatar icon */
        draw_rect(86, ry + 5, 16, 17, g_suit_hi[p->color_id % MAX_PLAYERS]);
        draw_rect(94, ry + 7, 8, 6, C(152, 224, 248, 128));
        draw_text(118, ry + 9, 2.0f, C(25, 30, 40, 128), p->name);
        if (!p->alive) draw_text(280, ry + 9, 2.0f, C(165, 28, 28, 128), "DEAD");
        else if (p->has_voted) draw_text(280, ry + 9, 2.0f, C(28, 132, 52, 128), "VOTED");
    }

    float sy = 84 + gs->player_count * 33 + 8;
    uint64_t sbg = (gs->meeting_cursor == gs->player_count) ? C(255, 230, 120, 128) : C(180, 194, 208, 128);
    draw_rect(76, sy, 300, 28, sbg);
    draw_text(170, sy + 9, 2.0f, C(25, 30, 40, 128), "SKIP VOTE");
    /* Compact Round Event Log on right side */
    draw_rect(390, 84, 180, 260, C(26, 34, 48, 128));
    draw_border(390, 84, 180, 260, 2.0f, C(82, 110, 148, 128));
    draw_text(406, 94, 2.0f, C(165, 222, 255, 128), "EVENT LOG");
    int ey = 122;
    for (int i = 0; i < MAX_EVENT_LOG; i++) {
        const EventLogEntry *ev = &gs->event_log[i];
        if (!ev->active) continue;
        const char *tag = (ev->type == 1) ? "KILL" : (ev->type == 2 ? "RPT" :
                          (ev->type == 3 ? "VENT" : (ev->type == 4 ? "TASK" : "SAB")));
        char line[32];
        snprintf(line, sizeof(line), "%s: %s", tag, gs->players[ev->actor % MAX_PLAYERS].name);
        draw_text(402, (float)ey, 1.8f, C(238, 242, 248, 128), line);
        draw_text(402, (float)(ey + 14), 1.6f, C(168, 184, 206, 128), game_room_name(ev->room_id));
        ey += 34;
    }
    draw_text(142, 398, 2.0f, C(40, 48, 60, 128), "UP/DOWN: SELECT   X: VOTE");
}

static void render_eject(const GameState *gs) {
    gsKit_clear(g_gs, C(6, 8, 16, 128));
    for (int i = 0; i < 24; i++) {
        draw_rect((float)((i * 79) % SCREEN_WIDTH), (float)((i * 47) % SCREEN_HEIGHT), 2, 2, C(220, 235, 255, 128));
    }
    char msg[64];
    if (gs->ejected_player < 0) {
        snprintf(msg, sizeof(msg), "NO ONE WAS EJECTED (SKIP)");
    } else {
        const Player *ep = &gs->players[gs->ejected_player];
        snprintf(msg, sizeof(msg), "%s WAS %sTHE IMPOSTOR",
                 ep->name, gs->ejected_was_imp ? "" : "NOT ");
    }
    draw_text_shadow(130, 210, 2.5f, C(245, 248, 255, 128), msg);
}

static void render_game_over(const GameState *gs) {
    int local_won = (gs->winner_role == (int8_t)gs->players[gs->local_player_id].role);
    gsKit_clear(g_gs, local_won ? C(16, 62, 112, 128) : C(96, 14, 18, 128));
    draw_text_shadow(180, 145, 4.0f, local_won ? C(120, 242, 255, 128) : C(255, 95, 95, 128),
                     local_won ? "VICTORY" : "DEFEAT");
    draw_text_shadow(165, 210, 2.5f, C(235, 240, 250, 128),
                     gs->winner_role == ROLE_CREWMATE ? "CREWMATES WIN!" : "IMPOSTORS WIN!");
    const char *rsn = (gs->win_reason == 1) ? "REASON: ALL TASKS DONE" :
                      (gs->win_reason == 2) ? "REASON: IMPOSTOR EJECTED" :
                      (gs->win_reason == 3) ? "REASON: OUTNUMBERED" :
                      (gs->win_reason == 4) ? "REASON: SABOTAGE MELTDOWN" : "";
    draw_text(162, 252, 2.0f, C(215, 224, 240, 128), rsn);
    draw_text(155, 305, 2.0f, C(200, 215, 230, 128), "START: RETRY   SELECT: MENU");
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
