#pragma once
#include <Preferences.h>
namespace crowPackage {
// Statically linked app catalogue. No distribution of executable code or uninstall.
struct Item{const char*name;unsigned id;};
static constexpr Item packages[]={
  {"Calculator",4},{"Player",13},{"View",14},{"Paint",15},{"Radio",16},{"Term",17},
  {"Monitor",18},{"Web",20},{"Mail",21},{"Calendar",22},{"Weather",23},{"Games",24},
  {"DOOM",25},{"File Transfer",26},{"Mesh Map",29},{"Find",30},{"LoRa Monitor",31},
  {"Contacts",32},{"Recorder",33},{"Spreadsheet",34},{"FTP Client",39}
};
// Each built-in app appears once, with Files outside the suites as a core shortcut.
struct SuiteDef {
  const char* name;
  unsigned ids[8];
  unsigned count;
};
static constexpr SuiteDef suites[]={
  {"Productivity",   {3,4,22,34,32},5},
  {"Communications", {7,29,31,21},4},
  {"Multimedia",     {13,16,14,15,33},5},
  {"Internet",       {20,23,39},3},
  {"Utilities",      {17,18,30,26},4},
  {"Entertainment",  {24,25},2}
};
static constexpr unsigned SUITE_COUNT=sizeof(suites)/sizeof(suites[0]);
static constexpr unsigned COUNT=sizeof(packages)/sizeof(packages[0]);
static_assert(COUNT<32,"Package mask full");
static uint32_t mask=(1UL<<COUNT)-1;
static Preferences prefs;
static bool ready=false;
static int index(unsigned id){for(unsigned i=0;i<COUNT;++i)if(packages[i].id==id)return i;return -1;}
static bool enabled(unsigned id){int i=index(id);return i<0||(mask&(1UL<<i));}
static void init(){ready=prefs.begin("cros-packages",false);if(ready){uint32_t saved=mask;if(prefs.getBytes("enabled",&saved,sizeof(saved))==sizeof(saved))mask=saved&((1UL<<COUNT)-1);}}
static bool saveMask(uint32_t next){
  if(!ready)return false;
  if(next==mask)return true;
  if(prefs.putBytes("enabled",&next,sizeof(next))!=sizeof(next))return false;
  mask=next;return true;
}
static bool set(unsigned id,bool on){
  int i=index(id);if(i<0)return false;
  return saveMask(on?mask|(1UL<<i):mask&~(1UL<<i));
}
static unsigned available(unsigned suite){
  if(suite>=SUITE_COUNT)return 0;
  unsigned n=0;for(unsigned j=0;j<suites[suite].count;++j)n+=enabled(suites[suite].ids[j]);
  return n;
}
static unsigned optionalCount(unsigned suite){
  if(suite>=SUITE_COUNT)return 0;
  unsigned n=0;for(unsigned j=0;j<suites[suite].count;++j)n+=index(suites[suite].ids[j])>=0;
  return n;
}
static unsigned optionalEnabled(unsigned suite){
  if(suite>=SUITE_COUNT)return 0;
  unsigned n=0;for(unsigned j=0;j<suites[suite].count;++j){
    unsigned id=suites[suite].ids[j];n+=index(id)>=0&&enabled(id);
  }return n;
}
static bool setSuite(unsigned suite,bool on){
  if(suite>=SUITE_COUNT)return false;
  uint32_t next=mask;
  for(unsigned j=0;j<suites[suite].count;++j){
    int i=index(suites[suite].ids[j]);if(i<0)continue; // Text Pad and LoRa Comm stay available.
    if(on)next|=1UL<<i;else next&=~(1UL<<i);
  }
  // Commit the complete suite in one NVS transaction; retain unrelated bits.
  return saveMask(next);
}
}
