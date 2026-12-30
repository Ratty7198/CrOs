#pragma once
// GUI-side capture request, worker-side disk write. No additional framebuffer
// is allocated until requested; no DMA buffer remains leased after a write.
namespace crowScreenshot {
static constexpr size_t WIDTH=1024,HEIGHT=600,BYTES=WIDTH*HEIGHT*2;
enum class State:uint8_t{Idle,Capture,Write,Done};
static std::atomic<State> state{State::Idle};
static uint16_t *pixels=nullptr;
static uint32_t requestedAt=0;
static char message[120]{};
static void release(){
  if(pixels){heap_caps_free(pixels);pixels=nullptr;}
  storage::appLease.store(false);state.store(State::Idle);
}
static bool begin(){
  if(state.load()!=State::Idle||!storage::ui.mounted||storage::blocked()||crowNativeDoom::phase.load()!=crowNativeDoom::Phase::Idle){crowCoreUI::say("Screenshot: mount Ext Disk and stop other disk activity.");return false;}
  pixels=(uint16_t*)heap_caps_malloc(BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!pixels){crowCoreUI::say("Screenshot: insufficient PSRAM.");return false;}
  storage::appLease.store(true);requestedAt=millis();
  if(!lvgl_port_capture_request(pixels,BYTES)){release();crowCoreUI::say("Screenshot: display capture unavailable.");return false;}
  state.store(State::Capture);return true;
}
static void le(uint8_t*h,size_t offset,uint32_t value,unsigned n){for(unsigned i=0;i<n;++i)h[offset+i]=(uint8_t)(value>>(8*i));}
static void bmpHeader(uint8_t *h){
  memset(h,0,66);h[0]='B';h[1]='M';le(h,2,BYTES+66,4);le(h,10,66,4);le(h,14,40,4);
  le(h,18,WIDTH,4);le(h,22,(uint32_t)-(int32_t)HEIGHT,4);le(h,26,1,2);le(h,28,16,2);
  le(h,30,3,4);le(h,34,BYTES,4);
  le(h,54,0xF800,4);le(h,58,0x07E0,4);le(h,62,0x001F,4);
}
static bool writeAll(int fd,const void *v,size_t n){
  auto*p=(const uint8_t*)v;
  while(n){ssize_t got=write(fd,p,n);if(got<0&&errno==EINTR)continue;if(got<=0)return false;p+=got;n-=got;}return true;
}
static bool save(){
  // Existing directory and files are never replaced.
  char dir[storage::PATH+16],path[storage::PATH+16],relative[storage::PATH];
  if(!storage::fullPath(dir,sizeof(dir),"/Screenshots"))return false;
  struct stat st{};if(mkdir(dir,0777)&&errno!=EEXIST)return false;
  if(stat(dir,&st)||!S_ISDIR(st.st_mode))return false;
  int fd=-1;for(unsigned i=0;i<32;++i){
    snprintf(relative,sizeof(relative),"/Screenshots/CroS-%08lx.bmp",(unsigned long)(esp_random()));
    if(!storage::fullPath(path,sizeof(path),relative))return false;
    fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd>=0)break;
    if(errno!=EEXIST)return false;
  }
  if(fd<0)return false;
  uint8_t header[66];bmpHeader(header);
  void*raw=heap_caps_malloc(4096+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  bool ok=raw&&writeAll(fd,header,sizeof(header));
  if(raw){
    auto*chunk=(uint8_t*)(((uintptr_t)raw+63)&~uintptr_t(63));auto*src=(uint8_t*)pixels;
    for(size_t at=0;ok&&at<BYTES;at+=4096){size_t n=BYTES-at<4096?BYTES-at:4096;memcpy(chunk,src+at,n);ok=writeAll(fd,chunk,n);if(!(at%65536))delay(1);}
    heap_caps_free(raw);
  }
  if(fsync(fd))ok=false;
  if(close(fd))ok=false;
  if(!ok){unlink(path);return false;}
  snprintf(message,sizeof(message),"Saved %s",relative);return true;
}
static void service(){
  if(state.load()!=State::Write)return;
  if(!save())snprintf(message,sizeof(message),"Screenshot failed (write or DMA memory).");
  state.store(State::Done);
}
static void tick(){
  if(state.load()==State::Capture){
    int result=lvgl_port_capture_status();
    if(result==1){state.store(State::Write);}
    else if(result<0||uint32_t(millis()-requestedAt)>3000){lvgl_port_capture_cancel();release();crowCoreUI::say("Screenshot capture timed out.");}
  }else if(state.load()==State::Done){
    release();crowCoreUI::say(message);
    crowCoreEvents::post(crowCoreEvents::Source::System,message);
    if(storage::ui.mounted&&storage::browser&&!storage::blocked())storage::enqueue(storage::Action::List,storage::ui.directory,storage::ui.offset);
  }
}
}
