#pragma once
#include "CrowCoreEvents.h"
#include "CrowStartupPrefs.h"
namespace crowCoreUI {
using crowCoreEvents::Source;
static lv_obj_t *badge=nullptr,*feedback=nullptr;
static uint32_t feedbackAt=0;
static void say(const char*s){if(feedback){networkLabel(feedback,s);feedbackAt=millis();}}
static void destroy(lv_obj_t*w){if(w){if(g_active_window==w)g_active_window=nullptr;lv_obj_del(w);}}
static lv_obj_t* label(lv_obj_t*p,const char*s,int x,int y,int w){return crowSuite::label(p,s,x,y,w);}
static lv_obj_t* button(lv_obj_t*p,const char*s,int x,int y,int w,int h,lv_event_cb_t cb,void*d=nullptr){return netButton(p,s,x,y,w,h,cb,d);}
namespace clipboard {
// File and text clipboards are independent: text actions never destroy a
// pending file cut. No clipboard contents are written to NVS or logs.
static char*text=nullptr;
static constexpr size_t LIMIT=4096;
static bool (*privateField)(lv_obj_t*)=nullptr;
static lv_obj_t*win=nullptr,*summary=nullptr,*fileSummary=nullptr;
static void clearText(){if(text){memset(text,0,LIMIT+1);heap_caps_free(text);text=nullptr;}}
static lv_obj_t* target(){
  auto*f=crowInput::focused;
  if(!crowInput::usable(f)||lv_textarea_get_password_mode(f)||(privateField&&privateField(f)))return nullptr;
  for(auto*p:crowInput::fields)if(p==f)return f;return nullptr;
}
static bool copyField(bool cut){
  auto*f=target();if(!f){say("Tap a non-password text field first.");return false;}
  const char*s=lv_textarea_get_text(f);size_t n=strlen(s);
  if(!n||n>LIMIT){say("Text must contain 1–4096 bytes.");return false;}
  if(!text){text=(char*)heap_caps_malloc(LIMIT+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!text){say("Not enough PSRAM.");return false;}}
  memcpy(text,s,n+1);if(cut)lv_textarea_set_text(f,"");
  say(cut?"Field text cut.":"Field text copied.");return true;
}
static bool pasteField(){
  auto*f=target();if(!text||!f){say("Copy text, then tap a non-password field.");return false;}
  if(lv_textarea_get_one_line(f)&&(strchr(text,'\n')||strchr(text,'\r'))){say("Multiline text needs a multiline field.");return false;}
  // A byte-based bound is conservative for non-ASCII. Do not silently trim.
  uint32_t maxLength=lv_textarea_get_max_length(f);if(maxLength&&strlen(lv_textarea_get_text(f))+strlen(text)>maxLength){say("Text does not fit in this field.");return false;}
  size_t before=strlen(lv_textarea_get_text(f));lv_textarea_add_text(f,text);
  bool full=strlen(lv_textarea_get_text(f))>=before+strlen(text);say(full?"Text pasted.":"Field restricted some characters.");return full;
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=summary=fileSummary=nullptr;}}
static void refresh(){
  if(!win)return;char b[110];snprintf(b,sizeof(b),"Text clipboard: %u byte(s)",text?(unsigned)strlen(text):0);networkLabel(summary,b);
  snprintf(b,sizeof(b),"File clipboard: %u item(s) | %s | %s",storage::clipCount,storage::clipInt?"INT Disk":"EXT Disk",storage::clipCut?"Cut":"Copy");if(!storage::clipCount)snprintf(b,sizeof(b),"File clipboard: empty");networkLabel(fileSummary,b);
}
static void clearTextCb(lv_event_t*){clearText();refresh();}
static void clearFilesCb(lv_event_t*){if(!storage::transferActive()){storage::clearClipboard();refresh();}else say("Wait for file transfer.");}
static void open(){
  if(win){set_active(win);refresh();return;}
  win=make_window("Clipboard",250,130,524,266);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  summary=label(win,"",12,48,480);fileSummary=label(win,"",12,90,480);
  label(win,"Edit menu: copy or cut the entire focused field; paste at the cursor. File Manager: use Copy, Cut and Paste.",12,127,484);
  button(win,"Clear text",12,200,233,38,clearTextCb);button(win,"Clear files",253,200,233,38,clearFilesCb);refresh();
}
}
namespace fileInfo {
// Metadata is a snapshot of the existing directory listing, not a new scan.
// Revalidate the selected path and disk revision before starting any handler.
static lv_obj_t*win=nullptr,*status=nullptr;
static bool internal=false,folder=false;
static char selectedName[storage::PATH]{};
static uint64_t bytes=0;static uint32_t revision=0,transfer=0;
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=status=nullptr;selectedName[0]=0;}}
static bool same(){
  char p[storage::PATH]={};
  if(internal){using namespace crowUtilityUI::disk;
    return page&&page->mounted&&!active()&&!diskMulti&&storage::transferSerial==transfer&&selectedPath(p)&&!strcmp(p,selectedName)&&page->rows[selected].size==bytes&&page->rows[selected].directory==folder;
  }
  return storage::browser&&!storage::blocked()&&!storage::multiSelect&&storage::musicRevision==revision&&storage::selectedPath(p,sizeof(p))&&!strcmp(p,selectedName)&&storage::ui.entries[storage::selected].size==bytes&&storage::ui.entries[storage::selected].directory==folder;
}
static void launch(lv_event_t*e){
  if(!same()){networkLabel(status,"Selection or disk changed. Close and reopen Properties.");return;}
  bool asText=(uintptr_t)lv_event_get_user_data(e)!=0;bool isInt=internal;
  auto*source=isInt?crowUtilityUI::disk::win:storage::browser;
  destroy(win);set_active(source);
  if(isInt)crowUtilityUI::disk::openSelected(nullptr);
  else if(asText)storage::openTextSelected(nullptr);
  else storage::openSelected(nullptr);
}
static const char* typeName(crowFileArt::Kind k){
  using K=crowFileArt::Kind;switch(k){case K::Folder:return "Folder";case K::Text:return "Text document";case K::Audio:return "Audio";case K::Picture:return "Image";case K::Sheet:return "CSV document";case K::Contacts:return "Contacts CSV";case K::Wad:return "WAD";case K::Package:return "CSP package";case K::Pdf:return "PDF document";default:return "Unknown file";}
}
static void open(bool isInt,bool with){
  char p[storage::PATH]={};const storage::Entry*entry=nullptr;
  if(isInt){using namespace crowUtilityUI::disk;if(!page||active()||diskMulti||!page->mounted||!selectedPath(p))return;entry=&page->rows[selected];}
  else {if(storage::blocked()||storage::multiSelect||!storage::selectedPath(p,sizeof(p)))return;entry=&storage::ui.entries[storage::selected];}
  if(with&&entry->directory)return;
  if(win)destroy(win);
  internal=isInt;folder=entry->directory;bytes=entry->size;revision=storage::musicRevision;transfer=storage::transferSerial;storage::copy(selectedName,sizeof(selectedName),p);
  auto k=crowFileArt::kind(p,folder);bool text=storage::isText(p)&&!folder;
  const char*app=folder?"File Manager":internal?(text?"INT Disk text editor":"No association"):crowFileArt::app(k);
  win=make_window(with?"Open With":"File Properties",192,104,640,370);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  auto*im=retro::image(win,crowFileArt::icon(k));lv_obj_set_pos(im,14,42);
  auto*name=label(win,entry->name,62,42,548);lv_label_set_long_mode(name,LV_LABEL_LONG_DOT);
  char b[160];if(folder)snprintf(b,sizeof(b),"%s | %s",isInt?"INT Disk":"EXT Disk",typeName(k));
  else snprintf(b,sizeof(b),"%s | %s | %llu bytes",isInt?"INT Disk":"EXT Disk",typeName(k),(unsigned long long)bytes);
  label(win,b,62,68,548);
  label(win,"Location",12,101,600);auto*location=label(win,p,12,125,600);lv_obj_set_size(location,600,62);lv_label_set_long_mode(location,LV_LABEL_LONG_DOT);
  snprintf(b,sizeof(b),"Default: %s",app);label(win,b,12,192,600);
  bool canOpen=folder||(!internal&&k!=crowFileArt::Kind::Unknown)||(internal&&text);
  auto*def=button(win,app,12,228,290,42,launch,(void*)0);netDisable(def,!canOpen);
  // Only offer a handler that understands the selected type. CSV may be
  // loaded in Spreadsheet/Contacts or opened as plain text; no binary coercion.
  if(!internal&&text&&k!=crowFileArt::Kind::Text)button(win,"Text Pad",308,228,290,42,launch,(void*)1);
  status=label(win,canOpen?"Choose an application. Existing defaults are unchanged.":"No compatible application on this disk.",12,283,600);
}
static void ext(bool with){open(false,with);}static void in(bool with){open(true,with);}
}
namespace startup {
static lv_obj_t *win=nullptr,*buttons[4]{},*status=nullptr,*save=nullptr;
static unsigned draft=3;
static void render(){
  if(!win)return;
  const char*names[]={"Mount EXT Disk at boot","Connect saved Wi-Fi at boot","Network Drive auto-start","Bluetooth auto-reconnect"};
  bool values[]={bool(draft&1),bool(draft&2),crowTransfer::autoStart,crowBluetooth::autoReconnect.load()};
  for(unsigned i=0;i<4;++i){char b[95];snprintf(b,sizeof(b),"%s: %s",names[i],values[i]?"On":"Off");networkLabel(lv_obj_get_child(buttons[i],0),b);}
  bool busy=crowStartupPrefs::pending.load()!=-1||crowStartupPrefs::result.load()!=0;
  for(unsigned i=0;i<2;++i)netDisable(buttons[i],busy||!crowStartupPrefs::ready);
  netDisable(buttons[2],!crowTransfer::prefsOK);netDisable(buttons[3],!CROW_BT_AVAILABLE);
  netDisable(save,busy||draft==crowStartupPrefs::choices||!crowStartupPrefs::ready);
}
static void toggle(lv_event_t*e){
  unsigned i=(uintptr_t)lv_event_get_user_data(e);
  if(i<2&&crowStartupPrefs::ready&&crowStartupPrefs::pending.load()==-1&&crowStartupPrefs::result.load()==0){draft^=1u<<i;networkLabel(status,"Save disk and Wi-Fi choices for next boot.");}
  else if(i==2){bool ok=crowTransfer::setStartup(!crowTransfer::autoStart);networkLabel(status,ok?"Network Drive setting applied. Trusted LAN only.":"Could not save Network Drive preference.");}
  else if(i==3&&CROW_BT_AVAILABLE){crowBluetooth::setAutoReconnect(!crowBluetooth::autoReconnect.load());networkLabel(status,"Bluetooth auto-reconnect preference updated.");}
  render();
}
static void commit(lv_event_t*){if(crowStartupPrefs::request(draft))networkLabel(status,"Saving startup choices...");render();}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=status=save=nullptr;for(auto&b:buttons)b=nullptr;}}
static void open(){
  if(win){set_active(win);return;}draft=crowStartupPrefs::choices;
  win=make_window("Startup Manager",220,80,584,412);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  label(win,"Disk and Wi-Fi choices take effect at next boot.",12,42,550);
  for(unsigned i=0;i<4;++i)buttons[i]=button(win,"",12,77+i*50,548,43,toggle,(void*)(uintptr_t)i);
  label(win,"Network Drive starts only on connected Wi-Fi with EXT Disk mounted. Bluetooth reconnects only to a saved device.",12,284,550);
  status=label(win,"",12,333,550);save=button(win,"Save startup choices",12,359,548,36,commit);render();
}
static void tick(){
  int r=crowStartupPrefs::consume();if(r){if(r>0){draft=crowStartupPrefs::choices;crowCoreEvents::post(Source::System,"Startup preferences saved");}else crowCoreEvents::post(Source::System,"Startup preference save failed",true,true);if(win)networkLabel(status,r>0?"Saved. Disk and Wi-Fi apply at next boot.":"Save failed; previous choices retained.");}
  render();
}
}
namespace history {
struct Panel{lv_obj_t*win=nullptr,*rows[6]{},*pageLabel=nullptr,*prev=nullptr,*next=nullptr,*clear=nullptr;unsigned page=0;uint32_t seen=UINT32_MAX;bool notices=false;};
static Panel notices{},log{};
static unsigned matching(const Panel&p){unsigned n=0;for(unsigned i=0;i<crowCoreEvents::count;++i)if(!p.notices||crowCoreEvents::recent(i)->notice)++n;return n;}
static void render(Panel&p){
  if(!p.win)return;
  unsigned total=matching(p),last=total?(total-1)/6:0;if(p.page>last)p.page=last;
  unsigned idx=0,n=0;
  for(unsigned i=0;i<crowCoreEvents::count&&n<6;++i){auto&r=*crowCoreEvents::recent(i);if(p.notices&&!r.notice)continue;if(idx++<p.page*6)continue;
    char s[170];snprintf(s,sizeof(s),"%s%02lu:%02lu:%02lu | %s%s\n%s",r.unread?"* ":"",(unsigned long)(r.at/3600),(unsigned long)(r.at/60%60),(unsigned long)(r.at%60),crowCoreEvents::sourceName(r.source),r.warning?" | Warning":"",r.text);networkLabel(p.rows[n++],s);}
  while(n<6)networkLabel(p.rows[n++],"");
  if(!total)networkLabel(p.rows[0],p.notices?"No alerts.":"No events logged.");
  char b[90];snprintf(b,sizeof(b),"Page %u / %u | %u %s",p.page+1,last+1,total,p.notices?"alerts":"events");networkLabel(p.pageLabel,b);netDisable(p.prev,p.page==0);netDisable(p.next,p.page>=last);p.seen=crowCoreEvents::revision;
}
static void closeNotice(lv_event_t*e){if(lv_event_get_target(e)==notices.win)notices=Panel{};}
static void closeLog(lv_event_t*e){if(lv_event_get_target(e)==log.win)log=Panel{};}
static void mark(lv_event_t*){crowCoreEvents::markRead();render(notices);}
static void dismiss(lv_event_t*){crowCoreEvents::dismissNotices();notices.page=0;render(notices);}
static void clearLog(lv_event_t*){crowCoreEvents::clearLog();log.page=0;render(log);}
static void move(Panel&p,int d){if(d<0&&p.page)--p.page;else if(d>0&&p.page*6+6<matching(p))++p.page;render(p);}
static void prevNotice(lv_event_t*){move(notices,-1);}static void nextNotice(lv_event_t*){move(notices,1);}
static void prevLog(lv_event_t*){move(log,-1);}static void nextLog(lv_event_t*){move(log,1);}
static void open(bool notification){
  Panel&p=notification?notices:log;if(p.win){set_active(p.win);render(p);return;}p.notices=notification;
  p.win=make_window(notification?"Alerts":"System Log",166,45,692,464);
  lv_obj_add_event_cb(p.win,notification?closeNotice:closeLog,LV_EVENT_DELETE,nullptr);
  label(p.win,notification?"Recent system and communication alerts":"Current session | event time since boot | latest 48 events",12,38,650);
  for(unsigned i=0;i<6;++i){auto*row=crowApps::box(p.win,12,66+i*50,642,48,i%2?0xFFFFFF:0xEEEEEE);lv_obj_set_style_border_width(row,0,0);p.rows[i]=label(row,"",7,3,626);}
  p.prev=button(p.win,"Previous",12,374,104,34,notification?prevNotice:prevLog);
  p.pageLabel=label(p.win,"",126,382,372);
  p.next=button(p.win,"Next",550,374,104,34,notification?nextNotice:nextLog);
  if(notification){button(p.win,"Mark all read",12,412,315,32,mark);button(p.win,"Dismiss all",339,412,315,32,dismiss);}
  else button(p.win,"Clear log and alerts",12,412,642,32,clearLog);
  render(p);
}
static void tick(){if(notices.win&&notices.seen!=crowCoreEvents::revision)render(notices);if(log.win&&log.seen!=crowCoreEvents::revision)render(log);}
}
static bool initialized=false,oldWifi=false,oldLoRa=false;
static uint32_t oldRx=0;static int oldBt=0,oldDrive=0;
static void tick(lv_timer_t*){
  bool wifi=uiConnected,lora=mesh::ui.ready;uint32_t rx=mesh::ui.received;
  int bt=crowBluetooth::phase.load(),drive=(int)crowTransfer::phase.load();
  if(!initialized){initialized=true;oldWifi=wifi;oldLoRa=lora;oldRx=rx;oldBt=bt;oldDrive=drive;}
  if(wifi!=oldWifi)crowCoreEvents::post(Source::WiFi,wifi?"Connected":"Disconnected",!wifi,true);
  if(lora!=oldLoRa)crowCoreEvents::post(Source::LoRa,lora?"Radio ready":"Radio unavailable",!lora,true);
  if(rx!=oldRx){uint32_t n=rx-oldRx;if(n<10000){char b[72];snprintf(b,sizeof(b),"%lu new LoRa message(s)",(unsigned long)n);crowCoreEvents::post(Source::LoRa,b,false,true);}}
  if(bt!=oldBt&&(bt==crowBluetooth::Connected||bt==crowBluetooth::Failed||oldBt==crowBluetooth::Connected))crowCoreEvents::post(Source::Bluetooth,bt==crowBluetooth::Connected?"HID device connected":bt==crowBluetooth::Failed?"Connection failed":"HID device disconnected",bt==crowBluetooth::Failed,true);
  if(drive!=oldDrive&&(drive==(int)crowTransfer::Phase::Ready||oldDrive==(int)crowTransfer::Phase::Ready))crowCoreEvents::post(Source::Share,drive==(int)crowTransfer::Phase::Ready?"Network Drive started":"Network Drive stopped",false,true);
  oldWifi=wifi;oldLoRa=lora;oldRx=rx;oldBt=bt;oldDrive=drive;
  startup::tick();history::tick();clipboard::refresh();
  // Keep the menu label fixed; unread marks remain in the Alerts window.
  networkLabel(badge,"Alerts");
  if(feedback&&uint32_t(millis()-feedbackAt)>4000)networkLabel(feedback,"");
}
static void begin(){storage::fileDetails=fileInfo::ext;crowUtilityUI::disk::fileDetails=fileInfo::in;crowCoreEvents::post(Source::System,"CroS desktop started");lv_timer_create(tick,500,nullptr);}
}
