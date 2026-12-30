// Adapted PPA approach from alexkid77/ESP32P4DOOM. The PPA writes only to
// our private back buffer, NEVER a live LVGL or display-driver framebuffer.
#include "CrowDoomScale.h"
#include <cstring>
#include <cstdio>
#ifdef ARDUINO_ARCH_ESP32
#include <sdkconfig.h>
#endif
#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32P4) && __has_include("driver/ppa.h") && !defined(CROWDOOM_DISABLE_PPA)
#define CROWDOOM_HAS_PPA 1
#include <driver/ppa.h>
#include <esp_heap_caps.h>
#include <esp_cache.h>
#else
#define CROWDOOM_HAS_PPA 0
#endif
static constexpr size_t NATIVE_BYTES=320*200*2;
#if CROWDOOM_HAS_PPA
static uint16_t *input=nullptr;
static ppa_client_handle_t client=nullptr;
#endif
bool crowdoom_scale_begin(){
#if CROWDOOM_HAS_PPA
    input=(uint16_t*)heap_caps_aligned_alloc(128,NATIVE_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(input){
        ppa_client_config_t cfg{};cfg.oper_type=PPA_OPERATION_SRM;
        if(ppa_register_client(&cfg,&client)==ESP_OK){
            printf("[CrowDoom] PPA scaler ready\n");return true;
        }
        heap_caps_free(input);input=nullptr;client=nullptr;
    }
#endif
    printf("[CrowDoom] Software RGB565 scaler\n");return false;
}
void crowdoom_scale_end(){
#if CROWDOOM_HAS_PPA
    if(client){ppa_unregister_client(client);client=nullptr;}
    if(input){heap_caps_free(input);input=nullptr;}
#endif
}
bool crowdoom_scale_frame(const uint16_t *src,uint16_t *dst,unsigned scale){
    if(!src||!dst||(scale!=2&&scale!=3))return false;
    const unsigned width=320*scale,height=200*scale;
#if CROWDOOM_HAS_PPA
    if(client&&input){
        memcpy(input,src,NATIVE_BYTES);
        ppa_srm_oper_config_t op{};
        op.in.buffer=input;op.in.pic_w=320;op.in.pic_h=200;op.in.block_w=320;op.in.block_h=200;op.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
        op.out.buffer=dst;op.out.buffer_size=width*height*2;op.out.pic_w=width;op.out.pic_h=height;op.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
        op.rotation_angle=PPA_SRM_ROTATION_ANGLE_0;op.scale_x=(float)scale;op.scale_y=(float)scale;op.mode=PPA_TRANS_MODE_BLOCKING;
        if(esp_cache_msync(input,NATIVE_BYTES,ESP_CACHE_MSYNC_FLAG_DIR_C2M)==ESP_OK &&
           ppa_do_scale_rotate_mirror(client,&op)==ESP_OK &&
           esp_cache_msync(dst,width*height*2,ESP_CACHE_MSYNC_FLAG_DIR_M2C)==ESP_OK)return true;
        printf("[CrowDoom] PPA failed; using software scale\n");
        crowdoom_scale_end();
    }
#endif
    for(unsigned y=0;y<200;++y){
        uint16_t *d=dst+y*scale*width;const uint16_t *s=src+y*320;
        if(scale==2){for(unsigned x=0;x<320;++x)d[x*2]=d[x*2+1]=s[x];}
        else {for(unsigned x=0;x<320;++x)d[x*3]=d[x*3+1]=d[x*3+2]=s[x];}
        for(unsigned line=1;line<scale;++line)memcpy(d+line*width,d,width*2);
    }
    return true;
}
