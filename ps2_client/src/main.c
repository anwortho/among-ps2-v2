#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libpad.h>
#include "config.h"
#include "game.h"
#include "ai.h"
#include "net.h"
#include "render.h"

static char padBuf[256] __attribute__((aligned(64)));

static float normalize_axis(unsigned char raw) {
    float v = ((float)raw - 128.0f) / 128.0f;
    return (v > -0.30f && v < 0.30f) ? 0.0f : v;
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    SifInitRpc(0);

    render_init();

    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);

    padInit(0);
    int pad_open = padPortOpen(0, 0, padBuf);
    srand((unsigned int)time(NULL));

    GameState gs;
    game_init(&gs, 5);
    ai_init();

    struct padButtonStatus buttons;
    uint32_t prev_btn = 0;

    while (1) {
        float mx = 0.0f, my = 0.0f;
        uint32_t pressed = 0;

        if (pad_open) {
            int state = padGetState(0, 0);
            if (state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) {
                if (padRead(0, 0, &buttons) != 0) {
                    uint32_t paddata = 0xffffu ^ buttons.btns;
                    uint32_t new_pad = paddata & ~prev_btn;
                    prev_btn = paddata;

                    /* Only read analog stick when pad is actually in DualShock analog mode (0x73/0x79)
                       and ignore raw 0x00 uninitialized values that cause auto-drift! */
                    if (gs.frame_count > 15 && (buttons.mode == 0x73 || buttons.mode == 0x79) &&
                        !(buttons.ljoy_h == 0 && buttons.ljoy_v == 0)) {
                        mx = normalize_axis(buttons.ljoy_h);
                        my = normalize_axis(buttons.ljoy_v);
                    }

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
            }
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

        gs.sfx_flags = 0;
        render_frame(&gs);
    }

    net_shutdown();
    render_shutdown();
    return 0;
}
