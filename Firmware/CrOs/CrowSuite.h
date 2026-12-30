#pragma once
#include "CrowSuiteNet.h"
#include "CrowWeatherArt.h"
#include <Preferences.h>
#include <esp_random.h>
#include <time.h>
#include "CrowGameCanvas.h"
#include "CrowGamesArt.h"
#include "CrowCoreEvents.h"

namespace crowSuite {
using crowSuiteNet::Job;
using crowSuiteNet::Result;
static uint32_t nextToken=0,activeToken=0;
static bool (*utilityNetworkBusy)()=nullptr;
static crowSuiteNet::Request draft{};
static crowSuiteNet::Request& prepare(Job job){
  crowSuiteNet::wipe(&draft,sizeof(draft));draft.job=job;
  if(!++nextToken)++nextToken;draft.token=nextToken;return draft;
}
static bool submit(uint32_t &token,lv_obj_t *status){
  if(utilityNetworkBusy&&utilityNetworkBusy()){crowSuiteNet::wipe(&draft,sizeof(draft));networkLabel(status,"Wait for Network Utility or FTP Client.");return false;}
  const uint32_t t=draft.token;
  bool ok=uiConnected&&crowSuiteNet::submit(draft);crowSuiteNet::wipe(&draft,sizeof(draft));
  if(ok){token=activeToken=t;networkLabel(status,"Working...");}
  else networkLabel(status,!uiConnected?"Connect Wi-Fi first.":crowSuiteNet::busy()?"Another network request is running.":crowSuiteNet::workspaceAllocationFailed?"Not enough PSRAM for network request.":"Could not start network task.");
  return ok;
}
static void abandon(uint32_t &token){if(token&&token==activeToken)crowSuiteNet::cancel(token);token=0;}
static void close(lv_obj_t*w){if(w){if(g_active_window==w)g_active_window=nullptr;lv_obj_del(w);}}
static lv_obj_t* label(lv_obj_t*p,const char*s,int x,int y,int w,const lv_font_t*f=&lv_font_montserrat_14){
  auto*l=crowApps::label(p,s,x,y,w,f);lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);return l;
}
static lv_obj_t* field(lv_obj_t*p,const char*hint,int x,int y,int w,int h,unsigned limit,bool password=false,bool multiline=false){
  auto*f=crowInput::createField(p);lv_obj_set_pos(f,x,y);lv_obj_set_size(f,w,h);lv_textarea_set_one_line(f,!multiline);
  lv_textarea_set_max_length(f,limit);lv_textarea_set_placeholder_text(f,hint);lv_textarea_set_password_mode(f,password);
  lv_obj_set_style_text_font(f,&lv_font_montserrat_14,0);return f;
}
#if LV_USE_KEYBOARD
static void focus(lv_event_t*e){lv_keyboard_set_textarea((lv_obj_t*)lv_event_get_user_data(e),(lv_obj_t*)lv_event_get_target(e));}
static void bind(lv_obj_t*k,lv_obj_t*f){
  if(k&&f){
    lv_obj_add_event_cb(f,focus,LV_EVENT_FOCUSED,k);
    lv_obj_add_event_cb(f,focus,LV_EVENT_PRESSED,k);
  }
}
static lv_obj_t* keyboard(lv_obj_t*p,lv_obj_t*f,int x,int y,int w,int h){
  auto*k=crowInput::createKeyboard(p);lv_obj_set_size(k,w,h);crowAccess::styleKeys(k);
  // LVGL keyboard objects default to bottom-middle, not top-left.
  lv_obj_align(k,LV_ALIGN_TOP_LEFT,x,y);
  lv_keyboard_set_mode(k,LV_KEYBOARD_MODE_TEXT_LOWER);lv_keyboard_set_textarea(k,f);bind(k,f);return k;
}
#endif
static lv_obj_t *reader(lv_obj_t*p,lv_obj_t*&text,int x,int y,int w,int h){
  auto*panel=crowApps::box(p,x,y,w,h,0xFFFFFF);lv_obj_add_flag(panel,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(panel,LV_DIR_VER);
  lv_obj_set_scrollbar_mode(panel,LV_SCROLLBAR_MODE_AUTO);text=label(panel,"",8,6,w-24);lv_obj_set_style_text_font(text,crowAccess::textFont(&lv_font_montserrat_14),0);return panel;
}
static void setReader(lv_obj_t*panel,lv_obj_t*text,const char*s){
  networkLabel(text,s);lv_obj_update_layout(panel);lv_obj_scroll_to_y(panel,0,LV_ANIM_OFF);
}

namespace web {
static lv_obj_t *win=nullptr,*url=nullptr,*status=nullptr,*panel=nullptr,*text=nullptr,*linksPanel=nullptr,*linkButtons[10]{},*goBtn=nullptr,*backBtn=nullptr,*keyBtn=nullptr,*keys=nullptr;
static uint32_t token=0;static unsigned historyCount=0,linkCount=0;
static char current[512]={},history[6][512]{};
static crowSuiteNet::Link links[10]{};
static bool keyboardShown=false, goingBack=false;
static void layout(bool show){
  keyboardShown=show;
  lv_obj_set_size(panel,644,show?116:374);lv_obj_set_size(linksPanel,258,show?116:374);
#if LV_USE_KEYBOARD
  if(keys){if(show){crowInput::clearFlag(keys,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keys,url);}else crowInput::addFlag(keys,LV_OBJ_FLAG_HIDDEN);}
#endif
  if(keyBtn)networkLabel(lv_obj_get_child(keyBtn,0),show?"Hide keys":"Keyboard");
}
static void toggleKeys(lv_event_t*){if(!crowInput::enabled){networkLabel(status,"Enable on-screen keyboard in System settings, or use Bluetooth.");return;}layout(!keyboardShown);}
static void showKeys(lv_event_t*){if(crowInput::enabled)layout(true);}
#if LV_USE_KEYBOARD
static void webKeyboardStyle(lv_obj_t*kb){
  crowPlatinum::flat(kb,0xEEEEEE,LV_PART_MAIN);
  crowPlatinum::flat(kb,0xD0D0D0,LV_PART_ITEMS);
  crowPlatinum::flat(kb,0xD0D0D0,LV_PART_ITEMS|LV_STATE_CHECKED);
  crowPlatinum::flat(kb,0xADADAD,LV_PART_ITEMS|LV_STATE_PRESSED);
  crowPlatinum::flat(kb,0xADADAD,LV_PART_ITEMS|LV_STATE_CHECKED|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_CHECKED|LV_STATE_PRESSED);
  lv_obj_set_style_border_color(kb,C_DARK,LV_PART_ITEMS);
  lv_obj_set_style_border_width(kb,1,LV_PART_ITEMS);
  lv_obj_set_style_radius(kb,4,LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(kb,0,LV_PART_ITEMS);
  lv_obj_set_style_text_font(kb,crowAccess::keyFont(&lv_font_montserrat_16),0);
  lv_obj_set_style_text_font(kb,crowAccess::keyFont(&lv_font_montserrat_16),LV_PART_ITEMS);
}
#endif
static bool navigate(const char*target,bool back=false){
  if(!target||!*target)return false;
  auto&r=prepare(Job::Web);bool hasScheme=strstr(target,"://")!=nullptr;
  int n=snprintf(r.url,sizeof(r.url),"%s%s",hasScheme?"":"https://",target);
  crowSuiteNet::Url parsed{};
  if(n<0||(size_t)n>=sizeof(r.url)||!crowSuiteNet::parseUrl(r.url,parsed)){networkLabel(status,"Enter a valid http:// or https:// address.");return false;}
  if(submit(token,status)){goingBack=back;layout(false);return true;}return false;
}
static void go(lv_event_t*){navigate(lv_textarea_get_text(url));}
static void back(lv_event_t*){if(historyCount)navigate(history[historyCount-1],true);}
static void link(lv_event_t*e){unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i<linkCount)navigate(links[i].url);}
static void drawLinks(){
  for(unsigned i=0;i<10;++i){
    if(i<linkCount){char b[120];snprintf(b,sizeof(b),"%u. %s",i+1,links[i].title);networkLabel(lv_obj_get_child(linkButtons[i],0),b);lv_obj_remove_flag(linkButtons[i],LV_OBJ_FLAG_HIDDEN);}
    else lv_obj_add_flag(linkButtons[i],LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_scroll_to_y(linksPanel,0,LV_ANIM_OFF);
}
static void complete(const Result&r){
  if(!win||r.token!=token)return;token=0;networkLabel(status,r.status);
  if(!r.ok)return;
  if(goingBack){if(historyCount)--historyCount;}
  else if(current[0]&&strcmp(current,r.finalUrl)){
    if(historyCount==6){memmove(history,history+1,5*sizeof(history[0]));historyCount=5;}
    crowSuiteNet::copy(history[historyCount++],sizeof(history[0]),current);
  }
  crowSuiteNet::copy(current,sizeof(current),r.finalUrl);lv_textarea_set_text(url,current);setReader(panel,text,r.text);
  linkCount=r.linkCount;memcpy(links,r.links,sizeof(links));drawLinks();
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)==win){
    abandon(token);
#if LV_USE_KEYBOARD
    if(keys)lv_keyboard_set_textarea(keys,nullptr);
#endif
    win=url=status=panel=text=linksPanel=goBtn=backBtn=keyBtn=keys=nullptr;
  }
}
static void tick(){if(win){if(keyboardShown&&!crowInput::enabled)layout(false);netDisable(goBtn,token!=0);netDisable(backBtn,token!=0||!historyCount);}}
static void open(){
  if(win){set_active(win);return;}
  win=make_window("Web",42,5,940,536);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  url=field(win,"https://example.com/ or http://192.168.x.x/",10,40,646,40,500);
  lv_obj_set_style_text_font(url,&lv_font_montserrat_16,0);
  if(current[0])lv_textarea_set_text(url,current);
  backBtn=netButton(win,"Back",662,40,82,40,back);goBtn=netButton(win,"Go",750,40,70,40,go);
  keyBtn=netButton(win,"Keyboard",826,40,88,40,toggleKeys);
  panel=reader(win,text,10,91,644,374);
  linksPanel=crowApps::box(win,662,91,258,374,0xEEEEEE);lv_obj_add_flag(linksPanel,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(linksPanel,LV_DIR_VER);
  label(linksPanel,"Page links",7,6,230);
  for(unsigned i=0;i<10;++i){linkButtons[i]=netButton(linksPanel,"",5,29+i*38,242,34,link,(void*)(uintptr_t)i);auto*l=lv_obj_get_child(linkButtons[i],0);lv_obj_set_width(l,230);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);}
  status=label(win,"Text browser: no scripts, forms or images.",10,473,908);
#if LV_USE_KEYBOARD
  keys=keyboard(win,url,10,215,910,250);
  webKeyboardStyle(keys);
  lv_obj_add_event_cb(url,showKeys,LV_EVENT_PRESSED,nullptr);
#endif
  setReader(panel,text,"Type a web address and press Go.\nHTTP and certificate-verified HTTPS are supported. Modern websites may not display useful text.");
  linkCount=0;drawLinks();layout(false);tick();
}
} // web

namespace weather {
static constexpr unsigned DAYS=crowSuiteNet::WEATHER_DAYS;
static constexpr uint32_t AUTO_MS=15UL*60*1000;
static lv_obj_t *win=nullptr,*city=nullptr,*status=nullptr,*place=nullptr,*condition=nullptr,*hilo=nullptr,*hero=nullptr,*forecast=nullptr,*forecastTitle=nullptr,*currentIcon=nullptr,*unit=nullptr,*goBtn=nullptr,*refreshBtn=nullptr,*autoBtn=nullptr,*keys=nullptr,*hideBtn=nullptr,*observed=nullptr;
static lv_obj_t *digits[3]{},*metric[4]{},*dayName[DAYS]{},*dayDate[DAYS]{},*dayIcon[DAYS]{},*dayCondition[DAYS]{},*dayHigh[DAYS]{},*dayLow[DAYS]{};
static uint32_t token=0,lastAttempt=0;
static bool keyboardShown=false,hasForecast=false,automatic=false;
static Preferences prefs;
static bool prefOK=false,saveDirty=false;
static char remembered[72]="Sheffield",requested[72]{},pending[72]{};
enum class Save:uint8_t {Idle,Pending,Success,Error};
static std::atomic<Save> saveState{Save::Idle};
static bool validCity(const char*s){return s&&strlen(s)>=2&&strlen(s)<sizeof(remembered);}
static void init(){
  prefOK=prefs.begin("cros-weather",false);
  char stored[sizeof(remembered)]{};
  if(prefOK&&prefs.getBytesLength("city")==sizeof(stored)&&prefs.getBytes("city",stored,sizeof(stored))==sizeof(stored)&&memchr(stored,0,sizeof(stored))&&validCity(stored))
    crowSuiteNet::copy(remembered,sizeof(remembered),stored);
}
static void service(){
  if(saveState.load()!=Save::Pending)return;
  bool ok=prefOK&&prefs.putBytes("city",pending,sizeof(pending))==sizeof(pending);
  saveState.store(ok?Save::Success:Save::Error);
}
static void saveTick(){
  auto state=saveState.load();
  if(state==Save::Pending)return;
  if(state==Save::Error&&win&&!token)networkLabel(status,"Forecast loaded; could not save location.");
  if(state!=Save::Idle)saveState.store(Save::Idle);
  if(saveDirty){saveDirty=false;if(prefOK){memset(pending,0,sizeof(pending));crowSuiteNet::copy(pending,sizeof(pending),remembered);saveState.store(Save::Pending);}
    else if(win&&!token)networkLabel(status,"Forecast loaded; location storage unavailable.");}
}
static const char* conditionName(int code){
  if(code==0)return "Clear";if(code==1||code==2)return "Partly cloudy";if(code==3)return "Overcast";
  if(code==45||code==48)return "Fog";if(code>=51&&code<=57)return "Drizzle";if(code>=61&&code<=67)return "Rain";
  if(code>=71&&code<=77)return "Snow";if(code>=80&&code<=82)return "Rain showers";if(code==85||code==86)return "Snow showers";
  if(code>=95&&code<=99)return "Thunderstorms";return "Unknown";
}
static const lv_image_dsc_t* art(int code){
  using namespace crowWeatherArt;
  if(code==0)return &sun;if(code==1||code==2)return &partly;if(code==3)return &cloud;
  if(code==45||code==48)return &fog;if((code>=51&&code<=67)||(code>=80&&code<=82))return &rain;
  if((code>=71&&code<=77)||code==85||code==86)return &snow;
  if(code>=95&&code<=99)return &thunder;return &unknown;
}
static void show(lv_obj_t*o,bool visible){if(o){if(visible)lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);}}
static void layout(bool visible){
#if LV_USE_KEYBOARD
  keyboardShown=visible&&keys&&crowInput::enabled;
  if(keys){if(keyboardShown){crowInput::clearFlag(keys,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keys,city);}else{crowInput::addFlag(keys,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keys,nullptr);}}
#else
  keyboardShown=false;
#endif
  show(hero,!keyboardShown);show(forecast,!keyboardShown);show(forecastTitle,!keyboardShown);show(hideBtn,keyboardShown);
}
static void showKeys(lv_event_t*){if(win&&!token&&crowInput::enabled)layout(true);}
static void hideKeys(lv_event_t*){layout(false);}
static bool start(const char*s){
  if(!win||token)return false;
  if(!validCity(s)){networkLabel(status,"Enter a town or city (2-71 bytes).");return false;}
  lastAttempt=millis();
  auto&r=prepare(Job::Weather);crowSuiteNet::copy(r.city,sizeof(r.city),s);
  if(!submit(token,status))return false;
  crowSuiteNet::copy(requested,sizeof(requested),s);
  layout(false);netDisable(goBtn,true);netDisable(refreshBtn,true);return true;
}
static void query(lv_event_t*){if(win)start(lv_textarea_get_text(city));}
static void refresh(lv_event_t*){
  if(!win||token)return;
  if(hasForecast){if(start(remembered))lv_textarea_set_text(city,remembered);}
  else query(nullptr);
}
static void toggleAuto(lv_event_t*){
  if(!win)return;automatic=!automatic;lastAttempt=millis();
  networkLabel(lv_obj_get_child(autoBtn,0),automatic?"Auto 15m: On":"Auto 15m: Off");
}
static lv_obj_t* centered(lv_obj_t*p,const char*s,int x,int y,int w,const lv_font_t*f=&lv_font_montserrat_14){
  auto*l=crowApps::label(p,s,x,y,w,f);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);return l;
}
static lv_obj_t* lineBox(lv_obj_t*p,int x,int y,int w,int h,uint32_t color){
  auto*o=crowApps::box(p,x,y,w,h,color);lv_obj_set_style_border_width(o,0,0);lv_obj_set_style_radius(o,0,0);return o;
}
static void tempDigits(float value){
  char b[8]="--";
  if(isfinite(value)&&value>=-99.4f&&value<=99.4f)snprintf(b,sizeof(b),"%d",(int)roundf(value));
  unsigned n=strlen(b);for(unsigned i=0;i<3;++i){if(i<n){retro::setImage(digits[i],crowWeatherArt::digit(b[i]));show(digits[i],true);}else show(digits[i],false);}
  lv_obj_set_pos(unit,174+n*crowWeatherArt::DIGIT_W+3,76);
}
static void dateLabels(unsigned i,const char*date){
  static const char* const names[]={"Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday"};
  static const char* const months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  int y=0,m=0,d=0;char b[24];
  if(!crowSuiteNet::dateParts(date,y,m,d)){networkLabel(dayName[i],i==0?"Today":"--");networkLabel(dayDate[i],"--");return;}
  static const int t[]={0,3,2,5,0,3,5,1,4,6,2,4};int a=y-(m<3);
  int wd=(a+a/4-a/100+a/400+t[m-1]+d+6)%7;
  networkLabel(dayName[i],i==0?"Today":names[wd]);
  snprintf(b,sizeof(b),"%d %s",d,months[m-1]);networkLabel(dayDate[i],b);
}
static void complete(const Result&r){
  if(!win||r.token!=token)return;token=0;networkLabel(status,r.status);
  if(!r.ok){if(hasForecast){char error[160];snprintf(error,sizeof(error),"Previous forecast retained: %.124s",r.status);networkLabel(status,error);}return;}
  hasForecast=true;
  if(strcmp(remembered,requested)){crowSuiteNet::copy(remembered,sizeof(remembered),requested);saveDirty=true;}
  networkLabel(place,r.place);tempDigits(r.temperature);
  retro::setImage(currentIcon,art(r.code));
  networkLabel(condition,conditionName(r.code));char b[96];
  snprintf(b,sizeof(b),"High %.0f C   |   Low %.0f C",r.hi[0],r.lo[0]);networkLabel(hilo,b);
  if(isfinite(r.feelsLike))snprintf(b,sizeof(b),"%.0f C",r.feelsLike);else snprintf(b,sizeof(b),"--");networkLabel(metric[0],b);
  snprintf(b,sizeof(b),"%.0f%%",r.humidity);networkLabel(metric[1],b);
  snprintf(b,sizeof(b),"%.0f km/h",r.wind);networkLabel(metric[2],b);
  if(isfinite(r.precipChance))snprintf(b,sizeof(b),"%.0f%%",r.precipChance);else snprintf(b,sizeof(b),"--");networkLabel(metric[3],b);
  for(unsigned i=0;i<DAYS;++i){
    dateLabels(i,r.day[i]);retro::setImage(dayIcon[i],art(r.codes[i]));networkLabel(dayCondition[i],conditionName(r.codes[i]));
    snprintf(b,sizeof(b),"%.0f C",r.hi[i]);networkLabel(dayHigh[i],b);
    snprintf(b,sizeof(b),"%.0f C",r.lo[i]);networkLabel(dayLow[i],b);
  }
  snprintf(b,sizeof(b),"Forecast: %s (local)",r.observed);networkLabel(observed,b);
  networkLabel(status,"Forecast loaded.");
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  abandon(token);
#if LV_USE_KEYBOARD
  if(keys)lv_keyboard_set_textarea(keys,nullptr);
#endif
  win=city=status=place=condition=hilo=hero=forecast=forecastTitle=currentIcon=unit=goBtn=refreshBtn=autoBtn=keys=hideBtn=observed=nullptr;
  for(auto &p:digits)p=nullptr;for(auto &p:metric)p=nullptr;
  for(unsigned i=0;i<DAYS;++i)dayName[i]=dayDate[i]=dayIcon[i]=dayCondition[i]=dayHigh[i]=dayLow[i]=nullptr;
  keyboardShown=hasForecast=automatic=false;requested[0]=0;
}
static void tick(){
  saveTick();if(!win)return;
  if(keyboardShown&&!crowInput::enabled)layout(false);
  netDisable(goBtn,token!=0);netDisable(refreshBtn,token!=0);
  // No background traffic after close, while editing, or while another app owns the desktop/network.
  if(automatic&&hasForecast&&!keyboardShown&&!token&&g_active_window==win&&uiConnected&&!crowSuiteNet::busy()&&
     (!utilityNetworkBusy||!utilityNetworkBusy())&&!strcmp(lv_textarea_get_text(city),remembered)&&
     uint32_t(millis()-lastAttempt)>=AUTO_MS)start(remembered);
}
static void open(){
  if(win){set_active(win);return;}
  lastAttempt=millis();automatic=hasForecast=keyboardShown=false;
  win=make_window("Weather",60,5,904,538);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  city=field(win,"Town or city",12,40,626,42,71);lv_obj_set_style_text_font(city,&lv_font_montserrat_16,0);lv_textarea_set_text(city,remembered);
  goBtn=netButton(win,"Search",646,40,100,42,query);
  crowPlatinum::flat(goBtn,0x202020);crowPlatinum::flat(goBtn,0x555555,LV_STATE_PRESSED);crowPlatinum::flat(goBtn,0x777777,LV_STATE_DISABLED);
  lv_obj_set_style_text_color(lv_obj_get_child(goBtn,0),lv_color_hex(0xFFFFFF),0);
  refreshBtn=netButton(win,"Refresh",754,40,124,42,refresh);
  hero=crowApps::box(win,12,94,866,205,0xFFFFFF);
  place=crowApps::label(hero,"Choose a location",18,13,492,&lv_font_montserrat_24);
  currentIcon=retro::image(hero,&crowWeatherArt::unknown);lv_obj_set_pos(currentIcon,61,91);
#if LV_USE_IMAGE
  lv_image_set_pivot(currentIcon,28,28);lv_image_set_scale(currentIcon,512);
#endif
  // Native, flash-backed numeric artwork means the headline is large even if
  // only Montserrat 14/16/24 are enabled in this LVGL configuration.
  for(unsigned i=0;i<3;++i){digits[i]=retro::image(hero,crowWeatherArt::digit('-'));lv_obj_set_pos(digits[i],174+i*crowWeatherArt::DIGIT_W,66);}
  unit=crowApps::label(hero,"°C",244,76,42,&lv_font_montserrat_24);tempDigits(NAN);
  condition=crowApps::label(hero,"Search for a town",174,127,342,&lv_font_montserrat_24);
  hilo=crowApps::label(hero,"High --   |   Low --",174,166,342,&lv_font_montserrat_14);
  auto*metrics=lineBox(hero,524,1,340,201,0xD0D0D0);
  lineBox(metrics,0,0,1,201,0x292929);lineBox(metrics,170,0,1,201,0xC2C2C2);lineBox(metrics,0,100,340,1,0xC2C2C2);
  const char* const labels[]={"Feels like","Humidity","Wind","Precip. chance"};
  const lv_image_dsc_t* const icons[]={&crowWeatherArt::thermometer,&crowWeatherArt::drop,&crowWeatherArt::wind,&crowWeatherArt::rainSmall};
  for(unsigned i=0;i<4;++i){
    int x=15+(i%2)*170,y=14+(i/2)*100;
    auto*im=retro::image(metrics,icons[i]);lv_obj_set_pos(im,x,y);
    crowApps::label(metrics,labels[i],x+28,y+4,124,&lv_font_montserrat_14);
    metric[i]=crowApps::label(metrics,"--",x,y+33,150,&lv_font_montserrat_24);
    if(i==3)crowApps::label(metrics,"Today's max",x,y+65,150,&lv_font_montserrat_12);
  }
  forecastTitle=crowApps::label(win,"5-day forecast",12,311,866,&lv_font_montserrat_16);
  forecast=crowApps::box(win,12,335,866,143,0xFFFFFF);
  for(unsigned i=0;i<DAYS;++i){
    int x=1+(864*i)/DAYS,w=(864*(i+1))/DAYS-(864*i)/DAYS;
    auto*card=lineBox(forecast,x,1,w,140,(i%2==0)?0xD0D0D0:0xFFFFFF);
    if(i)lineBox(card,0,0,1,140,0xBBBBBB);
    dayName[i]=centered(card,i==0?"Today":"--",2,7,w-4,&lv_font_montserrat_16);
    dayDate[i]=centered(card,"--",2,28,w-4,&lv_font_montserrat_12);
    dayIcon[i]=retro::image(card,&crowWeatherArt::unknown);lv_obj_set_pos(dayIcon[i],(w-56)/2,43);
    dayCondition[i]=centered(card,"--",2,101,w-4,&lv_font_montserrat_12);
    dayHigh[i]=centered(card,"--",5,119,w/2-8,&lv_font_montserrat_16);
    dayLow[i]=centered(card,"--",w/2+3,119,w/2-8,&lv_font_montserrat_16);lv_obj_set_style_text_color(dayLow[i],lv_color_hex(0x666666),0);
  }
  crowApps::label(win,"Open-Meteo  |  High / low (C)",12,481,320,&lv_font_montserrat_12);
  observed=crowApps::label(win,"Forecast time: --",330,481,548,&lv_font_montserrat_12);lv_obj_set_style_text_align(observed,LV_TEXT_ALIGN_RIGHT,0);
  status=crowApps::label(win,"Search for a town or press Refresh.",12,501,694,&lv_font_montserrat_14);
  autoBtn=netButton(win,"Auto 15m: Off",723,495,155,27,toggleAuto);
  lv_obj_add_event_cb(city,query,LV_EVENT_READY,nullptr);
#if LV_USE_KEYBOARD
  keys=keyboard(win,city,12,100,866,326);web::webKeyboardStyle(keys);
  lv_obj_add_event_cb(city,showKeys,LV_EVENT_PRESSED,nullptr);lv_obj_add_event_cb(keys,query,LV_EVENT_READY,nullptr);lv_obj_add_event_cb(keys,hideKeys,LV_EVENT_CANCEL,nullptr);
  hideBtn=netButton(win,"Hide keyboard",352,433,185,42,hideKeys);
#endif
  layout(false);tick();
}
} // weather

namespace mail {
struct Account{char imap[96],smtp[96],user[128],password[128];};
// A single versioned NVS record prevents mismatched host/user/password updates.
// Password storage is opt-in; NVS is not assumed to be encrypted.
struct StoredAccount{uint32_t version;uint8_t remember,reserved[3];Account data;};
static constexpr uint32_t ACCOUNT_VERSION=0x4D414901;
static Account account{},pendingAccount{};
static Preferences prefs;
static bool prefOK=false,rememberPassword=false,pendingRemember=false;
enum class AccountSave:uint8_t{Idle,Pending,Success,Error};
static std::atomic<AccountSave> accountSave{AccountSave::Idle};
static bool detailsReady(const Account&a){
  return memchr(a.imap,0,sizeof(a.imap))&&memchr(a.smtp,0,sizeof(a.smtp))&&memchr(a.user,0,sizeof(a.user))&&
    crowSuiteNet::hostOK(a.imap)&&crowSuiteNet::hostOK(a.smtp)&&crowSuiteNet::addressOK(a.user);
}
static void init(){
  crowSuiteNet::wipe(&account,sizeof(account));rememberPassword=false;
  prefOK=prefs.begin("crow-mail",false);
  StoredAccount stored{};
  if(prefOK&&prefs.getBytesLength("profile")==sizeof(stored)&&
     prefs.getBytes("profile",&stored,sizeof(stored))==sizeof(stored)&&
     stored.version==ACCOUNT_VERSION&&stored.remember<=1&&detailsReady(stored.data)){
    account=stored.data;
    rememberPassword=stored.remember&&memchr(account.password,0,sizeof(account.password))&&
      crowSuiteNet::ascii(account.password,sizeof(account.password),true);
    if(!rememberPassword)crowSuiteNet::wipe(account.password,sizeof(account.password));
  }
  crowSuiteNet::wipe(&stored,sizeof(stored));
}
static void service(){
  if(accountSave.load()!=AccountSave::Pending)return;
  StoredAccount stored{};stored.version=ACCOUNT_VERSION;stored.remember=pendingRemember?1:0;
  stored.data=pendingAccount;
  if(!pendingRemember)crowSuiteNet::wipe(stored.data.password,sizeof(stored.data.password));
  bool ok=prefOK&&prefs.putBytes("profile",&stored,sizeof(stored))==sizeof(stored);
  crowSuiteNet::wipe(&stored,sizeof(stored));
  accountSave.store(ok?AccountSave::Success:AccountSave::Error);
}
static bool accountSaving(){return accountSave.load()!=AccountSave::Idle;}
static lv_obj_t *win=nullptr,*profileWin=nullptr,*composeWin=nullptr,*status=nullptr,*panel=nullptr,*text=nullptr,*rows[6]{},*inboxBtn=nullptr,*newBtn=nullptr,
  *imapField=nullptr,*smtpField=nullptr,*userField=nullptr,*passField=nullptr,*profileStatus=nullptr,*toField=nullptr,*subjectField=nullptr,*bodyField=nullptr,*composeStatus=nullptr,*sendBtn=nullptr,
  *profileKeys=nullptr,*composeKeys=nullptr,*rememberBox=nullptr,*saveAccountBtn=nullptr;
static uint32_t token=0,validity=0,noticeValidity=0,noticeUid=0;static unsigned count=0;static bool noticeBaseline=false;
static crowSuiteNet::MailItem items[6]{};
static bool profileReady(){return detailsReady(account)&&*account.password;}
static void requestAccount(crowSuiteNet::Request&r){
  crowSuiteNet::copy(r.imap,sizeof(r.imap),account.imap);crowSuiteNet::copy(r.smtp,sizeof(r.smtp),account.smtp);
  crowSuiteNet::copy(r.user,sizeof(r.user),account.user);crowSuiteNet::copy(r.password,sizeof(r.password),account.password);
}
static void profileDeleted(lv_event_t*e){
  if(lv_event_get_target(e)!=profileWin)return;
#if LV_USE_KEYBOARD
  if(profileKeys)lv_keyboard_set_textarea(profileKeys,nullptr);
#endif
  profileWin=imapField=smtpField=userField=passField=profileStatus=profileKeys=rememberBox=saveAccountBtn=nullptr;
}
static void composeDeleted(lv_event_t*e){
  if(lv_event_get_target(e)!=composeWin)return;
#if LV_USE_KEYBOARD
  if(composeKeys)lv_keyboard_set_textarea(composeKeys,nullptr);
#endif
  composeWin=toField=subjectField=bodyField=composeStatus=sendBtn=composeKeys=nullptr;
}
#if LV_USE_KEYBOARD
static void mailKeyboardStyle(lv_obj_t*kb){
  crowPlatinum::flat(kb,0xEEEEEE,LV_PART_MAIN);
  crowPlatinum::flat(kb,0xD0D0D0,LV_PART_ITEMS);
  crowPlatinum::flat(kb,0xD0D0D0,LV_PART_ITEMS|LV_STATE_CHECKED);
  crowPlatinum::flat(kb,0xADADAD,LV_PART_ITEMS|LV_STATE_PRESSED);
  crowPlatinum::flat(kb,0xADADAD,LV_PART_ITEMS|LV_STATE_CHECKED|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(kb,C_BLACK,LV_PART_ITEMS|LV_STATE_CHECKED|LV_STATE_PRESSED);
  lv_obj_set_style_border_color(kb,C_DARK,LV_PART_ITEMS);
  lv_obj_set_style_border_width(kb,1,LV_PART_ITEMS);
  lv_obj_set_style_radius(kb,4,LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(kb,0,LV_PART_ITEMS);
  lv_obj_set_style_text_font(kb,crowAccess::keyFont(&lv_font_montserrat_16),0);
  lv_obj_set_style_text_font(kb,crowAccess::keyFont(&lv_font_montserrat_16),LV_PART_ITEMS);
}
#endif
static void rowsUpdate(){
  if(!win)return;
  for(unsigned i=0;i<6;++i){if(i<count){char b[320];snprintf(b,sizeof(b),"%s\n%s",items[i].title,items[i].from);networkLabel(lv_obj_get_child(rows[i],0),b);lv_obj_remove_flag(rows[i],LV_OBJ_FLAG_HIDDEN);}
    else lv_obj_add_flag(rows[i],LV_OBJ_FLAG_HIDDEN);}
}
static void applyProfile(lv_event_t*){
  if(token||accountSaving()){networkLabel(profileStatus,"Wait for the active operation.");return;}
  const char *i=lv_textarea_get_text(imapField),*s=lv_textarea_get_text(smtpField),*u=lv_textarea_get_text(userField),*p=lv_textarea_get_text(passField);
  bool remember=lv_obj_has_state(rememberBox,LV_STATE_CHECKED);
  if(!crowSuiteNet::hostOK(i)||!crowSuiteNet::hostOK(s)||!crowSuiteNet::addressOK(u)){
    networkLabel(profileStatus,"Enter both hostnames and your email address.");return;}
  // An empty password preserves the session/saved password ONLY for an
  // unchanged identity. Never reuse a password when any server/user changes.
  if(!*p&&!strcmp(i,account.imap)&&!strcmp(s,account.smtp)&&!strcmp(u,account.user))p=account.password;
  if((*p&&!crowSuiteNet::ascii(p,128,true))||(remember&&!*p)){
    networkLabel(profileStatus,"Enter a valid app password to remember it.");return;}
  crowSuiteNet::wipe(&pendingAccount,sizeof(pendingAccount));
  crowSuiteNet::copy(pendingAccount.imap,sizeof(pendingAccount.imap),i);crowSuiteNet::copy(pendingAccount.smtp,sizeof(pendingAccount.smtp),s);
  crowSuiteNet::copy(pendingAccount.user,sizeof(pendingAccount.user),u);crowSuiteNet::copy(pendingAccount.password,sizeof(pendingAccount.password),p);
  pendingRemember=remember;
  accountSave.store(AccountSave::Pending);netDisable(saveAccountBtn,true);
  networkLabel(profileStatus,"Saving account to internal flash...");
  if(status)networkLabel(status,"Saving account...");
}
static void accountSaveTick(){
  AccountSave state=accountSave.load();if(state!=AccountSave::Success&&state!=AccountSave::Error)return;
  if(state==AccountSave::Success){
    if(strcmp(account.imap,pendingAccount.imap)||strcmp(account.user,pendingAccount.user)){noticeBaseline=false;noticeValidity=noticeUid=0;}
    crowSuiteNet::wipe(&account,sizeof(account));account=pendingAccount;rememberPassword=pendingRemember;
    if(!win&&!rememberPassword)crowSuiteNet::wipe(account.password,sizeof(account.password));
    count=0;validity=0;crowSuiteNet::wipe(items,sizeof(items));
    if(win){
      rowsUpdate();setReader(panel,text,profileReady()?"Account saved. Press Inbox to fetch latest messages.":"Account saved. Open Account and enter your app password before refreshing.");
      networkLabel(status,rememberPassword?"Account and password saved.":profileReady()?"Account saved; password is for this session only.":"Account saved; app password required.");
    }
    if(profileWin){lv_textarea_set_text(passField,"");close(profileWin);if(win)set_active(win);}
  }else{
    if(profileStatus)networkLabel(profileStatus,"Save failed. Previous flash account retained. Try again.");
    if(status)networkLabel(status,"Mail account save failed.");
  }
  crowSuiteNet::wipe(&pendingAccount,sizeof(pendingAccount));pendingRemember=false;
  accountSave.store(AccountSave::Idle);
  if(saveAccountBtn)netDisable(saveAccountBtn,false);
}
static void profile(lv_event_t*){
  if(profileWin){set_active(profileWin);return;}
  profileWin=make_window("Mail - Account",42,4,940,540);lv_obj_add_event_cb(profileWin,profileDeleted,LV_EVENT_DELETE,nullptr);
  label(profileWin,"IMAP server (TLS 993)",12,40,440);label(profileWin,"SMTP server (TLS 465)",468,40,440);
  imapField=field(profileWin,"imap.example.com",12,61,442,42,95);
  smtpField=field(profileWin,"smtp.example.com",468,61,442,42,95);
  label(profileWin,"Email address / username",12,112,440);label(profileWin,"App password",468,112,440);
  userField=field(profileWin,"you@example.com",12,133,442,42,127);
  passField=field(profileWin,*account.password?"Password set; leave blank to keep":"App password",468,133,442,42,127,true);
  lv_obj_t *accountFields[]={imapField,smtpField,userField,passField};for(auto*f:accountFields)lv_obj_set_style_text_font(f,&lv_font_montserrat_16,0);
  lv_textarea_set_text(imapField,account.imap);lv_textarea_set_text(smtpField,account.smtp);lv_textarea_set_text(userField,account.user);
  rememberBox=lv_checkbox_create(profileWin);lv_checkbox_set_text(rememberBox,"Remember password");
  lv_obj_set_pos(rememberBox,12,189);lv_obj_set_style_text_font(rememberBox,&lv_font_montserrat_16,0);
  crowPlatinum::checkboxStyle(rememberBox);
  if(rememberPassword)lv_obj_add_state(rememberBox,LV_STATE_CHECKED);
  saveAccountBtn=netButton(profileWin,"Save account",740,185,170,42,applyProfile);
  label(profileWin,"Saved passwords may be readable from device flash.",255,186,470);
  profileStatus=label(profileWin,accountSaving()?"Saving account...":"Servers and email address are always saved.",12,222,716);
  netDisable(saveAccountBtn,accountSaving());
#if LV_USE_KEYBOARD
  profileKeys=keyboard(profileWin,imapField,12,245,900,270);
  mailKeyboardStyle(profileKeys);
  bind(profileKeys,smtpField);bind(profileKeys,userField);bind(profileKeys,passField);
  if(!crowInput::enabled)networkLabel(profileStatus,"Enable the on-screen keyboard in System settings, or use Bluetooth.");
#else
  networkLabel(profileStatus,"On-screen keyboard unavailable in this build. Use a physical keyboard.");
#endif
}
static void refresh(lv_event_t*){
  if(accountSaving())return;
  if(!profileReady()){profile(nullptr);return;}
  auto&r=prepare(Job::Inbox);requestAccount(r);submit(token,status);
}
static void read(lv_event_t*e){
  unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i>=count||!profileReady()||token||accountSaving())return;
  auto&r=prepare(Job::ReadMail);requestAccount(r);r.uid=items[i].uid;r.validity=validity;submit(token,status);
}
static void send(lv_event_t*){
  if(!profileReady()||token||accountSaving())return;
  const char*t=lv_textarea_get_text(toField),*s=lv_textarea_get_text(subjectField),*b=lv_textarea_get_text(bodyField);
  if(!crowSuiteNet::addressOK(t)||!crowSuiteNet::ascii(s,128,true)||!*b||strlen(b)>=sizeof(draft.body)){networkLabel(composeStatus,"Enter one recipient, ASCII subject and up to 1535 bytes of text.");return;}
  auto&r=prepare(Job::SendMail);requestAccount(r);crowSuiteNet::copy(r.to,sizeof(r.to),t);crowSuiteNet::copy(r.subject,sizeof(r.subject),s);crowSuiteNet::copy(r.body,sizeof(r.body),b);
  submit(token,composeStatus);
}
static void compose(lv_event_t*){
  if(accountSaving())return;
  if(composeWin){set_active(composeWin);return;}
  if(!profileReady()){profile(nullptr);return;}
  composeWin=make_window("Mail - New Message",68,5,888,536);lv_obj_add_event_cb(composeWin,composeDeleted,LV_EVENT_DELETE,nullptr);
  label(composeWin,"To",12,48,45);toField=field(composeWin,"recipient@example.com",70,39,790,38,127);
  label(composeWin,"Subject",12,92,60);subjectField=field(composeWin,"Subject",70,82,790,38,127);
  bodyField=field(composeWin,"Write message here...",12,126,848,138,1535,false,true);lv_obj_set_style_text_font(bodyField,crowAccess::textFont(&lv_font_montserrat_14),0);
  sendBtn=netButton(composeWin,"Send email",12,271,150,38,send);
  composeStatus=label(composeWin,"Send submits the message to your SMTP server.",174,277,685);
#if LV_USE_KEYBOARD
  composeKeys=keyboard(composeWin,bodyField,12,320,848,190);
  mailKeyboardStyle(composeKeys);bind(composeKeys,toField);bind(composeKeys,subjectField);
#endif
}
static void complete(const Result&r){
  if(!win||r.token!=token)return;token=0;networkLabel(status,r.status);
  if(r.job==Job::SendMail){crowCoreEvents::post(crowCoreEvents::Source::Mail,r.ok?"Email sent":"Email send failed",!r.ok,true);if(composeStatus)networkLabel(composeStatus,r.status);if(r.ok&&composeWin){lv_textarea_set_text(bodyField,"");close(composeWin);set_active(win);}return;}
  if(!r.ok){crowCoreEvents::post(crowCoreEvents::Source::Mail,"Mail request failed",true,true);return;}
  if(r.job==Job::Inbox){
    uint32_t newest=0;for(unsigned i=0;i<r.mailCount&&i<6;++i)if(r.messages[i].uid>newest)newest=r.messages[i].uid;
    if(noticeBaseline&&noticeValidity==r.validity&&newest>noticeUid)crowCoreEvents::post(crowCoreEvents::Source::Mail,"New mail found on Inbox refresh",false,true);
    else crowCoreEvents::post(crowCoreEvents::Source::Mail,"Inbox refreshed");
    if(!noticeBaseline||noticeValidity!=r.validity){noticeBaseline=true;noticeValidity=r.validity;noticeUid=newest;}else if(newest>noticeUid)noticeUid=newest;
    count=r.mailCount;validity=r.validity;memcpy(items,r.messages,sizeof(items));rowsUpdate();setReader(panel,text,count?"Select a message on the left.":"Inbox is empty.");}
  else setReader(panel,text,r.text);
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)==win){abandon(token);win=status=panel=text=inboxBtn=newBtn=nullptr;count=0;validity=0;
    if(profileWin)close(profileWin);if(composeWin)close(composeWin);
    // Public account details stay available; non-remembered passwords are
    // discarded on closing Mail. Remembered passwords are needed next time.
    if(!rememberPassword)crowSuiteNet::wipe(account.password,sizeof(account.password));
    crowSuiteNet::wipe(items,sizeof(items));}
}
static void tick(){accountSaveTick();if(win){bool busy=token!=0||accountSaving();netDisable(inboxBtn,busy);netDisable(newBtn,busy);
  for(unsigned i=0;i<count;++i)netDisable(rows[i],busy);if(sendBtn)netDisable(sendBtn,busy);if(saveAccountBtn)netDisable(saveAccountBtn,busy);}}
static void open(){
  if(win){set_active(win);return;}
  win=make_window("Mail",42,5,940,536);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  netButton(win,"Account",12,40,134,40,profile);inboxBtn=netButton(win,"Inbox / refresh",154,40,172,40,refresh);newBtn=netButton(win,"New message",334,40,168,40,compose);
  label(win,"TLS | read-only Inbox",518,50,392);
  auto*list=crowApps::box(win,12,91,336,373,0xEEEEEE);
  for(unsigned i=0;i<6;++i){rows[i]=netButton(list,"",5,5+i*60,322,55,read,(void*)(uintptr_t)i);auto*l=lv_obj_get_child(rows[i],0);lv_obj_set_width(l,306);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);}
  panel=reader(win,text,356,91,562,373);
  status=label(win,profileReady()?"Account ready. Press Inbox / refresh.":detailsReady(account)?"Account details saved. Enter your app password.":"Open Account to configure your mail server.",12,475,908);
  rowsUpdate();setReader(panel,text,"Mail supports TLS IMAP and SMTP with an app password.\nInbox is read-only; raw message body previews are limited. No attachments or OAuth in this version.");tick();
}
} // mail

namespace calendar {
struct Event {uint32_t date; char note[100];};
struct Data {uint32_t version;Event events[32];};
static constexpr uint32_t CROW_CALENDAR_VERSION=0xCA190001;
static Data data{},pending{};
static Preferences prefs;
static bool prefOK=false;
static uint32_t lastReminderDate=0,lastReminderMinute=UINT32_MAX;
enum class Save : uint8_t { Idle, Pending, Success, Error };
static std::atomic<Save> saveState{Save::Idle};
static lv_obj_t *win=nullptr,*monthLabel=nullptr,*dateLabel=nullptr,*note=nullptr,*status=nullptr,*saveBtn=nullptr,*delBtn=nullptr,*keys=nullptr,*days[42]{};
static int year=2026,month=1,day=1;
static bool leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
static int mdays(int y,int m){static const uint8_t lens[]={31,28,31,30,31,30,31,31,30,31,30,31};return m>=1&&m<=12?lens[m-1]+(m==2&&leap(y)):0;}
static uint32_t dateKey(int y,int m,int d){return (uint32_t)(y*10000+m*100+d);}
static bool validDate(uint32_t d){int y=d/10000,m=(d/100)%100,day=d%100;return y>=2000&&y<=2099&&day>=1&&day<=mdays(y,m);}
static int weekday(int y,int m,int d){static const int t[]={0,3,2,5,0,3,5,1,4,6,2,4};if(m<3)--y;return (y+y/4-y/100+y/400+t[m-1]+d+6)%7;} // Mon=0
static Event* find(Data&d,uint32_t date){for(auto&e:d.events)if(e.date==date)return &e;return nullptr;}
static void init(){
  data.version=CROW_CALENDAR_VERSION;prefOK=prefs.begin("crow-calendar",false);
  if(prefOK&&prefs.getBytesLength("events")==sizeof(data)){
    Data read{};if(prefs.getBytes("events",&read,sizeof(read))==sizeof(read)&&read.version==CROW_CALENDAR_VERSION){
      data=read;for(auto&e:data.events)if(e.date&&(!validDate(e.date)||!memchr(e.note,0,sizeof(e.note))))e={};
    }
  }
}
static void service(){if(saveState.load()==Save::Pending){bool ok=prefOK&&prefs.putBytes("events",&pending,sizeof(pending))==sizeof(pending);saveState.store(ok?Save::Success:Save::Error);}}
static bool todayDate(int&y,int&m,int&d){
  if(!crowSuiteNet::clockOK())return false;time_t now=time(nullptr);struct tm z{};localtime_r(&now,&z);
  y=z.tm_year+1900;m=z.tm_mon+1;d=z.tm_mday;return y>=2000&&y<=2099;
}
static void hideKeys(){
#if LV_USE_KEYBOARD
  if(keys)crowInput::addFlag(keys,LV_OBJ_FLAG_HIDDEN);
#endif
}
static void showKeys(lv_event_t*){
#if LV_USE_KEYBOARD
  if(keys&&crowInput::enabled){crowInput::clearFlag(keys,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keys,note);}
#endif
}
static void render(){
  static const char*names[]={"January","February","March","April","May","June","July","August","September","October","November","December"};
  char b[64];snprintf(b,sizeof(b),"%s %d",names[month-1],year);networkLabel(monthLabel,b);
  int first=weekday(year,month,1),last=mdays(year,month);
  for(int i=0;i<42;++i){int d=i-first+1;auto*o=days[i];bool show=d>=1&&d<=last;
    if(!show){lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);continue;}
    lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);bool event=find(data,dateKey(year,month,d))!=nullptr;
    snprintf(b,sizeof(b),event?"%d\n*":"%d",d);networkLabel(lv_obj_get_child(o,0),b);
    lv_obj_set_style_bg_color(o,lv_color_hex(d==day?0xB7CCC9:event?0xD6E8D7:0xECEFEF),0);
  }
  snprintf(b,sizeof(b),"%02d/%02d/%04d",day,month,year);networkLabel(dateLabel,b);
  Event*e=find(data,dateKey(year,month,day));lv_textarea_set_text(note,e?e->note:"");
}
static void select(lv_event_t*e){int i=(int)(intptr_t)lv_event_get_user_data(e),d=i-weekday(year,month,1)+1;if(d>=1&&d<=mdays(year,month)){day=d;hideKeys();render();networkLabel(status,"Select a day, write a note and Save.");}}
static void step(lv_event_t*e){int delta=(int)(intptr_t)lv_event_get_user_data(e);int n=(year-2000)*12+month-1+delta;if(n<0||n>=1200)return;
  year=2000+n/12;month=1+n%12;day=1;hideKeys();render();}
static void today(lv_event_t*){int y,m,d;if(todayDate(y,m,d)){year=y;month=m;day=d;hideKeys();render();networkLabel(status,"Today's date.");}
  else networkLabel(status,"Clock not synchronized. Connect Wi-Fi for today's date.");}
static void save(lv_event_t*e){
  if(saveState.load()!=Save::Idle){networkLabel(status,"Saving; please wait.");return;}
  if(!prefOK){networkLabel(status,"Calendar storage unavailable.");return;}
  bool erase=(intptr_t)lv_event_get_user_data(e)==1;uint32_t date=dateKey(year,month,day);const char*s=lv_textarea_get_text(note);
  if(!erase&&(!s||!*s)){networkLabel(status,"Enter a note, or use Remove.");return;}
  if(!erase&&strlen(s)>=sizeof(data.events[0].note)){networkLabel(status,"Note is too long (99 bytes maximum).");return;}
  pending=data;Event*item=find(pending,date);
  if(erase){if(!item){networkLabel(status,"No saved note on this date.");return;}*item={};}
  else{if(!item)item=find(pending,0);if(!item){networkLabel(status,"Calendar is full (32 dates). Remove an old note.");return;}item->date=date;crowSuiteNet::copy(item->note,sizeof(item->note),s);}
  saveState.store(Save::Pending);hideKeys();networkLabel(status,"Saving to flash...");
}
// Optional reminder: begin the saved note with HH:MM (24-hour local time).
// One notice per saved date per boot, only while the panel is running.
static int reminderMinute(const char*s){
  if(!s||strlen(s)<5||s[2]!=':'||!isdigit((unsigned char)s[0])||!isdigit((unsigned char)s[1])||
     !isdigit((unsigned char)s[3])||!isdigit((unsigned char)s[4])||(s[5]&&s[5]!=' '&&s[5]!='\n'))return -1;
  int h=(s[0]-'0')*10+s[1]-'0',m=(s[3]-'0')*10+s[4]-'0';
  return h<24&&m<60?h*60+m:-1;
}
static void reminders(){
  if(!crowSuiteNet::clockOK())return;
  time_t now=time(nullptr);uint32_t minute=(uint32_t)(now/60);
  if(minute==lastReminderMinute)return;lastReminderMinute=minute;
  struct tm z{};localtime_r(&now,&z);uint32_t date=dateKey(z.tm_year+1900,z.tm_mon+1,z.tm_mday);
  if(date==lastReminderDate)return;
  Event*e=find(data,date);
  if(e&&reminderMinute(e->note)==z.tm_hour*60+z.tm_min){
    lastReminderDate=date;
    auto*w=make_window("Calendar Reminder",252,140,520,200);
    label(w,e->note,16,48,482,&lv_font_montserrat_24);
    label(w,"Close this window to dismiss.",16,152,482);
  }
}
static void tick(){
  Save s=saveState.load();
  if(s==Save::Success||s==Save::Error){if(s==Save::Success)data=pending;saveState.store(Save::Idle);
    if(win){if(s==Save::Success)render();networkLabel(status,s==Save::Success?"Calendar saved.":"Save failed; previous notes retained.");}}
  if(win){bool busy=saveState.load()!=Save::Idle;netDisable(saveBtn,busy);netDisable(delBtn,busy);}
  reminders();
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win)win=monthLabel=dateLabel=note=status=saveBtn=delBtn=keys=nullptr;}
static void open(){
  if(win){set_active(win);return;}
  int y,m,d;bool clock=todayDate(y,m,d);if(clock){year=y;month=m;day=d;}
  win=make_window("Calendar",56,5,912,535);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  netButton(win,"Previous",12,40,100,38,step,(void*)(intptr_t)-1);
  monthLabel=label(win,"",124,49,270,&lv_font_montserrat_24);
  netButton(win,"Next",430,40,100,38,step,(void*)(intptr_t)1);
  netButton(win,"Today",540,40,84,38,today);
  static const char*daysText[]={"Mon","Tue","Wed","Thu","Fri","Sat","Sun"};
  for(int i=0;i<7;++i){auto*l=label(win,daysText[i],12+i*85,90,80);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);}
  for(int i=0;i<42;++i)days[i]=netButton(win,"",12+(i%7)*85,111+(i/7)*58,80,54,select,(void*)(intptr_t)i);
  dateLabel=label(win,"",620,95,266,&lv_font_montserrat_24);
  label(win,"Appointment / note",620,132,266);
  note=field(win,"Add a note for this date",620,153,266,90,99,false,true);
  saveBtn=netButton(win,"Save",620,250,128,40,save,nullptr);delBtn=netButton(win,"Remove",756,250,130,40,save,(void*)(intptr_t)1);
  label(win,"* marks a saved appointment.\nOne note per date; up to 32 dates.\nStart with HH:MM for a reminder.",620,310,266);
  status=label(win,clock?"Select a day, write a note and Save.":"Clock not set. Browse dates manually or connect Wi-Fi.",12,478,874);
#if LV_USE_KEYBOARD
  keys=keyboard(win,note,12,302,874,168);crowInput::addFlag(keys,LV_OBJ_FLAG_HIDDEN);lv_obj_add_event_cb(note,showKeys,LV_EVENT_PRESSED,nullptr);
#endif
  render();tick();
}
} // calendar

namespace games {
enum class Mode:uint8_t{Home,Minefield,Slide,Memory};
static Mode mode=Mode::Home;
static lv_obj_t *win=nullptr,*board=nullptr,*status=nullptr,*modeBtn=nullptr,*cells[64]{};
static bool mines[64]{},opened[64]{},flags[64]{},started=false,ended=false,flagMode=false;
static uint8_t adjacent[64]{},tiles[16]{},pairs[16]{};
static bool matched[16]{},revealed[16]{};
static int first=-1,second=-1,blank=15,moves=0;static uint32_t flipAt=0;
static unsigned rng(unsigned n){return n?esp_random()%n:0;}
static void resetBoard(){if(board)lv_obj_del(board);board=nullptr;memset(cells,0,sizeof(cells));board=crowApps::box(win,12,94,756,355,0xFFFFFF);}
static void state(const char*s){networkLabel(status,s);}
static bool neighbours(int a,int b){return abs(a%8-b%8)<=1&&abs(a/8-b/8)<=1&&a!=b;}
static void makeMines(int safe){
  memset(mines,0,sizeof(mines));memset(adjacent,0,sizeof(adjacent));
  // Bounded shuffle of all allowed locations; first clicked cell and its neighbours are safe.
  uint8_t pos[64];unsigned count=0;for(int i=0;i<64;++i)if(i!=safe&&!neighbours(i,safe))pos[count++]=i;
  for(unsigned i=count;i>1;--i){unsigned j=rng(i);uint8_t t=pos[i-1];pos[i-1]=pos[j];pos[j]=t;}
  for(unsigned i=0;i<10&&i<count;++i)mines[pos[i]]=true;
  for(int i=0;i<64;++i)for(int j=0;j<64;++j)if(mines[j]&&neighbours(i,j))++adjacent[i];
  started=true;
}
static void flood(int at){
  uint8_t q[64];unsigned read=0,write=0;
  if(flags[at]||mines[at]||opened[at])return;opened[at]=true;q[write++]=at;
  while(read<write){int i=q[read++];if(adjacent[i])continue;
    for(int j=0;j<64;++j)if(neighbours(i,j)&&!opened[j]&&!flags[j]&&!mines[j]){opened[j]=true;if(write<64)q[write++]=j;}}
}
static void mineRender(){
  unsigned count=0,openCount=0;
  for(int i=0;i<64;++i){char b[8]="";uint32_t bg=0xD0D0D0;if(opened[i]){++openCount;bg=0xFFFFFF;if(adjacent[i])snprintf(b,sizeof(b),"%u",adjacent[i]);}
    if(flags[i]){++count;bg=0xA0A0A0;strcpy(b,"F");}if(ended&&mines[i]){strcpy(b,"X");bg=0xA0A0A0;}
    networkLabel(lv_obj_get_child(cells[i],0),b);lv_obj_set_style_bg_color(cells[i],lv_color_hex(bg),0);
  }
  if(!ended&&openCount==54){ended=true;state("You cleared the minefield! Press New game to play again.");return;}
  if(!ended){char b[92];snprintf(b,sizeof(b),"Minefield | %s mode | %u / 10 flags | %u safe cells opened",flagMode?"Flag":"Reveal",count,openCount);state(b);}
}
static void mineClick(lv_event_t*e){if(ended)return;int i=(int)(intptr_t)lv_event_get_user_data(e);if(i<0||i>=64||opened[i])return;
  if(flagMode){flags[i]=!flags[i];mineRender();return;}if(flags[i])return;
  if(!started)makeMines(i);if(mines[i]){ended=true;mineRender();state("Mine hit. Press New game to try again.");}else{flood(i);mineRender();}}
static bool slideSwap(int i){if(i<0||i>=16||abs(i%4-blank%4)+abs(i/4-blank/4)!=1)return false;tiles[blank]=tiles[i];tiles[i]=0;blank=i;return true;}
static bool solved(){for(int i=0;i<15;++i)if(tiles[i]!=i+1)return false;return tiles[15]==0;}
static void slideRender(){
  for(int i=0;i<16;++i){char b[8]="";if(tiles[i])snprintf(b,sizeof(b),"%u",tiles[i]);networkLabel(lv_obj_get_child(cells[i],0),b);lv_obj_set_style_bg_color(cells[i],lv_color_hex(tiles[i]?0xD0D0D0:0xFFFFFF),0);}
  char b[90];if(solved()&&moves){ended=true;snprintf(b,sizeof(b),"Puzzle solved in %d moves!",moves);}else snprintf(b,sizeof(b),"Slide adjacent tiles into the blank. Moves: %d",moves);state(b);
}
static void slideClick(lv_event_t*e){if(!ended&&slideSwap((int)(intptr_t)lv_event_get_user_data(e))){++moves;slideRender();}}
static void memoryRender(){
  unsigned n=0;for(int i=0;i<16;++i){char b[2]={'?',0};if(revealed[i]||matched[i])b[0]='A'+pairs[i];if(matched[i])++n;
    networkLabel(lv_obj_get_child(cells[i],0),b);lv_obj_set_style_bg_color(cells[i],lv_color_hex(matched[i]?0xEEEEEE:revealed[i]?0xA0A0A0:0xD0D0D0),0);}
  char b[80];snprintf(b,sizeof(b),"Memory pairs | %u / 8 matched | %d turns",n/2,moves);
  if(n==16){snprintf(b,sizeof(b),"All pairs matched in %d turns!",moves);ended=true;}state(b);
}
static void memoryClick(lv_event_t*e){
  int i=(int)(intptr_t)lv_event_get_user_data(e);if(i<0||i>=16||ended||second>=0||revealed[i]||matched[i])return;
  revealed[i]=true;if(first<0)first=i;else{second=i;++moves;if(pairs[first]==pairs[second]){matched[first]=matched[second]=true;revealed[first]=revealed[second]=false;first=second=-1;}else flipAt=millis();}
  memoryRender();
}
static void newGame(lv_event_t*);
static void toggle(lv_event_t*){if(mode==Mode::Minefield&&!ended){flagMode=!flagMode;networkLabel(lv_obj_get_child(modeBtn,0),flagMode?"Flag mode":"Reveal mode");mineRender();}}
static void build(Mode m){
  mode=m;resetBoard();ended=false;moves=0;first=second=-1;started=false;flagMode=false;
  if(m==Mode::Minefield){
    memset(mines,0,sizeof(mines));memset(adjacent,0,sizeof(adjacent));memset(opened,0,sizeof(opened));memset(flags,0,sizeof(flags));
    for(int i=0;i<64;++i)cells[i]=netButton(board,"",204+(i%8)*44,3+(i/8)*43,40,39,mineClick,(void*)(intptr_t)i);
    lv_obj_remove_flag(modeBtn,LV_OBJ_FLAG_HIDDEN);networkLabel(lv_obj_get_child(modeBtn,0),"Reveal mode");mineRender();
  }else if(m==Mode::Slide){
    for(int i=0;i<16;++i)tiles[i]=(i+1)%16;blank=15;
    for(unsigned j=0;j<180;++j){int legal[4],count=0;for(int i=0;i<16;++i)if(abs(i%4-blank%4)+abs(i/4-blank/4)==1)legal[count++]=i;slideSwap(legal[rng(count)]);}
    if(solved())slideSwap(blank-1);
    for(int i=0;i<16;++i){cells[i]=netButton(board,"",210+(i%4)*84,10+(i/4)*83,78,77,slideClick,(void*)(intptr_t)i);lv_obj_set_style_text_font(lv_obj_get_child(cells[i],0),&lv_font_montserrat_24,0);}
    lv_obj_add_flag(modeBtn,LV_OBJ_FLAG_HIDDEN);slideRender();
  }else if(m==Mode::Memory){
    memset(revealed,0,sizeof(revealed));memset(matched,0,sizeof(matched));for(int i=0;i<16;++i)pairs[i]=i/2;
    for(int i=15;i>0;--i){unsigned j=rng(i+1);uint8_t t=pairs[i];pairs[i]=pairs[j];pairs[j]=t;}
    for(int i=0;i<16;++i){cells[i]=netButton(board,"",210+(i%4)*84,10+(i/4)*83,78,77,memoryClick,(void*)(intptr_t)i);lv_obj_set_style_text_font(lv_obj_get_child(cells[i],0),&lv_font_montserrat_24,0);}
    lv_obj_add_flag(modeBtn,LV_OBJ_FLAG_HIDDEN);memoryRender();
  }else{lv_obj_add_flag(modeBtn,LV_OBJ_FLAG_HIDDEN);label(board,"Choose a game in the Games folder.",30,28,690,&lv_font_montserrat_24);state("Touch or click to play.");}
}
static void choose(lv_event_t*e){build((Mode)(uintptr_t)lv_event_get_user_data(e));}
static void newGame(lv_event_t*){if(mode!=Mode::Home)build(mode);}
static void tick(){if(win&&mode==Mode::Memory&&second>=0&&(uint32_t)(millis()-flipAt)>=900){revealed[first]=revealed[second]=false;first=second=-1;memoryRender();}}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){win=board=status=modeBtn=nullptr;mode=Mode::Home;}}
static void openClassic(Mode m){
  crowGameCanvas::shutdown();
  if(win&&mode==m){set_active(win);return;}
  if(win)lv_obj_del(win);
  const char*title=m==Mode::Minefield?"Minefield":m==Mode::Slide?"Sliding Tiles":"Memory Pairs";
  win=make_window(title,112,15,800,500);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  netButton(win,"New game",12,40,146,40,newGame);modeBtn=netButton(win,"Reveal mode",168,40,172,40,toggle);
  status=label(win,"",12,461,758);build(m);
}
static lv_obj_t *launcher=nullptr,*launcherPanel=nullptr;
static unsigned launcherMask=0;
struct Entry{const char*name;const lv_image_dsc_t*icon;};
static const Entry entries[]={
  {"Minefield",&crowGamesArt::minefield},{"Sliding Tiles",&crowGamesArt::sliding},
  {"Memory Pairs",&crowGamesArt::memory},{"Word Search",&crowGamesArt::wordSearch},
  {"Solitaire",&crowGamesArt::solitaire},{"Chess",&crowGamesArt::chess},
  {"Naval Battle",&crowGamesArt::naval},{"Mahjong",&crowGamesArt::mahjong},
  {"Paddle Tennis",&crowGamesArt::paddle},{"Falling Blocks",&crowGamesArt::blocks},
  {"Space Defence",&crowGamesArt::space},{"DOOM",&crowNativeDoomArt::icon}
};
static constexpr unsigned ENTRY_COUNT=sizeof(entries)/sizeof(entries[0]);
static constexpr unsigned DOOM_ENTRY=ENTRY_COUNT-1;
static unsigned enabledMask(){return (crowPackage::enabled(24)?1u:0u)|(crowPackage::enabled(25)?2u:0u);}
static void launcherDeleted(lv_event_t*e){if(lv_event_get_target(e)==launcher){if(g_active_window==launcher)g_active_window=nullptr;launcher=launcherPanel=nullptr;}}
static void launchGame(lv_event_t*e){
  unsigned i=(uintptr_t)lv_event_get_user_data(e);if(i>=ENTRY_COUNT)return;
  if(i==DOOM_ENTRY){
    if(!crowPackage::enabled(25))return;
    if(win)lv_obj_del(win);crowGameCanvas::shutdown();
    if(launcher)lv_obj_del(launcher);
    crowNativeDoom::open();return;
  }
  if(!crowPackage::enabled(24))return;
  if(i<3){openClassic((Mode)(i+1));return;}
  if(win)lv_obj_del(win);
  crowGameCanvas::open((crowGameCanvas::Game)(i-3));
}
static void renderLauncher(){
  if(!launcherPanel)return;lv_obj_clean(launcherPanel);launcherMask=enabledMask();unsigned pos=0;
  for(unsigned i=0;i<ENTRY_COUNT;++i){
    if(!(launcherMask&(i==DOOM_ENTRY?2u:1u)))continue;
    auto*b=lv_button_create(launcherPanel);lv_obj_set_size(b,112,96);lv_obj_set_pos(b,5+(pos%5)*116,5+(pos/5)*98);++pos;
    lv_obj_set_style_bg_opa(b,LV_OPA_TRANSP,0);lv_obj_set_style_bg_color(b,C_TITLE_ACTIVE,LV_STATE_PRESSED);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b,0,0);lv_obj_set_style_shadow_width(b,0,0);lv_obj_set_style_radius(b,5,0);lv_obj_set_style_pad_all(b,0,0);
    lv_obj_remove_flag(b,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_event_cb(b,launchGame,LV_EVENT_CLICKED,(void*)(uintptr_t)i);
    auto*im=retro::image(b,entries[i].icon);int w=entries[i].icon->header.w,h=entries[i].icon->header.h;
#if LV_USE_IMAGE
    int extent=w>h?w:h;if(extent>0&&extent!=48){lv_image_set_pivot(im,w/2,h/2);lv_image_set_scale(im,256*48/extent);}
#endif
    lv_obj_align(im,LV_ALIGN_TOP_MID,0,8+(48-h)/2);
    auto*l=crowApps::label(b,entries[i].name,2,60,108,&lv_font_montserrat_14);
    lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_remove_flag(l,LV_OBJ_FLAG_CLICKABLE);lv_obj_remove_flag(l,LV_OBJ_FLAG_SCROLLABLE);
  }
}
static void launcherTick(){if(launcher&&launcherMask!=enabledMask())renderLauncher();}
static void open(){
  if(!enabledMask())return;
  if(launcher){set_active(launcher);if(launcherMask!=enabledMask())renderLauncher();return;}
  launcher=make_window("Games",202,65,620,350);lv_obj_add_event_cb(launcher,launcherDeleted,LV_EVENT_DELETE,nullptr);
  launcherPanel=crowApps::box(launcher,5,32,596,298,0xFFFFFF);
  lv_obj_set_style_border_width(launcherPanel,0,0);renderLauncher();
}
} // games

static void init(){mail::init();calendar::init();weather::init();}
static void service(){mail::service();calendar::service();weather::service();}
static void ui(lv_timer_t*){
  if(crowSuiteNet::phase.load()==crowSuiteNet::Phase::Done){
    const auto&r=crowSuiteNet::netResult();
    if(!r.ok&&r.token==activeToken&&((r.job==Job::Web&&web::token==r.token)||(r.job==Job::Weather&&weather::token==r.token)))crowCoreEvents::post(crowCoreEvents::Source::Apps,r.job==Job::Web?"Web request failed":"Weather request failed",true,true);
    if(r.job==Job::Web)web::complete(r);else if(r.job==Job::Weather)weather::complete(r);else mail::complete(r);
    crowSuiteNet::releaseWorkspace();activeToken=0;crowSuiteNet::phase.store(crowSuiteNet::Phase::Idle);
  }
  web::tick();weather::tick();mail::tick();calendar::tick();games::tick();games::launcherTick();
}
static void startUi(){lv_timer_create(ui,150,nullptr);}
} // namespace crowSuite
