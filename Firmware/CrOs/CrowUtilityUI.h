#pragma once
#include "CrowUtilityEngine.h"
namespace crowUtilityUI {
using crowUtility::Job;
using crowUtility::Phase;
enum class Owner:uint8_t{None,Disk,Net,Ftp};
static Owner owner=Owner::None;
static bool start(Owner who,lv_obj_t*status){
  if(!crowUtility::launch()){networkLabel(status,"Could not start utility worker. Close other apps and retry.");return false;}
  owner=who;networkLabel(status,"Working...");return true;
}
static bool alloc(Job j,lv_obj_t*status){
  if(crowUtility::allocate(j))return true;
  networkLabel(status,j>=Job::Info&&!uiConnected?"Connect Wi-Fi first.":crowUtility::busy()?"Another utility is working.":crowUtility::sdJob(j)&&!storage::ui.mounted?"Mount Ext Disk first.":"Utility unavailable. Wait for disk/network activity or free internal RAM.");return false;
}
static lv_obj_t* label(lv_obj_t*p,const char*s,int x,int y,int w,const lv_font_t*f=&lv_font_montserrat_14){return crowSuite::label(p,s,x,y,w,f);}
static lv_obj_t* button(lv_obj_t*p,const char*s,int x,int y,int w,int h,lv_event_cb_t cb,void*arg=nullptr){return netButton(p,s,x,y,w,h,cb,arg);}
static void setButton(lv_obj_t*b,const char*s){if(b)networkLabel(lv_obj_get_child(b,0),s);}
static void cleanRow(lv_obj_t*b,int w){auto*l=lv_obj_get_child(b,0);lv_obj_set_width(l,w-14);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_align(l,LV_ALIGN_LEFT_MID,5,0);}
static void show(lv_obj_t*b,bool visible){if(!b)return;if(visible)lv_obj_remove_flag(b,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(b,LV_OBJ_FLAG_HIDDEN);}
struct Keys {
  lv_obj_t *pad=nullptr,*toggle=nullptr,*target=nullptr,*parent=nullptr;
  bool visible=false;int x=0,y=0,w=0,h=0;
  void bind(lv_obj_t*f){
    if(!target)target=f;
    lv_obj_add_event_cb(f,focus,LV_EVENT_FOCUSED,this);lv_obj_add_event_cb(f,focus,LV_EVENT_PRESSED,this);
  }
  static void focus(lv_event_t*e){
    auto*k=(Keys*)lv_event_get_user_data(e);k->target=(lv_obj_t*)lv_event_get_target(e);
    if(crowInput::enabled)k->display(true);
  }
  static void clicked(lv_event_t*e){auto*k=(Keys*)lv_event_get_user_data(e);k->display(!k->visible);}
  void setup(lv_obj_t*p,int xx,int yy,int ww,int hh,int bx,int by){
    parent=p;x=xx;y=yy;w=ww;h=hh;toggle=button(p,"Keyboard",bx,by,108,34,clicked,this);
  }
  void display(bool on){
#if LV_USE_KEYBOARD
    if(on&&crowInput::enabled&&target&&parent){
      if(!pad)pad=crowSuite::keyboard(parent,target,x,y,w,h);
      lv_keyboard_set_textarea(pad,target);lv_obj_move_foreground(pad);show(pad,true);visible=true;
    }else{show(pad,false);visible=false;}
    setButton(toggle,visible?"Hide keys":"Keyboard");
#else
    (void)on;
#endif
  }
  void update(){if(visible&&!crowInput::enabled)display(false);}
};

namespace disk {
struct Page {
  storage::Entry rows[8];char directory[crowUtility::P]="/",editPath[crowUtility::P]{},original[crowUtility::CAP+1]{},confirmPath[crowUtility::P]{};
  unsigned count=0,offset=0;bool more=false,mounted=false,partition=false,newFile=false,refresh=false,transferNotice=false;uint64_t total=0,freeBytes=0;uint32_t confirmAt=0;
};
static Page *page=nullptr;
static lv_obj_t *win=nullptr,*status=nullptr,*path=nullptr,*capacity=nullptr,*name=nullptr,*editor=nullptr,*editLabel=nullptr,*listing[8]{},*pageLabel=nullptr;
static lv_obj_t *mountBtn=nullptr,*initBtn=nullptr,*upBtn=nullptr,*refreshBtn=nullptr,*prevBtn=nullptr,*nextBtn=nullptr,*openBtn=nullptr,*newBtn=nullptr,*mkdirBtn=nullptr,*renameBtn=nullptr,*removeBtn=nullptr,*saveBtn=nullptr,*discardBtn=nullptr;
static Keys keys;
static int selected=-1;
static unsigned diskMask=0,seenTransfer=0;
static bool diskMulti=false;
static void (*fileDetails)(bool)=nullptr;
static lv_obj_t *propsBtn=nullptr,*withBtn=nullptr;
static void details(lv_event_t*e){if(fileDetails)fileDetails((uintptr_t)lv_event_get_user_data(e)!=0);}
static lv_obj_t *multiBtn=nullptr,*copyBtn=nullptr,*cutBtn=nullptr,*pasteBtn=nullptr;
static bool active(){return (owner==Owner::Disk&&crowUtility::busy())||storage::transferActive();}
static unsigned chosen(){return diskMulti?diskMask:(selected>=0?1u<<selected:0);}
static void multi(lv_event_t*){if(!active()){diskMulti=!diskMulti;diskMask=selected>=0?1u<<selected:0;selected=-1;}}

static bool dirty(){return page&&page->editPath[0]&&(page->newFile||strcmp(page->original,lv_textarea_get_text(editor)));}
static void say(const char*s){networkLabel(status,s);}
static bool guard(){if(!page||active())return false;if(dirty()){say("Save or Discard the current note first.");return false;}return true;}
static bool selectedPath(char*out){return selected>=0&&(unsigned)selected<page->count&&storage::childPath(out,crowUtility::P,page->directory,page->rows[selected].name);}
static void render(){
  if(!win||!page)return;char buf[330];
  snprintf(buf,sizeof(buf),"INT Disk  %s",page->directory);networkLabel(path,buf);
  if(page->mounted)snprintf(buf,sizeof(buf),"%.2f MiB free / %.2f MiB total",page->freeBytes/1048576.0,page->total/1048576.0);
  else snprintf(buf,sizeof(buf),"%s",page->partition?"Not mounted":"No filesystem mounted");
  networkLabel(capacity,buf);
  snprintf(buf,sizeof(buf),"%u–%u%s",page->count?page->offset+1:0,page->offset+page->count,page->more?" +":"");networkLabel(pageLabel,buf);
  for(unsigned i=0;i<8;++i){
    bool have=i<page->count;
    if(have){auto&e=page->rows[i];if(e.directory)snprintf(buf,sizeof(buf),"[Folder]  %s",e.name);else snprintf(buf,sizeof(buf),"%s  (%llu B)",e.name,(unsigned long long)e.size);setButton(listing[i],buf);}
    show(listing[i],have);if(diskMulti?(diskMask&(1u<<i)):(int)i==selected)lv_obj_add_state(listing[i],LV_STATE_CHECKED);else lv_obj_clear_state(listing[i],LV_STATE_CHECKED);
    netDisable(listing[i],active());
  }
  networkLabel(editLabel,page->editPath[0]?page->editPath:"No note open");
  bool busy=active(),ready=page->mounted&&!busy,have=ready&&selected>=0&&(unsigned)selected<page->count;
  netDisable(mountBtn,busy||page->mounted);netDisable(initBtn,busy||page->mounted||!page->partition);
  netDisable(upBtn,!ready||!strcmp(page->directory,"/"));netDisable(refreshBtn,!ready);
  netDisable(prevBtn,!ready||!page->offset);netDisable(nextBtn,!ready||!page->more);
  netDisable(multiBtn,!ready);setButton(multiBtn,diskMulti?"Single":"Multi");
  netDisable(copyBtn,!ready||!chosen()||storage::blocked());netDisable(cutBtn,!ready||!chosen()||storage::blocked());
  netDisable(pasteBtn,!ready||!storage::clipCount||storage::blocked());
  snprintf(buf,sizeof(buf),"Paste (%u)",storage::clipCount);setButton(pasteBtn,buf);
  netDisable(propsBtn,!have||diskMulti);netDisable(withBtn,!have||diskMulti||page->rows[selected].directory);
  netDisable(openBtn,!have||diskMulti);netDisable(newBtn,!ready);netDisable(mkdirBtn,!ready);
  netDisable(renameBtn,!have);netDisable(removeBtn,!have);netDisable(saveBtn,!ready||!page->editPath[0]||!dirty());
  netDisable(discardBtn,busy||!page->editPath[0]);netDisable(editor,busy||!page->editPath[0]);netDisable(name,busy);
  keys.update();
}
static bool job(Job j,const char*target=nullptr,unsigned offset=0,const char*other=nullptr,const char*text=nullptr,bool create=false){
  if(!alloc(j,status))return false;
  auto&q=crowUtility::work->request;q.offset=offset;q.create=create;
  storage::copy(q.path,sizeof(q.path),target);storage::copy(q.other,sizeof(q.other),other);storage::copy(q.text,sizeof(q.text),text);
  keys.display(false);bool ok=start(Owner::Disk,status);render();return ok;
}
static void refresh(lv_event_t*){if(guard()&&page->mounted)job(Job::List,page->directory,page->offset);}
static void mount(lv_event_t*){if(guard())job(Job::Mount);}
static void init(lv_event_t*){
  if(!guard()||page->mounted||!page->partition)return;
  if(strcmp(lv_textarea_get_text(name),"ERASE INT")){say("Initialise erases the existing INT Disk filesystem. Type ERASE INT into Filename, then tap Initialise.");return;}
  job(Job::Format,nullptr,0,nullptr,"ERASE INT");
}
static void up(lv_event_t*){char p[crowUtility::P];if(guard()&&storage::parentOf(p,sizeof(p),page->directory))job(Job::List,p);}
static void flip(lv_event_t*e){if(!guard())return;int n=int(page->offset)+(int)(intptr_t)lv_event_get_user_data(e)*8;if(n>=0)job(Job::List,page->directory,n);}
static void pick(lv_event_t*e){
  if(!page||active())return;unsigned n=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(n>=page->count)return;
  if(diskMulti){diskMask^=1u<<n;selected=-1;render();return;}
  selected=n;page->confirmPath[0]=0;lv_textarea_set_text(name,page->rows[n].name);render();
}
static void openSelected(lv_event_t*){
  char p[crowUtility::P];if(!guard()||!selectedPath(p))return;
  if(page->rows[selected].directory)job(Job::List,p);
  else if(storage::isText(p))job(Job::Read,p);else say("Use Ext Disk for media. INT Disk editor supports text files.");
}
static bool named(char*out,bool text=false){
  const char*s=lv_textarea_get_text(name);char filename[storage::NAME+1];
  if(!storage::validName(s)||!strncmp(s,".cros-",6)){say("Enter a valid filename.");return false;}
  if(text&&!storage::isText(s)){if(strlen(s)+4>storage::NAME){say("Filename too long.");return false;}snprintf(filename,sizeof(filename),"%s.txt",s);s=filename;}
  if(!storage::childPath(out,crowUtility::P,page->directory,s)){say("Path too long.");return false;}return true;
}
static void newNote(lv_event_t*){
  char p[crowUtility::P];if(!guard()||!named(p,true))return;
  storage::copy(page->editPath,sizeof(page->editPath),p);page->original[0]=0;page->newFile=true;lv_textarea_set_text(editor,"");say("New note: type text, then Save. Existing files will not be overwritten.");render();
}
static void mkdirCb(lv_event_t*){char p[crowUtility::P];if(guard()&&named(p))job(Job::Mkdir,p);}
static void renameCb(lv_event_t*){char p[crowUtility::P],q[crowUtility::P];if(guard()&&selectedPath(p)&&named(q))job(Job::Rename,p,0,q);}
static void removeCb(lv_event_t*){
  char p[crowUtility::P];if(!guard()||!selectedPath(p))return;
  if(page->editPath[0]){say("Close the note before moving files to Trash.");return;}
  if(!storage::transferPath(p,true)){say("Protected or invalid path.");return;}
  if(strcmp(page->confirmPath,p)||uint32_t(millis()-page->confirmAt)>5000){storage::copy(page->confirmPath,sizeof(page->confirmPath),p);page->confirmAt=millis();say("Tap Trash again within 5 seconds to move the selected item to Trash.");return;}
  page->confirmPath[0]=0;if(!storage::blocked()&&storage::queueTrash(storage::Action::TrashMove,true,p))say("Moving to Trash...");else say("Disk busy. Try again shortly.");render();
}
static void save(lv_event_t*){
  if(!page||active()||!page->editPath[0]||!dirty())return;
  const char*t=lv_textarea_get_text(editor);if(strlen(t)>crowUtility::CAP){say("Text limit is 4096 UTF-8 bytes.");return;}
  job(Job::Write,page->editPath,0,nullptr,t,page->newFile);
}
static void discard(lv_event_t*){
  if(!page||active())return;
  page->editPath[0]=page->original[0]=0;page->newFile=false;lv_textarea_set_text(editor,"");say("Note closed.");render();
}
static void clip(lv_event_t*e){
  if(!guard()||!page->mounted)return;
  bool cut=(uintptr_t)lv_event_get_user_data(e)!=0;
  if(storage::clipboardSet(true,cut,page->directory,page->rows,page->count,chosen()))say("Clipboard ready. Open the destination and tap Paste.");
  else say("Close the note and select files (folders: Cut only).");
  render();
}
static void paste(lv_event_t*){
  if(!guard()||!page->mounted)return;
  if(storage::clipboardPaste(true,page->directory))say("Transferring files...");
  else say("Cannot paste. Close notes and check both disks.");
  render();
}
static void removed(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(page){heap_caps_free(page);page=nullptr;}win=status=path=capacity=name=editor=editLabel=pageLabel=nullptr;keys={};selected=-1;diskMulti=false;diskMask=0;multiBtn=copyBtn=cutBtn=pasteBtn=propsBtn=withBtn=nullptr;
}
static void closeCb(lv_event_t*){
  if(active()){say("Wait for disk activity to finish.");return;}
  if(dirty()){say("Save or Discard the note before closing INT Disk.");return;}
  if(win)lv_obj_del(win);
}
static void open(){
  if(win){set_active(win);return;}
  void*p=heap_caps_malloc(sizeof(Page),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!p)return;page=new(p)Page{};
  win=make_window_with_close("INT Disk",25,5,974,536,closeCb);lv_obj_add_event_cb(win,removed,LV_EVENT_DELETE,nullptr);
  mountBtn=button(win,"Mount",10,39,85,34,mount);initBtn=button(win,"Initialise",101,39,110,34,init);
  upBtn=button(win,"Up",217,39,62,34,up);refreshBtn=button(win,"Refresh",285,39,91,34,refresh);
  path=label(win,"INT Disk /",387,43,436);keys.setup(win,10,278,930,199,837,39);
  for(unsigned i=0;i<8;++i){listing[i]=button(win,"",10,82+i*35,405,32,pick,(void*)(uintptr_t)i);cleanRow(listing[i],405);}
  prevBtn=button(win,"Previous",10,368,115,34,flip,(void*)(intptr_t)-1);pageLabel=label(win,"",137,377,135);
  nextBtn=button(win,"Next",276,368,139,34,flip,(void*)(intptr_t)1);
  openBtn=button(win,"Open",10,408,125,38,openSelected);propsBtn=button(win,"Properties",141,408,134,38,details,(void*)0);withBtn=button(win,"Open With",281,408,134,38,details,(void*)1);capacity=label(win,"",10,454,405);
  name=crowSuite::field(win,"Filename / folder name",425,82,520,38,255);keys.bind(name);
  newBtn=button(win,"New text",425,126,124,34,newNote);mkdirBtn=button(win,"New folder",555,126,130,34,mkdirCb);
  renameBtn=button(win,"Rename",691,126,122,34,renameCb);removeBtn=button(win,"Trash",819,126,126,34,removeCb);
  label(win,"Text editor",425,172,115);editLabel=label(win,"No note open",542,172,400);
  lv_label_set_long_mode(editLabel,LV_LABEL_LONG_DOT);
  editor=crowSuite::field(win,"Select a text file or create a new note",425,195,520,209,crowUtility::CAP,false,true);keys.bind(editor);
  saveBtn=button(win,"Save",425,411,254,36,save);discardBtn=button(win,"Discard / Close note",686,411,259,36,discard);
  multiBtn=button(win,"Multi",425,452,112,34,multi);
  copyBtn=button(win,"Copy",543,452,112,34,clip,(void*)0);
  cutBtn=button(win,"Cut",661,452,112,34,clip,(void*)1);
  pasteBtn=button(win,"Paste (0)",779,452,166,34,paste);
  seenTransfer=storage::transferSerial;
  status=label(win,"Mounting INT Disk without formatting...",10,490,930);
  render();job(Job::Mount);
}
static void complete(const crowUtility::Request&q,const crowUtility::Result&r){
  if(!win||!page)return;
  page->mounted=r.mounted;page->partition=r.partition;page->total=r.total;page->freeBytes=r.freeBytes;say(r.message);
  if(!r.ok)return;
  if(q.job==Job::Mount||q.job==Job::Format){page->refresh=true;page->offset=0;}
  else if(q.job==Job::List){page->count=r.count;page->offset=r.offset;page->more=r.more;memcpy(page->rows,r.entries,sizeof(page->rows));storage::copy(page->directory,sizeof(page->directory),r.path);selected=-1;diskMask=0;if(page->transferNotice){page->transferNotice=false;say(storage::transferMessage);}}
  else if(q.job==Job::Read){storage::copy(page->editPath,sizeof(page->editPath),r.path);storage::copy(page->original,sizeof(page->original),r.text);page->newFile=false;lv_textarea_set_text(editor,r.text);}
  else if(q.job==Job::Write){storage::copy(page->original,sizeof(page->original),q.text);page->newFile=false;page->refresh=true;}
  else if(r.changed){page->refresh=true;page->offset=0;if(page->editPath[0]){page->editPath[0]=page->original[0]=0;page->newFile=false;lv_textarea_set_text(editor,"");}}
}
static void tick(){
  if(!win||!page)return;
  if(seenTransfer!=storage::transferSerial){
    seenTransfer=storage::transferSerial;
    if(storage::transferIntAffected){
      say(storage::transferMessage);page->refresh=true;page->transferNotice=true;page->offset=0;diskMask=0;selected=-1;
    }
  }
  render();
  if(page->refresh&&!crowUtility::busy()){page->refresh=false;job(Job::List,page->directory,page->offset);}
}
} // disk

namespace task {
static lv_obj_t *win=nullptr,*status=nullptr,*metrics=nullptr,*services=nullptr,*entries[8]{},*pageText=nullptr,*focusBtn=nullptr,*closeBtn=nullptr;
static unsigned page=0;static int selected=-1,slots[8]{};
static uint32_t prior=0,last=0;
static void pick(lv_event_t*e){unsigned n=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(n<8&&slots[n]>=0){selected=slots[n];last=0;}}
static void flip(lv_event_t*e){int p=int(page)+(int)(intptr_t)lv_event_get_user_data(e);if(p>=0)page=p;selected=-1;last=0;}
static void focus(lv_event_t*){if(prior==crowWindows::revision&&selected>=0&&crowWindows::items[selected].win)set_active(crowWindows::items[selected].win);}
static void closeSelected(lv_event_t*){
  if(prior!=crowWindows::revision||selected<0)return;auto*w=crowWindows::items[selected].win;
  if(w==win)return;
  bool ok=w&&crowWindows::requestClose(w);networkLabel(status,ok?"Normal close requested. Unsaved apps may prompt; workers may take time to stop.":"This window cannot be closed from Task Manager.");last=0;
}
static void stopPlayer(lv_event_t*){networkLabel(status,crowPlayer::issue(crowPlayer::Action::Stop)?"Player stop requested.":"Player idle or busy. Try again shortly.");}
static void stopRadio(lv_event_t*){crowRadio::stop();networkLabel(status,"Radio stop requested.");}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=status=metrics=services=pageText=focusBtn=closeBtn=nullptr;selected=-1;page=0;}}
static void render(){
  if(!win)return;
  if(prior!=crowWindows::revision){prior=crowWindows::revision;selected=-1;last=0;}
  if(last&&millis()-last<750)return;last=millis();
  unsigned count=0;for(auto&i:crowWindows::items)count+=i.win!=nullptr;
  unsigned pages=(count+7)/8;if(!pages)pages=1;if(page>=pages)page=pages-1;
  for(auto&s:slots)s=-1;unsigned k=0,n=0;
  for(unsigned i=0;i<sizeof(crowWindows::items)/sizeof(crowWindows::items[0]);++i)if(crowWindows::items[i].win){if(k++<page*8)continue;if(n==8)break;slots[n++]=i;}
  char b[280];for(unsigned i=0;i<8;++i){bool have=slots[i]>=0;show(entries[i],have);if(have){auto&item=crowWindows::items[slots[i]];snprintf(b,sizeof(b),"%s%s",item.title,item.win==g_active_window?"  [Active]":"");setButton(entries[i],b);}if(slots[i]>=0&&slots[i]==selected)lv_obj_add_state(entries[i],LV_STATE_CHECKED);else lv_obj_clear_state(entries[i],LV_STATE_CHECKED);}
  snprintf(b,sizeof(b),"%u windows | %u / %u",count,page+1,pages);networkLabel(pageText,b);
  auto kib=[](uint32_t n){return (unsigned long)(n/1024);};
  snprintf(b,sizeof(b),"Internal free: %lu KiB\nLargest block: %lu KiB\nDMA free: %lu KiB\nLargest DMA: %lu KiB\nPSRAM free: %.2f MiB",
    kib(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),kib(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
    kib(heap_caps_get_free_size(MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL)),kib(heap_caps_get_largest_free_block(MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL)),
    heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1048576.0);networkLabel(metrics,b);
  snprintf(b,sizeof(b),"Wi-Fi: %s\nLoRa: %s\nPlayer: %s\nRadio: %s\nSD lease: %s\nUtility job: %s",uiConnected?"Connected":"Offline",mesh::ui.ready?"Ready":"Off",storage::musicLease.load()?"Active":"Idle",crowSound::radioActive.load()?"Active":"Idle",storage::appLease.load()?"Held":"Free",crowUtility::busy()?"Working":"Idle");networkLabel(services,b);
  bool have=selected>=0&&crowWindows::items[selected].win;netDisable(focusBtn,!have);netDisable(closeBtn,!have||crowWindows::items[selected].win==win||!crowWindows::items[selected].close);
}
static void open(){
  if(win){set_active(win);return;}win=make_window("Task Manager",110,33,804,480);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  label(win,"Open windows",10,39,430,&lv_font_montserrat_16);label(win,"Memory",461,39,305,&lv_font_montserrat_16);
  for(unsigned i=0;i<8;++i){entries[i]=button(win,"",10,65+i*36,432,32,pick,(void*)(uintptr_t)i);cleanRow(entries[i],432);}
  button(win,"Previous",10,357,100,34,flip,(void*)(intptr_t)-1);pageText=label(win,"",120,365,205);button(win,"Next",338,357,104,34,flip,(void*)(intptr_t)1);
  focusBtn=button(win,"Switch to",10,398,212,36,focus);closeBtn=button(win,"Close window",230,398,212,36,closeSelected);
  metrics=label(win,"",461,70,317);label(win,"Background services",461,204,310,&lv_font_montserrat_16);services=label(win,"",461,232,317);
  button(win,"Stop Player",461,376,153,38,stopPlayer);button(win,"Stop Radio",620,376,153,38,stopRadio);
  status=label(win,"Close uses each app's normal close action; no forced task deletion.",10,441,766,&lv_font_montserrat_12);last=0;render();
}
} // task

namespace packages {
static lv_obj_t *win=nullptr,*status=nullptr,*rows[8]{},*heading=nullptr,*backBtn=nullptr,*enableBtn=nullptr,*disableBtn=nullptr,*extBtn=nullptr;
static int suite=-1;
static void render(){
  if(!win)return;
  char b[160];
  if(suite<0){
    networkLabel(heading,"Built-in Suites");
    show(backBtn,false);show(enableBtn,false);show(disableBtn,false);show(extBtn,true);
    for(unsigned i=0;i<8;++i){
      bool have=i<crowPackage::SUITE_COUNT;show(rows[i],have);netDisable(rows[i],false);
      if(have){
        const auto&s=crowPackage::suites[i];
        unsigned opt=crowPackage::optionalCount(i),on=crowPackage::optionalEnabled(i),core=s.count-opt;
        if(core)snprintf(b,sizeof(b),"%s  |  %u/%u optional + %u core",s.name,on,opt,core);
        else snprintf(b,sizeof(b),"%s  |  %u/%u enabled",s.name,on,opt);
        setButton(rows[i],b);
      }
    }
  }else{
    const auto&s=crowPackage::suites[suite];
    unsigned opt=crowPackage::optionalCount(suite),on=crowPackage::optionalEnabled(suite);
    snprintf(b,sizeof(b),"%s  (%u/%u optional enabled)",s.name,on,opt);networkLabel(heading,b);
    show(backBtn,true);show(enableBtn,true);show(disableBtn,true);show(extBtn,false);
    netDisable(enableBtn,on==opt);netDisable(disableBtn,on==0);
    for(unsigned i=0;i<8;++i){
      bool have=i<s.count;show(rows[i],have);netDisable(rows[i],false);
      if(!have)continue;
      unsigned id=s.ids[i];const auto*item=crowFolder::app(id);
      bool core=crowPackage::index(id)<0;
      snprintf(b,sizeof(b),"%s  |  %s",item?item->name:"Unknown app",core?"Core - always enabled":crowPackage::enabled(id)?"Enabled":"Disabled");
      setButton(rows[i],b);netDisable(rows[i],core);
    }
  }
}
static void saved(bool ok){
  if(ok){crowFolder::refresh();networkLabel(status,"Saved. Running apps remain open. No firmware or files removed.");}
  else networkLabel(status,"Could not save package settings.");
  render();
}
static void toggle(lv_event_t*e){
  unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(suite<0){
    if(i>=crowPackage::SUITE_COUNT)return;
    suite=(int)i;networkLabel(status,"Tap an app to toggle it, or enable/disable the entire optional Suite.");render();return;
  }
  const auto&s=crowPackage::suites[suite];if(i>=s.count)return;
  unsigned id=s.ids[i];if(crowPackage::index(id)<0){networkLabel(status,"This core app is always available.");return;}
  saved(crowPackage::set(id,!crowPackage::enabled(id)));
}
static void all(lv_event_t*e){
  if(suite<0)return;
  bool on=(uintptr_t)lv_event_get_user_data(e)!=0;
  saved(crowPackage::setSuite((unsigned)suite,on));
}
static void back(lv_event_t*){
  suite=-1;networkLabel(status,"Open a Suite to manage its optional apps. Core apps remain available.");render();
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)==win){win=status=heading=backBtn=enableBtn=disableBtn=extBtn=nullptr;suite=-1;for(auto&r:rows)r=nullptr;}
}
static void open(){
  if(win){set_active(win);return;}
  suite=-1;win=make_window("Package Manager",165,28,694,490);
  lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  heading=label(win,"Built-in Suites",10,47,534,&lv_font_montserrat_16);
  backBtn=button(win,"Back",554,39,112,35,back);
  // Eight fixed rows preserve compact, deterministic memory usage.
  for(unsigned i=0;i<8;++i){
    rows[i]=button(win,"",10,83+i*37,656,33,toggle,(void*)(uintptr_t)i);
    cleanRow(rows[i],656);
  }
  enableBtn=button(win,"Enable Suite",10,385,324,36,all,(void*)1);
  disableBtn=button(win,"Disable optional apps",342,385,324,36,all,nullptr);
  extBtn=button(win,"Ext Disk apps",10,385,656,36,crowCspUI::open);
  status=label(win,"Open a Suite to manage its optional apps. Core apps remain available.",10,429,656);
  render();
}
} // packages

static bool inputPort(lv_obj_t*f,unsigned&port){
  const char*s=lv_textarea_get_text(f);char*end=nullptr;long p=strtol(s,&end,10);
  if(!*s||*end||p<1||p>65535)return false;port=p;return true;
}
namespace net {
static lv_obj_t *win=nullptr,*status=nullptr,*host=nullptr,*port=nullptr,*panel=nullptr,*text=nullptr,*buttons[4]{};
static Keys keys;
static void complete(const crowUtility::Result&r){if(win){networkLabel(status,r.message);if(r.text[0])crowSuite::setReader(panel,text,r.text);}}
static void run(lv_event_t*e){
  Job j=(Job)(uintptr_t)lv_event_get_user_data(e);unsigned p=0;
  if(j!=Job::Info&&!crowSuiteNet::hostOK(lv_textarea_get_text(host))){networkLabel(status,"Enter an IPv4 address or hostname.");return;}
  if(j==Job::TCP&&!inputPort(port,p)){networkLabel(status,"Port must be 1–65535.");return;}
  if(!alloc(j,status))return;auto&q=crowUtility::work->request;storage::copy(q.host,sizeof(q.host),lv_textarea_get_text(host));q.port=p;keys.display(false);start(Owner::Net,status);
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=status=host=port=panel=text=nullptr;keys={};}}
static void closeCb(lv_event_t*){if(owner==Owner::Net&&crowUtility::busy()){crowUtility::cancelled=true;networkLabel(status,"Cancelling. Close when the job finishes.");return;}lv_obj_del(win);}
static void tick(){if(win){for(auto*b:buttons)netDisable(b,crowUtility::busy());keys.update();}}
static void open(){
  if(win){set_active(win);return;}win=make_window_with_close("Network Utility",145,44,734,462,closeCb);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  host=crowSuite::field(win,"Hostname or IPv4",10,43,480,38,95);port=crowSuite::field(win,"Port",498,43,102,38,5);lv_textarea_set_text(port,"80");
  keys.setup(win,10,220,690,191,606,45);keys.bind(host);keys.bind(port);
  const char*names[]={"Connection","DNS lookup","Ping","Test TCP port"};Job jobs[]={Job::Info,Job::DNS,Job::Ping,Job::TCP};
  for(unsigned i=0;i<4;++i)buttons[i]=button(win,names[i],10+i*177,90,171,38,run,(void*)(uintptr_t)jobs[i]);
  panel=crowSuite::reader(win,text,10,138,700,267);status=label(win,"Check Wi-Fi connection, resolve a host or test reachability.",10,416,700);
  tick();
}
} // net
namespace ftp {
static lv_obj_t *win=nullptr,*status=nullptr,*host=nullptr,*port=nullptr,*user=nullptr,*password=nullptr,*remote=nullptr,*localPath=nullptr,*panel=nullptr,*text=nullptr,*buttons[3]{},*cancelBtn=nullptr;
static Keys keys;
static uint32_t confirmAt=0,confirmHash=0;
static uint32_t fingerprint(){uint32_t h=2166136261u;for(auto*f:{host,port,user,password,remote,localPath}){for(const unsigned char*p=(const unsigned char*)lv_textarea_get_text(f);*p;++p)h=(h^*p)*16777619u;h=(h^255)*16777619u;}return h;}
static bool validLocal(const char*p){return crowUtility::cleanArg(p,crowUtility::P)&&storage::safeRelative(p)&&strcmp(p,"/")&&storage::validName(strrchr(p,'/')+1);}
static void run(lv_event_t*e){
  Job j=(Job)(uintptr_t)lv_event_get_user_data(e);unsigned p;
  const char*h=lv_textarea_get_text(host),*u=lv_textarea_get_text(user),*pw=lv_textarea_get_text(password),*r=lv_textarea_get_text(remote),*l=lv_textarea_get_text(localPath);
  if(!crowSuiteNet::hostOK(h)||!inputPort(port,p)||!crowUtility::cleanArg(u,96)||!crowUtility::cleanArg(pw,96,true)||!crowUtility::cleanArg(r,crowUtility::P)||r[0]!='/'){networkLabel(status,"Enter server, port, user and an absolute remote path (/...).");return;}
  if(j!=Job::FtpList&&(!validLocal(l)||!strcmp(r,"/"))){networkLabel(status,"Enter a remote file and a local Ext Disk file path (/folder/file).");return;}
  if(j==Job::FtpPut){uint32_t hash=fingerprint();
    if(!confirmHash||confirmHash!=hash||millis()-confirmAt>7000){confirmAt=millis();confirmHash=hash;networkLabel(status,"Upload may replace the remote file. Tap Upload again within 7 seconds to confirm.");return;}confirmHash=0;}
  if(!alloc(j,status))return;auto&q=crowUtility::work->request;
  storage::copy(q.host,sizeof(q.host),h);q.port=p;storage::copy(q.user,sizeof(q.user),u);storage::copy(q.password,sizeof(q.password),pw);
  storage::copy(q.path,sizeof(q.path),r);storage::copy(q.other,sizeof(q.other),l);
  keys.display(false);start(Owner::Ftp,status);
}
static void cancel(lv_event_t*){if(owner==Owner::Ftp&&crowUtility::busy()){crowUtility::cancelled=true;networkLabel(status,"Cancelling transfer...");}}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=status=host=port=user=password=remote=localPath=panel=text=cancelBtn=nullptr;keys={};confirmHash=0;}}
static void closeCb(lv_event_t*){if(owner==Owner::Ftp&&crowUtility::busy()){cancel(nullptr);return;}lv_textarea_set_text(password,"");lv_obj_del(win);}
static void complete(const crowUtility::Result&r){
  if(!win)return;char msg[250];
  if(r.bytes)snprintf(msg,sizeof(msg),"%s %llu bytes.",r.message,(unsigned long long)r.bytes);else snprintf(msg,sizeof(msg),"%s",r.message);
  networkLabel(status,msg);if(r.text[0])crowSuite::setReader(panel,text,r.text);
}
static uint32_t last=0;
static void tick(){if(!win)return;bool busy=crowUtility::busy();for(auto*b:buttons)netDisable(b,busy);netDisable(cancelBtn,!(busy&&owner==Owner::Ftp));for(auto*f:{host,port,user,password,remote,localPath})netDisable(f,busy&&owner==Owner::Ftp);keys.update();
  if(busy&&owner==Owner::Ftp&&crowUtility::phase.load()==Phase::Working&&!crowUtility::cancelled.load()&&millis()-last>500){last=millis();char b[80];snprintf(b,sizeof(b),"Working... %lu bytes transferred.",(unsigned long)crowUtility::progress.load());networkLabel(status,b);}}
static void open(){
  if(win){set_active(win);return;}win=make_window_with_close("FTP Client",54,12,916,524,closeCb);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  label(win,"Server",10,40,75);host=crowSuite::field(win,"192.168.0.10",10,60,394,36,95);
  label(win,"Port",411,40,72);port=crowSuite::field(win,"21",411,60,74,36,5);lv_textarea_set_text(port,"21");
  label(win,"Username",492,40,135);user=crowSuite::field(win,"Username",492,60,189,36,95);lv_textarea_set_text(user,"anonymous");
  label(win,"Password",688,40,190);password=crowSuite::field(win,"Password",688,60,202,36,95,true);
  label(win,"Remote folder / file",10,104,450);remote=crowSuite::field(win,"/folder/file",10,124,438,38,crowUtility::P-1);lv_textarea_set_text(remote,"/");
  label(win,"Local Ext Disk file",456,104,430);localPath=crowSuite::field(win,"/folder/file",456,124,434,38,crowUtility::P-1);
  buttons[0]=button(win,"List remote",10,172,186,36,run,(void*)(uintptr_t)Job::FtpList);
  buttons[1]=button(win,"Download",202,172,186,36,run,(void*)(uintptr_t)Job::FtpGet);
  buttons[2]=button(win,"Upload",394,172,186,36,run,(void*)(uintptr_t)Job::FtpPut);
  cancelBtn=button(win,"Cancel",586,172,188,36,cancel);keys.setup(win,10,267,880,205,782,173);
  keys.bind(host);keys.bind(port);keys.bind(user);keys.bind(password);keys.bind(remote);keys.bind(localPath);
  panel=crowSuite::reader(win,text,10,218,880,240);status=label(win,"Plain FTP (not encrypted). Trusted LAN only. No passwords saved. Downloads never overwrite.",10,466,880);tick();
}
} // ftp
static void tick(lv_timer_t*){
  if(crowUtility::phase.load()==Phase::Done&&crowUtility::work){
    auto&q=crowUtility::work->request;auto&r=crowUtility::work->result;
    if(!r.ok&&owner!=Owner::None)crowCoreEvents::post(crowCoreEvents::Source::Apps,owner==Owner::Disk?"INT Disk operation failed":owner==Owner::Ftp?"FTP operation failed":"Network utility failed",true,true);
    if(owner==Owner::Disk)disk::complete(q,r);
    else if(owner==Owner::Net)net::complete(r);
    else if(owner==Owner::Ftp)ftp::complete(r);
    if(q.job==Job::FtpGet&&r.changed){++storage::musicRevision;storage::dirty=true;}
    crowUtility::release();owner=Owner::None;
  }
  disk::tick();net::tick();ftp::tick();task::render();
}
static void startUi(){storage::intRoot=crowUtility::INT_MOUNT;storage::intMounted=[](){return crowUtility::mounted&&!crowUtility::busy();};storage::intReady=[](){return crowUtility::mounted&&!crowUtility::busy()&&(!disk::page||!disk::page->editPath[0]);};crowSuite::utilityNetworkBusy=[](){return crowUtility::busy()&&(owner==Owner::Net||owner==Owner::Ftp);};lv_timer_create(tick,250,nullptr);}
} // crowUtilityUI
