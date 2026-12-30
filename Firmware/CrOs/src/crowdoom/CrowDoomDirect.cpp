#include "CrowDoomDirect.h"
#include <cstring>
#include <cstdio>
#ifdef ARDUINO_ARCH_ESP32
#include <sdkconfig.h>
#endif
#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32P4) && __has_include("driver/ppa.h") && !defined(CROWDOOM_DISABLE_PPA)
#define CROWDOOM_DIRECT_PPA 1
#include <driver/ppa.h>
#include <esp_cache.h>
#else
#define CROWDOOM_DIRECT_PPA 0
#endif
static constexpr unsigned W=1024,H=600,SW=320,SH=200,SCALE=3,LEFT=32;
static constexpr size_t PANEL_BYTES=W*H*2,SOURCE_BYTES=SW*SH*2;
#if CROWDOOM_DIRECT_PPA
static ppa_client_handle_t client=nullptr;
#endif
bool crowdoom_direct_begin(){
#if CROWDOOM_DIRECT_PPA
    if(client)return true;
    ppa_client_config_t cfg{};cfg.oper_type=PPA_OPERATION_SRM;
    if(ppa_register_client(&cfg,&client)==ESP_OK)return true;
    client=nullptr;
#elif defined(CROWDOOM_TEST_DIRECT)
    return true;
#endif
    return false;
}
void crowdoom_direct_end(){
#if CROWDOOM_DIRECT_PPA
    if(client){ppa_unregister_client(client);client=nullptr;}
#endif
}
bool crowdoom_direct_render(const uint16_t *source,uint16_t *panel){
#if CROWDOOM_DIRECT_PPA
    if(client){
        ppa_srm_oper_config_t op{};
        op.in.buffer=source;op.in.pic_w=SW;op.in.pic_h=SH;op.in.block_w=SW;op.in.block_h=SH;
        op.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
        op.out.buffer=panel;op.out.buffer_size=PANEL_BYTES;op.out.pic_w=W;op.out.pic_h=H;
        op.out.block_offset_x=LEFT;op.out.block_offset_y=0;op.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
        op.rotation_angle=PPA_SRM_ROTATION_ANGLE_0;op.scale_x=SCALE;op.scale_y=SCALE;op.mode=PPA_TRANS_MODE_BLOCKING;
        // The renderer just wrote HUD pixels to this inactive LCD buffer.
        // Clean those dirty cache lines before DMA writes and invalidate after.
        if(esp_cache_msync(const_cast<uint16_t*>(source),SOURCE_BYTES,ESP_CACHE_MSYNC_FLAG_DIR_C2M)==ESP_OK &&
           esp_cache_msync(panel,PANEL_BYTES,ESP_CACHE_MSYNC_FLAG_DIR_C2M)==ESP_OK &&
           ppa_do_scale_rotate_mirror(client,&op)==ESP_OK &&
           esp_cache_msync(panel,PANEL_BYTES,ESP_CACHE_MSYNC_FLAG_DIR_M2C)==ESP_OK)return true;
        printf("[CrowDoom] Direct PPA unavailable during frame; using direct software fallback.\n");
        crowdoom_direct_end();
    }
#endif
    // Fallback writes into exactly the same inactive LCD buffer, keeping both
    // side margins untouched. A single small stack row avoids PSRAM readback.
    alignas(4) uint16_t row[SW*SCALE];
    for(unsigned y=0;y<SH;++y){
        const uint16_t *s=source+y*SW;
        for(unsigned x=0;x<SW;++x){row[x*3]=row[x*3+1]=row[x*3+2]=s[x];}
        auto*d=panel+y*3*W+LEFT;
        for(unsigned i=0;i<3;++i)memcpy(d+i*W,row,sizeof(row));
    }
    return false;
}
void crowdoom_direct_commit(uint16_t *panel){
#if CROWDOOM_DIRECT_PPA
    // Commit restored physical HUD/cursor pixels before the port swaps scanout.
    esp_cache_msync(panel,PANEL_BYTES,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
#else
    (void)panel;
#endif
}
