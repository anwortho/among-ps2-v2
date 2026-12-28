#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <kernel.h>
#include <sifrpc.h>
#include <libpad.h>
#include "config.h"
#include "game.h"
#include "ai.h"
#include "net.h"
#include "render.h"

/* DualShock 2 pad DMA buffer */
static char padBuf[256] __attribute__((aligned(64)));

static float normalize_axis(unsigned char raw) {
    float v = ((float)raw - 128.0f) / 128.0f;
    return (v > -0.22f && v < 0.22f) ? 0.0f : v;
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    SifInitRpc(0);
    srand((unsigned int)time(NULL));

    padInit(0);
    padPortOpen(0, 0, padBuf);
    render_init();

    GameState gs;
    game_init(&gs, 5); /* Default: 1 local player + 5 smart AI bots */
    ai_init();

    struct padButtonStatus buttons;
    uint32_t prev_btn = 0;

    while (1) {
        float mx = 0.0f, my = 0.0f;
        uint32_t pressed = 0;

        if (padRead(0, 0, &buttons) != 0) {
            uint32_t paddata = 0xffffu ^ buttons.btns;
            uint32_t new_pad = paddata & ~prev_btn;
            prev_btn = paddata;

            mx = normalize_axis(buttons.ljoy_h);
            my = normalize_axis(buttons.ljoy_v);
            if (paddata & PAD_LEFT)  mx = -1.0f;
            if (paddata & PAD_RIGHT) mx =  1.0f;
            if (paddata & PAD_UP)    my = -1.0f;
            if (paddata & PAD_DOWN)  my =  1.0f;

            if (new_pad & PAD_CROSS)    pressed |= BTN_USE;
            if (new_pad & PAD_SQUARE)   pressed |= BTN_KILL;
            if (new_pad & PAD_TRIANGLE) pressed |= BTN_REPORT;
            if (new_pad & PAD_CIRCLE)   pressed |= BTN_VENT;
            if (new_pad & PAD_START)    pressed |= BTN_START;
            if (new_pad & PAD_SELECT)   pressed |= BTN_SELECT;
            if (new_pad & PAD_UP)       pressed |= BTN_UP;
            if (new_pad & PAD_DOWN)     pressed |= BTN_DOWN;
            if (new_pad & PAD_LEFT)     pressed |= BTN_LEFT;
            if (new_pad & PAD_RIGHT)    pressed |= BTN_RIGHT;
            if (new_pad & PAD_R1)       pressed |= BTN_R1;
            if (new_pad & PAD_L1)       pressed |= BTN_L1;
        }

        game_handle_input(&gs, mx, my, pressed);

        float dt = 1.0f / (float)TICK_RATE_HZ;
        if (gs.phase == PHASE_PLAYING) {
            for (uint8_t i = 0; i < gs.player_count; i++) {
                if (gs.players[i].is_bot) ai_update_bot(&gs, i, dt);
            }
        }
        game_update(&gs, dt);

        if (net_is_connected()) {
            if (gs.frame_count % NET_SEND_INTERVAL == 0) {
                net_send_pos(&gs.players[gs.local_player_id]);
            }
            net_poll(&gs);
        }

        /* NOTE: SFX-only audio events are flagged in gs.sfx_flags (NO music!) */
        gs.sfx_flags = 0;

        render_frame(&gs);
    }

    net_shutdown();
    render_shutdown();
    return 0;
}
