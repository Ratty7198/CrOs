// CroS managed runtime for the GPLv2 DoomGeneric engine (alexkid77 P4 port).
// Engine data and the zone go to PSRAM; only bounded card I/O buffers use DMA.
// All engine state is single-owner; no longjmp crosses a C++ callback.
#define CROWDOOM_RUNTIME_IMPLEMENTATION
#include "crowdoom_alloc.h"
#include "CrowDoomEngine.h"
#include "engine/doomgeneric.h"
#include <setjmp.h>
#include <stdbool.h>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
static void *ps_alloc(size_t n){return heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
static void *dma_alloc(size_t n){return heap_caps_malloc(n,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT);}
static void release(void *p){heap_caps_free(p);}
#else
static void *ps_alloc(size_t n){return malloc(n);}
static void *dma_alloc(size_t n){return malloc(n);}
static void release(void *p){free(p);}
#endif
#define CD_CHUNK 2048
#define CD_FILES 8
typedef union Header Header;
union Header {
    max_align_t align;
    struct {Header *next,*prev;size_t size;} h;
};
static Header *head;
static struct {FILE *f;char *buf;} files[CD_FILES];
static uint8_t *stage_raw,*stage;
static const uint8_t *wad_data;
static size_t wad_size;
static const char *wad_path;
static char message[256];
static int used,active,status_code;
static jmp_buf escape;
static uint32_t started,paused_ms;
char doomEsp_savedir[128]="/sdcard/doom";
void crowdoom_alloc_r_plane(void);
void crowdoom_alloc_r_bsp(void);
void crowdoom_alloc_r_things(void);
void crowdoom_alloc_r_main(void);
void crowdoom_alloc_r_draw(void);
void crowdoom_alloc_d_loop(void);
void crowdoom_alloc_statdump(void);
void crowdoom_alloc_info(void);

static void check_stop(void){if(crowdoom_platform_stop())crowdoom_exit(0);}
void crowdoom_exit(int code){
    status_code=code ? -1 : 0;
    if(!message[0])snprintf(message,sizeof(message),"%s",code?"Engine stopped with an error.":"Game stopped. Restart CroS to start another session.");
    if(active)longjmp(escape,1);
    abort(); // never called outside an engine session
}
void crowdoom_fail(const char *detail){
    snprintf(message,sizeof(message),"%s",detail?detail:"Engine error");
    printf("[CrowDoom] Engine error: %s\n",message);
    crowdoom_exit(-1);
}
void *crowdoom_malloc(size_t n){
    check_stop();
    if(!n)n=1;
    if(n>SIZE_MAX-sizeof(Header))crowdoom_fail("Engine allocation overflow");
    Header *p=ps_alloc(sizeof(Header)+n);
    if(!p)crowdoom_fail("Engine PSRAM allocation failed");
    p->h.size=n;p->h.prev=NULL;p->h.next=head;
    if(head)head->h.prev=p;
    head=p;return p+1;
}
void *crowdoom_calloc(size_t n,size_t s){
    if(s&&n>SIZE_MAX/s)crowdoom_fail("Engine allocation overflow");
    size_t bytes=n*s;void *p=crowdoom_malloc(bytes);
    memset(p,0,bytes);return p;
}
void crowdoom_free(void *ptr){
    if(!ptr)return;
    Header *p=head;
    while(p && (void*)(p+1)!=ptr)p=p->h.next;
    if(!p)crowdoom_fail("Unexpected non-engine allocation");
    if(p->h.prev)p->h.prev->h.next=p->h.next;else head=p->h.next;
    if(p->h.next)p->h.next->h.prev=p->h.prev;
    release(p);
}
void *crowdoom_realloc(void *ptr,size_t n){
    if(!ptr)return crowdoom_malloc(n);
    if(!n){crowdoom_free(ptr);return NULL;}
    Header *p=head;while(p&&(void*)(p+1)!=ptr)p=p->h.next;
    if(!p)crowdoom_fail("Unexpected engine reallocation");
    if(p->h.size>=n)return ptr;
    void *newptr=crowdoom_malloc(n);
    memcpy(newptr,ptr,p->h.size);crowdoom_free(ptr);return newptr;
}
char *crowdoom_strdup(const char *s){size_t n=strlen(s)+1;char *p=crowdoom_malloc(n);memcpy(p,s,n);return p;}
FILE *crowdoom_fopen(const char *path,const char *mode){
    check_stop();
    unsigned i;for(i=0;i<CD_FILES&&files[i].f;++i){}
    if(i==CD_FILES)return NULL;
    // Permit user-supplied IWAD reads; only allow file writes within the
    // explicit per-IWAD save folder. Do not allow arbitrary engine paths.
    bool writing=strpbrk(mode,"wa+")!=NULL;
    size_t n=strlen(doomEsp_savedir);
    if(writing && (strncmp(path,doomEsp_savedir,n)||strstr(path,"..")))return NULL;
    FILE *f=fopen(path,mode);if(!f)return NULL;
    char *buf=dma_alloc(512);
    if(!buf||setvbuf(f,buf,_IOFBF,512)!=0){fclose(f);if(buf)release(buf);return NULL;}
    files[i].f=f;files[i].buf=buf;return f;
}
int crowdoom_fclose(FILE *f){
    if(!f)return EOF;
    for(unsigned i=0;i<CD_FILES;++i)if(files[i].f==f){
        int rc=fclose(f);
        release(files[i].buf);files[i].buf=NULL;files[i].f=NULL;return rc;
    }
    return EOF;
}
size_t crowdoom_fread(void *dst,size_t s,size_t n,FILE *f){
    if(!s||n>SIZE_MAX/s||!stage)return 0;
    size_t total=s*n,offset=0;
    while(offset<total){
        check_stop();
        size_t chunk=total-offset<CD_CHUNK?total-offset:CD_CHUNK;
        size_t got=fread(stage,1,chunk,f);
        memcpy((uint8_t*)dst+offset,stage,got);offset+=got;
        if(got<chunk)break;
    }
    return offset/s;
}
size_t crowdoom_fwrite(const void *src,size_t s,size_t n,FILE *f){
    if(!s||n>SIZE_MAX/s||!stage)return 0;
    size_t total=s*n,offset=0;
    while(offset<total){
        size_t chunk=total-offset<CD_CHUNK?total-offset:CD_CHUNK;
        memcpy(stage,(const uint8_t*)src+offset,chunk);
        size_t got=fwrite(stage,1,chunk,f);offset+=got;
        if(got<chunk)break;
    }
    return offset/s;
}
const uint8_t *crowdoom_wad_bytes(const char *path,size_t *size){
    if(size)*size=0;
    if(!wad_data||(path&&strcmp(path,wad_path)))return NULL;
    if(size)*size=wad_size;
    return wad_data;
}
void DG_Init(void){}
void DG_SetWindowTitle(const char *title){(void)title;}
void DG_DrawFrame(void){check_stop();crowdoom_platform_frame((const uint16_t*)DG_ScreenBuffer);}
void DG_SleepMs(uint32_t ms){
    check_stop();if(ms>50)ms=50;crowdoom_platform_sleep(ms);check_stop();
}
uint32_t DG_GetTicksMs(void){check_stop();return crowdoom_platform_millis()-started-paused_ms;}
int DG_GetKey(int *pressed,unsigned char *key){check_stop();return crowdoom_platform_key(pressed,key);}
int crowdoom_session_used(void){return used;}
int crowdoom_run(const char *path,const uint8_t *wad,size_t size,const char *save_dir,char *result,size_t result_size){
    if(used||!path||!wad||!size||!save_dir||strlen(save_dir)+1>=sizeof(doomEsp_savedir)){
        if(result&&result_size)snprintf(result,result_size,"Restart CroS before another native session.");
        return -1;
    }
    used=active=1;status_code=0;message[0]=0;wad_data=wad;wad_size=size;wad_path=path;
    snprintf(doomEsp_savedir,sizeof(doomEsp_savedir),"%s/",save_dir);
    started=crowdoom_platform_millis();paused_ms=0;
    if(setjmp(escape)==0){
        stage_raw=dma_alloc(CD_CHUNK+63);
        if(!stage_raw)crowdoom_fail("Internal DMA staging allocation failed");
        stage=(uint8_t*)(((uintptr_t)stage_raw+63)&~(uintptr_t)63);
        crowdoom_alloc_r_plane();crowdoom_alloc_r_bsp();crowdoom_alloc_r_things();
        crowdoom_alloc_r_main();crowdoom_alloc_r_draw();crowdoom_alloc_d_loop();
        crowdoom_alloc_statdump();crowdoom_alloc_info();
        // This P4 port writes packed RGB565 at its native 320x200 resolution.
        // CroS plays effects from the supplied IWAD; do not play music.
        static char name[]="doom",iwad[]="-iwad",gfx[]="-gfxmode",rgb[]="rgb565",mb[]="-mb",eight[]="8",
               nm[]="-nomusic",ng[]="-nogui";
        char *args[]={name,iwad,(char*)path,gfx,rgb,mb,eight,nm,ng};
        doomgeneric_Create(sizeof(args)/sizeof(args[0]),args);
        crowdoom_platform_ready();
        while(!crowdoom_platform_stop()){
            if(crowdoom_platform_paused()){
                uint32_t now=crowdoom_platform_millis();crowdoom_platform_sleep(20);
                paused_ms+=crowdoom_platform_millis()-now;continue;
            }
            doomgeneric_Tick();
            crowdoom_platform_sleep(1);
        }
        snprintf(message,sizeof(message),"Game stopped. Restart CroS to play again.");
    }
    // Do not call exit() or reboot the desktop. Close stdio and free the
    // session allocations even when the engine rejects a WAD.
    active=0;
    for(unsigned i=0;i<CD_FILES;++i)if(files[i].f)crowdoom_fclose(files[i].f);
    while(head){Header *p=head;head=p->h.next;release(p);}
    if(stage_raw)release(stage_raw);stage_raw=stage=NULL;
    wad_data=NULL;wad_path=NULL;wad_size=0;DG_ScreenBuffer=NULL;
    if(result&&result_size)snprintf(result,result_size,"%s",message);
    return status_code;
}
