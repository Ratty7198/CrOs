#pragma once
#include <stdint.h>
#include <stddef.h>
// Output is 640x400 (2x) or 960x600 (3x) RGB565. Game worker only.
bool crowdoom_scale_begin();
bool crowdoom_scale_frame(const uint16_t *src,uint16_t *dst,unsigned scale=2);
void crowdoom_scale_end();
