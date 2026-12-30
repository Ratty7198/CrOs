#pragma once
namespace crowTrash {
static lv_obj_t *win=nullptr,*desktopIcon=nullptr,*status=nullptr,*diskBtn=nullptr,*prevBtn=nullptr,*nextBtn=nullptr,*restoreBtn=nullptr,*emptyBtn=nullptr,*confirmWin=nullptr;
static lv_obj_t *rows[storage::PAGE]{};
static bool internal=false,needList=false,lastInt=false,lastExt=false,bootAttempt=false,full=false;
static int selected=-1;
static unsigned seen=0,confirmRevision=0;
static bool confirmInternal=false;
using A=storage::Action;
static lv_obj_t* button(lv_obj_t*p,const char*s,int x,int y,int w,int h,lv_event_cb_t cb,void*d=nullptr){return netButton(p,s,x,y,w,h,cb,d);}
static void say(const char*s){if(status)networkLabel(status,s);}
static bool mounted(){return internal?crowUtility::mounted:storage::ui.mounted;}
static bool locked(){return storage::blocked()||crowUtility::busy();}
static bool matches(){return storage::trashUi.internal==internal;}
static void render(){
  if(!win)return;bool usable=mounted()&&matches()&&!needList,ready=usable&&!locked();
  auto&p=storage::trashUi;
  networkLabel(lv_obj_get_child(diskBtn,0),internal?"INT Disk":"EXT Disk");
  for(unsigned i=0;i<storage::PAGE;i++){
    bool have=usable&&i<p.count;
    crowUtilityUI::show(rows[i],have);netDisable(rows[i],!ready);
    if(have){
      char b[storage::PATH+32];snprintf(b,sizeof(b),"%s   %s",p.rows[i].folder?"[Folder]":"[File]",p.rows[i].original);
      crowUtilityUI::setButton(rows[i],b);lv_obj_set_style_bg_color(rows[i],lv_color_hex((int)i==selected?0xCCCCCC:0xFFFFFF),0);
    }
  }
  netDisable(prevBtn,!ready||!p.offset);netDisable(nextBtn,!ready||!p.more);
  netDisable(restoreBtn,!ready||selected<0||(unsigned)selected>=p.count);
  netDisable(emptyBtn,!ready||!(internal?p.intFull:p.extFull));
  netDisable(diskBtn,locked());
}
static bool query(A a,const char*path=nullptr,unsigned offset=0){
  if(locked()||!mounted()||!storage::queueTrash(a,internal,path,offset)){say("Disk unavailable or busy. Close any INT note and try again.");return false;}
  if(a!=A::TrashList)selected=-1;
  needList=false;say("Working...");render();return true;
}
static void pick(lv_event_t*e){if(!locked()&&matches()&&mounted()){selected=(int)(intptr_t)lv_event_get_user_data(e);render();}}
static void disk(lv_event_t*){if(locked())return;internal=!internal;selected=-1;needList=true;say(mounted()?"Reading Trash...":"Mount the selected disk to view its Trash.");render();}
static void flip(lv_event_t*e){if(!matches())return;int n=(int)storage::trashUi.offset+(int)(intptr_t)lv_event_get_user_data(e)*storage::PAGE;if(n>=0){selected=-1;query(A::TrashList,nullptr,(unsigned)n);}}
static void restore(lv_event_t*){if(matches()&&selected>=0&&(unsigned)selected<storage::trashUi.count)query(A::TrashRestore,storage::trashUi.rows[selected].id);}
static void confirmDeleted(lv_event_t*e){if(lv_event_get_target(e)==confirmWin)confirmWin=nullptr;}
static void emptyNow(lv_event_t*){
  if(!confirmWin)return;
  if(confirmRevision!=storage::trashRevision||confirmInternal!=internal||locked()||!mounted()){lv_obj_del(confirmWin);say("Disk state changed. Reopen confirmation.");return;}
  lv_obj_del(confirmWin);query(A::TrashEmpty);
}
static void confirm(lv_event_t*){
  if(locked()||!matches()||!mounted())return;if(confirmWin){set_active(confirmWin);return;}
  confirmRevision=storage::trashRevision;confirmInternal=internal;
  confirmWin=make_window("Empty Trash",238,145,548,220);
  lv_obj_add_event_cb(confirmWin,confirmDeleted,LV_EVENT_DELETE,nullptr);
  crowCoreUI::label(confirmWin,internal?"Permanently erase all items in INT Disk Trash?":"Permanently erase all items in EXT Disk Trash?",15,42,510);
  crowCoreUI::label(confirmWin,"This cannot be undone.",15,88,510);
  button(confirmWin,"Cancel",15,151,250,40,[](lv_event_t*){if(confirmWin)lv_obj_del(confirmWin);});
  button(confirmWin,"Empty Trash",275,151,250,40,emptyNow);
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){if(confirmWin)lv_obj_del(confirmWin);win=status=diskBtn=prevBtn=nextBtn=restoreBtn=emptyBtn=nullptr;selected=-1;needList=false;}}
static void open(){
  if(win){set_active(win);return;}
  internal=!storage::ui.mounted&&crowUtility::mounted;needList=true;selected=-1;
  win=make_window("Trash",160,44,704,470);
  lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  diskBtn=button(win,"EXT Disk",14,40,180,36,disk);
  button(win,"Refresh",202,40,130,36,[](lv_event_t*){selected=-1;query(A::TrashList);});
  crowCoreUI::label(win,"Original location",14,84,650);
  for(unsigned i=0;i<storage::PAGE;++i){rows[i]=button(win,"",14,105+i*32,654,30,pick,(void*)(uintptr_t)i);crowUtilityUI::cleanRow(rows[i],654);}
  prevBtn=button(win,"Previous",14,369,116,36,flip,(void*)(intptr_t)-1);
  nextBtn=button(win,"Next",138,369,105,36,flip,(void*)1);
  restoreBtn=button(win,"Put Back",251,369,192,36,restore);
  emptyBtn=button(win,"Empty Trash...",451,369,217,36,confirm);
  status=crowCoreUI::label(win,"Reading Trash...",14,416,654);render();
}
static void attach(lv_obj_t*ico){desktopIcon=ico;full=false;}
static void tick(lv_timer_t*){
  // Non-destructive INT mount at boot so the icon reflects restored entries.
  // If RAM is low or the filesystem cannot mount, the existing INT Disk UI
  // remains available for a manual mount; never format here.
  if(!bootAttempt&&!crowUtility::busy()&&!storage::blocked()&&storage::intRoot){
    bootAttempt=true;
    if(!crowUtility::mounted&&crowUtility::allocate(crowUtility::Job::Mount)){
      if(crowUtility::launch())crowUtilityUI::owner=crowUtilityUI::Owner::None;
    }
  }
  bool im=crowUtility::mounted,em=storage::ui.mounted;
  if(im!=lastInt||em!=lastExt){lastInt=im;lastExt=em;selected=-1;needList=true;if(win)say(mounted()?"Reading Trash...":"Mount the selected disk to view Trash.");}
  if(seen!=storage::trashRevision){
    seen=storage::trashRevision;selected=-1;
    if(win){
      if(matches()&&!needList)say(storage::trashMessage);
      else needList=true;
    }
  }
  bool now=(em&&storage::trashUi.extFull)||(im&&storage::trashUi.intFull);
  if(desktopIcon&&now!=full){full=now;retro::setImage(desktopIcon,now?&crowDesktopArt::trashFull:&crowDesktopArt::trashEmpty);}
  if(needList&&!locked()){
    if(win){if(mounted())query(A::TrashList);else needList=false;}
    else if(im||em){if(storage::queueTrash(A::TrashList,!em&&im))needList=false;}
    else needList=false;
  }
  render();
}
static void begin(){lv_timer_create(tick,400,nullptr);}
}
