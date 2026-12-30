#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Borrowed sample data from the user's loaded IWAD. Sound effects only.
// CroS's audio task owns the existing I2S channel.
int crowdoom_audio_begin(void);
void crowdoom_audio_clear(void);
int crowdoom_audio_play(int channel,const uint8_t *data,uint32_t count,uint32_t rate,int volume);
void crowdoom_audio_stop(int channel);
void crowdoom_audio_volume(int channel,int volume);
int crowdoom_audio_playing(int channel);
#ifdef __cplusplus
}
#endif
