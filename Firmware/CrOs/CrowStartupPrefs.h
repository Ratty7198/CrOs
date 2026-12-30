#pragma once
#include <Preferences.h>
#include <atomic>
// Loaded before storage and networking. Persist both initial-start choices
// together, from the Arduino loop; pending edits do not affect this boot.
namespace crowStartupPrefs {
static Preferences prefs;
static bool ready=false;
static unsigned choices=3,bootChoices=3;
static std::atomic<int> pending{-1},result{0};
static void init(){ready=prefs.begin("cros-startup",false);choices=ready?(prefs.getUChar("flags",3)&3):3;bootChoices=choices;}
static bool autoDisk(){return bootChoices&1;}
static bool autoWiFi(){return bootChoices&2;}
static bool request(unsigned mask){if(!ready||pending.load()!=-1||result.load()!=0)return false;pending.store(mask&3);return true;}
static void service(){
  int p=pending.load();if(p<0)return;
  bool ok=ready&&prefs.putUChar("flags",p)==1;
  // Result includes the committed mask. The GUI applies it on completion.
  result.store(ok?p+1:-1);pending.store(-1);
}
static int consume(){int r=result.exchange(0);if(r>0)choices=r-1;return r;}
}
