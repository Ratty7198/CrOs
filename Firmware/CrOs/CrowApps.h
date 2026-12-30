#pragma once
#include "CrowDiskApps.h"
#include "CrowSSH.h"
#include <esp_timer.h>
namespace crowApps {
static lv_obj_t *label(lv_obj_t*p,const char*s,int x,int y,int w,const lv_font_t*f=&lv_font_montserrat_14,lv_color_t c=C_BLACK){
  lv_obj_t*l=make_label(p,s,x,y,f,c);lv_obj_set_width(l,w);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);return l;
}
static lv_obj_t *box(lv_obj_t*p,int x,int y,int w,int h,uint32_t color){
  lv_obj_t*o=lv_obj_create(p);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_color(o,C_DARK,0);lv_obj_set_style_radius(o,2,0);
  lv_obj_set_style_pad_all(o,0,0);lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE);return o;
}
static void close(lv_obj_t*w){if(w){if(g_active_window==w)g_active_window=nullptr;lv_obj_del(w);}}
static void imageDesc(lv_image_dsc_t &d,const uint16_t*p,unsigned w,unsigned h){
  memset(&d,0,sizeof(d));d.header.magic=LV_IMAGE_HEADER_MAGIC;d.header.cf=LV_COLOR_FORMAT_RGB565;
  d.header.w=w;d.header.h=h;d.header.stride=w*2;d.data_size=w*h*2;d.data=(const uint8_t*)p;
}
static lv_obj_t *field(lv_obj_t*p,const char*hint,int x,int y,int w,int max,bool pass=false){
  lv_obj_t*f=lv_textarea_create(p);lv_obj_set_pos(f,x,y);lv_obj_set_size(f,w,40);
  lv_textarea_set_one_line(f,true);lv_textarea_set_max_length(f,max);lv_textarea_set_placeholder_text(f,hint);
  lv_textarea_set_password_mode(f,pass);lv_obj_set_style_text_font(f,&lv_font_montserrat_14,0);crowPlatinum::field(f);return f;
}
#if LV_USE_KEYBOARD
static void focusKeyboard(lv_event_t*e){lv_keyboard_set_textarea((lv_obj_t*)lv_event_get_user_data(e),(lv_obj_t*)lv_event_get_target(e));}
static lv_obj_t* keyboard(lv_obj_t*p,lv_obj_t*field,int x,int y,int w,int h){
  lv_obj_t*k=lv_keyboard_create(p);lv_obj_set_pos(k,x,y);lv_obj_set_size(k,w,h);crowAccess::styleKeys(k);
  lv_keyboard_set_mode(k,LV_KEYBOARD_MODE_TEXT_LOWER);lv_keyboard_set_textarea(k,field);
  lv_obj_add_event_cb(field,focusKeyboard,LV_EVENT_FOCUSED,k);return k;
}
#endif
// CrowView: file scan, fit-to-window, prev/next, optional timed slideshow.
namespace view {
static lv_obj_t *win=nullptr,*frame=nullptr,*img=nullptr,*title=nullptr,*status=nullptr,*prev=nullptr,*next=nullptr,*scan=nullptr,*slide=nullptr;
static lv_image_dsc_t desc{};static uint16_t *displayed=nullptr;
static int selected=-1;static bool playing=false;static uint32_t lastChange=0;
static void clearImage(){
  if(img){lv_obj_del(img);img=nullptr;}
  if(displayed){lv_image_cache_drop(&desc);free(displayed);displayed=nullptr;}
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)!=win)return;img=nullptr;if(displayed){lv_image_cache_drop(&desc);free(displayed);displayed=nullptr;}
  win=frame=title=status=prev=next=scan=slide=nullptr;playing=false;}
static bool load(int i){
  if(!win||crowDiskApps::revision!=storage::musicRevision||i<0||(unsigned)i>=crowDiskApps::photoCount)return false;
  if(!crowDiskApps::submit(crowDiskApps::Job::Load,i)){networkLabel(status,"SD busy. Stop Player or wait for disk activity.");return false;}
  selected=i;networkLabel(status,"Loading picture...");return true;
}
static void scanCb(lv_event_t*){
  if(crowDiskApps::submit(crowDiskApps::Job::Scan)){clearImage();selected=-1;crowDiskApps::revision=storage::musicRevision;networkLabel(status,"Scanning SD...");}
  else networkLabel(status,"Mount SD, stop Player, or wait for disk activity.");
}
static void step(lv_event_t*e){
  int count=(int)crowDiskApps::photoCount;if(count<=0)return;
  int delta=(int)(intptr_t)lv_event_get_user_data(e);load((selected+count+delta)%count);
}
static void slideCb(lv_event_t*){playing=!playing;lastChange=millis();networkLabel(lv_obj_get_child(slide,0),playing?"Slideshow: On":"Slideshow: Off");}
static void complete(crowDiskApps::Job j){
  if(!win){if(j==crowDiskApps::Job::Load){free(crowDiskApps::picture);crowDiskApps::picture=nullptr;}return;}
  networkLabel(status,crowDiskApps::message);
  if(j==crowDiskApps::Job::Scan){if(crowDiskApps::ok&&crowDiskApps::photoCount)load(0);else networkLabel(title,"No supported images found");}
  else if(j==crowDiskApps::Job::Load){
    if(crowDiskApps::ok&&crowDiskApps::picture){
      clearImage();displayed=crowDiskApps::picture;crowDiskApps::picture=nullptr;
      imageDesc(desc,displayed,crowDiskApps::pictureW,crowDiskApps::pictureH);
      img=retro::image(frame,&desc);lv_obj_center(img);
      char b[300];snprintf(b,sizeof(b),"%d / %u  |  %s",selected+1,crowDiskApps::photoCount,crowPlayer::baseName(crowDiskApps::photos[selected].path));networkLabel(title,b);
    }else playing=false;
    lastChange=millis();
  }
}
static void tick(){
  if(!win)return;
  if(crowDiskApps::phase.load()==crowDiskApps::Phase::Idle&&crowDiskApps::revision!=storage::musicRevision){
    clearImage();selected=-1;playing=false;networkLabel(title,"SD contents changed. Scan again.");
  }
  bool busy=!crowDiskApps::available();
  bool have=crowDiskApps::revision==storage::musicRevision&&crowDiskApps::photoCount>0;
  netDisable(scan,busy);netDisable(prev,busy||!have);netDisable(next,busy||!have);netDisable(slide,!have);
  if(!have)playing=false;
  networkLabel(lv_obj_get_child(slide,0),playing?"Slideshow: On":"Slideshow: Off");
  if(playing&&!busy&&have&&(uint32_t)(millis()-lastChange)>5000){lastChange=millis();load((selected+1)%crowDiskApps::photoCount);}
}
static void open(bool scanOnOpen=true){
  if(win){set_active(win);return;}
  win=make_window("View",72,8,876,530);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  title=label(win,"Picture viewer",12,39,828,&lv_font_montserrat_16);
  frame=box(win,12,68,838,372,0x26323C);
  scan=netButton(win,"Scan SD",12,448,132,42,scanCb);
  prev=netButton(win,"Previous",151,448,130,42,step,(void*)(intptr_t)-1);
  next=netButton(win,"Next",288,448,130,42,step,(void*)(intptr_t)1);
  slide=netButton(win,"Slideshow: Off",426,448,198,42,slideCb);
  status=label(win,"BMP; JPEG/PNG optional. Scan SD.",12,496,830);
  if(scanOnOpen)scanCb(nullptr);
}
}
// CrowPaint: direct RGB565 canvas in PSRAM, touch brush, undo and safe BMP snapshot.
namespace paint {
static constexpr unsigned W=crowDiskApps::PAINT_W,H=crowDiskApps::PAINT_H;static constexpr size_t BYTES=W*H*2;
static lv_obj_t *win=nullptr,*canvas=nullptr,*status=nullptr,*saveBtn=nullptr,*undoBtn=nullptr,*brushBtn=nullptr;
static lv_image_dsc_t desc{};static uint16_t *data=nullptr,*undo=nullptr;
static bool undoValid=false,drawing=false;static int oldX=0,oldY=0;static unsigned radius=3;
static constexpr uint32_t colors[]={0x18282E,0xFFFFFF,0xB63B38,0xEDB546,0x47945C,0x3976AC,0x8A5E9F,0x32B7B4};
static uint16_t ink=0x1905;
static void checkpoint(){if(undo&&data){memcpy(undo,data,BYTES);undoValid=true;}}
static void dot(int x,int y,unsigned r,uint16_t c){
  for(int dy=-(int)r;dy<=(int)r;++dy)for(int dx=-(int)r;dx<=(int)r;++dx){
    int xx=x+dx,yy=y+dy;if(xx>=0&&yy>=0&&xx<(int)W&&yy<(int)H&&dx*dx+dy*dy<=(int)(r*r))data[yy*W+xx]=c;
  }
}
static void line(int x0,int y0,int x1,int y1,unsigned r,uint16_t c){
  int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,err=dx+dy;
  for(;;){dot(x0,y0,r,c);if(x0==x1&&y0==y1)break;int e=err*2;if(e>=dy){err+=dy;x0+=sx;}if(e<=dx){err+=dx;y0+=sy;}}
}
static void redraw(){if(canvas){lv_image_cache_drop(&desc);lv_obj_invalidate(canvas);}}
static void draw(lv_event_t*e){
  auto code=lv_event_get_code(e);
  if(code==LV_EVENT_RELEASED||code==LV_EVENT_PRESS_LOST){drawing=false;return;}
  if(!data||!canvas)return;lv_indev_t*indev=lv_event_get_indev(e);if(!indev)return;
  lv_point_t p;lv_indev_get_point(indev,&p);lv_area_t a;lv_obj_get_coords(canvas,&a);
  int x=p.x-a.x1,y=p.y-a.y1;if(x<0||y<0||x>=(int)W||y>=(int)H){drawing=false;return;}
  if(code==LV_EVENT_PRESSED||!drawing){checkpoint();oldX=x;oldY=y;drawing=true;}
  line(oldX,oldY,x,y,radius,ink);
  int x0=oldX<x?oldX:x,y0=oldY<y?oldY:y,x1=oldX>x?oldX:x,y1=oldY>y?oldY:y;
  oldX=x;oldY=y;lv_area_t dirty={a.x1+x0-(int)radius,a.y1+y0-(int)radius,a.x1+x1+(int)radius,a.y1+y1+(int)radius};
  lv_image_cache_drop(&desc);lv_obj_invalidate_area(canvas,&dirty);
}
static void color(lv_event_t*e){unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i>=8)return;uint32_t c=colors[i];ink=crowDiskApps::rgb565(c>>16,(c>>8)&255,c&255);networkLabel(status,i==1?"White / eraser selected.":"Colour selected.");}
static void eraser(lv_event_t*){ink=0xffff;networkLabel(status,"Eraser: white.");}
static void brush(lv_event_t*){radius=radius==3?7:radius==7?12:3;char s[20];snprintf(s,sizeof(s),"Brush: %u px",radius*2+1);networkLabel(lv_obj_get_child(brushBtn,0),s);}
static void clear(lv_event_t*){if(data){checkpoint();memset(data,0xff,BYTES);redraw();networkLabel(status,"Canvas cleared. Undo to restore.");}}
static void undoCb(lv_event_t*){if(data&&undo&&undoValid){memcpy(data,undo,BYTES);undoValid=false;redraw();networkLabel(status,"Last stroke restored.");}}
static void save(lv_event_t*){
  if(!data||!crowDiskApps::available()){networkLabel(status,"Mount SD, stop Player, or wait for disk activity.");return;}
  uint16_t *copy=crowDiskApps::pixels(W,H);if(!copy){networkLabel(status,"Not enough PSRAM for save.");return;}memcpy(copy,data,BYTES);
  if(!crowDiskApps::submit(crowDiskApps::Job::Save,-1,copy)){free(copy);networkLabel(status,"SD busy.");}
  else networkLabel(status,"Saving BMP snapshot...");
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=canvas=status=saveBtn=undoBtn=brushBtn=nullptr;drawing=false;}}
static void tick(){if(win){netDisable(saveBtn,!data||!crowDiskApps::available());netDisable(undoBtn,!undoValid);}}
static void open(){
  if(win){set_active(win);return;}
  win=make_window("Paint",40,5,944,536);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  if(!data){data=crowDiskApps::pixels(W,H);undo=crowDiskApps::pixels(W,H);if(data)memset(data,0xff,BYTES);}
  if(!data){label(win,"Not enough PSRAM to create the drawing canvas.",14,50,880);return;}
  imageDesc(desc,data,W,H);lv_obj_t *frame=box(win,12,42,W+2,H+2,0xFFFFFF);
  canvas=retro::image(frame,&desc);lv_obj_set_pos(canvas,0,0);lv_obj_add_flag(canvas,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(canvas,draw,LV_EVENT_PRESSED,nullptr);lv_obj_add_event_cb(canvas,draw,LV_EVENT_PRESSING,nullptr);
  lv_obj_add_event_cb(canvas,draw,LV_EVENT_RELEASED,nullptr);lv_obj_add_event_cb(canvas,draw,LV_EVENT_PRESS_LOST,nullptr);
  label(win,"Colours",690,42,218,&lv_font_montserrat_16);
  for(unsigned i=0;i<8;++i){lv_obj_t*b=netButton(win,"",690+(i%4)*55,70+(i/4)*55,48,48,color,(void*)(uintptr_t)i);
    lv_obj_set_style_bg_color(b,lv_color_hex(colors[i]),0);}
  brushBtn=netButton(win,"Brush: 7 px",690,190,218,44,brush);netButton(win,"Eraser",690,242,218,44,eraser);
  undoBtn=netButton(win,"Undo",690,294,218,44,undoCb);netButton(win,"Clear canvas",690,346,218,44,clear);
  saveBtn=netButton(win,"Save BMP",12,410,218,48,save);
  label(win,"Touch to draw. Drawing stays in RAM until saved.",245,421,645);
  status=label(win,"Ready",12,479,900);tick();
}
}
// CrowTerm: deliberately limited local diagnostics, with optional real SSH shell.
namespace term {
static lv_obj_t *win=nullptr,*screen=nullptr,*historyLabel=nullptr,*input=nullptr,*sshBtn=nullptr,*sshWin=nullptr,
  *host=nullptr,*user=nullptr,*pass=nullptr,*fingerprint=nullptr,*sshStatus=nullptr;
static char history[2800]={};static unsigned ansi=0;static bool remoteSession=false;
static void transcript(const char*s){
  // Strip terminal escape sequences and control bytes. Retain only bounded text.
  char clean[520];size_t used=0;
  while(*s){unsigned char c=*s++;
    if(ansi==1){ansi=c=='['?2:c==']'?3:0;continue;}
    if(ansi==2){if(c>=0x40&&c<=0x7e)ansi=0;continue;}
    if(ansi==3){if(c==7)ansi=0;else if(c==27)ansi=4;continue;}
    if(ansi==4){ansi=c=='\\'?0:3;continue;}
    if(c==27){ansi=1;continue;}
    if(c=='\r')continue;
    if(c==8||c==127)continue;
    if(c=='\n'||c=='\t'||(c>=32&&c<127))clean[used++]=c;
    if(used==sizeof(clean)-1){clean[used]=0;size_t old=strlen(history);if(old+used>=sizeof(history)){size_t remove=old+used-sizeof(history)+1;memmove(history,history+remove,old-remove+1);}strcat(history,clean);used=0;}
  }
  clean[used]=0;size_t old=strlen(history);if(old+used>=sizeof(history)){size_t remove=old+used-sizeof(history)+1;memmove(history,history+remove,old-remove+1);}strcat(history,clean);
  if(historyLabel){networkLabel(historyLabel,history);lv_obj_update_layout(screen);lv_obj_scroll_to_y(screen,lv_obj_get_scroll_y(screen)+lv_obj_get_scroll_bottom(screen),LV_ANIM_OFF);}
}
static void run(lv_event_t*){
  if(!input)return;const char *text=lv_textarea_get_text(input);
  if(!*text)return;char cmd[258];snprintf(cmd,sizeof(cmd),"%s",text);lv_textarea_set_text(input,"");
  if(crowSSH::state.load()==crowSSH::State::Connected){if(!crowSSH::send(cmd))transcript("SSH command queue busy.\n");crowSSH::wipe(cmd,sizeof(cmd));return;}
  if(crowSSH::state.load()==crowSSH::State::Connecting){transcript("SSH connecting; wait.\n");return;}
  if(!strcmp(cmd,"clear")){history[0]=0;networkLabel(historyLabel,history);return;}
  transcript("> ");transcript(cmd);transcript("\n");
  char out[400];
  if(!strcmp(cmd,"help"))transcript("help  info  uptime  mem  wifi  sd  ls [path]\ndate  echo TEXT  clear  ssh\nSSH: Connect button; Ctrl-C and Disconnect available.\n");
  else if(!strcmp(cmd,"info"))transcript("CrowPanel Advanced | ESP32-P4 | 1024x600\n");
  else if(!strcmp(cmd,"uptime")){snprintf(out,sizeof(out),"Uptime: %llu s\n",(unsigned long long)(esp_timer_get_time()/1000000));transcript(out);}
  else if(!strcmp(cmd,"mem")){snprintf(out,sizeof(out),"Free heap: %u bytes\nFree PSRAM: %u bytes\n",(unsigned)ESP.getFreeHeap(),(unsigned)ESP.getFreePsram());transcript(out);}
  else if(!strcmp(cmd,"wifi")){transcript(uiStatus.c_str());transcript("\n");}
  else if(!strcmp(cmd,"sd")){snprintf(out,sizeof(out),storage::ui.mounted?"Mounted. Total %llu MB; free %llu MB\n":"No card mounted.\n",(unsigned long long)(storage::ui.total/1000000),(unsigned long long)(storage::ui.freeBytes/1000000));transcript(out);}
  else if(!strcmp(cmd,"ls")||!strncmp(cmd,"ls ",3)){const char*p=cmd[2]?cmd+3:"/";if(!crowDiskApps::submit(crowDiskApps::Job::List,-1,nullptr,p))transcript("SD busy, unmounted or invalid path. Use ls /folder\n");}
  else if(!strcmp(cmd,"date")){time_t now=time(nullptr);struct tm t{};localtime_r(&now,&t);strftime(out,sizeof(out),"%Y-%m-%d %H:%M:%S\n",&t);transcript(out);}
  else if(!strncmp(cmd,"echo ",5)){transcript(cmd+5);transcript("\n");}
  else if(!strcmp(cmd,"ssh"))transcript("Tap SSH Connect to configure a server.\n");
  else transcript("Unknown local command. Type help.\n");
}
static void sshDeleted(lv_event_t*e){if(lv_event_get_target(e)==sshWin){sshWin=host=user=pass=fingerprint=sshStatus=nullptr;}}
static void connectCb(lv_event_t*){
  if(!sshWin)return;
  if(!uiConnected){networkLabel(sshStatus,"Connect Wi-Fi first.");return;}
  bool ok=crowSSH::connect(lv_textarea_get_text(host),lv_textarea_get_text(user),lv_textarea_get_text(pass),lv_textarea_get_text(fingerprint));
  lv_textarea_set_text(pass,"");if(ok){remoteSession=true;close(sshWin);if(win)set_active(win);transcript("SSH connecting...\n");}
  else networkLabel(sshStatus,CROWTERM_SSH?"Check host/user and exact SHA256 fingerprint.":"SSH disabled: enable CROWTERM_SSH and install LibSSH-ESP32.");
}
static void sshOpen(lv_event_t*){
  if(sshWin){set_active(sshWin);return;}
  sshWin=make_window("Term - SSH Connect",88,5,846,532);lv_obj_add_event_cb(sshWin,sshDeleted,LV_EVENT_DELETE,nullptr);
  label(sshWin,"SSH password login | Port 22 | Host fingerprint required",12,40,802);
  host=field(sshWin,"Hostname / IP address",12,65,398,95);
  user=field(sshWin,"Username",420,65,396,63);
  pass=field(sshWin,"Password (not saved)",12,115,804,127,true);
  fingerprint=field(sshWin,"SHA256:... fingerprint from trusted server",12,165,804,79);
  netButton(sshWin,"Connect",12,215,150,42,connectCb);
  sshStatus=label(sshWin,CROWTERM_SSH?"Enter fingerprint from your server.":"SSH disabled in build; see README.",172,226,645);
#if LV_USE_KEYBOARD
  lv_obj_t*k=keyboard(sshWin,host,12,270,804,240);
  lv_obj_add_event_cb(user,focusKeyboard,LV_EVENT_FOCUSED,k);lv_obj_add_event_cb(pass,focusKeyboard,LV_EVENT_FOCUSED,k);lv_obj_add_event_cb(fingerprint,focusKeyboard,LV_EVENT_FOCUSED,k);
#endif
}
static void interrupt(lv_event_t*){if(!crowSSH::send("\003",false))transcript("No active SSH session.\n");}
static void disconnect(lv_event_t*){crowSSH::stop();}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=screen=historyLabel=input=sshBtn=nullptr;crowSSH::stop();if(sshWin)close(sshWin);}}
static void tick(){
  crowSSH::Output o{};unsigned n=0;while(crowSSH::output&&n++<12&&xQueueReceive(crowSSH::output,&o,0)==pdPASS)transcript(o.text);
  auto s=crowSSH::state.load();
  if(remoteSession&&(s==crowSSH::State::Closed||s==crowSSH::State::Failed)){remoteSession=false;transcript("Local Term mode.\n");}
  if(sshBtn)netDisable(sshBtn,s==crowSSH::State::Connecting||s==crowSSH::State::Connected);
}
static void open(){
  if(win){set_active(win);return;}
  win=make_window("Term",68,6,888,535);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  screen=box(win,12,42,848,188,0x192D32);lv_obj_add_flag(screen,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(screen,LV_DIR_VER);
  historyLabel=make_label(screen,"",8,8,&lv_font_montserrat_14,lv_color_hex(0xC1EDDE));
  lv_obj_set_width(historyLabel,822);lv_label_set_long_mode(historyLabel,LV_LABEL_LONG_WRAP);
  input=field(win,"Type a command...",12,239,716,256);netButton(win,"Run",738,239,122,40,run);
  lv_obj_add_event_cb(input,run,LV_EVENT_READY,nullptr);
  sshBtn=netButton(win,"SSH Connect...",12,286,200,38,sshOpen);netButton(win,"Ctrl-C",220,286,128,38,interrupt);netButton(win,"Disconnect SSH",356,286,190,38,disconnect);
#if LV_USE_KEYBOARD
  lv_obj_t*k=keyboard(win,input,12,333,848,182);lv_obj_add_event_cb(k,run,LV_EVENT_READY,nullptr);
#endif
  if(!history[0])transcript("Term ready. Type help.\n");else networkLabel(historyLabel,history);
}
}
// CrowRadio: direct stream URL and three named-by-slot persisted favourites.
namespace radio {
static lv_obj_t *win=nullptr,*url=nullptr,*status=nullptr,*playBtn=nullptr,*stopBtn=nullptr,*volume=nullptr,*volumeText=nullptr;
static Preferences prefs;static bool prefsReady=false;static char presets[3][crowRadio::URL_SIZE]={};
// Always-present URL-specific keyboard, independent of LVGL's optional
// keyboard widget. All buttons use the classic desktop's existing style.
static lv_obj_t *urlPad=nullptr,*shiftBtn=nullptr,*letterBtns[26]={};
static bool upper=false;
static void urlKey(lv_event_t *e){
  if(!url)return;
  intptr_t code=(intptr_t)lv_event_get_user_data(e);
  if(code==256){lv_textarea_delete_char(url);return;}
  if(code==257){lv_textarea_set_text(url,"");return;}
  if(code==258){lv_textarea_add_text(url,"http://");return;}
  if(code==259){
    upper=!upper;
    for(int i=0;i<26;i++){char b[2]={(char)((upper?'A':'a')+i),0};networkLabel(lv_obj_get_child(letterBtns[i],0),b);}
    networkLabel(lv_obj_get_child(shiftBtn,0),upper?"ABC":"abc");return;
  }
  char b[2]={(char)code,0};
  if(upper&&code>='a'&&code<='z')b[0]=(char)(code-'a'+'A');
  lv_textarea_add_text(url,b);
}
static lv_obj_t *key(lv_obj_t *p,const char *s,int x,int y,int w,intptr_t code){
  return netButton(p,s,x,y,w,41,urlKey,(void*)code);
}
static void urlRow(const char *chars,int x,int y,int w){
  for(int i=0;chars[i];i++){char b[2]={chars[i],0};auto*k=key(urlPad,b,x+i*(w+4),y,w,chars[i]);
    if(chars[i]>='a'&&chars[i]<='z')letterBtns[chars[i]-'a']=k;}
}
static void makeUrlPad(){
  upper=false;
  urlPad=box(win,12,267,810,246,0xEEEEEE);
  urlRow("1234567890",6,5,56);
  key(urlPad,"http://",614,5,184,258);
  urlRow("qwertyuiop",6,53,56);key(urlPad,"Backspace",614,53,184,256);
  urlRow("asdfghjkl",36,101,56);key(urlPad,"Clear",614,101,184,257);
  shiftBtn=key(urlPad,"abc",6,149,86,259);
  urlRow("zxcvbnm",98,149,56);urlRow(":/._-",524,149,50);
  urlRow("?&=%+#@!~",6,197,56);
  key(urlPad,"[",550,197,76,'[');key(urlPad,"]",630,197,76,']');
  key(urlPad,",",710,197,88,',');
  crowInput::registerPad(urlPad);
}
static std::atomic<bool> savePending{false};static unsigned saveSlot=0;static char saveUrl[crowRadio::URL_SIZE]={};
static std::atomic<int> saveResult{0};static char localStatus[100]={};
static void init(){prefsReady=prefs.begin("crow-radio",false);if(prefsReady)for(unsigned i=0;i<3;++i){char k[8];snprintf(k,sizeof(k),"p%u",i);prefs.getString(k,presets[i],sizeof(presets[i]));if(!crowRadio::validUrl(presets[i]))presets[i][0]=0;}}
static void service(){
  if(savePending.load()){char k[8];snprintf(k,sizeof(k),"p%u",saveSlot);bool ok=prefsReady&&prefs.putString(k,saveUrl)>0;saveResult.store(ok?1:-1);savePending.store(false);}
}
static void play(lv_event_t*){localStatus[0]=0;if(!uiConnected){snprintf(localStatus,sizeof(localStatus),"Connect Wi-Fi first.");return;}
  if(!crowRadio::start(lv_textarea_get_text(url)))snprintf(localStatus,sizeof(localStatus),CROWPLAYER_MP3?"Enter direct http:// MP3 URL; stop Player first.":"MP3 disabled. Enable ESP8266Audio in sketch.");}
static void stop(lv_event_t*){crowRadio::stop();localStatus[0]=0;}
static void load(lv_event_t*e){unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i<3)lv_textarea_set_text(url,presets[i]);}
static void save(lv_event_t*e){
  unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);const char*p=lv_textarea_get_text(url);
  if(i>=3||savePending.load()||!crowRadio::validUrl(p)){snprintf(localStatus,sizeof(localStatus),"Enter a valid HTTP stream URL first.");return;}
  storage::copy(presets[i],sizeof(presets[i]),p);storage::copy(saveUrl,sizeof(saveUrl),p);saveSlot=i;saveResult.store(0);savePending.store(true);snprintf(localStatus,sizeof(localStatus),"Saving favourite...");
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=url=status=playBtn=stopBtn=volume=volumeText=urlPad=shiftBtn=nullptr;for(auto &k:letterBtns)k=nullptr;}}
static void tick(){
  int saved=saveResult.exchange(0);if(saved)snprintf(localStatus,sizeof(localStatus),saved>0?"Favourite saved.":"Favourite retained in RAM; flash save failed.");
  if(!win)return;
  bool active=crowSound::radioActive.load();char b[128];auto s=crowRadio::state.load();
  if(localStatus[0])networkLabel(status,localStatus);
  else if(s==crowRadio::State::Playing){snprintf(b,sizeof(b),"Streaming MP3 | %u seconds",crowRadio::seconds.load());networkLabel(status,b);}
  else if(s==crowRadio::State::Connecting)networkLabel(status,"Connecting... Stop to cancel.");
  else if(s==crowRadio::State::Error||s==crowRadio::State::Stopped)networkLabel(status,crowRadio::detail);
  else networkLabel(status,CROWPLAYER_MP3?"Enter a direct HTTP MP3 stream URL.":"MP3 disabled. Install ESP8266Audio.");
  netDisable(playBtn,active||crowPlayer::running()||storage::musicLease.load()||!uiConnected||!CROWPLAYER_MP3);
  netDisable(stopBtn,!active);
  unsigned v=crowSound::volume(crowSound::desired.load());snprintf(b,sizeof(b),"%u%%",v);networkLabel(volumeText,b);
#if LV_USE_SLIDER
  if(volume&&lv_slider_get_value(volume)!=(int)v)lv_slider_set_value(volume,v,LV_ANIM_OFF);
#endif
}
static void open(){
  if(win){set_active(win);return;}
  win=make_window("Radio",94,5,836,532);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  label(win,"Internet radio  |  Direct MP3 stream",12,40,780,&lv_font_montserrat_16);
  url=field(win,"http://server:port/stream",12,68,798,crowRadio::URL_SIZE-1);
  playBtn=netButton(win,"Play",12,120,128,44,play);stopBtn=netButton(win,"Stop",148,120,128,44,stop);
  label(win,"Volume",292,132,85,&lv_font_montserrat_16);volumeText=label(win,"",754,132,62);
#if LV_USE_SLIDER
  volume=crowSound::makeSlider(win,379,131,348);
#else
  netButton(win,"-5%",379,120,160,44,crowSound::stepCb,(void*)(intptr_t)-5);netButton(win,"+5%",546,120,160,44,crowSound::stepCb,(void*)(intptr_t)5);
#endif
  for(unsigned i=0;i<3;++i){char b[24];snprintf(b,sizeof(b),"Preset %u",i+1);netButton(win,b,12+i*267,180,168,40,load,(void*)(uintptr_t)i);
    netButton(win,"Save",186+i*267,180,84,40,save,(void*)(uintptr_t)i);}
  status=label(win,"",12,236,800);
  makeUrlPad();
  tick();
}
}
// CrowMonitor: real values only. CPU MHz is not CPU utilisation.
namespace monitor {
static lv_obj_t *win=nullptr,*cpu=nullptr,*heap=nullptr,*psram=nullptr,*sd=nullptr,*wifi=nullptr,*meshLabel=nullptr,*audio=nullptr,*uptime=nullptr,*fills[3]={};
static uint32_t last=0;static unsigned values[3]={UINT32_MAX,UINT32_MAX,UINT32_MAX};
static unsigned pct(uint64_t freeBytes,uint64_t total){if(!total)return 0;return (unsigned)((total-(freeBytes>total?total:freeBytes))*100/total);}
static void bar(unsigned i,unsigned percent){percent=percent>100?100:percent;if(values[i]==percent)return;values[i]=percent;lv_obj_set_width(fills[i],percent?percent*722/100:1);}
static void tick(bool force=false){
  if(!win||(!force&&(uint32_t)(millis()-last)<1000))return;last=millis();
  char b[180];uint64_t up=esp_timer_get_time()/1000000;
  snprintf(b,sizeof(b),"CPU clock: %u MHz    |    Flash: %.1f MB", (unsigned)ESP.getCpuFreqMHz(),ESP.getFlashChipSize()/1048576.0);networkLabel(cpu,b);
  snprintf(b,sizeof(b),"Uptime: %llu h %02llu m %02llu s",(unsigned long long)(up/3600),(unsigned long long)(up/60%60),(unsigned long long)(up%60));networkLabel(uptime,b);
  unsigned h=ESP.getHeapSize(),hf=ESP.getFreeHeap(),p=ESP.getPsramSize(),pf=ESP.getFreePsram();
  snprintf(b,sizeof(b),"Internal heap: %u KiB free / %u KiB, minimum %u KiB",hf/1024,h/1024,(unsigned)ESP.getMinFreeHeap()/1024);networkLabel(heap,b);bar(0,pct(hf,h));
  snprintf(b,sizeof(b),"PSRAM: %.2f MiB free / %.2f MiB",pf/1048576.0,p/1048576.0);networkLabel(psram,b);bar(1,pct(pf,p));
  if(storage::ui.mounted&&storage::ui.spaceKnown)snprintf(b,sizeof(b),"SD: %.2f GB free / %.2f GB (last filesystem check)",storage::ui.freeBytes/1e9,storage::ui.total/1e9);
  else snprintf(b,sizeof(b),"SD: %s",storage::ui.mounted?"capacity unknown":"unmounted");
  networkLabel(sd,b);bar(2,storage::ui.mounted&&storage::ui.spaceKnown?pct(storage::ui.freeBytes,storage::ui.total):0);
  networkLabel(wifi,uiStatus.c_str());snprintf(b,sizeof(b),"LoRa Comm: %lu messages received",(unsigned long)mesh::ui.received);networkLabel(meshLabel,b);
  networkLabel(audio,crowSound::radioActive.load()?"Audio: Radio":crowPlayer::running()?"Audio: Player":"Audio: idle / system sounds");
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win)win=nullptr;}
static void open(){
  if(win){set_active(win);tick(true);return;}
  win=make_window("Monitor",125,30,774,476);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  cpu=label(win,"",12,42,735,&lv_font_montserrat_16);uptime=label(win,"",12,72,735);
  heap=label(win,"",12,112,735);psram=label(win,"",12,177,735);sd=label(win,"",12,242,735);
  for(unsigned i=0;i<3;++i){lv_obj_t*t=box(win,12,138+i*65,728,17,0xE4E4E4);fills[i]=box(t,0,0,1,15,0x202020);values[i]=UINT32_MAX;}
  wifi=label(win,"",12,306,735);meshLabel=label(win,"",12,346,735);audio=label(win,"",12,386,735);
  label(win,"Memory bars show used capacity. CPU load is not measured.",12,428,735);tick(true);
}
}
static void init(){crowDiskApps::init();crowSSH::init();radio::init();}
static void service(){radio::service();}
static void ui(lv_timer_t*){
  if(crowDiskApps::phase.load()==crowDiskApps::Phase::Done){
    auto job=crowDiskApps::work.job;
    if(job==crowDiskApps::Job::Save&&crowDiskApps::ok){
      ++storage::musicRevision;storage::dirty=true;
      // Refresh actual free-space via storage's own queued read-only listing once lease released.
    }
    crowDiskApps::phase.store(crowDiskApps::Phase::Idle);storage::appLease.store(false);
    if(job==crowDiskApps::Job::Scan||job==crowDiskApps::Job::Load)view::complete(job);
    else if(job==crowDiskApps::Job::Save){
      if(paint::status)networkLabel(paint::status,crowDiskApps::message);
      if(crowDiskApps::ok&&storage::ui.mounted&&!storage::busy)storage::enqueue(storage::Action::List,storage::ui.directory,storage::ui.offset);
    }else if(job==crowDiskApps::Job::List){term::transcript(crowDiskApps::ok?crowDiskApps::listing:crowDiskApps::message);term::transcript("\n");}
  }
  view::tick();paint::tick();term::tick();radio::tick();monitor::tick();
}
static void startUi(){lv_timer_create(ui,150,nullptr);}
} // namespace crowApps
