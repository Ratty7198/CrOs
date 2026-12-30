#pragma once
// Six small original Inkline applications. Included after CrowSuite and SoundControl.
// Only one of these six windows is instantiated at a time; the normal desktop
// window manager and all previous applications remain unchanged.
#include "CrowMeshObserve.h"
#include "CrowFieldData.h"
namespace crowFieldApps {
using namespace crowFieldData;
enum class App:uint8_t {Find,Map,Monitor,Contacts,Recorder,Sheet};
static lv_obj_t *win=nullptr,*status=nullptr,*keys=nullptr,*keyButton=nullptr,*field=nullptr,*pathField=nullptr;
static lv_obj_t *rows[8]{},*cells[36]{},*rowLabels[6]{},*contactFields[4]{},*markers[crowObserve::NODE_CAP]{};
static lv_obj_t *detail=nullptr,*plot=nullptr,*listText=nullptr,*listPanel=nullptr,*pageLabel=nullptr,*meter=nullptr,*recordInfo=nullptr;
static lv_obj_t *jobButton=nullptr,*stopButton=nullptr;
static App current=App::Find;
static int selected=-1,sheetSelected=0;
static unsigned page=0;
static bool keysShown=false;
static unsigned confirmCode=0;
static uint32_t confirmUntil=0,rendered=UINT32_MAX,lastObserve=0,lastRender=0;
static crowObserve::Data *observations=nullptr;
static char *displayText=nullptr;
static constexpr unsigned DISPLAY_CAP=5500;
static void say(const char*s){if(status)networkLabel(status,s);}
static lv_obj_t *label(lv_obj_t*p,const char*s,int x,int y,int w,const lv_font_t*f=&lv_font_montserrat_14){
  return crowSuite::label(p,s,x,y,w,f);
}
static lv_obj_t *button(lv_obj_t*p,const char*s,int x,int y,int w,int h,lv_event_cb_t cb,void*arg=nullptr){
  return netButton(p,s,x,y,w,h,cb,arg);
}
static void renameButton(lv_obj_t*b,const char*s){if(b)networkLabel(lv_obj_get_child(b,0),s);}
static void showKeys(bool visible){
  keysShown=visible&&crowInput::enabled;
#if LV_USE_KEYBOARD
  if(keys){
    if(keysShown)lv_obj_remove_flag(keys,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(keys,LV_OBJ_FLAG_HIDDEN);
  }
#endif
  renameButton(keyButton,keysShown?"Hide keys":"Keyboard");
}
static void keyToggle(lv_event_t*){
  if(!crowInput::enabled){say("On-screen keyboard is disabled in System settings. Use Bluetooth or enable it.");return;}
  showKeys(!keysShown);
}
static void focusField(lv_event_t*e){
#if LV_USE_KEYBOARD
  if(keys&&crowInput::enabled){lv_keyboard_set_textarea(keys,(lv_obj_t*)lv_event_get_target(e));showKeys(true);}
#endif
}
static void bindField(lv_obj_t*f){
  if(!f)return;lv_obj_add_event_cb(f,focusField,LV_EVENT_FOCUSED,nullptr);
  lv_obj_add_event_cb(f,focusField,LV_EVENT_PRESSED,nullptr);
}
static void addKeyboard(lv_obj_t*f,int y,int h){
#if LV_USE_KEYBOARD
  keys=crowSuite::keyboard(win,f,10,y,918,h);bindField(f);showKeys(false);
#else
  (void)f;(void)y;(void)h;
#endif
}
static bool idle(){return phase.load()==Phase::Idle;}
static bool confirm(unsigned action,const char*message){
  uint32_t now=millis();
  if(confirmCode==action&&(int32_t)(confirmUntil-now)>0){confirmCode=0;return true;}
  confirmCode=action;confirmUntil=now+5000;say(message);return false;
}
static bool submitJob(Job j,const char*working){
  if(!submit(j)){say("Mount Ext Disk, stop Player/Radio/DOOM and wait for disk activity.");return false;}
  say(working);showKeys(false);return true;
}
static void setRows(unsigned count,unsigned perPage){
  unsigned pages=(count+perPage-1)/perPage;if(!pages)pages=1;if(page>=pages)page=pages-1;
  char text[48];snprintf(text,sizeof(text),"%u / %u",page+1,pages);if(pageLabel)networkLabel(pageLabel,text);
}
static void setRow(lv_obj_t*b,const char*s,bool visible){
  if(!b)return;
  if(visible){lv_obj_remove_flag(b,LV_OBJ_FLAG_HIDDEN);renameButton(b,s);}
  else lv_obj_add_flag(b,LV_OBJ_FLAG_HIDDEN);
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(phase.load()==Phase::Working&&(job==Job::Record||job==Job::Find))stop.store(true);
  if(observations){heap_caps_free(observations);observations=nullptr;}
  if(displayText){heap_caps_free(displayText);displayText=nullptr;}
  if(g_active_window==win)g_active_window=nullptr;
  win=status=keys=keyButton=field=pathField=detail=plot=listText=listPanel=pageLabel=meter=recordInfo=jobButton=stopButton=nullptr;
  for(auto& p:rows)p=nullptr;for(auto&p:cells)p=nullptr;for(auto&p:contactFields)p=nullptr;for(auto&p:markers)p=nullptr;
  keysShown=false;confirmCode=0;rendered=UINT32_MAX;
}
static const char* appName(App a){
  switch(a){case App::Find:return "Find";case App::Map:return "Mesh Map";case App::Monitor:return "LoRa Monitor";case App::Contacts:return "Contacts";case App::Recorder:return "Recorder";default:return "Spreadsheet";}
}
static lv_obj_t *fieldAt(const char*hint,int x,int y,int w,int h,unsigned max){return crowSuite::field(win,hint,x,y,w,h,max);}
static lv_obj_t *scrollText(int x,int y,int w,int h,lv_obj_t*&txt){return crowSuite::reader(win,txt,x,y,w,h);}

namespace findUI {
static constexpr unsigned PER=5;
static void render(){
  if(!win||current!=App::Find||!data)return;
  setRows(data->matchCount,PER);
  for(unsigned i=0;i<PER;++i){
    unsigned n=page*PER+i;bool have=n<data->matchCount;
    if(have){char line[storage::PATH+8];snprintf(line,sizeof(line),"%s%s",data->matches[n].folder?"[Dir] ":"",data->matches[n].path);setRow(rows[i],line,true);}
    else setRow(rows[i],"",false);
  }
  if(detail)networkLabel(detail,selected>=0&&(unsigned)selected<data->matchCount?data->matches[selected].path:"Select a result to see its path.");
}
static void search(lv_event_t*){
  if(!idle())return;const char*q=lv_textarea_get_text(field);
  if(!q[0]||strlen(q)>=sizeof(data->query)){say("Enter part of a file or folder name (1–79 bytes).");return;}
  storage::copy(data->query,sizeof(data->query),q);selected=-1;page=0;
  if(submitJob(Job::Find,"Searching Ext Disk..."))findRevision=storage::musicRevision;
}
static void pick(lv_event_t*e){if(!idle())return;unsigned n=page*PER+(unsigned)(uintptr_t)lv_event_get_user_data(e);if(n<data->matchCount){selected=n;render();}}
static void flip(lv_event_t*e){if(!idle())return;int next=int(page)+(int)(intptr_t)lv_event_get_user_data(e);if(next>=0&&(unsigned)next*PER<data->matchCount){page=next;render();}}
static void folder(lv_event_t*){
  if(!idle()||selected<0||unsigned(selected)>=data->matchCount)return;
  if(findRevision!=storage::musicRevision){say("Disk contents changed. Search again.");return;}
  auto&m=data->matches[selected];char relative[storage::PATH];
  if(m.folder)storage::copy(relative,sizeof(relative),m.path);
  else if(!storage::parentOf(relative,sizeof(relative),m.path)){say("Folder path unavailable.");return;}
  if(storage::enqueue(storage::Action::List,relative)){storage::request(nullptr);say("Opening folder in Ext Disk.");}
  else say("Ext Disk busy or unavailable.");
}
static void open(){
  field=fieldAt("Search file or folder names",10,40,615,38,79);
  lv_textarea_set_text(field,data->query);
  jobButton=button(win,"Find",633,40,102,38,search);
  keyButton=button(win,"Keyboard",743,40,181,38,keyToggle);
  for(unsigned i=0;i<PER;++i){
    rows[i]=button(win,"",10,85+i*31,914,28,pick,(void*)(uintptr_t)i);
    auto*l=lv_obj_get_child(rows[i],0);lv_obj_set_width(l,894);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_align(l,LV_ALIGN_LEFT_MID,5,0);
  }
  detail=label(win,"",12,242,910);
  button(win,"Previous",10,280,100,34,flip,(void*)(intptr_t)-1);pageLabel=label(win,"",120,289,95);
  button(win,"Next",214,280,100,34,flip,(void*)(intptr_t)1);
  button(win,"Open folder",324,280,150,34,folder);
  status=label(win,"Searches filenames and folders, not file contents.",486,282,435);
  addKeyboard(field,321,191);render();
}
}

namespace contactUI {
static constexpr unsigned PER=5;
static void fields(const Contact*c){
  const char *values[4]={c?c->name:"",c?c->email:"",c?c->mesh:"",c?c->note:""};
  for(unsigned i=0;i<4;++i)if(contactFields[i])lv_textarea_set_text(contactFields[i],values[i]);
}
static void render(){
  setRows(data->contacts.count,PER);
  for(unsigned i=0;i<PER;++i){unsigned n=page*PER+i;setRow(rows[i],n<data->contacts.count?data->contacts.item[n].name:"",n<data->contacts.count);}
}
static void pick(lv_event_t*e){if(!idle())return;unsigned n=page*PER+(unsigned)(uintptr_t)lv_event_get_user_data(e);if(n<data->contacts.count){selected=n;fields(&data->contacts.item[n]);say("Edit fields, then Apply and Save.");}}
static void flip(lv_event_t*e){if(!idle())return;int next=int(page)+(int)(intptr_t)lv_event_get_user_data(e);if(next>=0&&unsigned(next)*PER<data->contacts.count){page=next;render();}}
static void fresh(lv_event_t*){if(!idle())return;selected=-1;fields(nullptr);say("New contact: enter a name, then Apply.");}
static bool apply(){
  if(!idle())return false;
  const char*name=lv_textarea_get_text(contactFields[0]);
  if(!name[0]){say("A contact name is required.");return false;}
  if(selected<0&&data->contacts.count==CONTACT_CAP){say("Contact book full (24). Delete one first.");return false;}
  unsigned n=selected>=0?(unsigned)selected:data->contacts.count;
  if(!assignContact(data->contacts.item[n],name,lv_textarea_get_text(contactFields[1]),lv_textarea_get_text(contactFields[2]),lv_textarea_get_text(contactFields[3]))){say("One or more fields are too long or invalid.");return false;}
  if(selected<0)++data->contacts.count;
  selected=n;page=n/PER;bookDirty=true;bookLoaded=true;render();say("Contact applied. Save to retain it after reboot.");return true;
}
static void applyCb(lv_event_t*){apply();}
static void remove(lv_event_t*){
  if(!idle()||selected<0||unsigned(selected)>=data->contacts.count)return;
  if(!confirm(101,"Tap Delete again within 5 seconds to remove selected contact."))return;
  unsigned n=selected;for(unsigned i=n+1;i<data->contacts.count;++i)data->contacts.item[i-1]=data->contacts.item[i];
  --data->contacts.count;selected=-1;fields(nullptr);bookDirty=true;render();say("Removed from draft. Save to update the card.");
}
static void load(lv_event_t*){
  if(!idle())return;
  if(bookDirty&&!confirm(102,"Tap Load again to discard unsaved contact edits."))return;
  submitJob(Job::ReadBook,"Loading contacts...");
}
static void save(lv_event_t*){if(idle())submitJob(Job::WriteBook,"Saving applied contacts...");}
static void open(){
  for(unsigned i=0;i<PER;++i){rows[i]=button(win,"",10,40+i*40,246,35,pick,(void*)(uintptr_t)i);auto*l=lv_obj_get_child(rows[i],0);lv_obj_set_width(l,230);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);}
  button(win,"Prev",10,244,74,32,flip,(void*)(intptr_t)-1);pageLabel=label(win,"",92,251,80);button(win,"Next",177,244,79,32,flip,(void*)(intptr_t)1);
  const char*hints[]={"Name","Email address","MeshCore name or ID","Notes"};
  unsigned limits[]={39,79,63,95};
  for(unsigned i=0;i<4;++i){
    label(win,hints[i],270,43+i*43,134);
    contactFields[i]=fieldAt(hints[i],414,39+i*43,510,36,limits[i]);
  }
  button(win,"New",270,218,100,35,fresh);button(win,"Apply",376,218,110,35,applyCb);
  button(win,"Delete",492,218,100,35,remove);button(win,"Load",598,218,90,35,load);
  button(win,"Save",694,218,90,35,save);keyButton=button(win,"Keyboard",790,218,134,35,keyToggle);
  status=label(win,"Contacts: Apply edits, then Save. Stored locally on Ext Disk.",270,262,650);
  addKeyboard(contactFields[0],310,202);for(unsigned i=1;i<4;++i)bindField(contactFields[i]);
  render();fields(nullptr);
  if(!bookLoaded&&!bookDirty&&available())submitJob(Job::ReadBook,"Loading contacts...");
}
}

namespace sheetUI {
static constexpr unsigned VISIBLE_ROWS=6;
static void render(){
  char b[48];snprintf(b,sizeof(b),"Rows %u-%u",page*VISIBLE_ROWS+1,(page+1)*VISIBLE_ROWS);networkLabel(pageLabel,b);
  for(unsigned r=0;r<VISIBLE_ROWS;++r){snprintf(b,sizeof(b),"%u",page*VISIBLE_ROWS+r+1);networkLabel(rowLabels[r],b);}
  for(unsigned r=0;r<VISIBLE_ROWS;++r)for(unsigned c=0;c<crowFieldCalc::COLS;++c){
    unsigned rr=page*VISIBLE_ROWS+r;const char*raw=data->sheet.cells[rr][c];
    if(raw[0]=='='){double v;if(crowFieldCalc::calculate(data->sheet,rr,c,v))snprintf(b,sizeof(b),"%.7g",v);else snprintf(b,sizeof(b),"#ERR");}
    else storage::copy(b,sizeof(b),raw);
    auto*cell=cells[r*crowFieldCalc::COLS+c];renameButton(cell,b);
    lv_obj_set_style_bg_color(cell,lv_color_hex(sheetSelected==int(rr*crowFieldCalc::COLS+c)?0xDDDDDD:0xFFFFFF),0);
  }
}
static void select(int n){
  sheetSelected=n;unsigned r=unsigned(n)/crowFieldCalc::COLS,c=unsigned(n)%crowFieldCalc::COLS;
  char b[16];snprintf(b,sizeof(b),"%c%u",'A'+c,r+1);networkLabel(detail,b);
  lv_textarea_set_text(field,data->sheet.cells[r][c]);render();
}
static void pick(lv_event_t*e){if(idle())select(page*VISIBLE_ROWS*crowFieldCalc::COLS+(unsigned)(uintptr_t)lv_event_get_user_data(e));}
static void apply(lv_event_t*){
  if(!idle())return;const char*s=lv_textarea_get_text(field);
  if(!validField(s,crowFieldCalc::CELL)){say("Cell is too long (47 bytes maximum).");return;}
  char *dst=data->sheet.cells[sheetSelected/crowFieldCalc::COLS][sheetSelected%crowFieldCalc::COLS];
  if(strcmp(dst,s)){storage::copy(dst,crowFieldCalc::CELL,s);sheetDirty=true;}render();say("Cell applied. Formulas: =A1+B1 or =SUM(A1:A6).");
}
static void flip(lv_event_t*e){if(!idle())return;int next=int(page)+(int)(intptr_t)lv_event_get_user_data(e);if(next>=0&&next<2){page=next;select(page*VISIBLE_ROWS*crowFieldCalc::COLS);}}
static bool filePath(){
  const char*p=lv_textarea_get_text(pathField);
  if(strlen(p)>=sizeof(data->path)||!validSheetPath(p)){say("Enter a valid Ext Disk path ending in .csv.");return false;}
  storage::copy(data->path,sizeof(data->path),p);return true;
}
static void load(lv_event_t*){
  if(!idle()||!filePath())return;
  if(sheetDirty&&!confirm(201,"Tap Load again to replace unsaved sheet contents."))return;
  submitJob(Job::ReadSheet,"Reading CSV...");
}
static void save(lv_event_t*){
  if(!idle()||!filePath())return;
  if(!validField(lv_textarea_get_text(field),crowFieldCalc::CELL)){say("Cell too long.");return;}
  apply(nullptr);submitJob(Job::WriteSheet,"Saving CSV (formulas retained)...");
}
static void fresh(lv_event_t*){
  if(!idle())return;if(sheetDirty&&!confirm(202,"Tap New again to clear unsaved sheet contents."))return;
  memset(&data->sheet,0,sizeof(Sheet));sheetDirty=true;page=0;select(0);say("Blank sheet. Save as CSV when ready.");
}
static void open(){
  detail=label(win,"A1",10,49,70,&lv_font_montserrat_16);
  field=fieldAt("Cell value or =SUM(A1:A6)",80,40,594,38,crowFieldCalc::CELL-1);
  button(win,"Apply",680,40,98,38,apply);keyButton=button(win,"Keyboard",786,40,138,38,keyToggle);
  for(unsigned c=0;c<crowFieldCalc::COLS;++c){char b[2]={char('A'+c),0};auto*l=label(win,b,48+c*145,82,140);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);}
  for(unsigned r=0;r<VISIBLE_ROWS;++r)rowLabels[r]=label(win,"",10,107+r*29,34);
  for(unsigned r=0;r<VISIBLE_ROWS;++r)for(unsigned c=0;c<crowFieldCalc::COLS;++c){
    auto*cell=button(win,"",48+c*145,104+r*29,140,26,pick,(void*)(uintptr_t)(r*crowFieldCalc::COLS+c));
    auto*l=lv_obj_get_child(cell,0);lv_obj_set_width(l,126);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);cells[r*crowFieldCalc::COLS+c]=cell;
  }
  button(win,"Prev",10,283,70,34,flip,(void*)(intptr_t)-1);button(win,"Next",84,283,70,34,flip,(void*)(intptr_t)1);
  pageLabel=label(win,"",160,291,124);
  pathField=fieldAt("/Spreadsheet.csv",285,282,285,36,storage::PATH-1);lv_textarea_set_text(pathField,data->path[0]?data->path:"/Spreadsheet.csv");
  button(win,"Load",578,282,100,36,load);button(win,"Save",686,282,100,36,save);button(win,"New",794,282,130,36,fresh);
  status=label(win,"12 rows × 6 columns. Basic arithmetic, references, SUM, AVG/AVERAGE. Save CSV.",10,323,918);
  addKeyboard(field,350,162);bindField(pathField);select(0);
}
}
namespace recorderUI {
static void record(lv_event_t*){
  if(!CROW_FIELD_RECORDER){say("PDM capture driver unavailable in this Arduino build.");return;}
  if(!idle())return;
  if(crowSound::playing.load()||crowSound::radioActive.load()||crowSound::doomActive.load()){say("Stop playback first.");return;}
  if(submitJob(Job::Record,"Starting microphone..."))networkLabel(recordInfo,"Recording to Ext Disk");
}
static void stopRecord(lv_event_t*){if(phase.load()==Phase::Working&&job==Job::Record){stop.store(true);say("Stopping and finalising WAV...");}}
static void player(lv_event_t*){if(idle()){if(crowPackage::enabled(13))crowPlayer::open();else say("Enable Player in Package Manager.");}}
static void tick(){
  bool active=phase.load()==Phase::Working&&job==Job::Record;
  netDisable(jobButton,active||!CROW_FIELD_RECORDER);netDisable(stopButton,!active);
  if(active){
    char b[128];snprintf(b,sizeof(b),"%.1f / 60 seconds   |   Peak %u%%",double(samples.load())/RATE,(unsigned)(peak.load()*100/32768));
    networkLabel(recordInfo,b);lv_obj_set_width(meter,(int)(peak.load()*760/32768)+1);
  }
}
static void open(){
  label(win,"Voice recorder",15,44,890,&lv_font_montserrat_24);
  label(win,"16 kHz / 16-bit mono WAV. Maximum 60 seconds per recording.",15,80,900);
  recordInfo=label(win,"Ready",15,130,900,&lv_font_montserrat_16);
  auto*b=crowApps::box(win,15,169,762,24,0xEEEEEE);lv_obj_set_style_pad_all(b,0,0);
  meter=crowApps::box(b,1,1,1,20,0x202020);lv_obj_set_style_border_width(meter,0,0);
  jobButton=button(win,"Record",15,230,190,54,record);stopButton=button(win,"Stop & save",215,230,210,54,stopRecord);
  button(win,"Open Player",437,230,190,54,player);
  label(win,"Files are named Recording0001.wav, Recording0002.wav, etc. Stop & save or close this window to finish.",15,310,890);
  status=label(win,CROW_FIELD_RECORDER?"Mount Ext Disk and stop other audio before recording.":"Microphone driver unavailable.",15,382,890);
  if(data->lastWave[0])networkLabel(recordInfo,data->lastWave);
  tick();
}
}
namespace observeUI {
static void append(char*&p,size_t &remain,const char *s){
  if(remain<2)return;int n=snprintf(p,remain,"%s",s);if(n<0)return;
  size_t used=(size_t)n>=remain?remain-1:size_t(n);p+=used;remain-=used;
}
static void renderMonitor(){
  auto &d=*observations;char line[256];char *p=displayText;size_t remain=DISPLAY_CAP;*p=0;
  snprintf(line,sizeof(line),"%lu packets | %lu adverts | %lu unparsed | %u retained", (unsigned long)d.total,(unsigned long)d.adverts,(unsigned long)d.invalid,d.packets);
  networkLabel(detail,line);
  for(unsigned i=0;i<d.packets;++i){
    unsigned index=(d.head+crowObserve::PACKET_CAP-1-i)%crowObserve::PACKET_CAP;auto&q=d.packet[index];
    if(q.valid)snprintf(line,sizeof(line),"%5lus ago | %-11s | %3u B | %4.0f dBm | %4.1f dB | %u hops, %uB path | route %u\n",(unsigned long)((millis()-q.heard)/1000),crowObserve::packetType(q.type),q.len,q.rssi,q.snr,q.hops,q.width,q.route);
    else snprintf(line,sizeof(line),"%5lus ago | Raw/unparsed | %u B | %.0f dBm | %.1f dB\n",(unsigned long)((millis()-q.heard)/1000),q.len,q.rssi,q.snr);
    append(p,remain,line);
  }
  if(!d.packets)append(p,remain,"Waiting for received radio packets...");
  networkLabel(listText,displayText);
  say(mesh::ui.ready?"RX only observation. RSSI and SNR are the last radio hop; no delivery guarantee.":"LoRa not ready. Enable it in LoRa Settings.");
}
static void renderMap(){
  auto &d=*observations;char line[200];char*p=displayText;size_t remain=DISPLAY_CAP;*p=0;
  int32_t minLat=90000001,maxLat=-90000001,minLon=180000001,maxLon=-180000001;unsigned located=0;
  for(unsigned i=0;i<d.nodes;++i){auto&a=d.node[i];if(a.located){if(a.lat<minLat)minLat=a.lat;if(a.lat>maxLat)maxLat=a.lat;if(a.lon<minLon)minLon=a.lon;if(a.lon>maxLon)maxLon=a.lon;++located;}}
  double latSpan=located?double(maxLat)-minLat:0,lonSpan=located?double(maxLon)-minLon:0;
  for(unsigned i=0;i<crowObserve::NODE_CAP;++i){
    auto*m=markers[i];if(!m)continue;
    if(i>=d.nodes||!d.node[i].located){lv_obj_add_flag(m,LV_OBJ_FLAG_HIDDEN);continue;}
    auto&a=d.node[i];lv_obj_remove_flag(m,LV_OBJ_FLAG_HIDDEN);
    int x=lonSpan>0?14+int(438*(double(a.lon)-minLon)/lonSpan):233;
    int y=latSpan>0?14+int(318*(double(maxLat)-a.lat)/latSpan):173;
    lv_obj_set_pos(m,x,y);
  }
  for(unsigned i=0;i<d.nodes;++i){
    auto&a=d.node[i];
    if(a.located)snprintf(line,sizeof(line),"%u. %s\n%.5f, %.5f | %.0f dBm | %.1f dB\n%u hops · %lus ago\n\n",i+1,a.name,a.lat/1e6,a.lon/1e6,a.rssi,a.snr,a.hops,(unsigned long)((millis()-a.heard)/1000));
    else snprintf(line,sizeof(line),"%u. %s (no coordinates)\n%.0f dBm | %.1f dB | %u hops\n\n",i+1,a.name,a.rssi,a.snr,a.hops);
    append(p,remain,line);
  }
  if(!d.nodes)append(p,remain,"Waiting for MeshCore advertisements...");
  networkLabel(listText,displayText);
  snprintf(line,sizeof(line),"%u nodes | %u with locations | north up",d.nodes,located);networkLabel(detail,line);
  say(!mesh::ui.ready?"LoRa not ready. Enable it in LoRa Settings.":"Offline coordinate plot; advertised positions are unverified. RX metrics are last-hop.");
}
static void tick(bool force=false){
  if(!observations||!displayText)return;uint32_t now=millis();
  if(!force&&uint32_t(now-lastObserve)<1000)return;
  lastObserve=now;
  if(!crowObserve::snapshot(*observations))return;
  if(!force&&observations->sequence==rendered&&uint32_t(now-lastRender)<5000)return;
  rendered=observations->sequence;lastRender=now;
  if(current==App::Map)renderMap();else renderMonitor();
}
static void open(){
  bool ok=crowObserve::start();
  observations=static_cast<crowObserve::Data*>(heap_caps_malloc(sizeof(crowObserve::Data),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  displayText=static_cast<char*>(heap_caps_malloc(DISPLAY_CAP,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  detail=label(win,"Waiting for packets...",10,39,915,&lv_font_montserrat_16);
  status=label(win,"",10,476,915);
  if(!ok||!observations||!displayText){say("Not enough PSRAM for passive radio observations.");return;}
  if(current==App::Map){
    plot=crowApps::box(win,10,68,480,348,0xF1F1F1);lv_obj_set_style_pad_all(plot,0,0);
    for(unsigned i=1;i<5;++i){auto*v=crowApps::box(plot,i*96,0,1,348,0xCCCCCC);lv_obj_set_style_border_width(v,0,0);auto*h=crowApps::box(plot,0,i*69,480,1,0xCCCCCC);lv_obj_set_style_border_width(h,0,0);}
    for(unsigned i=0;i<crowObserve::NODE_CAP;++i){char b[8];snprintf(b,sizeof(b),"%u",i+1);auto*m=label(plot,b,0,0,24,&lv_font_montserrat_12);lv_obj_set_style_text_align(m,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_color(m,lv_color_white(),0);lv_obj_set_style_bg_color(m,lv_color_hex(0x202020),0);lv_obj_set_style_bg_opa(m,LV_OPA_COVER,0);lv_obj_set_style_radius(m,3,0);lv_obj_add_flag(m,LV_OBJ_FLAG_HIDDEN);markers[i]=m;}
    listPanel=scrollText(500,68,424,348,listText);
    label(win,"Longitude →   /   Latitude ↑",12,420,480);
  }else listPanel=scrollText(10,68,914,396,listText);
  tick(true);
}
}
static void complete(){
  Job finished=job;bool ok=data&&data->ok;
  if(ok&&(finished==Job::WriteBook||finished==Job::WriteSheet||finished==Job::Record)){++storage::musicRevision;storage::dirty=true;}
  if(finished==Job::ReadBook){bookLoaded=true;if(ok){bookDirty=false;selected=-1;page=0;}}
  if(finished==Job::WriteBook&&ok)bookDirty=false;
  if(finished==Job::ReadSheet&&ok){sheetDirty=false;page=0;sheetSelected=0;}
  if(finished==Job::WriteSheet&&ok)sheetDirty=false;
  phase.store(Phase::Idle);
  if(!win)return;
  // The only Field Apps window cannot switch while a job is in progress.
  if(current==App::Find&&finished==Job::Find)findUI::render();
  if(current==App::Contacts&&(finished==Job::ReadBook||finished==Job::WriteBook)){contactUI::render();if(ok&&finished==Job::ReadBook)contactUI::fields(nullptr);}
  if(current==App::Sheet&&finished==Job::ReadSheet&&ok)sheetUI::select(0);
  if(current==App::Recorder&&finished==Job::Record){
    networkLabel(recordInfo,ok?data->lastWave:"Recording stopped");lv_obj_set_width(meter,1);recorderUI::tick();
  }
  say(data->message);
}
static void tick(lv_timer_t*){
  if(phase.load()==Phase::Done)complete();
  if(!win)return;
  if(keysShown&&!crowInput::enabled)showKeys(false);
  if(current==App::Map||current==App::Monitor)observeUI::tick();
  if(current==App::Recorder)recorderUI::tick();
  if(current==App::Find&&jobButton)netDisable(jobButton,!idle());
}
static void open(App a){
  if(win&&current==a){set_active(win);return;}
  if(!idle()){if(win){set_active(win);say("Wait for the current Field Apps operation to finish.");}return;}
  if(win){lv_obj_del(win);}
  current=a;selected=-1;page=0;confirmCode=0;rendered=UINT32_MAX;
  win=make_window(appName(a),40,5,944,536);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  if(a==App::Map||a==App::Monitor){observeUI::open();return;}
  if(!ensure()){status=label(win,"Not enough PSRAM for this application.",10,50,918);return;}
  switch(a){case App::Find:findUI::open();break;case App::Contacts:contactUI::open();break;case App::Sheet:sheetUI::open();break;case App::Recorder:recorderUI::open();break;default:break;}
}
static void startUi(){lv_timer_create(tick,350,nullptr);}
} // namespace crowFieldApps
