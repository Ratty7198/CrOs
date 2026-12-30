#pragma once
#include <stdint.h>
// GUI-side fullscreen scaler. Source is a stable 320x200 RGB565 mailbox
// frame; destination is the display port's inactive 1024x600 RGB565 buffer.
bool crowdoom_direct_begin();
void crowdoom_direct_end();
// Returns true for PPA, false for completed software fallback.
bool crowdoom_direct_render(const uint16_t *source, uint16_t *panel);
void crowdoom_direct_commit(uint16_t *panel);
