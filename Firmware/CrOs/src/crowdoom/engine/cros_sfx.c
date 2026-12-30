// CroS GPL native DoomGeneric SFX adapter. No embedded samples or music.
// Reads validated DMX PCM directly from the user's PSRAM-backed IWAD.
#pragma GCC optimize("O2")
#include "../crowdoom_alloc.h"
#include "../CrowDoomAudioBridge.h"
#include "doomtype.h"
#include "i_sound.h"
#include "w_wad.h"

static boolean prefixed;
static snddevice_t devices[]={SNDDEVICE_SB,SNDDEVICE_PAS,SNDDEVICE_GUS,
    SNDDEVICE_WAVEBLASTER,SNDDEVICE_SOUNDCANVAS,SNDDEVICE_AWE32};
static boolean init_sfx(boolean prefix){
    prefixed=prefix;
    return crowdoom_audio_begin()?true:false;
}
static void close_sfx(void){crowdoom_audio_clear();}
static int find_sfx(sfxinfo_t *sfx){
    if(!sfx)return -1;
    if(sfx->link)sfx=sfx->link;
    char name[12];
    snprintf(name,sizeof(name),"%s%.*s",prefixed?"DS":"",prefixed?6:8,sfx->name);
    return W_CheckNumForName(name);
}
static void update_sfx(void){}
static void volume_sfx(int channel,int vol,int sep){(void)sep;crowdoom_audio_volume(channel,vol);}
static uint32_t u32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int start_sfx(sfxinfo_t *sfx,int channel,int vol,int sep){
    (void)sep;
    if(!sfx||sfx->lumpnum<0|| (unsigned)sfx->lumpnum>=numlumps)return -1;
    const lumpinfo_t *l=&lumpinfo[sfx->lumpnum];
    size_t length=0;
    const uint8_t *wad=crowdoom_wad_bytes(NULL,&length);
    // Bounds and format checked before lending a pointer to the shared mixer.
    if(!wad||l->position<0||l->size<8||
       (size_t)l->position>length||(size_t)l->size>length-(size_t)l->position)return -1;
    const uint8_t *p=wad+l->position;
    if(p[0]!=3||p[1]!=0)return -1;
    uint32_t rate=(uint32_t)p[2]|((uint32_t)p[3]<<8),count=u32(p+4);
    if(rate<4000||rate>48000||!count||count>(uint32_t)l->size-8)return -1;
    p+=8;
    // DMX digital effects commonly include sixteen padding samples at either end.
    if(count>32){p+=16;count-=32;}
    return crowdoom_audio_play(channel,p,count,rate,vol)?channel:-1;
}
static void stop_sfx(int channel){crowdoom_audio_stop(channel);}
static boolean playing_sfx(int channel){return crowdoom_audio_playing(channel)?true:false;}
static void cache_sfx(sfxinfo_t *list,int count){(void)list;(void)count;}
sound_module_t crowdoom_sound_module={
    devices,sizeof(devices)/sizeof(devices[0]),init_sfx,close_sfx,find_sfx,
    update_sfx,volume_sfx,start_sfx,stop_sfx,playing_sfx,cache_sfx
};
