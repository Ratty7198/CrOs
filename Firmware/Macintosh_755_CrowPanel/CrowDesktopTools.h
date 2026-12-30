#pragma once
#include "CrowDesktopArt.h"
namespace crowDesktopTools {
static lv_obj_t *accessWin=nullptr,*accessText=nullptr,*accessKeys=nullptr,*confirmWin=nullptr,*confirmStatus=nullptr;
static lv_obj_t *saverWin=nullptr,*saverChoice=nullptr,*nightChoice=nullptr,*saverStatus=nullptr,*saverOverlay=nullptr,*saverClock=nullptr,*restartOverlay=nullptr;
static unsigned draft=0,saverDraft=0,nightDraft=21;
static int clockRed=-1;
static std::atomic<int> restartRequest{-2},saverRequest{-1};
static std::atomic<int> saverResult{0};
static void close(lv_obj_t*w){crowCoreUI::destroy(w);}
static lv_obj_t *label(lv_obj_t*p,const char*s,int x,int y,int w){return crowCoreUI::label(p,s,x,y,w);}
static lv_obj_t *button(lv_obj_t*p,const char*s,int x,int y,int w,int h,lv_event_cb_t cb,void*d=nullptr){return netButton(p,s,x,y,w,h,cb,d);}
static void deleted(lv_event_t*e){
  auto*w=lv_event_get_target(e);
  if(w==accessWin)accessWin=accessText=accessKeys=nullptr;
  if(w==confirmWin)confirmWin=confirmStatus=nullptr;
  if(w==saverWin)saverWin=saverChoice=nightChoice=saverStatus=nullptr;
  if(w==saverOverlay){saverOverlay=saverClock=nullptr;clockRed=-1;}
}
static bool gameActive(){return crowNativeDoom::phase.load()!=crowNativeDoom::Phase::Idle;}
static bool windowsSafe(){
  // Never discard unsaved app windows. The System folder and this settings dialog are harmless.
  for(auto&i:crowWindows::items)
    if(i.win&&i.win!=crowSystemFolder::window&&i.win!=accessWin&&i.win!=confirmWin)return false;
  return true;
}
static bool safeRestart(){
  return windowsSafe()&&!storage::blocked()&&!crowUtility::busy()&&!crowCsp::busy()&&!crowSuiteNet::busy()&&!gameActive()&&crowTransfer::phase.load()==crowTransfer::Phase::Idle;
}
static void forceOverlay(){
  if(restartOverlay)return;
  restartOverlay=lv_obj_create(lv_layer_top());
  lv_obj_set_size(restartOverlay,1024,600);lv_obj_set_pos(restartOverlay,0,0);
  lv_obj_set_style_bg_color(restartOverlay,lv_color_hex(0xFFFFFF),0);
  lv_obj_set_style_bg_opa(restartOverlay,LV_OPA_COVER,0);lv_obj_set_style_border_width(restartOverlay,0,0);
  lv_obj_set_style_radius(restartOverlay,0,0);lv_obj_set_style_pad_all(restartOverlay,0,0);
  lv_obj_remove_flag(restartOverlay,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(restartOverlay,LV_OBJ_FLAG_CLICKABLE);
  auto*l=lv_label_create(restartOverlay);lv_label_set_text(l,"Restarting CroS...\nFinishing disk operations.");
  lv_obj_set_style_text_font(l,&lv_font_montserrat_24,0);
  lv_obj_set_style_text_color(l,C_BLACK,0);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_center(l);
}
static void requestRestart(lv_event_t*e){
  int mode=(int)(intptr_t)lv_event_get_user_data(e);
  if(restartRequest.load()!=-2)return;
  if(mode<0&&!safeRestart()){networkLabel(confirmStatus,"Close other windows, stop Network Drive and wait for disk/network activity.");return;}
  if(mode>=0){storage::restartPending=true;forceOverlay();}
  restartRequest.store(mode);networkLabel(confirmStatus,"Saving and restarting...");
}
static void askRestart(int mode){
  if(confirmWin){set_active(confirmWin);return;}
  confirmWin=make_window("Confirm Restart",228,148,568,250);lv_obj_add_event_cb(confirmWin,deleted,LV_EVENT_DELETE,nullptr);
  label(confirmWin,mode<0?"Restart CroS?":"CroS needs to restart to apply your accessibility settings.",14,44,530);
  label(confirmWin,mode<0?"Save your work and close other apps before continuing.":"This will restart even with apps open. Unsaved work will be lost.",14,84,530);
  confirmStatus=label(confirmWin,"",14,125,530);
  button(confirmWin,"Cancel",14,180,254,42,[](lv_event_t*){restartRequest.store(-2);close(confirmWin);});
  button(confirmWin,mode<0?"Restart":"Restart Now",280,180,254,42,requestRestart,(void*)(intptr_t)mode);
}
static void renderAccess(){
  if(!accessWin)return;
  networkLabel(lv_obj_get_child(accessText,0),draft&1?"Reading text: Large":"Reading text: Normal");
  networkLabel(lv_obj_get_child(accessKeys,0),draft&2?"Keyboard lettering: Large":"Keyboard lettering: Normal");
}
static void toggleAccess(lv_event_t*e){draft^=(unsigned)(uintptr_t)lv_event_get_user_data(e);renderAccess();}
static void applyAccess(lv_event_t*){if(!crowAccess::ready){crowCoreUI::say("Accessibility settings unavailable.");return;}if(draft==crowAccess::boot){crowCoreUI::say("No accessibility changes.");return;}askRestart((int)draft);}
static void openAccess(){
  if(accessWin){set_active(accessWin);return;}
  draft=crowAccess::boot;
  accessWin=make_window("Accessibility",214,88,596,352);lv_obj_add_event_cb(accessWin,deleted,LV_EVENT_DELETE,nullptr);
  label(accessWin,"Choose larger lettering without changing the layout.",14,42,552);
  accessText=button(accessWin,"",14,81,552,51,toggleAccess,(void*)1);
  accessKeys=button(accessWin,"",14,143,552,51,toggleAccess,(void*)2);
  label(accessWin,"Large text: LoRa chat, Text Pad, Web and Mail reading areas. Large keyboard lettering: supported on-screen keyboards.",14,207,552);
  button(accessWin,"Cancel",14,285,264,42,[](lv_event_t*){close(accessWin);});
  button(accessWin,"Apply & Restart",286,285,280,42,applyAccess);
  renderAccess();
}
static void updateClock(){
  if(!saverClock)return;
  time_t t=time(nullptr);struct tm now{};
  char b[40]="Time not synced";
  bool synced=t>1600000000&&localtime_r(&t,&now);
  if(synced)strftime(b,sizeof(b),"%H:%M",&now);
  bool red=synced&&crowAccess::nightRed(now.tm_hour,crowAccess::nightStart);
  if(clockRed!=(int)red){clockRed=red;lv_obj_set_style_text_color(saverClock,red?lv_color_hex(0xC00000):lv_color_white(),0);}
  if(strcmp(lv_label_get_text(saverClock),b)){
    networkLabel(saverClock,b);
    // 2x clock, pivot around the already-centred label; leave long sync notice at normal size.
    lv_obj_set_style_transform_pivot_x(saverClock,lv_pct(50),0);
    lv_obj_set_style_transform_pivot_y(saverClock,lv_pct(50),0);
    lv_obj_set_style_transform_scale_x(saverClock,synced?512:256,0);
    lv_obj_set_style_transform_scale_y(saverClock,synced?512:256,0);
    lv_obj_center(saverClock);
  }
}
static void wake(lv_event_t*){if(saverOverlay)lv_obj_del(saverOverlay);lv_display_trigger_activity(lv_display_get_default());}
static void showSaver(){
  if(saverOverlay||restartOverlay||gameActive())return;
  saverOverlay=lv_obj_create(lv_layer_top());
  lv_obj_set_size(saverOverlay,1024,600);lv_obj_set_pos(saverOverlay,0,0);
  lv_obj_set_style_bg_color(saverOverlay,lv_color_hex(0),0);lv_obj_set_style_bg_opa(saverOverlay,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(saverOverlay,0,0);lv_obj_set_style_radius(saverOverlay,0,0);lv_obj_set_style_pad_all(saverOverlay,0,0);
  lv_obj_remove_flag(saverOverlay,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(saverOverlay,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(saverOverlay,deleted,LV_EVENT_DELETE,nullptr);
  lv_obj_add_event_cb(saverOverlay,wake,LV_EVENT_CLICKED,nullptr);
  saverClock=lv_label_create(saverOverlay);lv_label_set_text(saverClock,"");
#if defined(LV_FONT_MONTSERRAT_48) && LV_FONT_MONTSERRAT_48
  lv_obj_set_style_text_font(saverClock,&lv_font_montserrat_48,0);
#elif defined(LV_FONT_MONTSERRAT_42) && LV_FONT_MONTSERRAT_42
  lv_obj_set_style_text_font(saverClock,&lv_font_montserrat_42,0);
#else
  lv_obj_set_style_text_font(saverClock,&lv_font_montserrat_24,0);
#endif
  lv_obj_set_style_text_color(saverClock,lv_color_white(),0);lv_obj_center(saverClock);lv_obj_remove_flag(saverClock,LV_OBJ_FLAG_CLICKABLE);updateClock();
}
static constexpr unsigned choices[]={0,1,3,5,10};
static void cycleSaver(lv_event_t*){
  unsigned i=0;while(i<4&&choices[i]!=saverDraft)++i;saverDraft=choices[(i+1)%5];
  char b[48];if(saverDraft)snprintf(b,sizeof(b),"Start after: %u minute(s)",saverDraft);else snprintf(b,sizeof(b),"Automatic screensaver: Off");
  networkLabel(lv_obj_get_child(saverChoice,0),b);
}
static constexpr unsigned nightChoices[]={18,19,20,21,22,23,0,1,24};
static void nightLabel(){
  if(!nightChoice)return;
  char b[64];if(nightDraft==24)snprintf(b,sizeof(b),"Night clock: Off");
  else snprintf(b,sizeof(b),"Red clock: %02u:00 - 07:00",nightDraft);
  networkLabel(lv_obj_get_child(nightChoice,0),b);
}
static void cycleNight(lv_event_t*){
  unsigned i=0;while(i<8&&nightChoices[i]!=nightDraft)++i;nightDraft=nightChoices[(i+1)%9];nightLabel();
}
static void saveSaver(lv_event_t*){
  if(saverRequest.load()<0){saverRequest.store((int)(saverDraft|(nightDraft<<8)));networkLabel(saverStatus,"Saving...");}
}
static void openSaver(){
  if(saverWin){set_active(saverWin);return;}
  saverWin=make_window("Screensaver",234,92,556,336);lv_obj_add_event_cb(saverWin,deleted,LV_EVENT_DELETE,nullptr);
  label(saverWin,"A black screen with a centred clock. Tap anywhere to wake the desktop.",14,44,514);
  saverDraft=crowAccess::saverMinutes;nightDraft=crowAccess::nightStart;
  char b[48];if(saverDraft)snprintf(b,sizeof(b),"Start after: %u minute(s)",saverDraft);else snprintf(b,sizeof(b),"Automatic screensaver: Off");
  saverChoice=button(saverWin,b,14,102,514,43,cycleSaver);
  nightChoice=button(saverWin,"",14,155,514,43,cycleNight);nightLabel();
  saverStatus=label(saverWin,"Display only; network and radio continue running.",14,210,514);
  button(saverWin,"Preview",14,270,250,41,[](lv_event_t*){showSaver();});
  button(saverWin,"Save",278,270,250,41,saveSaver);
}
static void tick(lv_timer_t*){
  crowScreenshot::tick();
  int r=saverResult.exchange(0);if(r&&saverStatus)networkLabel(saverStatus,r>0?"Saved.":"Could not save setting.");
  if(restartOverlay)return;
  if(saverOverlay){updateClock();return;}
  if(crowAccess::saverMinutes&&!gameActive()&&lv_display_get_inactive_time(lv_display_get_default())>=crowAccess::saverMinutes*60000UL)showSaver();
}
static void service(){
  crowScreenshot::service();
  int r=restartRequest.load();
  int s=saverRequest.exchange(-1);
  if(r==-2&&s<0)return;
  lock_ui();
  if(s>=0)saverResult.store(crowAccess::saveSaver((unsigned)s&255u,(unsigned)s>>8)?1:-1);
  // Re-read after obtaining GUI lock: cancellation before confirmation is honoured.
  r=restartRequest.load();
  if(r>=0){
    // Force after confirmation: never require the user to close unrelated windows,
    // dismiss file prompts, stop idle Network Drive, or stop a read-only Player.
    // Prevent new disk operations and drain/stop existing disk writers safely.
    crowTransfer::stopRequested.store(true);
    if(gameActive()&&crowNativeDoom::phase.load()!=crowNativeDoom::Phase::Done&&!crowNativeDoom::stopRequested.load())crowNativeDoom::requestStop();
    if(crowFieldData::phase.load()==crowFieldData::Phase::Working&&
       (crowFieldData::job==crowFieldData::Job::Record||crowFieldData::job==crowFieldData::Job::Find))crowFieldData::stop.store(true);
    if(crowUtility::busy()&&crowUtility::work&&!crowUtility::intJob(crowUtility::work->request.job))crowUtility::cancelled.store(true);
    if(!storage::busy&&!storage::appLease.load()&&!crowUtility::busy()){
      restartRequest.store(-2);
      if(!crowAccess::saveFlags((unsigned)r)){
        storage::restartPending=false;
        if(restartOverlay){lv_obj_del(restartOverlay);restartOverlay=nullptr;}
        if(confirmStatus)networkLabel(confirmStatus,"Could not save accessibility settings. Not restarting.");
      }else{esp_restart();}
    }
  }else if(r==-1){
    restartRequest.store(-2);
    if(!confirmWin||!safeRestart()){if(confirmStatus)networkLabel(confirmStatus,"Restart cancelled: close other apps and wait for disk activity.");}
    else esp_restart();
  }
  unlock_ui();
}
static void begin(){lv_timer_create(tick,500,nullptr);}
}
