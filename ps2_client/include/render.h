#ifndef RENDER_H
#define RENDER_H

#include "game.h"

int render_init(void);
void render_frame(const GameState *gs);
void render_shutdown(void);

#endif
