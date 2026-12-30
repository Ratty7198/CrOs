#pragma once
#include "CrowCspEngine.h"
#include "CrowLuaUI.h"
// Included after CrowSuite.h; all widgets and lease acquisition are GUI-owned.
namespace crowCspUI {
using namespace crowCsp;
static lv_obj_t *win=nullptr,*status=nullptr,*caption=nullptr,*tiles[8]{},*names[8]{},*launchBtn=nullptr,*removeBtn=nullptr,*refreshBtn=nullptr,*prevBtn=nullptr,*nextBtn=nullptr,*browseBtn=nullptr;
static Catalog*catalog=nullptr;
static lv_obj_t *managerIcons[8]{};
// The mask is in the PSRAM catalogue; ARGB pixels exist only for visible
// installed-app icons. Each binding owns its image until widget deletion
// or replacement, independent of catalogue lifetime. Generic on OOM.
struct IconPixels {lv_image_dsc_t desc;alignas(4) uint32_t argb[ICON_ALPHA];};
struct IconBinding {lv_obj_t*obj;IconPixels*data;uint32_t hash;};
static IconBinding bindings[MAX_APPS+8]{};
static IconBinding* findBinding(lv_obj_t*o){for(auto&b:bindings)if(b.obj==o)return &b;return nullptr;}
static void releaseIcon(lv_obj_t*o,bool changeSource){
  auto*b=findBinding(o);if(!b)return;
  if(changeSource)retro::setImage(o,&crowFileArt::package48);
  lv_image_cache_drop(&b->data->desc);heap_caps_free(b->data);*b={};
}
static void iconDeleted(lv_event_t*e){releaseIcon((lv_obj_t*)lv_event_get_target(e),false);}
static void setCustomIcon(lv_obj_t*o,const IconMask*mask){
  if(!o)return;
  if(!mask||!mask->valid){releaseIcon(o,true);return;}
  auto*b=findBinding(o);
  if(b&&b->hash==mask->fingerprint)return;
  if(b){
    retro::setImage(o,&crowFileArt::package48);lv_image_cache_drop(&b->data->desc);
  }else{
    for(auto&slot:bindings)if(!slot.obj){b=&slot;break;}
    if(!b)return;
    auto*p=(IconPixels*)heap_caps_malloc(sizeof(IconPixels),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!p)return;
    b->obj=o;b->data=p;
  }
  for(unsigned i=0;i<ICON_ALPHA;++i)b->data->argb[i]=uint32_t(mask->alpha[i])<<24;
  b->data->desc=retro_art::imageDescriptor(reinterpret_cast<const uint8_t*>(b->data->argb),
    ICON_SIDE,ICON_SIDE,ICON_SIDE*4,LV_COLOR_FORMAT_ARGB8888,sizeof(b->data->argb));
  b->hash=mask->fingerprint;
  retro::setImage(o,&b->data->desc);
}
static uint32_t catalogRevision=0;
static bool valid=false,needsScan=false,confirmRemove=false,launcherLoad=false;
static void (*launcherMessage)(const char*)=nullptr;
static bool wanted(){return win||crowFolder::window;}
static int selected=-1;
static unsigned page=0;
static uint32_t retryAt=0;
static bool priorBlocked=false,priorMounted=false,priorRunning=false;
static void show(lv_obj_t*p,bool yes){if(!p)return;if(yes)lv_obj_remove_flag(p,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(p,LV_OBJ_FLAG_HIDDEN);}
static void setButton(lv_obj_t*p,const char*s){if(p)networkLabel(lv_obj_get_child(p,0),s);}
static void say(const char*s){if(status)networkLabel(status,s);if(launcherMessage&&crowFolder::window)launcherMessage(s);}
static void clearCatalog(){valid=false;selected=-1;page=0;confirmRemove=false;if(catalog){heap_caps_free(catalog);catalog=nullptr;}}
static bool current(){return storage::ui.mounted&&valid&&catalog&&catalogRevision==storage::musicRevision;}
static bool have(){return current()&&selected>=0&&(unsigned)selected<catalog->count;}
static bool rememberCatalog(const Catalog&src){
  if(!wanted())return false;
  if(!catalog)catalog=(Catalog*)heap_caps_malloc(sizeof(Catalog),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!catalog){say("Not enough PSRAM for installed app catalogue.");return false;}
  *catalog=src;valid=true;catalogRevision=storage::musicRevision;page=0;selected=-1;confirmRemove=false;needsScan=false;return true;
}
namespace app {
struct State {Program program;double values[VARS];};
static State*state=nullptr;
static lv_obj_t *win=nullptr,*status=nullptr,*fields[VARS]{},*outputs[VARS]{},*keyBtn=nullptr,*keys=nullptr,*target=nullptr;
static bool keyboardShown=false;
static void say(const char*s){if(status)networkLabel(status,s);}
static void update(){
  if(!state)return;char b[40];
  for(unsigned i=0;i<VARS;++i){
    snprintf(b,sizeof(b),"%.9g",state->values[i]);
    if(fields[i])lv_textarea_set_text(fields[i],b);
    if(outputs[i])networkLabel(outputs[i],b);
  }
}
static void click(lv_event_t*e){
  if(!state||!win)return;
  double v[VARS];memcpy(v,state->values,sizeof(v));
  for(unsigned i=0;i<VARS;++i)if(fields[i]&&!number(lv_textarea_get_text(fields[i]),v[i])){say("Enter a valid number between -1,000,000,000 and 1,000,000,000.");return;}
  unsigned b=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(!execute(state->program,b,v)){say("Cannot complete operation: division by zero or value out of range.");return;}
  memcpy(state->values,v,sizeof(v));update();say("");
}
static void keyboard(bool yes){
#if LV_USE_KEYBOARD
  if(yes&&crowInput::enabled&&target&&win){
    if(!keys){
      keys=crowSuite::keyboard(win,target,10,278,666,172);
      for(unsigned i=0;i<VARS;++i)if(fields[i]&&fields[i]!=target)crowSuite::bind(keys,fields[i]);
    }
    lv_keyboard_set_textarea(keys,target);lv_obj_move_foreground(keys);show(keys,true);keyboardShown=true;
  }else{show(keys,false);keyboardShown=false;}
  setButton(keyBtn,keyboardShown?"Hide keys":"Keyboard");
#else
  (void)yes;
#endif
}
static void focus(lv_event_t*e){target=(lv_obj_t*)lv_event_get_target(e);if(keyboardShown)keyboard(true);}
static void toggle(lv_event_t*){if(!crowInput::enabled){say("Enable on-screen keyboard in System or use Bluetooth.");return;}keyboard(!keyboardShown);}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(g_active_window==win)g_active_window=nullptr;
  win=status=keyBtn=keys=target=nullptr;keyboardShown=false;
  for(auto&f:fields)f=nullptr;for(auto&o:outputs)o=nullptr;
  if(state){heap_caps_free(state);state=nullptr;}
}
static bool open(const Program&p){
  if(win){set_active(win);return false;}
  void*m=heap_caps_malloc(sizeof(State),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!m)return false;
  state=new(m)State{};state->program=p;
  win=make_window(p.meta.name,164,28,710,490);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  crowSuite::label(win,p.text,10,45,548);
  char b[80];snprintf(b,sizeof(b),"Version %s",p.meta.version);
  crowSuite::label(win,b,10,98,650,&lv_font_montserrat_12);
  unsigned row=0;
  for(unsigned i=0;i<VARS;++i)if(p.vars[i].present){
    const auto&v=p.vars[i];state->values[i]=v.initial;int y=127+row++*40;
    crowSuite::label(win,v.label,10,y+8,270);
    if(v.input){
      fields[i]=crowSuite::field(win,"Number",292,y,380,36,30);
      lv_textarea_set_accepted_chars(fields[i],"-+.0123456789eE");
      lv_obj_add_event_cb(fields[i],focus,LV_EVENT_FOCUSED,nullptr);
      lv_obj_add_event_cb(fields[i],focus,LV_EVENT_PRESSED,nullptr);
      if(!target)target=fields[i];
    }else outputs[i]=crowSuite::label(win,"",292,y+8,380,&lv_font_montserrat_16);
  }
#if LV_USE_KEYBOARD
  if(target)keyBtn=netButton(win,"Keyboard",565,38,110,34,toggle);
#endif
  for(unsigned i=0;i<p.count;++i)netButton(win,p.buttons[i].label,10+(i%3)*223,298+(i/3)*45,215,39,click,(void*)(uintptr_t)i);
  status=crowSuite::label(win,"",10,404,665);update();return true;
}
}

static bool runningAny(){return app::win||crowLua::active();}
static bool runningID(const char*id){return (app::state&&!strcmp(app::state->program.meta.id,id))||(crowLuaUI::win&&!strcmp(crowLuaUI::meta.id,id));}
struct Confirmation {Meta meta;char path[storage::PATH];uint32_t revision;bool ready;};
static Confirmation*pending=nullptr;
static lv_obj_t *dialog=nullptr,*dialogInfo=nullptr,*dialogStatus=nullptr,*installBtn=nullptr;
static void refreshRender();
static void open(lv_event_t*);
static void closeDialog(lv_event_t*){if(dialog)lv_obj_del(dialog);}
static void dialogDeleted(lv_event_t*e){
  if(lv_event_get_target(e)!=dialog)return;
  if(g_active_window==dialog)g_active_window=nullptr;
  dialog=dialogInfo=dialogStatus=installBtn=nullptr;
  if(pending){heap_caps_free(pending);pending=nullptr;}
}
static void installClick(lv_event_t*){
  if(!pending||!pending->ready||busy())return;
  if(!storage::ui.mounted||pending->revision!=storage::musicRevision){networkLabel(dialogStatus,"Card or files changed. Close and reopen this package.");netDisable(installBtn,true);return;}
  if(!submit(Job::Install,pending->path,pending->meta.id,pending->meta.fingerprint)){networkLabel(dialogStatus,"Ext Disk busy or not enough memory. Try again.");return;}
  netDisable(installBtn,true);networkLabel(dialogStatus,"Installing...");
}
static bool inspect(const char*path){
  if(dialog){set_active(dialog);return true;}
  if(busy()||!storage::ui.mounted||storage::blocked()){networkLabel(storage::status,"Ext Disk is busy or not mounted.");return true;}
  void*p=heap_caps_malloc(sizeof(Confirmation),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!p){networkLabel(storage::status,"Not enough PSRAM to inspect package.");return true;}
  pending=new(p)Confirmation{};
  if(!submit(Job::Inspect,path)){heap_caps_free(pending);pending=nullptr;networkLabel(storage::status,"Cannot start package inspection. Try again.");return true;}
  storage::copy(pending->path,sizeof(pending->path),path);pending->revision=storage::musicRevision;
  dialog=make_window("Install CroS Package",210,95,600,350);lv_obj_add_event_cb(dialog,dialogDeleted,LV_EVENT_DELETE,nullptr);
  auto*icon=retro::image(dialog,&crowFileArt::package);lv_obj_set_pos(icon,20,44);
  dialogInfo=crowSuite::label(dialog,"Reading package...",70,43,500,&lv_font_montserrat_16);
  dialogStatus=crowSuite::label(dialog,"Checking package format. Nothing has been installed.",20,202,548);
  installBtn=netButton(dialog,"Install on Ext Disk",20,276,270,40,installClick);
  netButton(dialog,"Cancel",304,276,266,40,closeDialog);netDisable(installBtn,true);return true;
}
static void refreshRender(){
  if(!win)return;
  bool ready=current();unsigned count=ready?catalog->count:0;char b[120];
  if(count&&page*8>=count)page=(count-1)/8;else if(!count)page=0;
  for(unsigned i=0;i<8;++i){
    unsigned n=page*8+i;bool visible=ready&&n<count;
    show(tiles[i],visible);netDisable(tiles[i],busy());
    setCustomIcon(managerIcons[i],visible?&catalog->icons[n]:nullptr);
    if(visible){
      networkLabel(names[i],catalog->entries[n].name);
      lv_obj_set_style_bg_color(tiles[i],lv_color_hex((int)n==selected?0xDDDDDD:0xFFFFFF),0);
    }
  }
  if(ready)snprintf(b,sizeof(b),"%u installed | Page %u/%u",count,page+1,count?(count+7)/8:1);
  else storage::copy(b,sizeof(b),storage::ui.mounted?"Ext Disk catalogue not loaded":"Ext Disk not mounted");
  networkLabel(caption,b);
  bool active=have()&&!busy();
  bool running=active&&runningID(catalog->entries[selected].id);
  netDisable(launchBtn,!active||(runningAny()&&!running));netDisable(removeBtn,!active||running);
  netDisable(refreshBtn,!storage::ui.mounted||busy()||storage::blocked());
  netDisable(prevBtn,!ready||!page||busy());netDisable(nextBtn,!ready||(page+1)*8>=count||busy());
  setButton(removeBtn,confirmRemove?"Confirm uninstall":"Uninstall");
  priorBlocked=storage::blocked()||busy();priorMounted=storage::ui.mounted;priorRunning=runningAny();
}
static void select(lv_event_t*e){
  unsigned n=page*8+(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(!current()||n>=catalog->count||busy())return;
  selected=(int)n;confirmRemove=false;char b[140];
  snprintf(b,sizeof(b),"%s | Version %s | ID: %s",catalog->entries[n].name,catalog->entries[n].version,catalog->entries[n].id);
  say(b);refreshRender();
}
static void flip(lv_event_t*e){
  if(!current()||busy())return;
  int delta=(int)(intptr_t)lv_event_get_user_data(e);
  int next=int(page)+delta;if(next<0||unsigned(next)*8>=catalog->count)return;
  page=(unsigned)next;selected=-1;confirmRemove=false;refreshRender();
}
static void scanNow(){
  if(!wanted()||!storage::ui.mounted||busy())return;
  if(!submit(Job::Scan)){needsScan=true;retryAt=millis()+2000;say("Waiting for Ext Disk or available memory.");return;}
  needsScan=false;selected=-1;confirmRemove=false;say("Reading installed apps...");refreshRender();
}
static void refresh(lv_event_t*){valid=false;needsScan=true;retryAt=0;crowFolder::refresh();scanNow();refreshRender();}
static void browse(lv_event_t*){storage::request(nullptr);}
static void launchIndex(unsigned index,bool fromLauncher){
  if(!current()||index>=catalog->count||busy())return;
  Meta&m=catalog->entries[index];
  if(runningAny()){if(runningID(m.id))set_active(app::win?app::win:crowLuaUI::win);else say("Close the running Ext Disk app first.");return;}
  if(!submit(Job::Load,nullptr,m.id,m.fingerprint)){say("Ext Disk busy or not enough RAM. Try again.");return;}
  launcherLoad=fromLauncher;say("Loading app...");refreshRender();
}
static void launch(lv_event_t*){if(have())launchIndex((unsigned)selected,false);}
static void launchTile(lv_event_t*e){launchIndex((unsigned)(uintptr_t)lv_event_get_user_data(e),true);}
static void appendTiles(unsigned pos){
  if(!current())return;
  for(unsigned i=0;i<catalog->count;++i){
    auto*t=crowFolder::tile(catalog->entries[i].name,&crowFileArt::package48,pos++,launchTile,i);
    auto*ico=lv_obj_get_child(t,0);lv_obj_add_event_cb(ico,iconDeleted,LV_EVENT_DELETE,nullptr);
    setCustomIcon(ico,&catalog->icons[i]);
    auto*b=lv_label_create(t);lv_label_set_text(b,"EXT");
    lv_obj_set_style_text_font(b,&lv_font_montserrat_12,0);
    lv_obj_set_style_text_color(b,C_BLACK,0);
    lv_obj_set_style_bg_color(b,lv_color_white(),0);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,C_BLACK,0);
    lv_obj_set_style_pad_all(b,1,0);lv_obj_align(b,LV_ALIGN_TOP_RIGHT,-4,3);
    lv_obj_remove_flag(b,LV_OBJ_FLAG_CLICKABLE);
  }
}
static void launcherOpened(){
  if(!current()){needsScan=true;retryAt=0;}
}
static void launcherClosed(){if(!wanted()){clearCatalog();needsScan=false;retryAt=0;}}

static void remove(lv_event_t*){
  if(!have()||busy())return;
  Meta&m=catalog->entries[selected];if(runningID(m.id)){say("Close this app before uninstalling.");return;}
  if(!confirmRemove){confirmRemove=true;say("Tap Confirm uninstall to remove this app only. The source package is kept.");refreshRender();return;}
  confirmRemove=false;
  if(!submit(Job::Remove,nullptr,m.id,m.fingerprint)){say("Ext Disk busy or not enough memory. Try again.");refreshRender();return;}
  say("Uninstalling...");refreshRender();
}
static void gone(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(g_active_window==win)g_active_window=nullptr;
  win=status=caption=launchBtn=removeBtn=refreshBtn=prevBtn=nextBtn=browseBtn=nullptr;
  for(auto&t:tiles)t=nullptr;for(auto&n:names)n=nullptr;for(auto&i:managerIcons)i=nullptr;
  if(!wanted()){clearCatalog();needsScan=false;retryAt=0;}
}
static void open(lv_event_t*){
  if(win){set_active(win);if(!current()){needsScan=true;scanNow();}refreshRender();return;}
  win=make_window("EXT Packages",122,33,780,480);lv_obj_add_event_cb(win,gone,LV_EVENT_DELETE,nullptr);
  caption=crowSuite::label(win,"Ext Disk",10,43,370,&lv_font_montserrat_16);
  browseBtn=netButton(win,"Browse packages",430,36,162,38,browse);
  refreshBtn=netButton(win,"Refresh",602,36,150,38,refresh);
  for(unsigned i=0;i<8;++i){
    auto*t=tiles[i]=lv_button_create(win);lv_obj_set_size(t,176,110);lv_obj_set_pos(t,7+(i%4)*187,82+(i/4)*118);
    lv_obj_set_style_bg_color(t,lv_color_white(),0);lv_obj_set_style_bg_opa(t,LV_OPA_COVER,0);lv_obj_set_style_border_width(t,1,0);
    lv_obj_set_style_border_color(t,C_DARK,0);lv_obj_set_style_radius(t,5,0);lv_obj_set_style_pad_all(t,0,0);lv_obj_set_style_shadow_width(t,0,0);
    lv_obj_remove_flag(t,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_event_cb(t,select,LV_EVENT_CLICKED,(void*)(uintptr_t)i);
    auto*ico=managerIcons[i]=retro::image(t,&crowFileArt::package48);
    lv_obj_add_event_cb(ico,iconDeleted,LV_EVENT_DELETE,nullptr);
    lv_obj_align(ico,LV_ALIGN_TOP_MID,0,10);
    auto*l=names[i]=lv_label_create(t);lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(l,C_BLACK,0);lv_obj_set_width(l,168);lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_align(l,LV_ALIGN_TOP_MID,0,69);lv_obj_remove_flag(l,LV_OBJ_FLAG_CLICKABLE);
  }
  prevBtn=netButton(win,"Previous",10,319,130,36,flip,(void*)(intptr_t)-1);
  nextBtn=netButton(win,"Next",150,319,130,36,flip,(void*)1);
  launchBtn=netButton(win,"Launch",306,319,198,36,launch);
  removeBtn=netButton(win,"Uninstall",514,319,238,36,remove);
  status=crowSuite::label(win,"Copy a .csp to Ext Disk, then open it in File Manager to install.",10,376,744);
  needsScan=!current();retryAt=0;refreshRender();if(needsScan)scanNow();
}
static void tick(lv_timer_t*){
  bool openAfter=false,refreshFiles=false;
  if(phase.load()==Phase::Done&&work){
    Job j=work->job;bool ok=work->ok,changed=work->changed;
    if(changed){++storage::musicRevision;storage::dirty=true;refreshFiles=storage::browser!=nullptr;}
    if(j==Job::Scan||j==Job::Install||j==Job::Remove){
      if(wanted()){
        if(ok){if(rememberCatalog(work->catalog))say(work->message);else valid=false;}
        else{if(j==Job::Scan)valid=false;say(work->message);}
      }
    }
    if(j==Job::Inspect&&dialog&&pending){
      if(ok){
        pending->meta=work->program.meta;pending->ready=true;
        char b[240];snprintf(b,sizeof(b),"%s\nVersion %s\nID: %s\n%s",pending->meta.name,pending->meta.version,pending->meta.id,pending->meta.runtime==Runtime::Lua?"CSP/2 Lua 5.4 application":"CSP/1 interpreted application");
        networkLabel(dialogInfo,b);networkLabel(dialogStatus,pending->meta.localState?
          "Installs on Ext Disk. Reads its own AppData; can save up to 4 KiB of app state. No network or hardware.":
          pending->meta.readAssets?
          "Installs on Ext Disk. Read-only access to this app's own /CroS/AppData folder; no network or hardware.":
          "Installs on Ext Disk only. No network, filesystem or hardware access from this type of app.");
        netDisable(installBtn,false);
      }else networkLabel(dialogStatus,work->message);
    }
    if(j==Job::Install&&dialog){networkLabel(dialogStatus,work->message);if(ok){openAfter=true;lv_obj_del(dialog);}else netDisable(installBtn,false);}
    if(j==Job::Load){
      bool lua=work->program.meta.runtime==Runtime::Lua;
      if((launcherLoad?crowFolder::window:win)&&ok&&storage::ui.mounted){
        bool opened=lua?crowLuaUI::open():app::open(work->program);
        if(opened)say("App launched from Ext Disk.");
        else{if(lua)crowLua::requestClose();say("Cannot open app. Close other apps and retry.");}
      }else{if(lua&&ok)crowLua::requestClose();if(wanted())say(work->message);}
    }
    Serial.printf("[CSP] %s\n",work->message);
    release();
    if(j==Job::Scan||j==Job::Install||j==Job::Remove)crowFolder::refresh();
    if(win)refreshRender();
  }
  if(!storage::ui.mounted){
    if(catalog){clearCatalog();crowFolder::refresh();}
    if(app::win)lv_obj_del(app::win);
    if(crowLuaUI::win)lv_obj_del(crowLuaUI::win);
    if(dialog&&pending){pending->ready=false;netDisable(installBtn,true);networkLabel(dialogStatus,"Ext Disk removed. Reopen the package when mounted.");}
    if(wanted()){needsScan=true;if(win&&priorMounted)refreshRender();}
  }else{
    if(wanted()&&valid&&catalogRevision!=storage::musicRevision){valid=false;selected=-1;confirmRemove=false;needsScan=true;refreshRender();crowFolder::refresh();}
    if(wanted()&&needsScan&&!busy()&&!storage::blocked()&&(!retryAt||int32_t(millis()-retryAt)>=0))scanNow();
  }
  if(dialog&&pending&&pending->ready&&!busy()&&pending->revision!=storage::musicRevision){pending->ready=false;netDisable(installBtn,true);networkLabel(dialogStatus,"Card or files changed. Close and reopen the package.");}
  if(app::keyboardShown&&!crowInput::enabled)app::keyboard(false);
  crowLuaUI::tick();
  // Refresh Files after a successful install/remove, without touching draft notes.
  if(refreshFiles&&storage::ui.mounted&&!storage::blocked())storage::enqueue(storage::Action::List,storage::ui.directory,storage::ui.offset);
  if(openAfter){if(win)set_active(win);else if(crowFolder::launchCb)crowFolder::open(crowFolder::launchCb);}
  if(win&&(priorBlocked!=(storage::blocked()||busy())||priorMounted!=storage::ui.mounted||priorRunning!=runningAny()))refreshRender();
}
static void startUi(){lv_timer_create(tick,250,nullptr);}
}
