#pragma once
// Native P4 DoomGeneric frontend; reuses CroS's LVGL, storage lease, BLE HID.
// The actual GPL engine is in src/crowdoom, not the old ESP-DOOM library.
#include <esp_heap_caps.h>
#include <atomic>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include "src/crowdoom/CrowDoomEngine.h"
#include "src/crowdoom/CrowDoomScale.h"
#include "src/crowdoom/CrowDoomDirect.h"

namespace crowNativeDoom {
// DoomGeneric key codes (kept local to avoid Arduino/library macros).
enum : unsigned {DKEY_RIGHTARROW=0xae, DKEY_LEFTARROW=0xac, DKEY_UPARROW=0xad, DKEY_DOWNARROW=0xaf, DKEY_USE=0xa2, DKEY_FIRE=0xa3, DKEY_ESCAPE=0x1b, DKEY_ENTER=0xd, DKEY_TAB=0x9, DKEY_F1=0xbb, DKEY_F11=0xd7, DKEY_F12=0xd8, DKEY_BACKSPACE=0x7f, DKEY_RSHIFT=0xb6, DKEY_RALT=0xb8};
static constexpr unsigned PS_CAP=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
static constexpr unsigned DMA_CAP=MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
// 16 KiB game task stack; leave 32 KiB DMA reserve for storage/network.
static constexpr unsigned FW=640,FH=400,STACK=16384,CHUNK=2048;
static constexpr unsigned FULL_W=960,FULL_H=600;
static constexpr size_t FRAME_BYTES=FW*FH*2,FULL_BYTES=FULL_W*FULL_H*2,MAX_WAD=16*1024*1024,DMA_RESERVE=32*1024;
static constexpr const char* choices[]={"doom1.wad","doom.wad","doom2.wad"};
enum class Phase:uint8_t{Idle,Loading,Running,Done};
static std::atomic<Phase> phase{Phase::Idle};
static std::atomic<bool> stopRequested{false},paused{false};
static std::atomic<unsigned> frames{0};
static std::atomic<uint32_t> keyboard[8]{},touch[8]{},pending[8]{};
static uint32_t delivered[8]={};
static bool closing=false;
static unsigned choice=0;
static char selectedWad[storage::PATH]{}; // exact Files association, empty = normal chooser
static char result[256]={};
// All frame pixel memory is in PSRAM. The worker never writes the displayed
// or retired frame. A third buffer lets the worker and GUI overlap safely.
static uint8_t *frontRaw=nullptr,*backRaw=nullptr,*spareRaw=nullptr;
static uint16_t *front=nullptr,*back=nullptr,*spare=nullptr;
static uint16_t *readyFrame=nullptr,*retiredFrame=nullptr;
static uint16_t *slots[3]={};
static SemaphoreHandle_t frameLock=nullptr;
static lv_image_dsc_t windowFrames[3]{},fullFrames[3]{};
static unsigned renderScale=2,scaleEpoch=0; // protected by frameLock
static bool directMode=false; // protected by frameLock, producer copies native pixels
// The remaining direct-display state is exclusively owned by the LVGL task.
static bool directDisplay=false,directFrameReady=false,directPpaFailed=false;
static constexpr size_t NATIVE_FRAME_BYTES=320*200*2,HUD_PIXELS=65536;
static uint16_t *hudScratch=nullptr;
static lv_obj_t *fullExit=nullptr,*fastCursor=nullptr;
static const lv_image_dsc_t *fastCursorArt=nullptr;
static uint32_t panelScaleUs=0,panelFrames=0,fpsPanelUs=0,fpsPanelFrames=0;
static void registerFastCursor(lv_obj_t *obj,const lv_image_dsc_t *art){
  fastCursor=obj;fastCursorArt=art;
}
// Refresh completion is delivered on the LVGL thread, not the game worker.
static bool refreshEvents=false,refreshPending=false,refreshFinished=false;
static unsigned shownFrames=0; // GUI thread only
static std::atomic<uint32_t> totalScaleUs{0};
static uint32_t fpsScaleUs=0;
static unsigned fpsShown=0;
static const lv_image_dsc_t *frameDescriptor(uint16_t *pixels,unsigned scale){
  for(unsigned i=0;i<3;i++)if(slots[i]==pixels)return scale==3?&fullFrames[i]:&windowFrames[i];
  return nullptr;
}
static void refreshReady(lv_event_t*){
  if(refreshPending){refreshPending=false;refreshFinished=true;++shownFrames;}
}
static bool fullCapable=false,fullWanted=false,fullscreenHeld=false,showTouch=true,audioClaimed=false;
static lv_obj_t *fullLayer=nullptr,*fullImage=nullptr,*fullButton=nullptr,*touchToggle=nullptr;
static lv_obj_t *fullPads[10]={};
static void switchFullscreen();
static void destroyFullscreen();
static void toggleFullscreen(){
  if( phase.load()==Phase::Running && fullCapable)fullWanted=!fullWanted;
}
static lv_obj_t *win=nullptr,*status=nullptr,*image=nullptr,*wadBtn=nullptr,*startBtn=nullptr,*placeholder=nullptr;
static lv_obj_t *controls[10]={};
static Phase previous=Phase::Idle;
static uint32_t fpsAt=0,lastDraw=0;
static unsigned fpsFrames=0;
static void report(const char*s){snprintf(result,sizeof(result),"%s",s);}
static void statusText(const char*s){if(status)lv_label_set_text(status,s);}
static void memoryLog(const char*s){
  Serial.printf("[CrowDoom] %s: internal free=%u largest=%u DMA free=%u largest=%u PSRAM=%u\n",s,
     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
     (unsigned)heap_caps_get_free_size(DMA_CAP),(unsigned)heap_caps_get_largest_free_block(DMA_CAP),(unsigned)ESP.getFreePsram());
}
static bool taskRoom(){return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>=STACK+1024 &&
   heap_caps_get_free_size(DMA_CAP)>=STACK+DMA_RESERVE+4096&&heap_caps_get_largest_free_block(DMA_CAP)>=CHUNK+128;}
static bool ioRoom(){
  return heap_caps_get_free_size(DMA_CAP)>=DMA_RESERVE+CHUNK+128 &&
         heap_caps_get_largest_free_block(DMA_CAP)>=CHUNK+128;
}
static void stackLog(const char* stage){
#if defined(INCLUDE_uxTaskGetStackHighWaterMark) && INCLUDE_uxTaskGetStackHighWaterMark
  Serial.printf("[CrowDoom] %s | worker stack high-water: %u\n",stage,
                (unsigned)uxTaskGetStackHighWaterMark(nullptr));
#else
  (void)stage;
#endif
}
static void releaseInput(){for(unsigned i=0;i<8;i++){keyboard[i].store(0);touch[i].store(0);pending[i].store(0);}}
static void keyboardClear(){for(auto &v:keyboard)v.store(0);fullscreenHeld=false;}
static void setKey(uint32_t *keys,unsigned code){if(code&&code<256)keys[code/32]|=uint32_t(1)<<(code%32);}
static bool keyboardReport(const uint8_t*keys,uint8_t mods){
  if(!win||g_active_window!=win||phase.load()!=Phase::Running||stopRequested.load()){keyboardClear();return false;}
  uint32_t bits[8]{};
  if(mods&0x11)setKey(bits,DKEY_FIRE);
  if(mods&0x22)setKey(bits,DKEY_RSHIFT);
  if(mods&0x44)setKey(bits,DKEY_RALT);
  bool f11=false;
  for(unsigned i=0;i<16;i++){
    unsigned k=keys[i],code=0;
    if(k==68){f11=true;continue;} // F11 toggles the CroS fullscreen overlay
    switch(k){
      case 82:case 26:code=DKEY_UPARROW;break;
      case 81:case 22:code=DKEY_DOWNARROW;break;
      case 80:case 4:code=DKEY_LEFTARROW;break;
      case 79:case 7:code=DKEY_RIGHTARROW;break;
      case 9:code=DKEY_FIRE;break;
      case 44:case 8:code=DKEY_USE;break;
      case 40:case 88:code=DKEY_ENTER;break;
      case 41:code=DKEY_ESCAPE;break;
      case 42:code=DKEY_BACKSPACE;break;
      case 43:code=DKEY_TAB;break;
      default:
        if(k>=4&&k<=29)code='a'+k-4;
        else if(k>=30&&k<=38)code='1'+k-30;
        else if(k==39)code='0';
        else if(k>=58&&k<=69)code=DKEY_F1+k-58; // overridden below for F11/F12
        if(k==69)code=DKEY_F12;
        break;
    }
    setKey(bits,code);
  }
  if(f11&&!fullscreenHeld)toggleFullscreen();fullscreenHeld=f11;
  for(unsigned i=0;i<8;i++){
    uint32_t old=keyboard[i].exchange(bits[i]);pending[i].fetch_or(bits[i]&~old);
  }
  return true;
}
static int getKey(int*pressed,unsigned char*code){
  for(unsigned i=0;i<8;i++){
    pending[i].fetch_and(~delivered[i]); // a held key must still be releasable
    uint32_t wanted=keyboard[i].load()|touch[i].load()|pending[i].load();
    uint32_t changes=wanted^delivered[i];
    if(!changes)continue;
    unsigned pos=__builtin_ctz(changes);uint32_t mask=uint32_t(1)<<pos;
    *code=(unsigned char)(i*32+pos);*pressed=(wanted&mask)?1:0;
    if(*pressed){delivered[i]|=mask;pending[i].fetch_and(~mask);}else delivered[i]&=~mask;
    return 1;
  }
  return 0;
}
static uint32_t read32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static bool validWad(const uint8_t*p,size_t len){
  if(!p||len<12||len>MAX_WAD||memcmp(p,"IWAD",4))return false;
  uint32_t count=read32(p+4),offset=read32(p+8);
  if(!count||count>30000||offset<12||(uint64_t)offset+16ull*count>len)return false;
  bool pal=false,map=false,pnames=false;
  for(uint32_t i=0;i<count;i++){
    const uint8_t *e=p+offset+16*i;uint32_t start=read32(e),size=read32(e+4);
    if(size&&(uint64_t)start+size>len)return false;
    if(size>=768&&!memcmp(e+8,"PLAYPAL",7))pal=true;
    if(!memcmp(e+8,"E1M1",4)||!memcmp(e+8,"MAP01",5))map=true;
    if(size>=4&&!memcmp(e+8,"PNAMES",6))pnames=true;
  }
  return pal&&map&&pnames;
}
static bool makeDir(const char*p){struct stat st{};if(!stat(p,&st))return S_ISDIR(st.st_mode);return mkdir(p,0775)==0;}
static bool savePath(char *save,size_t n){
  char root[storage::PATH+16],dir[storage::PATH+16];
  if(!storage::fullPath(root,sizeof(root),"/doom")||!makeDir(root))return false;
  if(!storage::fullPath(dir,sizeof(dir),"/doom/native")||!makeDir(dir))return false;
  int k=snprintf(save,n,"%s/%s",dir,choices[choice]);
  return k>0&&(size_t)k<n&&makeDir(save);
}
static uint8_t* loadWad(char *file,size_t cap,size_t &len){
  char rel[64];struct stat st{};
  if(selectedWad[0]){
    if(!storage::fullPath(file,cap,selectedWad)||stat(file,&st)||!S_ISREG(st.st_mode)){
      report("Selected WAD not found. Open it again in Files.");return nullptr;
    }
  }else{
    snprintf(rel,sizeof(rel),"/doom/%s",choices[choice]);
    if(!storage::fullPath(file,cap,rel)||stat(file,&st)||!S_ISREG(st.st_mode)){
      snprintf(rel,sizeof(rel),"/%s",choices[choice]);
      if(!storage::fullPath(file,cap,rel)||stat(file,&st)||!S_ISREG(st.st_mode)){
        report("WAD not found: copy your IWAD to /doom or SD root.");return nullptr;
      }
    }
  }
  if(st.st_size<12||(uint64_t)st.st_size>MAX_WAD){report("Use an original uncompressed IWAD under 16 MiB.");return nullptr;}
  len=(size_t)st.st_size;
  if(ESP.getFreePsram()<len+10*1024*1024||heap_caps_get_largest_free_block(PS_CAP)<len){
    report("Not enough PSRAM for the WAD and 8 MiB engine zone.");return nullptr;
  }
  auto *data=(uint8_t*)heap_caps_malloc(len,PS_CAP);
  auto *raw=(uint8_t*)heap_caps_malloc(CHUNK+63,DMA_CAP);
  int fd=-1;bool ok=false;
  if(data&&raw){
    auto *buf=(uint8_t*)(((uintptr_t)raw+63)&~(uintptr_t)63);
    fd=::open(file,O_RDONLY);
    if(fd>=0){
      size_t pos=0;
      while(pos<len&&!stopRequested.load()){
        size_t ask=len-pos<CHUNK?len-pos:CHUNK;
        ssize_t got=read(fd,buf,ask);
        if(got<0&&errno==EINTR)continue;
        if(got<=0)break;
        memcpy(data+pos,buf,(size_t)got);pos+=(size_t)got;
        if((pos&0x7fff)==0)vTaskDelay(1);
      }
      ok=pos==len&&!stopRequested.load();
    }
  }
  if(fd>=0)::close(fd);
  if(raw)heap_caps_free(raw);
  if(!ok){if(data)heap_caps_free(data);report(stopRequested.load()?"Cancelled.":"SD read or DMA allocation failed. See Serial Monitor.");memoryLog("WAD read failed");return nullptr;}
  if(!validWad(data,len)){heap_caps_free(data);report("Invalid or incompatible IWAD. Use your original game file.");return nullptr;}
  return data;
}
static void present(const uint16_t *src){
  if(!src||!frameLock||stopRequested.load()||paused.load()||xSemaphoreTake(frameLock,0)!=pdTRUE)return;
  uint32_t now=millis(); // Limit LVGL traffic, not game logic.
  if(lastDraw&&now-lastDraw<30){xSemaphoreGive(frameLock);return;}
  // Pick a free buffer. If GUI is behind, replace the unpublished frame
  // instead of queuing stale pictures. Never write front or retiredFrame.
  uint16_t *target=nullptr;
  for(auto *slot:slots)if(slot&&slot!=front&&slot!=retiredFrame&&slot!=readyFrame){target=slot;break;}
  if(!target&&readyFrame){target=readyFrame;readyFrame=nullptr;}
  if(!target){xSemaphoreGive(frameLock);return;}
  back=target;
  const unsigned scale=renderScale,epoch=scaleEpoch;
  const bool direct=directMode;
  // The single game worker owns target until it finishes copying/scaling.
  xSemaphoreGive(frameLock);
  const uint32_t started=micros();
  bool ok=true;
  if(direct)memcpy(target,src,NATIVE_FRAME_BYTES);
  else ok=crowdoom_scale_frame(src,target,scale);
  const uint32_t elapsed=micros()-started;
  if(xSemaphoreTake(frameLock,portMAX_DELAY)!=pdTRUE)return;
  if(ok&&scaleEpoch==epoch&&!stopRequested.load()){
    readyFrame=target;lastDraw=now;totalScaleUs.fetch_add(elapsed);frames.fetch_add(1);
  }
  xSemaphoreGive(frameLock);
}
static void worker(void*){
  char path[storage::PATH+16],save[128];
  size_t size=0;uint8_t *wad=nullptr;
  report("Cancelled.");memoryLog("Game worker started");
  if(!stopRequested.load()&&ioRoom()){
    wad=loadWad(path,sizeof(path),size);
    if(wad&&!stopRequested.load()){
      if(!savePath(save,sizeof(save)))report("Cannot create /doom/native save folder.");
      else {
        Serial.printf("[CrowDoom] Loaded %u bytes into PSRAM; %s\n",(unsigned)size,path);
        bool accelerated=crowdoom_scale_begin();
        // PPA is optional: if it consumes too much internal RAM, give it back
        // before entering the game. The scaler automatically uses software.
        if(accelerated&&!ioRoom()){
          Serial.println("[CrowDoom] PPA released to preserve DMA reserve; using software scale.");
          crowdoom_scale_end();accelerated=false;
        }
        Serial.printf("[CrowDoom] Active scaler: %s\n",accelerated&&ioRoom()?"PPA hardware":"software RGB565");
        if(!ioRoom()){
          memoryLog("Low DMA RAM after scaler setup");
          report("Low DMA RAM after scaler setup. See Serial Monitor.");
        }else{
          memoryLog("Before native engine");
          crowdoom_run(path,wad,size,save,result,sizeof(result));
          stackLog("Native engine returned");
        }
        crowdoom_scale_end();
      }
    }
  }else if(!stopRequested.load())report("Insufficient internal DMA headroom; see Serial Monitor.");
  if(audioClaimed)crowDoomAudio::release(); // before freeing borrowed IWAD sample data
  if(wad)heap_caps_free(wad);
  memoryLog("Game resources released");
  phase.store(Phase::Done);vTaskDelete(nullptr);
}
static void clearFrames(){
  destroyFullscreen();
  if(image){lv_obj_del(image);image=nullptr;}
  for(unsigned i=0;i<3;i++)if(slots[i]){
    lv_image_cache_drop(&windowFrames[i]);if(fullCapable)lv_image_cache_drop(&fullFrames[i]);
  }
  if(frontRaw)heap_caps_free(frontRaw);if(backRaw)heap_caps_free(backRaw);if(spareRaw)heap_caps_free(spareRaw);
  frontRaw=backRaw=spareRaw=nullptr;front=back=spare=readyFrame=retiredFrame=nullptr;
  for(unsigned i=0;i<3;i++){slots[i]=nullptr;windowFrames[i]={};fullFrames[i]={};}
  if(frameLock){vSemaphoreDelete(frameLock);frameLock=nullptr;}
  refreshPending=refreshFinished=false;shownFrames=0;totalScaleUs.store(0);scaleEpoch=0;directMode=false;
  panelScaleUs=panelFrames=fpsPanelUs=fpsPanelFrames=0;
  renderScale=2;fullCapable=fullWanted=fullscreenHeld=false;audioClaimed=false;frames.store(0);
}
static void updateButtons(){
  Phase p=phase.load();bool idle=p==Phase::Idle,playing=p==Phase::Running&&!stopRequested.load();
  if(wadBtn){netDisable(wadBtn,!idle);lv_label_set_text(lv_obj_get_child(wadBtn,0),choices[choice]);}
  if(startBtn){
    netDisable(startBtn,p==Phase::Done||stopRequested.load()||(idle&&crowdoom_session_used()));
    lv_label_set_text(lv_obj_get_child(startBtn,0),idle?crowdoom_session_used()?"Restart to play":"Start game":p==Phase::Loading?"Cancel":"Stop game");
  }
  if(fullButton)netDisable(fullButton,!playing||!fullCapable);
  for(auto *b:controls)if(b)netDisable(b,!playing);
}
static void requestStop(){stopRequested.store(true);releaseInput();statusText("Stopping safely...");updateButtons();}
static void launch(lv_event_t*){
  if(phase.load()!=Phase::Idle){requestStop();return;}
  if(crowdoom_session_used()){statusText("Restart CroS for a new native session.");return;}
  if(!storage::ui.mounted||storage::blocked()){statusText("Mount SD and stop other SD-using apps first.");return;}
  if(crowSound::radioActive.load()||crowSound::doomActive.load()){statusText("Stop Radio or wait for audio to finish.");return;}
  memoryLog("Before launch");
  Serial.printf("[CrowDoom] Launch requires %u DMA bytes, %u contiguous internal bytes; stack=%u\n",
                (unsigned)(STACK+DMA_RESERVE+4096),(unsigned)(STACK+1024),(unsigned)STACK);
  if(!taskRoom()){statusText("Insufficient DMA RAM. Check Serial Monitor.");return;}
  // Reserve 3x-capable PSRAM framebuffers; if unavailable, retain 2x windowed mode.
  fullCapable=true;fullWanted=false;renderScale=2;
  frontRaw=(uint8_t*)heap_caps_malloc(FULL_BYTES+127,PS_CAP);
  backRaw=(uint8_t*)heap_caps_malloc(FULL_BYTES+127,PS_CAP);
  if(!frontRaw||!backRaw){
    if(frontRaw)heap_caps_free(frontRaw);if(backRaw)heap_caps_free(backRaw);
    fullCapable=false;
    frontRaw=(uint8_t*)heap_caps_malloc(FRAME_BYTES+127,PS_CAP);
    backRaw=(uint8_t*)heap_caps_malloc(FRAME_BYTES+127,PS_CAP);
  }
  frameLock=xSemaphoreCreateMutex();
  if(!frontRaw||!backRaw||!frameLock){clearFrames();statusText("Cannot allocate PSRAM frame buffers.");return;}
  front=(uint16_t*)(((uintptr_t)frontRaw+127)&~(uintptr_t)127);
  back=(uint16_t*)(((uintptr_t)backRaw+127)&~(uintptr_t)127);
  const size_t capacity=fullCapable?FULL_BYTES:FRAME_BYTES;
  // Optional 1.10 MiB PSRAM only; if unavailable, zero-copy double buffering
  // remains usable and skips frames while the previous image is retiring.
  spareRaw=(uint8_t*)heap_caps_malloc(capacity+127,PS_CAP);
  if(spareRaw)spare=(uint16_t*)(((uintptr_t)spareRaw+127)&~(uintptr_t)127);
  slots[0]=front;slots[1]=back;slots[2]=spare;
  memset(front,0,capacity);
  for(unsigned i=0;i<3;i++)if(slots[i]){
    windowFrames[i]=retro_art::imageDescriptor((const uint8_t*)slots[i],FW,FH,FW*2,LV_COLOR_FORMAT_RGB565,FRAME_BYTES);
    if(fullCapable)fullFrames[i]=retro_art::imageDescriptor((const uint8_t*)slots[i],FULL_W,FULL_H,FULL_W*2,LV_COLOR_FORMAT_RGB565,FULL_BYTES);
  }
  Serial.printf("[CrowDoom] Zero-copy %s buffering | refresh tracking %s\n",spare?"triple":"double",refreshEvents?"on":"unavailable");
  image=retro::image(win,frameDescriptor(front,2));lv_obj_set_pos(image,180,74);
  lv_obj_add_flag(placeholder,LV_OBJ_FLAG_HIDDEN);
  stopRequested.store(false);paused.store(false);closing=false;releaseInput();memset(delivered,0,sizeof(delivered));
  storage::appLease.store(true);audioClaimed=crowDoomAudio::claim();phase.store(Phase::Loading);previous=Phase::Loading;lastDraw=0;
  if(xTaskCreatePinnedToCore(worker,"crowdoom",STACK,nullptr,1,nullptr,0)!=pdPASS){
    if(audioClaimed)crowDoomAudio::release();
    storage::appLease.store(false);phase.store(Phase::Idle);clearFrames();lv_obj_remove_flag(placeholder,LV_OBJ_FLAG_HIDDEN);
    statusText("Could not start native game task.");updateButtons();return;
  }
  statusText("Loading your IWAD into PSRAM...");updateButtons();
}
static void chooseCb(lv_event_t*){if(phase.load()==Phase::Idle){selectedWad[0]=0;choice=(choice+1)%3;updateButtons();}}
static void deleted(lv_event_t*){
  if(g_active_window==win)g_active_window=nullptr;
  destroyFullscreen();fullButton=nullptr;
  win=status=image=wadBtn=startBtn=placeholder=nullptr;memset(controls,0,sizeof(controls));releaseInput();stopRequested.store(true);closing=true;
}
static void close(lv_event_t*){
  if(phase.load()==Phase::Idle){if(win)lv_obj_del(win);closing=false;return;}
  closing=true;requestStop();
}
static void held(lv_event_t*e){
  unsigned code=(unsigned)(uintptr_t)lv_event_get_user_data(e),i=code/32;uint32_t mask=uint32_t(1)<<(code%32);
  auto ev=lv_event_get_code(e);
  if(ev==LV_EVENT_PRESSED&&phase.load()==Phase::Running&&!stopRequested.load()){
    set_active(win);touch[i].fetch_or(mask);pending[i].fetch_or(mask);
  }else if(ev==LV_EVENT_RELEASED||ev==LV_EVENT_PRESS_LOST)touch[i].fetch_and(~mask);
}
static void addPad(lv_obj_t *parent,lv_obj_t **slots,unsigned i,const char*title,unsigned code,int x,int y,int w,int h){
  auto*b=netButton(parent,title,x,y,w,h,[](lv_event_t*){});slots[i]=b;
  lv_obj_add_event_cb(b,held,LV_EVENT_PRESSED,(void*)(uintptr_t)code);
  lv_obj_add_event_cb(b,held,LV_EVENT_RELEASED,(void*)(uintptr_t)code);
  lv_obj_add_event_cb(b,held,LV_EVENT_PRESS_LOST,(void*)(uintptr_t)code);
}
static void pad(unsigned i,const char* title,unsigned code,int x,int y,int w,int h){
  addPad(win,controls,i,title,code,x,y,w,h);
}
static void toggleTouch(lv_event_t*){
  showTouch=!showTouch;
  releaseInput();
  for(auto *b:fullPads)if(b){
    if(showTouch)lv_obj_remove_flag(b,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(b,LV_OBJ_FLAG_HIDDEN);
  }
  if(touchToggle)lv_label_set_text(lv_obj_get_child(touchToggle,0),showTouch?"Hide controls":"Touch controls");
}
// Drawn LVGL controls are captured before the PPA fills the game rectangle,
// and restored immediately afterwards. No UI is copied from the live LCD.
struct HudRect {int x,y,w,h;size_t offset;};
static bool captureHud(uint16_t *panel,HudRect *rects,unsigned &n){
  lv_obj_t *widgets[12]={fullExit,touchToggle,fullPads[0],fullPads[1],fullPads[2],fullPads[3],
    fullPads[4],fullPads[5],fullPads[6],fullPads[7],fullPads[8],fullPads[9]};
  size_t used=0;n=0;
  for(auto *obj:widgets){
    if(!obj||lv_obj_has_flag(obj,LV_OBJ_FLAG_HIDDEN))continue;
    lv_area_t a{};lv_obj_get_coords(obj,&a);
    // Only portions inside the 960x600 game area are overwritten by PPA.
    int x=a.x1<32?32:a.x1,y=a.y1<0?0:a.y1;
    int x2=a.x2>991?991:a.x2,y2=a.y2>599?599:a.y2;
    if(x2<x||y2<y)continue;
    int w=x2-x+1,h=y2-y+1;size_t pixels=(size_t)w*h;
    if(pixels>HUD_PIXELS-used)return false;
    rects[n++]={x,y,w,h,used};
    for(int row=0;row<h;++row)memcpy(hudScratch+used+(size_t)row*w,panel+(size_t)(y+row)*1024+x,w*2);
    used+=pixels;
  }
  return true;
}
static void restoreHud(uint16_t *panel,const HudRect *rects,unsigned n){
  for(unsigned i=0;i<n;++i){
    const auto&r=rects[i];
    for(int row=0;row<r.h;++row)memcpy(panel+(size_t)(r.y+row)*1024+r.x,hudScratch+r.offset+(size_t)row*r.w,r.w*2);
  }
}
static void restoreCursor(uint16_t *panel){
  if(!fastCursor||!fastCursorArt||lv_obj_has_flag(fastCursor,LV_OBJ_FLAG_HIDDEN))return;
  if(fastCursorArt->header.cf!=LV_COLOR_FORMAT_ARGB8888)return;
  lv_area_t a{};lv_obj_get_coords(fastCursor,&a);
  const auto &h=fastCursorArt->header;
  for(unsigned y=0;y<h.h;++y)for(unsigned x=0;x<h.w;++x){
    int px=a.x1+(int)x,py=a.y1+(int)y;
    if(px<32||px>991||py<0||py>=600)continue;
    uint32_t c;memcpy(&c,fastCursorArt->data+y*h.stride+x*4,4);
    if((c>>24)==0)continue; // original arrow is fully opaque or transparent
    panel[(size_t)py*1024+px]=(uint16_t)(((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&0x001f));
  }
}
static void directFlush(uint16_t *panel){
  // The producer cannot overwrite front, and this hook executes on the same
  // LVGL task that publishes it. No game/driver task races over this buffer.
  if(!directDisplay||!directFrameReady||!front||!hudScratch)return;
  const uint32_t start=micros();
  HudRect rects[12];unsigned n=0;
  if(!captureHud(panel,rects,n))return;
  const bool hw=crowdoom_direct_render(front,panel);
  if(!hw&&!directPpaFailed){
    directPpaFailed=true;
    Serial.println("[CrowDoom] Direct hardware scaling failed; using safe RGB565 software fallback.");
  }
  restoreHud(panel,rects,n);restoreCursor(panel);crowdoom_direct_commit(panel);
  panelScaleUs+=micros()-start;++panelFrames;
}
static bool enableDirect(){
  hudScratch=(uint16_t*)heap_caps_malloc(HUD_PIXELS*2,PS_CAP);
  if(hudScratch&&crowdoom_direct_begin()&&lvgl_port_set_game_hook(directFlush)){
    directDisplay=true;directFrameReady=false;directPpaFailed=false;
    Serial.println("[CrowDoom] Direct fullscreen PPA to inactive LCD buffer enabled.");
    return true;
  }
  crowdoom_direct_end();
  if(hudScratch)heap_caps_free(hudScratch);hudScratch=nullptr;
  Serial.println("[CrowDoom] Direct fullscreen unavailable; keeping normal LVGL image path.");
  return false;
}
static void disableDirect(){
  if(!directDisplay)return;
  // Restore the manufacturer's original LVGL render mode before freeing the
  // HUD scratch or destroying the full-screen overlay.
  lvgl_port_set_game_hook(nullptr);
  directDisplay=directFrameReady=false;
  crowdoom_direct_end();
  if(hudScratch)heap_caps_free(hudScratch);hudScratch=nullptr;
  Serial.println("[CrowDoom] Normal desktop LCD rendering restored.");
}
static void destroyFullscreen(){
  disableDirect();
  if(fullLayer){lv_obj_del(fullLayer);fullLayer=nullptr;}
  fullImage=touchToggle=fullExit=nullptr;memset(fullPads,0,sizeof(fullPads));
}
static void switchFullscreen(){
  if(!win||!image||!frameLock||!fullCapable||phase.load()!=Phase::Running||
      fullWanted==(fullLayer!=nullptr))return;
  if(xSemaphoreTake(frameLock,0)!=pdTRUE)return; // try again at next LVGL tick
  renderScale=fullWanted?3:2;
  directMode=fullWanted&&enableDirect();
  // Reject any in-flight frame of the old size. Do not erase a displayed buffer.
  ++scaleEpoch;readyFrame=nullptr;lastDraw=0;
  xSemaphoreGive(frameLock);
  releaseInput();
  if(!fullWanted){
    destroyFullscreen(); // window image stays hidden until a fresh 2x frame arrives
    return;
  }
  lv_obj_add_flag(image,LV_OBJ_FLAG_HIDDEN);
  // A black screen-sized layer above desktop/windows/menu and below the
  // system cursor layer; the game remains the active window for HID.
  fullLayer=lv_obj_create(g_desktop);
  lv_obj_set_pos(fullLayer,0,0);lv_obj_set_size(fullLayer,1024,600);
  lv_obj_set_style_bg_color(fullLayer,lv_color_hex(0),0);
  lv_obj_set_style_bg_opa(fullLayer,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(fullLayer,0,0);lv_obj_set_style_radius(fullLayer,0,0);
  lv_obj_set_style_pad_all(fullLayer,0,0);lv_obj_remove_flag(fullLayer,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(fullLayer,LV_OBJ_FLAG_CLICKABLE);lv_obj_move_foreground(fullLayer);
  fullImage=retro::image(fullLayer,frameDescriptor(front,3));lv_obj_set_pos(fullImage,32,0);
  lv_obj_add_flag(fullImage,LV_OBJ_FLAG_HIDDEN); // wait for the first correctly sized frame
  fullExit=netButton(fullLayer,"Window (F11)",849,8,167,38,[](lv_event_t*){fullWanted=false;});
  touchToggle=netButton(fullLayer,"Hide controls",8,8,156,38,toggleTouch);showTouch=true;
  addPad(fullLayer,fullPads,0,"Up",DKEY_UPARROW,64,316,62,49);
  addPad(fullLayer,fullPads,1,"Left",DKEY_LEFTARROW,8,373,62,49);
  addPad(fullLayer,fullPads,2,"Right",DKEY_RIGHTARROW,80,373,72,49);
  addPad(fullLayer,fullPads,3,"Down",DKEY_DOWNARROW,59,430,72,49);
  addPad(fullLayer,fullPads,4,"Fire",DKEY_FIRE,900,316,112,49);
  addPad(fullLayer,fullPads,5,"Use",DKEY_USE,900,373,112,49);
  addPad(fullLayer,fullPads,6,"Enter",DKEY_ENTER,900,430,112,49);
  addPad(fullLayer,fullPads,7,"Esc",DKEY_ESCAPE,900,487,112,49);
  addPad(fullLayer,fullPads,8,"Yes",'y',8,487,68,49);
  addPad(fullLayer,fullPads,9,"No",'n',82,487,68,49);
}
static void open(){
  if(win){set_active(win);return;}if(phase.load()!=Phase::Idle)return;
  selectedWad[0]=0;closing=false;stopRequested.store(false);
  win=make_window_with_close("DOOM - Native P4",10,3,1000,536,close);
  lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  wadBtn=netButton(win,choices[choice],181,34,222,35,chooseCb);
  startBtn=netButton(win,"Start game",414,34,217,35,launch);
  fullButton=netButton(win,"Fullscreen",642,34,176,35,[](lv_event_t*){toggleFullscreen();});
  placeholder=lv_obj_create(win);lv_obj_set_pos(placeholder,180,74);lv_obj_set_size(placeholder,FW,FH);
  lv_obj_set_style_bg_color(placeholder,lv_color_hex(0x11161A),0);lv_obj_set_style_bg_opa(placeholder,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(placeholder,0,0);lv_obj_set_style_radius(placeholder,0,0);
  lv_obj_remove_flag(placeholder,LV_OBJ_FLAG_SCROLLABLE);
  auto *l=lv_label_create(placeholder);lv_label_set_text(l,"Select your WAD and start");
  lv_obj_set_style_text_color(l,lv_color_hex(0xE0E0E0),0);lv_obj_center(l);
  pad(0,"Up",DKEY_UPARROW,62,122,66,55);pad(1,"Left",DKEY_LEFTARROW,7,183,68,55);
  pad(2,"Right",DKEY_RIGHTARROW,87,183,77,55);pad(3,"Down",DKEY_DOWNARROW,58,244,75,55);
  pad(4,"Fire",DKEY_FIRE,839,121,140,65);pad(5,"Use",DKEY_USE,839,198,140,65);
  pad(6,"Enter",DKEY_ENTER,839,275,140,48);pad(7,"Esc",DKEY_ESCAPE,839,335,140,48);
  pad(8,"Yes", 'y',7,345,75,45);pad(9,"No",'n',89,345,75,45);
  status=make_label(win,crowdoom_session_used()?"Restart CroS to start another native game.":"Use your own doom1.wad, doom.wad or doom2.wad on Ext Disk.",14,492,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(status,968);lv_label_set_long_mode(status,LV_LABEL_LONG_DOT);
  updateButtons();
}
static void tick(lv_timer_t*){
  bool inactive=!win||g_active_window!=win;
  paused.store(inactive);if(audioClaimed)crowDoomAudio::pause(inactive);if(inactive)releaseInput();
  Phase p=phase.load();
  if(p==Phase::Done){
    clearFrames();storage::appLease.store(false);phase.store(Phase::Idle);previous=Phase::Idle;
    stopRequested.store(false);releaseInput();
    if(closing||!win){if(win)lv_obj_del(win);closing=false;return;}
    lv_obj_remove_flag(placeholder,LV_OBJ_FLAG_HIDDEN);statusText(result);updateButtons();return;
  }
  if(p==Phase::Idle)return;
  if(p!=previous){previous=p;updateButtons();
    if(p==Phase::Running){fpsAt=millis();fpsFrames=frames.load();fpsShown=shownFrames;fpsScaleUs=totalScaleUs.load();fpsPanelUs=panelScaleUs;fpsPanelFrames=panelFrames;statusText(audioClaimed&&crowDoomAudio::healthy.load()?"Playing | Native RGB565 | Sound effects":"Playing | Native RGB565 | Sound unavailable");}
  }
  if(!inactive&&p==Phase::Running&&!stopRequested.load())switchFullscreen();
  if(frameLock&&xSemaphoreTake(frameLock,0)==pdTRUE){
    if(refreshFinished||!refreshEvents){retiredFrame=nullptr;refreshFinished=false;}
    const lv_image_dsc_t *next=nullptr;
    if(image&&win&&!inactive&&readyFrame&&!retiredFrame&&!refreshPending){
      retiredFrame=front;front=readyFrame;readyFrame=nullptr;
      next=frameDescriptor(front,renderScale);
      // Both source descriptors and pixels stay alive through drawing.
      if(refreshEvents)refreshPending=true;else ++shownFrames;
    }
    xSemaphoreGive(frameLock);
    if(next){
      if(directDisplay&&fullLayer){
        // Slot contains raw 320x200 RGB565, not a 960x600 LVGL image.
        directFrameReady=true;lv_obj_invalidate(fullLayer);
        if(auto *d=lv_display_get_default())if(auto *t=lv_display_get_refr_timer(d))lv_timer_ready(t);
      }else{
        auto *target=fullImage?fullImage:image;
        lv_image_cache_drop(next); // this slot contains new pixels now
        retro::setImage(target,next);
        lv_obj_remove_flag(target,LV_OBJ_FLAG_HIDDEN);lv_obj_invalidate(target);
      }
    }
  }
  if(inactive){fpsAt=millis();fpsFrames=frames.load();fpsShown=shownFrames;fpsScaleUs=totalScaleUs.load();fpsPanelUs=panelScaleUs;fpsPanelFrames=panelFrames;}
  else if(p==Phase::Running&&millis()-fpsAt>=5000){
    unsigned now=frames.load(),count=now-fpsFrames;
    const uint32_t scaleUs=totalScaleUs.load(),dt=millis()-fpsAt;
    const unsigned panelCount=panelFrames-fpsPanelFrames;
    Serial.printf("[CrowDoom] %s %.1f fps | generated %.1f fps | stage avg %.2f ms | panel compose %.2f ms | %s\n",
      refreshEvents?"refreshed":"submitted",(double)(shownFrames-fpsShown)*1000.0/dt,
      (double)count*1000.0/dt,count?(double)(scaleUs-fpsScaleUs)/count/1000.0:0.0,
      panelCount?(double)(panelScaleUs-fpsPanelUs)/panelCount/1000.0:0.0,
      directDisplay?(directPpaFailed?"fullscreen direct SW":"fullscreen direct PPA"):fullLayer?"fullscreen LVGL":"window");
    fpsAt=millis();fpsFrames=now;fpsShown=shownFrames;fpsScaleUs=scaleUs;fpsPanelUs=panelScaleUs;fpsPanelFrames=panelFrames;
  }
}
static void startUi(){
  if(auto *display=lv_display_get_default()){
    const uint32_t before=lv_display_get_event_count(display);
    lv_display_add_event_cb(display,refreshReady,LV_EVENT_REFR_READY,nullptr);
    refreshEvents=lv_display_get_event_count(display)>before;
  }
  // Do not wait another 33ms to pick up a completed frame. No additional
  // refresh is triggered unless a new complete frame actually exists.
  lv_timer_create(tick,20,nullptr);
}
}
// Extern C entry points are implemented in the sketch, linked to the native C engine.
extern "C" void crowdoom_platform_frame(const uint16_t*p){crowNativeDoom::present(p);}
extern "C" uint32_t crowdoom_platform_millis(void){return millis();}
extern "C" void crowdoom_platform_sleep(uint32_t n){vTaskDelay(pdMS_TO_TICKS(n)?pdMS_TO_TICKS(n):1);}
extern "C" int crowdoom_platform_key(int *p,unsigned char*k){return crowNativeDoom::getKey(p,k);}
extern "C" int crowdoom_platform_stop(void){return crowNativeDoom::stopRequested.load();}
extern "C" int crowdoom_platform_paused(void){return crowNativeDoom::paused.load();}
extern "C" void crowdoom_platform_ready(void){crowNativeDoom::stackLog("Native engine ready");crowNativeDoom::phase.store(crowNativeDoom::Phase::Running);}
