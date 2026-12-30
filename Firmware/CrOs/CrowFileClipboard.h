#pragma once
// Included in storage namespace after enqueue(). GUI owns the clipboard, the
// existing SD command queue owns a serialized snapshot. Neither disk is formatted.
static constexpr unsigned CLIP_MAX=PAGE;
static char *clipText=nullptr; // PSRAM, allocated only while clipboard holds data
static unsigned clipCount=0;
static bool clipCut=false,clipInt=false;
static void clearClipboard(){
  if(clipText){heap_caps_free(clipText);clipText=nullptr;}clipCount=0;dirty=true;
}
static bool clipboardSet(bool internal,bool cut,const char*folder,const Entry*entries,unsigned count,unsigned mask){
  if(blocked()||!mask||!count||count>PAGE||(!internal&&!ui.mounted)||(internal&&(!intReady||!intReady())))return false;
  char*text=(char*)heap_caps_malloc(NOTE+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!text)return false;
  size_t used=0;unsigned n=0;bool ok=true;
  for(unsigned i=0;i<count;++i)if(mask&(1u<<i)){
    char path[PATH];
    if(!childPath(path,sizeof(path),folder,entries[i].name)||!transferPath(path,internal)||
       (!internal&&cut&&docWithin(path))||(!cut&&entries[i].directory)){ok=false;break;}
    size_t len=strlen(path);if(used+len+1>NOTE){ok=false;break;}
    memcpy(text+used,path,len);used+=len;text[used++]='\n';++n;
  }
  if(!ok||!n){heap_caps_free(text);return false;}
  text[used]=0;clearClipboard();clipText=text;clipCount=n;clipCut=cut;clipInt=internal;return true;
}
static bool clipboardPaste(bool internal,const char*folder){
  if(blocked()||!clipCount||!clipText||!transferPath(folder,internal,true))return false;
  if((!clipInt||!internal)&&!ui.mounted)return false;
  if((clipInt||internal)&&(!intReady||!intReady()))return false;
  // Revalidate the open document as it may have been opened after Cut.
  if(clipCut&&!clipInt){
    const char*p=clipText;while(*p){const char*e=strchr(p,'\n');if(!e)return false;char path[PATH];size_t n=e-p;
      if(n>=PATH)return false;memcpy(path,p,n);path[n]=0;if(docWithin(path))return false;p=e+1;}
  }
  char flags[4]={clipCut?'M':'C',clipInt?'I':'E',internal?'I':'E',0};
  return enqueue(Action::Transfer,folder,0,clipText,flags);
}
