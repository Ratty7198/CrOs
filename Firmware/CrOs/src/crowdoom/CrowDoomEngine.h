#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// One managed native engine session per reboot. The WAD remains borrowed.
// Return 0 on orderly exit/cancel, -1 on engine error.
int crowdoom_run(const char *path,const uint8_t *wad,size_t size,const char *save_dir,char *result,size_t result_size);
int crowdoom_session_used(void);
// Platform callbacks run on the engine task. No LVGL calls from callbacks.
void crowdoom_platform_frame(const uint16_t *rgb565);
uint32_t crowdoom_platform_millis(void);
void crowdoom_platform_sleep(uint32_t ms);
int crowdoom_platform_key(int *pressed,unsigned char *key);
int crowdoom_platform_stop(void);
int crowdoom_platform_paused(void);
void crowdoom_platform_ready(void);
#ifdef __cplusplus
}
#endif
