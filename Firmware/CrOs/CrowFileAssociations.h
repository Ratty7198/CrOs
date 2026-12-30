#pragma once
#include "CrowPdf.h"
// Default file associations for existing CroS apps. The UI passes an exact
// validated relative path; all actual file IO stays in the owning worker.
namespace crowFileAssociations {
using crowFileArt::Kind;
static void info(const char*s){networkLabel(storage::status,s);}
static bool audio(const char*path){
  using namespace crowPlayer;
  checkRevision();
  if(!accepted(path)){info("MP3 decoding is disabled in this build. WAV is supported.");return false;}
  if(!queue||running()||storage::blocked()||crowSound::radioActive.load()||
      crowSound::doomActive.load()||crowSound::driver.load()!=crowSound::Driver::Ready){
    info("Player unavailable. Stop other audio or wait for the disk.");return false;
  }
  if(!tracks)tracks=static_cast<Track*>(heap_caps_malloc(sizeof(Track)*MAX_TRACKS,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!tracks){info("Not enough PSRAM for Player.");return false;}
  // Idle GUI owns the playlist until issue() queues the existing Start command.
  unsigned n=count.load(),index=n;
  for(unsigned i=0;i<n;++i)if(!strcasecmp(tracks[i].path,path)){index=i;break;}
  if(index==n){
    if(n>=MAX_TRACKS){index=0;n=0;} // full playlist: use exact file rather than wrong track
    storage::copy(tracks[index].path,sizeof(Track::path),path);
    count.store(n+1);
  }
  if(!issue(Action::Start,(int)index)){info("Player could not queue this file.");return false;}
  open();page=index/ROWS;render();return true;
}
static bool picture(const char*path){
  using namespace crowDiskApps;
  if(!validPhoto(path)){info("Image decoder not enabled. BMP works; JPEG/PNG require their optional decoder.");return false;}
  if(!available()){info("View unavailable. Wait for Ext Disk.");return false;}
  if(!photos)photos=static_cast<Photo*>(heap_caps_malloc(sizeof(Photo)*LIMIT,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!photos){info("Not enough PSRAM for View.");return false;}
  if(revision!=storage::musicRevision){photoCount=0;revision=storage::musicRevision;}
  unsigned index=photoCount;
  for(unsigned i=0;i<photoCount;++i)if(!strcasecmp(photos[i].path,path)){index=i;break;}
  if(index==photoCount){
    if(photoCount>=LIMIT){index=0;photoCount=0;}
    storage::copy(photos[index].path,sizeof(Photo::path),path);++photoCount;
  }
  crowApps::view::open(false);crowApps::view::playing=false;
  if(!crowApps::view::load((int)index)){info("View could not queue this picture.");return false;}
  return true;
}
static bool spreadsheet(const char*path){
  using namespace crowFieldData;
  using namespace crowFieldApps;
  if(!validSheetPath(path)||!available()){info("Spreadsheet unavailable. Wait for Ext Disk.");return false;}
  // Never silently overwrite applied or still-being-typed spreadsheet data.
  bool pendingEdit=false;
  if(data&&win&&current==App::Sheet&&field){
    const char*raw=data->sheet.cells[sheetSelected/crowFieldCalc::COLS][sheetSelected%crowFieldCalc::COLS];
    pendingEdit=strcmp(raw,lv_textarea_get_text(field))!=0;
  }
  if(sheetDirty||pendingEdit){info("Save or clear the current Spreadsheet before opening another CSV.");open(App::Sheet);return false;}
  open(App::Sheet);
  if(!win||current!=App::Sheet||!pathField||!data){info("Spreadsheet could not open.");return false;}
  // Existing Load button validates the path, handles disk lease, and applies
  // its existing CSV size/formula limits.
  lv_textarea_set_text(pathField,path);
  sheetUI::load(nullptr);
  return phase.load()==Phase::Working;
}
static bool contacts(){
  using namespace crowFieldData;
  using namespace crowFieldApps;
  if(!available()){info("Contacts unavailable. Wait for Ext Disk.");return false;}
  bool already=win&&current==App::Contacts;
  open(App::Contacts);
  if(!win||current!=App::Contacts||!data)return false;
  if(!already&&!bookDirty&&phase.load()==Phase::Idle)submitJob(Job::ReadBook,"Loading contacts...");
  return true;
}
static bool doom(const char*path){
  using namespace crowNativeDoom;
  if(phase.load()!=Phase::Idle){info("Stop DOOM before opening another IWAD.");return false;}
  const char*name=crowPlayer::baseName(path);
  unsigned i=0;while(i<3&&strcasecmp(name,choices[i]))++i;
  if(i>=3){info("DOOM supports original doom1.wad, doom.wad or doom2.wad IWADs.");return false;}
  open();if(!win)return false;
  choice=i;storage::copy(selectedWad,sizeof(selectedWad),path);
  updateButtons();
  char text[storage::PATH+45];snprintf(text,sizeof(text),"Selected: %s. Tap Start game.",path);statusText(text);
  return true;
}
// true = handled (including a useful error); false = existing Text Pad flow.
static bool dispatch(const char*path){
  if(!storage::safeRelative(path)||!strcmp(path,"/")){info("Invalid file path.");return true;}
  switch(crowFileArt::kind(path)){
    case Kind::Text:return false;
    case Kind::Audio:if(crowPackage::enabled(13))audio(path);else info("Enable the associated app in Package Manager.");return true;
    case Kind::Picture:if(crowPackage::enabled(14))picture(path);else info("Enable the associated app in Package Manager.");return true;
    case Kind::Sheet:if(crowPackage::enabled(34))spreadsheet(path);else info("Enable the associated app in Package Manager.");return true;
    case Kind::Contacts:if(crowPackage::enabled(32))contacts();else info("Enable the associated app in Package Manager.");return true;
    case Kind::Wad:if(crowPackage::enabled(25))doom(path);else info("Enable the associated app in Package Manager.");return true;
    case Kind::Package:return crowCspUI::inspect(path);
    case Kind::Pdf:if(!crowPdf::openFile(path))info("PDF Viewer unavailable. Wait for disk activity.");return true;
    default:info("No installed application is associated with this file type.");return true;
  }
}
static void init(){storage::fileAssociation=dispatch;}
} // namespace crowFileAssociations
