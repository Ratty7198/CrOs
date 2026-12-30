#pragma once
// Compact, read-only CroS Storage applet. All FAT reads use the existing
// serialized SDStorage worker. No new task, partition changes or SD writes.
#include <esp_ota_ops.h>

namespace crowStorageApplet {
static constexpr int W=596,H=250,BAR_X=188,BAR_W=374,BAR_H=22;
static constexpr uint32_t REFRESH_MS=15000;
struct Usage {uint64_t total, used, freeBytes, system;bool known;};
static Usage internal{};
struct Row {lv_obj_t *frame=nullptr,*reserved=nullptr,*used=nullptr,*details=nullptr;Usage rendered{};bool drawn=false;};
static Row rows[2];
static lv_obj_t *window=nullptr;
static bool requested=false,wasMounted=false;
static uint32_t lastRequest=0,revision=0;

static Usage internalUsage(uint64_t flash,uint64_t capacity,uint64_t image){
  if(!flash||!capacity||capacity>flash||!image||image>capacity)return {};
  // The rest of physical flash includes bootloader, other partitions, and
  // any unallocated space. It is NOT free user-file storage.
  return {flash,image,capacity-image,flash-capacity,true};
}
static Usage externalUsage(bool mounted,bool known,uint64_t total,uint64_t freeBytes){
  if(!mounted||!known||total==0||freeBytes>total)return {};
  // FAT reports usable filesystem capacity, excluding reserved sectors.
  // Do not invent a system/metadata size for the card.
  return {total,total-freeBytes,freeBytes,0,true};
}
static void init(){
  // Flash image inspection is done once from Arduino setup, outside LVGL.
  const esp_partition_t *app=esp_ota_get_running_partition();
  internal=internalUsage(ESP.getFlashChipSize(),app?app->size:0,ESP.getSketchSize());
}

static int edge(uint64_t bytes,uint64_t total){
  if(!total)return 0;
  if(bytes>=total)return BAR_W-2;
  return int(double(bytes)/double(total)*(BAR_W-2)+0.5);
}
static bool identical(const Usage&a,const Usage&b){
  return a.known==b.known&&a.total==b.total&&a.used==b.used&&a.freeBytes==b.freeBytes&&a.system==b.system;
}
static lv_obj_t *box(lv_obj_t *parent,int x,int y,int width,int height,uint32_t color,bool border=false){
  lv_obj_t *o=lv_obj_create(parent);
  lv_obj_set_pos(o,x,y);lv_obj_set_size(o,width,height);
  lv_obj_set_style_pad_all(o,0,0);
  lv_obj_set_style_radius(o,0,0);
  lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
  lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(o,border?1:0,0);
  lv_obj_set_style_border_color(o,C_BLACK,0);
  lv_obj_set_style_shadow_width(o,0,0);
  lv_obj_remove_flag(o,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
  return o;
}
static void segment(lv_obj_t *o,int x,int width){
  if(width<=0){lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);return;}
  lv_obj_set_pos(o,x,0);
  lv_obj_set_width(o,width);
  lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);
}
static void paint(Row&r,const Usage&u){
  if(r.drawn&&identical(r.rendered,u))return;
  r.drawn=true;r.rendered=u;
  if(!u.known){lv_obj_add_flag(r.frame,LV_OBJ_FLAG_HIDDEN);return;}
  lv_obj_remove_flag(r.frame,LV_OBJ_FLAG_HIDDEN);
  const int reserved=edge(u.system,u.total);
  const int usedEnd=edge(u.system+u.used,u.total);
  segment(r.reserved,0,reserved);
  segment(r.used,reserved,usedEnd-reserved);
}
static void units(char*out,size_t n,uint64_t bytes){
  if(bytes>=(1ULL<<30))snprintf(out,n,"%.2f GiB",double(bytes)/1073741824.0);
  else if(bytes>=(1ULL<<20))snprintf(out,n,"%.2f MiB",double(bytes)/1048576.0);
  else if(bytes>=(1ULL<<10))snprintf(out,n,"%.1f KiB",double(bytes)/1024.0);
  else snprintf(out,n,"%llu B",(unsigned long long)bytes);
}
static void detail(Row&r,const Usage&u,const char*fallback){
  char used[24],freeBytes[24],system[24],total[24],line[126];
  if(!u.known){networkLabel(r.details,fallback);return;}
  units(used,sizeof(used),u.used);units(freeBytes,sizeof(freeBytes),u.freeBytes);
  units(total,sizeof(total),u.total);
  if(&r==&rows[0]){
    units(system,sizeof(system),u.system);
    snprintf(line,sizeof(line),"%s used  |  %s free\n%s system  |  %s total",used,freeBytes,system,total);
  }else{
    snprintf(line,sizeof(line),"%s used  |  %s free  |  %s total",used,freeBytes,total);
  }
  networkLabel(r.details,line);
}
static void render(){
  if(!window)return;
  paint(rows[0],internal);
  detail(rows[0],internal,"Internal flash usage unavailable");
  Usage ext=externalUsage(storage::ui.mounted,storage::ui.spaceKnown,storage::ui.total,storage::ui.freeBytes);
  paint(rows[1],ext);
  detail(rows[1],ext,storage::ui.lockedOut?"Disk unavailable - restart to recover":
          storage::ui.mounted?"Disk capacity unavailable":"No disk mounted");
}
static void tick(lv_timer_t*){
  if(!window)return;
  render();
  if(!storage::ui.mounted){wasMounted=false;requested=false;return;}
  if(!wasMounted){wasMounted=true;requested=false;}
  uint32_t now=millis();
  if(!storage::ui.lockedOut&&!storage::blocked()&&
     (!requested||uint32_t(now-lastRequest)>=REFRESH_MS||revision!=storage::musicRevision)){
    if(storage::enqueue(storage::Action::Space)){
      requested=true;lastRequest=now;revision=storage::musicRevision;
    }
  }
}
static void deleted(lv_event_t *e){
  if(lv_event_get_target(e)!=window)return;
  if(g_active_window==window)g_active_window=nullptr;
  window=nullptr;rows[0]=Row{};rows[1]=Row{};
  requested=wasMounted=false;
}
static void buildRow(unsigned i,const char *name,int y){
  Row&r=rows[i];
  make_label(window,name,139,y+1,&lv_font_montserrat_16,C_BLACK);
  r.frame=box(window,BAR_X,y,BAR_W,BAR_H,0xFFFFFF,true);
  r.reserved=box(r.frame,0,0,1,BAR_H-2,0xC5C5C5);
  r.used=box(r.frame,0,0,1,BAR_H-2,0x161616);
  r.details=make_label(window,"",BAR_X,y+27,&lv_font_montserrat_12,C_BLACK);
  lv_obj_set_width(r.details,BAR_W);
  lv_label_set_long_mode(r.details,LV_LABEL_LONG_WRAP);
}
static void legend(int x,const char *name,uint32_t color){
  box(window,x,177,14,14,color,true);
  make_label(window,name,x+20,176,&lv_font_montserrat_14,C_BLACK);
}
static void open(){
  if(window){set_active(window);return;}
  window=make_window("Disk Usage",(1024-W)/2,(547-H)/2,W,H);
  lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);
  auto*icon=retro::image(window,&crowVolumeArt::icon_ext_disk);
  lv_obj_set_size(icon,48,48);
#if LV_USE_IMAGE
  lv_image_set_pivot(icon,24,24);lv_image_set_scale(icon,512);
#endif
  // Scaled about its centre to a 96px symbol, clear of both usage rows.
  lv_obj_set_pos(icon,38,80);
  buildRow(0,"INT",45);
  buildRow(1,"EXT",105);
  legend(BAR_X,"Using",0x161616);
  legend(BAR_X+116,"Free",0xFFFFFF);
  legend(BAR_X+220,"System",0xC5C5C5);
  auto*note=make_label(window,"INT free is firmware space; System is the rest of flash.",BAR_X,203,&lv_font_montserrat_12,C_DARK);
  lv_obj_set_width(note,BAR_W);
  lv_label_set_long_mode(note,LV_LABEL_LONG_WRAP);
  requested=wasMounted=false;
  tick(nullptr);
}
static void startUi(){lv_timer_create(tick,500,nullptr);}
} // namespace crowStorageApplet
