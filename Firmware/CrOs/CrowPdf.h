#pragma once
// PDF Page Viewer: actual PDF rasterization is done by Poppler on a computer.
// CroS holds one RGB565 page in PSRAM and uses the shared SD lease during IO.
namespace crowPdf {
enum class Phase:uint8_t{Idle,Pending,Done};
static std::atomic<Phase> phase{Phase::Idle};
static constexpr unsigned MAX_PAGES=2048,MAX_W=900,MAX_H=1600;
static char file[storage::PATH]{},error[130]{};
static unsigned want=0,total=0,current=0,loadedW=0,loadedH=0;
static uint32_t revision=0;
static uint16_t *loaded=nullptr,*displayed=nullptr;
static lv_image_dsc_t desc{};
static lv_obj_t *win=nullptr,*frame=nullptr,*image=nullptr,*title=nullptr,*status=nullptr,*previous=nullptr,*next=nullptr;
static unsigned le16(const uint8_t*p){return unsigned(p[0])|(unsigned(p[1])<<8);}
static uint32_t le32(const uint8_t*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
static void clearImage(){
  if(image){lv_obj_del(image);image=nullptr;}
  if(displayed){lv_image_cache_drop(&desc);heap_caps_free(displayed);displayed=nullptr;}
}
static void message(const char*s){networkLabel(status,s);}
static void buttons(){netDisable(previous,phase.load()!=Phase::Idle||!displayed||current==0);netDisable(next,phase.load()!=Phase::Idle||!displayed||current+1>=total);}
static void loadPage(){
  error[0]=0;loaded=nullptr;loadedW=loadedH=0;
  char full[storage::PATH+16];
  if(!storage::fullPath(full,sizeof(full),file)){storage::copy(error,sizeof(error),"Invalid document path.");return;}
  FILE*f=fopen(full,"rb");
  if(!f){storage::copy(error,sizeof(error),"Prepared PDF not found. Run prepare_pdf.py on your PC.");return;}
  uint8_t h[12];struct stat st{};
  bool ok=!fstat(fileno(f),&st)&&st.st_size>=12&&uint64_t(st.st_size)<=0x7fffffffULL&&fread(h,1,12,f)==12&&!memcmp(h,"CROSPDF1",8);
  unsigned count=ok?le32(h+8):0;
  ok=ok&&count>0&&count<=MAX_PAGES&&want<count&&uint64_t(st.st_size)>=12+uint64_t(count)*8;
  uint32_t offset=0;unsigned w=0,ht=0;
  if(ok){
    ok=fseek(f,12+want*8,SEEK_SET)==0&&fread(h,1,8,f)==8;
    if(ok){offset=le32(h);w=le16(h+4);ht=le16(h+6);}
    ok=ok&&w>0&&w<=MAX_W&&ht>0&&ht<=MAX_H&&offset>=12+count*8&&
        uint64_t(offset)+uint64_t(w)*ht*2<=uint64_t(st.st_size);
  }
  if(!ok){fclose(f);storage::copy(error,sizeof(error),"Invalid or incomplete CroS PDF cache.");return;}
  size_t bytes=size_t(w)*ht*2;
  auto*p=(uint16_t*)heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  auto*allocation=(uint8_t*)heap_caps_malloc(4096+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  auto*b=allocation?(uint8_t*)(((uintptr_t)allocation+63)&~uintptr_t(63)):nullptr;
  if(!p||!b){if(p)heap_caps_free(p);if(allocation)heap_caps_free(allocation);fclose(f);storage::copy(error,sizeof(error),"Not enough RAM for this page.");return;}
  ok=fseek(f,long(offset),SEEK_SET)==0;
  for(size_t pos=0;ok&&pos<bytes;){
    size_t n=bytes-pos;if(n>4096)n=4096;
    if(fread(b,1,n,f)!=n){ok=false;break;}
    memcpy((uint8_t*)p+pos,b,n);pos+=n;
  }
  heap_caps_free(allocation);fclose(f);
  if(!ok){heap_caps_free(p);storage::copy(error,sizeof(error),"Page read failed. Check Ext Disk.");return;}
  loaded=p;loadedW=w;loadedH=ht;total=count;
}
static void service(){if(phase.load()!=Phase::Pending)return;loadPage();phase.store(Phase::Done);}
static bool request(unsigned page){
  if(phase.load()!=Phase::Idle||!storage::ui.mounted||storage::blocked()||revision!=storage::musicRevision){message("Disk busy or changed. Reopen the PDF from File Manager.");return false;}
  want=page;storage::appLease.store(true);clearImage();phase.store(Phase::Pending);message("Loading page...");buttons();return true;
}
static void pageCb(lv_event_t*e){
  int n=int(current)+(int)(intptr_t)lv_event_get_user_data(e);
  if(n>=0&&(unsigned)n<total)request((unsigned)n);
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  // Parent is deleting the image; drop cache before freeing it.
  if(displayed){lv_image_cache_drop(&desc);heap_caps_free(displayed);displayed=nullptr;}
  win=frame=image=title=status=previous=next=nullptr;
}
static void browse(lv_event_t*){storage::request(nullptr);}
static void open(){
  if(win){set_active(win);return;}
  if(phase.load()!=Phase::Idle)return;
  win=make_window("PDF Viewer",25,5,974,536);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  previous=netButton(win,"Previous",10,38,110,36,pageCb,(void*)(intptr_t)-1);
  next=netButton(win,"Next",126,38,100,36,pageCb,(void*)(intptr_t)1);
  netButton(win,"Browse Files",232,38,142,36,browse);
  title=crowApps::label(win,"PDF Viewer",390,47,562);
  frame=crowApps::box(win,10,82,944,421,0xFFFFFF);
  lv_obj_add_flag(frame,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(frame,LV_DIR_VER);
  lv_obj_set_scrollbar_mode(frame,LV_SCROLLBAR_MODE_AUTO);
  status=crowApps::label(win,"Open a .cpdf (or a PDF with a prepared .cpdf beside it) from Ext Disk.",10,508,944);
  buttons();
}
static bool openFile(const char*path){
  if(phase.load()!=Phase::Idle){message("Wait for the current PDF page.");return false;}
  if(!storage::safeRelative(path)||strlen(path)>=sizeof(file)||!storage::ui.mounted||storage::blocked())return false;
  char cache[storage::PATH];storage::copy(cache,sizeof(cache),path);
  char*ext=strrchr(cache,'.');if(!ext)return false;
  if(!strcasecmp(ext,".pdf")){
    if(strlen(cache)+1>=sizeof(cache))return false;
    strcpy(ext,".cpdf");
  }else if(strcasecmp(ext,".cpdf"))return false;
  open();if(!win)return false;storage::copy(file,sizeof(file),cache);revision=storage::musicRevision;total=0;current=0;
  networkLabel(title,strrchr(path,'/')+1);
  return request(0);
}
static void tick(lv_timer_t*){
  if(phase.load()!=Phase::Done)return;
  storage::appLease.store(false);phase.store(Phase::Idle);
  if(!win){if(loaded)heap_caps_free(loaded);loaded=nullptr;return;}
  if(!loaded){message(error);buttons();return;}
  displayed=loaded;loaded=nullptr;current=want;
  crowApps::imageDesc(desc,displayed,loadedW,loadedH);
  image=lv_image_create(frame);lv_image_set_src(image,&desc);
  lv_obj_set_pos(image,(944-loadedW)/2,4);
  lv_obj_scroll_to_y(frame,0,LV_ANIM_OFF);
  char msg[100];snprintf(msg,sizeof(msg),"Page %u / %u   |   Scroll vertically to read",current+1,total);message(msg);buttons();
}
static void startUi(){lv_timer_create(tick,100,nullptr);}
}
